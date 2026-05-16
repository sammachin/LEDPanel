/**
 * @file ipixel.cpp
 * @brief BLE client for iPixel Color LED matrix displays.
 *
 * Uses BTstackLib on the Raspberry Pi Pico W.  The BTstack API is
 * callback-driven; this library wraps it with blocking helpers that
 * spin on BTstack.loop() until each async step completes.
 */

#include "ipixel.h"
#include <cstring>

// BTstack C API headers for direct GATT access
extern "C" {
#include "btstack_event.h"
#include "ble/gatt_client.h"
}

// ── BLE UUIDs ──────────────────────────────────────────────────────
// We match characteristics by value handle UUID string comparison,
// since BTstack 16-bit and 128-bit UUIDs don't always match via memcmp.
static const char *WRITE_UUID_STR  = "FA02";
static const char *NOTIFY_UUID_STR = "FA03";

// ── Device-type → (width, height) lookup ───────────────────────────
struct DeviceDims { uint8_t type; uint16_t w; uint16_t h; };
static const DeviceDims DEVICE_DIMS[] = {
    {128,  64, 64}, {129,  32, 32}, {130,  32, 16}, {131,  64, 16},
    {132,  96, 16}, {133,  64, 20}, {134,  96, 32}, {135, 128, 32},
    {136,  48, 16}, {137,  48, 24}, {138,  48, 32}, {139,  80, 16},
    {140,  80, 32}, {141, 160, 32}, {142, 128, 16}, {143, 192, 32},
    {144, 256, 32}, {145, 384, 32}, {146, 192, 16}, {147, 112, 32},
    {148, 128, 64}, {149, 256, 64}, {150,  96, 48}, {151,  96, 64},
    {152,  64, 48}, {153, 448, 32}, {154, 112, 16}, {155, 160, 16},
    {156,  16, 16},
};
static const size_t DEVICE_DIMS_COUNT = sizeof(DEVICE_DIMS) / sizeof(DEVICE_DIMS[0]);

