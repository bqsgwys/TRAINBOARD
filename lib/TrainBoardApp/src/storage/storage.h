#pragma once

#include <Arduino.h>
#include <SD_MMC.h>

#include "config.h"

namespace TrainBoardAppInternal {

bool storageSetup();
bool mountSdCard();
void runSdBenchmark();

}  // namespace TrainBoardAppInternal
