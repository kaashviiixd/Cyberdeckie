
#include <Arduino.h>
#include <WiFi.h>
#include <time.h>

#include "config.h"
#include "display.h"
#include "ui.h"
#include "secrets.h"

Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

char lastDisplayedTime[6] = "";
char lastDisplayedSeconds[3] = "";

unsigned long lastWiFiAttempt = 0;
bool timeSynced = false;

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

    Serial.println("WiFi connection started.");
}

void setup() {

    Serial.begin(115200);

    initDisplay();

    drawHomeScreen();
    updateClock("--:--", "--");

    connectWiFi();

    // Indian Standard Time: UTC + 5:30
    configTime(
        19800,
        0,
        "pool.ntp.org",
        "time.google.com"
    );
}

void loop() {

    unsigned long now = millis();

    // Retry WiFi periodically
    if (WiFi.status() != WL_CONNECTED &&
        now - lastWiFiAttempt >= WIFI_RETRY_INTERVAL) {

        Serial.println("Retrying WiFi...");
        WiFi.reconnect();

        lastWiFiAttempt = now;
    }

    // Check system time
    time_t currentEpoch = time(nullptr);

    // Ignore time until it has been synchronised
    if (currentEpoch > 1700000000) {

        if (!timeSynced) {
            timeSynced = true;
            Serial.println("Time synchronised!");
        }

        struct tm timeInfo;

        localtime_r(&currentEpoch, &timeInfo);

        char currentTime[6];
        char currentSeconds[3];

        strftime(
            currentTime,
            sizeof(currentTime),
            "%H:%M",
            &timeInfo
        );

        strftime(
            currentSeconds,
            sizeof(currentSeconds),
            "%S",
            &timeInfo
        );

        // Update only when displayed values change
        if (strcmp(currentTime, lastDisplayedTime) != 0 ||
            strcmp(currentSeconds, lastDisplayedSeconds) != 0) {

            updateClock(currentTime, currentSeconds);

            strcpy(lastDisplayedTime, currentTime);
            strcpy(lastDisplayedSeconds, currentSeconds);
        }
    }

    delay(100);
}
