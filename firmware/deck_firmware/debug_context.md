# AURA Spotify album-art debug context

Generated from the current workspace without source changes. Secrets are redacted. Active-playback serial capture was unavailable: the board reported playing=0 throughout the capture.

## 1. Project tree (excluding .pio and .git)

- .gitignore
- .vscode/
- .vscode/c_cpp_properties.json
- .vscode/extensions.json
- .vscode/launch.json
- .vscode/settings.json
- .vscode/tasks.json
- CHANGELOG.md
- companion/
- companion/.env
- companion/.gitignore
- companion/.venv/ (virtual-environment contents omitted)
- companion/device_communication.py
- companion/post_test.py
- companion/provision_esp32_token.py
- companion/requirements.txt
- companion/spotify_auth.py
- companion/spotify_client.py
- companion/spotify_monitor.py
- companion/test.py
- companion/token.json
- data/
- data/index.html
- data/script.js
- data/style.css
- include/
- include/aura_star_background.h
- include/aura_web.h
- include/config.h
- include/display.h
- include/README
- include/secrets.h
- include/spotify_artwork.h
- include/spotify_auth.h
- include/spotify_client.h
- include/spotify_manager.h
- include/spotify_reciever.h
- include/spotify_ui.h
- include/ui.h
- lib/
- lib/README
- partitions.csv
- platformio.ini
- PROJECT_STATUS.md
- src/
- src/main.cpp
- src/spotify_artwork.cpp
- src/spotify_auth.cpp
- src/spotify_client.cpp
- src/spotify_manager.cpp
- src/spotify_reciever.cpp
- src/spotify_ui.cpp
- src/ui.cpp
- test/
- test/README

## 2. Requested core files

### platformio.ini

    ; PlatformIO Project Configuration File
    ;
    ;   Build options: build flags, source filter
    ;   Upload options: custom upload port, speed and extra flags
    ;   Library options: dependencies, extra library storages
    ;   Advanced options: extra scripting
    ;
    ; Please visit documentation for the other options and examples
    ; https://docs.platformio.org/page/projectconf.html
    
    [env:aura_esp32c3]
    build_flags =
    	-D ARDUINO_USB_CDC_ON_BOOT=1
    monitor_speed = 115200
    platform = espressif32
    board = esp32-c3-devkitm-1
    board_build.filesystem = littlefs
    board_build.partitions = partitions.csv
    framework = arduino
    upload_speed = 115200
    lib_deps =
    	adafruit/Adafruit GFX Library
    	adafruit/Adafruit GC9A01A
    	bblanchon/ArduinoJson@^7.4.3
        bblanchon/ArduinoJson
    	bodmer/TJpg_Decoder@^1.1.0

### partitions.csv

    # Name,     Type, SubType, Offset,   Size,      Flags
    nvs,        data, nvs,     0x9000,   0x6000,
    phy_init,   data, phy,     0xF000,   0x1000,
    factory,    app,  factory, 0x10000,  0x1E0000,
    spiffs,     data, spiffs,  0x1F0000, 0x200000,
    coredump,   data, coredump,0x3F0000, 0x10000,

### src/spotify_artwork.cpp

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

### include/spotify_artwork.h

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

### src/spotify_ui.cpp

    #include "spotify_ui.h"
    
    #include "display.h"
    #include "spotify_artwork.h"
    #include "ui.h"
    
    #include <math.h>
    
    namespace {
    constexpr uint16_t SCREEN_BG = 0x0841;
    constexpr uint16_t VINYL_BODY = 0x10A2;
    constexpr uint16_t GROOVE = 0x4208;
    constexpr uint16_t GROOVE_HIGHLIGHT = 0x8C71;
    constexpr uint16_t SILVER = 0xD69A;
    constexpr uint16_t PALE = 0xFFFF;
    constexpr uint16_t LILAC = 0xDADF;
    constexpr int16_t VINYL_X = 120;
    constexpr int16_t VINYL_Y = 120;
    constexpr uint8_t VINYL_RADIUS = 105;
    constexpr uint8_t DISC_RADIUS = 118;
    
    enum class UiMode : uint8_t { HOME, DISSOLVE, PORTAL, REVEAL, ACTIVE, TRACK_CHANGE, EXIT };
    UiMode mode = UiMode::HOME;
    uint32_t modeStartedAt = 0;
    uint32_t lastFrameAt = 0;
    uint32_t lastRotationAt = 0;
    uint16_t rotationAngle = 0;
    uint16_t particleStep = 0;
    bool sceneDrawn = false;
    bool artworkDrawn = false;
    bool restartAfterExit = false;
    String displayedTrackId;
    
    void drawVinylBody() {
        rotationAngle = 0;
        tft.fillScreen(0x0000);
    
        artworkDrawn = spotifyArtworkDrawVinylLabel(
            spotifyGetState().artworkUrl, VINYL_X, VINYL_Y, DISC_RADIUS
        );
        if (!artworkDrawn) {
            // Grey disc = the cover has not loaded yet
            tft.fillCircle(VINYL_X, VINYL_Y, DISC_RADIUS, GROOVE);
            tft.fillCircle(VINYL_X, VINYL_Y, 34, 0x0000);
            tft.drawCircle(VINYL_X, VINYL_Y, 34, SILVER);
        }
        sceneDrawn = true;
    }
    
    void advanceVinyl(uint32_t now, bool isPlaying) {
        if (now - lastRotationAt < 60) return;
        lastRotationAt = now;
        if (!isPlaying) return;
        rotationAngle = static_cast<uint16_t>((rotationAngle + 6) % 360);  // clockwise
        spotifyArtworkRotateVinylLabel(rotationAngle);
    }
    
    void drawStar(int16_t x, int16_t y, uint16_t colour, uint8_t size) {
        tft.fillRect(x - size, y, size * 2 + 1, 1, colour);
        tft.fillRect(x, y - size, 1, size * 2 + 1, colour);
    }
    
    void drawDissolveFrame(uint32_t frame) {
        uint32_t value = 0xA341316CUL + frame * 0xC8013EA4UL;
        for (uint8_t i = 0; i < 14; ++i) {
            value = value * 1664525UL + 1013904223UL;
            const int16_t x = static_cast<int16_t>((value >> 8) % 240);
            value = value * 1664525UL + 1013904223UL;
            const int16_t y = static_cast<int16_t>((value >> 8) % 240);
            const int16_t side = static_cast<int16_t>(4 + ((value >> 25) & 7));
            tft.fillRect(x, y, side, side, SCREEN_BG);
        }
    }
    
    void drawPortalFrame(uint16_t step) {
        if (step == 0) tft.fillScreen(SCREEN_BG);
        const int16_t radius = static_cast<int16_t>((step * 7) % 90 + 8);
        for (uint8_t i = 0; i < 8; ++i) {
            const uint16_t angle = static_cast<uint16_t>(i * 45 + step * 19);
            const float radians = angle * 0.0174532925f;
            const int16_t x = VINYL_X + static_cast<int16_t>(cosf(radians) * radius);
            const int16_t y = VINYL_Y + static_cast<int16_t>(sinf(radians) * radius);
            drawStar(x, y, (i & 1) ? LILAC : PALE, static_cast<uint8_t>((i % 3) + 1));
        }
        if (step % 3 == 0) tft.drawCircle(VINYL_X, VINYL_Y, static_cast<int16_t>((step * 5) % 38 + 8), SILVER);
    }
    
    void drawExitFrame(uint16_t step) {
        for (uint8_t i = 0; i < 10; ++i) {
            const uint16_t angle = static_cast<uint16_t>(i * 36 + step * 13);
            const float radians = angle * 0.0174532925f;
            const int16_t radius = static_cast<int16_t>(90 - step * 8);
            const int16_t x = VINYL_X + static_cast<int16_t>(cosf(radians) * radius);
            const int16_t y = VINYL_Y + static_cast<int16_t>(sinf(radians) * radius);
            drawStar(x, y, (i & 1) ? LILAC : PALE, 2);
        }
    }
    
    void beginExit(uint32_t now) {
        mode = UiMode::EXIT;
        modeStartedAt = now;
        lastFrameAt = 0;
        particleStep = 0;
    }
    }
    
    void spotifyUIUpdate(const SpotifyState& state) {
        const uint32_t now = millis();
        const bool shouldBeActive = state.hasTrack && state.isPlaying;
    
        if (mode == UiMode::HOME && shouldBeActive) {
            mode = UiMode::ACTIVE;
            sceneDrawn = false;
            artworkDrawn = false;
            displayedTrackId = "";
            Serial.println("Spotify UI: drawing active vinyl.");
            drawVinylBody();
            displayedTrackId = state.trackId;
            lastRotationAt = now;
        }
    
        if ((mode == UiMode::DISSOLVE || mode == UiMode::PORTAL || mode == UiMode::REVEAL) && !shouldBeActive) {
            beginExit(now);
        } else if (mode == UiMode::EXIT && shouldBeActive) {
            restartAfterExit = true;
        }
    
        if (mode == UiMode::DISSOLVE) {
            if (now - lastFrameAt >= 45) {
                lastFrameAt = now;
                drawDissolveFrame(particleStep++);
            }
            if (now - modeStartedAt >= 420) {
                mode = UiMode::PORTAL;
                modeStartedAt = now;
                lastFrameAt = 0;
                particleStep = 0;
            }
            return;
        }
    
        if (mode == UiMode::PORTAL) {
            if (now - lastFrameAt >= 65) {
                lastFrameAt = now;
                drawPortalFrame(particleStep++);
            }
            if (now - modeStartedAt >= 540) {
                mode = UiMode::REVEAL;
                modeStartedAt = now;
                sceneDrawn = false;
            }
            return;
        }
    
        if (mode == UiMode::REVEAL) {
            if (!sceneDrawn) drawVinylBody();
            if (now - modeStartedAt >= 380) {
                mode = UiMode::ACTIVE;
                displayedTrackId = state.trackId;
                lastRotationAt = now;
            }
            return;
        }
    
        if (mode == UiMode::ACTIVE && !shouldBeActive) beginExit(now);
    
        if (mode == UiMode::ACTIVE && state.trackId != displayedTrackId) {
            mode = UiMode::TRACK_CHANGE;
            modeStartedAt = now;
            sceneDrawn = false;
            artworkDrawn = false;
        }
    
        if (mode == UiMode::TRACK_CHANGE && !shouldBeActive) beginExit(now);
    
        if (mode == UiMode::TRACK_CHANGE) {
            advanceVinyl(now, state.isPlaying);
            if (now - modeStartedAt >= 180 && !sceneDrawn) {
                drawVinylBody();
                displayedTrackId = state.trackId;
            }
            if (now - modeStartedAt >= 420) {
                mode = UiMode::ACTIVE;
                modeStartedAt = now;
                lastRotationAt = now;
            }
        }
    
        if (mode == UiMode::ACTIVE) {
            if (!artworkDrawn && spotifyArtworkIsReady(state.artworkUrl)) {
                artworkDrawn = spotifyArtworkDrawVinylLabel(
                    state.artworkUrl, VINYL_X, VINYL_Y, DISC_RADIUS
                );
            }
            advanceVinyl(now, state.isPlaying);
        }
    
        if (mode == UiMode::EXIT) {
            if (now - lastFrameAt >= 65) {
                lastFrameAt = now;
                drawExitFrame(particleStep++);
            }
            if (now - modeStartedAt >= 390) {
                drawHomeScreen();
                mode = UiMode::HOME;
                sceneDrawn = false;
                artworkDrawn = false;
                displayedTrackId = "";
                if (restartAfterExit && shouldBeActive) {
                    restartAfterExit = false;
                    mode = UiMode::DISSOLVE;
                    modeStartedAt = now;
                    particleStep = 0;
                    lastFrameAt = 0;
                }
            }
        }
    }
    
    bool spotifyUIIsActive() {
        return mode != UiMode::HOME;
    }

