
#include "leetcode_ui.h"

#include <Arduino.h>
#include <LittleFS.h>
#include "display.h"

namespace {

constexpr uint16_t IMAGE_WIDTH = 240;
constexpr uint16_t IMAGE_HEIGHT = 240;

constexpr uint32_t IDLE_INTERVAL = 1000;
constexpr uint32_t CELEBRATION_DURATION = 1800;

const char* idleImages[] = {
    "/leetcode/leetcode_idle_1.rgb565",
    "/leetcode/leetcode_idle_2.rgb565",
    "/leetcode/leetcode_idle_3.rgb565"
};

const char* celebrationImage =
    "/leetcode/leetcode_celebration.rgb565";

uint8_t currentIdleFrame = 0;

bool active = false;
bool celebrating = false;

uint32_t lastFrameTime = 0;
uint32_t celebrationStartedAt = 0;

// One scanline = 480 bytes.
// This avoids allocating a full 115,200-byte image buffer.
bool drawRGB565File(const char* path) {

    File file = LittleFS.open(path, "r");

    if (!file) {
        Serial.print("LeetCode artwork missing: ");
        Serial.println(path);
        return false;
    }

    const size_t expectedSize =
        IMAGE_WIDTH * IMAGE_HEIGHT * sizeof(uint16_t);

    if (file.size() != expectedSize) {
        Serial.print("Invalid artwork size: ");
        Serial.println(path);
        file.close();
        return false;
    }

    uint16_t rowBuffer[IMAGE_WIDTH];

    for (uint16_t y = 0; y < IMAGE_HEIGHT; y++) {

        size_t bytesRead = file.read(
            reinterpret_cast<uint8_t*>(rowBuffer),
            sizeof(rowBuffer)
        );

        if (bytesRead != sizeof(rowBuffer)) {
            Serial.println("LeetCode artwork read error.");
            file.close();
            return false;
        }

        tft.drawRGBBitmap(
            0, y,
            rowBuffer,
            IMAGE_WIDTH, 1
        );
    }

    file.close();
    return true;
}

void drawIdleFrame() {

    if (!drawRGB565File(idleImages[currentIdleFrame])) {
        Serial.println("Could not render idle frame.");
    }
}

void drawCelebration() {

    if (!drawRGB565File(celebrationImage)) {
        Serial.println("Could not render celebration artwork.");
    }
}

}

void leetcodeUIBegin() {

    currentIdleFrame = 0;
    active = false;
    celebrating = false;

    Serial.println("LeetCode UI initialized.");
}

void leetcodeUIEnter() {

    active = true;
    celebrating = false;
    currentIdleFrame = 0;

    lastFrameTime = millis();

    Serial.println("Entering LeetCode mode.");

    drawIdleFrame();
}

void leetcodeUIExit() {

    active = false;
    celebrating = false;

    Serial.println("Leaving LeetCode mode.");
}

void leetcodeUINotifyAccepted() {

    if (!active || celebrating) return;

    celebrating = true;
    celebrationStartedAt = millis();

    Serial.println("LeetCode: accepted submission!");

    drawCelebration();
}

void leetcodeUIUpdate() {

    if (!active) return;

    uint32_t now = millis();

    // Keep the celebration visible temporarily.
    if (celebrating) {

        if (now - celebrationStartedAt >= CELEBRATION_DURATION) {

            celebrating = false;

            currentIdleFrame = 0;
            lastFrameTime = now;

            drawIdleFrame();
        }

        return;
    }

    // Cycle the three idle illustrations.
    if (now - lastFrameTime >= IDLE_INTERVAL) {

        lastFrameTime = now;

        currentIdleFrame =
            (currentIdleFrame + 1) % 3;

        drawIdleFrame();
    }
}

bool leetcodeUIIsActive() {
    return active;
}
