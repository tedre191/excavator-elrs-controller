"""Test scenarios for the real firmware file. Run with: sh sim/run.sh"""
import multiprocessing
import sys
import time
import traceback

from chip import MOTORS, MS, Sim

CH = {"BUCKET": 0, "STICK": 1, "THUMB": 2, "BOOM": 3, "COUPLER": 4, "SWING": 5, "RTRACK": 6, "LTRACK": 7, "LIGHTS": 8}
OFFSET = {"STICK": 4, "THUMB": -2, "RTRACK": -2, "LTRACK": 1}       # output offsets in the EdgeTX model


class T:
    def __init__(self):
        self.bad, self.n, self.notes = [], 0, []

    def ok(self, cond, msg):
        self.n += 1
        if not cond:
            self.bad.append(msg)

    def near(self, v, want, tol, msg):
        self.ok(abs(v - want) <= tol, "%s: %.3f, expected %.3f" % (msg, v, want))

    def note(self, s):
        self.notes.append(s)


def stick(s, **kw):
    for k, v in kw.items():
        s.radio.pct[CH[k]] = max(-100, min(100, v + OFFSET.get(k, 0)))


def start(s, **kw):
    """Power up, radio on, sticks centred"""
    stick(s, **{m: 0 for m in MOTORS})
    s.radio.on = True
    s.run(kw.get("ms", 150))


def expected(s, m):
    """Motor speed the stick should give: 8 % deadband, then a straight line to 100 %"""
    v = s.radio.pct[CH[m]]
    return 0 if abs(v) <= 8 else (abs(v) - 8) / 92 * (1 if v > 0 else -1)


def follows(t, s, *names):
    for m in names:
        t.near(s.speed(m), expected(s, m), 0.01, "%s at %d %%" % (m, s.radio.pct[CH[m]]))


def off(s):
    return not any(s.out)


def power_up_without_radio(t):
    s = Sim()
    seen = set()
    s.run(1200, lambda s: seen.add(s.led()))
    t.ok(not s.ever_ran and not s.awake, "motors must stay off without a radio")
    t.ok(seen <= {"", "B"} and "B" in seen, "LED should blink blue, saw %s" % seen)
    t.ok(s.pwm("COUPLER_SERVO")[2] == 0, "servo must get no pulses yet")
    t.ok(s.level("BUZZER") == 0 and s.level("LIGHTS") == 0, "buzzer and lights off")
    return s


def every_motor_both_ways(t):
    s = Sim()
    start(s)
    t.ok(s.awake and off(s), "linked: drivers awake, motors still")
    t.ok(s.led() == "G", "LED green, is %r" % s.led())
    for m in MOTORS:
        for v in (100, -100):
            stick(s, **{m: v})
            s.run(230)                           # a full reversal ramps down and up again: 200 ms
            follows(t, s, m)
            t.ok(s.speed(m) * v > 0, "%s direction" % m)
            t.ok(all(x == 0 for n, x in zip(MOTORS, s.out) if n != m), "only %s may move, got %s" % (m, s.out))
        stick(s, **{m: 0})
        s.run(130)
        t.ok(off(s), "%s stops at neutral" % m)
    stick(s, BUCKET=54)
    s.run(130)
    t.near(s.speed("BUCKET"), 0.5, 0.01, "bucket at 54 % stick")
    t.near(1 / s.pwm("BUCKET_PWM")[1], 20000, 1, "PWM frequency")
    stick(s, **{m: 100 for m in MOTORS})
    s.run(150)
    follows(t, s, *MOTORS)
    stick(s, **{m: -100 for m in MOTORS})
    s.run(250)
    follows(t, s, *MOTORS)
    return s


def coupler_and_lights(t):
    s = Sim()
    start(s)
    for v, us in ((0, 1500), (100, 2000), (-100, 1000)):
        stick(s, COUPLER=v)
        s.run(30)
        _, period, w = s.pwm("COUPLER_SERVO")
        t.near(w, us, 1.5, "servo pulse")
        t.near(period * 1000, 20, 0.01, "servo period")
    t.ok(s.level("LIGHTS") == 0, "lights off")
    stick(s, LIGHTS=100)
    s.run(20)
    t.ok(s.level("LIGHTS") == 1, "lights on")
    return s


