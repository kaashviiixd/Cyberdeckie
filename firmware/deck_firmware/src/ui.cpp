
#include "ui.h"
#include "aura_star_background.h"
#include <string.h>
#include <Preferences.h>

// AURA colours
#define AURA_WHITE  0xFFFF
#define AURA_PURPLE 0xC81F

// Existing display regions
#define TIME_X 54
#define TIME_Y 103
#define TIME_W 132
#define TIME_H 42

#define SEC_X 90
#define SEC_Y 148
#define SEC_W 60
#define SEC_H 25

static uint16_t timeBackground[TIME_W * TIME_H];
static uint16_t secondsBackground[SEC_W * SEC_H];

static char previousTime[6] = "";
static char previousSeconds[3] = "";
static String currentWallpaperId = "starlight";
static bool wallpaperPreferenceLoaded = false;

// 5 x 7 custom pixel font
// Each row uses its five lowest bits.
const uint8_t pixelFont[11][7] = {

    // 0
    {0b01110, 0b10001, 0b10011, 0b10101,
     0b11001, 0b10001, 0b01110},

    // 1
    {0b00100, 0b01100, 0b00100, 0b00100,
     0b00100, 0b00100, 0b01110},

    // 2
    {0b01110, 0b10001, 0b00001, 0b00010,
     0b00100, 0b01000, 0b11111},

    // 3
    {0b11110, 0b00001, 0b00001, 0b01110,
     0b00001, 0b00001, 0b11110},

    // 4
    {0b00010, 0b00110, 0b01010, 0b10010,
     0b11111, 0b00010, 0b00010},

    // 5
    {0b11111, 0b10000, 0b10000, 0b11110,
     0b00001, 0b00001, 0b11110},

    // 6
    {0b01110, 0b10000, 0b10000, 0b11110,
     0b10001, 0b10001, 0b01110},

    // 7
    {0b11111, 0b00001, 0b00010, 0b00100,
     0b01000, 0b01000, 0b01000},

    // 8
    {0b01110, 0b10001, 0b10001, 0b01110,
     0b10001, 0b10001, 0b01110},

    // 9
    {0b01110, 0b10001, 0b10001, 0b01111,
     0b00001, 0b00001, 0b01110},

    // :
    {0b00000, 0b00100, 0b00100, 0b00000,
     0b00100, 0b00100, 0b00000}
};

// Convert character into font index
int getGlyphIndex(char c) {

    if (c >= '0' && c <= '9')
        return c - '0';

    if (c == ':')
        return 10;

    return -1;
}

// Draw one pixel-font character
void drawPixelGlyph(
    char c,
    int x,
    int y,
    int scale,
    uint16_t colour
) {

    int index = getGlyphIndex(c);

    if (index < 0) return;

    for (int row = 0; row < 7; row++) {

        for (int col = 0; col < 5; col++) {

            if (pixelFont[index][row] & (1 << (4 - col))) {

                tft.fillRect(
                    x + col * scale,
                    y + row * scale,
                    scale,
                    scale,
                    colour
                );
            }
        }
    }
}

// Draw centred pixel-font text
void drawPixelText(
    const char* text,
    int y,
    int scale,
    uint16_t colour
) {

    int length = strlen(text);

    int totalWidth = length * 6 * scale;

    int x = (240 - totalWidth) / 2;

    for (int i = 0; i < length; i++) {

        drawPixelGlyph(
            text[i],
            x + i * 6 * scale,
            y,
            scale,
            colour
        );
    }
}

// Save original wallpaper section

// Draw a deterministic star
void drawAuraStar(int x, int y, uint16_t colour, int size = 2) {
    tft.fillCircle(x, y, size, colour);
}

// Draw a pixel butterfly
void drawButterfly(int x, int y, uint16_t colour) {
    tft.fillRect(x, y, 5, 5, colour);
    tft.fillRect(x + 7, y, 5, 5, colour);
    tft.fillRect(x + 2, y + 5, 3, 4, colour);
    tft.fillRect(x + 7, y + 5, 3, 4, colour);
    tft.drawFastVLine(x + 6, y + 2, 9, AURA_WHITE);
}

// Draw LUNAR wallpaper
void drawLunar() {
    tft.fillScreen(0x0841);

    // Moon
    tft.fillCircle(120, 52, 34, 0xFFFF);
    tft.fillCircle(136, 40, 32, 0x0841);

    // Moon craters
    tft.drawCircle(104, 47, 5, 0xBDF7);
    tft.drawCircle(119, 62, 7, 0xBDF7);
    tft.drawCircle(133, 32, 4, 0xBDF7);

    // Stars
    drawAuraStar(48, 48, AURA_WHITE, 2);
    drawAuraStar(185, 65, AURA_WHITE, 2);
    drawAuraStar(75, 75, AURA_WHITE, 1);
    drawAuraStar(205, 105, AURA_WHITE, 2);
    drawAuraStar(35, 190, AURA_WHITE, 2);
    drawAuraStar(185, 205, AURA_WHITE, 2);

    // Bottom lunar horizon
    tft.drawCircle(120, 258, 83, 0x7BEF);
    tft.drawCircle(120, 258, 70, 0xBDF7);
}

