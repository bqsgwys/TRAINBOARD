#pragma once

#include <Arduino.h>
#include <SD_MMC.h>

#include "config.h"

namespace TrainBoardAppInternal {

class SDStorage {
public:
    static bool setup();
    static bool mount();
    static void runBenchmark();
};

}  // namespace TrainBoardAppInternal