### include/display.h

    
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

### src/main.cpp

    
    #include <Arduino.h>
    #include <WiFi.h>
    #include <time.h>
    #include <WebServer.h>
    
    #include "spotify_ui.h"
    #include "spotify_reciever.h"
    #include "spotify_auth.h"
    #include "spotify_manager.h"
    #include "config.h"
    #include "display.h"
    #include "ui.h"
    #include "secrets.h"
    #include "aura_web.h"
    
    Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);
    
    WebServer server(80);
    
    char lastDisplayedTime[6] = "";
    char lastDisplayedSeconds[3] = "";
    
    unsigned long lastWiFiAttempt = 0;
    bool timeSynced = false;
    bool serverStarted = false;
    SpotifyState spotifyDisplayState;
    uint32_t spotifyDisplayRevision = 0;
    
    const unsigned long WIFI_RETRY_INTERVAL = 10000;
    
    void initDisplay() {
        SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
        delay(300);
    
        tft.begin(DISPLAY_SPI_SPEED);
        tft.setRotation(0);
        tft.fillScreen(BG);
    }
    
    void connectWiFi() {
        WiFi.mode(WIFI_STA);
        WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    
        lastWiFiAttempt = millis();
    
        Serial.println("Connecting to WiFi...");
        Serial.println(WIFI_SSID);
    }
    
    void startWebServer() {
    
        auraWebBegin(server, drawWallpaper, uiCurrentWallpaperId());
    
        spotifyReceiverBegin(server);
        spotifyManagerBegin();
    
        server.begin();
    
        serverStarted = true;
    
        Serial.println("AURA Studio server started!");
        Serial.println("Spotify receiver ready!");
    
        Serial.print("Open: http://");
        Serial.println(WiFi.localIP());
    }
    
    void setup() {
        Serial.begin(115200);
        delay(1000);
    
        Serial.println();
        Serial.println("AURA BOOTING...");
    
        initDisplay();
    
        drawHomeScreen();
        updateClock("--:--", "--");
    
        connectWiFi();
    
        spotifyAuthBegin();
    
        configTime(
            19800,
            0,
            "pool.ntp.org",
            "time.google.com"
        );
    }
    
    void loop() {
        unsigned long now = millis();
    
        // Start server after WiFi connects
        if (WiFi.status() == WL_CONNECTED && !serverStarted) {
            startWebServer();
        }
    
        // Handle browser requests
        if (serverStarted) {
            server.handleClient();
        }
    
        spotifyAuthUpdate();
    
    spotifyGetStateIfChanged(spotifyDisplayState, spotifyDisplayRevision);
    spotifyUIUpdate(spotifyDisplayState);
    
    static bool wasSpotifyActive = false;
    
    bool isSpotifyActive = spotifyUIIsActive();
    
    if (wasSpotifyActive && !isSpotifyActive) {
        lastDisplayedTime[0] = '\0';
        lastDisplayedSeconds[0] = '\0';
    }
    
    wasSpotifyActive = isSpotifyActive;
        // Retry WiFi if disconnected
        if (WiFi.status() != WL_CONNECTED &&
            now - lastWiFiAttempt >= WIFI_RETRY_INTERVAL) {
    
            Serial.println("Retrying WiFi...");
            WiFi.reconnect();
    
            lastWiFiAttempt = now;
        }
    
        // Print WiFi status periodically
        static unsigned long lastStatusPrint = 0;
    
        if (now - lastStatusPrint >= 3000) {
            lastStatusPrint = now;
    
            Serial.print("WiFi status: ");
            Serial.println(WiFi.status());
    
            if (WiFi.status() == WL_CONNECTED) {
                Serial.print("IP Address: ");
                Serial.println(WiFi.localIP());
            }
        }
    
        // Update clock when time is synchronised
        time_t currentEpoch = time(nullptr);
    
        if (currentEpoch > 1700000000 && !spotifyUIIsActive()) {
    
            if (!timeSynced) {
                timeSynced = true;
                Serial.println("Time synchronised!");
            }
    
            struct tm timeInfo;
            localtime_r(&currentEpoch, &timeInfo);
    
            char currentTime[6];
            char currentSeconds[3];
    
            strftime(currentTime, sizeof(currentTime), "%H:%M", &timeInfo);
            strftime(currentSeconds, sizeof(currentSeconds), "%S", &timeInfo);
    
            if (strcmp(currentTime, lastDisplayedTime) != 0 ||
                strcmp(currentSeconds, lastDisplayedSeconds) != 0) {
    
                updateClock(currentTime, currentSeconds);
    
                strcpy(lastDisplayedTime, currentTime);
                strcpy(lastDisplayedSeconds, currentSeconds);
            }
        }
    
        delay(100);
    }

