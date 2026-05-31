#pragma once

#include <Arduino.h>

namespace TrainBoardAppInternal {

constexpr UBaseType_t kPriorityLog = 1;
constexpr UBaseType_t kPriorityButtons = 2;
constexpr UBaseType_t kPriorityAudioDecode = 3;
constexpr UBaseType_t kPriorityRealtime = 6;

constexpr BaseType_t kCoreAudio = 0;
constexpr BaseType_t kCoreAnimation = 1;

constexpr uint32_t kStackLog = 2048;
constexpr uint32_t kStackButtons = 3072;
constexpr uint32_t kStackClock = 4096;
constexpr uint32_t kStackMediaRead = 4096;
constexpr uint32_t kStackAnimation = 6144;
constexpr uint32_t kStackAudioI2s = 6144;
constexpr uint32_t kStackAudioWav = 6144;
constexpr uint32_t kStackAudioMp3 = 24576;

}  // namespace TrainBoardAppInternal
