
#ifndef SPOTIFY_RECEIVER_H
#define SPOTIFY_RECEIVER_H

#include <Arduino.h>
#include <WebServer.h>

struct SpotifyState {
    bool hasTrack = false;
    bool isPlaying = false;

    String event;
    String trackId;
    String trackName;
    String artist;
    String albumName;
    String artworkUrl;

    unsigned long durationMs = 0;
    unsigned long progressMs = 0;
};

// Register Spotify endpoint on existing web server
void spotifyReceiverBegin(WebServer& server);

// Access latest Spotify information
SpotifyState spotifyGetState();
bool spotifyGetStateIfChanged(SpotifyState& state, uint32_t& revision);
void spotifyReceiverSetState(const SpotifyState& state);

#endif