// ── 5×7 bitmap font (ASCII 32-126) ────────────────────────────────
static const uint8_t FONT_5X7[] = {
    0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x5f,0x00,0x00,
    0x00,0x07,0x00,0x07,0x00, 0x14,0x7f,0x14,0x7f,0x14,
    0x24,0x2a,0x7f,0x2a,0x12, 0x23,0x13,0x08,0x64,0x62,
    0x36,0x49,0x55,0x22,0x50, 0x00,0x05,0x03,0x00,0x00,
    0x00,0x1c,0x22,0x41,0x00, 0x00,0x41,0x22,0x1c,0x00,
    0x14,0x08,0x3e,0x08,0x14, 0x08,0x08,0x3e,0x08,0x08,
    0x00,0x50,0x30,0x00,0x00, 0x08,0x08,0x08,0x08,0x08,
    0x00,0x60,0x60,0x00,0x00, 0x20,0x10,0x08,0x04,0x02,
    0x3e,0x51,0x49,0x45,0x3e, 0x00,0x42,0x7f,0x40,0x00,
    0x42,0x61,0x51,0x49,0x46, 0x21,0x41,0x45,0x4b,0x31,
    0x18,0x14,0x12,0x7f,0x10, 0x27,0x45,0x45,0x45,0x39,
    0x3c,0x4a,0x49,0x49,0x30, 0x01,0x71,0x09,0x05,0x03,
    0x36,0x49,0x49,0x49,0x36, 0x06,0x49,0x49,0x29,0x1e,
    0x00,0x36,0x36,0x00,0x00, 0x00,0x56,0x36,0x00,0x00,
    0x08,0x14,0x22,0x41,0x00, 0x14,0x14,0x14,0x14,0x14,
    0x00,0x41,0x22,0x14,0x08, 0x02,0x01,0x51,0x09,0x06,
    0x32,0x49,0x79,0x41,0x3e, 0x7e,0x11,0x11,0x11,0x7e,
    0x7f,0x49,0x49,0x49,0x36, 0x3e,0x41,0x41,0x41,0x22,
    0x7f,0x41,0x41,0x22,0x1c, 0x7f,0x49,0x49,0x49,0x41,
    0x7f,0x09,0x09,0x09,0x01, 0x3e,0x41,0x49,0x49,0x7a,
    0x7f,0x08,0x08,0x08,0x7f, 0x00,0x41,0x7f,0x41,0x00,
    0x20,0x40,0x41,0x3f,0x01, 0x7f,0x08,0x14,0x22,0x41,
    0x7f,0x40,0x40,0x40,0x40, 0x7f,0x02,0x0c,0x02,0x7f,
    0x7f,0x04,0x08,0x10,0x7f, 0x3e,0x41,0x41,0x41,0x3e,
    0x7f,0x09,0x09,0x09,0x06, 0x3e,0x41,0x51,0x21,0x5e,
    0x7f,0x09,0x19,0x29,0x46, 0x46,0x49,0x49,0x49,0x31,
    0x01,0x01,0x7f,0x01,0x01, 0x3f,0x40,0x40,0x40,0x3f,
    0x1f,0x20,0x40,0x20,0x1f, 0x3f,0x40,0x38,0x40,0x3f,
    0x63,0x14,0x08,0x14,0x63, 0x07,0x08,0x70,0x08,0x07,
    0x61,0x51,0x49,0x45,0x43, 0x00,0x7f,0x41,0x41,0x00,
    0x02,0x04,0x08,0x10,0x20, 0x00,0x41,0x41,0x7f,0x00,
    0x04,0x02,0x01,0x02,0x04, 0x40,0x40,0x40,0x40,0x40,
    0x00,0x01,0x02,0x04,0x00, 0x20,0x54,0x54,0x54,0x78,
    0x7f,0x48,0x44,0x44,0x38, 0x38,0x44,0x44,0x44,0x20,
    0x38,0x44,0x44,0x48,0x7f, 0x38,0x54,0x54,0x54,0x18,
    0x08,0x7e,0x09,0x01,0x02, 0x0c,0x52,0x52,0x52,0x3e,
    0x7f,0x08,0x04,0x04,0x78, 0x00,0x44,0x7d,0x40,0x00,
    0x20,0x40,0x44,0x3d,0x00, 0x7f,0x10,0x28,0x44,0x00,
    0x00,0x41,0x7f,0x40,0x00, 0x7c,0x04,0x18,0x04,0x78,
    0x7c,0x08,0x04,0x04,0x78, 0x38,0x44,0x44,0x44,0x38,
    0x7c,0x14,0x14,0x14,0x08, 0x08,0x14,0x14,0x18,0x7c,
    0x7c,0x08,0x04,0x04,0x08, 0x48,0x54,0x54,0x54,0x20,
    0x04,0x3f,0x44,0x40,0x20, 0x3c,0x40,0x40,0x20,0x7c,
    0x1c,0x20,0x40,0x20,0x1c, 0x3c,0x40,0x30,0x40,0x3c,
    0x44,0x28,0x10,0x28,0x44, 0x0c,0x50,0x50,0x50,0x3c,
    0x44,0x64,0x54,0x4c,0x44, 0x00,0x08,0x36,0x41,0x00,
    0x00,0x00,0x7f,0x00,0x00, 0x00,0x41,0x36,0x08,0x00,
    0x10,0x08,0x08,0x10,0x08,
};

// ── Static state ───────────────────────────────────────────────────
BLEDevice         IPixelDisplay::_device;
BLECharacteristic IPixelDisplay::_writeCh;
BLECharacteristic IPixelDisplay::_notifyCh;
bool              IPixelDisplay::_writeChFound   = false;
bool              IPixelDisplay::_notifyChFound  = false;

gatt_client_service_t IPixelDisplay::_services[IPixelDisplay::MAX_SERVICES];
size_t            IPixelDisplay::_serviceCount   = 0;
gatt_client_characteristic_t IPixelDisplay::_rawWriteCh;
gatt_client_characteristic_t IPixelDisplay::_rawNotifyCh;

char              IPixelDisplay::_preferredAddr[18] = {0};

