# Brains wiring map

Copied from [BRAINIAC](https://github.com/nzimas/brainiac).

What BRAINIAC knows of the module, learnt from how its stock 1.0.3 program sets the chip up. BRAINIAC uses all of it.

## Clocks
- Crystal 8 MHz. CPU 400 MHz: PLL1 M4 N400 P2, voltage scale 1.
- Audio clock: PLL2 M7 N301 P2 = 172 MHz to SPI1/2/3; divider 7 gives MCLK 24.571 MHz.
- Real sample rate with stock's settings 95,982 Hz (nominal 96 kHz). BRAINIAC sets PLL2 and the divider for 88.2 kHz (`firmware/brains/main.c`).

## Audio out (stereo DAC, no control bus found) - proven: tone heard on the module, 2026-12-28
- Proven format: the 16-bit sample repeated in both halves of each 32-bit slot (`firmware/tone_test`).
- Proven: OUT 1 = left sample (first of each pair), OUT 2 = right sample.
- I2S3 master transmit, MCLK on: PC7 MCLK, PC10 bit clock, PC12 data, PA15 left/right. All AF6.
- 32-bit slots, left-justified mode (I2SSTD = 01). Stock sends each sample as a 16-bit value sign-extended
  to 32 bits, so the DAC appears to want 16-bit right-justified data.
- Stock: DMA2 stream 1 (request 62), circular, 48 words = 2 halves of 12 stereo frames.

## Knobs (ADC, 16-bit)
| Control | Pin | ADC input |
|---|---|---|
| FREQ | PA2 | ADC1 ch 14 |
| HARMONICS | PC2_C | ADC3 ch 0 |
| TIMBRE | PC0 | ADC1 ch 10 |
| MORPH | PA0 | ADC1 ch 16 |
| TIMBRE attenuverter | PC1 | ADC1 ch 11 |
| FM attenuverter | PA3 | ADC1 ch 15 |
| MORPH attenuverter | PA1 | ADC1 ch 17 |

## CV jacks (ADC, centred on 32768)
| Jack | Pin | ADC input |
|---|---|---|
| MODEL | PA4 | ADC1 ch 18 |
| V/OCT | PA5 | ADC2 ch 19 |
| FM | PC4 | ADC1 ch 4 |
| HARMONICS | PA6 | ADC1 ch 3 |
| TIMBRE | PC5 | ADC1 ch 8 |
| MORPH | PA7 | ADC1 ch 7 |
| LEVEL | PB0 | ADC1 ch 9 |
| TRIG | PB1 | ADC1 ch 5 (stock thresholds: on above 0.3, off below 0.1) |

MODEL (PA4) and LEVEL (PB0) are also wired to ADC2, inputs 18 and 9; V/OCT also to ADC1, input 19 (ST pin data).
Measured: MODEL rests at 50 % of the range, LEVEL at 91 %, so LEVEL is no use for audio. See docs/jack-test.md.

## Plug detection
Selector chip read on PC3_C (ADC3 ch 1). Address on PD0-PD2, PD3 high while switching.
Address 3 TRIG, 4 LEVEL, 5 TIMBRE, 6 FM, 7 MORPH. A reading above 0xE000 means "plugged in".

## Buttons
- PD10 = BANK (left), PD9 = MODEL (right). Low = pressed. Pins from brain_surgery; roles from stock.

## Lights
- SPI4 transmit, mode 0, 3 bytes: PE12 clock, PE6 data, PE4 latch (low while sending, then high).
- PE11 low = outputs on (stock drives it low just before the first update).
- Bytes 2 and 1, then the low half of byte 0: ten two-colour lights, two bits each, light 0 first.
- High half of byte 0: the two button rings, two bits each (0xC0, 0x30). Stock keeps all four on (0x1ef80).

## Screen - proven
- PB13 clock, PB15 data, PB12 select, PB14 data/command, PD8 reset. 128 x 64.

## Settings memory (EEPROM)
- I2C1, PB6 and PB7 (AF4), address 0xA0, two-byte addressing, 64-byte pages.
- Holds stock settings and calibration, separate from the flash that updates erase. Do not write to it before copying it.
