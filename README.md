<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/assets/logo-dark.svg"><img src="docs/assets/logo-light.svg" alt="BRAINIAC FX" width="680"></picture></p>

# BRAINIAC FX

A firmware that turns the **Behringer BRAINS** Eurorack module into an effects processor. Plug a sound into MODEL. Build a chain
of up to four effects that cut, shuffle, crush and distort it, connect them anew with one press, and put a reverb after it all.

**Website, manual, demos and browser installer: <https://nzimas.github.io/brainiac-fx/>**

For a sound source instead, there is [BRAINIAC](https://github.com/nzimas/brainiac), the synthesizer firmware for the same module.

<p align="center"><img src="docs/assets/screen-chain.png" alt="The module's screen: four effects and their connections" width="480"></p>

- **Left button:** the next tab: CANVAS, BALANCE, REVERB. A light shows which one is open.
- In CANVAS, **hold left and click right:** one more effect. After four, an empty canvas.
- In CANVAS, **right button:** new settings. **Held:** new connections.
- **The four large knobs** move settings all over the chain in CANVAS, the dry/wet of each effect in BALANCE, and MIX, DECAY,
  DAMP and SIZE in REVERB.
- TRIG takes a clock, V/OCT transposes, the other CV jacks follow their knobs.

Effects: CUT, SHUFFLE, STUTTER, SCRUB, SPLICE, DIST, BENT, CRUSH, TEAR, GRIND, FLIP, MONSTER, ECHO.

## Installing

Open the [install page](https://nzimas.github.io/brainiac-fx/install.html) in Chrome, Edge or Opera on a computer. Put the module in
update mode: connect it by USB, then hold both buttons while you switch the rack on.

The module's loader is never written, so an interrupted install can always be run again. The module holds one firmware at a time:
BRAINIAC FX replaces BRAINIAC, and the other way round.

### Installing from the command line

On macOS, with Python 3 and nothing else. This rehearses on a simulated module:

```bash
python3 tools/brains_install.py docs/firmware/brainiac_fx_data.bin docs/firmware/brainiac_fx.bin
```

This erases and writes the real one, which must be in update mode:

```bash
python3 tools/brains_install.py docs/firmware/brainiac_fx_data.bin docs/firmware/brainiac_fx.bin --write
```

If it does not find the module, add its port after `--write`: `/dev/cu.usbmodem` and what follows.

## Building

Needs Python 3 and the [Arm GNU toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) 14.2
(`arm-none-eabi`), on the PATH or named by `ARM=/its/bin/arm-none-eabi`.

```bash
firmware/fx/build.sh
```

This makes `firmware/fx/build/fx.bin`, the program, and `fx_data.bin`, an empty data record: the module's updater wants both.
The tests run on the computer and need a C++20 compiler:

```bash
firmware/fx/test.sh
```

```bash
python3 tests/installer.py docs/firmware/brainiac_fx_data.bin docs/firmware/brainiac_fx.bin
```

- `firmware/fx/`: the firmware. `chop.h` and `wreck.h` hold the effects, `reverb.h` the reverb, `chain.h` joins them, `main.cpp`
  runs the module, `sim.cpp` is a pretend one.
- `firmware/jack_test/`: measures MODEL and LEVEL as audio inputs. [`docs/jack-test.md`](docs/jack-test.md) has the figures.
- [`docs/wiring.md`](docs/wiring.md): how the module's knobs, jacks, lights, screen and sound are connected.

## Disclaimer

BRAINIAC FX is an unofficial firmware. It is not made, endorsed or supported by Behringer. Installing it replaces the
firmware that is on the module and may void any warranty that applies to your device. The software is provided "as is", without
warranty of any kind, express or implied. In no event shall the authors be liable for any claim, damages or other
liability arising from its use. You install and use it entirely at your own risk. Behringer and BRAINS are trademarks
of their owner, used only to say which device BRAINIAC FX runs on.

## Licence

MIT. Other people's parts are in [CREDITS.md](CREDITS.md).

BRAINIAC FX is by Nuno Zimas.
