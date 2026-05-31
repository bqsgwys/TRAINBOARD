#pragma once

#include <Arduino.h>

namespace TrainBoardAppInternal {

constexpr uint16_t kPanelWidth = 64;
constexpr uint16_t kPanelHeight = 32;
constexpr uint8_t kChainLength = 2;
constexpr uint16_t kMatrixWidth = kPanelWidth * kChainLength;
constexpr uint16_t kMatrixHeight = kPanelHeight;
constexpr uint8_t kBrightness = 80;
constexpr uint16_t kFrameMs = 20;

}  // namespace TrainBoardAppInternal
