#pragma once

#include <Arduino.h>
#include <RTClib.h>

#include "../core/module.h"

namespace TrainBoardAppInternal {

class ClockModule : public Module {
public:
    const char* name() const override { return "Clock"; }
    bool Setup(ModuleContext& context) override;
    bool Start() override;
    void Stop() override;
    bool Control(const ModuleControl& control) override;
    bool Set(ModuleParam param, int32_t value) override;
    bool Get(ModuleParam param, int32_t& value) const override;

private:
    static void taskEntry(void* context);
    void task();
    bool loadRtcToSystem();
    bool reconcileSystemWithRtc();
    bool syncToRtc();
    uint32_t nowEpoch() const;
    void loadNextNtpSync();
    void storeNextNtpSync(uint32_t epoch);

    RTC_DS3231 rtc_;
    TaskHandle_t taskHandle_ = nullptr;
    volatile bool running_ = false;
    bool rtcReady_ = false;
    bool rtcTimeValid_ = false;
    bool sdReady_ = false;
    bool syncedOnce_ = false;
    uint32_t nextNtpSyncEpoch_ = 0;
    uint32_t lastAttemptAt_ = 0;
    uint32_t lastSyncAt_ = 0;
};

extern ClockModule clockModule;

}  // namespace TrainBoardAppInternal
