#pragma once

#include <Arduino.h>

namespace TrainBoardAppInternal {

constexpr size_t kVideoHeaderBytes = 32;
constexpr size_t kMjpgHeaderBytes = 32;
constexpr size_t kJpegBufferBytes = 96 * 1024;
constexpr size_t kMediaRingBytes = 512 * 1024;

}  // namespace TrainBoardAppInternal
