/***************************************************
  ---------------------------------------------------------------
  Dual display version: ILI9341 (tft) + ST7796 (tft2) on one Teensy 4.0
  sharing the SPI bus.

  Timing test: each test function is written once (as a template) and is
  run on tft first, then on tft2, so each display is timed on its own.
  Results are shown on each display as total time and as microseconds per
  1000 screen pixels, so the two different screen sizes can be compared.
 ****************************************************/


#include "SPI.h"
#include "ILI9341_t3.h"
#include "font_Arial.h"

// ILI9341_t3.h already defines ILI9341_t3_font_t (without an include guard).
// ST7735_t3 defines the same struct in its own ILI9341_fonts.h, guarded by
// _ILI9341_FONTS_H_. Pre-defining the guard skips the duplicate typedef so both
// libraries share one font type (and the Arial fonts work on both displays).
#define _ILI9341_FONTS_H_
#include "ST7796_t3.h"

// ---------------- Display 1: ILI9341 ----------------
#define TFT_CS    10
#define TFT_DC     9
#define TFT_RST    8
#define TFT_BL     2   // backlight (LED) PWM pin

// ---------------- Display 2: ST7796 -----------------
#define TFT2_CS    4
#define TFT2_DC    5
#define TFT2_RST   6
#define TFT2_BL    3   // backlight (LED/BL) PWM pin

// ST7796 panel resolution. The ST7796 driver is native 320x480.
// If your 2.8" panel is 240x320, change these to 240 / 320.
#define TFT2_WIDTH   320
#define TFT2_HEIGHT  480

// SPI clocks. ILI9341_t3 defaults to 30 MHz and can be changed at run time.
// ST7735_t3 (ST7796) uses ST7735_SPICLOCK, a fixed #define in ST7735_t3.h
// (16 MHz). Set MATCH_SPI_CLOCKS to 1 to run the ILI9341 at the same clock
// as the ST7796 so the timing comparison is driver vs driver, not clock vs clock.
#define MATCH_SPI_CLOCKS  0
#if MATCH_SPI_CLOCKS
  #define TFT_SPI_CLOCK   ST7735_SPICLOCK
#else
  #define TFT_SPI_CLOCK   ILI9341_SPICLOCK
#endif

// Backlight dimming parameters
#define BL_MAX          255
#define BL_MIN            5
#define BL_STEP_MS       10     // delay between PWM steps
#define BL_HOLD_MS    10000     // wait at min and at max

// ---------------- Touch: ILI9341 (resistive, XPT2046 on SPI) -----------------
#include <XPT2046_Touchscreen.h>
#define TOUCH_CS     14
#define TOUCH_IRQ    15   // T_IRQ (optional, 255 = not used)

// ---------------- Touch: ST7796 (capacitive, FT6336U on I2C) -----------------
// I2C uses the Teensy 4.0 default Wire pins: SDA = 18, SCL = 19
#include <Wire.h>
#include <FT6336U.h>
#define TOUCH2_RST   0  // CTP_RST
#define TOUCH2_INT   1   // CTP_INT
#define TOUCH2_USE_INT 1  // 1 = only read the FT6336U when INT is low (faster)
// FT6336U axis fixes if drawing does not follow your finger on tft2
#define TOUCH2_SWAP_XY  0
#define TOUCH2_FLIP_X   0
#define TOUCH2_FLIP_Y   0

// Drawing utility settings
#define DRAW_ROTATION   0             // both displays and touch run in this rotation
#define PEN_RADIUS      3
#define PEN_COLOR       ILI9341_RED
#define CLEAR_W        60             // "CLEAR" button, top-right corner
#define CLEAR_H        30

// How long the benchmark summary stays up (touch either screen to skip)
#define RESULTS_HOLD_MS  60000
// How long each test's result box stays up on tft2 before the next test
#define TEST_RESULT_MS    4000

// Use hardware SPI (Teensy 4.0: MOSI 11, MISO 12, SCK 13)
ILI9341_t3 tft  = ILI9341_t3(TFT_CS, TFT_DC, TFT_RST);
ST7796_t3  tft2 = ST7796_t3(TFT2_CS, TFT2_DC, TFT2_RST);

