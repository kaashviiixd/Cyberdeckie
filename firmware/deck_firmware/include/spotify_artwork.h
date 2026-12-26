#ifndef AURA_SPOTIFY_ARTWORK_H
#define AURA_SPOTIFY_ARTWORK_H

#include <Arduino.h>

void spotifyArtworkBegin();
void spotifyArtworkRequest(const String& url);
bool spotifyArtworkStore(const String& url, const uint8_t* bytes, size_t length);
bool spotifyArtworkStoreChunk(const String& url, const uint8_t* bytes, size_t length,
                              size_t offset, size_t totalLength);
bool spotifyArtworkIsReady(const String& url);
bool spotifyArtworkDrawCentered(const String& url, int16_t centerX, int16_t centerY, uint16_t maxSize);
bool spotifyArtworkDrawVinylLabel(const String& url, int16_t centerX, int16_t centerY, uint16_t radius);
void spotifyArtworkRotateVinylLabel(uint16_t angleDegrees);

#endif
