/**
 * Serial console for iPixel Color LED matrix displays.
 *
 * Type commands over the serial monitor (115200 baud, newline-terminated).
 * The display auto-connects on boot.
 *
 * Commands:
 *   text <message>          Show static text (green)
 *   scroll <message>        Scroll text right-to-left
 *   color <r> <g> <b>       Set text colour for subsequent commands
 *   line <y> <message>      Draw text at a specific y offset
 *   two <top> | <bottom>    Draw two lines (pipe-separated)
 *   pixel <x> <y>           Light a single pixel in the current colour
 *   bright <1-100>          Set brightness
 *   clear                   Clear the display
 *   power on|off            Turn display on/off
 *   addr <MAC>              Set preferred BLE address (e.g. CA:47:11:AC:42:8E)
 *   addr clear              Clear preferred address (scan for any)
 *   info                    Print display dimensions and type
 *   reconnect               Disconnect and reconnect
 *   help                    Show this help
 */

#include <Arduino.h>
#include <BTstackLib.h>
#include "ipixel.h"
#include <cstring>
#include <cstdlib>

IPixelDisplay disp;

// Current text colour (default green)
static uint8_t gR = 0, gG = 255, gB = 0;

// ── Helpers ────────────────────────────────────────────────────────

static void printHelp()
{
    Serial.println();
    Serial.println("=== iPixel Serial Console ===");
    Serial.printf( "  Display: %ux%u  (type %u)\n", disp.width, disp.height, disp.deviceType);
    Serial.printf( "  Colour:  (%u, %u, %u)\n", gR, gG, gB);
    Serial.println();
    Serial.println("Commands:");
    Serial.println("  text <message>          Static text");
    Serial.println("  scroll <message>        Scrolling text");
    Serial.println("  color <r> <g> <b>       Set colour (0-255)");
    Serial.println("  line <y> <message>      Text at y offset");
    Serial.println("  two <top> | <bottom>    Two lines (pipe-separated)");
    Serial.println("  pixel <x> <y>           Single pixel");
    Serial.println("  bright <1-100>          Brightness");
    Serial.println("  clear                   Clear display");
    Serial.println("  power on|off            Power control");
    Serial.println("  screen <1-9>            Show saved screen (from iPixel app)");
    Serial.println("  screens [ms] [loops]    Cycle all screens (default 1000ms, 1 loop)");
    Serial.println("  addr <MAC>              Set preferred BLE address");
    Serial.println("  addr clear              Scan for any LED_BLE_ device");
    Serial.println("  info                    Display info");
    Serial.println("  reconnect               Reconnect to display");
    Serial.println("  help                    This help");
    Serial.println();
}

static bool ensureConnected()
{
    if (disp.isConnected()) return true;
    Serial.println("Not connected. Use 'reconnect' to try again.");
    return false;
}

// Skip leading spaces and return pointer to first non-space char
static const char *skipSpaces(const char *p)
{
    while (*p == ' ') p++;
    return p;
}

// ── Command handlers ───────────────────────────────────────────────

static void cmdText(const char *arg)
{
    if (!ensureConnected()) return;
    arg = skipSpaces(arg);
    if (!*arg) { Serial.println("Usage: text <message>"); return; }
    int16_t y = max(0, (disp.height - 7) / 2);
    disp.sendText(arg, gR, gG, gB, 0, y);
}

static void cmdScroll(const char *arg)
{
    if (!ensureConnected()) return;
    arg = skipSpaces(arg);
    if (!*arg) { Serial.println("Usage: scroll <message>"); return; }
    const uint8_t scale = 2;
    int16_t y = max(0, ((int)disp.height - 7 * scale) / 2);
    Serial.println("Scrolling... (wait for it to finish)");
    disp.sendTextScrolling(arg, gR, gG, gB, y, 25, scale);
    Serial.println("Scroll complete.");
}

