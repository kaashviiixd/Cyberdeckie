
#include "ui.h"
#include "aura_star_background.h"

void drawHomeScreen() {

    // Draw the star background once
    tft.drawRGBBitmap(
        0, 0,
        auraStarBackground,
        240, 240
    );
}

void updateClock(const char* timeText, const char* secondsText) {

    // Main clock
    tft.fillRoundRect(57, 98, 126, 43, 8, 0x0000);

    tft.setTextColor(WHITE);
    tft.setTextSize(3);

    int16_t x1, y1;
    uint16_t w, h;

    tft.getTextBounds(
        timeText, 0, 0,
        &x1, &y1, &w, &h
    );

    tft.setCursor((240 - w) / 2, 107);
    tft.print(timeText);

    // Small seconds indicator
    tft.fillRoundRect(99, 148, 42, 23, 5, 0x0000);

    tft.setTextSize(1);
    tft.setTextColor(WHITE);

    tft.getTextBounds(
        secondsText, 0, 0,
        &x1, &y1, &w, &h
    );

    tft.setCursor((240 - w) / 2, 155);
    tft.print(secondsText);
}
