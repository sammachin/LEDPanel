"""
iPixel Color BLE protocol library for Raspberry Pi Pico W (MicroPython).

Communicates with LED_BLE_ matrix displays over BLE using the iPixel Color
protocol. Supports sending text (rendered via built-in bitmap font), setting
brightness, power, clock mode, and drawing individual pixels.
"""

import aioble
import bluetooth
import asyncio
import struct
import time

# ---------------------------------------------------------------------------
# BLE UUIDs
# ---------------------------------------------------------------------------
_WRITE_UUID = bluetooth.UUID(0xFA02)
_NOTIFY_UUID = bluetooth.UUID(0xFA03)

# ---------------------------------------------------------------------------
# Command opcodes (little-endian in packets)
# ---------------------------------------------------------------------------
CMD_SET_TIME      = 0x8001
CMD_ERASE         = 0x0102
CMD_DEFAULT_MODE  = 0x8003
CMD_BRIGHTNESS    = 0x8004
CMD_FLIP          = 0x8006
CMD_SELECT_SCREEN = 0x8007
CMD_DIY_MODE      = 0x0104
CMD_SET_PIXEL     = 0x0105
CMD_CLOCK_MODE    = 0x0106
CMD_POWER         = 0x0107

# ---------------------------------------------------------------------------
# Device-type -> (width, height) lookup
# ---------------------------------------------------------------------------
_DEVICE_DIMS = {
    128: (64, 64),  129: (32, 32),  130: (32, 16),  131: (64, 16),
    132: (96, 16),  133: (64, 32),  134: (96, 32),  135: (128, 32),
    136: (48, 16),  137: (48, 24),  138: (48, 32),  139: (80, 16),
    140: (80, 32),  141: (160, 32), 142: (128, 16), 143: (192, 32),
    144: (256, 32), 145: (384, 32), 146: (192, 16), 147: (112, 32),
    148: (128, 64), 149: (256, 64), 150: (96, 48),  151: (96, 64),
    152: (64, 48),  153: (448, 32), 154: (112, 16), 155: (160, 16),
    156: (16, 16),
}