volatile bool     IPixelDisplay::_scanDone       = false;
volatile bool     IPixelDisplay::_connectDone    = false;
volatile bool     IPixelDisplay::_connectOk      = false;
volatile bool     IPixelDisplay::_svcDiscDone    = false;
volatile bool     IPixelDisplay::_charDiscDone   = false;
volatile bool     IPixelDisplay::_subscribeDone  = false;
volatile bool     IPixelDisplay::_connected      = false;

volatile bool     IPixelDisplay::_notifyReady    = false;
uint8_t           IPixelDisplay::_notifyBuf[64];
volatile size_t   IPixelDisplay::_notifyLen      = 0;

// ── Constructor ────────────────────────────────────────────────────

IPixelDisplay::IPixelDisplay() {}

void IPixelDisplay::setAddress(const char *mac)
{
    if (mac && mac[0]) {
        strncpy(_preferredAddr, mac, sizeof(_preferredAddr) - 1);
        _preferredAddr[sizeof(_preferredAddr) - 1] = '\0';
        // Uppercase for consistent comparison
        for (char *p = _preferredAddr; *p; p++) {
            if (*p >= 'a' && *p <= 'f') *p -= 32;
        }
    } else {
        _preferredAddr[0] = '\0';
    }
}

// ── Wait helper ────────────────────────────────────────────────────

bool IPixelDisplay::waitFor(volatile bool &flag, uint32_t timeoutMs)
{
    uint32_t deadline = millis() + timeoutMs;
    while (!flag && millis() < deadline) {
        BTstack.loop();
    }
    return flag;
}

// ── BTstack callbacks ──────────────────────────────────────────────

void IPixelDisplay::onAdvertisement(BLEAdvertisement *adv)
{
    if (_scanDone) return;  // already found one

    // Must be an LED_BLE_ device
    if (!adv->nameHasPrefix("LED_BLE_")) return;

    const char *addr = adv->getBdAddr()->getAddressString();

    // If a preferred address is set, only connect to that one
    if (_preferredAddr[0]) {
        // Case-insensitive MAC comparison
        char upper[18];
        strncpy(upper, addr, sizeof(upper) - 1);
        upper[sizeof(upper) - 1] = '\0';
        for (char *p = upper; *p; p++) {
            if (*p >= 'a' && *p <= 'f') *p -= 32;
        }
        if (strcmp(upper, _preferredAddr) != 0) return;
    }

    Serial.printf("Found %s (RSSI %d)\n", addr, adv->getRssi());
    _scanDone = true;
    BTstack.bleStopScanning();
    BTstack.bleConnect(adv, 10000);
}

void IPixelDisplay::onConnected(BLEStatus status, BLEDevice *device)
{
    if (status == BLE_STATUS_OK) {
        Serial.println("Connected.");
        _device = *device;
        _connectOk = true;
        _connected = true;
    } else {
        Serial.println("Connection failed.");
        _connectOk = false;
    }
    _connectDone = true;
}

void IPixelDisplay::onDisconnected(BLEDevice *device)
{
    (void)device;
    Serial.println("Disconnected.");
    _connected = false;
}

// ── Direct BTstack GATT packet handler ────────────────────────────
// BTstackLib's extract_service / extract_characteristic use wrong
// packet offsets (off by 4) in newer BTstack versions.  We call the
// BTstack C API directly and deserialize with the correct offsets.

static bool uuidContains16(const uint8_t *uuid128, uint16_t target)
{
    // Check uuid16 shortcut first
    if (uuid_has_bluetooth_prefix((uint8_t *)uuid128)) {
        uint32_t uuid32 = big_endian_read_32(uuid128, 0);
        return (uint16_t)uuid32 == target;
    }
    return false;
}

