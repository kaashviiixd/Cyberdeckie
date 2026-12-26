#ifndef SPOTIFY_UI_H
#define SPOTIFY_UI_H

#include <Arduino.h>
#include "spotify_reciever.h"

void spotifyUIUpdate(const SpotifyState& state);
bool spotifyUIIsActive();

#endif