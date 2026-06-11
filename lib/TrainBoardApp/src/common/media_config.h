#pragma once

#include <Arduino.h>

#include "../display/config.h"

namespace TrainBoardAppInternal {

constexpr char kVideoDir[] = "/videos";
constexpr char kImageDir[] = "/images";
constexpr size_t kMaxMediaFiles = 32;
constexpr size_t kMaxPathLength = 256;
constexpr size_t kFrameBytes = kMatrixWidth * kMatrixHeight * sizeof(uint16_t);

}  // namespace TrainBoardAppInternal
