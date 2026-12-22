"""Runs the real build/excavator.bin on a simulated STM32G431 wired to a simulated board.

The processor is Unicorn. Everything around it is modelled here, only as far as this firmware uses it:
clocks, pins, timers, ADC, USART3, I2C with an INA219, SysTick, watchdog, motors, ELRS receiver.
Written from ST DS12589 / RM0440, the INA219 datasheet and the KiCad netlist (board_pins.json),
not from the firmware, so a disagreement shows up as a failed test or an entry in Sim.errors.
Instruction timing is approximate (1.3 clock cycles each)."""
import json
import os
import random
import struct

from unicorn import (Uc, UcError, UC_ARCH_ARM, UC_MODE_MCLASS, UC_MODE_THUMB)
from unicorn.arm_const import *

HERE = os.path.dirname(os.path.abspath(__file__))
BIN = os.path.join(HERE, "..", "build", "excavator.bin")
HZ = 16_000_000
MS = HZ // 1000
SLICE = 64                                  # instructions between looks at the peripherals
CYC = int(SLICE * 1.3)
STUB = 0x1FFF0000                           # interrupt handlers return here
MOTORS = ["BUCKET", "STICK", "THUMB", "BOOM", "SWING", "RTRACK", "LTRACK"]
REGS = [UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_R4, UC_ARM_REG_R5,
        UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8, UC_ARM_REG_R9, UC_ARM_REG_R10, UC_ARM_REG_R11,
        UC_ARM_REG_R12, UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_XPSR]

# DS12589 rev 6, table 13 (only the functions this board needs) and table 12
AF = {("PA8", 6): ("TIM1", 1), ("PA9", 6): ("TIM1", 2), ("PB15", 1): ("TIM15", 2),
      ("PC6", 4): ("TIM8", 1), ("PC7", 4): ("TIM8", 2), ("PC8", 4): ("TIM8", 3), ("PC9", 4): ("TIM8", 4),
      ("PB9", 2): ("TIM4", 4), ("PB10", 7): ("USART3", "TX"), ("PB11", 7): ("USART3", "RX"),
      ("PA15", 4): ("I2C1", "SCL"), ("PB7", 4): ("I2C1", "SDA")}
ADC_PIN = {6: "PC0", 7: "PC1", 8: "PC2", 9: "PC3", 1: "PA0", 2: "PA1", 3: "PA2", 4: "PA3"}
ADC_SMP = [2.5, 6.5, 12.5, 24.5, 47.5, 92.5, 247.5, 640.5]

BLOCKS = {0x40000800: "TIM4", 0x40003000: "IWDG", 0x40004800: "USART3", 0x40005400: "I2C1",
          0x40012C00: "TIM1", 0x40013400: "TIM8", 0x40014000: "TIM15", 0x40021000: "RCC",
          0x48000000: "GPIOA", 0x48000400: "GPIOB", 0x48000800: "GPIOC", 0x48000C00: "GPIOD",
          0x50000000: "ADC1"}
CLOCK = {"GPIOA": (0x4C, 0), "GPIOB": (0x4C, 1), "GPIOC": (0x4C, 2), "GPIOD": (0x4C, 3), "ADC1": (0x4C, 13),
         "TIM4": (0x58, 2), "USART3": (0x58, 18), "I2C1": (0x58, 21),
         "TIM1": (0x60, 11), "TIM8": (0x60, 13), "TIM15": (0x60, 16)}
RESET = {"GPIOA": {0x00: 0xABFFFFFF, 0x0C: 0x64000000, 0x08: 0x0C000000}, "GPIOB": {0x00: 0xFFFFFEBF, 0x0C: 0x100},
         "GPIOC": {0x00: 0xFFFFFFFF}, "GPIOD": {0x00: 0xFFFFFFFF}, "RCC": {0x00: 0x500, 0x08: 0x5},
         "ADC1": {0x08: 0x20000000, 0x0C: 0x80000000}, "I2C1": {0x18: 1}, "USART3": {0x1C: 0xC0},
         "IWDG": {0x08: 0xFFF}}