src/display.cpp was not found in the project tree. The display header is include/display.h; the GC9A01A instance is declared in src/main.cpp.

## 3. Other Spotify data and artwork files

### src/spotify_auth.cpp

    #include "spotify_auth.h"
    
    #include <ArduinoJson.h>
    #include <HTTPClient.h>
    #include <NetworkClientSecure.h>
    #include <Preferences.h>
    #include <WiFi.h>
    #include <freertos/FreeRTOS.h>
    #include <freertos/semphr.h>
    
    #include "secrets.h"
    
    #ifndef SPOTIFY_CLIENT_ID
    #define SPOTIFY_CLIENT_ID ""
    #endif
    
    namespace {
    constexpr char TOKEN_URL[] = "https://accounts.spotify.com/api/token";
    constexpr uint32_t INITIAL_RETRY_MS = 10000;
    constexpr uint32_t MAX_RETRY_MS = 300000;
    constexpr uint32_t REFRESH_EARLY_MS = 60000;
    constexpr size_t SERIAL_LINE_CAPACITY = 2048;
    
    Preferences preferences;
    SemaphoreHandle_t authMutex = nullptr;
    String refreshToken;
    String accessToken;
    bool authReady = false;
    bool preferencesReady = false;
    uint32_t refreshAt = 0;
    uint32_t retryDelay = INITIAL_RETRY_MS;
    char serialLine[SERIAL_LINE_CAPACITY];
    size_t serialLineLength = 0;
    
    String formEncode(const String& input) {
        static const char hex[] = "0123456789ABCDEF";
        String encoded;
        encoded.reserve(input.length() * 3);
        for (size_t i = 0; i < input.length(); ++i) {
            const uint8_t c = static_cast<uint8_t>(input[i]);
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') || c == '-' || c == '_' ||
                c == '.' || c == '~') {
                encoded += static_cast<char>(c);
            } else {
                encoded += '%';
                encoded += hex[c >> 4];
                encoded += hex[c & 0x0F];
            }
        }
        return encoded;
    }
    
    void scheduleRetry() {
        refreshAt = millis() + retryDelay;
        retryDelay = min(retryDelay * 2U, MAX_RETRY_MS);
    }
    
    void acceptProvisionedRefreshToken(const char* line) {
        static const char prefix[] = "AURA_TOKEN\t";
        if (strncmp(line, prefix, sizeof(prefix) - 1) != 0 || !preferencesReady) {
            return;
        }
    
        JsonDocument document;
        const char* json = line + sizeof(prefix) - 1;
        if (deserializeJson(document, json) || !document["refresh_token"].is<const char*>()) {
            Serial.println("Spotify token provisioning failed.");
            return;
        }
    
        String candidate = document["refresh_token"].as<String>();
        if (candidate.isEmpty() || !authMutex ||
            xSemaphoreTake(authMutex, portMAX_DELAY) != pdTRUE) {
            Serial.println("Spotify token provisioning failed.");
            return;
        }
    
        const size_t stored = preferences.putString("refresh", candidate);
        if (stored > 0) {
            refreshToken = candidate;
            accessToken = "";
            authReady = false;
            retryDelay = INITIAL_RETRY_MS;
            refreshAt = millis();
        }
        xSemaphoreGive(authMutex);
        if (stored == 0) {
            Serial.println("Spotify token provisioning failed.");
            return;
        }
        Serial.println("Spotify refresh token stored. Token contents were not displayed.");
    }
    
    bool refreshAccessTokenUnlocked() {
        if (refreshToken.isEmpty() || SPOTIFY_CLIENT_ID[0] == '\0') {
            return false;
        }
    
        NetworkClientSecure tls;
        tls.useBuiltinCACertBundle();
        tls.setHandshakeTimeout(8);
    
        HTTPClient http;
        http.setConnectTimeout(5000);
        http.setTimeout(5000);
        if (!http.begin(tls, TOKEN_URL)) {
            return false;
        }
    
        http.addHeader("Content-Type", "application/x-www-form-urlencoded");
        String body;
        body.reserve(refreshToken.length() + sizeof(SPOTIFY_CLIENT_ID) + 64);
        body = "grant_type=refresh_token&client_id=";
        body += formEncode(SPOTIFY_CLIENT_ID);
        body += "&refresh_token=";
        body += formEncode(refreshToken);
    
        const int status = http.POST(body);
        if (status != HTTP_CODE_OK) {
            Serial.printf("Spotify token refresh failed (HTTP status %d).\n", status);
            if (status < 0) {
                char transportError[128] = {};
                const int errorCode = tls.lastError(transportError, sizeof(transportError));
                Serial.printf("Spotify token HTTPS transport failed (%d): %s\n", errorCode, transportError);
            }
            http.end();
            return false;
        }
    
        JsonDocument response;
        const DeserializationError error = deserializeJson(response, http.getStream());
        http.end();
        if (error || !response["access_token"].is<const char*>()) {
            return false;
        }
    
        accessToken = response["access_token"].as<String>();
        const uint32_t expiresIn = response["expires_in"] | 3600UL;
        if (response["refresh_token"].is<const char*>()) {
            String rotatedToken = response["refresh_token"].as<String>();
            if (!rotatedToken.isEmpty() && preferences.putString("refresh", rotatedToken) > 0) {
                refreshToken = rotatedToken;
            }
        }
    
        authReady = !accessToken.isEmpty();
        retryDelay = INITIAL_RETRY_MS;
        refreshAt = millis() + (expiresIn > 120 ? (expiresIn * 1000UL - REFRESH_EARLY_MS) : 1000UL);
        if (authReady) {
            Serial.println("Spotify authentication refreshed.");
        }
        return authReady;
    }
    } // namespace
    
    void spotifyAuthBegin() {
        authMutex = xSemaphoreCreateMutex();
        preferencesReady = preferences.begin("aura_spotify", false);
        if (!preferencesReady || !authMutex) {
            Serial.println("Spotify token storage is unavailable.");
            return;
        }
    
        refreshToken = preferences.getString("refresh", "");
        if (!refreshToken.isEmpty()) {
            // Never trust a saved access token after reboot; refresh before API use.
            refreshAt = millis();
            Serial.println("Spotify token found; refreshing after Wi-Fi connects.");
        } else {
            Serial.println("Spotify needs one-time USB token provisioning.");
        }
    }
    
    void spotifyAuthUpdate() {
        while (Serial.available()) {
            const char c = static_cast<char>(Serial.read());
            if (c == '\r') continue;
            if (c == '\n') {
                serialLine[serialLineLength] = '\0';
                acceptProvisionedRefreshToken(serialLine);
                serialLineLength = 0;
            } else if (serialLineLength + 1 < sizeof(serialLine)) {
                serialLine[serialLineLength++] = c;
            } else {
                serialLineLength = 0;
            }
        }
    
        // Network token refresh runs only in the background Spotify task.
    }
    
    bool spotifyAuthReady() {
        if (!authMutex || xSemaphoreTake(authMutex, portMAX_DELAY) != pdTRUE) return false;
        const bool ready = authReady;
        xSemaphoreGive(authMutex);
        return ready;
    }
    
    bool spotifyAuthConfigured() {
        if (!authMutex || xSemaphoreTake(authMutex, portMAX_DELAY) != pdTRUE) return false;
        const bool configured = !refreshToken.isEmpty();
        xSemaphoreGive(authMutex);
        return configured;
    }
    
    bool spotifyAuthRefreshDue() {
        if (!authMutex || xSemaphoreTake(authMutex, portMAX_DELAY) != pdTRUE) return false;
        const bool due = !refreshToken.isEmpty() && static_cast<int32_t>(millis() - refreshAt) >= 0;
        xSemaphoreGive(authMutex);
        return due;
    }
    
    String spotifyAuthAccessToken() {
        if (!authMutex || xSemaphoreTake(authMutex, portMAX_DELAY) != pdTRUE) return String();
        String token = accessToken;
        xSemaphoreGive(authMutex);
        return token;
    }
    
    bool spotifyAuthRefreshNow() {
        if (!authMutex || xSemaphoreTake(authMutex, portMAX_DELAY) != pdTRUE) return false;
        if (WiFi.status() != WL_CONNECTED) {
            xSemaphoreGive(authMutex);
            return false;
        }
        const bool success = refreshAccessTokenUnlocked();
        if (!success) {
            authReady = false;
            scheduleRetry();
        }
        xSemaphoreGive(authMutex);
        return success;
    }