def stick_held_at_power_up(t):
    s = Sim()
    stick(s, BUCKET=100, STICK=0)
    s.radio.on = True
    s.run(400)
    t.ok(not s.ever_ran, "a held stick must not move anything")
    stick(s, STICK=100)
    s.run(130)
    t.ok(s.speed("STICK") == 1 and s.speed("BUCKET") == 0, "the other sticks work")
    stick(s, BUCKET=0)
    s.run(20)
    stick(s, BUCKET=100)
    s.run(130)
    t.ok(s.speed("BUCKET") == 1, "works after passing neutral")
    return s


def signal_lost(t):
    s = Sim()
    start(s)
    stick(s, BOOM=100, LTRACK=-100, COUPLER=100)
    s.run(200)
    s.radio.on = False
    s.run(5)                                     # last frame finishes
    t0 = s.ms()
    s.run(400)
    stop = max(s.last_run[3], s.last_run[6])
    t.ok(off(s) and not s.awake, "motors stopped, drivers asleep")
    t.ok(290 < stop - t0 + 5 <= 310, "stopped %.0f ms after the last frame" % (stop - t0 + 5))
    t.note("motors off %.0f ms after the signal stops" % (stop - t0 + 5))
    t.near(s.pwm("COUPLER_SERVO")[2], 2000, 1.5, "coupler holds its position")
    s.radio.on = True
    s.run(200)
    t.ok(off(s), "sticks still held: no movement when the signal returns")
    stick(s, BOOM=0, LTRACK=0)
    s.run(20)
    stick(s, BOOM=100)
    s.run(130)
    t.ok(s.speed("BOOM") == 1, "works again after neutral")
    s.radio.lq = 0                               # receiver keeps sending but reports a dead link
    s.run(230)
    t.ok(off(s) and not s.awake, "0 % link quality stops the motors")
    return s


def jammed_motor(t):
    s = Sim()
    start(s)
    stick(s, BUCKET=100, SWING=100)
    s.run(150)
    s.load_ma[0] = 1900
    t0 = s.ms()
    s.run(700)
    t.ok(s.speed("BUCKET") == 0, "jammed bucket stops")
    t.ok(490 <= s.last_run[0] - t0 <= 520, "bucket stopped after %.0f ms" % (s.last_run[0] - t0))
    t.note("jammed motor off after %.0f ms" % (s.last_run[0] - t0))
    t.ok(s.speed("SWING") == 1, "swing keeps going")
    t.ok("R" in s.led() and "B" in s.led(), "LED purple, is %r" % s.led())
    s.load_ma[0] = 300
    stick(s, BUCKET=-100)
    s.run(130)
    t.ok(s.speed("BUCKET") == -1, "may back out")
    s.load_ma[0] = 1400                          # heavy digging, under the limit
    s.run(900)
    t.ok(s.speed("BUCKET") == -1, "heavy load under the limit is allowed")
    return s


def each_current_input_belongs_to_its_motor(t):
    s = Sim()
    start(s)
    for i, m in enumerate(MOTORS):
        stick(s, **{n: 100 for n in MOTORS})
        s.load_ma = [300] * 7
        s.run(150)
        s.load_ma[i] = 2900
        s.run(620)
        stopped = [n for n, x in zip(MOTORS, s.out) if x == 0]
        t.ok(stopped == [m], "jam on %s stopped %s" % (m, stopped))
        stick(s, **{n: 0 for n in MOTORS})
        s.run(150)
    return s


def battery_runs_down(t):
    s = Sim()
    start(s)
    stick(s, LTRACK=100)
    s.run(300)
    s.vbat_mv = 10300
    s.run(2300)
    t.ok(s.speed("LTRACK") == 1, "low battery only warns")
    t.ok(s.led() == "RG", "LED yellow, is %r" % s.led())
    s.vbat_mv = 9700
    s.run(1500)
    s.vbat_mv = 10400                            # short sag
    s.run(1500)
    s.vbat_mv = 9700
    s.run(2500)
    t.ok(s.speed("LTRACK") == 1, "a sag under 3 s does not cut off")
    s.run(700)
    t.ok(off(s) and not s.awake, "empty battery stops the motors")
    s.vbat_mv = 11000
    stick(s, LTRACK=0)
    s.run(300)
    stick(s, LTRACK=100)
    s.run(300)
    t.ok(off(s), "stays off when the voltage recovers")
    return s


