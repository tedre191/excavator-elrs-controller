"""Compares src/pins.h with the board. Usage: python check_pins.py netlist.net
Make the netlist with: kicad-cli sch export netlist -o netlist.net hardware/excavator.kicad_sch"""
import os
import re
import sys

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Lines such as: #define BUCKET_PWM  GPIOA, 8
text = open(os.path.join(root, "src", "pins.h")).read()
code = {}
for name, port, number in re.findall(r"#define\s+(\w+)\s+GPIO([A-D]),\s*(\d+)", text):
    # LED pins end in _PIN in the code, because LED_RED is already the name of a color
    code[name.replace("_PIN", "")] = "P" + port + number

text = open(sys.argv[1], encoding="utf-8").read()
board = {}
for net in re.split(r"\(net\s", text[text.index("(nets"):])[1:]:
    name = re.search(r'\(name "([^"]+)"', net).group(1).split("/")[-1]
    for node in re.split(r"\(node\s", net)[1:]:
        pin = re.search(r'\(pinfunction "(P[A-D]\d+)', node)
        if '(ref "U4")' in node and pin:
            board[name] = pin.group(1)

wrong = [(name, pin, board.get(name)) for name, pin in code.items() if board.get(name) != pin]
print("%d pins in pins.h, %d differ from the board" % (len(code), len(wrong)), *wrong, sep="\n")
print("On the board but not in pins.h:", sorted(n for n in board if n not in code and "unconnected" not in n))
sys.exit(bool(wrong or not code))
