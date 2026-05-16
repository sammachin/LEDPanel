"""
Example: send text to an iPixel Color LED matrix display from a Pico W.

Copy both  ipixel.py  and  main.py  to the Pico W filesystem, then run:

    import main

Or set main.py as the boot script.
"""

import asyncio
from ipixel import IPixelDisplay


async def demo():
    disp = IPixelDisplay()

    # --- Connect -----------------------------------------------------------
    await disp.auto_connect(timeout_ms=15000)

    # --- Basic commands ----------------------------------------------------
    await disp.power(on=True)
    await disp.brightness(80)

    # --- Static text (two lines) -------------------------------------------
    await disp.send_text_lines([
        ("Hello!", (0, 255, 0), 0, 0),
        ("World!", (255, 80, 0), 0, 8),
    ])

    await asyncio.sleep(3)

    # --- Scrolling text ----------------------------------------------------
    await disp.send_text_scrolling(
        "Welcome to Pico W + iPixel!",
        color=(255, 80, 0),
        y_offset=y,
        delay_ms=60,
    )

    # --- Clean up ----------------------------------------------------------
    await disp.disconnect()


# Entry point
asyncio.run(demo())
