#pragma once

#include <Arduino.h>

namespace TrainBoardAppInternal {

struct WiFiCredentials {
    char ssid[64] = "2424";
    char password[64] = "24242424";
};

class WiFiNetwork {
public:
    static bool setup(bool sdReady);
    static bool connect(uint32_t timeoutMs = 15000);
    static bool connected();
    static const WiFiCredentials& credentials();

private:
    static bool loadOrCreateConfig(bool sdReady);
    static void writeDefaultConfig();
    static void trimLine(char* text);
};

}  // namespace TrainBoardAppInternal
