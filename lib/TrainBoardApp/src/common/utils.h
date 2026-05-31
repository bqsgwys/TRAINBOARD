#pragma once

#include <Arduino.h>

namespace TrainBoardAppInternal {

uint16_t readLe16(const uint8_t* p);
uint32_t readLe32(const uint8_t* p);
bool endsWithIgnoreCase(const char* text, const char* suffix);

}  // namespace TrainBoardAppInternal
