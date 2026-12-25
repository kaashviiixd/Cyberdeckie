
#include "ui.h"

void heart(int x, int y, uint16_t c) {
    tft.fillCircle(x-4, y, 5, c);
    tft.fillCircle(x+4, y, 5, c);
    tft.fillTriangle(x-9, y, x+9, y, x, y+13, c);
}

void star(int x, int y, uint16_t c) {
    tft.drawLine(x-5, y, x+5, y, c);
    tft.drawLine(x, y-5, x, y+5, c);
    tft.drawPixel(x, y, c);
}

void drawPet(int y, bool blink) {
    tft.fillCircle(120, y, 46, LIGHT);
    tft.drawCircle(120, y, 46, PINK);

    tft.fillCircle(91, y+12, 7, PINK);
    tft.fillCircle(149, y+12, 7, PINK);

    if (blink) {
        tft.drawLine(99, y-5, 108, y-5, BG);
        tft.drawLine(132, y-5, 141, y-5, BG);
    } else {
        tft.fillCircle(104, y-5, 4, BG);
        tft.fillCircle(136, y-5, 4, BG);
        tft.fillCircle(105, y-7, 1, WHITE);
        tft.fillCircle(137, y-7, 1, WHITE);
    }

    tft.drawLine(116, y+12, 120, y+15, BG);
    tft.drawLine(120, y+15, 124, y+12, BG);
}

void drawAuraScreen(int frame) {

    tft.fillRect(35, 65, 170, 120, BG);

    tft.setTextColor(PINK);
    tft.setTextSize(2);
    tft.setCursor(91, 35);
    tft.print("AURA");

    star(53, 85, frame%2 ? WHITE : YELLOW);
    star(185, 95, frame%2 ? PURPLE : WHITE);
    star(55, 165, YELLOW);
    star(180, 165, PINK);

    heart(69, 110+(frame%3)*4, PINK);
    heart(171, 125-(frame%3)*4, PURPLE);

    int bounce = (frame%2)*5;
    bool blink = (frame%12 == 0);

    drawPet(120+bounce, blink);

    tft.fillRect(55, 190, 130, 30, BG);
    tft.setTextSize(1);
    tft.setTextColor(WHITE);
    tft.setCursor(83, 202);
    tft.print("YOUR CYBERDECK");
}
#include "aura_star_background.h"

void drawHomeScreen() {

    // Draw background
    tft.drawRGBBitmap(
        0, 0,
        auraStarBackground,
        240, 240
    );

    // Draw white clock
    tft.setTextColor(WHITE);
    tft.setTextSize(3);

    const char* timeText = "08:45";

    int16_t x1, y1;
    uint16_t w, h;

    tft.getTextBounds(
        timeText, 0, 0,
        &x1, &y1, &w, &h
    );

    tft.setCursor(
        (240 - w) / 2,
        (240 - h) / 2
    );

    tft.print(timeText);
}