
#ifndef UI_H
#define UI_H

#include <Arduino.h>
#include "display.h"

void drawHomeScreen();
void updateClock(const char* timeText, const char* secondsText);

bool drawWallpaper(const String& id);
String uiCurrentWallpaperId();
#endif