void IPixelDisplay::gattHandler(uint8_t packet_type, uint16_t channel,
                                uint8_t *packet, uint16_t size)
{
    (void)channel;
    (void)size;
    if (packet_type != HCI_EVENT_PACKET) return;

    switch (hci_event_packet_get_type(packet)) {
    case GATT_EVENT_SERVICE_QUERY_RESULT: {
        gatt_client_service_t svc;
        gatt_client_deserialize_service(packet, 8, &svc);
        if (_serviceCount < MAX_SERVICES) {
            _services[_serviceCount++] = svc;
        }
        break;
    }
    case GATT_EVENT_CHARACTERISTIC_QUERY_RESULT: {
        gatt_client_characteristic_t ch;
        gatt_client_deserialize_characteristic(packet, 8, &ch);
        if (uuidContains16(ch.uuid128, 0xFA02)) {
            _rawWriteCh = ch;
            _writeCh = BLECharacteristic(ch);
            _writeChFound = true;
        } else if (uuidContains16(ch.uuid128, 0xFA03)) {
            _rawNotifyCh = ch;
            _notifyCh = BLECharacteristic(ch);
            _notifyChFound = true;
        }
        break;
    }
    case GATT_EVENT_NOTIFICATION: {
        uint16_t value_len = gatt_event_notification_get_value_length(packet);
        const uint8_t *value = gatt_event_notification_get_value(packet);
        size_t n = (value_len < sizeof(_notifyBuf)) ? value_len : sizeof(_notifyBuf);
        memcpy(_notifyBuf, value, n);
        _notifyLen   = n;
        _notifyReady = true;
        break;
    }
    case GATT_EVENT_QUERY_COMPLETE:
        // Fires when any GATT operation finishes (discovery, subscribe, etc.)
        if (!_svcDiscDone) {
            _svcDiscDone = true;
        } else if (_svcDiscDone && !_charDiscDone) {
            _charDiscDone = true;
        } else if (!_subscribeDone) {
            _subscribeDone = true;
        }
        break;
    default:
        break;
    }
}

gatt_client_notification_t IPixelDisplay::_notifyListener;

// ── Connection ─────────────────────────────────────────────────────

bool IPixelDisplay::autoConnect(uint32_t scanSeconds, uint32_t connectTimeoutMs)
{
    // Reset state
    _scanDone = false;
    _connectDone = false;
    _connectOk = false;
    _svcDiscDone = false;
    _charDiscDone = false;
    _subscribeDone = false;
    _writeChFound = false;
    _notifyChFound = false;
    _connected = false;
    _serviceCount = 0;

    // Register BTstackLib callbacks (scan, connect, disconnect, notifications)
    BTstack.setBLEAdvertisementCallback(onAdvertisement);
    BTstack.setBLEDeviceConnectedCallback(onConnected);
    BTstack.setBLEDeviceDisconnectedCallback(onDisconnected);
    BTstack.setup();

    // ── Step 1: Scan ──────────────────────────────────────────────
    Serial.println("Scanning ...");
    BTstack.bleStartScanning();
    if (!waitFor(_scanDone, scanSeconds * 1000)) {
        BTstack.bleStopScanning();
        Serial.println("No LED_BLE_ device found.");
        return false;
    }

    // ── Step 2: Connect (bleConnect was called from onAdvertisement)
    if (!waitFor(_connectDone, connectTimeoutMs)) {
        Serial.println("Connection timed out.");
        return false;
    }
    if (!_connectOk) {
        Serial.println("Connection failed.");
        return false;
    }

    // ── Step 3: Discover services (direct BTstack C API) ───────────
    gatt_client_discover_primary_services(gattHandler, _device.getHandle());
    if (!waitFor(_svcDiscDone, 10000)) {
        Serial.println("Service discovery timed out.");
        return false;
    }

    // ── Step 4: Discover chars for each service (direct C API) ────
    for (size_t si = 0; si < _serviceCount; si++) {
        _charDiscDone = false;
        int rc = gatt_client_discover_characteristics_for_service(
            gattHandler, _device.getHandle(), &_services[si]);
        if (rc != 0) continue;
        if (!waitFor(_charDiscDone, 5000)) continue;
        if (_writeChFound && _notifyChFound) break;
    }

    if (!_writeChFound) {
        Serial.println("Write characteristic not found.");
        return false;
    }

    // ── Step 5: Subscribe to notifications (direct C API) ──────────
    if (_notifyChFound) {
        gatt_client_listen_for_characteristic_value_updates(
            &_notifyListener, gattHandler, _device.getHandle(), &_rawNotifyCh);
        gatt_client_write_client_characteristic_configuration(
            gattHandler, _device.getHandle(), &_rawNotifyCh,
            GATT_CLIENT_CHARACTERISTICS_CONFIGURATION_NOTIFICATION);
        waitFor(_subscribeDone, 3000);
    }

    // ── Step 6: Query device info ─────────────────────────────────
    queryDeviceInfo();
    Serial.printf("Display: %ux%u  (type=%u)\n", width, height, deviceType);
    return true;
}

