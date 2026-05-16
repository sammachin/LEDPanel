/**
 * Example: send text to an iPixel Color LED matrix display from a Pico W.
 */

#include <Arduino.h>
#include <BTstackLib.h>
#include "ipixel.h"

IPixelDisplay disp;

void setup()
{
    Serial.begin(115200);
    delay(2000);

    // Scan and connect
    if (!disp.autoConnect(10)) {
        Serial.println("Failed to connect. Restarting in 5s ...");
        delay(5000);
        rp2040.restart();
    }

    // Power on and set brightness
    disp.power(true);
    disp.brightness(80);

    // Two lines of text
    IPixelTextLine lines[] = {
        { "Hello!",  0, 255, 0,    0, 0 },   // green, top
        { "World!",  255, 80, 0,   0, 8 },   // orange, bottom
    };
    disp.sendTextLines(lines, 2);

    delay(3000);

    // Scrolling text
    int16_t y = max(0, (disp.height - 7) / 2);
    disp.sendTextScrolling("Welcome to Pico W + iPixel!", 255, 80, 0, y, 60);

    disp.disconnect();
}

void loop()
{
    // Nothing to do
}