def low_battery_warning_stays(t):
    s = Sim()
    start(s)
    s.vbat_mv = 10300
    s.run(2300)
    s.vbat_mv = 11500
    leds, beeps = set(), []
    s.run(4000, lambda s: (leds.add(s.led()), beeps.append(s.level("BUZZER"))))
    t.ok(leds == {"RG"} and any(beeps), "still yellow and beeping after the voltage recovers, saw %s" % leds)
    stick(s, LTRACK=100)
    s.run(200)
    t.ok(s.speed("LTRACK") == 1, "it only warns")
    return s


def usb_power_only(t):
    s = Sim()
    s.vbat_mv, s.fault = 300, True               # the drivers report that they have no power
    start(s, ms=1500)
    leds = set()
    s.run(2500, lambda s: leds.add(s.led()))
    t.ok(not s.ever_ran and not s.awake and leds == {"", "RG"}, "no battery: no motors, no false fault, saw %s" % leds)
    return s


def short_circuit(t):
    s = Sim()
    start(s)
    stick(s, STICK=100)
    s.run(150)
    t0 = s.ms()
    s.run(200, lambda s: setattr(s, "fault", s.ms() % 3 < 2))       # reports for 2 ms, then tries again
    t.ok(off(s) and s.led() == "R" and s.last_run[1] - t0 < 60, "a flickering fault line stops the motors")
    return s


def rippling_jam(t):
    s = Sim(seed=3)
    start(s)
    stick(s, BUCKET=100)
    s.run(150)
    s.run(1500, lambda s: s.load_ma.__setitem__(0, 1900 + s.rnd.uniform(-600, 600)))
    t.ok(s.speed("BUCKET") == 0, "a jam with a rippling current is noticed")
    return s


def everything_at_once(t, seed=1):
    """Random trouble of every kind together, judged by a few simple rules"""
    s = Sim(seed=seed)
    r = s.rnd
    s.radio.on = True
    s.run(5)                                     # the watchdog must be running before trouble starts
    broken, last_frame, before = {}, [0], [list(s.out)]

    def rule(name, good):
        if not good:
            broken.setdefault(name, round(s.ms()))

    def look(s):
        if s.radio.on:
            last_frame[0] = s.ms()
        if s.ms() - last_frame[0] > 330:
            rule("moving without a radio", off(s) and not s.awake)
        for new, old in zip(s.out, before[0]):
            rule("reversed without stopping", new * old >= 0)
            rule("sudden start", abs(new) - abs(old) < 0.06)
        before[0] = list(s.out)

    for _ in range(60):
        what = r.choice(["stick"] * 8 + ["radio", "battery", "sensor", "fault", "load", "load", "quality", "noise", "bus", "freeze", "crash"])
        if what == "stick":
            stick(s, **{r.choice(MOTORS): r.choice([-100, -50, -9, 0, 0, 9, 50, 100])})
        elif what == "radio":
            s.radio.on = r.random() < .7
        elif what == "battery":
            s.vbat_mv = r.choice([0, 5900, 6100, 9000, 10400, 11800, 12600])
        elif what == "sensor":
            s.ina = r.random() < .7
        elif what == "fault":
            s.fault = r.random() < .3
        elif what == "load":
            s.load_ma[r.randrange(7)] = r.choice([0, 300, 900, 1600, 2900, 3500])
        elif what == "quality":
            s.radio.lq = r.choice([0, 1, 100])
        elif what == "noise":
            s.radio.noise, s.radio.bad = r.choice([0, .02]), r.choice([0, .5])
        elif what == "bus":
            s.sda_stuck = r.choice([0, 3, 8])
        elif what == "freeze":
            s.freeze()
        elif not s.in_fault:
            s.pc = 0xF0000000
        s.run(r.choice([3, 20, 80, 250]), look)
    t.ok(not broken, "seed %d broke a rule: %s" % (seed, broken))

    s.fault, s.ina, s.sda_stuck, s.load_ma = False, True, 0, [300] * 7
    s.radio.on, s.radio.lq, s.radio.noise, s.radio.bad = True, 100, 0, 0
    stick(s, **{m: 0 for m in MOTORS})
    s.vbat_mv = 0                                # a new battery also clears an empty one
    s.run(2500)
    s.vbat_mv = 11800
    s.run(1300)
    stick(s, SWING=100)
    s.run(200)
    t.ok(s.speed("SWING") == 1 and s.led() == "G", "seed %d: works again afterwards, LED %s" % (seed, s.led()))
    return s


