#pragma once

#include <Arduino.h>
#include "../display/config.h"

namespace TrainBoardAppInternal {

constexpr char kVideoDir[] = "/videos";
constexpr char kImageDir[] = "/images";
constexpr size_t kMaxMediaFiles = 32;
constexpr size_t kMaxPathLength = 64;
constexpr size_t kVideoHeaderBytes = 32;
constexpr size_t kMjpgHeaderBytes = 32;
constexpr size_t kFrameBytes = kMatrixWidth * kMatrixHeight * sizeof(uint16_t);
constexpr size_t kJpegBufferBytes = 96 * 1024;
constexpr bool kJpegDirectRgb565 = true;
constexpr bool kJpegSwapGreenBlue = true;
constexpr uint8_t kTransitionStepRows = 1;
constexpr uint16_t kTransitionFrameMs = 20;
constexpr uint32_t kImageHoldMs = 5000;

}  // namespace TrainBoardAppInternal
