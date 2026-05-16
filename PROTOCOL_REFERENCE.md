# iPIXEL / iPixelColor BLE Protocol Reference
## Extracted from go-ipxl, pypixelcolor, and ha-ipixel-color

---

## 1. BLE UUIDs

```
WRITE_UUID  = "0000fa02-0000-1000-8000-00805f9b34fb"
NOTIFY_UUID = "0000fa03-0000-1000-8000-00805f9b34fb"
CCCD_UUID   = "00002902-0000-1000-8000-00805f9b34fb"
```

All commands are written to WRITE_UUID using write-without-response.
Notifications (ACKs, device info responses) come back on NOTIFY_UUID.

Device name prefix: `"LED_BLE_"`

---

## 2. Simple Command Format (5-byte commands)

Many commands use a simple fixed-length format:

```
[length, 0x00, command_id, command_type, parameter]
```

### Power On/Off
```python
# Power ON:   [0x05, 0x00, 0x07, 0x01, 0x01]
# Power OFF:  [0x05, 0x00, 0x07, 0x01, 0x00]
bytes([5, 0, 7, 1, 1 if on else 0])
```

### Set Brightness (0-100)
```python
# [0x05, 0x00, 0x04, 0x80, level]
bytes([5, 0, 4, 0x80, level])
```

### Clear ROM Data
```python
# [0x04, 0x00, 0x03, 0x80]
bytes([4, 0, 3, 0x80])
```

### Get Device Info
```python
# [0x08, 0x00, 0x01, 0x80, hour, minute, second, language]
bytes([8, 0, 1, 0x80, hour, minute, second, 0])
```

### Set Clock Mode
```python
# [11, 0, 6, 1, style, format_24, show_date, year, month, day, day_of_week]
bytes([11, 0, 6, 1, style, 1_or_0, 1_or_0, year%100, month, day, weekday])
```
- style: 0-8
- format_24: 1=24h, 0=12h
- show_date: 1=show, 0=hide
- weekday: 1=Monday, 7=Sunday

---

## 3. ha-ipixel-color Generic Command Frame (make_command_payload)

```python
def make_command_payload(opcode: int, payload: bytes) -> bytes:
    total_length = len(payload) + 4
    return (
        total_length.to_bytes(2, 'little') +
        opcode.to_bytes(2, 'little') +
        payload
    )
```

Brightness via this format uses opcode `0x8004`.

---

## 4. ACK Protocol

ACK notifications are 5 bytes on NOTIFY_UUID:
```
data[0] == 0x05 and len(data) == 5
```

- `data[4] == 0` or `data[4] == 1` => window ACK (chunk received OK)
- `data[4] == 3` => final ACK (entire transfer complete)

---

## 5. Device Info Response Parsing

Response comes on NOTIFY_UUID after sending the get_device_info command.

### Device Type Byte Mapping (byte -> LED type -> dimensions)

| Response Byte | LED Type | Width x Height |
|---|---|---|
| 128 | 0 | 64x64 |
| 129 | 2 | 32x32 |
| 130 | 4 | 32x16 |
| 131 | 3 | 64x16 |
| 132 | 1 | 96x16 |
| 133 | 5 | 64x20 |
| 134 | 6 | 128x32 |
| 135 | 7 | 144x16 |
| 136 | 8 | 192x16 |
| 137 | 9 | 48x24 |
| 138 | 10 | 64x32 |
| 139 | 11 | 96x32 |
| 140 | 12 | 128x32 |
| 141 | 13 | 96x32 |
| 142 | 14 | 160x32 |
| 143 | 15 | 192x32 |
| 144 | 16 | 256x32 |
| 145 | 17 | 320x32 |
| 146 | 18 | 384x32 |
| 147 | 19 | 448x32 |

Password flag at response byte index 10 (defaults to 255 = no password if response < 11 bytes).

---

## 6. Payload Packet Builder (from go-ipxl)

### Data Type Constants and Byte Encoding

| Type | Value | getDataType bytes |
|---|---|---|
| TYPE_CAMERA | 0 | [0x00, 0x00] |
| TYPE_VIDEO | 1 | [0x01, 0x00] |
| TYPE_IMAGE | 2 | [0x02, 0x00] |
| TYPE_GIF | 3 | [0x03, 0x00] |
| TYPE_TEXT | 4 | [0x00, 0x01] |
| TYPE_DIY_IMAGE | 5 | [0x05, 0x01] |
| TYPE_DIY_IMAGE_UNREDO | 6 | [0x00, 0x00] |
| TYPE_TEM | 7 | [0x04, 0x00] |

### Payload() packet structure

