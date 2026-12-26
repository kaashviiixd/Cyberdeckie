#pragma once
#include <Arduino.h>
#include <WebServer.h>
#include <LittleFS.h>

// Your drawing function: draw the wallpaper, return true only if it worked.
typedef bool (*AuraDrawFn)(const String& id);

inline void auraWebBegin(WebServer& server, AuraDrawFn draw, const String& initialWallpaper = "starlight") {
  static WebServer* web;
  static AuraDrawFn drawFn;
  static String current = initialWallpaper;
  static bool filesystemReady = false;
  web = &server;
  drawFn = draw;
  current = initialWallpaper;

  filesystemReady = LittleFS.begin();
  if (!filesystemReady) {
    Serial.println("LittleFS mount FAILED. Check partition settings and uploadfs.");
  } else {
    Serial.println("LittleFS mounted successfully.");
    Serial.printf("LittleFS total: %u bytes, used: %u bytes\n",
                  (unsigned)LittleFS.totalBytes(), (unsigned)LittleFS.usedBytes());
    Serial.printf("/index.html: %s\n", LittleFS.exists("/index.html") ? "FOUND" : "MISSING");
    Serial.printf("/style.css: %s\n", LittleFS.exists("/style.css") ? "FOUND" : "MISSING");
    Serial.printf("/script.js: %s\n", LittleFS.exists("/script.js") ? "FOUND" : "MISSING");
  }

  // Handle the browser's exact root request explicitly.
  server.on("/", HTTP_GET, []() {
    if (!filesystemReady) {
      web->send(503, "text/plain", "LittleFS is not mounted. Check Serial Monitor.");
      return;
    }
    File file = LittleFS.open("/index.html", "r");
    if (!file) {
      web->send(404, "text/plain", "LittleFS is mounted, but /index.html is missing. Upload the LittleFS filesystem.");
      return;
    }
    web->streamFile(file, "text/html");
    file.close();
  });

  server.serveStatic("/", LittleFS, "/index.html");
  server.serveStatic("/index.html", LittleFS, "/index.html");
  server.serveStatic("/style.css", LittleFS, "/style.css");
  server.serveStatic("/script.js", LittleFS, "/script.js");

  server.on("/api/status", HTTP_GET, []() {
    web->send(200, "application/json",
              "{\"device\":\"aura\",\"wallpaper\":\"" + current + "\"}");
  });

  server.on("/api/wallpaper", HTTP_GET, []() {
    String id = web->arg("id");
    if (id != "starlight" && id != "galaxy" && id != "lunar" && id != "pixel-dream") {
      web->send(400, "application/json", "{\"ok\":false,\"error\":\"unknown id\"}");
      return;
    }
    if (!drawFn(id)) {
      web->send(501, "application/json", "{\"ok\":false,\"error\":\"not drawn\"}");
      return;
    }
    current = id;
    web->send(200, "application/json", "{\"ok\":true,\"wallpaper\":\"" + id + "\"}");
  });
}
