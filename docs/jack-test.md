# Jack test

## Use
1. Switch on. The screen says OUT 1 / MODEL. Put a cable from OUT 1 to MODEL. It finds the cable and starts by itself.
   About 10 seconds. The tones go out of OUT 1 only, up to full level; OUT 2 is silent.
2. Six results. RIGHT button: next. LEFT button: back.
3. The screen says OUT 1 / LEVEL. Move the cable. Same again.
4. HEAR / MODEL: what is plugged into MODEL comes out of both outputs. LEFT button: start again.

RIGHT button while it waits for a cable: skip that jack. CABLE / OUT: the cable came out during a test, or OUT 1 is
still in MODEL when listening should begin. TOO / LOUD: the input clips. ERR and a number: something failed, ERR8 = the
converters do not keep step.

## Results
| Screen | Meaning |
|---|---|
| TOP | where treble has dropped 3 dB against 1 kHz. 20K+ = not before 20 kHz |
| 10K | dB at 10 kHz against 1 kHz |
| NOISE | dB, noise up to 20 kHz against the loudest clean sine the jack takes |
| CLIP | part of the full output level at which distortion passes 1 % or the converter's range ends. NONE = never |
| REST | where the jack sits in silence. 50 % = the middle, equal room both ways |
| GAIN | what is read for what is sent, both as parts of full scale. Minus = upside down |

**Results are for the loop: output, cable and jack together.** The output has its own treble loss, noise and distortion,
and full output level need not be as loud as other modules get. Good figures mean both are good. Bad ones do not say which
of the two is to blame, but a difference between MODEL and LEVEL is the jacks' own.
CLIP NONE means only that OUT 1 is not loud enough to overdrive the jack.
Levels are not in volts; nobody has measured the output with a meter.

## Measured on one module, 2026-12-29
| | MODEL | LEVEL |
|---|---|---|
| TOP | 5K | 5K |
| 10K | -7.1 | -6.9 |
| NOISE | -63 | -38 |
| CLIP | 61 % | 9 % |
| REST | 50 % | 91 % |
| GAIN | 1.62 | not read |

- MODEL: centred, right way up. 0.61 x 1.62 = 0.99: it clips where the converter's range ends, not earlier.
- LEVEL: rests near one end, clips almost at once. About 15 dB of its worse noise is the small room, about 10 dB is real.
- Treble loss is the same on both, so it is either the same filter on both jacks or the output's. Not separated yet.

## What was expected of LEVEL (confirmed by the figures above)
Stock's default scaling (value = offset + slope x reading, reading -1 .. 1):
- MODEL 0.025 - 1.03 x: zero is in the middle. Good for audio.
- LEVEL 0.49 - 0.6 x: zero is at x = 0.82, near one end. About a tenth of the range is left on one side.

So LEVEL looks made for 0 V and up, not bipolar. As audio it would clip early on one side. REST and CLIP will show it.
This was read from numbers in the stock program, before the measurement.

## Checked on the Mac (`test.sh`)
Known treble loss, noise, clipping, rest position, gain and polarity: found within 0.1 dB, 0.6 dB, 4 %, 0.2 % and 1 %.
Also: no cable, wrong jack, cable pulled out, feedback guard, listening, clock figures, converters out of step.
Not checked until it runs on a module: the chip's real behaviour, the processor load, and the sound.

Sources: ST DS12556 (datasheet), ES0392 (errata), ST's stm32h7xx driver headers.
