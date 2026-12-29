#!/bin/sh
# SPDX-License-Identifier: MIT
# Builds build/fx.bin (the program) and build/fx_data.bin (an empty data record of the proven size). Both go in together.
# Needs Python 3 and the Arm GNU toolchain 14.2 (arm-none-eabi): on the PATH, or ARM=/its/bin/arm-none-eabi
set -e
cd "$(dirname "$0")"
G=${ARM:-arm-none-eabi}
command -v "$G-gcc" >/dev/null || G="$HOME/arm-gnu-toolchain-14.2/bin/arm-none-eabi"
command -v "$G-gcc" >/dev/null || { echo "no arm-none-eabi-gcc: see the top of build.sh"; exit 1; }
C="-mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard"
mkdir -p build
"$G-g++" $C -O2 -std=gnu++20 -Wall -Wextra -Wdouble-promotion -Wno-unused-function -ffunction-sections -fdata-sections \
  -fno-math-errno -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-use-cxa-atexit -nostartfiles \
  --specs=nosys.specs -T link.ld ../jack_test/start.S main.cpp -lm -Wl,--gc-sections \
  -Wl,--no-warnings -Wl,-Map,build/app.map -o build/app.elf
"$G-objcopy" -O binary -j .text build/app.elf build/app.bin
"$G-size" -A build/app.elf | grep -E "text|big|bss|init"
python3 ../../tools/brains_pack.py build/app.bin build/fx.bin
python3 ../../tools/empty_data.py build/fx_data.bin
