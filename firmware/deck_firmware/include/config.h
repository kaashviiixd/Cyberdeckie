
#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// TFT PIN CONFIGURATION
#define TFT_CS   7
#define TFT_DC   5
#define TFT_RST  3

#define TFT_SCLK 4
#define TFT_MOSI 6

// DISPLAY SETTINGS
#define DISPLAY_WIDTH  240
#define DISPLAY_HEIGHT 240
#define DISPLAY_SPI_SPEED 4000000

// AURA COLOUR PALETTE
#define BG       0x0841
#define PINK     0xF8B2
#define LIGHT    0xFE5D
#define PURPLE   0xB8DF
#define WHITE    0xFFFF
#define YELLOW   0xFFE0

#endif
