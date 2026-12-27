# TFTstream

[日本語](README.md)

Version **0.1.0**

> **Hardware not verified**: no real TFT display has been tested.
> The Adafruit_GFX adapter has not been checked against the real
> library either; it is verified only against a host mock header
> (`tests/mock_adafruit/`). TFT_eSPI and LovyanGFX adapters are
> not implemented. Verification so far covers host tests and a
> Nano compile with a mock driver; real drawing, wiring and
> timing are not guaranteed. Read "Verification status" below.

A domain layer that treats TFT text/number output as a stream
(`<<`). Existing drawing drivers (TFT_eSPI / LovyanGFX /
Adafruit_GFX, ...) are wrapped behind a small driver concept;
differential redraw semantics (unchanged fields are not redrawn)
and number formatting live in an Arduino-independent core, and
the real driver is confined to a thin adapter. C++11 header-only,
no dynamic allocation, no virtual functions, no full frame
buffer. Fonts remain the driver's responsibility.

## Layout

| File | Role |
| :--- | :--- |
| `src/TFTstream.h` | Core. Cursor immediate drawing, field differential drawing, fixed-buffer formatting (integer / fixed-point / opt-in float), manipulators, state vocabulary. Arduino-independent |
| `src/TFTstreamBar.h` | Horizontal bar drawing (opt-in primitive, only present when included) |
| `src/TFTstreamAdafruitGfx.h` | Adafruit_GFX adapter (opt-in). Thin mapping to setCursor/setTextColor/print/fillRect/getTextBounds |
| `examples/TftCoreMockNano/` | Nano + mock driver. Core compile check |
| `examples/TftAdafruitBasic/` | Minimal sketch assuming Adafruit_ILI9341 (placeholder, not compiled against the real library) |
| `tests/host_test.cpp` | Host tests with a mock driver (records drawing calls) |
| `tests/mock_adafruit/` | Mock header + test for host syntax checking of the Adafruit adapter (not the real library) |

## API

```cpp
#include <Adafruit_ILI9341.h>
#include "TFTstream.h"
#include "TFTstreamAdafruitGfx.h"
#include "TFTstreamBar.h"   // only if you use the bar

static Adafruit_ILI9341 tft(TFT_CS, TFT_DC);
static tftstream::AdafruitGfxDriver<Adafruit_ILI9341> drv(tft);
static tftstream::Display<
    tftstream::AdafruitGfxDriver<Adafruit_ILI9341>, 4, 16>
    screen(drv);   // 4 differential fields, 16 chars cache each

tft.begin();       // device-specific init is the caller's job
screen.begin(tftstream::color::Black);

// cursor: draws each fragment immediately, x advances by text width
screen.cursor(0, 0) << tftstream::fg(tftstream::color::White)
                    << "Temp " << 23 << "C";

// field: differential. Same value -> the driver is not called at all
screen.field(0, 0, 16) << "T=" << tftstream::fixed(235, 1);
screen.field(1, 0, 24) << "H=" << tftstream::width(3) << 40;

tftstream::draw_bar(screen, 0, 40, 100, 10, 65,
                    tftstream::color::Green, tftstream::color::Gray);

if (!screen) { /* screen.last_error() for details */ screen.clear(); }
```

- `Display<Driver, FieldCount=0, FieldChars=16>`. A
  `Display<Driver>` without fields uses zero cache RAM.
- Manipulators: `fg(color)` / `bg(color)` (RGB565, basic colors
  in `tftstream::color::*`), `width(n)` (right-align padding for
  the next fragment only), `hex()` / `dec()`.
- Values: `int` / `unsigned int` / `long` / `unsigned long`,
  strings, `char`, `fixed(scaled, decimals)` (fixed-point without
  float; `fixed(235, 1)` = `"23.5"`, `fixed(-5, 2)` = `"-0.05"`),
  `fval(float, decimals)` (float display, opt-in; the float
  formatting code is absent unless called).
- Formatting is self-contained in a fixed buffer and does not use
  `snprintf` (float printf is disabled by default on AVR and the
  link size is large).

## Driver concept (adapter contract)

A template static interface (no virtual functions). An adapter
implements just these seven functions:

```cpp
bool    begin();                       // init success
int16_t width() const;                 // screen width px
int16_t height() const;                // screen height px
void fill_rect(int16_t x, int16_t y, int16_t w, int16_t h,
               uint16_t color565);
void draw_text(int16_t x, int16_t y, const char *text,
               uint16_t fg565, uint16_t bg565);
int16_t text_width(const char *text);  // width px in current font
int16_t line_height();                 // one line height px (erasing)
```

TFT_eSPI / LovyanGFX adapters are not implemented. Both have
`fillRect` / `drawString`-style APIs and text-width queries, so
the plan is one more mapping onto the same concept (the real API
will be checked at hardware-verification time; nothing here is
asserted from hearsay).