XPT2046_Touchscreen ts(TOUCH_CS, TOUCH_IRQ);
FT6336U ts2(TOUCH2_RST, TOUCH2_INT);

// XPT2046 calibration: screenX = A*rawX + B*rawY + C, screenY = D*rawX + E*rawY + F
float calA, calB, calC, calD, calE, calF;

// Benchmark results
#define MAX_TESTS 16
struct TestResult {
  const char *name;
  bool sameContent;          // true = same drawing on both screens (text)
  unsigned long t1, t2;      // microseconds: tft, tft2
};
TestResult results[MAX_TESTS];
int numResults = 0;

void setBacklight(uint8_t level) {
  analogWrite(TFT_BL, level);
  analogWrite(TFT2_BL, level);
}

void fadeBacklight(int from, int to) {
  int step = (to > from) ? 1 : -1;
  for (int level = from; level != to + step; level += step) {
    setBacklight(level);
    delay(BL_STEP_MS);
  }
}

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000) ;  // wait up to 3 s for Serial Monitor
  Serial.println("\n" __FILE__ " " __DATE__ " " __TIME__);

  pinMode(TFT_BL, OUTPUT);
  pinMode(TFT2_BL, OUTPUT);
  setBacklight(BL_MAX);

  tft.begin();
  tft.setClock(TFT_SPI_CLOCK);
  tft2.init(TFT2_WIDTH, TFT2_HEIGHT);

  tft.setRotation(DRAW_ROTATION);
  tft2.setRotation(DRAW_ROTATION);

  tft.fillScreen(ILI9341_BLACK);
  tft2.fillScreen(ILI9341_BLACK);
  tft.setTextColor(ILI9341_YELLOW);
  tft2.setTextColor(ILI9341_YELLOW);
  tft.setTextSize(2);
  tft2.setTextSize(2);
  tft.println("ILI9341 starting...");
  tft2.println("ST7796 starting...");

  Serial.println("ILI9341 + ST7796 Test!");

  // read diagnostics (optional but can help debug problems) - ILI9341 only
  uint8_t x = tft.readcommand8(ILI9341_RDMODE);
  Serial.print("Display Power Mode: 0x");
  Serial.println(x, HEX);
  x = tft.readcommand8(ILI9341_RDMADCTL);
  Serial.print("MADCTL Mode: 0x");
  Serial.println(x, HEX);
  x = tft.readcommand8(ILI9341_RDPIXFMT);
  Serial.print("Pixel Format: 0x");
  Serial.println(x, HEX);
  x = tft.readcommand8(ILI9341_RDIMGFMT);
  Serial.print("Image Format: 0x");
  Serial.println(x, HEX);
  x = tft.readcommand8(ILI9341_RDSELFDIAG);
  Serial.print("Self Diagnostic: 0x");
  Serial.println(x, HEX);

  // ---- Touch setup (before the benchmark so the results can be skipped by touch) ----
  ts.begin();
  ts2.begin();                       // resets the FT6336U (takes ~0.5 s)
  ts2.write_g_mode(pollingMode);     // INT stays low for as long as a finger is down
  pinMode(TOUCH2_INT, INPUT_PULLUP);
  delay(500);

  // ---- Benchmark ----
  runBenchmarks();
  printResultsSerial();
  showResults(tft,  "ILI9341", 1, TFT_SPI_CLOCK);
  showResults(tft2, "ST7796",  2, ST7735_SPICLOCK);
  waitForTouchOrTimeout(RESULTS_HOLD_MS);

  // ---- Touch drawing ----
  calibrateTouch();                  // tap 3 targets on the ILI9341

  clearDrawScreen(tft);
  clearDrawScreen(tft2);
  Serial.println(F("Drawing mode: touch either screen to draw, CLEAR to erase."));
}

void loop(void) {
  // Pen state per display: -1 = pen up, -2 = holding the CLEAR button
  static int last1X = -1, last1Y = -1;
  static int last2X = -1, last2Y = -1;
  int x = 0, y = 0;
  bool down;

  down = readTouch1(x, y);
  handleTouch(tft, down, x, y, last1X, last1Y);

  down = readTouch2(x, y);
  handleTouch(tft2, down, x, y, last2X, last2Y);
}

