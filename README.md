# ST7796 vs ILI9341

A side-by-side test of two SPI TFT touch displays on one Teensy 4.0: an **ILI9341** (240x320, resistive XPT2046 touch) and an **ST7796** (320x480, capacitive FT6336U touch). Both displays share the SPI bus and run the same tests, so you can compare them directly.

![ST7796 vs ILI9341](images/thumbnail.jpg)

Video: *[add the YouTube link here]*

## What the sketch does

1. **Timing benchmark.** Runs 13 graphics tests (screen fill, text, lines, rectangles, circles, triangles, rounded rectangles). Each test runs on the ILI9341 first, then on the ST7796, so only one display uses the SPI bus at a time. After each test, a box on the ST7796 shows both results. At the end, each screen shows a full summary and the Serial Monitor prints both side by side.
2. **Touch calibration.** A 3-point calibration for the ILI9341's resistive touch screen. The ST7796's capacitive touch needs no calibration.
3. **Drawing utility.** Draw on either screen with a finger or stylus. Touch **CLEAR** (top-right corner) to erase.

### Reading the results

| Unit | Meaning |
|---|---|
| `ms` | Total time for the test on that display |
| `us/1Kpx` | Microseconds per 1000 screen pixels. The ST7796 has twice as many pixels (153,600 vs 76,800), so this evens out the screen size. |
| `*` | Text tests draw the same text on both screens no matter the size. Compare total `ms` for these. |

**SPI clock matters.** `ILI9341_t3` runs at 30 MHz by default, while `ST7735_t3` (which provides `ST7796_t3`) runs at a fixed 16 MHz. Set `MATCH_SPI_CLOCKS` to `1` to run the ILI9341 at 16 MHz too, so you compare the drivers rather than the clocks. Each results screen shows the SPI clock it used.

## Hardware

- Teensy 4.0
- ILI9341 SPI TFT, 240x320, with XPT2046 resistive touch
- ST7796 SPI TFT, 320x480, with FT6336U capacitive touch

### Wiring

| Signal | Teensy 4.0 pin | ILI9341 | ST7796 |
|---|---|---|---|
| VCC | 5V (VIN) / 3.3V | VCC | VCC |
| GND | GND | GND | GND |
| MOSI (shared) | 11 | SDI (MOSI) | SDI (MOSI) |
| SCK (shared) | 13 | SCK | SCK |
| MISO | 12 | SDO (MISO) | **not connected** |
| CS | 10 / 4 | CS | CS |
| DC | 9 / 5 | DC / RS | DC / RS |
| RESET | 8 / 6 | RESET | RESET |
| Backlight (PWM) | 2 / 3 | LED | LED / BL |

| Touch signal | Teensy 4.0 pin | ILI9341 (XPT2046) | ST7796 (FT6336U) |
|---|---|---|---|
| T_CLK / T_DIN / T_DO (shared SPI) | 13 / 11 / 12 | T_CLK / T_DIN / T_DO | - |
| T_CS | 14 | T_CS | - |
| T_IRQ | 15 | T_IRQ | - |
| CTP_SDA / CTP_SCL (I2C) | 18 / 19 | - | CTP_SDA / CTP_SCL |
| CTP_RST | 0 | - | CTP_RST |
| CTP_INT | 1 | - | CTP_INT |

Before powering up:

- **Leave the ST7796 MISO pin unconnected.** Many ST7796 modules keep driving MISO even when not selected, which disrupts the shared bus. The sketch never reads from the ST7796.
- **Backlight current.** A Teensy pin supplies about 10 mA. Most modules have a transistor on the LED pin, so a direct connection is fine. If yours does not, drive it through a small NPN transistor or logic-level MOSFET.
- **Supply voltage.** Signal pins are 3.3V. Use 5V for VCC if the module has its own regulator, 3.3V if it does not (jumper J1 on the common red ILI9341 boards).

## Libraries

- [ILI9341_t3](https://github.com/PaulStoffregen/ILI9341_t3)
- [ST7735_t3](https://github.com/PaulStoffregen/ST7735_t3) (provides `ST7796_t3`)
- [XPT2046_Touchscreen](https://github.com/PaulStoffregen/XPT2046_Touchscreen)
- Arduino-FT6336U

### One library change is required

`ILI9341_t3` and `ST7735_t3` both contain the same Arial fonts and `glcdfont`, which causes "multiple definition" linker errors. Add this line to `ST7735_t3/library.properties`:

```
dot_a_linkage=true
```

The linker then keeps a single copy. Add it again if you update or reinstall `ST7735_t3`.

The sketch handles the duplicate font type itself by defining `_ILI9341_FONTS_H_` before including `ST7796_t3.h`.

## Settings

The main `#define`s at the top of `ST7796vsILI9341.ino`:

| Setting | Default | Purpose |
|---|---|---|
| `TFT2_WIDTH` / `TFT2_HEIGHT` | 320 / 480 | ST7796 resolution. Use 240 / 320 for a 240x320 panel. |
| `MATCH_SPI_CLOCKS` | 0 | 1 = run the ILI9341 at the ST7796's SPI clock |
| `RESULTS_HOLD_MS` | 60000 | How long the summary stays up (touch to skip) |
| `TEST_RESULT_MS` | 4000 | How long each test's result box stays up |
| `TOUCH2_USE_INT` | 1 | Read the FT6336U only when INT is low |
| `TOUCH2_SWAP_XY` / `_FLIP_X` / `_FLIP_Y` | 0 | Fix the ST7796 touch orientation |
| `DRAW_ROTATION` | 0 | Rotation for drawing and touch |
| `PEN_RADIUS` / `PEN_COLOR` | 3 / red | Pen dot size and colour |

## More detail

[DisplayTest_Instructions.txt](DisplayTest_Instructions.txt) covers troubleshooting, touch notes, ST7796 colour depth, and how the benchmark is measured.

## Credits

The graphics test functions are based on the Adafruit ILI9341 `graphicstest` example, adapted to run on both displays and time each one separately.

## License

[MIT](LICENSE)