# ---------------------------------------------------------------------------
# Compact 5x7 bitmap font  (ASCII 32-126)
# Each character is 5 bytes; each byte is one column, LSB = top row.
# ---------------------------------------------------------------------------
_FONT_5X7 = (
    b'\x00\x00\x00\x00\x00'  # 32 space
    b'\x00\x00\x5f\x00\x00'  # 33 !
    b'\x00\x07\x00\x07\x00'  # 34 "
    b'\x14\x7f\x14\x7f\x14'  # 35 #
    b'\x24\x2a\x7f\x2a\x12'  # 36 $
    b'\x23\x13\x08\x64\x62'  # 37 %
    b'\x36\x49\x55\x22\x50'  # 38 &
    b'\x00\x05\x03\x00\x00'  # 39 '
    b'\x00\x1c\x22\x41\x00'  # 40 (
    b'\x00\x41\x22\x1c\x00'  # 41 )
    b'\x14\x08\x3e\x08\x14'  # 42 *
    b'\x08\x08\x3e\x08\x08'  # 43 +
    b'\x00\x50\x30\x00\x00'  # 44 ,
    b'\x08\x08\x08\x08\x08'  # 45 -
    b'\x00\x60\x60\x00\x00'  # 46 .
    b'\x20\x10\x08\x04\x02'  # 47 /
    b'\x3e\x51\x49\x45\x3e'  # 48 0
    b'\x00\x42\x7f\x40\x00'  # 49 1
    b'\x42\x61\x51\x49\x46'  # 50 2
    b'\x21\x41\x45\x4b\x31'  # 51 3
    b'\x18\x14\x12\x7f\x10'  # 52 4
    b'\x27\x45\x45\x45\x39'  # 53 5
    b'\x3c\x4a\x49\x49\x30'  # 54 6
    b'\x01\x71\x09\x05\x03'  # 55 7
    b'\x36\x49\x49\x49\x36'  # 56 8
    b'\x06\x49\x49\x29\x1e'  # 57 9
    b'\x00\x36\x36\x00\x00'  # 58 :
    b'\x00\x56\x36\x00\x00'  # 59 ;
    b'\x08\x14\x22\x41\x00'  # 60 <
    b'\x14\x14\x14\x14\x14'  # 61 =
    b'\x00\x41\x22\x14\x08'  # 62 >
    b'\x02\x01\x51\x09\x06'  # 63 ?
    b'\x32\x49\x79\x41\x3e'  # 64 @
    b'\x7e\x11\x11\x11\x7e'  # 65 A
    b'\x7f\x49\x49\x49\x36'  # 66 B
    b'\x3e\x41\x41\x41\x22'  # 67 C
    b'\x7f\x41\x41\x22\x1c'  # 68 D
    b'\x7f\x49\x49\x49\x41'  # 69 E
    b'\x7f\x09\x09\x09\x01'  # 70 F
    b'\x3e\x41\x49\x49\x7a'  # 71 G
    b'\x7f\x08\x08\x08\x7f'  # 72 H
    b'\x00\x41\x7f\x41\x00'  # 73 I
    b'\x20\x40\x41\x3f\x01'  # 74 J
    b'\x7f\x08\x14\x22\x41'  # 75 K
    b'\x7f\x40\x40\x40\x40'  # 76 L
    b'\x7f\x02\x0c\x02\x7f'  # 77 M
    b'\x7f\x04\x08\x10\x7f'  # 78 N
    b'\x3e\x41\x41\x41\x3e'  # 79 O
    b'\x7f\x09\x09\x09\x06'  # 80 P
    b'\x3e\x41\x51\x21\x5e'  # 81 Q
    b'\x7f\x09\x19\x29\x46'  # 82 R
    b'\x46\x49\x49\x49\x31'  # 83 S
    b'\x01\x01\x7f\x01\x01'  # 84 T
    b'\x3f\x40\x40\x40\x3f'  # 85 U
    b'\x1f\x20\x40\x20\x1f'  # 86 V
    b'\x3f\x40\x38\x40\x3f'  # 87 W
    b'\x63\x14\x08\x14\x63'  # 88 X
    b'\x07\x08\x70\x08\x07'  # 89 Y
    b'\x61\x51\x49\x45\x43'  # 90 Z
    b'\x00\x7f\x41\x41\x00'  # 91 [
    b'\x02\x04\x08\x10\x20'  # 92 backslash
    b'\x00\x41\x41\x7f\x00'  # 93 ]
    b'\x04\x02\x01\x02\x04'  # 94 ^
    b'\x40\x40\x40\x40\x40'  # 95 _
    b'\x00\x01\x02\x04\x00'  # 96 `
    b'\x20\x54\x54\x54\x78'  # 97 a
    b'\x7f\x48\x44\x44\x38'  # 98 b
    b'\x38\x44\x44\x44\x20'  # 99 c
    b'\x38\x44\x44\x48\x7f'  # 100 d
    b'\x38\x54\x54\x54\x18'  # 101 e
    b'\x08\x7e\x09\x01\x02'  # 102 f
    b'\x0c\x52\x52\x52\x3e'  # 103 g
    b'\x7f\x08\x04\x04\x78'  # 104 h
    b'\x00\x44\x7d\x40\x00'  # 105 i
    b'\x20\x40\x44\x3d\x00'  # 106 j
    b'\x7f\x10\x28\x44\x00'  # 107 k
    b'\x00\x41\x7f\x40\x00'  # 108 l
    b'\x7c\x04\x18\x04\x78'  # 109 m
    b'\x7c\x08\x04\x04\x78'  # 110 n
    b'\x38\x44\x44\x44\x38'  # 111 o
    b'\x7c\x14\x14\x14\x08'  # 112 p
    b'\x08\x14\x14\x18\x7c'  # 113 q
    b'\x7c\x08\x04\x04\x08'  # 114 r
    b'\x48\x54\x54\x54\x20'  # 115 s
    b'\x04\x3f\x44\x40\x20'  # 116 t
    b'\x3c\x40\x40\x20\x7c'  # 117 u
    b'\x1c\x20\x40\x20\x1c'  # 118 v
    b'\x3c\x40\x30\x40\x3c'  # 119 w
    b'\x44\x28\x10\x28\x44'  # 120 x
    b'\x0c\x50\x50\x50\x3c'  # 121 y
    b'\x44\x64\x54\x4c\x44'  # 122 z
    b'\x00\x08\x36\x41\x00'  # 123 {
    b'\x00\x00\x7f\x00\x00'  # 124 |
    b'\x00\x41\x36\x08\x00'  # 125 }
    b'\x10\x08\x08\x10\x08'  # 126 ~
)


def _font_glyph(ch):
    """Return 5 column-bytes for the given character."""
    idx = ord(ch) - 32
    if idx < 0 or idx > 94:
        idx = 0  # default to space
    off = idx * 5
    return _FONT_5X7[off:off + 5]


def render_text(text, x_off=0, y_off=0):
    """Render *text* into a list of (x, y) pixel positions using the 5x7 font.

    Characters are 5 px wide with a 1 px gap between them.
    Returns a list of (x, y) tuples for every lit pixel.
    """
    pixels = []
    cx = x_off
    for ch in text:
        glyph = _font_glyph(ch)
        for col in range(5):
            bits = glyph[col]
            for row in range(7):
                if bits & (1 << row):
                    pixels.append((cx + col, y_off + row))
            # no need to iterate further if column is 0
        cx += 6  # 5 px glyph + 1 px spacing
    return pixels


