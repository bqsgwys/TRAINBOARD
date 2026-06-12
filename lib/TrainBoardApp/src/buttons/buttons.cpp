#include "../../../../include/trainboard_pins.h"
#include "../common/task_config.h"
#include "../log/log.h"
#include "buttons.h"

namespace TrainBoardAppInternal {

ButtonModule buttonModule;

namespace {
const char* buttonKeyName(ButtonKey key)
{
    switch (key) {
    case ButtonKey::Prev: return "prev";
    case ButtonKey::Pause: return "pause";
    case ButtonKey::Next: return "next";
    case ButtonKey::Mode: return "mode";
    default: return "none";
    }
}
}

bool ButtonModule::Setup(ModuleContext&)
{
    pinMode(TrainBoard::Buttons::ANALOG_BUTTON, INPUT);
    analogReadResolution(12);
    analogSetPinAttenuation(TrainBoard::Buttons::ANALOG_BUTTON, ADC_11db);
    return true;
}

bool ButtonModule::Start()
{
    running_ = true;
    const BaseType_t created = xTaskCreate(taskEntry, "buttons", kStackButtons, this, kPriorityButtons, &taskHandle_);
    if (created != pdPASS) {
        taskHandle_ = nullptr;
        Serial.println("[BTN] task create failed");
    }
    return true;
}

void ButtonModule::Stop()
{
    running_ = false;
    if (taskHandle_) {
        vTaskDelete(taskHandle_);
        taskHandle_ = nullptr;
    }
}

bool ButtonModule::Control(const ModuleControl&) { return false; }
bool ButtonModule::Set(ModuleParam, int32_t) { return false; }
bool ButtonModule::Get(ModuleParam, int32_t&) const { return false; }

void ButtonModule::taskEntry(void* context)
{
    auto* self = static_cast<ButtonModule*>(context);
    while (self->running_) {
        self->run();
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    vTaskDelete(nullptr);
}

void ButtonModule::run()
{
    ButtonKey key = ButtonKey::None;
    const ButtonEvent event = update(key);
    const uint32_t now = millis();
    if (pauseClickPending_ && now - pauseClickAt_ >= kDoubleClickMs) {
        pauseClickPending_ = false;
        if (callbacks_.onPause) callbacks_.onPause();
    }
    if (event == ButtonEvent::None) return;

    if (event == ButtonEvent::Long && key == ButtonKey::Pause) {
        pauseClickPending_ = false;
        if (callbacks_.onAudioToggle) callbacks_.onAudioToggle();
        return;
    }
    if (event == ButtonEvent::Long && key == ButtonKey::Prev) {
        if (callbacks_.onBrightnessDown) callbacks_.onBrightnessDown();
        return;
    }
    if (event == ButtonEvent::Long && key == ButtonKey::Next) {
        if (callbacks_.onBrightnessUp) callbacks_.onBrightnessUp();
        return;
    }
    if (event == ButtonEvent::Long && key == ButtonKey::Mode) {
        if (callbacks_.onModeLong) callbacks_.onModeLong();
        return;
    }
    if (key == ButtonKey::Mode) {
        if (callbacks_.onMode) callbacks_.onMode();
    } else if (key == ButtonKey::Prev) {
        if (callbacks_.onPrevious) callbacks_.onPrevious();
    } else if (key == ButtonKey::Pause) {
        if (pauseClickPending_ && now - pauseClickAt_ < kDoubleClickMs) {
            pauseClickPending_ = false;
            if (callbacks_.onPauseDouble) callbacks_.onPauseDouble();
        } else {
            pauseClickPending_ = true;
            pauseClickAt_ = now;
        }
    } else if (key == ButtonKey::Next) {
        if (callbacks_.onNext) callbacks_.onNext();
    }
}

ButtonKey ButtonModule::readRaw()
{
    const int value = analogRead(TrainBoard::Buttons::ANALOG_BUTTON);
    lastAdcValue_ = value;
    if (value < 250) return ButtonKey::None;
    if (value < 750) return ButtonKey::Mode;
    if (value < 1250) return ButtonKey::Next;
    if (value < 1850) return ButtonKey::Pause;
    if (value < 2700) return ButtonKey::Prev;
    return ButtonKey::None;
}

ButtonEvent ButtonModule::update(ButtonKey& keyOut)
{
    const uint32_t now = millis();
    const ButtonKey raw = readRaw();
    if (raw != state_.lastRaw) {
        state_.lastRaw = raw;
        state_.rawChangedAt = now;
    }
    if (now - state_.rawChangedAt < kButtonDebounceMs) return ButtonEvent::None;
    if (raw != state_.stable) {
        const ButtonKey old = state_.stable;
        state_.stable = raw;
        Serial.printf("[BTN] key=%s adc=%d\r\n", buttonKeyName(raw), lastAdcValue_);
        if (old == ButtonKey::Mode && callbacks_.onModeHeld) {
            callbacks_.onModeHeld(false);
        }
        if (raw != ButtonKey::None) {
            state_.pressedAt = now;
            state_.longSent = false;
            if (raw == ButtonKey::Mode && callbacks_.onModeHeld) {
                callbacks_.onModeHeld(true);
            }
        } else if (old != ButtonKey::None && !state_.longSent) {
            keyOut = old;
            return ButtonEvent::Short;
        }
    }
    if (state_.stable != ButtonKey::None && !state_.longSent && now - state_.pressedAt >= kLongPressMs) {
        state_.longSent = true;
        keyOut = state_.stable;
        return ButtonEvent::Long;
    }
    return ButtonEvent::None;
}

}  // namespace TrainBoardAppInternal
