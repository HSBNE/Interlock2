#include "CardAuthoriser.h"
#include <ArduinoJson.h>
#include <ESP8266WiFi.h>
#include <WebSocketsClient.h>
#include "ArduinoJson/Document/StaticJsonDocument.hpp"
#include "Core.h"

CardAuthoriser::CardAuthoriser() {}

void CardAuthoriser::begin() {
    this->cache.begin();
}

static bool checkCardOverNetwork(long cardNumber) {
    constexpr size_t json_tx_size = 128;
    StaticJsonDocument<json_tx_size> json_tx;
    char json_tx_str[json_tx_size] = {0};

    // Static to take it off the stack, since it is so large. Large enough for 400 cards.
    bool connected = false;
    bool rx_avialable = false;
    static StaticJsonDocument<8192> json_rx;

    // Set up web socket
    WebSocketsClient ws;
    ws.beginSSL(Core::api_host, Core::api_port, Core::api_path);
    ws.onEvent([&rx_avialable, &connected](WStype_t type, uint8_t* payload, size_t length) {
        switch (type) {
            case WStype_DISCONNECTED:
                connected = false;
                log("Websocket disconnected");
                break;
            case WStype_CONNECTED:
                connected = true;
                log("Websocket connected");
                break;
            case WStype_TEXT: {
                const char* input = (const char*)payload;  // Must cast to const char* to force copy
                const DeserializationError err = deserializeJson(json_rx, input, length);
                if (DeserializationError::Ok == err) {
                    rx_avialable = true;
                } else {
                    log("Websocket deserilization error");
                }
            } break;
            default:
                break;
        }
    });

    // Wait for connection
    unsigned long timeout = millis() + 1000;
    while (!connected && millis() < timeout) {
        ws.loop();
        delay(10);
    }
    if (!connected) {
        log("Timed out connecting to websocket");
        return false;
    }

    // Send authentication packet
    json_tx.clear();
    json_tx["command"] = "authenticate";
    json_tx["secret_key"] = Core::api_key;
    serializeJson(json_tx, json_tx_str, json_tx_size - 1);
    if (!ws.sendTXT(json_tx_str)) {
        log("Wesocket failed to send authenticate command");
        return false;
    }

    // Await response to auth command
    timeout = millis() + 1000;
    while (connected && !rx_avialable && millis() < timeout) {
        ws.loop();
        delay(10);
    }
    if (!rx_avialable) {
        log("Websocket timed out waiting for response to authenticate command");
        return false;
    }

    // Parse response to auth command
    if (!json_tx["authorised"]) {
        log("Websocket connection not authourised");
        return false;
    }

    // Await sync
    timeout = millis() + 1000;
    while (connected && !rx_avialable && millis() < timeout) {
        ws.loop();
        delay(10);
    }
    if (!rx_avialable) {
        log("Websocket timed out waiting for response to authenticate command");
        return false;
    }

    // Parse sync
    JsonArray tags = json_tx["tags"];
    std::string card = std::to_string(cardNumber);
    for (size_t i = 0; i < tags.size(); i++) {
        if (card == tags[i]) {
            return true;
        }
    }

    log("No cards matched");
    return false;
}

bool CardAuthoriser::checkCard(long cardNumber) {
    log("Checking for authorization");

    // Check for the skeleton key
    if (cardNumber == Core::skeletonKeyCardNumber) {
        log("Skeleton key was used");
        return true;
    }

    bool accessGranted = checkCardOverNetwork(cardNumber);

    const String accessStr = (accessGranted) ? "granted" : "denied";
    log("Access " + accessStr + " to " + String(cardNumber));
    return accessGranted;
}

void CardAuthoriser::update() {
    // Get HTTP checkin response
    String payload = httpGET(String(Core::hostAddress) + "/api/" + Core::deviceTypeStr +
                             "/checkin/?secret=" + String(Core::hostSecret));
    log("[Update] HTTP Payload: " + payload);
    // Check for success
    if (payload == "") {
        return;
    }

    // Parse JSON
    const size_t capacity = JSON_OBJECT_SIZE(3) + 70;
    DynamicJsonDocument jsonDoc(capacity);
    deserializeJson(jsonDoc, payload);
    String serverHash = jsonDoc["hashOfTags"].as<String>();

    // Check if the cache needs updating an do so if required.
    if (serverHash != cache.getHash()) {
        this->cache.updateCacheFile();
    }
    jsonDoc.clear();
}