Header length depends on type:
- TYPE_TEXT: 10 bytes
- TYPE_DIY_IMAGE: 5 bytes
- All others: 9 bytes

CRC is included for: IMAGE, VIDEO, GIF, TEXT, TEM

```
Total packet length = len(data) + headerLength + (5 if shouldCrc else 0)

Header layout:
  header[0] = total_length & 0xFF          # length low byte
  header[1] = (total_length >> 8) & 0xFF   # length high byte
  header[2] = dataTypeBytes[0]             # data type byte 0
  header[3] = dataTypeBytes[1]             # data type byte 1
  header[4] = option                       # option byte (0x00 first frame, 0x02 continuation)

  # For types != DIY_IMAGE (headerLength >= 9):
  header[5..8] = int2byte(totalLength)     # frame size as 4 bytes little-endian

Brightness adjustment:
  For each byte in data: newValue = clamp((unsigned_byte * bright) / 100, 0, 255)

CRC section (5 bytes, inserted between header and data):
  crc[0..3] = CRC32(data_or_totalData) as 4 bytes little-endian
  crc[4]    = 2 if TYPE_GIF else 0

Final packet = header + [crc_section] + data
```

### Default values:
- DEFAULT_LED_FRAME_SIZE = 1024
- DEFAULT_BRIGHTNESS = 50

---

## 7. Image/Text Chunking (Window System)

Large payloads are split into windows of ~12KB (12288 bytes).

Each window is a `Window(data=bytes, requires_ack=True)`.

### Image transmission:
- First window: option=0x00
- Subsequent windows: option=0x02
- Each window includes header + CRC32 + pixel data chunk
- After sending each window's chunks via BLE writes, wait for window ACK
- After all windows sent, wait for final ACK

### BLE MTU chunking:
Data in each window is further chunked to fit BLE MTU (typically ~244 bytes for BLE 4.2, or ~20 bytes for older).
Each chunk is written individually via write-without-response to WRITE_UUID.

---

## 8. Text Command (TYPE_TEXT = 4)

### send_text payload structure:
```
3-byte header + animation_byte + speed_byte + rainbow_byte + R + G + B + encoded_char_data
```

Then wrapped with Payload() using:
- dataType = TYPE_TEXT (4) => header is 10 bytes
- getDataType returns [0x00, 0x01]
- CRC is included (shouldCrc = true for TEXT)
- option = 0x00 for first frame, 0x02 for subsequent

### Text encoding details:
- Characters encoded as bitmap blocks
- Character block header: 0x02 for 32x16 chars, 0x00 for 16x8 chars
- Followed by RGB color bytes (3 bytes)
- Then bitmap data with bits reversed per byte
- Emoji block header: 0x09 for 32px height, 0x08 for 16px height
- Emoji payload size as 2-byte little-endian
- Color format: 6-char hex string -> 3 bytes RGB

### Text parameters:
- animation: 0-7 (3 and 4 blocked on non-32x32 devices)
- speed: 0-100
- rainbow_mode: 0-9
- save_slot: 0-255
- font: "CUSONG", "SIMSUN", "VCR_OSD_MONO" or file path

---

## 9. DIY Pixel Commands (from go-ipxl)

### Send individual pixels:
```
header = [0x00, 0x00, 0x05, 0x01, 0x00, R, G, B]
# header[0] = total_length (set after body built)
body = [x1, y1, x2, y2, ...]  # 2 bytes per position
```

Max 120 positions per packet (240 bytes for positions).
Split into chunks if more positions needed.

### DIY Image Mode Constants:
- DIY_IMAGE_FUN_QUIT_NOSAVE_KEEP_PREV = 0
- DIY_IMAGE_FUN_ENTER_CLEAR_CUR_SHOW = 1
- DIY_IMAGE_FUN_QUIT_STILL_CUR_SHOW = 2
- DIY_IMAGE_FUN_ENTER_NO_CLEAR_CUR_SHOW = 3

---

## 10. Transport Layer Summary

1. Build command payload (bytes)
2. Create SendPlan with one or more Windows
3. For each Window:
   a. Chunk window.data into BLE-MTU-sized pieces
   b. Write each chunk to WRITE_UUID (write-without-response)
   c. If window.requires_ack, wait for ACK on NOTIFY_UUID (timeout ~8s)
4. Wait for final ACK (data[4]==3)

---

## 11. Key Helper Functions

### CRC32 (IEEE standard)
```python
import binascii
crc = binascii.crc32(data) & 0xFFFFFFFF
```

### int2byte (integer to 4-byte little-endian)
```python
value.to_bytes(4, 'little')
```

### Brightness adjustment per byte
```python
new_val = min(max((byte_val * brightness) // 100, 0), 255)
```
