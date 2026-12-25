
#include <Arduino.h>
#include <WiFi.h>
#include <time.h>

#include "config.h"
#include "display.h"
#include "ui.h"
#include "secrets.h"

Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

char lastDisplayedTime[6] = "";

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

    Serial.print("Connecting to WiFi");

    unsigned long startTime = millis();

    while (WiFi.status() != WL_CONNECTED &&
           millis() - startTime < 15000) {

        delay(300);
        Serial.print(".");
    }

    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("\nWiFi connected!");
        Serial.println(WiFi.localIP());
    } else {
        Serial.println("\nWiFi connection failed!");
    }
}

void setup() {

    Serial.begin(115200);

    initDisplay();

    drawHomeScreen("--:--");

    connectWiFi();

    // Indian Standard Time: UTC + 5 hours 30 minutes
    configTime(
        19800,
        0,
        "pool.ntp.org",
        "time.google.com"
    );

    Serial.println("Waiting for time synchronisation...");
}

void loop() {

    struct tm timeInfo;

    if (WiFi.status() == WL_CONNECTED &&
        getLocalTime(&timeInfo, 50)) {

        char currentTime[6];

        strftime(
            currentTime,
            sizeof(currentTime),
            "%H:%M",
            &timeInfo
        );

        // Update display only when minute changes
        if (strcmp(currentTime, lastDisplayedTime) != 0) {

            drawHomeScreen(currentTime);

            strcpy(lastDisplayedTime, currentTime);

            Serial.print("Current time: ");
            Serial.println(currentTime);
        }
    }

    delay(200);
}
