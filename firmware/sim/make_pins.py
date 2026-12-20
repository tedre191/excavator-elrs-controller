"""Writes board_pins.json (net name -> STM32 pin) from a KiCad netlist. Usage: python make_pins.py netlist.net"""
import json
import os
import re
import sys

text = open(sys.argv[1], encoding="utf-8").read()
out = {}
for net in re.split(r"\(net\s", text[text.index("(nets"):])[1:]:
    name = re.search(r'\(name "([^"]+)"', net).group(1).split("/")[-1]
    for node in re.split(r"\(node\s", net)[1:]:
        pin = re.search(r'\(pinfunction "(P[A-D]\d+)', node)
        if '(ref "U4")' in node and pin and "unconnected" not in name:
            out[name] = pin.group(1)
path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "board_pins.json")
json.dump(out, open(path, "w", newline="\n"), indent=1, sort_keys=True)
print(len(out), "pins")