### include/spotify_auth.h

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

### src/spotify_client.cpp

    #include "spotify_client.h"
    
    #include <ArduinoJson.h>
    #include <HTTPClient.h>
    #include <NetworkClientSecure.h>
    
    namespace {
    constexpr char PLAYBACK_URL[] = "https://api.spotify.com/v1/me/player/currently-playing";
    
    String selectArtworkUrl(JsonArrayConst images) {
        String bestUrl;
        uint16_t bestWidth = 0;
        for (JsonVariantConst image : images) {
            const char* url = image["url"] | "";
            const uint16_t width = image["width"] | 0;
            if (!url || !url[0]) continue;
            if (width >= 240 && (bestWidth < 240 || width < bestWidth)) {
                bestWidth = width;
                bestUrl = url;
            } else if (bestWidth < 240 && width > bestWidth) {
                bestWidth = width;
                bestUrl = url;
            }
        }
        return bestUrl;
    }
    }
    
    SpotifyPollResponse spotifyClientGetPlayback(const String& accessToken) {
        SpotifyPollResponse result;
        if (accessToken.isEmpty()) {
            result.result = SpotifyPollResult::UNAUTHORIZED;
            return result;
        }
    
        NetworkClientSecure tls;
        tls.useBuiltinCACertBundle();
        tls.setHandshakeTimeout(8);
    
        HTTPClient http;
        http.setConnectTimeout(5000);
        http.setTimeout(5000);
        http.setReuse(false);
        if (!http.begin(tls, PLAYBACK_URL)) return result;
    
        const char* responseHeaders[] = {"Retry-After"};
        http.collectHeaders(responseHeaders, 1);
        http.addHeader("Authorization", "Bearer " + accessToken);
        const int status = http.GET();
        result.httpStatus = status;
    
        if (status == HTTP_CODE_NO_CONTENT) {
            result.result = SpotifyPollResult::NO_CONTENT;
            http.end();
            return result;
        }
        if (status == HTTP_CODE_UNAUTHORIZED) {
            result.result = SpotifyPollResult::UNAUTHORIZED;
            http.end();
            return result;
        }
        if (status == HTTP_CODE_TOO_MANY_REQUESTS) {
            result.result = SpotifyPollResult::RATE_LIMITED;
            result.retryAfterSeconds = static_cast<uint16_t>(constrain(http.header("Retry-After").toInt(), 1, 300));
            http.end();
            return result;
        }
        if (status == HTTP_CODE_FORBIDDEN) {
            result.result = SpotifyPollResult::NOT_AVAILABLE;
            http.end();
            return result;
        }
        if (status != HTTP_CODE_OK) {
            if (status < 0) {
                char transportError[128] = {};
                const int errorCode = tls.lastError(transportError, sizeof(transportError));
                Serial.printf("Spotify HTTPS transport failed (%d): %s\n", errorCode, transportError);
            }
            http.end();
            return result;
        }
    
        JsonDocument document;
        const DeserializationError error = deserializeJson(document, http.getStream());
        http.end();
        if (error || document["currently_playing_type"] != "track" || !document["item"].is<JsonObject>()) {
            result.result = SpotifyPollResult::NO_CONTENT;
            return result;
        }
    
        JsonObjectConst track = document["item"].as<JsonObjectConst>();
        JsonObjectConst album = track["album"].as<JsonObjectConst>();
        result.state.hasTrack = true;
        result.state.isPlaying = document["is_playing"] | false;
        result.state.trackId = track["id"] | "";
        result.state.trackName = track["name"] | "";
        result.state.albumName = album["name"] | "";
        result.state.durationMs = track["duration_ms"] | 0UL;
        result.state.progressMs = document["progress_ms"] | 0UL;
        result.state.artworkUrl = selectArtworkUrl(album["images"].as<JsonArrayConst>());
    
        for (JsonObjectConst artist : track["artists"].as<JsonArrayConst>()) {
            if (!result.state.artist.isEmpty()) result.state.artist += ", ";
            result.state.artist += artist["name"] | "";
        }
    
        result.result = SpotifyPollResult::PLAYBACK;
        return result;
    }

### include/spotify_client.h

    #ifndef AURA_SPOTIFY_CLIENT_H
    #define AURA_SPOTIFY_CLIENT_H
    
    #include <Arduino.h>
    #include "spotify_reciever.h"
    
    enum class SpotifyPollResult : uint8_t {
        PLAYBACK,
        NO_CONTENT,
        UNAUTHORIZED,
        RATE_LIMITED,
        TEMPORARY_FAILURE,
        NOT_AVAILABLE
    };
    
    struct SpotifyPollResponse {
        SpotifyPollResult result = SpotifyPollResult::TEMPORARY_FAILURE;
        SpotifyState state;
        uint16_t retryAfterSeconds = 0;
        int httpStatus = 0;
    };
    
    SpotifyPollResponse spotifyClientGetPlayback(const String& accessToken);
    
    #endif

