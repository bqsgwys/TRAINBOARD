#include <SD_MMC.h>
#include <WiFi.h>

#include "../log/log.h"
#include "wifi.h"

namespace TrainBoardAppInternal {

namespace {
constexpr char kWifiConfigPath[] = "/wifi.conf";
constexpr char kDefaultSsid[] = "2424_2";
constexpr char kDefaultPassword[] = "24242424";
constexpr char kOldDefaultSsid[] = "2424";
WiFiCredentials gCredentials;
}

bool WiFiNetwork::setup(bool sdReady)
{
    loadOrCreateConfig(sdReady);
    return true;
}

bool WiFiNetwork::connect(uint32_t timeoutMs)
{
    if (connected()) {
        return true;
    }

    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    Serial.printf("[WIFI] connect ssid=%s\r\n", gCredentials.ssid);
    WiFi.begin(gCredentials.ssid, gCredentials.password);
    const uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) {
        delay(250);
    }
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[WIFI] connect failed");
        return false;
    }
    Serial.printf("[WIFI] OK ip=%s\r\n", WiFi.localIP().toString().c_str());
    return true;
}

bool WiFiNetwork::connected()
{
    return WiFi.status() == WL_CONNECTED;
}

const WiFiCredentials& WiFiNetwork::credentials()
{
    return gCredentials;
}

bool WiFiNetwork::loadOrCreateConfig(bool sdReady)
{
    if (!sdReady) {
        Serial.println("[WIFI] SD unavailable, using default credentials");
        return false;
    }

    File file = SD_MMC.open(kWifiConfigPath, FILE_READ);
    if (!file) {
        writeDefaultConfig();
        Serial.println("[WIFI] created default /wifi.conf");
        return true;
    }

    const size_t ssidLen = file.readBytesUntil('\n', gCredentials.ssid, sizeof(gCredentials.ssid) - 1);
    gCredentials.ssid[ssidLen] = '\0';
    const size_t passLen = file.readBytesUntil('\n', gCredentials.password, sizeof(gCredentials.password) - 1);
    gCredentials.password[passLen] = '\0';
    file.close();

    trimLine(gCredentials.ssid);
    trimLine(gCredentials.password);
    if (gCredentials.ssid[0] == '\0') {
        snprintf(gCredentials.ssid, sizeof(gCredentials.ssid), "%s", kDefaultSsid);
    }
    if (gCredentials.password[0] == '\0') {
        snprintf(gCredentials.password, sizeof(gCredentials.password), "%s", kDefaultPassword);
    }
    if (strcmp(gCredentials.ssid, kOldDefaultSsid) == 0 && strcmp(gCredentials.password, kDefaultPassword) == 0) {
        snprintf(gCredentials.ssid, sizeof(gCredentials.ssid), "%s", kDefaultSsid);
        writeDefaultConfig();
        Serial.println("[WIFI] migrated /wifi.conf to 2.4G default SSID");
    }
    return true;
}

void WiFiNetwork::writeDefaultConfig()
{
    File file = SD_MMC.open(kWifiConfigPath, FILE_WRITE);
    if (!file) {
        Serial.println("[WIFI] write /wifi.conf failed");
        return;
    }
    file.println(gCredentials.ssid);
    file.println(gCredentials.password);
    file.close();
}

void WiFiNetwork::trimLine(char* text)
{
    size_t length = strlen(text);
    while (length > 0 && (text[length - 1] == '\r' || text[length - 1] == '\n' || text[length - 1] == ' ' || text[length - 1] == '\t')) {
        text[--length] = '\0';
    }
}

}  // namespace TrainBoardAppInternal
