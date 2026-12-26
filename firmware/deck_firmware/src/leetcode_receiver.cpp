#include "leetcode_receiver.h"

#include <ArduinoJson.h>
#include "display_manager.h"

static bool leetcodeTabOpen = false;

void leetcodeReceiverBegin(WebServer& server) {
    // Receive Accepted submission event
    server.on("/api/leetcode/accepted", HTTP_POST, [&server]() {

    Serial.println("LeetCode: ACCEPTED submission detected!");

    displayManagerNotifyAccepted();

    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json",
                "{\"status\":\"celebration_queued\"}");
    });
    // Chrome extension CORS preflight
    server.on("/api/leetcode", HTTP_OPTIONS, [&server]() {
        server.sendHeader("Access-Control-Allow-Origin", "*");
        server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
        server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
        server.send(204);
    });

    // Receive LeetCode tab status
    server.on("/api/leetcode", HTTP_POST, [&server]() {

        server.sendHeader("Access-Control-Allow-Origin", "*");

        if (!server.hasArg("plain")) {
            server.send(400, "application/json",
                        "{\"error\":\"Missing JSON body\"}");
            return;
        }

        JsonDocument doc;

        if (deserializeJson(doc, server.arg("plain"))) {
            server.send(400, "application/json",
                        "{\"error\":\"Invalid JSON\"}");
            return;
        }

        if (!doc["open"].is<bool>()) {
            server.send(400, "application/json",
                        "{\"error\":\"Missing boolean field: open\"}");
            return;
        }

        leetcodeTabOpen = doc["open"].as<bool>();

        displayManagerSetLeetcodeOpen(leetcodeTabOpen);

        Serial.print("LeetCode tab status: ");
        Serial.println(leetcodeTabOpen ? "OPEN" : "CLOSED");

        server.send(200, "application/json",
                    leetcodeTabOpen
                    ? "{\"status\":\"open\"}"
                    : "{\"status\":\"closed\"}");
    });

    // Check current status
    server.on("/api/leetcode", HTTP_GET, [&server]() {

        server.sendHeader("Access-Control-Allow-Origin", "*");

        server.send(200, "application/json",
                    leetcodeTabOpen
                    ? "{\"open\":true}"
                    : "{\"open\":false}");
    });

    Serial.println("LeetCode receiver registered.");
}