### src/spotify_manager.cpp

    #include "spotify_manager.h"
    
    #include <WiFi.h>
    #include <freertos/FreeRTOS.h>
    #include <freertos/task.h>
    
    #include "spotify_auth.h"
    #include "spotify_artwork.h"
    #include "spotify_client.h"
    #include "spotify_reciever.h"
    
    namespace {
    constexpr uint32_t POLL_INTERVAL_MS = 5000;
    // Spotify can briefly return 204 during device handoff or network recovery.
    // Hold the current disc for a full minute before treating it as stopped.
    constexpr uint32_t EMPTY_GRACE_MS = 60000;
    
    enum ManagerStatus : uint8_t {
        WAIT_WIFI,
        AUTH_REQUIRED,
        REFRESHING_TOKEN,
        TOKEN_REFRESH_FAILED,
        POLLING,
        PLAYING,
        PAUSED,
        NO_PLAYBACK,
        API_FORBIDDEN,
        RATE_LIMITED,
        NETWORK_ERROR
    };
    volatile ManagerStatus currentManagerStatus = WAIT_WIFI;
    volatile int lastHttpStatus = 0;
    
    void publishStopped() {
        SpotifyState stopped = spotifyGetState();
        stopped.event = "STOPPED";
        stopped.isPlaying = false;
        stopped.hasTrack = false;
        stopped.trackId = "";
        stopped.trackName = "";
        stopped.artist = "";
        stopped.albumName = "";
        stopped.artworkUrl = "";
        stopped.durationMs = 0;
        stopped.progressMs = 0;
        spotifyReceiverSetState(stopped);
    }
    
    void managerTask(void*) {
        uint32_t emptySince = 0;
        uint32_t nextRequestAt = millis();
        for (;;) {
            if (WiFi.status() != WL_CONNECTED) {
                currentManagerStatus = WAIT_WIFI;
                vTaskDelay(pdMS_TO_TICKS(1000));
                continue;
            }
    
            if (!spotifyAuthConfigured()) {
                currentManagerStatus = AUTH_REQUIRED;
                vTaskDelay(pdMS_TO_TICKS(1000));
                continue;
            }
    
            if (!spotifyAuthReady()) {
                if (spotifyAuthRefreshDue()) {
                    currentManagerStatus = REFRESHING_TOKEN;
                    if (!spotifyAuthRefreshNow()) currentManagerStatus = TOKEN_REFRESH_FAILED;
                } else {
                    currentManagerStatus = TOKEN_REFRESH_FAILED;
                }
                vTaskDelay(pdMS_TO_TICKS(1000));
                continue;
            }
    
            if (spotifyAuthRefreshDue()) {
                currentManagerStatus = REFRESHING_TOKEN;
                if (!spotifyAuthRefreshNow()) currentManagerStatus = TOKEN_REFRESH_FAILED;
                vTaskDelay(pdMS_TO_TICKS(1000));
                continue;
            }
    
            if (static_cast<int32_t>(millis() - nextRequestAt) < 0) {
                vTaskDelay(pdMS_TO_TICKS(250));
                continue;
            }
    
            SpotifyPollResponse response = spotifyClientGetPlayback(spotifyAuthAccessToken());
            lastHttpStatus = response.httpStatus;
            const uint32_t now = millis();
            nextRequestAt = now + POLL_INTERVAL_MS;
    
            if (response.result == SpotifyPollResult::PLAYBACK) {
                currentManagerStatus = response.state.isPlaying ? PLAYING : PAUSED;
                emptySince = 0;
                SpotifyState previous = spotifyGetState();
                response.state.event = !response.state.isPlaying ? "PAUSED" :
                    (!previous.isPlaying ? "PLAY_STARTED" :
                     (previous.trackId != response.state.trackId ? "NEW_TRACK" : ""));
                spotifyReceiverSetState(response.state);
            } else if (response.result == SpotifyPollResult::NO_CONTENT) {
                currentManagerStatus = NO_PLAYBACK;
                SpotifyState previous = spotifyGetState();
                if (previous.isPlaying) {
                    if (emptySince == 0) emptySince = now;
                    if (now - emptySince >= EMPTY_GRACE_MS) publishStopped();
                }
            } else if (response.result == SpotifyPollResult::UNAUTHORIZED) {
                currentManagerStatus = spotifyAuthRefreshNow() ? POLLING : TOKEN_REFRESH_FAILED;
                nextRequestAt = millis() + 1000;
            } else if (response.result == SpotifyPollResult::RATE_LIMITED) {
                currentManagerStatus = RATE_LIMITED;
                nextRequestAt = now + static_cast<uint32_t>(response.retryAfterSeconds) * 1000UL;
            } else if (response.result == SpotifyPollResult::NOT_AVAILABLE) {
                currentManagerStatus = API_FORBIDDEN;
                nextRequestAt = now + 60000UL;
            } else {
                currentManagerStatus = NETWORK_ERROR;
                Serial.printf("Spotify playback request failed (HTTP status %d).\n", response.httpStatus);
                nextRequestAt = now + 15000UL;
            }
        }
    }
    }
    
    void spotifyManagerBegin() {
        static bool initialized = false;
        if (initialized) return;
        spotifyArtworkBegin();
        initialized = true;
        Serial.println("Spotify playback updates are supplied by the companion monitor.");
    }
    
    const char* spotifyManagerStatus() {
        switch (currentManagerStatus) {
            case WAIT_WIFI: return "waiting_for_wifi";
            case AUTH_REQUIRED: return "authorization_required";
            case REFRESHING_TOKEN: return "refreshing_token";
            case TOKEN_REFRESH_FAILED: return "token_refresh_failed";
            case POLLING: return "polling";
            case PLAYING: return "playing";
            case PAUSED: return "paused";
            case NO_PLAYBACK: return "no_playback";
            case API_FORBIDDEN: return "api_forbidden";
            case RATE_LIMITED: return "rate_limited";
            case NETWORK_ERROR: return "network_error";
            default: return "unknown";
        }
    }
    
    int spotifyManagerLastHttpStatus() {
        return lastHttpStatus;
    }

### include/spotify_manager.h

    #ifndef AURA_SPOTIFY_MANAGER_H
    #define AURA_SPOTIFY_MANAGER_H
    
    void spotifyManagerBegin();
    const char* spotifyManagerStatus();
    int spotifyManagerLastHttpStatus();
    
    #endif

### src/spotify_reciever.cpp

    #include "spotify_reciever.h"
    
    #include <ArduinoJson.h>
    #include <freertos/FreeRTOS.h>
    #include <freertos/semphr.h>
    
    #include "spotify_auth.h"
    #include "spotify_artwork.h"
    #include "spotify_manager.h"
    
    static SpotifyState currentSpotifyState;
    static SemaphoreHandle_t spotifyStateMutex = nullptr;
    static uint32_t stateRevision = 0;
    
    SpotifyState spotifyGetState() {
        SpotifyState snapshot;
        if (spotifyStateMutex && xSemaphoreTake(spotifyStateMutex, portMAX_DELAY) == pdTRUE) {
            snapshot = currentSpotifyState;
            xSemaphoreGive(spotifyStateMutex);
        }
        return snapshot;
    }
    
    bool spotifyGetStateIfChanged(SpotifyState& state, uint32_t& revision) {
        if (!spotifyStateMutex || xSemaphoreTake(spotifyStateMutex, portMAX_DELAY) != pdTRUE) return false;
        const bool changed = revision != stateRevision;
        if (changed) {
            state = currentSpotifyState;
            revision = stateRevision;
        }
        xSemaphoreGive(spotifyStateMutex);
        return changed;
    }
    
    void spotifyReceiverSetState(const SpotifyState& state) {
        bool artworkChanged = false;
        if (spotifyStateMutex && xSemaphoreTake(spotifyStateMutex, portMAX_DELAY) == pdTRUE) {
            artworkChanged = currentSpotifyState.artworkUrl != state.artworkUrl;
            currentSpotifyState = state;
            ++stateRevision;
            xSemaphoreGive(spotifyStateMutex);
        }
        // Album art is relayed by the companion over the local network. Avoid
        // starting a second HTTPS download from the ESP32 for the same image.
        (void)artworkChanged;
    }
    
    static void handleSpotifyData(WebServer& server) {
        if (!server.hasArg("plain")) {
            server.send(400, "application/json", "{\"error\":\"Missing JSON body\"}");
            return;
        }
    
        JsonDocument doc;
        if (deserializeJson(doc, server.arg("plain"))) {
            server.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
            return;
        }
    
        const String event = doc["event"] | "UNKNOWN";
        SpotifyState state = spotifyGetState();
        state.event = event;
    
        if (event == "STOPPED" || event == "IDLE") {
            state.isPlaying = false;
            state.hasTrack = false;
            spotifyReceiverSetState(state);
            server.send(200, "application/json", "{\"status\":\"stopped\"}");
            return;
        }
    
        state.trackId = doc["track_id"] | "";
        state.trackName = doc["track_name"] | "";
        state.albumName = doc["album_name"] | "";
        state.artworkUrl = doc["album_artwork"] | "";
        state.artist = "";
    
        if (doc["artist"].is<const char*>()) {
            state.artist = doc["artist"].as<String>();
        } else if (doc["artists"].is<JsonArray>()) {
            for (JsonVariant value : doc["artists"].as<JsonArray>()) {
                if (!state.artist.isEmpty()) state.artist += ", ";
                state.artist += value.as<String>();
            }
        }
    
        state.isPlaying = doc["is_playing"] | false;
        state.hasTrack = !state.trackId.isEmpty();
        state.durationMs = doc["duration_ms"] | 0UL;
        state.progressMs = doc["progress_ms"] | 0UL;
        spotifyReceiverSetState(state);
    
        Serial.printf("Spotify companion update: event=%s playing=%d\n",
                      state.event.c_str(), state.isPlaying ? 1 : 0);
        server.send(200, "application/json", "{\"status\":\"received\"}");
    }
    
    void spotifyReceiverBegin(WebServer& server) {
        if (!spotifyStateMutex) spotifyStateMutex = xSemaphoreCreateMutex();
        server.on("/api/spotify", HTTP_GET, [&server]() {
            const SpotifyState state = spotifyGetState();
            JsonDocument response;
            response["is_playing"] = state.isPlaying;
            response["has_track"] = state.hasTrack;
            response["auth_configured"] = spotifyAuthConfigured();
            response["auth_ready"] = spotifyAuthReady();
            response["poll_status"] = spotifyManagerStatus();
            response["poll_http_status"] = spotifyManagerLastHttpStatus();
            response["artwork_cached"] = spotifyArtworkIsReady(state.artworkUrl);
            response["track_name"] = state.trackName;
            response["artist"] = state.artist;
            response["album_name"] = state.albumName;
            response["track_url"] = state.trackId.isEmpty()
                ? String()
                : String("https://open.spotify.com/track/") + state.trackId;
            String body;
            serializeJson(response, body);
            server.send(200, "application/json", body);
        });
        server.on("/spotify", HTTP_POST, [&server]() { handleSpotifyData(server); });
        server.on("/spotify/artwork", HTTP_POST, [&server]() {
            const String url = server.arg("url");
            const size_t offset = static_cast<size_t>(server.arg("offset").toInt());
            const size_t total = static_cast<size_t>(server.arg("total").toInt());
            const String body = server.arg("plain");
            const bool stored = spotifyArtworkStoreChunk(
                url, reinterpret_cast<const uint8_t*>(body.c_str()), body.length(), offset, total
            );
            server.send(stored ? 200 : 400, "application/json",
                        stored ? "{\"status\":\"artwork_chunk_received\"}" : "{\"error\":\"invalid_artwork_chunk\"}");
        });
        Serial.println("Spotify receiver registered.");
    }

