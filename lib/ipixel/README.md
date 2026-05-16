# ipixel

C++ / Arduino BLE client library for **iPixel Color** LED matrix displays
(the ones that advertise as `LED_BLE_*`). Built on ArduinoBLE (BTstack) and
designed for the **Raspberry Pi Pico W** with PlatformIO.

## Supported displays

The library auto-detects the panel dimensions after connecting. All device
types reported by the iPixel Color protocol are supported, including:

| Type | Size | Type | Size | Type | Size |
|------|-------|------|-------|------|-------|
| 128 | 64x64 | 133 | 64x32 | 141 | 160x32 |
| 129 | 32x32 | 134 | 96x32 | 142 | 128x16 |
| 130 | 32x16 | 135 | 128x32 | 144 | 256x32 |
| 131 | 64x16 | 136 | 48x16 | 148 | 128x64 |
| 132 | 96x16 | 140 | 80x32 | 156 | 16x16 |

...and more (see `_DEVICE_DIMS` in `ipixel.cpp` for the full list).

## Installation

Copy the `lib/ipixel/` folder into your PlatformIO project's `lib/` directory
and configure your `platformio.ini` for the Pico W:

```ini
[env:rpipicow]
platform = https://github.com/maxgerhardt/platform-raspberrypi.git
board = rpipicow
framework = arduino
board_build.core = earlephilhower
lib_ldf_mode = deep+
build_flags =
    -DPIO_FRAMEWORK_ARDUINO_ENABLE_BLUETOOTH=1
monitor_speed = 115200
```

## Quick start

```cpp
#include <Arduino.h>
#include "ipixel.h"

IPixelDisplay disp;

void setup()
{
    Serial.begin(115200);
    delay(1000);

    if (!disp.autoConnect(10)) {
        Serial.println("No display found");
        return;
    }

    disp.power(true);
    disp.brightness(80);
    disp.sendText("Hello!", 0, 255, 0);

    disp.disconnect();
}

void loop() {}
```

## API reference

### Connection

| Method | Description |
|--------|-------------|
| `bool autoConnect(scanSec, timeoutMs)` | Scan for the first `LED_BLE_` device and connect. Returns `true` on success. |
| `bool connect(address, timeoutMs)` | Connect to a known device by BLE address. |
| `void disconnect()` | Disconnect from the device. |
| `bool isConnected()` | Check if the connection is alive. |

After connecting, the display dimensions are available as `disp.width`,
`disp.height`, and `disp.deviceType`.

### Display control

| Method | Description |
|--------|-------------|
| `bool power(on)` | Turn the display on or off. |
| `bool brightness(level)` | Set brightness (`1`-`100`). |
| `bool flip(inverted)` | Flip the display. |
| `bool selectScreen(buf)` | Select screen buffer (`1`-`9`). |
| `bool clear()` | Clear the display. |
| `bool clockMode(style, fmt24, showDate, y, m, d, wd)` | Enter clock mode. |

### Pixel drawing (DIY mode)

| Method | Description |
|--------|-------------|
| `bool enterDiy(clear)` | Enter DIY drawing mode. `clear=true` wipes the canvas. |
| `bool exitDiy(keep)` | Leave DIY mode. `keep=true` keeps the drawing visible. |
| `bool setPixel(x, y, r, g, b, a)` | Set a single pixel. |
| `bool sendPixels(r, g, b, positions, count)` | Send a batch of same-colour pixels. |

### Text

The library includes a built-in 5x7 bitmap font (ASCII 32-126).

| Method | Description |
|--------|-------------|
| `bool sendText(text, r, g, b, x, y, clear)` | Draw a single line of text. |
| `bool sendTextLines(lines, count, clear)` | Draw multiple lines in one session (avoids canvas resets between lines). |
| `bool sendTextScrolling(text, r, g, b, y, delayMs)` | Scroll text right-to-left. Blocks until complete. |
| `static size_t renderText(text, out, max, x, y)` | Render text to pixel positions without sending (useful for custom drawing). |

### Multi-line example

Use `sendTextLines` to draw several lines with different colours and positions
in a single pass:

```cpp
IPixelTextLine lines[] = {
    { "Hello!",  0, 255, 0,    0, 0 },   // green, top row
    { "World!",  255, 80, 0,   0, 8 },   // orange, second row
};
disp.sendTextLines(lines, 2);
```

### Custom pixel drawing

```cpp
disp.enterDiy(true);  // clear canvas

IPixelPos smiley[] = {
    {2,1}, {5,1},             // eyes
    {1,4}, {2,5}, {3,5},     // mouth
    {4,5}, {5,5}, {6,4},
};
disp.sendPixels(255, 255, 0, smiley, 8);  // yellow

disp.exitDiy(true);  // keep drawing
```

## BLE protocol

Communication uses two GATT characteristics on the device:

| UUID | Direction | Purpose |
|------|-----------|---------|
| `0xFA02` | Write (no response) | Send commands |
| `0xFA03` | Notify | Receive responses |

Every command packet is:

```
[2 bytes length LE] [2 bytes opcode LE] [payload...]
```

Length includes the 4-byte header. Packets are chunked into 20-byte BLE writes
with a 15 ms inter-chunk delay.

See `PROTOCOL_REFERENCE.md` in the project root for the full protocol
documentation.

## License

MIT
