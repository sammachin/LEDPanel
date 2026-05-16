# LEDPanel

BLE client library for **iPixel Color** LED matrix displays — the ones that advertise as `LED_BLE_*`. Lets you send text, draw pixels, set brightness, and more from a **Raspberry Pi Pico W**.

Two implementations are provided:

- **C++ / Arduino** (PlatformIO) — the `ipixel` library in `lib/ipixel/`
- **MicroPython** — async library in `uPython/`

Both use the same BLE protocol and support the same set of display commands.

## Hardware

- Raspberry Pi Pico W
- Any iPixel Color LED matrix panel (16x16 up to 448x32 — the library auto-detects the dimensions after connecting)

## C++ / PlatformIO

### Setup

Configure `platformio.ini` for the Pico W with Bluetooth enabled:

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

Copy `lib/ipixel/` into your project's `lib/` directory.

### Quick start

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
    disp.sendText("Hello!", 0, 255, 0);   // green text
    disp.disconnect();
}

void loop() {}
```

### API summary

**Connection:** `autoConnect(scanSec, timeoutMs)`, `setAddress(mac)`, `disconnect()`, `isConnected()`

After connecting, `disp.width`, `disp.height`, and `disp.deviceType` are populated automatically.

**Display control:** `power(on)`, `brightness(1-100)`, `flip(inverted)`, `selectScreen(1-9)`, `clear()`, `clockMode(...)`

**Text (built-in 5x7 bitmap font, ASCII 32-126):**

```cpp
// Single line
disp.sendText("Hello!", 0, 255, 0);

// Multiple lines with different colours
IPixelTextLine lines[] = {
    { "Hello!",  0, 255, 0,    0, 0 },   // green, top
    { "World!",  255, 80, 0,   0, 8 },   // orange, bottom
};
disp.sendTextLines(lines, 2);

// Scrolling (blocks until complete)
disp.sendTextScrolling("Welcome!", 255, 80, 0, 4, 25);
```

**Pixel drawing (DIY mode):** `enterDiy(clear)`, `exitDiy(keep)`, `setPixel(x, y, r, g, b)`, `sendPixels(r, g, b, positions, count)`

See `lib/ipixel/README.md` for the full API reference.

## MicroPython

### Setup

Requires MicroPython >= 1.21 and the `aioble` library:

```python
import mip
mip.install("aioble")
```

Copy `uPython/ipixel.py` and `uPython/main.py` to the Pico W.

### Quick start

```python
import asyncio
from ipixel import IPixelDisplay

async def demo():
    disp = IPixelDisplay()
    await disp.auto_connect()

    await disp.power(on=True)
    await disp.brightness(80)
    await disp.send_text("Hello!", color=(0, 255, 0))

    await disp.disconnect()

asyncio.run(demo())
```

See `uPython/README.txt` for more details and troubleshooting.

## Examples

### Serial console (`examples/serial_console/`)

An interactive serial monitor interface for controlling the display. Type commands at 115200 baud:

```
text Hello!              Static text
scroll Hello world!      Scrolling text
color 255 0 0            Set colour (RGB)
two Top | Bottom         Two lines (pipe-separated)
pixel 5 3                Light a single pixel
bright 50                Set brightness (1-100)
clear                    Clear the display
power on|off             Power control
screen 3                 Show saved screen (1-9)
screens 1000 2           Cycle all screens
help                     Show all commands
```

Build and upload with PlatformIO: `pio run -t upload -e rpipicow`

## BLE protocol

Communication uses two GATT characteristics:

| UUID | Direction | Purpose |
|------|-----------|---------|
| `0xFA02` | Write (no response) | Send commands |
| `0xFA03` | Notify | Receive responses / device info |

Command packets are `[2-byte length LE] [2-byte opcode LE] [payload...]`, chunked into 20-byte BLE writes. See `PROTOCOL_REFERENCE.md` for the full protocol documentation.

## License

MIT
