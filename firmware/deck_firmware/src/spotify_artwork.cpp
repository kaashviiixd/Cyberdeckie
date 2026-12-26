#include "spotify_artwork.h"

#include <HTTPClient.h>
#include <LittleFS.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <TJpg_Decoder.h>
#include <WiFi.h>
#include <math.h>
#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "display.h"

namespace {
constexpr char ART_PATH[] = "/spotify_art.jpg";
constexpr char TEMP_PATH[] = "/spotify_art.tmp";
constexpr size_t MAX_ARTWORK_BYTES = 512 * 1024;
constexpr size_t URL_CAPACITY = 384;

struct ArtworkRequest {
    char url[URL_CAPACITY];
};

QueueHandle_t requestQueue = nullptr;
Preferences cachePreferences;
String cachedUrl;
SemaphoreHandle_t cacheMutex = nullptr;
// The cover is kept once, at this size, then stretched and rotated while drawing.
constexpr int32_t ART_SIZE = 172;
constexpr int16_t HUB_RADIUS = 34;   // vinyl-style centre
constexpr int16_t MAX_DISC_RADIUS = 119;
constexpr uint16_t HUB_BLACK = 0x0000;
constexpr uint16_t HUB_SILVER = 0xBDF7;
constexpr uint16_t HUB_SHADOW = 0x4208;

uint16_t artPixels[ART_SIZE * ART_SIZE];
uint16_t lineBuffer[240];
bool captureArt = false;
bool artReady = false;
int32_t cropSide = 0;     // square area taken from the decoded JPEG
int32_t cropX = 0;
int32_t cropY = 0;
int16_t discX = 120;
int16_t discY = 120;
int16_t discRadius = 118;

bool allowedArtworkHost(const String& url) {
    return url.startsWith("https://i.scdn.co/") ||
           url.startsWith("https://image-cdn-ak.spotifycdn.com/");
}

bool cacheMatches(const String& url) {
    if (!cacheMutex || xSemaphoreTake(cacheMutex, portMAX_DELAY) != pdTRUE) return false;
    const bool matches = cachedUrl == url && LittleFS.exists(ART_PATH);
    xSemaphoreGive(cacheMutex);
    return matches;
}

bool downloadArtwork(const String& url) {
    if (!allowedArtworkHost(url) || WiFi.status() != WL_CONNECTED) return false;

    NetworkClientSecure tls;
    // Artwork URLs are restricted to Spotify's public image CDN hosts above.
    // The ESP32's CA bundle has failed to validate these hosts in this setup,
    // which left the vinyl with a blank label even while playback data arrived.
    tls.setInsecure();
    tls.setHandshakeTimeout(8);

    HTTPClient http;
    http.setConnectTimeout(5000);
    http.setTimeout(12000);
    http.setReuse(false);
    if (!http.begin(tls, url)) return false;

    const int status = http.GET();
    if (status != HTTP_CODE_OK) {
        http.end();
        return false;
    }

    const int contentLength = http.getSize();
    if (contentLength > static_cast<int>(MAX_ARTWORK_BYTES)) {
        http.end();
        return false;
    }

    LittleFS.remove(TEMP_PATH);
    File output = LittleFS.open(TEMP_PATH, "w");
    if (!output) {
        http.end();
        return false;
    }

    WiFiClient* stream = http.getStreamPtr();
    uint8_t buffer[1024];
    size_t total = 0;
    uint8_t firstBytes[2] = {0, 0};
    uint8_t lastBytes[2] = {0, 0};
    const uint32_t startedAt = millis();
    while (http.connected() || stream->available()) {
        const int available = stream->available();
        if (available <= 0) {
            if (millis() - startedAt > 15000) break;
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        const size_t amount = static_cast<size_t>(min(available, static_cast<int>(sizeof(buffer))));
        const int received = stream->readBytes(buffer, amount);
        if (received <= 0) break;
        if (total + static_cast<size_t>(received) > MAX_ARTWORK_BYTES) {
            total = MAX_ARTWORK_BYTES + 1;
            break;
        }
        for (int i = 0; i < received; ++i) {
            if (total < 2) firstBytes[total] = buffer[i];
            lastBytes[0] = lastBytes[1];
            lastBytes[1] = buffer[i];
            ++total;
        }
        if (total >= 2 && (firstBytes[0] != 0xFF || firstBytes[1] != 0xD8)) {
            total = MAX_ARTWORK_BYTES + 1;
            break;
        }
        if (output.write(buffer, static_cast<size_t>(received)) != static_cast<size_t>(received)) {
            total = MAX_ARTWORK_BYTES + 1;
            break;
        }
    }

    output.close();
    http.end();
    const bool jpegValid = total >= 4 && total <= MAX_ARTWORK_BYTES &&
                           firstBytes[0] == 0xFF && firstBytes[1] == 0xD8 &&
                           lastBytes[0] == 0xFF && lastBytes[1] == 0xD9;
    if (!jpegValid || (contentLength > 0 && total != static_cast<size_t>(contentLength))) {
        LittleFS.remove(TEMP_PATH);
        return false;
    }

    if (!cacheMutex || xSemaphoreTake(cacheMutex, portMAX_DELAY) != pdTRUE) {
        LittleFS.remove(TEMP_PATH);
        return false;
    }
    LittleFS.remove(ART_PATH);
    const bool renamed = LittleFS.rename(TEMP_PATH, ART_PATH);
    if (renamed) {
        cachedUrl = url;
        cachePreferences.putString("url", cachedUrl);
    }
    xSemaphoreGive(cacheMutex);
    if (!renamed) LittleFS.remove(TEMP_PATH);
    return renamed;
}

void artworkTask(void*) {
    ArtworkRequest request;
    for (;;) {
        if (xQueueReceive(requestQueue, &request, portMAX_DELAY) != pdTRUE) continue;
        const String url(request.url);
        if (!url.isEmpty() && !cacheMatches(url)) {
            if (downloadArtwork(url)) Serial.println("Spotify artwork cached.");
            else Serial.println("Spotify artwork download failed.");
        }
    }
}

bool jpegOutput(int16_t x, int16_t y, uint16_t width, uint16_t height, uint16_t* pixels) {
    if (!captureArt) {
        tft.drawRGBBitmap(x, y, pixels, width, height);
        return true;
    }

    // Copy this JPEG tile into the square cover buffer, resizing as we go.
    const int32_t left = x - cropX;
    const int32_t top = y - cropY;
    const int32_t firstRow = max<int32_t>(0, (top * ART_SIZE + cropSide - 1) / cropSide);
    const int32_t firstCol = max<int32_t>(0, (left * ART_SIZE + cropSide - 1) / cropSide);
    for (int32_t row = firstRow; row < ART_SIZE; ++row) {
        const int32_t sourceRow = row * cropSide / ART_SIZE - top;
        if (sourceRow >= height) break;
        if (sourceRow < 0) continue;
        for (int32_t col = firstCol; col < ART_SIZE; ++col) {
            const int32_t sourceCol = col * cropSide / ART_SIZE - left;
            if (sourceCol >= width) break;
            if (sourceCol < 0) continue;
            artPixels[row * ART_SIZE + col] = pixels[sourceRow * width + sourceCol];
        }
    }
    return true;
}

// Fixed glare and faint grooves. They stay still while the cover turns.
uint16_t discFinish(uint16_t colour, int32_t dx, int32_t dy, int32_t distanceSquared) {
    const int32_t rim = discRadius - 2;
    if (distanceSquared >= rim * rim) return HUB_SILVER;

    const bool groove = (distanceSquared >= 56 * 56 && distanceSquared < 57 * 57) ||
                        (distanceSquared >= 108 * 108 && distanceSquared < 109 * 109);
    if (groove) return colour - ((colour >> 2) & 0x39E7) + 0x39E7;

    if (abs(dx - dy) * 4 < abs(dx + dy)) return colour - ((colour >> 3) & 0x18E3) + 0x18E3;
    return colour;
}

void drawHub() {
    tft.fillCircle(discX, discY, HUB_RADIUS, HUB_BLACK);
    tft.drawCircle(discX, discY, HUB_RADIUS, HUB_SILVER);
    tft.drawCircle(discX, discY, HUB_RADIUS - 1, HUB_SHADOW);
    tft.drawCircle(discX, discY, 17, HUB_SHADOW);
    tft.drawCircle(discX, discY, 16, HUB_SILVER);
}

// Draws one horizontal run of the rotated cover. cosine/sine are fixed point (x65536).
void drawRun(int32_t dy, int32_t fromX, int32_t toX, int32_t cosine, int32_t sine) {
    if (toX < fromX) return;
    const int32_t half = ART_SIZE * 32768;  // centre of the cover, fixed point
    int32_t sourceX = cosine * fromX + sine * dy + half;
    int32_t sourceY = -sine * fromX + cosine * dy + half;
    uint16_t count = 0;

    for (int32_t dx = fromX; dx <= toX; ++dx) {
        const int32_t column = constrain(sourceX >> 16, 0, ART_SIZE - 1);
        const int32_t row = constrain(sourceY >> 16, 0, ART_SIZE - 1);
        lineBuffer[count++] = discFinish(artPixels[row * ART_SIZE + column], dx, dy, dx * dx + dy * dy);
        sourceX += cosine;
        sourceY -= sine;
    }

    // Same drawing call the old code used, one line at a time
    tft.drawRGBBitmap(discX + fromX, discY + dy, lineBuffer, count, 1);
}
}

void spotifyArtworkBegin() {
    if (requestQueue) return;
    cacheMutex = xSemaphoreCreateMutex();
    if (!cacheMutex) return;
    cachePreferences.begin("aura_art", false);
    cachedUrl = cachePreferences.getString("url", "");
    if (!cachedUrl.isEmpty() && LittleFS.exists(ART_PATH)) {
        uint16_t width = 0;
        uint16_t height = 0;
        if (TJpgDec.getFsJpgSize(&width, &height, ART_PATH, LittleFS) != JDR_OK || !width || !height) {
            cachedUrl = "";
            cachePreferences.remove("url");
            LittleFS.remove(ART_PATH);
        }
    }
    requestQueue = xQueueCreate(1, sizeof(ArtworkRequest));
    if (!requestQueue) return;
    TJpgDec.setCallback(jpegOutput);
    if (xTaskCreate(artworkTask, "spotify_art", 10240, nullptr, 1, nullptr) != pdPASS) {
        requestQueue = nullptr;
        Serial.println("Spotify artwork task could not start.");
    }
}

void spotifyArtworkRequest(const String& url) {
    if (!allowedArtworkHost(url)) {
        Serial.println("Spotify artwork URL host is not allowed.");
        return;
    }
    if (!requestQueue || url.length() >= URL_CAPACITY) {
        Serial.println("Spotify artwork request queue is unavailable or URL is too long.");
        return;
    }
    ArtworkRequest request = {};
    url.toCharArray(request.url, sizeof(request.url));
    xQueueOverwrite(requestQueue, &request);
}

bool spotifyArtworkStore(const String& url, const uint8_t* bytes, size_t length) {
    if (!allowedArtworkHost(url) || !bytes || length < 4 || length > MAX_ARTWORK_BYTES ||
        bytes[0] != 0xFF || bytes[1] != 0xD8 ||
        bytes[length - 2] != 0xFF || bytes[length - 1] != 0xD9 ||
        !cacheMutex || xSemaphoreTake(cacheMutex, portMAX_DELAY) != pdTRUE) {
        return false;
    }
    LittleFS.remove(TEMP_PATH);
    File output = LittleFS.open(TEMP_PATH, "w");
    if (!output) {
        xSemaphoreGive(cacheMutex);
        return false;
    }
    const size_t written = output.write(bytes, length);
    output.close();
    const bool stored = written == length && LittleFS.rename(TEMP_PATH, ART_PATH);
    if (stored) {
        cachedUrl = url;
        cachePreferences.putString("url", cachedUrl);
    } else {
        LittleFS.remove(TEMP_PATH);
    }
    xSemaphoreGive(cacheMutex);
    if (stored) Serial.printf("Spotify artwork received from companion (%u bytes).\n", static_cast<unsigned>(length));
    return stored;
}

bool spotifyArtworkStoreChunk(const String& url, const uint8_t* bytes, size_t length,
                              size_t offset, size_t totalLength) {
    if (!allowedArtworkHost(url) || !bytes || !length || totalLength < 4 ||
        totalLength > MAX_ARTWORK_BYTES || offset > totalLength ||
        length > totalLength - offset || !cacheMutex ||
        xSemaphoreTake(cacheMutex, portMAX_DELAY) != pdTRUE) return false;

    if (offset == 0) LittleFS.remove(TEMP_PATH);
    File output = LittleFS.open(TEMP_PATH, offset == 0 ? "w" : "r+");
    if (!output) {
        xSemaphoreGive(cacheMutex);
        return false;
    }
    const bool positioned = offset == 0 || output.seek(offset, SeekSet);
    const size_t written = positioned ? output.write(bytes, length) : 0;
    output.close();
    if (written != length) {
        xSemaphoreGive(cacheMutex);
        return false;
    }

    bool stored = false;
    if (offset + length == totalLength) {
        File input = LittleFS.open(TEMP_PATH, "r");
        uint8_t first[2] = {0, 0};
        uint8_t last[2] = {0, 0};
        if (input && input.size() == totalLength && input.read(first, 2) == 2 &&
            input.seek(totalLength - 2, SeekSet) && input.read(last, 2) == 2 &&
            first[0] == 0xFF && first[1] == 0xD8 && last[0] == 0xFF && last[1] == 0xD9) {
            input.close();
            LittleFS.remove(ART_PATH);
            stored = LittleFS.rename(TEMP_PATH, ART_PATH);
            if (stored) {
                cachedUrl = url;
                cachePreferences.putString("url", cachedUrl);
                Serial.printf("Spotify artwork received from companion (%u bytes).\n",
                              static_cast<unsigned>(totalLength));
            }
        } else if (input) {
            input.close();
        }
        if (!stored) LittleFS.remove(TEMP_PATH);
    }
    xSemaphoreGive(cacheMutex);
    return offset + length == totalLength ? stored : true;
}

bool spotifyArtworkIsReady(const String& url) {
    return !url.isEmpty() && cacheMatches(url);
}

bool spotifyArtworkDrawCentered(const String& url, int16_t centerX, int16_t centerY, uint16_t maxSize) {
    if (!cacheMutex || xSemaphoreTake(cacheMutex, portMAX_DELAY) != pdTRUE) return false;
    if (cachedUrl != url || !LittleFS.exists(ART_PATH)) {
        xSemaphoreGive(cacheMutex);
        return false;
    }
    TJpgDec.setCallback(jpegOutput);
    uint16_t width = 0;
    uint16_t height = 0;
    if (TJpgDec.getFsJpgSize(&width, &height, ART_PATH, LittleFS) != JDR_OK || !width || !height) {
        xSemaphoreGive(cacheMutex);
        return false;
    }

    uint8_t scale = 1;
    while ((width / scale > maxSize || height / scale > maxSize) && scale < 8) scale *= 2;
    const int16_t drawX = centerX - static_cast<int16_t>((width + scale - 1) / scale) / 2;
    const int16_t drawY = centerY - static_cast<int16_t>((height + scale - 1) / scale) / 2;
    TJpgDec.setJpgScale(scale);
    const bool drawn = TJpgDec.drawFsJpg(drawX, drawY, ART_PATH, LittleFS) == JDR_OK;
    xSemaphoreGive(cacheMutex);
    return drawn;
}

bool spotifyArtworkDrawVinylLabel(const String& url, int16_t centerX, int16_t centerY, uint16_t radius) {
    if (!cacheMutex || xSemaphoreTake(cacheMutex, portMAX_DELAY) != pdTRUE) return false;
    if (cachedUrl != url || !LittleFS.exists(ART_PATH)) {
        xSemaphoreGive(cacheMutex);
        return false;
    }

    uint16_t width = 0;
    uint16_t height = 0;
    if (TJpgDec.getFsJpgSize(&width, &height, ART_PATH, LittleFS) != JDR_OK || !width || !height) {
        xSemaphoreGive(cacheMutex);
        return false;
    }

    // Let the decoder shrink large covers first (1, 2, 4 or 8 times).
    uint8_t jpegScale = 1;
    while (jpegScale < 8 && min(width, height) / (jpegScale * 2) >= ART_SIZE) jpegScale *= 2;
    const int32_t decodedWidth = width / jpegScale;
    const int32_t decodedHeight = height / jpegScale;
    cropSide = max<int32_t>(1, min(decodedWidth, decodedHeight));
    cropX = (decodedWidth - cropSide) / 2;
    cropY = (decodedHeight - cropSide) / 2;

    discX = centerX;
    discY = centerY;
    discRadius = min<int16_t>(radius, MAX_DISC_RADIUS);

    artReady = false;
    memset(artPixels, 0, sizeof(artPixels));
    captureArt = true;
    TJpgDec.setCallback(jpegOutput);
    TJpgDec.setJpgScale(jpegScale);
    const bool decoded = TJpgDec.drawFsJpg(0, 0, ART_PATH, LittleFS) == JDR_OK;
    captureArt = false;
    xSemaphoreGive(cacheMutex);

    if (!decoded) {
        Serial.println("Spotify artwork JPEG decode failed.");
        return false;
    }
    artReady = true;
    Serial.printf("Cover drawn (%u x %u JPEG).\n", width, height);
    drawHub();  // drawn once; rotation never paints over it
    spotifyArtworkRotateVinylLabel(0);
    return true;
}

// A bigger angle turns the cover clockwise.
void spotifyArtworkRotateVinylLabel(uint16_t angleDegrees) {
    if (!artReady) return;

    const float radians = (angleDegrees % 360) * 0.0174532925f;
    const float stretch = static_cast<float>(ART_SIZE) / (discRadius * 2);
    const int32_t cosine = lroundf(cosf(radians) * stretch * 65536.0f);
    const int32_t sine = lroundf(sinf(radians) * stretch * 65536.0f);
    const int32_t outer = static_cast<int32_t>(discRadius) * discRadius;
    const int32_t inner = static_cast<int32_t>(HUB_RADIUS) * HUB_RADIUS;

    for (int32_t dy = -discRadius; dy <= discRadius; ++dy) {
        const int32_t edge = static_cast<int32_t>(sqrtf(static_cast<float>(outer - dy * dy)));
        if (dy * dy > inner) {
            drawRun(dy, -edge, edge, cosine, sine);
        } else {
            // Split the line so the centre is left alone (no flicker).
            const int32_t hole = static_cast<int32_t>(sqrtf(static_cast<float>(inner - dy * dy)));
            drawRun(dy, -edge, -hole - 1, cosine, sine);
            drawRun(dy, hole + 1, edge, cosine, sine);
        }
    }
}
