#pragma once

#include <Arduino.h>

namespace TrainBoardAppInternal {

constexpr bool kRunSdBenchmarkOnBoot = false;
constexpr bool kSdOneBitMode = false;
constexpr uint32_t kSdFastFreqKhz = 20000;
constexpr uint32_t kSdSafeFreqKhz = 10000;
constexpr uint32_t kSdSlowFreqKhz = 400;

}  // namespace TrainBoardAppInternal
