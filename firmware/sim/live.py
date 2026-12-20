"""Live view of the simulated excavator at http://localhost:8765

The real firmware file runs here; the page only moves the sticks and draws the result.
Start it with: sh sim/live.sh"""
import json
import os
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import chip
from chip import MOTORS, Sim

PORT = 8765
STEP_MS = 10

# Lets every instruction take 4 times as long as on the real chip, so a PC can keep up with real time.
# The firmware is idle most of the time, so nothing else changes. The tests do not use this.
chip.CYC *= 4

lock = threading.Lock()
wanted = {"sticks": [0.0] * 9, "radio": False, "jam": [False] * 7, "battery_v": 11.8,
          "sensor_dead": False, "fault": False}
action = None
state = {}
last_seen = 0.0


def apply(s):
    """Copies what the page asked for into the simulated world"""
    s.radio.pct[:9] = wanted["sticks"]
    s.radio.on = wanted["radio"]
    s.load_ma = [2900 if jam else 300 for jam in wanted["jam"]]
    s.vbat_mv = wanted["battery_v"] * 1000
    s.ina = not wanted["sensor_dead"]
    s.fault = wanted["fault"]


def snapshot(s, speed_factor):
    battery = None
    if s.telemetry_last and s.ms() - s.telemetry_last[4] < 1000:
        battery = s.telemetry_last[:4]
    return {
        "time_s": s.ms() / 1000,
        "speed_factor": speed_factor,
        "motors": [{"name": m, "speed": v, "ma": s.load_ma[i] if v else 0} for i, (m, v) in enumerate(zip(MOTORS, s.out))],
        "awake": s.awake,
        "servo_us": s.pwm("COUPLER_SERVO")[2],
        "led": s.led(),
        "buzzer": s.level("BUZZER") == 1,
        "lights": s.level("LIGHTS") == 1,
        "telemetry": battery,
        "restarts": len(s.resets),
        "problems": s.errors[-3:],
    }


def simulate():
    global action, state
    s = Sim()
    s.telemetry_last = None
    sim_start, real_start = s.ms(), time.time()
    while True:
        if time.time() - last_seen > 3:                  # nobody is watching
            time.sleep(0.1)
            sim_start, real_start = s.ms(), time.time()
            continue
        with lock:
            apply(s)
            todo, action = action, None
        if todo == "power_cycle":
            s = Sim()
            s.telemetry_last = None
            with lock:
                apply(s)
            sim_start, real_start = s.ms(), time.time()
        elif todo == "freeze":
            s.freeze()
        elif todo == "crash":
            s.pc = 0xF0000000

        s.run(STEP_MS)
        if len(s.tx) >= 12:
            frames = s.telemetry()
            if frames:
                s.telemetry_last = frames[-1]
                s.tx.clear()
                s.tx_time.clear()

        sim_s, real_s = (s.ms() - sim_start) / 1000, time.time() - real_start
        if sim_s > real_s:
            time.sleep(sim_s - real_s)
        view = snapshot(s, sim_s / max(real_s, sim_s, 0.001))
        with lock:
            state = view
        if real_s > 5:
            sim_start, real_start = s.ms(), time.time()


def number(value, low, high):
    return max(low, min(high, float(value)))


def update(message):
    global action
    with lock:
        if "sticks" in message:
            wanted["sticks"] = [number(v, -100, 100) for v in message["sticks"]][:9]
            wanted["sticks"] += [0.0] * (9 - len(wanted["sticks"]))
        if "jam" in message:
            wanted["jam"] = ([bool(v) for v in message["jam"]] + [False] * 7)[:7]
        if "battery_v" in message:
            wanted["battery_v"] = number(message["battery_v"], 0, 13)
        for key in ("radio", "sensor_dead", "fault"):
            if key in message:
                wanted[key] = bool(message[key])
        if message.get("action") in ("power_cycle", "freeze", "crash"):
            action = message["action"]


class Page(BaseHTTPRequestHandler):
    def reply(self, body, kind):
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path != "/":
            return self.send_error(404)
        here = os.path.dirname(os.path.abspath(__file__))
        self.reply(open(os.path.join(here, "live.html"), "rb").read(), "text/html; charset=utf-8")

    def do_POST(self):
        """The page sends its controls and gets the current state back"""
        global last_seen
        if self.path != "/state" or self.headers.get("Content-Type") != "application/json":
            return self.send_error(404)
        try:
            size = min(int(self.headers.get("Content-Length", 0)), 10000)
            update(json.loads(self.rfile.read(size) or b"{}"))
        except (ValueError, TypeError, AttributeError):
            return self.send_error(400)
        last_seen = time.time()
        with lock:
            body = json.dumps(state).encode()
        self.reply(body, "application/json")

    def log_message(self, *args):
        pass


if __name__ == "__main__":
    threading.Thread(target=simulate, daemon=True).start()
    print("Open http://localhost:%d" % PORT, flush=True)
    ThreadingHTTPServer(("127.0.0.1", PORT), Page).serve_forever()
