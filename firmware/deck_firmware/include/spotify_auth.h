#ifndef AURA_SPOTIFY_AUTH_H
#define AURA_SPOTIFY_AUTH_H

#include <Arduino.h>

// Call once during setup, then call spotifyAuthUpdate() from loop().
void spotifyAuthBegin();
void spotifyAuthUpdate();
bool spotifyAuthReady();
bool spotifyAuthConfigured();
bool spotifyAuthRefreshDue();
String spotifyAuthAccessToken();
bool spotifyAuthRefreshNow();

#endif
