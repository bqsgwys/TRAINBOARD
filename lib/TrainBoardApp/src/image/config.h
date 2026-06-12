#pragma once

#include <Arduino.h>

namespace TrainBoardAppInternal {

constexpr bool kJpegDirectRgb565 = true;
constexpr uint8_t kTransitionStepRows = 1;
constexpr uint16_t kTransitionFrameMs = 20;
constexpr uint32_t kImageHoldMs = 10000;

}  // namespace TrainBoardAppInternal
