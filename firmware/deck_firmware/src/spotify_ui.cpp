#include "spotify_ui.h"

#include "display.h"
#include "spotify_artwork.h"
#include "ui.h"

#include <math.h>

namespace {
constexpr uint16_t SCREEN_BG = 0x0841;
constexpr uint16_t VINYL_BODY = 0x10A2;
constexpr uint16_t GROOVE = 0x4208;
constexpr uint16_t GROOVE_HIGHLIGHT = 0x8C71;
constexpr uint16_t SILVER = 0xD69A;
constexpr uint16_t PALE = 0xFFFF;
constexpr uint16_t LILAC = 0xDADF;
constexpr int16_t VINYL_X = 120;
constexpr int16_t VINYL_Y = 120;
constexpr uint8_t VINYL_RADIUS = 105;
constexpr uint8_t DISC_RADIUS = 118;

enum class UiMode : uint8_t { HOME, DISSOLVE, PORTAL, REVEAL, ACTIVE, TRACK_CHANGE, EXIT };
UiMode mode = UiMode::HOME;
uint32_t modeStartedAt = 0;
uint32_t lastFrameAt = 0;
uint32_t lastRotationAt = 0;
uint16_t rotationAngle = 0;
uint16_t particleStep = 0;
bool sceneDrawn = false;
bool artworkDrawn = false;
bool restartAfterExit = false;
String displayedTrackId;

void drawVinylBody() {
    rotationAngle = 0;
    tft.fillScreen(0x0000);

    artworkDrawn = spotifyArtworkDrawVinylLabel(
        spotifyGetState().artworkUrl, VINYL_X, VINYL_Y, DISC_RADIUS
    );
    if (!artworkDrawn) {
        // Grey disc = the cover has not loaded yet
        tft.fillCircle(VINYL_X, VINYL_Y, DISC_RADIUS, GROOVE);
        tft.fillCircle(VINYL_X, VINYL_Y, 34, 0x0000);
        tft.drawCircle(VINYL_X, VINYL_Y, 34, SILVER);
    }
    sceneDrawn = true;
}

void advanceVinyl(uint32_t now, bool isPlaying) {
    if (now - lastRotationAt < 60) return;
    lastRotationAt = now;
    if (!isPlaying) return;
    rotationAngle = static_cast<uint16_t>((rotationAngle + 6) % 360);  // clockwise
    spotifyArtworkRotateVinylLabel(rotationAngle);
}

void drawStar(int16_t x, int16_t y, uint16_t colour, uint8_t size) {
    tft.fillRect(x - size, y, size * 2 + 1, 1, colour);
    tft.fillRect(x, y - size, 1, size * 2 + 1, colour);
}

void drawDissolveFrame(uint32_t frame) {
    uint32_t value = 0xA341316CUL + frame * 0xC8013EA4UL;
    for (uint8_t i = 0; i < 14; ++i) {
        value = value * 1664525UL + 1013904223UL;
        const int16_t x = static_cast<int16_t>((value >> 8) % 240);
        value = value * 1664525UL + 1013904223UL;
        const int16_t y = static_cast<int16_t>((value >> 8) % 240);
        const int16_t side = static_cast<int16_t>(4 + ((value >> 25) & 7));
        tft.fillRect(x, y, side, side, SCREEN_BG);
    }
}

void drawPortalFrame(uint16_t step) {
    if (step == 0) tft.fillScreen(SCREEN_BG);
    const int16_t radius = static_cast<int16_t>((step * 7) % 90 + 8);
    for (uint8_t i = 0; i < 8; ++i) {
        const uint16_t angle = static_cast<uint16_t>(i * 45 + step * 19);
        const float radians = angle * 0.0174532925f;
        const int16_t x = VINYL_X + static_cast<int16_t>(cosf(radians) * radius);
        const int16_t y = VINYL_Y + static_cast<int16_t>(sinf(radians) * radius);
        drawStar(x, y, (i & 1) ? LILAC : PALE, static_cast<uint8_t>((i % 3) + 1));
    }
    if (step % 3 == 0) tft.drawCircle(VINYL_X, VINYL_Y, static_cast<int16_t>((step * 5) % 38 + 8), SILVER);
}

void drawExitFrame(uint16_t step) {
    for (uint8_t i = 0; i < 10; ++i) {
        const uint16_t angle = static_cast<uint16_t>(i * 36 + step * 13);
        const float radians = angle * 0.0174532925f;
        const int16_t radius = static_cast<int16_t>(90 - step * 8);
        const int16_t x = VINYL_X + static_cast<int16_t>(cosf(radians) * radius);
        const int16_t y = VINYL_Y + static_cast<int16_t>(sinf(radians) * radius);
        drawStar(x, y, (i & 1) ? LILAC : PALE, 2);
    }
}

void beginExit(uint32_t now) {
    mode = UiMode::EXIT;
    modeStartedAt = now;
    lastFrameAt = 0;
    particleStep = 0;
}
}

