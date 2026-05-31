#include "../log/log.h"
#include "ntp.h"

namespace TrainBoardAppInternal {

bool NtpClient::sync(tm& timeInfo, uint32_t timeoutMs)
{
    constexpr const char* kServers[] = {
        "0.pool.ntp.org",
        "1.pool.ntp.org",
        "2.pool.ntp.org",
        "3.pool.ntp.org",
    };

    for (uint8_t offset = 0; offset < 2; ++offset) {
        configTime(0,
                   0,
                   kServers[offset],
                   kServers[(offset + 1) % 4],
                   kServers[(offset + 2) % 4]);

        const uint32_t start = millis();
        time_t now = 0;
        while (millis() - start < timeoutMs / 2) {
            time(&now);
            if (now > 1700000000) {
                gmtime_r(&now, &timeInfo);
                Serial.printf("[NTP] UTC %04d-%02d-%02d %02d:%02d:%02d\r\n",
                              timeInfo.tm_year + 1900,
                              timeInfo.tm_mon + 1,
                              timeInfo.tm_mday,
                              timeInfo.tm_hour,
                              timeInfo.tm_min,
                              timeInfo.tm_sec);
                return true;
            }
            delay(250);
        }
    }

    Serial.println("[NTP] sync timeout");
    return false;
}

}  // namespace TrainBoardAppInternal
