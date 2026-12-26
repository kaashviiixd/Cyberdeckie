
#include "display_manager.h"

#include "leetcode_ui.h"
#include "spotify_ui.h"
#include "display.h"
#include "ui.h"

namespace {

enum class DisplayMode {
    HOME,
    LEETCODE,
    SPOTIFY
};

DisplayMode currentMode = DisplayMode::HOME;

bool leetcodeOpen = false;
bool managerInitialized = false;
bool pendingCelebration = false;

void drawHome() {
    drawHomeScreen();
    Serial.println("Display Manager: HOME");
}

}

void displayManagerBegin() {
    currentMode = DisplayMode::HOME;
    leetcodeOpen = false;
    pendingCelebration = false;
    managerInitialized = true;

    leetcodeUIBegin();

    Serial.println("Display Manager initialized.");
}

void displayManagerSetLeetcodeOpen(bool isOpen) {
    leetcodeOpen = isOpen;

    // Don't keep an old celebration queued after the tab is closed.
    if (!isOpen) {
        pendingCelebration = false;
    }
}

void displayManagerNotifyAccepted() {
    if (!leetcodeOpen) {
        return;
    }

    pendingCelebration = true;
    Serial.println("Display Manager: Accepted celebration queued.");
}

void displayManagerUpdate(const SpotifyState& spotifyState) {

    if (!managerInitialized) {
        displayManagerBegin();
    }

    bool spotifyPlaying =
        spotifyState.hasTrack && spotifyState.isPlaying;

    // PRIORITY 1: Spotify
    if (spotifyPlaying) {

        if (currentMode == DisplayMode::LEETCODE) {
            leetcodeUIExit();
        }

        spotifyUIUpdate(spotifyState);

        currentMode = DisplayMode::SPOTIFY;
        return;
    }

    // Finish Spotify's exit transition.
    if (currentMode == DisplayMode::SPOTIFY) {

        SpotifyState inactiveState = spotifyState;
        inactiveState.hasTrack = false;
        inactiveState.isPlaying = false;

        spotifyUIUpdate(inactiveState);

        if (spotifyUIIsActive()) {
            return;
        }

        currentMode = DisplayMode::HOME;
    }

    // PRIORITY 2: LeetCode
    if (leetcodeOpen) {

        if (currentMode != DisplayMode::LEETCODE) {
            leetcodeUIEnter();
            currentMode = DisplayMode::LEETCODE;
        }

        // Play a queued Accepted celebration once LeetCode is visible.
        if (pendingCelebration) {
            leetcodeUINotifyAccepted();
            pendingCelebration = false;
        }

        leetcodeUIUpdate();
        return;
    }

    // PRIORITY 3: Home
    if (currentMode != DisplayMode::HOME) {

        leetcodeUIExit();
        drawHome();

        currentMode = DisplayMode::HOME;
    }
}
