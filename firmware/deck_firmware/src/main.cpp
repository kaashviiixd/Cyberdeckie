
#include <Arduino.h>
#include "config.h"
#include "display.h"
#include "ui.h"

Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

int frame = 0;

void initDisplay() {
    SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);

    delay(300);

    tft.begin(DISPLAY_SPI_SPEED);
    tft.setRotation(0);
    tft.fillScreen(BG);

    tft.drawCircle(120, 120, 116, PURPLE);
    tft.drawCircle(120, 120, 112, PINK);
}

void setup() {
    initDisplay();
    drawHomeScreen();
}

void loop() {
    // Clock updating will be added next.
}