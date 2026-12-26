#include "spotify_manager.h"

#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "spotify_auth.h"
#include "spotify_artwork.h"
#include "spotify_client.h"
#include "spotify_reciever.h"

namespace {
constexpr uint32_t POLL_INTERVAL_MS = 5000;
// Spotify can briefly return 204 during device handoff or network recovery.
// Hold the current disc for a full minute before treating it as stopped.
constexpr uint32_t EMPTY_GRACE_MS = 60000;

enum ManagerStatus : uint8_t {
    WAIT_WIFI,
    AUTH_REQUIRED,
    REFRESHING_TOKEN,
    TOKEN_REFRESH_FAILED,
    POLLING,
    PLAYING,
    PAUSED,
    NO_PLAYBACK,
    API_FORBIDDEN,
    RATE_LIMITED,
    NETWORK_ERROR
};
volatile ManagerStatus currentManagerStatus = WAIT_WIFI;
volatile int lastHttpStatus = 0;

void publishStopped() {
    SpotifyState stopped = spotifyGetState();
    stopped.event = "STOPPED";
    stopped.isPlaying = false;
    stopped.hasTrack = false;
    stopped.trackId = "";
    stopped.trackName = "";
    stopped.artist = "";
    stopped.albumName = "";
    stopped.artworkUrl = "";
    stopped.durationMs = 0;
    stopped.progressMs = 0;
    spotifyReceiverSetState(stopped);
}

void managerTask(void*) {
    uint32_t emptySince = 0;
    uint32_t nextRequestAt = millis();
    for (;;) {
        if (WiFi.status() != WL_CONNECTED) {
            currentManagerStatus = WAIT_WIFI;
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }

        if (!spotifyAuthConfigured()) {
            currentManagerStatus = AUTH_REQUIRED;
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }

        if (!spotifyAuthReady()) {
            if (spotifyAuthRefreshDue()) {
                currentManagerStatus = REFRESHING_TOKEN;
                if (!spotifyAuthRefreshNow()) currentManagerStatus = TOKEN_REFRESH_FAILED;
            } else {
                currentManagerStatus = TOKEN_REFRESH_FAILED;
            }
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }

        if (spotifyAuthRefreshDue()) {
            currentManagerStatus = REFRESHING_TOKEN;
            if (!spotifyAuthRefreshNow()) currentManagerStatus = TOKEN_REFRESH_FAILED;
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }

        if (static_cast<int32_t>(millis() - nextRequestAt) < 0) {
            vTaskDelay(pdMS_TO_TICKS(250));
            continue;
        }

        SpotifyPollResponse response = spotifyClientGetPlayback(spotifyAuthAccessToken());
        lastHttpStatus = response.httpStatus;
        const uint32_t now = millis();
        nextRequestAt = now + POLL_INTERVAL_MS;

        if (response.result == SpotifyPollResult::PLAYBACK) {
            currentManagerStatus = response.state.isPlaying ? PLAYING : PAUSED;
            emptySince = 0;
            SpotifyState previous = spotifyGetState();
            response.state.event = !response.state.isPlaying ? "PAUSED" :
                (!previous.isPlaying ? "PLAY_STARTED" :
                 (previous.trackId != response.state.trackId ? "NEW_TRACK" : ""));
            spotifyReceiverSetState(response.state);
        } else if (response.result == SpotifyPollResult::NO_CONTENT) {
            currentManagerStatus = NO_PLAYBACK;
            SpotifyState previous = spotifyGetState();
            if (previous.isPlaying) {
                if (emptySince == 0) emptySince = now;
                if (now - emptySince >= EMPTY_GRACE_MS) publishStopped();
            }
        } else if (response.result == SpotifyPollResult::UNAUTHORIZED) {
            currentManagerStatus = spotifyAuthRefreshNow() ? POLLING : TOKEN_REFRESH_FAILED;
            nextRequestAt = millis() + 1000;
        } else if (response.result == SpotifyPollResult::RATE_LIMITED) {
            currentManagerStatus = RATE_LIMITED;
            nextRequestAt = now + static_cast<uint32_t>(response.retryAfterSeconds) * 1000UL;
        } else if (response.result == SpotifyPollResult::NOT_AVAILABLE) {
            currentManagerStatus = API_FORBIDDEN;
            nextRequestAt = now + 60000UL;
        } else {
            currentManagerStatus = NETWORK_ERROR;
            Serial.printf("Spotify playback request failed (HTTP status %d).\n", response.httpStatus);
            nextRequestAt = now + 15000UL;
        }
    }
}
}

void spotifyManagerBegin() {
    static bool initialized = false;
    if (initialized) return;
    spotifyArtworkBegin();
    initialized = true;
    Serial.println("Spotify playback updates are supplied by the companion monitor.");
}

const char* spotifyManagerStatus() {
    switch (currentManagerStatus) {
        case WAIT_WIFI: return "waiting_for_wifi";
        case AUTH_REQUIRED: return "authorization_required";
        case REFRESHING_TOKEN: return "refreshing_token";
        case TOKEN_REFRESH_FAILED: return "token_refresh_failed";
        case POLLING: return "polling";
        case PLAYING: return "playing";
        case PAUSED: return "paused";
        case NO_PLAYBACK: return "no_playback";
        case API_FORBIDDEN: return "api_forbidden";
        case RATE_LIMITED: return "rate_limited";
        case NETWORK_ERROR: return "network_error";
        default: return "unknown";
    }
}

int spotifyManagerLastHttpStatus() {
    return lastHttpStatus;
}
