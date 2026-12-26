
#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include <WebServer.h>

#include "leetcode_receiver.h"
#include "leetcode_ui.h"
#include "display_manager.h"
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
    Serial.println("Starting AURA web server...");

    auraWebBegin(server, drawWallpaper, uiCurrentWallpaperId());
    Serial.println("AURA web initialized.");

    spotifyReceiverBegin(server);
    Serial.println("Spotify receiver initialized.");

    leetcodeReceiverBegin(server);
    Serial.println("LeetCode receiver initialized.");

    spotifyManagerBegin();
    Serial.println("Spotify manager initialized.");

    server.begin();
    serverStarted = true;

    Serial.println("AURA server started!");
    Serial.print("Open: http://");
    Serial.println(WiFi.localIP());
}

void setup() {
    Serial.begin(115200);
    delay(1000);

    Serial.println();
    Serial.println("AURA BOOTING...");
    Serial.println("AURA BUILD TEST - DEC 27");
    
    initDisplay();

    drawHomeScreen();
    displayManagerBegin();
    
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

spotifyGetStateIfChanged(
    spotifyDisplayState,
    spotifyDisplayRevision
);

displayManagerUpdate(spotifyDisplayState);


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

    if (currentEpoch > 1700000000 &&
    !spotifyUIIsActive() &&
    !leetcodeUIIsActive()) {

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

    delay(spotifyUIIsActive() ? 5 : 100);
}