def battery_telemetry(t):
    s = Sim()
    start(s)
    stick(s, BOOM=100, SWING=100)
    s.load_ma[3], s.load_ma[4] = 2000, 500
    s.vbat_mv = 11460
    s.run(6000)
    f = s.telemetry()
    v, a, mah, pc, _ = f[-1]
    t.near(v, 11.5, 0.051, "volts")
    t.near(a, 2.56, 0.1, "amps")
    t.near(mah, 4, 1, "mAh after 6 s at 2.56 A")
    t.near(pc, 50, 1, "percent")
    gaps = [b[4] - a_[4] for a_, b in zip(f, f[1:])]
    t.ok(195 <= min(gaps) and max(gaps) <= 206, "every 200 ms, got %.0f to %.0f" % (min(gaps), max(gaps)))
    t.note("radio shows %.1f V, %.1f A, %d mAh, %d %%" % (v, a, mah, pc))
    return s


def battery_sensor_dead(t):
    s = Sim()
    s.ina = False
    start(s)
    stick(s, RTRACK=100)
    s.run(300)
    follows(t, s, "RTRACK")
    t.ok(s.led() == "RG", "LED yellow, is %r" % s.led())
    t.ok(not s.tx, "no invented telemetry")
    s.ina = True
    s.run(400)
    t.ok(s.led() == "G" and s.telemetry(), "recovers when the sensor answers")
    s.sda_stuck = -1                             # bus held low for good, then the radio drops out
    s.run(700)
    follows(t, s, "RTRACK")
    t.ok(s.led() == "RG", "stuck bus: LED yellow")
    s.radio.on = False
    t0 = s.ms()
    s.run(400)
    t.ok(off(s) and s.last_run[5] - t0 < 312, "signal-loss stop still on time with a stuck bus")
    s.sda_stuck = 5
    s.run(700)
    n = len(s.telemetry())
    s.run(500)
    t.ok(s.sda_stuck == 0 and len(s.telemetry()) > n, "clock pulses free a stuck bus")
    return s


def driver_fault(t):
    s = Sim()
    start(s)
    stick(s, STICK=100)
    s.run(150)
    s.fault = True
    t0 = s.ms()
    s.run(50)
    t.ok(off(s) and not s.awake, "all stop on a driver fault")
    t.ok(s.last_run[1] - t0 < 15, "within 15 ms")
    t.ok(s.led() == "R", "LED red, is %r" % s.led())
    s.fault = False
    s.run(1200)
    t.ok(s.awake and off(s), "drivers back, motor waits for neutral")
    stick(s, STICK=0)
    s.run(30)
    stick(s, STICK=-100)
    s.run(130)
    follows(t, s, "STICK")
    return s


def noisy_radio(t):
    s = Sim(seed=7)
    start(s)
    stick(s, THUMB=50)
    s.run(150)
    want = s.speed("THUMB")
    s.radio.bad, s.radio.noise = 0.4, 0.02       # 40 % damaged frames plus random bytes in between
    wrong = []
    s.run(5000, lambda s: wrong.append(list(s.out)) if s.speed("THUMB") != want or sum(map(bool, s.out)) != 1 else None)
    t.ok(want > 0 and not wrong, "damaged frames never change a motor, %d wrong" % len(wrong))
    s.radio.on, s.radio.noise = False, 1.0       # nothing but noise
    s.run(1500)
    t.ok(off(s) and not s.awake, "pure noise does not count as a signal")
    return s


def program_hangs(t):
    s = Sim()
    start(s)
    stick(s, SWING=100)
    s.run(300)
    s.freeze()
    t0 = s.ms()
    s.run(250)
    t.ok(len(s.resets) == 1 and s.resets[0][1] == "watchdog", "watchdog restarts the chip: %s" % s.resets)
    t.ok(s.last_run[4] - t0 < 110, "swing off after %.0f ms" % (s.last_run[4] - t0))
    t.note("frozen program: motors off after %.0f ms" % (s.last_run[4] - t0))
    s.run(300)
    t.ok(off(s), "stick still held: stays off after the restart")
    stick(s, SWING=0)
    s.run(30)
    stick(s, SWING=100)
    s.run(130)
    t.ok(s.speed("SWING") == 1, "works again after neutral")
    return s