void IPixelDisplay::disconnect()
{
    if (_connected) {
        BTstack.bleDisconnect(&_device);
        _connected = false;
    }
}

bool IPixelDisplay::isConnected() const
{
    return _connected && _writeChFound;
}

// ── Low-level write ────────────────────────────────────────────────

bool IPixelDisplay::writeRaw(const uint8_t *data, size_t len)
{
    if (!_writeChFound) return false;
    const size_t mtu = 20;
    for (size_t i = 0; i < len; i += mtu) {
        size_t chunk = ((len - i) < mtu) ? (len - i) : mtu;
        int retries = 50;
        int result;
        do {
            result = _device.writeCharacteristicWithoutResponse(
                &_writeCh, (uint8_t *)(data + i), chunk);
            if (result != 0) {
                BTstack.loop();
                delay(10);
            }
        } while (result != 0 && --retries > 0);
        if (result != 0) return false;
        BTstack.loop();
        delay(20);
        BTstack.loop();
    }
    return true;
}

bool IPixelDisplay::sendCmd(uint16_t opcode, const uint8_t *payload, size_t len)
{
    size_t pktLen = 4 + len;
    uint8_t pkt[260];
    if (pktLen > sizeof(pkt)) return false;
    pkt[0] = pktLen & 0xFF;
    pkt[1] = (pktLen >> 8) & 0xFF;
    pkt[2] = opcode & 0xFF;
    pkt[3] = (opcode >> 8) & 0xFF;
    if (len > 0 && payload) {
        memcpy(pkt + 4, payload, len);
    }
    return writeRaw(pkt, pktLen);
}

// ── Device info ────────────────────────────────────────────────────

bool IPixelDisplay::queryDeviceInfo()
{
    uint32_t sec = millis() / 1000;
    uint8_t h = (sec / 3600) % 24;
    uint8_t m = (sec / 60) % 60;
    uint8_t s = sec % 60;
    uint8_t payload[] = { h, m, s, 0 };

    _notifyReady = false;
    if (!sendCmd(IPIXEL_CMD_SET_TIME, payload, sizeof(payload))) return false;

    // Wait for notification
    if (waitFor(_notifyReady, 3000) && _notifyLen >= 5) {
        deviceType = _notifyBuf[4];
        for (size_t i = 0; i < DEVICE_DIMS_COUNT; i++) {
            if (DEVICE_DIMS[i].type == deviceType) {
                width  = DEVICE_DIMS[i].w;
                height = DEVICE_DIMS[i].h;
                break;
            }
        }
    }
    return true;
}

// ── Simple commands ────────────────────────────────────────────────

bool IPixelDisplay::power(bool on)
{
    uint8_t p = on ? 1 : 0;
    return sendCmd(IPIXEL_CMD_POWER, &p, 1);
}

bool IPixelDisplay::brightness(uint8_t level)
{
    if (level < 1) level = 1;
    if (level > 100) level = 100;
    return sendCmd(IPIXEL_CMD_BRIGHTNESS, &level, 1);
}

bool IPixelDisplay::flip(bool inverted)
{
    uint8_t p = inverted ? 1 : 0;
    return sendCmd(IPIXEL_CMD_FLIP, &p, 1);
}

bool IPixelDisplay::selectScreen(uint8_t buf)
{
    return sendCmd(IPIXEL_CMD_SELECT_SCREEN, &buf, 1);
}

bool IPixelDisplay::clear()
{
    return sendCmd(IPIXEL_CMD_DEFAULT_MODE);
}

bool IPixelDisplay::clockMode(uint8_t style, bool fmt24, bool showDate,
                              uint8_t year, uint8_t month, uint8_t day,
                              uint8_t weekday)
{
    uint8_t p[] = { style, (uint8_t)(fmt24 ? 1 : 0), (uint8_t)(showDate ? 1 : 0),
                    year, month, day, weekday };
    return sendCmd(IPIXEL_CMD_CLOCK_MODE, p, sizeof(p));
}