static void cmdColor(const char *arg)
{
    int r, g, b;
    if (sscanf(arg, "%d %d %d", &r, &g, &b) == 3) {
        gR = constrain(r, 0, 255);
        gG = constrain(g, 0, 255);
        gB = constrain(b, 0, 255);
        Serial.printf("Colour set to (%u, %u, %u)\n", gR, gG, gB);
    } else {
        Serial.println("Usage: color <r> <g> <b>   (0-255 each)");
    }
}

static void cmdLine(const char *arg)
{
    if (!ensureConnected()) return;
    int y;
    char msg[128];
    if (sscanf(arg, "%d %127[^\n]", &y, msg) >= 2) {
        disp.sendText(msg, gR, gG, gB, 0, (int16_t)y);
    } else {
        Serial.println("Usage: line <y> <message>");
    }
}

static void cmdTwo(const char *arg)
{
    if (!ensureConnected()) return;
    // Split on '|'
    const char *pipe = strchr(arg, '|');
    if (!pipe) {
        Serial.println("Usage: two <top text> | <bottom text>");
        return;
    }

    // Extract top line (trim trailing spaces before pipe)
    char top[64] = {0};
    size_t topLen = pipe - arg;
    while (topLen > 0 && arg[topLen - 1] == ' ') topLen--;
    if (topLen >= sizeof(top)) topLen = sizeof(top) - 1;
    strncpy(top, arg, topLen);
    top[topLen] = '\0';
    // Skip leading spaces on top
    const char *topTrimmed = skipSpaces(top);

    // Bottom line (skip pipe + spaces)
    const char *bot = skipSpaces(pipe + 1);

    // Position: top at row 0, bottom at row 8 (or vertically centred for small displays)
    int16_t y1 = 0;
    int16_t y2 = (disp.height > 14) ? 9 : 8;

    IPixelTextLine lines[] = {
        { topTrimmed, gR, gG, gB, 0, y1 },
        { bot,        gR, gG, gB, 0, y2 },
    };
    disp.sendTextLines(lines, 2);
}

static void cmdPixel(const char *arg)
{
    if (!ensureConnected()) return;
    int x, y;
    if (sscanf(arg, "%d %d", &x, &y) == 2) {
        disp.enterDiy(false);  // don't clear
        disp.setPixel((uint8_t)x, (uint8_t)y, gR, gG, gB);
        disp.exitDiy(true);
        Serial.printf("Pixel (%d, %d) set.\n", x, y);
    } else {
        Serial.println("Usage: pixel <x> <y>");
    }
}

static void cmdBright(const char *arg)
{
    if (!ensureConnected()) return;
    int level = atoi(arg);
    if (level >= 1 && level <= 100) {
        disp.brightness((uint8_t)level);
        Serial.printf("Brightness set to %d.\n", level);
    } else {
        Serial.println("Usage: bright <1-100>");
    }
}

static void cmdPower(const char *arg)
{
    if (!ensureConnected()) return;
    arg = skipSpaces(arg);
    if (strncmp(arg, "on", 2) == 0) {
        disp.power(true);
        Serial.println("Power ON.");
    } else if (strncmp(arg, "off", 3) == 0) {
        disp.power(false);
        Serial.println("Power OFF.");
    } else {
        Serial.println("Usage: power on|off");
    }
}

static void cmdScreen(const char *arg)
{
    if (!ensureConnected()) return;
    int n = atoi(arg);
    if (n >= 1 && n <= 9) {
        disp.selectScreen((uint8_t)n);
        Serial.printf("Screen %d selected.\n", n);
    } else {
        Serial.println("Usage: screen <1-9>");
    }
}

static void cmdScreens(const char *arg)
{
    if (!ensureConnected()) return;
    arg = skipSpaces(arg);
    int delayMs = 1000;
    int loops = 1;
    sscanf(arg, "%d %d", &delayMs, &loops);
    if (delayMs < 100) delayMs = 100;
    if (loops < 1) loops = 1;

    Serial.printf("Playing screens 1-9 (%d ms, %d loop%s)...\n",
                  delayMs, loops, loops > 1 ? "s" : "");
    for (int l = 0; l < loops; l++) {
        for (int s = 1; s <= 9; s++) {
            disp.selectScreen((uint8_t)s);
            delay(delayMs);
            BTstack.loop();
        }
    }
    Serial.println("Playback complete.");
}