def program_crashes(t):
    s = Sim()
    start(s)
    stick(s, SWING=100)
    s.run(300)
    s.pc = 0xF0000000                            # jump into nowhere
    t0 = s.ms()
    s.run(1)
    t.ok(not s.awake, "drivers asleep at once")
    t.note("crash: motors off after %.2f ms" % (s.last_run[4] - t0))
    s.run(250)
    t.ok(len(s.resets) == 1, "then the watchdog restarts the chip")
    return s


def started_from_usb_bootloader(t):
    s = Sim(handover=True)
    start(s, ms=300)
    stick(s, BUCKET=100)
    s.run(130)
    t.ok(s.speed("BUCKET") == 1, "runs with the clock settings a bootloader leaves behind")
    return s


def current_measurement_dead(t):
    s = Sim()
    s.adc_dead = True
    start(s)
    stick(s, BUCKET=100)
    s.run(300)
    t.ok(not s.ever_ran and s.led() == "R", "no jam protection: motors stay off, LED red")
    return s


def random_driving(t):
    s = Sim(seed=99)
    start(s)
    bad = []

    def look(s):
        bad.append(1) if any(abs(x) > 1 for x in s.out) else None
    for _ in range(60):
        m = s.rnd.choice(MOTORS)
        stick(s, **{m: s.rnd.choice([-100, -60, -20, 0, 20, 60, 100])})
        s.radio.period_ms = s.rnd.choice([2, 4, 10, 20])
        s.run(s.rnd.choice([7, 40, 160]), look)
    s.run(250)
    follows(t, s, *MOTORS)

    return s


TESTS = [power_up_without_radio, every_motor_both_ways, coupler_and_lights, stick_held_at_power_up, signal_lost,
         jammed_motor, each_current_input_belongs_to_its_motor, battery_runs_down, battery_telemetry,
         low_battery_warning_stays, usb_power_only, short_circuit, rippling_jam,
         battery_sensor_dead, driver_fault, noisy_radio, program_hangs, program_crashes,
         started_from_usb_bootloader, current_measurement_dead, random_driving]
CHAOS_RUNS = 10


def one(name):
    t, t0 = T(), time.time()
    try:
        if name.startswith("everything_at_once "):
            s = everything_at_once(t, int(name.split()[1]))
        else:
            s = globals()[name](t)
        t.ok(not s.errors, "chip model complains: " + "; ".join(s.errors))
        if not name.startswith(("program_", "everything")):
            t.ok(not s.resets, "unexpected restart: %s" % s.resets)
            t.ok(s.max_kick_gap < 20, "watchdog fed every %.1f ms at worst" % s.max_kick_gap)
        info = "%.1f s simulated, watchdog gap %.1f ms" % (s.t / MS / 1000, s.max_kick_gap)
    except Exception:
        t.ok(False, traceback.format_exc())
        info = ""
    return name, t.n, t.bad, t.notes, info, time.time() - t0


if __name__ == "__main__":
    names = [f.__name__ for f in TESTS if len(sys.argv) < 2 or f.__name__ in sys.argv[1:]]
    chaos = int(sys.argv[2]) if sys.argv[1:2] == ["everything_at_once"] and len(sys.argv) > 2 else CHAOS_RUNS
    if len(sys.argv) < 2 or sys.argv[1] == "everything_at_once":
        names += ["everything_at_once %d" % (i + 1) for i in range(chaos)]
    checks = failed = 0
    with multiprocessing.Pool() as pool:
        for name, n, bad, notes, info, sec in pool.imap(one, names, 1):
            checks, failed = checks + n, failed + len(bad)
            print("%-4s %-42s %s" % ("FAIL" if bad else "ok", name.replace("_", " "), info))
            for x in notes:
                print("       " + x)
            for x in bad:
                print("     ! " + x)
    print("%d scenarios, %d checks, %d failed" % (len(names), checks, failed))
    sys.exit(bool(failed))
