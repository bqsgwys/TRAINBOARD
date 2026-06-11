#pragma once

#include <Arduino.h>

#include "../common/media_config.h"
#include "../core/module.h"

namespace TrainBoardAppInternal {

class MusicAlarmModule : public Module {
public:
    const char* name() const override { return "MusicAlarm"; }
    bool Setup(ModuleContext& context) override;
    bool Start() override;
    void Stop() override;
    bool Control(const ModuleControl& control) override;
    bool Set(ModuleParam param, int32_t value) override;
    bool Get(ModuleParam param, int32_t& value) const override;
    void previousTimezone();
    void nextTimezone();
    int8_t timezoneOffsetHours() const { return timezoneOffsetHours_; }

private:
    static void taskEntry(void* context);
    void task();
    void drawScreen();
    void refreshTitle();
    void loadTimezone();
    void saveTimezone();

    TaskHandle_t taskHandle_ = nullptr;
    volatile bool running_ = false;
    volatile bool active_ = false;
    volatile bool musicPaused_ = false;
    int8_t timezoneOffsetHours_ = 8;
    char title_[kMaxPathLength] = {};
    int16_t titleWidth_ = 0;
    int16_t scrollX_ = kMatrixWidth;
    uint32_t lastScrollAt_ = 0;
};

extern MusicAlarmModule musicAlarmModule;

}  // namespace TrainBoardAppInternal
