#pragma once

#include <Arduino.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

#include "config.h"

namespace TrainBoardAppInternal {

extern MatrixPanel_I2S_DMA* display;
extern uint16_t cBlack;
extern uint16_t cRed;
extern uint16_t cGreen;
extern uint16_t cBlue;
extern uint16_t cWhite;
extern uint16_t cYellow;
extern uint16_t cCyan;

void displaySetup();
void initDisplay();

}  // namespace TrainBoardAppInternal
