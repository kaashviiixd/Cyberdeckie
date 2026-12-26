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
