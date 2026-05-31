#pragma once

#include <Arduino.h>

namespace TrainBoardAppInternal {

constexpr UBaseType_t kPriorityLog = 1;
constexpr UBaseType_t kPriorityButtons = 2;
constexpr UBaseType_t kPriorityAudioDecode = 3;
constexpr UBaseType_t kPriorityRealtime = 6;

constexpr BaseType_t kCoreAudio = 0;
constexpr BaseType_t kCoreAnimation = 1;

}  // namespace TrainBoardAppInternal
