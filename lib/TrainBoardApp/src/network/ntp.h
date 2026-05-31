#pragma once

#include <Arduino.h>
#include <time.h>

namespace TrainBoardAppInternal {

class NtpClient {
public:
    static bool sync(tm& timeInfo, uint32_t timeoutMs = 20000);
};

}  // namespace TrainBoardAppInternal