### include/spotify_reciever.h

    
    #ifndef SPOTIFY_RECEIVER_H
    #define SPOTIFY_RECEIVER_H
    
    #include <Arduino.h>
    #include <WebServer.h>
    
    struct SpotifyState {
        bool hasTrack = false;
        bool isPlaying = false;
    
        String event;
        String trackId;
        String trackName;
        String artist;
        String albumName;
        String artworkUrl;
    
        unsigned long durationMs = 0;
        unsigned long progressMs = 0;
    };
    
    // Register Spotify endpoint on existing web server
    void spotifyReceiverBegin(WebServer& server);
    
    // Access latest Spotify information
    SpotifyState spotifyGetState();
    bool spotifyGetStateIfChanged(SpotifyState& state, uint32_t& revision);
    void spotifyReceiverSetState(const SpotifyState& state);
    
    #endif

### include/spotify_ui.h

    #ifndef SPOTIFY_UI_H
    #define SPOTIFY_UI_H
    
    #include <Arduino.h>
    #include "spotify_reciever.h"
    
    void spotifyUIUpdate(const SpotifyState& state);
    bool spotifyUIIsActive();
    
    #endif

### include/secrets.h

    #ifndef SECRETS_H
    #define SECRETS_H
    
    #define WIFI_SSID REDACTED
    #define WIFI_PASSWORD REDACTED
    
    #define SPOTIFY_CLIENT_ID REDACTED
    
    #endif

### companion/spotify_monitor.py

    
    import os
    import subprocess
    import sys
    import time
    from pathlib import Path
    
    
    # Re-enter this project in its own environment when the script is started as
    # `python spotify_monitor.py` from a system Python without its dependencies.
    SCRIPT_DIR = Path(__file__).resolve().parent
    if os.name == "nt":
        PROJECT_PYTHON = SCRIPT_DIR / ".venv" / "Scripts" / "python.exe"
    else:
        PROJECT_PYTHON = SCRIPT_DIR / ".venv" / "bin" / "python"
    
    if PROJECT_PYTHON.exists() and Path(sys.executable).resolve() != PROJECT_PYTHON.resolve():
        raise SystemExit(subprocess.call([str(PROJECT_PYTHON), str(Path(__file__).resolve()), *sys.argv[1:]]))
    
    from spotify_client import get_currently_playing
    from device_communication import send_spotify_data
    
    
    POLL_INTERVAL = 3
    STOP_GRACE_PERIOD = 9
    
    previous_state = None
    previous_track_id = None
    empty_response_since = None
    
    
    def detect_event(current):
    
        global previous_state, previous_track_id
        global empty_response_since
    
        # Handle temporary empty Spotify API responses
        if current is None:
    
            if previous_state == "playing":
    
                if empty_response_since is None:
                    empty_response_since = time.time()
    
                if time.time() - empty_response_since >= STOP_GRACE_PERIOD:
                    previous_state = "idle"
                    previous_track_id = None
                    empty_response_since = None
                    return "STOPPED"
    
            return None
    
        empty_response_since = None
    
        is_playing = current["is_playing"]
        track_id = current["track_id"]
    
        if is_playing:
    
            if previous_state != "playing":
                event = "PLAY_STARTED"
    
            elif track_id != previous_track_id:
                event = "NEW_TRACK"
    
            else:
                event = None
    
            previous_state = "playing"
            previous_track_id = track_id
    
            return event
    
        else:
    
            if previous_state == "playing":
                event = "PAUSED"
            else:
                event = None
    
            previous_state = "paused"
            previous_track_id = track_id
    
            return event
    
    
    def build_payload(event, current):
    
        if event == "STOPPED":
            return {
                "event": "STOPPED",
                "is_playing": False
            }
    
        return {
            "event": event,
            "is_playing": current["is_playing"],
            "track_id": current["track_id"],
            "track_name": current["track_name"],
            "artist": ", ".join(current["artists"]),
            "artists": current["artists"],
            "album_name": current["album_name"],
            "album_artwork": current["album_artwork"],
            "duration_ms": current["duration_ms"],
            "progress_ms": current["progress_ms"]
        }
    
    
    def main():
    
        print("\nAURA Spotify Monitor Started!")
        print("Monitoring Spotify playback...\n")
    
        while True:
    
            try:
                current = get_currently_playing()
                if current is not None:
                    print("Spotify API playing:", current["is_playing"])
    
                event = detect_event(current)
    
                if event:
                    print("\nEVENT DETECTED:", event)
                    if current:
                        print("Track:", current["track_name"])
                        print("Artist:", ", ".join(current["artists"]))
                        print("Album:", current["album_name"])
    
                # Keep the ESP32's display state current even when Spotify reports
                # the same track and no transition event occurred this poll.
                if current is not None:
                    send_spotify_data(build_payload(event or "PLAYBACK_UPDATE", current))
                elif event == "STOPPED":
                    send_spotify_data(build_payload(event, None))
    
            except Exception as error:
                print("Monitoring error:", error)
    
            time.sleep(POLL_INTERVAL)
    
    
    if __name__ == "__main__":
        main()

### companion/spotify_client.py

    
    import json
    import os
    from pathlib import Path
    
    import requests
    from dotenv import load_dotenv
    
    load_dotenv()
    
    CLIENT_ID = os.getenv("SPOTIFY_CLIENT_ID")
    
    BASE_DIR = Path(__file__).resolve().parent
    TOKEN_FILE = BASE_DIR / "token.json"
    
    TOKEN_URL = "https://accounts.spotify.com/api/token"
    CURRENTLY_PLAYING_URL = (
        "https://api.spotify.com/v1/me/player/currently-playing"
    )
    
    
    def load_token():
        with open(TOKEN_FILE, "r") as file:
            return json.load(file)
    
    
    def save_token(token_data):
        with open(TOKEN_FILE, "w") as file:
            json.dump(token_data, file, indent=4)
    
    
    def refresh_access_token():
        token_data = load_token()
    
        response = requests.post(
            TOKEN_URL,
            data={
                "client_id": CLIENT_ID,
                "grant_type": "refresh_token",
                "refresh_token": token_data["refresh_token"]
            },
            timeout=20
        )
    
        response.raise_for_status()
    
        new_data = response.json()
    
        # Spotify may not return a new refresh token.
        if "refresh_token" not in new_data:
            new_data["refresh_token"] = token_data["refresh_token"]
    
        save_token(new_data)
    
        print("Spotify access token refreshed.")
    
        return new_data["access_token"]
    
    
    def get_access_token():
        token_data = load_token()
    
        if not token_data.get("access_token"):
            raise ValueError("No access token found. Authenticate again.")
    
        return token_data["access_token"]
    
    
    def get_currently_playing():
        token = get_access_token()
    
        headers = {
            "Authorization": f"Bearer {token}"
        }
    
        response = requests.get(
            CURRENTLY_PLAYING_URL,
            headers=headers,
            timeout=20
        )
    
        if response.status_code == 401:
            token = refresh_access_token()
    
            headers["Authorization"] = f"Bearer {token}"
    
            response = requests.get(
                CURRENTLY_PLAYING_URL,
                headers=headers,
                timeout=20
            )
    
        if response.status_code == 204:
            return None
    
        response.raise_for_status()
    
        data = response.json()
    
        if data.get("currently_playing_type") != "track":
            return None
    
        track = data.get("item")
    
        if not track:
            return None
    
        album = track.get("album", {})
        images = album.get("images", [])
    
        return {
            "is_playing": data.get("is_playing", False),
    
            "track_name": track.get("name"),
    
            "artists": [
                artist["name"]
                for artist in track.get("artists", [])
            ],
    
            "album_name": album.get("name"),
    
            "album_artwork": (
                images[0]["url"] if images else None
            ),
    
            "track_id": track.get("id"),
    
            "duration_ms": track.get("duration_ms"),
    
            "progress_ms": data.get("progress_ms")
        }
    
    
    if __name__ == "__main__":
    
        print("\nConnecting to Spotify...\n")
    
        try:
            song = get_currently_playing()
    
            if song is None:
                print("No music is currently playing.")
    
            else:
                print("SPOTIFY CONNECTION SUCCESSFUL!\n")
    
                print("Track:", song["track_name"])
                print("Artist:", ", ".join(song["artists"]))
                print("Album:", song["album_name"])
                print("Playing:", song["is_playing"])
                print("Artwork URL:", song["album_artwork"])
                print("Progress:", song["progress_ms"], "ms")
    
        except requests.exceptions.HTTPError as error:
            print("Spotify API error:", error)
    
        except Exception as error:
            print("Error:", error)