## Differential drawing semantics (honestly)

- `field(index, x, y) << ...` assembles the string in the
  returned temporary and **commits at the end of the expression**
  (destructor). Keeping it in a variable for later is not
  supported.
- If the **string, position, foreground and background colors**
  are all the same as last time, the driver is not called at all
  (zero SPI traffic). Any change redraws.
- On change, the wider of the old/new text width x line height at
  the old position is **filled with the background color** before
  drawing the new text (afterimage erasure). With the rectangle
  fill, variable-width fonts leave no residue.
- Limit: on a non-solid background (image / gradient) the erase
  rectangle is visible. In that case do not use fields; manage
  background redraw yourself. Line height comes from the driver,
  so call `invalidate_all()` after changing fonts.
- The first draw and draws after `invalidate_field()` /
  `clear_screen()` skip the erase rectangle (background assumed
  already filled).
- Strings exceeding the field capacity (`FieldChars`) are not
  silently truncated: they fail (`Error::Overflow`) and neither
  draw nor update the cache. Cursor fragments over 64 chars fail
  the same way.
- The bar (`draw_bar`) is not differential (two rectangles every
  call). `percent` is clamped to 0..100 and clamping itself is
  not a failure. Call it only when the value changes.

## State and errors

Unified with the other Stream libraries: good / fail, sticky,
`clear()` resets only the state (field cache and screen are
unchanged).

| Error | Meaning |
| :--- | :--- |
| `NotInitialized` | Drew before `begin()` |
| `Driver` | Driver init failed (`begin()` returned false; state stays clean, retryable) |
| `Overflow` | Format/field capacity overflow (nothing drawn) |
| `OutOfRange` | Off-screen start, field index out of range, non-positive rectangle size |

Text running past the right edge is drawn (driver-side clipping
assumed). Rectangles (`fill_rect` / bar) are clipped to the
screen.

## Non-goals (future consideration)

- Image decoding (JPEG/PNG, ...), touch input, font generation /
  embedding, animation infrastructure, widget/layout engines,
  double-buffer / sprite management.
- TFT_eSPI / LovyanGFX adapters (real hardware and real API
  checks come first).
- Thread / interrupt safety is not guaranteed (same as the other
  Stream libraries).

## Verification status (recorded by layer)

- Host: **106 checks, all passing** with a mock driver that
  records drawing calls (cursor string/integer/negative/
  fixed-point/float/color/width/hex, x advance, digit overflow
  fail, off-screen fail, field differential (no redraw on same
  value, erase rectangle + redraw on change, color/position
  change, invalidate, clear_screen), field capacity boundary,
  bar percent boundary (0/50/100/out-of-range clamp/minimum 1px),
  init failure and retry, draw-before-init fail).
  `g++ -std=c++11 -Wall -Wextra -Werror`, ASan+UBSan also pass.
- Host (adapter syntax): the Adafruit adapter and usage code were
  compiled and run against the mock header in
  `tests/mock_adafruit/`, checking syntax and concept fit only
  (this is not a real-library check).
- Real compile (Nano): the core + mock driver
  [`examples/TftCoreMockNano/`](examples/TftCoreMockNano/) builds
  for Arduino Nano (`arduino:avr:nano`, AVR core 1.8.8).
  **Flash 4,128 B / 30,720 B, RAM 358 B / 2,048 B** (including
  Serial output and a 2-field x 16-char cache). This confirms the
  differential core builds on AVR; it is not a real TFT drawing
  check.
- Real compile (real driver): **not done**. No compile against
  the real Adafruit_GFX / Adafruit_ILI9341 libraries.
  `TftAdafruitBasic` remains an unverified template (and is not
  part of CI compilation).
- Hardware: **not done**.

### Hardware check points (when done)

1. Run `TftAdafruitBasic` (pins configured) on a real TFT
   (ILI9341 / ST7789, ...): title and counter displayed, the
   constant field (temp) does not flicker, the changing field
   (count) leaves no afterimage.
2. Digit-count decrease (e.g. 100 -> 99) erases the old display,
   also with a variable-width font (whether the `text_width` /
   `line_height` queries match the real font).
3. Bar percent display and screen-edge clipping; `width()` /
   `height()` tracking after rotation (setRotation).
4. Run alongside a control loop (servo, ...) and confirm SPI
   traffic actually drops with differential drawing (no transfer
   on unchanged updates).
5. If writing TFT_eSPI / LovyanGFX adapters, check the real API
   (text-width query, background-aware drawing) at that time.

## License

See [LICENSE](LICENSE) (Low Copyright Custom License v2.4).
The Japanese text is the authoritative version.

## Internal development material

only and is not included on the public side.