void spotifyUIUpdate(const SpotifyState& state) {
    const uint32_t now = millis();
    const bool shouldBeActive = state.hasTrack && state.isPlaying;

    if (mode == UiMode::HOME && shouldBeActive) {
        mode = UiMode::ACTIVE;
        sceneDrawn = false;
        artworkDrawn = false;
        displayedTrackId = "";
        Serial.println("Spotify UI: drawing active vinyl.");
        drawVinylBody();
        displayedTrackId = state.trackId;
        lastRotationAt = now;
    }

    if ((mode == UiMode::DISSOLVE || mode == UiMode::PORTAL || mode == UiMode::REVEAL) && !shouldBeActive) {
        beginExit(now);
    } else if (mode == UiMode::EXIT && shouldBeActive) {
        restartAfterExit = true;
    }

    if (mode == UiMode::DISSOLVE) {
        if (now - lastFrameAt >= 45) {
            lastFrameAt = now;
            drawDissolveFrame(particleStep++);
        }
        if (now - modeStartedAt >= 420) {
            mode = UiMode::PORTAL;
            modeStartedAt = now;
            lastFrameAt = 0;
            particleStep = 0;
        }
        return;
    }

    if (mode == UiMode::PORTAL) {
        if (now - lastFrameAt >= 65) {
            lastFrameAt = now;
            drawPortalFrame(particleStep++);
        }
        if (now - modeStartedAt >= 540) {
            mode = UiMode::REVEAL;
            modeStartedAt = now;
            sceneDrawn = false;
        }
        return;
    }

    if (mode == UiMode::REVEAL) {
        if (!sceneDrawn) drawVinylBody();
        if (now - modeStartedAt >= 380) {
            mode = UiMode::ACTIVE;
            displayedTrackId = state.trackId;
            lastRotationAt = now;
        }
        return;
    }

    if (mode == UiMode::ACTIVE && !shouldBeActive) beginExit(now);

    if (mode == UiMode::ACTIVE && state.trackId != displayedTrackId) {
        mode = UiMode::TRACK_CHANGE;
        modeStartedAt = now;
        sceneDrawn = false;
        artworkDrawn = false;
    }

    if (mode == UiMode::TRACK_CHANGE && !shouldBeActive) beginExit(now);

    if (mode == UiMode::TRACK_CHANGE) {
        advanceVinyl(now, state.isPlaying);
        if (now - modeStartedAt >= 180 && !sceneDrawn) {
            drawVinylBody();
            displayedTrackId = state.trackId;
        }
        if (now - modeStartedAt >= 420) {
            mode = UiMode::ACTIVE;
            modeStartedAt = now;
            lastRotationAt = now;
        }
    }

    if (mode == UiMode::ACTIVE) {
        if (!artworkDrawn && spotifyArtworkIsReady(state.artworkUrl)) {
            artworkDrawn = spotifyArtworkDrawVinylLabel(
                state.artworkUrl, VINYL_X, VINYL_Y, DISC_RADIUS
            );
        }
        advanceVinyl(now, state.isPlaying);
    }

    if (mode == UiMode::EXIT) {
        if (now - lastFrameAt >= 65) {
            lastFrameAt = now;
            drawExitFrame(particleStep++);
        }
        if (now - modeStartedAt >= 390) {
            drawHomeScreen();
            mode = UiMode::HOME;
            sceneDrawn = false;
            artworkDrawn = false;
            displayedTrackId = "";
            if (restartAfterExit && shouldBeActive) {
                restartAfterExit = false;
                mode = UiMode::DISSOLVE;
                modeStartedAt = now;
                particleStep = 0;
                lastFrameAt = 0;
            }
        }
    }
}

bool spotifyUIIsActive() {
    return mode != UiMode::HOME;
}