### companion/device_communication.py

    
    import requests
    import time
    from urllib.parse import urlparse
    
    # Replace this with the ESP32 IP shown in Serial Monitor.
    # Example: "192.168.1.105"
    ESP32_IP = "172.20.10.11"
    last_artwork_url = None
    
    def send_spotify_data(data):
        global last_artwork_url
        url = f"http://172.20.10.11/spotify"
    
        response = None
        for attempt in range(3):
            try:
                response = requests.post(url, json=data, timeout=(3, 5))
                response.raise_for_status()
                break
            except requests.RequestException as error:
                if attempt == 2:
                    print("ESP32 communication error:", error)
                    return False
                time.sleep(0.5)
    
        print("ESP32 response:", response.text)
        artwork_url = data.get("album_artwork")
        if artwork_url and artwork_url != last_artwork_url:
            host = urlparse(artwork_url).hostname or ""
            if host not in {"i.scdn.co", "image-cdn-ak.spotifycdn.com"}:
                print("Spotify artwork host is not allowed:", host)
                return True
            try:
                image = requests.get(artwork_url, timeout=15)
                image.raise_for_status()
                chunk_size = 2048
                for offset in range(0, len(image.content), chunk_size):
                    chunk = image.content[offset:offset + chunk_size]
                    artwork_response = requests.post(
                        "http://172.20.10.11/spotify/artwork",
                        params={"url": artwork_url, "offset": offset, "total": len(image.content)},
                        data=chunk,
                        headers={"Content-Type": "application/octet-stream"},
                        timeout=10,
                    )
                    artwork_response.raise_for_status()
                last_artwork_url = artwork_url
                print("ESP32 artwork response:", artwork_response.text)
            except requests.RequestException as error:
                print("Spotify artwork relay error:", error)
        return True

### companion/spotify_auth.py

    
    import os
    import secrets
    import hashlib
    import base64
    import webbrowser
    import json
    from pathlib import Path
    
    from http.server import HTTPServer, BaseHTTPRequestHandler
    from urllib.parse import urlencode, urlparse, parse_qs
    
    import requests
    from dotenv import load_dotenv
    
    load_dotenv()
    
    BASE_DIR = Path(__file__).resolve().parent
    TOKEN_FILE = BASE_DIR / "token.json"
    
    CLIENT_ID = os.getenv("SPOTIFY_CLIENT_ID")
    REDIRECT_URI = os.getenv("SPOTIFY_REDIRECT_URI")
    
    SCOPES = [
        "user-read-currently-playing",
        "user-read-playback-state"
    ]
    
    # Generate PKCE verifier and challenge
    verifier = secrets.token_urlsafe(64)
    
    challenge = base64.urlsafe_b64encode(
        hashlib.sha256(verifier.encode()).digest()
    ).decode().rstrip("=")
    
    state = secrets.token_urlsafe(16)
    
    result = {}
    
    
    class CallbackHandler(BaseHTTPRequestHandler):
    
        def do_GET(self):
            params = parse_qs(urlparse(self.path).query)
    
            if params.get("state", [None])[0] != state:
                self.send_error(400, "Invalid state")
                result["error"] = "Invalid OAuth state"
                return
    
            if "error" in params:
                result["error"] = params["error"][0]
                message = "Spotify authorization failed."
            elif "code" in params:
                result["code"] = params["code"][0]
                message = "AURA connected successfully! You can close this tab."
            else:
                result["error"] = "Missing authorization code"
                message = "Authorization code missing."
    
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.end_headers()
            self.wfile.write(message.encode())
    
        def log_message(self, *args):
            pass
    
    
    def authenticate():
    
        if not CLIENT_ID or not REDIRECT_URI:
            raise ValueError("Check your .env configuration.")
    
        auth_params = {
            "client_id": CLIENT_ID,
            "response_type": "code",
            "redirect_uri": REDIRECT_URI,
            "scope": " ".join(SCOPES),
            "state": state,
            "code_challenge_method": "S256",
            "code_challenge": challenge
        }
    
        auth_url = (
            "https://accounts.spotify.com/authorize?"
            + urlencode(auth_params)
        )
    
        print("Opening Spotify login...")
        webbrowser.open(auth_url)
    
        server = HTTPServer(("127.0.0.1", 8888), CallbackHandler)
    
        print("Waiting for Spotify authorization...")
        server.handle_request()
        server.server_close()
    
        if "error" in result:
            raise RuntimeError(result["error"])
    
        if "code" not in result:
            raise RuntimeError("Authorization code not received.")
    
        token_response = requests.post(
            "https://accounts.spotify.com/api/token",
            data={
                "client_id": CLIENT_ID,
                "grant_type": "authorization_code",
                "code": result["code"],
                "redirect_uri": REDIRECT_URI,
                "code_verifier": verifier
            },
            timeout=20
        )
    
        token_response.raise_for_status()
        token_data = token_response.json()
    
        with TOKEN_FILE.open("w", encoding="utf-8") as file:
            json.dump(token_data, file, indent=4)
    
        print("\nAURA successfully authenticated with Spotify!")
        print("Token saved locally for USB provisioning.")
    
    
    if __name__ == "__main__":
        authenticate()

### companion/provision_esp32_token.py

    """Provision the existing Spotify refresh token to AURA over USB serial."""
    
    import json
    import os
    import time
    from pathlib import Path
    
    import serial
    from serial.tools import list_ports
    
    
    BASE_DIR = Path(__file__).resolve().parent
    TOKEN_FILE = BASE_DIR / "token.json"
    PORT = os.getenv("AURA_SERIAL_PORT")
    BAUD = 115200
    
    
    def find_port():
        if PORT:
            return PORT
    
        ports = list(list_ports.comports())
        usb_ports = [
            port.device for port in ports
            if port.vid is not None or any(
                marker in (port.description or "").lower()
                for marker in ("usb", "esp", "cp210", "ch340", "silicon labs")
            )
        ]
        if len(usb_ports) == 1:
            return usb_ports[0]
        if not usb_ports:
            raise RuntimeError("No ESP32 USB serial port detected. Set AURA_SERIAL_PORT to its COM port.")
        raise RuntimeError("Several USB serial ports were found. Set AURA_SERIAL_PORT to the ESP32 COM port.")
    
    
    def main():
        with TOKEN_FILE.open("r", encoding="utf-8") as token_file:
            token_data = json.load(token_file)
    
        refresh_token = token_data.get("refresh_token")
        if not refresh_token:
            raise RuntimeError("No refresh token is present. Run spotify_auth.py first.")
    
        # Opening the USB CDC port can reset the ESP32; wait for it to boot.
        port = find_port()
        with serial.Serial(port, BAUD, timeout=1, write_timeout=3) as device:
            time.sleep(2)
            payload = json.dumps({"refresh_token": refresh_token}, separators=(",", ":"))
            device.write(("AURA_TOKEN\t" + payload + "\n").encode("utf-8"))
            device.flush()
            time.sleep(0.5)
            response = device.read_all().decode("utf-8", errors="replace")
    
        if "Spotify refresh token stored" not in response:
            raise RuntimeError("AURA did not confirm token provisioning. Check Serial Monitor.")
        print(f"AURA accepted the Spotify token over USB on {port}. Token contents were not displayed.")
    
    
    if __name__ == "__main__":
        main()

