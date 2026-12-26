#ifndef DISPLAY_MANAGER_H
#define DISPLAY_MANAGER_H

#include <Arduino.h>
#include "spotify_reciever.h"

void displayManagerBegin();
void displayManagerUpdate(const SpotifyState& spotifyState);

void displayManagerSetLeetcodeOpen(bool isOpen);
void displayManagerNotifyAccepted();
#endif