for _t in ("TIM1", "TIM4", "TIM8", "TIM15"):
    RESET[_t] = {0x2C: 0xFFFF}


def crc8(data):
    """CRSF checksum, polynomial 0xD5, computed on one big integer"""
    v = int.from_bytes(bytes(data) + b"\0", "big")
    for i in range(v.bit_length() - 1, 7, -1):
        if v >> i & 1:
            v ^= 0x1D5 << (i - 8)
    return v


class Radio:
    """ELRS receiver: channel frames every period_ms, link statistics every 200 ms"""

    def __init__(self):
        self.on, self.lq, self.period_ms, self.bad, self.noise = False, 100, 4, 0.0, 0.0
        self.pct = [0.0] * 16               # channel values in percent, as EdgeTX sends them
        self.next, self.next_stat, self.queue, self.byte_at, self.last_good = 0, 0, [], 0, 0

    @staticmethod
    def frame(kind, payload):
        b = bytes([kind]) + payload
        return bytes([0xC8, len(b) + 1]) + b + bytes([crc8(b)])

    def channels(self):
        v = 0
        for i, p in enumerate(self.pct):
            v |= max(0, min(2047, round(992 + p * 8.19))) << (11 * i)
        return self.frame(0x16, v.to_bytes(22, "little"))

    def poll(self, t, rnd):
        if self.on and t >= self.next:
            self.next = t + int(self.period_ms * MS)
            f = bytearray(self.channels())
            if t >= self.next_stat:
                self.next_stat = t + 200 * MS
                f += self.frame(0x14, bytes([50, 50, self.lq, 5, 0, 1, 2, 60, 100, 5]))
            if rnd.random() < self.bad:
                f[rnd.randrange(len(f))] ^= 1 << rnd.randrange(8)
            self.queue += f
        if not self.queue and rnd.random() < self.noise:
            self.queue.append(rnd.randrange(256))


class Reset(Exception):
    pass


