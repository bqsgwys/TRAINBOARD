#include "../../../../include/trainboard_pins.h"
#include "../log/log.h"
#include "../common/task_config.h"
#include "../network/ntp.h"
#include "../network/wifi.h"
#include "clock.h"

#include <Preferences.h>
#include <Wire.h>
#include <sys/time.h>

namespace TrainBoardAppInternal {

ClockModule clockModule;

namespace {

constexpr char kClockNamespace[] = "tb_clock";
constexpr char kNextNtpKey[] = "next_ntp";
constexpr uint32_t kNtpSyncIntervalSeconds = 6UL * 60UL * 60UL;
constexpr uint32_t kValidEpoch = 1700000000UL;

Preferences gClockPrefs;
bool gClockPrefsReady = false;

bool clockPrefsBegin()
{
    if (gClockPrefsReady) {
        return true;
    }
    gClockPrefsReady = gClockPrefs.begin(kClockNamespace, false);
    if (!gClockPrefsReady) {
        Serial.println("[CLOCK] NVS open failed");
    }
    return gClockPrefsReady;
}

}  // namespace

bool ClockModule::Setup(ModuleContext& context)
{
    sdReady_ = context.sdReady;
    Wire.begin(TrainBoard::I2C::SDA, TrainBoard::I2C::SCL, TrainBoard::I2C::CLOCK_HZ);
    rtcReady_ = rtc_.begin(&Wire);
    if (!rtcReady_) {
        Serial.println("[RTC] DS3231 not found");
    } else {
        rtcTimeValid_ = loadRtcToSystem();
    }
    loadNextNtpSync();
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
    if (!rtcTimeValid_) {
        Serial.println("[CLOCK] RTC unavailable/invalid, boot NTP sync start");
        syncToRtc();
    } else {
        const uint32_t epoch = nowEpoch();
        if (nextNtpSyncEpoch_ > epoch) {
            Serial.printf("[CLOCK] RTC loaded, next NTP at %lu\r\n", static_cast<unsigned long>(nextNtpSyncEpoch_));
        } else if (nextNtpSyncEpoch_ > 0) {
            Serial.println("[CLOCK] RTC loaded, NTP sync due");
            syncToRtc();
        } else {
            Serial.println("[CLOCK] RTC loaded, no NTP schedule");
        }
    }
    while (running_) {
        reconcileSystemWithRtc();
        const uint32_t uptime = millis();
        const uint32_t epoch = nowEpoch();
        if (epoch > kValidEpoch && nextNtpSyncEpoch_ > 0 && epoch >= nextNtpSyncEpoch_) {
            syncToRtc();
        } else if (!syncedOnce_ && nextNtpSyncEpoch_ == 0 && uptime - lastAttemptAt_ >= 60UL * 1000UL) {
            syncToRtc();
        }
        vTaskDelay(pdMS_TO_TICKS(60000));
    }
    vTaskDelete(nullptr);
}

bool ClockModule::loadRtcToSystem()
{
    if (!rtcReady_) {
        return false;
    }
    if (rtc_.lostPower()) {
        Serial.println("[RTC] lost power");
        return false;
    }

    const DateTime now = rtc_.now();
    if (now.year() < 2023 || now.year() > 2099) {
        Serial.printf("[RTC] invalid time: %04u-%02u-%02u %02u:%02u:%02u\r\n",
                      now.year(),
                      now.month(),
                      now.day(),
                      now.hour(),
                      now.minute(),
                      now.second());
        return false;
    }

    tm timeInfo = {};
    timeInfo.tm_year = now.year() - 1900;
    timeInfo.tm_mon = now.month() - 1;
    timeInfo.tm_mday = now.day();
    timeInfo.tm_hour = now.hour();
    timeInfo.tm_min = now.minute();
    timeInfo.tm_sec = now.second();
    const uint32_t epoch = now.unixtime();
    if (epoch <= kValidEpoch) {
        return false;
    }

    timeval tv = {};
    tv.tv_sec = epoch;
    settimeofday(&tv, nullptr);
    Serial.printf("[RTC] system time loaded UTC %04u-%02u-%02u %02u:%02u:%02u\r\n",
                  now.year(),
                  now.month(),
                  now.day(),
                  now.hour(),
                  now.minute(),
                  now.second());
    return true;
}

bool ClockModule::reconcileSystemWithRtc()
{
    if (!rtcReady_ || !rtcTimeValid_) {
        return false;
    }

    const uint32_t rtcEpoch = rtc_.now().unixtime();
    const uint32_t systemEpoch = nowEpoch();
    if (rtcEpoch <= kValidEpoch) {
        rtcTimeValid_ = false;
        Serial.println("[RTC] invalid during minute check");
        return false;
    }

    const int64_t difference =
        static_cast<int64_t>(rtcEpoch) - static_cast<int64_t>(systemEpoch);
    if (difference >= -1 && difference <= 1) {
        return true;
    }

    timeval tv = {};
    tv.tv_sec = rtcEpoch;
    settimeofday(&tv, nullptr);
    Serial.printf("[RTC] minute correction delta=%llds\r\n",
                  static_cast<long long>(difference));
    return true;
}

uint32_t ClockModule::nowEpoch() const
{
    const time_t now = time(nullptr);
    return now > 0 ? static_cast<uint32_t>(now) : 0;
}

void ClockModule::loadNextNtpSync()
{
    if (!clockPrefsBegin()) {
        return;
    }
    nextNtpSyncEpoch_ = gClockPrefs.getUInt(kNextNtpKey, 0);
    if (nextNtpSyncEpoch_ > 0) {
        Serial.printf("[CLOCK] next NTP schedule=%lu\r\n", static_cast<unsigned long>(nextNtpSyncEpoch_));
    }
}

void ClockModule::storeNextNtpSync(uint32_t epoch)
{
    if (!clockPrefsBegin() || epoch == nextNtpSyncEpoch_) {
        return;
    }
    if (gClockPrefs.putUInt(kNextNtpKey, epoch) == 0) {
        Serial.println("[CLOCK] save next NTP failed");
        return;
    }
    nextNtpSyncEpoch_ = epoch;
    Serial.printf("[CLOCK] next NTP saved=%lu\r\n", static_cast<unsigned long>(nextNtpSyncEpoch_));
}

bool ClockModule::syncToRtc()
{
    lastAttemptAt_ = millis();
    if (!WiFiNetwork::connect()) {
        return false;
    }

    tm timeInfo = {};
    if (!NtpClient::sync(timeInfo)) {
        return false;
    }

    if (rtcReady_) {
        rtc_.adjust(DateTime(timeInfo.tm_year + 1900,
                             timeInfo.tm_mon + 1,
                             timeInfo.tm_mday,
                             timeInfo.tm_hour,
                             timeInfo.tm_min,
                             timeInfo.tm_sec));
        Serial.println("[RTC] updated from NTP UTC");
    } else {
        Serial.println("[CLOCK] system time updated from NTP UTC");
    }
    lastSyncAt_ = millis();
    syncedOnce_ = true;
    const uint32_t epoch = nowEpoch();
    if (epoch > kValidEpoch) {
        storeNextNtpSync(epoch + kNtpSyncIntervalSeconds);
    }
    return true;
}

}  // namespace TrainBoardAppInternal