// ---------------------------------------------------------------------------
// Benchmark runner and results
// ---------------------------------------------------------------------------

// Runs one test on tft, then the same test on tft2, stores both times, then
// shows this test's result on tft2 for TEST_RESULT_MS before the next test.
#define RUN_TEST(label, same, pauseMs, fn, ...)                 \
  do {                                                          \
    TestResult &r = results[numResults++];                      \
    r.name = label;                                             \
    r.sameContent = same;                                       \
    r.t1 = fn(tft, ##__VA_ARGS__);                              \
    delay(pauseMs);                                             \
    r.t2 = fn(tft2, ##__VA_ARGS__);                             \
    showTestResult(tft2, r);                                    \
    delay(TEST_RESULT_MS);                                      \
  } while (0)

// Draws one test's result in a box at the bottom of a display, on top of the
// test drawing. Shows us per 1000 pixels (or total ms for the text tests,
// which draw the same text on both screens), plus total ms on a small line.
template <typename T>
void showTestResult(T &d, TestResult &r) {
  float v1, v2;
  const char *unit;
  if (r.sameContent) {
    v1 = r.t1 / 1000.0f;
    v2 = r.t2 / 1000.0f;
    unit = "ms";
  } else {
    v1 = perKPixel(r.t1, tft.width(),  tft.height());
    v2 = perKPixel(r.t2, tft2.width(), tft2.height());
    unit = "us/1Kpx";
  }

  int w = d.width(), h = d.height();
  uint8_t big = (w >= 300) ? 2 : 1;          // size 2 text needs ~270 px width
  int lineH = 8 * big + 4;
  int boxH = 8 + 3 * lineH + 12 + 6;
  int y = h - boxH;

  d.setFontAdafruit();
  d.fillRect(0, y, w, boxH, ILI9341_BLACK);
  d.drawRect(0, y, w, boxH, ILI9341_WHITE);
  d.setTextSize(big);
  d.setTextColor(ILI9341_YELLOW);
  d.setCursor(6, y + 6);
  d.print(r.name);
  d.setTextColor(ILI9341_WHITE);
  d.setCursor(6, y + 6 + lineH);
  d.printf("ILI9341: %.1f %s", v1, unit);
  d.setCursor(6, y + 6 + 2 * lineH);
  d.printf("ST7796:  %.1f %s", v2, unit);
  d.setTextSize(1);
  d.setTextColor(ILI9341_CYAN);
  d.setCursor(6, y + 6 + 3 * lineH + 2);
  d.printf("Total: ILI9341 %.2f ms  ST7796 %.2f ms", r.t1 / 1000.0f, r.t2 / 1000.0f);

  Serial.printf("%-20s ILI9341: %.1f %s   ST7796: %.1f %s\n", r.name, v1, unit, v2, unit);
}

void runBenchmarks() {
  numResults = 0;
  RUN_TEST("Screen fill",        false, 200, testFillScreen);
  RUN_TEST("Text",               true,  600, testText);
  RUN_TEST("Proportional text",  true,  600, testProportionalText);
  RUN_TEST("Lines",              false, 200, testLines, ILI9341_CYAN);
  RUN_TEST("Horiz/Vert lines",   false, 200, testFastLines, ILI9341_RED, ILI9341_BLUE);
  RUN_TEST("Rects (outline)",    false, 200, testRects, ILI9341_GREEN);
  RUN_TEST("Rects (filled)",     false, 200, testFilledRects, ILI9341_YELLOW, ILI9341_MAGENTA);
  RUN_TEST("Circles (filled)",   false, 200, testFilledCircles, 10, ILI9341_MAGENTA);
  RUN_TEST("Circles (outline)",  false, 200, testCircles, 10, ILI9341_WHITE);
  RUN_TEST("Triangles (outline)", false, 200, testTriangles);
  RUN_TEST("Triangles (filled)", false, 200, testFilledTriangles);
  RUN_TEST("Round rects (outl)", false, 200, testRoundRects);
  RUN_TEST("Round rects (fill)", false, 200, testFilledRoundRects);
}

// Microseconds per 1000 screen pixels
float perKPixel(unsigned long us, int w, int h) {
  return (float)us * 1000.0f / ((float)w * (float)h);
}

void printResultsSerial() {
  int w1 = tft.width(),  h1 = tft.height();
  int w2 = tft2.width(), h2 = tft2.height();
  Serial.println();
  Serial.printf("ILI9341 %dx%d @ %lu MHz   |   ST7796 %dx%d @ %lu MHz\n",
                w1, h1, (unsigned long)(TFT_SPI_CLOCK / 1000000),
                w2, h2, (unsigned long)(ST7735_SPICLOCK / 1000000));
  Serial.println(F("                      ---- ILI9341 ----     ---- ST7796 -----"));
  Serial.println(F("Test                  total ms  us/1Kpx     total ms  us/1Kpx"));
  for (int i = 0; i < numResults; i++) {
    TestResult &r = results[i];
    Serial.printf("%-20s%c %8.2f %8.1f     %8.2f %8.1f\n",
                  r.name, r.sameContent ? '*' : ' ',
                  r.t1 / 1000.0f, perKPixel(r.t1, w1, h1),
                  r.t2 / 1000.0f, perKPixel(r.t2, w2, h2));
  }
  Serial.println(F("* same text drawn on both screens: compare total ms, not us/1Kpx"));
  Serial.println();
}

// Shows this display's own results on its screen
template <typename T>
void showResults(T &d, const char *label, int which, uint32_t spiClock) {
  int w = d.width(), h = d.height();
  d.setFontAdafruit();
  d.fillScreen(ILI9341_BLACK);
  d.setCursor(0, 0);
  d.setTextSize(2);
  d.setTextColor(ILI9341_YELLOW);
  d.println(label);
  d.setTextSize(1);
  d.setTextColor(ILI9341_WHITE);
  d.printf("%dx%d  SPI %lu MHz  %lu px\n\n", w, h,
           (unsigned long)(spiClock / 1000000), (unsigned long)w * h);
  d.setTextColor(ILI9341_CYAN);
  d.println("Test                 ms   us/1Kpx");
  d.setTextColor(ILI9341_WHITE);
  for (int i = 0; i < numResults; i++) {
    TestResult &r = results[i];
    unsigned long t = (which == 1) ? r.t1 : r.t2;
    d.printf("%-18s%c%6.1f %8.1f\n", r.name, r.sameContent ? '*' : ' ',
             t / 1000.0f, perKPixel(t, w, h));
    d.println();                       // blank line between rows for readability
  }
  d.setTextColor(ILI9341_GREEN);
  d.println("* same text on both screens:");
  d.println("  compare ms, not us/1Kpx");
  d.println();
  d.setTextColor(ILI9341_YELLOW);
  d.println("Touch a screen to continue");
}

void waitForTouchOrTimeout(unsigned long ms) {
  unsigned long start = millis();
  while (millis() - start < ms) {
    if (ts.touched()) break;
#if TOUCH2_USE_INT
    if (digitalRead(TOUCH2_INT) == LOW) break;
#endif
    delay(10);
  }
  while (ts.touched()) delay(10);    // wait for release so calibration
  delay(300);                        // doesn't take this as its first tap
}

// ---------------------------------------------------------------------------
// Drawing utility
// ---------------------------------------------------------------------------

// Clears a display and draws the CLEAR button (works for either display type)
template <typename T>
void clearDrawScreen(T &d) {
  d.fillScreen(ILI9341_BLACK);
  d.drawRect(d.width() - CLEAR_W, 0, CLEAR_W, CLEAR_H, ILI9341_WHITE);
  d.setTextColor(ILI9341_WHITE);
  d.setTextSize(1);
  d.setCursor(d.width() - CLEAR_W + 15, 11);
  d.print("CLEAR");
}

template <typename T>
bool inClearButton(T &d, int x, int y) {
  return (x >= d.width() - CLEAR_W) && (y < CLEAR_H);
}

// Draws a pen dot at (x, y). If the pen was already down, fills the gap from
// the previous point with dots so fast strokes come out as a solid line.
template <typename T>
void penTo(T &d, int x, int y, int &lastX, int &lastY) {
  if (lastX >= 0) {
    int dx = x - lastX, dy = y - lastY;
    int steps = max(abs(dx), abs(dy)) / 2;   // a dot every ~2 pixels
    if (steps > 60) steps = 0;               // big jump = glitch, don't join
    for (int i = 1; i < steps; i++) {
      d.fillCircle(lastX + dx * i / steps, lastY + dy * i / steps, PEN_RADIUS, PEN_COLOR);
    }
  }
  d.fillCircle(x, y, PEN_RADIUS, PEN_COLOR);
  lastX = x;
  lastY = y;
}

// Handles one touch sample for a display. Pen state is kept by the caller.
template <typename T>
void handleTouch(T &d, bool down, int x, int y, int &lastX, int &lastY) {
  if (!down) {             // finger lifted
    lastX = lastY = -1;
    return;
  }
  if (x < 0 || y < 0 || x >= d.width() || y >= d.height()) return;
  if (inClearButton(d, x, y)) {
    if (lastX != -2) clearDrawScreen(d);   // clear once per press
    lastX = lastY = -2;
    return;
  }
  if (lastX == -2) return;                 // still holding after CLEAR
  penTo(d, x, y, lastX, lastY);
}

// ---------------------------------------------------------------------------
// XPT2046 touch (tft)
// ---------------------------------------------------------------------------

// Waits for a press, averages raw readings while pressed, then waits for release
void readRawTouch(int &rx, int &ry) {
  long sx = 0, sy = 0;
  int n = 0;
  while (!ts.touched()) delay(5);
  delay(50);                               // let the pressure settle
  while (ts.touched()) {
    TS_Point p = ts.getPoint();
    if (n < 64) { sx += p.x; sy += p.y; n++; }
    delay(5);
  }
  if (n == 0) n = 1;
  rx = sx / n;
  ry = sy / n;
  delay(200);                              // debounce release
}

// Simple 3-point calibration. An affine fit handles scaling, offset, swapped
// axes and mirrored axes, so the XPT2046 orientation does not matter.
void calibrateTouch() {
  int w = tft.width(), h = tft.height();
  const int sx[3] = { w / 10,     w * 9 / 10, w / 2 };
  const int sy[3] = { h / 10,     h / 2,      h * 9 / 10 };
  int rx[3], ry[3];

  for (int i = 0; i < 3; i++) {
    tft.fillScreen(ILI9341_BLACK);
    tft.setTextColor(ILI9341_WHITE);
    tft.setTextSize(2);
    tft.setCursor(10, h / 2 - 30);
    tft.printf("Calibrate %d of 3", i + 1);
    tft.setTextSize(1);
    tft.setCursor(10, h / 2);
    tft.print("Touch the center of the cross");
    tft.drawFastHLine(sx[i] - 10, sy[i], 21, ILI9341_RED);
    tft.drawFastVLine(sx[i], sy[i] - 10, 21, ILI9341_RED);
    tft.drawCircle(sx[i], sy[i], 6, ILI9341_RED);
    readRawTouch(rx[i], ry[i]);
    Serial.printf("Cal point %d: screen(%d,%d) raw(%d,%d)\n", i + 1, sx[i], sy[i], rx[i], ry[i]);
  }

  float k = (float)(rx[0] - rx[2]) * (ry[1] - ry[2]) - (float)(rx[1] - rx[2]) * (ry[0] - ry[2]);
  if (k == 0) {                            // points in a line: bad taps, try again
    Serial.println("Calibration failed, retrying");
    calibrateTouch();
    return;
  }
  calA = ((float)(sx[0] - sx[2]) * (ry[1] - ry[2]) - (float)(sx[1] - sx[2]) * (ry[0] - ry[2])) / k;
  calB = ((float)(rx[0] - rx[2]) * (sx[1] - sx[2]) - (float)(sx[0] - sx[2]) * (rx[1] - rx[2])) / k;
  calC = sx[0] - calA * rx[0] - calB * ry[0];
  calD = ((float)(sy[0] - sy[2]) * (ry[1] - ry[2]) - (float)(sy[1] - sy[2]) * (ry[0] - ry[2])) / k;
  calE = ((float)(rx[0] - rx[2]) * (sy[1] - sy[2]) - (float)(sy[0] - sy[2]) * (rx[1] - rx[2])) / k;
  calF = sy[0] - calD * rx[0] - calE * ry[0];

  Serial.printf("Calibration: A=%.5f B=%.5f C=%.2f  D=%.5f E=%.5f F=%.2f\n",
                calA, calB, calC, calD, calE, calF);
}

// Reads the XPT2046 and returns screen coordinates for tft
bool readTouch1(int &x, int &y) {
  if (!ts.touched()) return false;
  TS_Point p = ts.getPoint();
  x = (int)(calA * p.x + calB * p.y + calC);
  y = (int)(calD * p.x + calE * p.y + calF);
  return true;
}

// ---------------------------------------------------------------------------
// FT6336U touch (tft2)
// ---------------------------------------------------------------------------

// Reads the FT6336U and returns screen coordinates for tft2.
// Note: the library waits 10 ms per register read, so one touch read takes ~50 ms.
bool readTouch2(int &x, int &y) {
#if TOUCH2_USE_INT
  if (digitalRead(TOUCH2_INT) == HIGH) return false;   // no finger down
#endif
  if (ts2.read_touch_number() == 0) return false;
  int rx = ts2.read_touch1_x();
  int ry = ts2.read_touch1_y();
#if TOUCH2_SWAP_XY
  int t = rx; rx = ry; ry = t;
#endif
#if TOUCH2_FLIP_X
  rx = tft2.width() - 1 - rx;
#endif
#if TOUCH2_FLIP_Y
  ry = tft2.height() - 1 - ry;
#endif
  x = rx;
  y = ry;
  return true;
}

// Draws one test screen on both displays (not used by default).
#define NUM_SCREENS 11
void drawScreen(uint8_t screen) {
  switch (screen) {
    case 0:  testText(tft); testText(tft2);                                   break;
    case 1:  testProportionalText(tft); testProportionalText(tft2);           break;
    case 2:  testLines(tft, ILI9341_CYAN); testLines(tft2, ILI9341_CYAN);     break;
    case 3:  testFastLines(tft, ILI9341_RED, ILI9341_BLUE);
             testFastLines(tft2, ILI9341_RED, ILI9341_BLUE);                  break;
    case 4:  testRects(tft, ILI9341_GREEN); testRects(tft2, ILI9341_GREEN);   break;
    case 5:  testFilledRects(tft, ILI9341_YELLOW, ILI9341_MAGENTA);
             testFilledRects(tft2, ILI9341_YELLOW, ILI9341_MAGENTA);          break;
    case 6:  testFilledCircles(tft, 10, ILI9341_MAGENTA);
             testFilledCircles(tft2, 10, ILI9341_MAGENTA);
             testCircles(tft, 10, ILI9341_WHITE);
             testCircles(tft2, 10, ILI9341_WHITE);                            break;
    case 7:  testTriangles(tft); testTriangles(tft2);                         break;
    case 8:  testFilledTriangles(tft); testFilledTriangles(tft2);             break;
    case 9:  testRoundRects(tft); testRoundRects(tft2);                       break;
    case 10: testFilledRoundRects(tft); testFilledRoundRects(tft2);           break;
  }
}

// ---------------------------------------------------------------------------
// Test functions. Each one draws on a single display (tft or tft2) and
// returns the drawing time in microseconds. Clearing the screen before a test
// is not timed (the Screen fill test measures that). Colors use C8(r,g,b)
// instead of color565()/Color565(), because the two libraries spell it
// differently. Like color565(), each value wraps at 255.
// ---------------------------------------------------------------------------
#define C8(r, g, b) ((uint16_t)CL((uint8_t)(r), (uint8_t)(g), (uint8_t)(b)))

template <typename T>
unsigned long testFillScreen(T &d) {
  unsigned long start = micros();
  d.fillScreen(ILI9341_BLACK);
  d.fillScreen(ILI9341_RED);
  d.fillScreen(ILI9341_GREEN);
  d.fillScreen(ILI9341_BLUE);
  d.fillScreen(ILI9341_BLACK);
  return micros() - start;
}

template <typename T>
unsigned long testText(T &d) {
  d.fillScreen(ILI9341_BLACK);
  unsigned long start = micros();
  d.setCursor(0, 0);
  d.setTextColor(ILI9341_WHITE);
  d.setTextSize(1);
  d.println("Hello World!");
  d.setTextColor(ILI9341_YELLOW);
  d.setTextSize(2);
  d.println(1234.56);
  d.setTextColor(ILI9341_RED);
  d.setTextSize(3);
  d.println(0xDEADBEEF, HEX);
  d.println();
  d.setTextColor(ILI9341_GREEN);
  d.setTextSize(5);
  d.println("Groop");
  d.setTextSize(2);
  d.println("I implore thee,");
  d.setTextSize(1);
  d.println("my foonting turlingdromes.");
  d.println("And hooptiously drangle me");
  d.println("with crinkly bindlewurdles,");
  d.println("Or I will rend thee");
  d.println("in the gobberwarts");
  d.println("with my blurglecruncheon,");
  d.println("see if I don't!");
  return micros() - start;
}

template <typename T>
unsigned long testProportionalText(T &d) {
  d.fillScreen(ILI9341_BLACK);
  unsigned long start = micros();
  d.setCursor(0, 0);
  d.setTextColor(ILI9341_WHITE);
  d.setFont(Arial_10);
  d.println("Hello World!");
  d.setTextColor(ILI9341_YELLOW);
  d.setFont(Arial_16);
  d.println(1234.56);
  d.setTextColor(ILI9341_RED);
  d.setFont(Arial_24);
  d.println(0xDEADBEEF, HEX);
  d.println();
  d.setTextColor(ILI9341_GREEN);
  d.setFont(Arial_40);
  d.println("Groop");
  d.setFont(Arial_16);
  d.println("I implore thee,");
  d.setFont(Arial_10);
  d.println("my foonting turlingdromes.");
  d.println("And hooptiously drangle me");
  d.println("with crinkly bindlewurdles,");
  d.println("Or I will rend thee");
  d.println("in the gobberwarts");
  d.println("with my blurglecruncheon,");
  d.println("see if I don't!");
  unsigned long t = micros() - start;
  d.setFontAdafruit();
  return t;
}

// Fan of lines from each corner. All 4 corners are timed; the clears between
// corners are not.
template <typename T>
unsigned long testLines(T &d, uint16_t color) {
  unsigned long start, t = 0;
  int x2, y2, w = d.width(), h = d.height();
  const int cornerX[4] = { 0, w - 1, 0,     w - 1 };
  const int cornerY[4] = { 0, 0,     h - 1, h - 1 };

  for (int c = 0; c < 4; c++) {
    int x1 = cornerX[c], y1 = cornerY[c];
    int yFar = (y1 == 0) ? h - 1 : 0;      // opposite edge (top/bottom)
    int xFar = (x1 == 0) ? w - 1 : 0;      // opposite edge (left/right)
    d.fillScreen(ILI9341_BLACK);
    start = micros();
    for (x2 = 0; x2 < w; x2 += 6) d.drawLine(x1, y1, x2, yFar, color);
    for (y2 = 0; y2 < h; y2 += 6) d.drawLine(x1, y1, xFar, y2, color);
    t += micros() - start;
  }
  return t;
}

template <typename T>
unsigned long testFastLines(T &d, uint16_t color1, uint16_t color2) {
  unsigned long start;
  int x, y, w = d.width(), h = d.height();

  d.fillScreen(ILI9341_BLACK);
  start = micros();
  for (y = 0; y < h; y += 5) d.drawFastHLine(0, y, w, color1);
  for (x = 0; x < w; x += 5) d.drawFastVLine(x, 0, h, color2);
  return micros() - start;
}

template <typename T>
unsigned long testRects(T &d, uint16_t color) {
  unsigned long start;
  int i, i2,
    cx = d.width() / 2,
    cy = d.height() / 2,
    n = min(d.width(), d.height());

  d.fillScreen(ILI9341_BLACK);
  start = micros();
  for (i = 2; i < n; i += 6) {
    i2 = i / 2;
    d.drawRect(cx - i2, cy - i2, i, i, color);
  }
  return micros() - start;
}

template <typename T>
unsigned long testFilledRects(T &d, uint16_t color1, uint16_t color2) {
  unsigned long start;
  int i, i2,
    cx = d.width() / 2 - 1,
    cy = d.height() / 2 - 1,
    n = min(d.width(), d.height()) - 1;

  d.fillScreen(ILI9341_BLACK);
  start = micros();
  for (i = n; i > 0; i -= 6) {
    i2 = i / 2;
    d.fillRect(cx - i2, cy - i2, i, i, color1);
    d.drawRect(cx - i2, cy - i2, i, i, color2);
  }
  return micros() - start;
}

template <typename T>
unsigned long testFilledCircles(T &d, uint8_t radius, uint16_t color) {
  unsigned long start;
  int x, y, w = d.width(), h = d.height(), r2 = radius * 2;

  d.fillScreen(ILI9341_BLACK);
  start = micros();
  for (x = radius; x < w; x += r2) {
    for (y = radius; y < h; y += r2) {
      d.fillCircle(x, y, radius, color);
    }
  }
  return micros() - start;
}

template <typename T>
unsigned long testCircles(T &d, uint8_t radius, uint16_t color) {
  unsigned long start;
  int x, y, r2 = radius * 2,
    w = d.width() + radius,
    h = d.height() + radius;

  // Screen is not cleared for this one -- this is
  // intentional and does not affect the reported time.
  start = micros();
  for (x = 0; x < w; x += r2) {
    for (y = 0; y < h; y += r2) {
      d.drawCircle(x, y, radius, color);
    }
  }
  return micros() - start;
}

template <typename T>
unsigned long testTriangles(T &d) {
  unsigned long start;
  int n, i,
    cx = d.width() / 2 - 1,
    cy = d.height() / 2 - 1;

  d.fillScreen(ILI9341_BLACK);
  n = min(cx, cy);
  start = micros();
  for (i = 0; i < n; i += 5) {
    d.drawTriangle(
      cx, cy - i,      // peak
      cx - i, cy + i,  // bottom left
      cx + i, cy + i,  // bottom right
      C8(0, 0, i));
  }
  return micros() - start;
}

template <typename T>
unsigned long testFilledTriangles(T &d) {
  unsigned long start;
  int i,
    cx = d.width() / 2 - 1,
    cy = d.height() / 2 - 1;

  d.fillScreen(ILI9341_BLACK);
  start = micros();
  for (i = min(cx, cy); i > 10; i -= 5) {
    d.fillTriangle(cx, cy - i, cx - i, cy + i, cx + i, cy + i, C8(0, i, i));
    d.drawTriangle(cx, cy - i, cx - i, cy + i, cx + i, cy + i, C8(i, i, 0));
  }
  return micros() - start;
}

template <typename T>
unsigned long testRoundRects(T &d) {
  unsigned long start;
  int w, i, i2,
    cx = d.width() / 2 - 1,
    cy = d.height() / 2 - 1;

  d.fillScreen(ILI9341_BLACK);
  w = min(d.width(), d.height()) - 1;
  start = micros();
  for (i = 0; i < w; i += 6) {
    i2 = i / 2;
    d.drawRoundRect(cx - i2, cy - i2, i, i, i / 8, C8(i, 0, 0));
  }
  return micros() - start;
}

template <typename T>
unsigned long testFilledRoundRects(T &d) {
  unsigned long start;
  int i, i2,
    cx = d.width() / 2 - 1,
    cy = d.height() / 2 - 1;

  d.fillScreen(ILI9341_BLACK);
  start = micros();
  for (i = min(d.width(), d.height()) - 1; i > 20; i -= 6) {
    i2 = i / 2;
    d.fillRoundRect(cx - i2, cy - i2, i, i, i / 8, C8(0, i, 0));
  }
  return micros() - start;
}
