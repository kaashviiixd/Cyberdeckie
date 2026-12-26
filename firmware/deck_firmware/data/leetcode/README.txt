AURA LeetCode RGB565 assets

Four 240x240 RGB565 raw frames, little-endian byte order.
Each file is exactly 115,200 bytes (240 * 240 * 2).

Copy these files into:
deck_firmware/data/leetcode/

The firmware can stream each image row from LittleFS into a uint16_t row
buffer and call tft.drawRGBBitmap(0, y, rowBuffer, 240, 1).

Scaling used nearest-neighbour to preserve pixel-art edges.
No smoothing or recolouring was applied.