class Sim:
    def __init__(self, seed=1, handover=False):
        self.rnd = random.Random(seed)
        self.pins = json.load(open(os.path.join(HERE, "board_pins.json")))
        self.net_of = {p: n for n, p in self.pins.items()}
        self.t, self.errors, self.resets, self.log = 0, [], [], []
        self.radio = Radio()
        # outside world, changed by the tests
        self.load_ma = [300] * 7            # what each motor draws while it runs
        self.vbat_mv, self.idle_ma = 11800, 60
        self.ina, self.sda_stuck = True, 0  # sda_stuck: clock pulses needed to free the bus, -1 = for ever
        self.fault = False                  # a driver pulls nFAULT low
        self.adc_dead = False
        self.tx, self.kicks, self.max_kick_gap = bytearray(), 0, 0
        self.tx_time = []
        self.last_run = [None] * 7          # when each motor was last driven
        self.ever_ran, self.frozen = False, False

        u = self.u = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
        u.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M4)
        code = open(BIN, "rb").read()
        u.mem_map(0x08000000, 0x20000, 5)
        u.mem_write(0x08000000, code + b"\xff" * (0x20000 - len(code)))
        u.mem_map(0x20000000, 0x8000, 3)
        u.mem_write(0x20000000, bytes(self.rnd.randrange(256) for _ in range(0x5800)))   # power-on garbage
        u.mem_map(STUB, 0x1000, 5)
        u.mem_write(STUB, b"\xfe\xe7" * 16)                                              # endless loop
        for base, size in ((0x40000000, 0x30000), (0x48000000, 0x2000), (0x50000000, 0x1000), (0xE0000000, 0x100000)):
            u.mmio_map(base, size, self._rd, base, self._wr, base)
        self.vec = struct.unpack("<118I", code[:472])
        self.reset("power-on", handover)

    # ---- small helpers ----
    def err(self, msg):
        if msg not in self.errors:
            self.errors.append(msg)

    def ms(self):
        return self.t / MS

    def reset(self, why, handover=False):
        if why != "power-on":
            self.resets.append((self.ms(), why))
            for i in range(7):
                if self.out[i]:
                    self.last_run[i] = self.ms()
        self.r = {n: dict(RESET.get(n, {})) for n in BLOCKS.values()}
        if handover:                        # as a USB bootloader may leave it: PLL clock, divider, all clocks on
            self.r["RCC"][0x08] = 0x3 | 0x3 << 2 | 0x8 << 4
        self.ppb = {}
        self.wd_on, self.wd_pr, self.wd_rlr, self.wd_end, self.wd_open, self.wd_load = False, 0, 0xFFF, 0, False, []
        self.adc_ev, self.adc_stage, self.adc_reg_t = None, "off", 0
        self.usart_rx_t, self.usart_tx_end, self.irq39 = 0, 0, False
        self.i2c = {"ev": None, "left": 0, "rd": False, "auto": False, "n": 0}
        self.ina_ptr, self.ina_cfg, self.ina_wr = 0, 0x399F, []
        self.scl_prev, self.systick_next, self.fpu = 1, None, False
        self.kick_t, self.in_fault, self.frozen = self.t, False, False
        self.out = None
        for x in REGS[:13]:
            self.u.reg_write(x, self.rnd.getrandbits(32))
        self.u.reg_write(UC_ARM_REG_SP, self.vec[0])
        self.pc = self.vec[1] & ~1
        self.update_outputs()

    # ---- registers ----
    def clk_ok(self, n):
        return n not in CLOCK or self.r["RCC"].get(CLOCK[n][0], 0) >> CLOCK[n][1] & 1

    def _rd(self, u, off, size, base):
        a = base + off
        if a >= 0xE0000000:
            return self.ppb_rd(a)
        n, o = BLOCKS.get(a & ~0x3FF), a & 0x3FF
        if n is None:
            self.err("read of an unmodelled address %08x" % a)
            return 0
        if not self.clk_ok(n):
            self.err("%s used before its clock is on" % n)
            return 0
        r = self.r[n]
        if n[0] == "G" and o == 0x10:
            return self.idr(n)
        if n == "ADC1" and o == 0x40:
            r[0] = r.get(0, 0) & ~4
        if n == "USART3" and o == 0x24:
            r[0x1C] &= ~0x20
        if n == "I2C1" and o == 0x24:
            r[0x18] &= ~4
            self.i2c_next_rx()
        return r.get(o, 0)

    def _wr(self, u, off, size, v, base):
        a = base + off
        if a >= 0xE0000000:
            return self.ppb_wr(a, v)
        n, o = BLOCKS.get(a & ~0x3FF), a & 0x3FF
        if n is None:
            return self.err("write to an unmodelled address %08x" % a)
        if size != 4:
            self.err("%s: %d-byte write" % (n, size))
        if not self.clk_ok(n):
            return self.err("%s used before its clock is on" % n)
        r = self.r[n]
        if n[0] == "G":
            self.gpio_wr(n, r, o, v)
        elif n[0] == "T":
            r[o] = v & 0xFFFF if o != 0x18 and o != 0x1C else v
            self.update_outputs()
        elif n == "RCC":
            r[o] = v
            if o == 0x00:
                r[o] = v | (0x400 if v & 0x100 else 0)
            if o == 0x08:
                r[o] = v & ~0xC | (v & 3) << 2
        else:
            getattr(self, n.lower() + "_wr")(r, o, v)

    def ppb_rd(self, a):
        if a == 0xE000E010:
            return self.ppb.get(a, 0)
        return self.ppb.get(a, 0)

    def ppb_wr(self, a, v):
        if 0xE000E100 <= a < 0xE000E120:
            self.ppb[a] = self.ppb.get(a, 0) | v
            return
        self.ppb[a] = v
        if a == 0xE000E010 and v & 1:
            if not v & 4:
                self.err("SysTick does not run from the processor clock")
            self.systick_next = self.t + self.ppb.get(0xE000E014, 0) + 1
        if a == 0xE000ED08 and v != 0x08000000:
            self.err("vector table moved to %08x" % v)

    # ---- pins ----
    def mode(self, pin):
        return self.r["GPIO" + pin[1]][0] >> (int(pin[2:]) * 2) & 3

    def af(self, pin):
        i = int(pin[2:])
        return AF.get((pin, self.r["GPIO" + pin[1]].get(0x20 + i // 8 * 4, 0) >> (i % 8 * 4) & 15))

    def level(self, net):
        """1/0 when the chip drives the pin, None when it floats"""
        p = self.pins[net]
        return self.r["GPIO" + p[1]].get(0x14, 0) >> int(p[2:]) & 1 if self.mode(p) == 1 else None

    def idr(self, n):
        v = self.r[n].get(0x14, 0)
        for net, high in (("MOT_nFAULT", not self.fault), ("I2C_SCL", True), ("I2C_SDA", not self.sda_stuck)):
            p = self.pins[net]
            if "GPIO" + p[1] == n and self.mode(p) != 1:
                v = v & ~(1 << int(p[2:])) | int(high) << int(p[2:])
        return v

    def gpio_wr(self, n, r, o, v):
        if o == 0x18:
            r[0x14] = (r.get(0x14, 0) & ~(v >> 16)) | v & 0xFFFF
        elif o == 0x10:
            return self.err("write to IDR")
        else:
            r[o] = v
        scl = self.level("I2C_SCL")
        scl = 1 if scl is None else scl
        if scl and not self.scl_prev and self.sda_stuck > 0:
            self.sda_stuck -= 1
        self.scl_prev = scl
        self.update_outputs()

    def pwm(self, net):
        """(on-time fraction, period in s, on-time in us) of a timer pin. A floating pin counts as off."""
        p = self.pins[net]
        if self.mode(p) == 1:
            return float(self.level(net)), 0, 0
        f = self.af(p) if self.mode(p) == 2 else None
        if not f or f[0][:3] != "TIM":
            return 0.0, 0, 0
        n, ch = f
        r = self.r[n]
        if not self.clk_ok(n) or not r.get(0, 0) & 1 or not r.get(0x20, 0) >> (4 * (ch - 1)) & 1:
            return 0.0, 0, 0
        if n != "TIM4" and not r.get(0x44, 0) >> 15 & 1:
            return 0.0, 0, 0
        cm = r.get(0x18 if ch < 3 else 0x1C, 0) >> (8 * ((ch - 1) % 2))
        if cm >> 4 & 7 != 6 or cm & 3 or r[0x20] >> (4 * (ch - 1) + 1) & 1:
            self.err("%s channel %d is not in PWM mode 1, active high" % f)
        arr, ccr, tick = r[0x2C] + 1, r.get(0x34 + 4 * (ch - 1), 0), (r.get(0x28, 0) + 1) / HZ
        return min(1.0, ccr / arr), arr * tick, ccr * tick * 1e6

    def update_outputs(self):
        awake = self.level("MOT_nSLEEP") == 1
        sp = []
        for i, m in enumerate(MOTORS):
            d, d_ = self.pwm(m + "_PWM")[0], self.level(m + "_DIR")
            if awake and d and d_ is None:
                self.err("%s driven while its DIR pin floats" % m)
            sp.append((d if d_ else -d) if awake else 0.0)
        if self.out:
            for i in range(7):
                if self.out[i] * sp[i] < 0:
                    self.err("%s reversed while still driven" % MOTORS[i])
                if self.out[i] and not sp[i]:
                    self.last_run[i] = self.ms()
        self.out, self.awake = sp, awake
        if any(sp):
            self.ever_ran = True

    def speed(self, m):
        return self.out[MOTORS.index(m)]

    def led(self):
        return "".join(c for c, n in (("R", "LED_RED"), ("G", "LED_GREEN"), ("B", "LED_BLUE")) if self.level(n) == 0)

    def ibat(self):
        return self.idle_ma + sum(abs(s) * l for s, l in zip(self.out, self.load_ma))

    # ---- ADC ----
    def adc1_wr(self, r, o, v):
        cr = r[0x08]
        if o == 0x00:
            r[0] = r.get(0, 0) & ~v
        elif o == 0x08:
            if v >> 31 and not cr >> 31:
                if not cr >> 28 & 1 or cr >> 29 & 1 or self.t - self.adc_reg_t < 20 * HZ // 1000000:
                    self.err("ADC calibrated before its regulator is up (20 us)")
                self.adc_ev = (self.t + 116, "cal")
            if v >> 28 & 1 and not cr >> 28 & 1:
                self.adc_reg_t = self.t
            if v & 1 and not cr & 1:
                if self.adc_stage != "cal" or self.t - self.adc_cal_t < 4:
                    self.err("ADC enabled before calibration finished")
                self.adc_ev = (self.t + 20, "rdy")
            if v & 4 and not cr & 4:
                if not r.get(0, 0) & 1 and self.adc_stage != "run":
                    self.err("ADC started before it was ready")
                self.adc_stage = "run"
                ch = r.get(0x30, 0) >> 6 & 31
                smp = r.get(0x14, 0) >> (3 * ch) & 7 if ch < 10 else 0
                self.adc_ev = (self.t + int(ADC_SMP[smp] + 12.5), "conv")
                if not r.get(0x308, 0) >> 16 & 3:
                    self.err("ADC has no clock selected")
            r[o] = v
        else:
            if o in (0x0C, 0x14, 0x18, 0x30) and cr & 4:
                self.err("ADC setup changed during a conversion")
            r[o] = v

    def adc_done(self, what):
        r = self.r["ADC1"]
        if self.adc_dead:
            return
        if what == "cal":
            r[8] &= ~(1 << 31)
            self.adc_stage, self.adc_cal_t = "cal", self.t
        elif what == "rdy":
            r[0] = r.get(0, 0) | 1
        else:
            pin = ADC_PIN.get(r[0x30] >> 6 & 31)
            net = self.net_of.get(pin, "")
            if not net.endswith("_ISENSE") or self.mode(pin) != 3:
                self.err("ADC reads %s (%s), which is not an analog current input" % (pin, net))
                ma = 0
            else:
                i = MOTORS.index(net[:-7])
                ma = self.load_ma[i] if self.out[i] else 0
            mv = ma * 1.2 + self.rnd.gauss(0, 4)                 # 1.2 V per amp
            r[0x40] = max(0, min(4095, int(mv / 3300 * 4096)))
            r[0] |= 4
            r[8] &= ~4

    # ---- USART3 ----
    def usart3_wr(self, r, o, v):
        if o == 0x20:
            r[0x1C] &= ~(v & 0x1F)
        elif o == 0x28:
            if not r[0x1C] & 0x80:
                self.err("USART3 transmit register overwritten")
            if not r.get(0, 0) & 1 or not r[0] & 8:
                self.err("USART3 sends while disabled")
            if self.af(self.pins["CRSF_TX"]) == ("USART3", "TX") and self.mode(self.pins["CRSF_TX"]) == 2:
                self.tx.append(v & 255)
                self.tx_time.append(self.ms())
            r[0x1C] &= ~0x80
            self.usart_tx_end = self.t + 10 * r[0x0C]
        elif o == 0x0C and r.get(0, 0) & 1:
            self.err("USART3 baud rate changed while enabled")
        else:
            r[o] = v

    def usart_tick(self):
        r, q = self.r["USART3"], self.radio
        if not r[0x1C] & 0x80 and self.t >= self.usart_tx_end:
            r[0x1C] |= 0x80
        q.poll(self.t, self.rnd)
        if q.queue and self.t >= q.byte_at:
            b = q.queue.pop(0)
            q.byte_at = max(q.byte_at, self.t - CYC) + 10 * HZ // 420000
            if r.get(0, 0) & 5 == 5 and self.af(self.pins["CRSF_RX"]) == ("USART3", "RX") and self.mode(self.pins["CRSF_RX"]) == 2:
                if abs(HZ / r[0x0C] / 420000 - 1) > 0.02:
                    self.err("USART3 baud rate is off")
                if r[0x1C] & 0x20:
                    r[0x1C] |= 8                                # overrun: the byte is lost
                    if not self.in_fault:
                        self.err("USART3 overrun")
                else:
                    r[0x24] = b
                    r[0x1C] |= 0x20

    # ---- I2C1 and the INA219 at address 0x40 ----
    def i2c1_wr(self, r, o, v):
        d = self.i2c
        if o == 0x1C:
            r[0x18] &= ~(v & 0x3F30)
        elif o == 0x10:
            if r.get(0, 0) & 1:
                self.err("I2C timing changed while enabled")
            r[o] = v
            p, h, l = (v >> 28) + 1, (v >> 8 & 255) + 1, (v & 255) + 1
            if not 80e3 < HZ / (p * (h + l)) < 125e3:
                self.err("I2C clock is %.0f kHz" % (HZ / (p * (h + l)) / 1e3))
        elif o == 0x00:
            r[o] = v
            if not v & 1:
                r[0x18] = 1
                d["ev"] = None
        elif o == 0x04:
            r[o] = v
            if v >> 13 & 1:
                for n, s in (("I2C_SCL", "SCL"), ("I2C_SDA", "SDA")):
                    p = self.pins[n]
                    if self.mode(p) != 2 or self.af(p) != ("I2C1", s) or not self.r["GPIO" + p[1]].get(4, 0) >> int(p[2:]) & 1:
                        self.err("%s pin is not set up for I2C" % n)
                r[0x18] = r[0x18] & ~0x40 | 0x8000
                d.update(left=v >> 16 & 255, rd=bool(v >> 10 & 1), auto=bool(v >> 25 & 1), n=0, addr=v >> 1 & 127)
                d["ev"] = None if self.sda_stuck else (self.t + 1600, "addr")
                self.ina_wr = []
        elif o == 0x28:
            if not r[0x18] & 2:
                self.err("I2C byte written when none was asked for")
            r[0x18] &= ~2
            self.ina_wr.append(v & 255)
            d["ev"] = (self.t + 1440, "sent")
        else:
            r[o] = v

    def i2c_next_rx(self):
        if self.i2c["rd"] and self.i2c["left"] and self.i2c["ev"] is None:
            self.i2c["ev"] = (self.t + 1440, "got")

    def ina_reg(self):
        if self.ina_cfg & 7 != 7:
            return 0
        if self.ina_ptr == 1:
            return max(-8000, min(8000, round(self.ibat() * 0.002 * 100))) & 0xFFFF      # 2 mOhm, 10 uV steps
        if self.ina_ptr == 2:
            return int(self.vbat_mv / 4) << 3 | 2
        return self.ina_cfg

    def i2c_event(self, what):
        r, d = self.r["I2C1"], self.i2c
        if what == "addr":
            if not self.ina or d["addr"] != 0x40:
                r[0x18] = r[0x18] & ~0x8000 | 0x30                                       # no answer, stop
            elif d["rd"]:
                self.ina_val = self.ina_reg()
                d["ev"] = (self.t + 1440, "got")
            else:
                r[0x18] |= 2
        elif what == "sent":
            d["left"] -= 1
            if len(self.ina_wr) == 1:
                self.ina_ptr = self.ina_wr[0]
            if len(self.ina_wr) == 3 and self.ina_ptr == 0:
                self.ina_cfg = self.ina_wr[1] << 8 | self.ina_wr[2]
            if d["left"]:
                r[0x18] |= 2
            elif d["auto"]:
                d["ev"] = (self.t + 160, "stop")
            else:
                r[0x18] |= 0x40
        elif what == "got":
            r[0x24] = self.ina_val >> (8 if d["n"] == 0 else 0) & 255
            d["n"] += 1
            d["left"] -= 1
            r[0x18] |= 4
            if not d["left"]:
                d["ev"] = (self.t + 160, "stop")
        elif what == "stop":
            r[0x18] = r[0x18] & ~0x8000 | 0x20

    # ---- watchdog: 32 kHz clock, new settings take effect a little later, as on the chip ----
    def iwdg_wr(self, r, o, v):
        if o == 0:
            if v == 0xCCCC:
                self.wd_on = True
            self.wd_open = v == 0x5555
            if v in (0xAAAA, 0xCCCC):
                if v == 0xAAAA:
                    self.kicks += 1
                    if self.wd_rlr != 0xFFF:
                        self.max_kick_gap = max(self.max_kick_gap, (self.t - self.kick_t) / MS)
                self.kick_t = self.t
                self.wd_end = self.t + (self.wd_rlr + 1) * (4 << self.wd_pr) * HZ // 32000
        elif not self.wd_open:
            self.err("watchdog settings written while locked")
        else:
            self.wd_load.append((self.t + HZ // 5000, o, v))

    # ---- running ----
    def tick(self):
        t = self.t
        if self.r["RCC"][0x08] & 0xFF != 0x05:
            if self.systick_next:
                self.err("clock is not the undivided 16 MHz oscillator")
        while self.wd_load and t >= self.wd_load[0][0]:
            _, o, v = self.wd_load.pop(0)
            if o == 4:
                self.wd_pr = v & 7
            if o == 8:
                self.wd_rlr = v & 0xFFF
        if self.wd_on and t >= self.wd_end:
            raise Reset("watchdog")
        if self.adc_ev and t >= self.adc_ev[0]:
            e, self.adc_ev = self.adc_ev[1], None
            self.adc_done(e)
        if self.i2c["ev"] and t >= self.i2c["ev"][0]:
            e, self.i2c["ev"] = self.i2c["ev"][1], None
            self.i2c_event(e)
        self.usart_tick()
        if self.in_fault:
            return
        if self.systick_next and t >= self.systick_next:
            self.systick_next += self.ppb[0xE000E014] + 1
            if self.ppb[0xE000E010] & 2:
                self.interrupt(15)
        r = self.r["USART3"]
        if r.get(0, 0) & 0x20 and r[0x1C] & 0x28 and self.ppb.get(0xE000E104, 0) >> 7 & 1:
            self.interrupt(16 + 39)

    def interrupt(self, n):
        u = self.u
        keep = [u.reg_read(x) for x in REGS]
        sp = keep[13] - 32
        u.mem_write(sp, struct.pack("<8I", *[keep[i] for i in (0, 1, 2, 3, 12, 14)], self.pc, keep[16]))
        u.reg_write(UC_ARM_REG_SP, sp)
        u.reg_write(UC_ARM_REG_LR, STUB | 1)
        u.emu_start(self.vec[n] | 1, STUB, count=3000)
        if u.reg_read(UC_ARM_REG_PC) & ~1 != STUB:
            self.err("interrupt %d never returned" % n)
        for x, v in zip(REGS, keep):
            u.reg_write(x, v)
        self.t += 60

    def crash(self):
        """What the chip does on a bad memory access: jump to HardFault"""
        self.in_fault, self.pc = True, self.vec[3] & ~1

    def freeze(self):
        """The main program hangs; interrupts keep running"""
        self.frozen, self.pc = True, STUB

    def run(self, ms, each_ms=None):
        u, end, nxt = self.u, self.t + int(ms * MS), self.t
        while self.t < end:
            try:
                u.emu_start(self.pc | 1, 0xFFFFFFFE, count=SLICE)
                self.pc = u.reg_read(UC_ARM_REG_PC) & ~1
            except UcError as e:
                if self.in_fault:
                    self.err("crash inside the crash handler")
                self.err("program crashed: %s at %08x" % (e, u.reg_read(UC_ARM_REG_PC))) if self.pc != 0xF0000000 else None
                self.crash()
            self.t += CYC
            try:
                self.tick()
            except Reset as e:
                self.reset(str(e))
            if each_ms and self.t >= nxt:
                nxt += MS
                each_ms(self)

    def telemetry(self):
        """Decoded battery frames: (volts, amps, mAh, percent)"""
        b, o, i = bytes(self.tx), [], 0
        while i + 12 <= len(b):
            if b[i] == 0xC8 and b[i + 1] == 10 and b[i + 2] == 8 and crc8(b[i + 2:i + 11]) == b[i + 11]:
                o.append((int.from_bytes(b[i + 3:i + 5], "big") / 10, int.from_bytes(b[i + 5:i + 7], "big") / 10,
                          int.from_bytes(b[i + 7:i + 10], "big"), b[i + 10], self.tx_time[i]))
                i += 12
            else:
                self.err("damaged telemetry")
                i += 1
        return o