# ---------------------------------------------------------------------------
# IPixelDisplay — BLE client
# ---------------------------------------------------------------------------

class IPixelDisplay:
    """Async BLE client for iPixel Color LED matrix displays."""

    def __init__(self):
        self._conn = None
        self._write_ch = None
        self._notify_ch = None
        self.width = 32
        self.height = 16
        self.device_type = None

    # ------------------------------------------------------------------
    # Scanning
    # ------------------------------------------------------------------
    async def scan(self, timeout_ms=10000):
        """Return a list of (aioble result, name) for nearby LED_BLE_ devices."""
        found = []
        async with aioble.scan(timeout_ms, interval_us=30000, window_us=30000) as scanner:
            async for result in scanner:
                name = result.name()
                if name and name.startswith("LED_BLE_"):
                    found.append((result, name))
                    print(f"  Found: {name}  RSSI={result.rssi}")
                    break  # stop scanning once we have a match
        return found

    # ------------------------------------------------------------------
    # Connection
    # ------------------------------------------------------------------
    async def connect(self, scan_result, timeout_ms=10000):
        """Connect to *scan_result* (an aioble ScanResult) and set up chars."""
        print("Connecting …")
        device = scan_result.device
        self._conn = await device.connect(timeout_ms=timeout_ms)
        print("Connected. Discovering services …")

        # Collect all services first so that service discovery finishes
        # (and releases _discover) before we start characteristic discovery.
        services = []
        async for service in self._conn.services():
            services.append(service)
        for service in services:
            # Collect all chars for this service before moving to the next
            chars = []
            async for char in service.characteristics():
                chars.append(char)
            for char in chars:
                if char.uuid == _WRITE_UUID:
                    self._write_ch = char
                elif char.uuid == _NOTIFY_UUID:
                    self._notify_ch = char

        if not self._write_ch:
            raise RuntimeError("Write characteristic not found")

        if self._notify_ch:
            await self._notify_ch.subscribe(notify=True)
            print("Notifications enabled.")

        # Query device info (also syncs time)
        await self._query_device_info()
        print(f"Display: {self.width}x{self.height}  (type={self.device_type})")

    async def disconnect(self):
        if self._conn:
            await self._conn.disconnect()
            self._conn = None
            print("Disconnected.")

    # ------------------------------------------------------------------
    # Low-level write
    # ------------------------------------------------------------------
    async def _write(self, data):
        """Write raw bytes to the device, chunked to 20-byte BLE packets."""
        mv = memoryview(data)
        mtu = 20  # safe default payload
        for i in range(0, len(data), mtu):
            chunk = bytes(mv[i:i + mtu])
            await self._write_ch.write(chunk, response=False)
            # Small delay between chunks to avoid overrunning the device
            if i + mtu < len(data):
                await asyncio.sleep_ms(15)

    async def _send_cmd(self, opcode, payload=b''):
        """Build and send a simple command packet."""
        length = 4 + len(payload)
        pkt = struct.pack('<HH', length, opcode) + payload
        await self._write(pkt)

    async def _read_notify(self, timeout_ms=3000):
        """Wait for a single notification."""
        if not self._notify_ch:
            return None
        try:
            data = await self._notify_ch.notified(timeout_ms=timeout_ms)
            return bytes(data)
        except asyncio.TimeoutError:
            return None

    # ------------------------------------------------------------------
    # Device info
    # ------------------------------------------------------------------
    async def _query_device_info(self):
        """Send get-device-info (also sets time) and parse response."""
        now = time.localtime()
        h, m, s = now[3], now[4], now[5]
        await self._send_cmd(CMD_SET_TIME, bytes([h, m, s, 0]))
        resp = await self._read_notify(timeout_ms=3000)
        if resp and len(resp) >= 5:
            self.device_type = resp[4]
            dims = _DEVICE_DIMS.get(self.device_type)
            if dims:
                self.width, self.height = dims

    # ------------------------------------------------------------------
    # Simple commands
    # ------------------------------------------------------------------
    async def power(self, on=True):
        """Turn the display on or off."""
        await self._send_cmd(CMD_POWER, bytes([1 if on else 0]))

    async def brightness(self, level):
        """Set brightness (1-100)."""
        level = max(1, min(100, level))
        await self._send_cmd(CMD_BRIGHTNESS, bytes([level]))

    async def flip(self, inverted=True):
        """Flip the display (0=normal, 1=inverted)."""
        await self._send_cmd(CMD_FLIP, bytes([1 if inverted else 0]))

    async def select_screen(self, buf=1):
        """Select screen buffer (1-9)."""
        await self._send_cmd(CMD_SELECT_SCREEN, bytes([buf]))

    async def clear(self):
        """Clear display (default mode)."""
        await self._send_cmd(CMD_DEFAULT_MODE)

    async def clock_mode(self, style=0, fmt24=True, show_date=False,
                         year=0, month=0, day=0, weekday=0):
        """Enter clock mode with the given style."""
        await self._send_cmd(CMD_CLOCK_MODE, bytes([
            style,
            1 if fmt24 else 0,
            1 if show_date else 0,
            year, month, day, weekday,
        ]))

    # ------------------------------------------------------------------
    # DIY / pixel drawing
    # ------------------------------------------------------------------
    async def enter_diy(self, clear=True):
        """Enter DIY drawing mode.  *clear*=True clears the canvas first."""
        await self._send_cmd(CMD_DIY_MODE, bytes([1 if clear else 3]))
        await asyncio.sleep_ms(80)

    async def exit_diy(self, keep=True):
        """Leave DIY mode.  *keep*=True keeps the drawing on screen."""
        await self._send_cmd(CMD_DIY_MODE, bytes([2 if keep else 0]))

    async def set_pixel(self, x, y, r, g, b, a=255):
        """Set a single pixel."""
        await self._send_cmd(CMD_SET_PIXEL, bytes([r, g, b, a, x, y]))

    async def send_pixels(self, r, g, b, positions):
        """Send a batch of pixel positions (same colour).

        *positions* is a list of (x, y) tuples.  Automatically split into
        batches of up to 120 positions per packet.
        """
        BATCH = 120
        for i in range(0, len(positions), BATCH):
            batch = positions[i:i + BATCH]
            data = bytearray([0x00, r, g, b])
            for x, y in batch:
                data.append(x)
                data.append(y)
            await self._send_cmd(CMD_SET_PIXEL, bytes(data))
            await asyncio.sleep_ms(30)

    # ------------------------------------------------------------------
    # Text helpers
    # ------------------------------------------------------------------
    async def send_text(self, text, color=(255, 255, 255),
                        x_offset=0, y_offset=0, clear=True):
        """Render *text* with the built-in 5x7 font and send to the display.

        The text is drawn starting at (*x_offset*, *y_offset*).
        If the text is wider than the display, it will be clipped.
        """
        await self.send_text_lines([(text, color, x_offset, y_offset)],
                                   clear=clear)

    async def send_text_lines(self, lines, clear=True):
        """Draw multiple text lines in a single DIY session.

        *lines* is a list of (text, color, x_offset, y_offset) tuples.
        Each line can have its own colour and position.
        """
        await self.enter_diy(clear=clear)
        total = 0
        for text, color, x_offset, y_offset in lines:
            r, g, b = color
            pixels = render_text(text, x_offset, y_offset)
            pixels = [(x, y) for x, y in pixels
                       if 0 <= x < self.width and 0 <= y < self.height]
            if pixels:
                total += len(pixels)
                await self.send_pixels(r, g, b, pixels)
        await self.exit_diy(keep=True)
        print(f"Drawing {total} pixels … Done.")

    async def send_text_scrolling(self, text, color=(255, 255, 255),
                                  y_offset=0, delay_ms=50):
        """Scroll *text* across the display from right to left.

        This repeatedly redraws the text at shifting offsets.  Press Ctrl-C
        (KeyboardInterrupt) to stop.
        """
        r, g, b = color
        all_pixels = render_text(text, 0, y_offset)
        if not all_pixels:
            return
        text_width = max(x for x, y in all_pixels) + 1

        await self.enter_diy(clear=True)
        try:
            offset = self.width
            while offset > -text_width:
                # Build shifted + clipped pixel list
                frame = [(x + offset, y) for x, y in all_pixels
                         if 0 <= x + offset < self.width
                         and 0 <= y < self.height]

                # Clear then draw
                await self._send_cmd(CMD_DIY_MODE, bytes([1]))
                await asyncio.sleep_ms(20)
                if frame:
                    await self.send_pixels(r, g, b, frame)

                await asyncio.sleep_ms(delay_ms)
                offset -= 1
        except KeyboardInterrupt:
            pass
        finally:
            await self.exit_diy(keep=True)

    # ------------------------------------------------------------------
    # Convenience: scan + connect to first device
    # ------------------------------------------------------------------
    async def auto_connect(self, timeout_ms=10000):
        """Scan and connect to the first LED_BLE_ device found."""
        print("Scanning for LED_BLE_ devices …")
        results = await self.scan(timeout_ms)
        if not results:
            raise RuntimeError("No LED_BLE_ device found!")
        # Ensure the GAP scan is fully stopped before service discovery
        ble = bluetooth.BLE()
        ble.gap_scan(None)
        await asyncio.sleep_ms(250)
        await self.connect(results[0][0])
