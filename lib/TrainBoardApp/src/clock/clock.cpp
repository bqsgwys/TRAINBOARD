#include "../../../../include/trainboard_pins.h"
#include "../log/log.h"
#include "../common/task_config.h"
#include "../network/ntp.h"
#include "../network/wifi.h"
#include "clock.h"

#include <Wire.h>

namespace TrainBoardAppInternal {

ClockModule clockModule;

bool ClockModule::Setup(ModuleContext& context)
{
    sdReady_ = context.sdReady;
    Wire.begin(TrainBoard::I2C::SDA, TrainBoard::I2C::SCL, TrainBoard::I2C::CLOCK_HZ);
    rtcReady_ = rtc_.begin(&Wire);
    if (!rtcReady_) {
        Serial.println("[RTC] DS3231 not found");
    }
    WiFiNetwork::setup(sdReady_);
    return true;
}

bool ClockModule::Start()
{
    running_ = true;
    const BaseType_t created = xTaskCreate(taskEntry, "clock", kStackClock, this, kPriorityButtons, &taskHandle_);
    if (created != pdPASS) {
        taskHandle_ = nullptr;
        Serial.println("[CLOCK] task create failed");
    }
    return true;
}

void ClockModule::Stop()
{
    running_ = false;
    if (taskHandle_) {
        vTaskDelete(taskHandle_);
        taskHandle_ = nullptr;
    }
}

bool ClockModule::Control(const ModuleControl& control)
{
    if (control.command == ModuleCommand::SyncTime) {
        return syncToRtc();
    }
    return false;
}

bool ClockModule::Set(ModuleParam, int32_t) { return false; }
bool ClockModule::Get(ModuleParam, int32_t&) const { return false; }

void ClockModule::taskEntry(void* context)
{
    static_cast<ClockModule*>(context)->task();
}

void ClockModule::task()
{
    Serial.println("[CLOCK] boot NTP sync start");
    syncToRtc();
    while (running_) {
        const uint32_t now = millis();
        if (!syncedOnce_ && now - lastAttemptAt_ >= 60UL * 1000UL) {
            syncToRtc();
        } else if (syncedOnce_ && now - lastSyncAt_ >= 6UL * 60UL * 60UL * 1000UL) {
            syncToRtc();
        }
        vTaskDelay(pdMS_TO_TICKS(60000));
    }
    vTaskDelete(nullptr);
}

bool ClockModule::syncToRtc()
{
    lastAttemptAt_ = millis();
    if (!rtcReady_) {
        return false;
    }
    if (!WiFiNetwork::connect()) {
        return false;
    }

    tm timeInfo = {};
    if (!NtpClient::sync(timeInfo)) {
        return false;
    }

    rtc_.adjust(DateTime(timeInfo.tm_year + 1900,
                         timeInfo.tm_mon + 1,
                         timeInfo.tm_mday,
                         timeInfo.tm_hour,
                         timeInfo.tm_min,
                         timeInfo.tm_sec));
    lastSyncAt_ = millis();
    syncedOnce_ = true;
    Serial.println("[RTC] updated from NTP UTC");
    return true;
}

}  // namespace TrainBoardAppInternal