// Draw GALAXY wallpaper
void drawGalaxy() {
    tft.fillScreen(0x0841);

    // Cosmic stars
    drawAuraStar(28, 30, AURA_WHITE, 2);
    drawAuraStar(65, 55, 0xDADF, 2);
    drawAuraStar(192, 35, AURA_WHITE, 2);
    drawAuraStar(215, 85, 0xDADF, 2);
    drawAuraStar(30, 205, AURA_WHITE, 2);
    drawAuraStar(195, 210, 0xDADF, 2);
    drawAuraStar(160, 65, AURA_WHITE, 1);

    // Violet cosmic rings
    tft.drawCircle(120, 48, 39, 0x801F);
    tft.drawCircle(120, 48, 32, 0xB81F);
    tft.drawCircle(120, 48, 24, 0xC81F);

    // Planet
    tft.fillCircle(120, 48, 12, 0x801F);
    tft.fillCircle(116, 44, 5, 0xC81F);

    // Bottom orbital detail
    tft.drawCircle(120, 218, 42, 0x801F);
    tft.drawCircle(120, 218, 34, 0xB81F);
    tft.fillCircle(120, 218, 5, 0xC81F);
}

// Draw PIXEL DREAM wallpaper
void drawPixelDream() {
    tft.fillScreen(0x0841);

    // Pixel butterflies
    drawButterfly(37, 40, 0xF81F);
    drawButterfly(177, 45, 0xDADF);
    drawButterfly(30, 195, 0xC81F);
    drawButterfly(184, 195, 0xF81F);

    // Pixel stars
    tft.fillRect(112, 32, 5, 5, AURA_WHITE);
    tft.fillRect(125, 57, 4, 4, 0xDADF);
    tft.fillRect(65, 78, 5, 5, AURA_WHITE);
    tft.fillRect(175, 85, 5, 5, AURA_WHITE);
    tft.fillRect(110, 207, 5, 5, 0xDADF);
    tft.fillRect(145, 220, 5, 5, AURA_WHITE);

    // Decorative pixel borders
    for (int x = 75; x < 165; x += 15) {
        tft.fillRect(x, 12, 5, 5, 0xC81F);
        tft.fillRect(x, 225, 5, 5, 0xC81F);
    }
}

// Draw selected wallpaper
bool drawWallpaperBase(const String& id) {
    if (id == "starlight") {
        tft.drawRGBBitmap(0, 0, auraStarBackground, 240, 240);
        return true;
    }

    if (id == "lunar") {
        drawLunar();
    }
    else if (id == "galaxy") {
        drawGalaxy();
    }
    else if (id == "pixel-dream") {
        drawPixelDream();
    }
    else {
        return false;
    }

    // Keep the clock area clean on generated wallpapers
    tft.fillRect(40, 95, 160, 82, 0x0841);

    return true;
}

// Save original wallpaper section
void saveBackgroundSection(
    uint16_t* destination,
    int x, int y,
    int width, int height
) {
    for (int row = 0; row < height; row++) {
        for (int col = 0; col < width; col++) {
            destination[row * width + col] =
                auraStarBackground[(y + row) * 240 + (x + col)];
        }
    }
}

// Save the clock background for the selected wallpaper
void saveCurrentClockBackground(const String& id) {
    if (id == "starlight") {
        saveBackgroundSection(
            timeBackground, TIME_X, TIME_Y, TIME_W, TIME_H
        );

        saveBackgroundSection(
            secondsBackground, SEC_X, SEC_Y, SEC_W, SEC_H
        );
    } else {
        for (int i = 0; i < TIME_W * TIME_H; i++)
            timeBackground[i] = 0x0841;

        for (int i = 0; i < SEC_W * SEC_H; i++)
            secondsBackground[i] = 0x0841;
    }
}

void drawHomeScreen() {
    if (!wallpaperPreferenceLoaded) {
        Preferences preferences;
        if (preferences.begin("aura_ui", true)) {
            String saved = preferences.getString("wallpaper", "starlight");
            if (saved == "starlight" || saved == "lunar" ||
                saved == "galaxy" || saved == "pixel-dream") {
                currentWallpaperId = saved;
            }
            preferences.end();
        }
        wallpaperPreferenceLoaded = true;
    }

    drawWallpaperBase(currentWallpaperId);
    saveCurrentClockBackground(currentWallpaperId);

    previousTime[0] = '\0';
    previousSeconds[0] = '\0';
}

void updateClock(
    const char* timeText,
    const char* secondsText
) {
    if (strcmp(timeText, previousTime) != 0) {
        tft.drawRGBBitmap(
            TIME_X, TIME_Y,
            timeBackground,
            TIME_W, TIME_H
        );

        drawPixelText(timeText, 110, 3, AURA_WHITE);
        strcpy(previousTime, timeText);
    }

    if (strcmp(secondsText, previousSeconds) != 0) {
        tft.drawRGBBitmap(
            SEC_X, SEC_Y,
            secondsBackground,
            SEC_W, SEC_H
        );

        drawPixelText(secondsText, 151, 2, AURA_PURPLE);
        strcpy(previousSeconds, secondsText);
    }
}

// Switch wallpaper without losing the current clock
bool drawWallpaper(const String& id) {
    Serial.print("Wallpaper requested: ");
    Serial.println(id);

    if (id != "starlight" &&
        id != "lunar" &&
        id != "galaxy" &&
        id != "pixel-dream") {
        return false;
    }

    char clockTime[sizeof(previousTime)];
    char clockSeconds[sizeof(previousSeconds)];

    strcpy(clockTime, previousTime);
    strcpy(clockSeconds, previousSeconds);

    if (!drawWallpaperBase(id))
        return false;

    saveCurrentClockBackground(id);
    currentWallpaperId = id;
    Preferences preferences;
    if (preferences.begin("aura_ui", false)) {
        preferences.putString("wallpaper", id);
        preferences.end();
    }

    previousTime[0] = '\0';
    previousSeconds[0] = '\0';

    updateClock(
        clockTime[0] ? clockTime : "--:--",
        clockSeconds[0] ? clockSeconds : "--"
    );

    Serial.println("Wallpaper rendered successfully.");
    return true;
}

String uiCurrentWallpaperId() {
    return currentWallpaperId;
}
