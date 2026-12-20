#!/bin/sh
# Builds build/excavator.elf, .bin and .hex. From the firmware folder: sh build.sh
set -e
cd "$(dirname "$0")"

GCC=arm-none-eabi-gcc
CPU="-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard"
OPTIONS="-std=c11 -Os -g -ffunction-sections -fdata-sections -ffreestanding"
WARNINGS="-Wall -Wextra -Wshadow -Wconversion -Werror"
ST="-DSTM32G431xx -isystem lib/st/Include -isystem lib/arm/Include"

rm -rf build
mkdir build

# Our code
for file in src/*.c; do
    $GCC $CPU $OPTIONS $ST $WARNINGS -c "$file" -o "build/$(basename "$file" .c).o"
done

# ST's start-up code
$GCC $CPU $OPTIONS $ST -c lib/st/system_stm32g4xx.c -o build/st_system.o
$GCC $CPU -c lib/st/startup_stm32g431xx.s -o build/st_startup.o

$GCC $CPU -T stm32g431rb.ld -nostartfiles --specs=nano.specs --specs=nosys.specs \
    -Wl,--gc-sections -Wl,--fatal-warnings -Wl,-Map=build/excavator.map \
    "$($GCC $CPU -print-file-name=crti.o)" build/*.o -lc -lgcc "$($GCC $CPU -print-file-name=crtn.o)" \
    -o build/excavator.elf

arm-none-eabi-objcopy -O binary build/excavator.elf build/excavator.bin
arm-none-eabi-objcopy -O ihex build/excavator.elf build/excavator.hex
arm-none-eabi-size build/excavator.elf
