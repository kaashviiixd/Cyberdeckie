#include "spotify_reciever.h"

#include <ArduinoJson.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "spotify_auth.h"
#include "spotify_artwork.h"
#include "spotify_manager.h"

static SpotifyState currentSpotifyState;
static SemaphoreHandle_t spotifyStateMutex = nullptr;
static uint32_t stateRevision = 0;

SpotifyState spotifyGetState() {
    SpotifyState snapshot;
    if (spotifyStateMutex && xSemaphoreTake(spotifyStateMutex, portMAX_DELAY) == pdTRUE) {
        snapshot = currentSpotifyState;
        xSemaphoreGive(spotifyStateMutex);
    }
    return snapshot;
}

bool spotifyGetStateIfChanged(SpotifyState& state, uint32_t& revision) {
    if (!spotifyStateMutex || xSemaphoreTake(spotifyStateMutex, portMAX_DELAY) != pdTRUE) return false;
    const bool changed = revision != stateRevision;
    if (changed) {
        state = currentSpotifyState;
        revision = stateRevision;
    }
    xSemaphoreGive(spotifyStateMutex);
    return changed;
}

void spotifyReceiverSetState(const SpotifyState& state) {
    bool artworkChanged = false;
    if (spotifyStateMutex && xSemaphoreTake(spotifyStateMutex, portMAX_DELAY) == pdTRUE) {
        artworkChanged = currentSpotifyState.artworkUrl != state.artworkUrl;
        currentSpotifyState = state;
        ++stateRevision;
        xSemaphoreGive(spotifyStateMutex);
    }
    // Album art is relayed by the companion over the local network. Avoid
    // starting a second HTTPS download from the ESP32 for the same image.
    (void)artworkChanged;
}

// The web server hands over request bodies as text, which stops at the first
// zero byte. The companion therefore sends the JPEG as base64 text.
static int base64Value(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

// Returns the number of bytes decoded, or 0 if the text is bad or too long.
static size_t decodeBase64(const String& text, uint8_t* out, size_t capacity) {
    uint32_t bits = 0;
    uint8_t bitCount = 0;
    size_t length = 0;
    for (size_t i = 0; i < text.length() && text[i] != '='; ++i) {
        const int value = base64Value(text[i]);
        if (value < 0) return 0;
        bits = (bits << 6) | value;
        bitCount += 6;
        if (bitCount >= 8) {
            bitCount -= 8;
            if (length >= capacity) return 0;
            out[length++] = static_cast<uint8_t>(bits >> bitCount);
        }
    }
    return length;
}

static void handleSpotifyData(WebServer& server) {
    if (!server.hasArg("plain")) {
        server.send(400, "application/json", "{\"error\":\"Missing JSON body\"}");
        return;
    }

    JsonDocument doc;
    if (deserializeJson(doc, server.arg("plain"))) {
        server.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
        return;
    }

    const String event = doc["event"] | "UNKNOWN";
    SpotifyState state = spotifyGetState();
    state.event = event;

    if (event == "STOPPED" || event == "IDLE") {
        state.isPlaying = false;
        state.hasTrack = false;
        spotifyReceiverSetState(state);
        server.send(200, "application/json", "{\"status\":\"stopped\"}");
        return;
    }

    state.trackId = doc["track_id"] | "";
    state.trackName = doc["track_name"] | "";
    state.albumName = doc["album_name"] | "";
    state.artworkUrl = doc["album_artwork"] | "";
    state.artist = "";

    if (doc["artist"].is<const char*>()) {
        state.artist = doc["artist"].as<String>();
    } else if (doc["artists"].is<JsonArray>()) {
        for (JsonVariant value : doc["artists"].as<JsonArray>()) {
            if (!state.artist.isEmpty()) state.artist += ", ";
            state.artist += value.as<String>();
        }
    }

    state.isPlaying = doc["is_playing"] | false;
    state.hasTrack = !state.trackId.isEmpty();
    state.durationMs = doc["duration_ms"] | 0UL;
    state.progressMs = doc["progress_ms"] | 0UL;
    spotifyReceiverSetState(state);

    Serial.printf("Spotify companion update: event=%s playing=%d\n",
                  state.event.c_str(), state.isPlaying ? 1 : 0);
    server.send(200, "application/json", "{\"status\":\"received\"}");
}

void spotifyReceiverBegin(WebServer& server) {
    if (!spotifyStateMutex) spotifyStateMutex = xSemaphoreCreateMutex();
    server.on("/api/spotify", HTTP_GET, [&server]() {
        const SpotifyState state = spotifyGetState();
        JsonDocument response;
        response["is_playing"] = state.isPlaying;
        response["has_track"] = state.hasTrack;
        response["auth_configured"] = spotifyAuthConfigured();
        response["auth_ready"] = spotifyAuthReady();
        response["poll_status"] = spotifyManagerStatus();
        response["poll_http_status"] = spotifyManagerLastHttpStatus();
        response["artwork_cached"] = spotifyArtworkIsReady(state.artworkUrl);
        response["track_name"] = state.trackName;
        response["artist"] = state.artist;
        response["album_name"] = state.albumName;
        response["track_url"] = state.trackId.isEmpty()
            ? String()
            : String("https://open.spotify.com/track/") + state.trackId;
        String body;
        serializeJson(response, body);
        server.send(200, "application/json", body);
    });
    server.on("/spotify", HTTP_POST, [&server]() { handleSpotifyData(server); });
    server.on("/spotify/artwork", HTTP_POST, [&server]() {
        const String url = server.arg("url");
        const size_t offset = static_cast<size_t>(server.arg("offset").toInt());
        const size_t total = static_cast<size_t>(server.arg("total").toInt());
        static uint8_t chunk[2048];
        const size_t length = decodeBase64(server.arg("plain"), chunk, sizeof(chunk));
        const bool stored = spotifyArtworkStoreChunk(url, chunk, length, offset, total);
        if (!stored) {
            Serial.printf("Artwork chunk rejected (offset %u, %u bytes).\n",
                          static_cast<unsigned>(offset), static_cast<unsigned>(length));
        }
        server.send(stored ? 200 : 400, "application/json",
                    stored ? "{\"status\":\"artwork_chunk_received\"}" : "{\"error\":\"invalid_artwork_chunk\"}");
    });
    Serial.println("Spotify receiver registered.");
}