// ── DIY / pixel drawing ───────────────────────────────────────────

bool IPixelDisplay::enterDiy(bool clearCanvas)
{
    uint8_t p = clearCanvas ? 1 : 3;
    if (!sendCmd(IPIXEL_CMD_DIY_MODE, &p, 1)) return false;
    delay(80);
    return true;
}

bool IPixelDisplay::exitDiy(bool keep)
{
    uint8_t p = keep ? 2 : 0;
    return sendCmd(IPIXEL_CMD_DIY_MODE, &p, 1);
}

bool IPixelDisplay::setPixel(uint8_t x, uint8_t y,
                             uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    uint8_t p[] = { r, g, b, a, x, y };
    return sendCmd(IPIXEL_CMD_SET_PIXEL, p, sizeof(p));
}

bool IPixelDisplay::sendPixels(uint8_t r, uint8_t g, uint8_t b,
                               const IPixelPos *positions, size_t count)
{
    const size_t BATCH = 120;
    for (size_t i = 0; i < count; i += BATCH) {
        size_t n = ((count - i) < BATCH) ? (count - i) : BATCH;
        size_t payloadLen = 4 + n * 2;
        uint8_t data[248];
        if (payloadLen > sizeof(data)) payloadLen = sizeof(data);
        data[0] = 0x00;
        data[1] = r;
        data[2] = g;
        data[3] = b;
        for (size_t j = 0; j < n; j++) {
            data[4 + j * 2]     = positions[i + j].x;
            data[4 + j * 2 + 1] = positions[i + j].y;
        }
        if (!sendCmd(IPIXEL_CMD_SET_PIXEL, data, payloadLen)) return false;
        if (i + BATCH < count) delay(30);
    }
    return true;
}

// ── Text rendering (static, no BLE) ───────────────────────────────

static const uint8_t *fontGlyph(char ch)
{
    int idx = (int)ch - 32;
    if (idx < 0 || idx > 94) idx = 0;
    return &FONT_5X7[idx * 5];
}

size_t IPixelDisplay::renderText(const char *text, IPixelPos *out, size_t maxOut,
                                 int16_t xOffset, int16_t yOffset, uint8_t scale)
{
    if (scale < 1) scale = 1;
    size_t n = 0;
    int16_t cx = xOffset;
    for (const char *p = text; *p; p++) {
        const uint8_t *glyph = fontGlyph(*p);
        for (int col = 0; col < 5; col++) {
            uint8_t bits = glyph[col];
            for (int row = 0; row < 7; row++) {
                if (bits & (1 << row)) {
                    // Draw a scale×scale block for each font pixel
                    for (uint8_t sy = 0; sy < scale; sy++) {
                        for (uint8_t sx = 0; sx < scale; sx++) {
                            if (n < maxOut) {
                                out[n].x = (uint8_t)(cx + col * scale + sx);
                                out[n].y = (uint8_t)(yOffset + row * scale + sy);
                                n++;
                            }
                        }
                    }
                }
            }
        }
        cx += 6 * scale;
    }
    return n;
}

// ── Text helpers (with BLE) ────────────────────────────────────────

bool IPixelDisplay::sendText(const char *text,
                             uint8_t r, uint8_t g, uint8_t b,
                             int16_t xOffset, int16_t yOffset, bool clearCanvas)
{
    IPixelTextLine line = { text, r, g, b, xOffset, yOffset };
    return sendTextLines(&line, 1, clearCanvas);
}

bool IPixelDisplay::sendTextLines(const IPixelTextLine *lines, size_t count,
                                  bool clearCanvas)
{
    if (!enterDiy(clearCanvas)) return false;

    const size_t MAX_PIX = 2048;
    IPixelPos *buf = new IPixelPos[MAX_PIX];
    if (!buf) return false;

    bool ok = true;
    size_t totalPixels = 0;
    for (size_t i = 0; i < count && ok; i++) {
        size_t n = renderText(lines[i].text, buf, MAX_PIX,
                              lines[i].x_offset, lines[i].y_offset);
        size_t clipped = 0;
        for (size_t j = 0; j < n; j++) {
            if (buf[j].x < width && buf[j].y < height) {
                buf[clipped++] = buf[j];
            }
        }
        if (clipped > 0) {
            totalPixels += clipped;
            ok = sendPixels(lines[i].r, lines[i].g, lines[i].b, buf, clipped);
        }
    }
    delete[] buf;

    exitDiy(true);
    return ok;
}

