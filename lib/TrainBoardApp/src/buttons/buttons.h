#pragma once

#include <Arduino.h>

#include "config.h"

namespace TrainBoardAppInternal {

enum class ButtonKey { None, Prev, Pause, Next, Mode };
enum class ButtonEvent { None, Short, Long };

struct ButtonState {
    ButtonKey stable = ButtonKey::None;
    ButtonKey lastRaw = ButtonKey::None;
    uint32_t rawChangedAt = 0;
    uint32_t pressedAt = 0;
    bool longSent = false;
};

extern uint32_t lastButtonAdcLogAt;
extern ButtonState buttonState;
extern TaskHandle_t buttonsTaskHandle;

void buttonsSetup();
void buttonsStartTask();
void buttonsTask(void*);
void buttonsRun();
ButtonEvent updateButton(ButtonKey& keyOut);

}  // namespace TrainBoardAppInternal
