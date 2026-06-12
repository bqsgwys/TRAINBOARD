#pragma once

#include <Arduino.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

#include "config.h"

namespace TrainBoardAppInternal {

enum class StatusIcon : uint8_t {
    Play,
    Pause,
    AudioOn,
    AudioOff,
    BrightnessDown,
    BrightnessUp,
};

class Hub75Display {
public:
    static bool setup();
    static MatrixPanel_I2S_DMA* panel();
    static void clear();
    static void drawFrame(const uint16_t* frame);
    static void drawRows(int16_t y, const uint16_t* rows, uint16_t rowCount);
    static void adjustBrightness(int16_t delta);
    static uint8_t brightness();
    static void showStatusIcon(StatusIcon icon);
    static void showDirectoryInitial(char initial);
    static void showTimezoneOffset(int8_t offsetHours);
    static uint16_t black();
    static uint16_t red();
    static uint16_t green();
    static uint16_t blue();
    static uint16_t white();
    static uint16_t yellow();
    static uint16_t cyan();
};

}  // namespace TrainBoardAppInternal
