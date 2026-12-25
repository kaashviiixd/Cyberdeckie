
#ifndef DISPLAY_H
#define DISPLAY_H

#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>

#include "config.h"

extern Adafruit_GC9A01A tft;

void initDisplay();

#endif