bool IPixelDisplay::sendTextScrolling(const char *text,
                                      uint8_t r, uint8_t g, uint8_t b,
                                      int16_t yOffset, uint32_t delayMs,
                                      uint8_t scale)
{
    const size_t MAX_PIX = 4096;
    IPixelPos *allPixels = new IPixelPos[MAX_PIX];
    if (!allPixels) return false;

    size_t total = renderText(text, allPixels, MAX_PIX, 0, yOffset, scale);
    if (total == 0) { delete[] allPixels; return true; }

    uint16_t textWidth = 0;
    for (size_t i = 0; i < total; i++) {
        if (allPixels[i].x + 1 > textWidth) textWidth = allPixels[i].x + 1;
    }

    // Bitmap-based diff: 1 bit per pixel, max 256×64 display
    const size_t BMP_BYTES = (256 * 64 + 7) / 8;
    const size_t W = width;
    uint8_t *prevBmp = new uint8_t[BMP_BYTES]();  // zero-init
    uint8_t *curBmp  = new uint8_t[BMP_BYTES]();
    IPixelPos *drawBuf  = new IPixelPos[MAX_PIX];
    IPixelPos *eraseBuf = new IPixelPos[MAX_PIX];
    if (!prevBmp || !curBmp || !drawBuf || !eraseBuf) {
        delete[] allPixels; delete[] prevBmp; delete[] curBmp;
        delete[] drawBuf;   delete[] eraseBuf;
        return false;
    }

    // Enter DIY once — stay in it for the entire scroll
    if (!enterDiy(true)) {
        delete[] allPixels; delete[] prevBmp; delete[] curBmp;
        delete[] drawBuf;   delete[] eraseBuf;
        return false;
    }

    bool ok = true;
    int16_t offset = (int16_t)width;

    while (offset > -(int16_t)textWidth && ok) {
        // Build current frame bitmap
        memset(curBmp, 0, BMP_BYTES);
        for (size_t i = 0; i < total; i++) {
            int16_t sx = (int16_t)allPixels[i].x + offset;
            if (sx >= 0 && sx < (int16_t)W && allPixels[i].y < height) {
                size_t bit = (size_t)allPixels[i].y * 256 + (size_t)sx;
                curBmp[bit >> 3] |= (1 << (bit & 7));
            }
        }

        // Diff: find pixels to erase (in prev, not in cur) and draw (in cur, not in prev)
        size_t eraseCount = 0, drawCount = 0;
        for (uint8_t y = 0; y < height; y++) {
            for (uint8_t x = 0; x < W; x++) {
                size_t bit = (size_t)y * 256 + (size_t)x;
                uint8_t mask = 1 << (bit & 7);
                bool wasLit = (prevBmp[bit >> 3] & mask) != 0;
                bool isLit  = (curBmp[bit >> 3] & mask) != 0;
                if (wasLit && !isLit) {
                    eraseBuf[eraseCount].x = x;
                    eraseBuf[eraseCount].y = y;
                    eraseCount++;
                } else if (isLit && !wasLit) {
                    drawBuf[drawCount].x = x;
                    drawBuf[drawCount].y = y;
                    drawCount++;
                }
            }
        }

        // Send erase (black), then draw (color)
        if (eraseCount > 0) {
            ok = sendPixels(0, 0, 0, eraseBuf, eraseCount);
        }
        if (ok && drawCount > 0) {
            ok = sendPixels(r, g, b, drawBuf, drawCount);
        }

        // Swap bitmaps
        uint8_t *tmp = prevBmp;
        prevBmp = curBmp;
        curBmp = tmp;

        delay(delayMs);
        offset--;
    }

    exitDiy(true);
    delete[] allPixels;
    delete[] prevBmp;
    delete[] curBmp;
    delete[] drawBuf;
    delete[] eraseBuf;
    return ok;
}
