// This class is used do determine if a card is valid or not.
// Internally, it handles if the the device is in networked of cached mode.

#pragma once

#include <ArduinoJson.h>
#include <WiFiClientSecureBearSSL.h>
#include "Cache.h"
#include "Core.h"
#include "Secrets.h"

class CardAuthoriser {
   public:
    CardAuthoriser();
    bool checkCard(long cardNumber);  // True if the card is authroised. False otherwise.
    void update();                    // Talks to the server to update cache.
    void begin();

   private:
    Cache cache;
};