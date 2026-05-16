iPixel Color BLE — Raspberry Pi Pico W
======================================

Requirements
------------
- Raspberry Pi Pico W running MicroPython >= 1.21
- The "aioble" library installed

Installing aioble
-----------------
Connect to your Pico W via Thonny or mpremote, then:

    import mip
    mip.install("aioble")

This requires the Pico W to be connected to Wi-Fi first:

    import network
    wlan = network.WLAN(network.STA_IF)
    wlan.active(True)
    wlan.connect("YOUR_SSID", "YOUR_PASSWORD")
    # wait for connection ...
    import mip
    mip.install("aioble")

Alternatively, download aioble from micropython-lib and copy the
aioble/ folder to the Pico's /lib directory manually.

Files
-----
  ipixel.py   — BLE protocol library + 5x7 bitmap font
  main.py     — Demo: static text then scrolling text

Usage
-----
Copy both files to the Pico W (e.g. via Thonny or mpremote cp).
Power on your LED panel, then run:

    import main

The script will:
  1. Scan for nearby LED_BLE_* devices
  2. Connect to the first one found
  3. Display "Hello!" in green for 3 seconds
  4. Scroll "Welcome to Pico W + iPixel!" in orange

API quick-reference
-------------------
    from ipixel import IPixelDisplay
    import asyncio

    async def go():
        d = IPixelDisplay()
        await d.auto_connect()

        await d.brightness(80)           # 1-100
        await d.power(on=True)

        # Static text (clipped to display size)
        await d.send_text("Hi", color=(255,0,0), x_offset=0, y_offset=4)

        # Scrolling text (blocks until text has fully scrolled)
        await d.send_text_scrolling("Hello world!", color=(0,128,255),
                                    y_offset=4, delay_ms=60)

        # Single pixel
        await d.set_pixel(0, 0, 255, 0, 0)

        # Batch pixels (same colour)
        await d.send_pixels(0, 255, 0, [(0,0),(1,1),(2,2)])

        # Other commands
        await d.clear()
        await d.flip(inverted=True)
        await d.select_screen(1)         # 1-9
        await d.clock_mode(style=0, fmt24=True)

        await d.disconnect()

    asyncio.run(go())

Troubleshooting
---------------
- "No LED_BLE_ device found" — make sure the panel is powered on and
  within BLE range (~5 m).  Try increasing timeout_ms.
- Garbled display — try lowering brightness or adding longer delays
  between pixel batches (delay_ms in send_text_scrolling).
- Wrong dimensions — the library auto-detects via the device-info
  response.  You can override: d.width = 64; d.height = 16
