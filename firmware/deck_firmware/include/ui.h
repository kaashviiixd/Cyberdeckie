
#ifndef UI_H
#define UI_H

#include <Arduino.h>
#include "display.h"

void heart(int x, int y, uint16_t c);
void star(int x, int y, uint16_t c);
void drawPet(int y, bool blink);
void drawAuraScreen(int frame);
void drawHomeScreen(const char* timeText);
#endif
