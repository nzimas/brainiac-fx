#!/bin/sh
# SPDX-License-Identifier: MIT
# Builds build/jack_test.bin (the program) and build/jack_test_data.bin (an empty data record of the proven size).
# Both are installed together.
# Needs Python 3 and the Arm GNU toolchain 14.2 (arm-none-eabi): on the PATH, or ARM=/its/bin/arm-none-eabi
set -e
cd "$(dirname "$0")"
G=${ARM:-arm-none-eabi}
command -v "$G-gcc" >/dev/null || G="$HOME/arm-gnu-toolchain-14.2/bin/arm-none-eabi"
command -v "$G-gcc" >/dev/null || { echo "no arm-none-eabi-gcc: see the top of build.sh"; exit 1; }
C="-mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard"
mkdir -p build
"$G-gcc" $C -O2 -std=gnu11 -Wall -Wextra -Wno-unused-function -ffreestanding -ffunction-sections -fdata-sections -fno-math-errno \
  -nostartfiles --specs=nano.specs -T link.ld start.S main.c -lm -Wl,--gc-sections -Wl,--no-warn-rwx-segments \
  -Wl,-Map,build/app.map -o build/app.elf
"$G-objcopy" -O binary -j .text build/app.elf build/app.bin
"$G-size" build/app.elf
python3 ../../tools/brains_pack.py build/app.bin build/jack_test.bin
python3 ../../tools/empty_data.py build/jack_test_data.bin
