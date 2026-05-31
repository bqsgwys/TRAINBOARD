#include "../../../../include/trainboard_pins.h"
#include "../audio/audio.h"
#include "../app.h"
#include "../common/task_config.h"
#include "../image/image.h"
#include "../log/log.h"
#include "buttons.h"

namespace TrainBoardAppInternal {

uint32_t lastButtonAdcLogAt = 0;
ButtonState buttonState;
TaskHandle_t buttonsTaskHandle = nullptr;

void buttonsSetup()
{
    pinMode(TrainBoard::Buttons::ANALOG_BUTTON, INPUT);
    analogReadResolution(12);
    analogSetPinAttenuation(TrainBoard::Buttons::ANALOG_BUTTON, ADC_11db);
}

void buttonsStartTask()
{
    const BaseType_t created = xTaskCreate(buttonsTask,
                                           "buttons",
                                           4096,
                                           nullptr,
                                           kPriorityButtons,
                                           &buttonsTaskHandle);
    if (created != pdPASS) {
        buttonsTaskHandle = nullptr;
        Serial.println("[BTN] task create failed");
    }
}

void buttonsTask(void*)
{
    while (true) {
        buttonsRun();
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

void buttonsRun()
{
    ButtonKey key = ButtonKey::None;
    const ButtonEvent event = updateButton(key);
    if (event == ButtonEvent::None) {
        return;
    }

    if (event == ButtonEvent::Long && key == ButtonKey::Pause) {
        toggleAudioOutput();
        return;
    }
    if (event == ButtonEvent::Long && key == ButtonKey::Next) {
        toggleImageSlideshow();
        return;
    }

    if (key == ButtonKey::Mode) {
        switchMode();
        return;
    }

    if (key == ButtonKey::Prev) {
        prevItem();
    } else if (key == ButtonKey::Pause) {
        togglePause();
    } else if (key == ButtonKey::Next) {
        nextItem();
    }
}

ButtonKey readButtonRaw()
{
    const int value = analogRead(TrainBoard::Buttons::ANALOG_BUTTON);
    const uint32_t now = millis();
    if (now - lastButtonAdcLogAt >= 1000) {
        lastButtonAdcLogAt = now;
        Serial.printf("[BTN] adc=%d\r\n", value);
    }

    if (value < 250) {
        return ButtonKey::None;
    }
    if (value < 750) {
        return ButtonKey::Prev;
    }
    if (value < 1250) {
        return ButtonKey::Pause;
    }
    if (value < 1850) {
        return ButtonKey::Next;
    }
    if (value < 2700) {
        return ButtonKey::Mode;
    }
    return ButtonKey::None;
}

ButtonEvent updateButton(ButtonKey& keyOut)
{
    const uint32_t now = millis();
    const ButtonKey raw = readButtonRaw();

    if (raw != buttonState.lastRaw) {
        buttonState.lastRaw = raw;
        buttonState.rawChangedAt = now;
    }

    if (now - buttonState.rawChangedAt < kButtonDebounceMs) {
        return ButtonEvent::None;
    }

    if (raw != buttonState.stable) {
        const ButtonKey old = buttonState.stable;
        buttonState.stable = raw;

        if (raw != ButtonKey::None) {
            buttonState.pressedAt = now;
            buttonState.longSent = false;
        } else if (old != ButtonKey::None && !buttonState.longSent) {
            keyOut = old;
            return ButtonEvent::Short;
        }
    }

    if (buttonState.stable != ButtonKey::None &&
        !buttonState.longSent &&
        now - buttonState.pressedAt >= kLongPressMs) {
        buttonState.longSent = true;
        keyOut = buttonState.stable;
        return ButtonEvent::Long;
    }

    return ButtonEvent::None;
}

}  // namespace TrainBoardAppInternal
