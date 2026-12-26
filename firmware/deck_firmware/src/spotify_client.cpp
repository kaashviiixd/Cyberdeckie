#include "spotify_client.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>

namespace {
constexpr char PLAYBACK_URL[] = "https://api.spotify.com/v1/me/player/currently-playing";

String selectArtworkUrl(JsonArrayConst images) {
    String bestUrl;
    uint16_t bestWidth = 0;
    for (JsonVariantConst image : images) {
        const char* url = image["url"] | "";
        const uint16_t width = image["width"] | 0;
        if (!url || !url[0]) continue;
        if (width >= 240 && (bestWidth < 240 || width < bestWidth)) {
            bestWidth = width;
            bestUrl = url;
        } else if (bestWidth < 240 && width > bestWidth) {
            bestWidth = width;
            bestUrl = url;
        }
    }
    return bestUrl;
}
}

SpotifyPollResponse spotifyClientGetPlayback(const String& accessToken) {
    SpotifyPollResponse result;
    if (accessToken.isEmpty()) {
        result.result = SpotifyPollResult::UNAUTHORIZED;
        return result;
    }

    NetworkClientSecure tls;
    tls.useBuiltinCACertBundle();
    tls.setHandshakeTimeout(8);

    HTTPClient http;
    http.setConnectTimeout(5000);
    http.setTimeout(5000);
    http.setReuse(false);
    if (!http.begin(tls, PLAYBACK_URL)) return result;

    const char* responseHeaders[] = {"Retry-After"};
    http.collectHeaders(responseHeaders, 1);
    http.addHeader("Authorization", "Bearer " + accessToken);
    const int status = http.GET();
    result.httpStatus = status;

    if (status == HTTP_CODE_NO_CONTENT) {
        result.result = SpotifyPollResult::NO_CONTENT;
        http.end();
        return result;
    }
    if (status == HTTP_CODE_UNAUTHORIZED) {
        result.result = SpotifyPollResult::UNAUTHORIZED;
        http.end();
        return result;
    }
    if (status == HTTP_CODE_TOO_MANY_REQUESTS) {
        result.result = SpotifyPollResult::RATE_LIMITED;
        result.retryAfterSeconds = static_cast<uint16_t>(constrain(http.header("Retry-After").toInt(), 1, 300));
        http.end();
        return result;
    }
    if (status == HTTP_CODE_FORBIDDEN) {
        result.result = SpotifyPollResult::NOT_AVAILABLE;
        http.end();
        return result;
    }
    if (status != HTTP_CODE_OK) {
        if (status < 0) {
            char transportError[128] = {};
            const int errorCode = tls.lastError(transportError, sizeof(transportError));
            Serial.printf("Spotify HTTPS transport failed (%d): %s\n", errorCode, transportError);
        }
        http.end();
        return result;
    }

    JsonDocument document;
    const DeserializationError error = deserializeJson(document, http.getStream());
    http.end();
    if (error || document["currently_playing_type"] != "track" || !document["item"].is<JsonObject>()) {
        result.result = SpotifyPollResult::NO_CONTENT;
        return result;
    }

    JsonObjectConst track = document["item"].as<JsonObjectConst>();
    JsonObjectConst album = track["album"].as<JsonObjectConst>();
    result.state.hasTrack = true;
    result.state.isPlaying = document["is_playing"] | false;
    result.state.trackId = track["id"] | "";
    result.state.trackName = track["name"] | "";
    result.state.albumName = album["name"] | "";
    result.state.durationMs = track["duration_ms"] | 0UL;
    result.state.progressMs = document["progress_ms"] | 0UL;
    result.state.artworkUrl = selectArtworkUrl(album["images"].as<JsonArrayConst>());

    for (JsonObjectConst artist : track["artists"].as<JsonArrayConst>()) {
        if (!result.state.artist.isEmpty()) result.state.artist += ", ";
        result.state.artist += artist["name"] | "";
    }

    result.result = SpotifyPollResult::PLAYBACK;
    return result;
}
