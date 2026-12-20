#!/bin/sh
# Builds the firmware, then runs it on the simulated chip. Usage: sh sim/run.sh [test name ...]
# Once: python3 -m venv ~/.venvs/fwsim && ~/.venvs/fwsim/bin/pip install unicorn
set -e
cd "$(dirname "$(dirname "$(readlink -f "$0")")")"
sh build.sh > /dev/null
PYTHONDONTWRITEBYTECODE=1 ~/.venvs/fwsim/bin/python sim/test_sim.py "$@"
