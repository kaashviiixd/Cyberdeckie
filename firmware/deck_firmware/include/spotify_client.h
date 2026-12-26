#ifndef AURA_SPOTIFY_CLIENT_H
#define AURA_SPOTIFY_CLIENT_H

#include <Arduino.h>
#include "spotify_reciever.h"

enum class SpotifyPollResult : uint8_t {
    PLAYBACK,
    NO_CONTENT,
    UNAUTHORIZED,
    RATE_LIMITED,
    TEMPORARY_FAILURE,
    NOT_AVAILABLE
};

struct SpotifyPollResponse {
    SpotifyPollResult result = SpotifyPollResult::TEMPORARY_FAILURE;
    SpotifyState state;
    uint16_t retryAfterSeconds = 0;
    int httpStatus = 0;
};

SpotifyPollResponse spotifyClientGetPlayback(const String& accessToken);

#endif
