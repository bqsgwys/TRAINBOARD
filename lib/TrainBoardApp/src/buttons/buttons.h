#pragma once

#include <Arduino.h>

#include "../core/module.h"
#include "config.h"

namespace TrainBoardAppInternal {

enum class ButtonKey { None, Prev, Pause, Next, Mode };
enum class ButtonEvent { None, Short, Long };

struct ButtonCallbacks {
    void (*onMode)() = nullptr;
    void (*onModeLong)() = nullptr;
    void (*onModeHeld)(bool held) = nullptr;
    void (*onPrevious)() = nullptr;
    void (*onNext)() = nullptr;
    void (*onPause)() = nullptr;
    void (*onPauseDouble)() = nullptr;
    void (*onAudioToggle)() = nullptr;
    void (*onBrightnessDown)() = nullptr;
    void (*onBrightnessUp)() = nullptr;
};

class ButtonModule : public Module {
public:
    const char* name() const override { return "Button"; }
    bool Setup(ModuleContext& context) override;
    bool Start() override;
    void Stop() override;
    bool Control(const ModuleControl& control) override;
    bool Set(ModuleParam param, int32_t value) override;
    bool Get(ModuleParam param, int32_t& value) const override;
    void setCallbacks(const ButtonCallbacks& callbacks) { callbacks_ = callbacks; }
    void run();

private:
    struct State {
        ButtonKey stable = ButtonKey::None;
        ButtonKey lastRaw = ButtonKey::None;
        uint32_t rawChangedAt = 0;
        uint32_t pressedAt = 0;
        bool longSent = false;
    };

    static void taskEntry(void* context);
    ButtonKey readRaw();
    ButtonEvent update(ButtonKey& keyOut);

    State state_;
    ButtonCallbacks callbacks_;
    TaskHandle_t taskHandle_ = nullptr;
    int lastAdcValue_ = 0;
    uint32_t pauseClickAt_ = 0;
    bool pauseClickPending_ = false;
    volatile bool running_ = false;
};

extern ButtonModule buttonModule;

}  // namespace TrainBoardAppInternal
