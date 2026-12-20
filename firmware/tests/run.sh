#!/bin/sh
# Tests the logic on any PC with gcc (here: WSL Ubuntu). From the firmware folder: sh tests/run.sh
set -e
gcc -std=c11 -g -Wall -Wextra -Wshadow -Werror -fsanitize=address,undefined \
    -o /tmp/excavator_test tests/*.c src/crsf.c src/control.c
/tmp/excavator_test
