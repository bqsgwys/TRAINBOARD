#include "../log/log.h"
#include "ntp.h"

namespace TrainBoardAppInternal {

bool NtpClient::sync(tm& timeInfo, uint32_t timeoutMs)
{
    configTime(0, 0, "pool.ntp.org");

    const uint32_t start = millis();
    time_t now = 0;
    while (millis() - start < timeoutMs) {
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

    Serial.println("[NTP] sync timeout");
    return false;
}

}  // namespace TrainBoardAppInternal