### companion/post_test.py

    
    import requests
    import time
    
    URL = "http://172.20.10.11/spotify"
    
    data = {
        "event": "PLAY_STARTED",
        "is_playing": True,
        "track_id": "test123",
        "track_name": "Connection Test",
        "artist": "AURA",
        "album_name": "Test Album",
        "album_artwork": "test",
        "duration_ms": 200000,
        "progress_ms": 10000
    }
    
    while True:
        try:
            response = requests.post(URL, json=data, timeout=5)
            print(time.strftime("%H:%M:%S"), response.status_code, response.text)
    
        except requests.RequestException as error:
            print(time.strftime("%H:%M:%S"), "FAILED:", error)
    
        time.sleep(3)

### companion/test.py

    
    import requests
    import time
    
    URL = "http://172.20.10.11/api/status"
    
    print("Testing ESP32 connection... Press Ctrl+C to stop.\n")
    
    while True:
        try:
            response = requests.get(URL, timeout=3)
            print(time.strftime("%H:%M:%S"), "SUCCESS:", response.status_code)
    
        except requests.RequestException as error:
            print(time.strftime("%H:%M:%S"), "FAILED:", error)
    
        time.sleep(2)

companion/.env and companion/token.json are present but their contents were not read or included because they contain credentials/tokens.

## 4. Artwork path trace and possible break points

- Spotify API polling on the PC starts in companion/spotify_monitor.py:117; it calls get_currently_playing() from companion/spotify_client.py:69.
- The Python client extracts is_playing, track ID, and album image URL from the current playback response in companion/spotify_client.py (return mapping near lines 92-110).
- companion/spotify_monitor.py:133 posts each playback snapshot through send_spotify_data().
- companion/device_communication.py:11 POSTs JSON to http://172.20.10.11/spotify; when artwork URL changes, it fetches the public image and sends it in 2 KB chunks to /spotify/artwork.
- src/spotify_reciever.cpp:120 registers /spotify; handleSpotifyData parses album_artwork, track_id, and is_playing, then updates shared SpotifyState around lines 72-92.
- src/spotify_reciever.cpp:121-130 registers /spotify/artwork and passes URL, offset, total length, and request body to spotifyArtworkStoreChunk.
- src/spotify_artwork.cpp:303 writes chunks to LittleFS temp storage, validates JPEG start/end markers, then renames to /spotify_art.jpg and records the URL in Preferences.
- src/main.cpp:108-109 snapshots changed Spotify state and calls spotifyUIUpdate() each loop.
- src/spotify_ui.cpp:107 enters the vinyl screen only when hasTrack && isPlaying; on pause it exits to home. In active mode around lines 190-195 it waits for a cached image and calls spotifyArtworkDrawVinylLabel().
- src/spotify_artwork.cpp:378 decodes/circle-masks the JPEG into a pixel buffer; :426 rotates the buffer and draws it, then places the black center dot.
Observed possible breaks: the board repeatedly received companion updates with playing=0 during the serial capture, so the UI intentionally stayed home. Earlier companion logs reported ConnectionResetError(10054) during artwork relay. Earlier board logs reported Spotify artwork download failed; direct ESP32 Spotify polling is disabled in the current firmware. The current relay chunk endpoint and JPEG decode have not been confirmed successful in serial output.

## 5. pio run output

Current build succeeded; no warnings/errors in this run.

    Processing aura_esp32c3 (platform: espressif32; board: esp32-c3-devkitm-1; framework: arduino)
    PLATFORM: Espressif 32 (9.0.0) > Espressif ESP32-C3-DevKit-M-1
    HARDWARE: ESP32C3 160MHz, 320KB RAM, 4MB Flash
    Found 50 compatible libraries
    Building in release mode
    RAM: [====      ] 36.6% (used 119956 bytes from 327680 bytes)
    Flash: [=======   ] 71.0% (used 1396587 bytes from 1966080 bytes)
    ========================= [SUCCESS] Took 6.46 seconds =========================

## 6. Serial output at 115200

Captured for approximately 30 seconds on COM6. The device was connected to Wi-Fi at 172.20.10.11; every companion update observed reported playing=0, so this was not an active-song capture.

    WiFi status: 3
    IP Address: 172.20.10.11
    Spotify companion update: event=PLAYBACK_UPDATE playing=0
    WiFi status: 3
    IP Address: 172.20.10.11
    Spotify companion update: event=PLAYBACK_UPDATE playing=0
    WiFi status: 3
    IP Address: 172.20.10.11
    Spotify companion update: event=PLAYBACK_UPDATE playing=0
    WiFi status: 3
    IP Address: 172.20.10.11
    WiFi status: 3
    IP Address: 172.20.10.11
    Spotify companion update: event=PLAYBACK_UPDATE playing=0
    WiFi status: 3
    IP Address: 172.20.10.11
    Spotify companion update: event=PLAYBACK_UPDATE playing=0
    WiFi status: 3
    IP Address: 172.20.10.11
    WiFi status: 3
    IP Address: 172.20.10.11
    Spotify companion update: event=PLAYBACK_UPDATE playing=0
    WiFi status: 3
    IP Address: 172.20.10.11
    Spotify companion update: event=PLAYBACK_UPDATE playing=0
    WiFi status: 3
    IP Address: 172.20.10.11

## Complete captured pio run output

Processing aura_esp32c3 (platform: espressif32; board: esp32-c3-devkitm-1; framework: arduino)
--------------------------------------------------------------------------------
Verbose mode can be enabled via `-v, --verbose` option
CONFIGURATION: https://docs.platformio.org/page/boards/espressif32/esp32-c3-devkitm-1.html
PLATFORM: Espressif 32 (9.0.0) > Espressif ESP32-C3-DevKitM-1
HARDWARE: ESP32C3 160MHz, 320KB RAM, 4MB Flash
DEBUG: Current (cmsis-dap) External (cmsis-dap, esp-bridge, esp-builtin, esp-prog, iot-bus-jtag, jlink, minimodule, olimex-arm-usb-ocd, olimex-arm-usb-ocd-h, olimex-arm-usb-tiny-h, olimex-jtag-tiny, tumpa)
PACKAGES: 
 - framework-arduinoespressif32 @ 4.40000.0 (4.0.0) 
 - framework-arduinoespressif32-esp32c3-libs @ 4.0.0 
 - tool-esptool @ 2.50400.0 (5.4.0) 
 - tool-riscv32-esp-elf-gdb @ 11.2.0+20220823 
 - tool-xtensa-esp-elf-gdb @ 11.2.0+20230208 
 - toolchain-riscv32-esp @ 15.2.0+20251204 
 - toolchain-xtensa-esp-elf @ 15.2.0+20251204
LDF: Library Dependency Finder -> https://bit.ly/configure-pio-ldf
LDF Modes: Finder ~ chain, Compatibility ~ soft
Found 50 compatible libraries
Scanning dependencies...
Dependency Graph
|-- Adafruit GFX Library @ 2.0.1
|-- Adafruit GC9A01A @ 1.2.0
|-- ArduinoJson @ 7.4.3
|-- TJpg_Decoder @ 1.1.0
|-- WebServer @ 4.0.0
|-- WiFi @ 4.0.0
|-- HTTPClient @ 4.0.0
|-- LittleFS @ 4.0.0
|-- NetworkClientSecure @ 4.0.0
|-- Preferences @ 4.0.0
|-- SPI @ 4.0.0
Building in release mode
Retrieving maximum program size .pio\build\aura_esp32c3\firmware.elf
Checking size .pio\build\aura_esp32c3\firmware.elf
Advanced Memory Usage is available via "PlatformIO Home > Project Inspect"
RAM:   [====      ]  36.6% (used 119956 bytes from 327680 bytes)
Flash: [=======   ]  71.0% (used 1396587 bytes from 1966080 bytes)
========================= [SUCCESS] Took 6.52 seconds =========================