static void cmdAddr(const char *arg)
{
    arg = skipSpaces(arg);
    if (!*arg) {
        Serial.println("Usage: addr <MAC>  or  addr clear");
        return;
    }
    if (strcmp(arg, "clear") == 0) {
        disp.setAddress(nullptr);
        Serial.println("Preferred address cleared. Will scan for any LED_BLE_ device.");
    } else {
        disp.setAddress(arg);
        Serial.printf("Preferred address set to: %s\n", arg);
    }
}

static void doConnect()
{
    Serial.println("Scanning for LED_BLE_ display...");
    if (disp.autoConnect(10)) {
        disp.power(true);
        disp.brightness(80);
        Serial.printf("Connected! Display: %ux%u (type %u)\n",
                      disp.width, disp.height, disp.deviceType);
    } else {
        Serial.println("Failed to connect. Type 'reconnect' to try again.");
    }
}

// ── Command dispatch ───────────────────────────────────────────────

static void processCommand(char *line)
{
    // Trim trailing \r\n
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n')) {
        line[--len] = '\0';
    }
    if (len == 0) return;

    // Split into command + argument
    const char *cmd = line;
    char *space = strchr(line, ' ');
    const char *arg = "";
    if (space) {
        *space = '\0';
        arg = space + 1;
    }

    if      (strcmp(cmd, "text")      == 0) cmdText(arg);
    else if (strcmp(cmd, "scroll")    == 0) cmdScroll(arg);
    else if (strcmp(cmd, "color")     == 0) cmdColor(arg);
    else if (strcmp(cmd, "colour")    == 0) cmdColor(arg);
    else if (strcmp(cmd, "line")      == 0) cmdLine(arg);
    else if (strcmp(cmd, "two")       == 0) cmdTwo(arg);
    else if (strcmp(cmd, "pixel")     == 0) cmdPixel(arg);
    else if (strcmp(cmd, "bright")    == 0) cmdBright(arg);
    else if (strcmp(cmd, "clear")     == 0) { if (ensureConnected()) { disp.clear(); Serial.println("Cleared."); } }
    else if (strcmp(cmd, "power")     == 0) cmdPower(arg);
    else if (strcmp(cmd, "screen")    == 0) cmdScreen(arg);
    else if (strcmp(cmd, "screens")   == 0) cmdScreens(arg);
    else if (strcmp(cmd, "addr")      == 0) cmdAddr(arg);
    else if (strcmp(cmd, "info")      == 0) {
        Serial.printf("Display: %ux%u  type=%u  connected=%s\n",
                      disp.width, disp.height, disp.deviceType,
                      disp.isConnected() ? "yes" : "no");
    }
    else if (strcmp(cmd, "reconnect") == 0) {
        disp.disconnect();
        doConnect();
    }
    else if (strcmp(cmd, "help") == 0 || strcmp(cmd, "?") == 0) {
        printHelp();
    }
    else {
        Serial.printf("Unknown command: '%s'. Type 'help' for commands.\n", cmd);
    }
}

// ── Arduino entry points ───────────────────────────────────────────

static char inputBuf[256];
static size_t inputPos = 0;

void setup()
{
    Serial.begin(115200);
    delay(1000);

    doConnect();
    printHelp();
    Serial.print("> ");
}

void loop()
{
    BTstack.loop();
    while (Serial.available()) {
        char c = Serial.read();
        if (c == '\n' || c == '\r') {
            if (inputPos > 0) {
                inputBuf[inputPos] = '\0';
                Serial.println();
                processCommand(inputBuf);
                inputPos = 0;
                Serial.print("> ");
            }
        } else if (inputPos < sizeof(inputBuf) - 1) {
            inputBuf[inputPos++] = c;
            Serial.print(c);  // echo
        }
    }
}
