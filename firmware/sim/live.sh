#!/bin/sh
# Builds the firmware and opens the live view on http://localhost:8765. Stop it with Ctrl+C.
set -e
cd "$(dirname "$(dirname "$(readlink -f "$0")")")"
sh build.sh > /dev/null
export PYTHONDONTWRITEBYTECODE=1
exec ~/.venvs/fwsim/bin/python sim/live.py
