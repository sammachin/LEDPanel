/**
 * @file ipixel.h
 * @brief BLE client library for iPixel Color LED matrix displays (LED_BLE_).
 *
 * Uses BTstackLib on the Raspberry Pi Pico W.
 * All public methods are blocking (they spin on BTstack.loop() until
 * the async operation completes).
 */

#ifndef IPIXEL_H
#define IPIXEL_H

#include <Arduino.h>
#include <BTstackLib.h>

// ── Command opcodes ────────────────────────────────────────────────
#define IPIXEL_CMD_SET_TIME       0x8001
#define IPIXEL_CMD_ERASE          0x0102
#define IPIXEL_CMD_DEFAULT_MODE   0x8003
#define IPIXEL_CMD_BRIGHTNESS     0x8004
#define IPIXEL_CMD_FLIP           0x8006
#define IPIXEL_CMD_SELECT_SCREEN  0x8007
#define IPIXEL_CMD_DIY_MODE       0x0104
#define IPIXEL_CMD_SET_PIXEL      0x0105
#define IPIXEL_CMD_CLOCK_MODE     0x0106
#define IPIXEL_CMD_POWER          0x0107

// ── Pixel position ─────────────────────────────────────────────────
struct IPixelPos {
    uint8_t x;
    uint8_t y;
};

// ── Text line descriptor (for multi-line drawing) ──────────────────
struct IPixelTextLine {
    const char *text;
    uint8_t r, g, b;
    int16_t x_offset;
    int16_t y_offset;
};

// ── Main class ─────────────────────────────────────────────────────
class IPixelDisplay {
public:
    IPixelDisplay();

    /** Set a preferred BLE MAC address (e.g. "CA:47:11:AC:42:8E").
     *  If set, autoConnect will only connect to this device.
     *  Pass nullptr or "" to clear and scan for any LED_BLE_ device. */
    void setAddress(const char *mac);

    /** Scan for LED_BLE_ devices and connect to the first one found
     *  (or the preferred address if set via setAddress).
     *  Returns true on success.  Blocks until connected or timed out. */
    bool autoConnect(uint32_t scanSeconds = 10, uint32_t connectTimeoutMs = 10000);

    /** Disconnect from the device. */
    void disconnect();

    /** Returns true when connected and characteristics are valid. */
    bool isConnected() const;

    // ── Simple commands ────────────────────────────────────────────
    bool power(bool on = true);
    bool brightness(uint8_t level);          // 1-100
    bool flip(bool inverted = true);
    bool selectScreen(uint8_t buf = 1);      // 1-9
    bool clear();
    bool clockMode(uint8_t style = 0, bool fmt24 = true, bool showDate = false,
                   uint8_t year = 0, uint8_t month = 0, uint8_t day = 0,
                   uint8_t weekday = 0);

    // ── DIY / pixel drawing ────────────────────────────────────────
    bool enterDiy(bool clearCanvas = true);
    bool exitDiy(bool keep = true);
    bool setPixel(uint8_t x, uint8_t y, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255);
    bool sendPixels(uint8_t r, uint8_t g, uint8_t b,
                    const IPixelPos *positions, size_t count);

    // ── Text helpers ───────────────────────────────────────────────
    bool sendText(const char *text, uint8_t r = 255, uint8_t g = 255, uint8_t b = 255,
                  int16_t xOffset = 0, int16_t yOffset = 0, bool clearCanvas = true);
    bool sendTextLines(const IPixelTextLine *lines, size_t count, bool clearCanvas = true);
    bool sendTextScrolling(const char *text, uint8_t r = 255, uint8_t g = 255, uint8_t b = 255,
                           int16_t yOffset = 0, uint32_t delayMs = 25,
                           uint8_t scale = 2);

    // ── Static text rendering (no BLE needed) ──────────────────────
    static size_t renderText(const char *text, IPixelPos *out, size_t maxOut,
                             int16_t xOffset = 0, int16_t yOffset = 0,
                             uint8_t scale = 1);

    // ── Display info (populated after connect) ─────────────────────
    uint16_t width  = 32;
    uint16_t height = 16;
    uint8_t  deviceType = 0;

private:
    bool sendCmd(uint16_t opcode, const uint8_t *payload = nullptr, size_t len = 0);
    bool writeRaw(const uint8_t *data, size_t len);
    bool queryDeviceInfo();

    // ── BTstack callback-driven state machine ──────────────────────
    // These are static because BTstack uses C-style function pointers.
    static void onAdvertisement(BLEAdvertisement *adv);
    static void onConnected(BLEStatus status, BLEDevice *device);
    static void onDisconnected(BLEDevice *device);
    /** Direct BTstack GATT packet handler — bypasses BTstackLib's
     *  broken extract_service / extract_characteristic (wrong offsets). */
    static void gattHandler(uint8_t packet_type, uint16_t channel,
                            uint8_t *packet, uint16_t size);

    // Shared state (single-instance library)
    static BLEDevice            _device;
    static BLECharacteristic    _writeCh;
    static BLECharacteristic    _notifyCh;
    static bool                 _writeChFound;
    static bool                 _notifyChFound;

    // Raw GATT structs — stored directly to avoid BTstackLib copy bugs
    static const size_t         MAX_SERVICES = 8;
    static gatt_client_service_t _services[MAX_SERVICES];
    static size_t               _serviceCount;
    static gatt_client_characteristic_t _rawWriteCh;
    static gatt_client_characteristic_t _rawNotifyCh;
    static gatt_client_notification_t   _notifyListener;

    // Preferred BLE address (empty = any LED_BLE_ device)
    static char                 _preferredAddr[18]; // "XX:XX:XX:XX:XX:XX\0"

    // Async completion flags
    static volatile bool        _scanDone;
    static volatile bool        _connectDone;
    static volatile bool        _connectOk;
    static volatile bool        _svcDiscDone;
    static volatile bool        _charDiscDone;
    static volatile bool        _subscribeDone;
    static volatile bool        _connected;

    // Notification receive buffer
    static volatile bool        _notifyReady;
    static uint8_t              _notifyBuf[64];
    static volatile size_t      _notifyLen;

    /** Spin on BTstack.loop() until flag is set or timeout. */
    static bool waitFor(volatile bool &flag, uint32_t timeoutMs);
};

#endif // IPIXEL_H
