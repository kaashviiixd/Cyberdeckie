
#ifndef UI_H
#define UI_H

#include <Arduino.h>
#include "display.h"

void drawHomeScreen();
void updateClock(const char* timeText, const char* secondsText);

#endif
