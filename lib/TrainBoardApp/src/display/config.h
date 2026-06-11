#pragma once

#include <stdint.h>

namespace TrainBoardAppInternal {

constexpr uint16_t kPanelWidth = 64;
constexpr uint16_t kPanelHeight = 32;
constexpr uint8_t kChainLength = 2;
constexpr uint16_t kMatrixWidth = kPanelWidth * kChainLength;
constexpr uint16_t kMatrixHeight = kPanelHeight;
constexpr uint8_t kBrightness = 48;
constexpr uint8_t kBrightnessMin = 8;
constexpr uint8_t kBrightnessStep = 16;
constexpr uint16_t kFrameMs = 20;

}  // namespace TrainBoardAppInternal
