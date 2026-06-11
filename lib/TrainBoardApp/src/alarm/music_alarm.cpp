#include "music_alarm.h"

#include <Preferences.h>
#include <time.h>

#include "../audio/audio.h"
#include "../common/task_config.h"
#include "../display/display.h"
#include "../font/shinonome12.h"
#include "../log/log.h"

namespace TrainBoardAppInternal {

MusicAlarmModule musicAlarmModule;

namespace {
GFXcanvas16 gAlarmCanvas(kMatrixWidth, kMatrixHeight);
constexpr uint32_t kScrollIntervalMs = 70;
constexpr char kAlarmNamespace[] = "tb_alarm";
constexpr char kTimezoneKey[] = "timezone";
constexpr int8_t kDefaultTimezone = 8;
constexpr int8_t kMinTimezone = -12;
constexpr int8_t kMaxTimezone = 14;

uint16_t color565(uint8_t red, uint8_t green, uint8_t blue)
{
    auto* panel = Hub75Display::panel();
    return panel ? panel->color565(red, green, blue) : 0;
}

uint16_t digitColor(char digit)
{
    // 0 maps to member 10; 1-9 map to members 1-9.
    static const uint8_t colors[10][3] = {
        {55, 180, 132},   // Shioriko
        {237, 125, 149},  // Ayumu
        {231, 214, 0},    // Kasumi
        {1, 183, 237},    // Shizuku
        {72, 94, 198},    // Karin
        {255, 88, 0},     // Ai
        {166, 100, 160},  // Kanata
        {216, 28, 47},    // Setsuna
        {132, 195, 110},  // Emma
        {156, 165, 185},  // Rina
    };
    const uint8_t index = digit >= '0' && digit <= '9' ? digit - '0' : 0;
    return color565(colors[index][0], colors[index][1], colors[index][2]);
}
}

bool MusicAlarmModule::Setup(ModuleContext&)
{
    loadTimezone();
    return true;
}

bool MusicAlarmModule::Start()
{
    running_ = true;
    const BaseType_t created = xTaskCreatePinnedToCore(taskEntry,
                                                       "music_alarm",
                                                       kStackAnimation,
                                                       this,
                                                       kPriorityRealtime,
                                                       &taskHandle_,
                                                       kCoreAnimation);
    if (created != pdPASS) {
        taskHandle_ = nullptr;
        Serial.println("[ALARM] task create failed");
    }
    return true;
}

void MusicAlarmModule::Stop()
{
    running_ = false;
    active_ = false;
    if (taskHandle_) {
        vTaskDelete(taskHandle_);
        taskHandle_ = nullptr;
    }
}

bool MusicAlarmModule::Control(const ModuleControl& control)
{
    switch (control.command) {
    case ModuleCommand::ToggleMode:
        active_ = control.value != 0;
        if (active_) {
            musicPaused_ = false;
            audioPlayer.playMusic();
            title_[0] = '\0';
            refreshTitle();
            drawScreen();
        } else {
            audioPlayer.stopPlayback();
        }
        return true;
    case ModuleCommand::Next:
        return audioPlayer.nextMusic();
    case ModuleCommand::Previous:
        return audioPlayer.previousMusic();
    case ModuleCommand::TogglePause:
        musicPaused_ = !musicPaused_;
        audioPlayer.setPlaybackPaused(musicPaused_);
        return true;
    default:
        return false;
    }
}

bool MusicAlarmModule::Set(ModuleParam param, int32_t value)
{
    if (param == ModuleParam::Paused) {
        musicPaused_ = value != 0;
        audioPlayer.setPlaybackPaused(musicPaused_);
        return true;
    }
    return false;
}

bool MusicAlarmModule::Get(ModuleParam param, int32_t& value) const
{
    if (param == ModuleParam::Paused) {
        value = musicPaused_ ? 1 : 0;
        return true;
    }
    return false;
}

void MusicAlarmModule::taskEntry(void* context)
{
    static_cast<MusicAlarmModule*>(context)->task();
}

void MusicAlarmModule::task()
{
    while (running_) {
        if (active_) {
            refreshTitle();
            const uint32_t now = millis();
            if (now - lastScrollAt_ >= kScrollIntervalMs) {
                lastScrollAt_ = now;
                --scrollX_;
                if (scrollX_ + titleWidth_ < 0) {
                    scrollX_ = kMatrixWidth;
                }
            }
            drawScreen();
        }
        vTaskDelay(pdMS_TO_TICKS(25));
    }
    vTaskDelete(nullptr);
}

void MusicAlarmModule::previousTimezone()
{
    timezoneOffsetHours_ = timezoneOffsetHours_ <= kMinTimezone ? kMaxTimezone : timezoneOffsetHours_ - 1;
    saveTimezone();
    Serial.printf("[ALARM] timezone=UTC%+d\r\n", timezoneOffsetHours_);
}

void MusicAlarmModule::nextTimezone()
{
    timezoneOffsetHours_ = timezoneOffsetHours_ >= kMaxTimezone ? kMinTimezone : timezoneOffsetHours_ + 1;
    saveTimezone();
    Serial.printf("[ALARM] timezone=UTC%+d\r\n", timezoneOffsetHours_);
}

void MusicAlarmModule::loadTimezone()
{
    Preferences preferences;
    if (!preferences.begin(kAlarmNamespace, true)) {
        Serial.println("[ALARM] timezone NVS open failed");
        return;
    }
    const int8_t saved = preferences.getChar(kTimezoneKey, kDefaultTimezone);
    preferences.end();
    timezoneOffsetHours_ =
        saved >= kMinTimezone && saved <= kMaxTimezone ? saved : kDefaultTimezone;
    Serial.printf("[ALARM] timezone loaded UTC%+d\r\n", timezoneOffsetHours_);
}

void MusicAlarmModule::saveTimezone()
{
    Preferences preferences;
    if (!preferences.begin(kAlarmNamespace, false)) {
        Serial.println("[ALARM] timezone NVS open failed");
        return;
    }
    const size_t written = preferences.putChar(kTimezoneKey, timezoneOffsetHours_);
    preferences.end();
    if (written == 0) {
        Serial.println("[ALARM] timezone save failed");
    }
}

void MusicAlarmModule::refreshTitle()
{
    if (!audioPlayer.musicPlaying()) {
        if (title_[0] != '\0') {
            title_[0] = '\0';
            titleWidth_ = 0;
            scrollX_ = kMatrixWidth;
        }
        return;
    }

    char current[kMaxPathLength] = {};
    if (!audioPlayer.copyCurrentMusicTitle(current, sizeof(current))) {
        title_[0] = '\0';
        titleWidth_ = 0;
        return;
    }
    if (strcmp(current, title_) != 0) {
        snprintf(title_, sizeof(title_), "%s", current);
        titleWidth_ = Shinonome12::textWidth(title_);
        scrollX_ = kMatrixWidth;
        lastScrollAt_ = millis();
    }
}

void MusicAlarmModule::drawScreen()
{
    time_t now = time(nullptr) + static_cast<time_t>(timezoneOffsetHours_) * 60 * 60;
    tm timeInfo = {};
    gmtime_r(&now, &timeInfo);

    char timeText[6] = {};
    char secondsText[3] = {};
    char dateText[20] = {};
    static constexpr const char* kWeekdays[] = {
        "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT",
    };
    snprintf(timeText, sizeof(timeText), "%02d:%02d", timeInfo.tm_hour, timeInfo.tm_min);
    snprintf(secondsText, sizeof(secondsText), "%02d", timeInfo.tm_sec);
    snprintf(dateText,
             sizeof(dateText),
             "%04d-%02d-%02d %s",
             timeInfo.tm_year + 1900,
             timeInfo.tm_mon + 1,
             timeInfo.tm_mday,
             kWeekdays[timeInfo.tm_wday]);

    const uint16_t rainbowColors[] = {
        color565(255, 70, 80),
        color565(255, 145, 40),
        color565(255, 220, 45),
        color565(75, 210, 105),
        color565(55, 190, 225),
        color565(70, 115, 245),
        color565(170, 90, 235),
        color565(245, 95, 180),
    };
    gAlarmCanvas.fillScreen(Hub75Display::black());

    for (uint8_t i = 0; i < 6; ++i) {
        gAlarmCanvas.drawCircle(0, 12, 12 - i * 2, rainbowColors[i]);
    }

    const uint16_t buildingColor = color565(42, 125, 170);
    const uint16_t buildingLight = color565(100, 205, 230);
    const uint16_t nijigasakiOrange = color565(243, 152, 1);
    gAlarmCanvas.fillTriangle(107, 5, 116, 5, 114, 12, buildingColor);
    gAlarmCanvas.fillTriangle(118, 5, 127, 5, 120, 12, buildingColor);
    gAlarmCanvas.drawFastVLine(114, 12, 6, nijigasakiOrange);
    gAlarmCanvas.drawFastVLine(120, 12, 6, nijigasakiOrange);
    gAlarmCanvas.drawLine(114, 17, 120, 17, nijigasakiOrange);
    gAlarmCanvas.drawLine(108, 4, 126, 4, buildingLight);
    gAlarmCanvas.fillRect(0, 18, kMatrixWidth, 2, nijigasakiOrange);

    gAlarmCanvas.setTextWrap(false);
    gAlarmCanvas.setTextSize(2);
    constexpr int16_t kTimeX = 25;
    for (uint8_t i = 0; timeText[i] != '\0'; ++i) {
        gAlarmCanvas.setTextColor(timeText[i] == ':'
                                      ? color565(190, 195, 200)
                                      : digitColor(timeText[i]));
        gAlarmCanvas.setCursor(kTimeX + i * 12, 2);
        gAlarmCanvas.print(timeText[i]);
    }
    gAlarmCanvas.setTextSize(1);
    gAlarmCanvas.setTextColor(color565(248, 180, 190));
    gAlarmCanvas.setCursor(91, 3);
    gAlarmCanvas.print(secondsText);

    // Keep the upper scene strictly above the orange divider.
    gAlarmCanvas.fillRect(0, 20, kMatrixWidth, 12, Hub75Display::black());
    if (title_[0] != '\0') {
        Shinonome12::drawText(gAlarmCanvas, scrollX_, 20, title_, nijigasakiOrange);
        gAlarmCanvas.fillRect(0, 20, 13, 12, Hub75Display::black());
        gAlarmCanvas.fillCircle(5, 28, 2, color565(245, 95, 180));
        gAlarmCanvas.drawLine(7, 27, 7, 21, color565(245, 95, 180));
        gAlarmCanvas.drawLine(7, 21, 11, 22, color565(245, 95, 180));
    } else {
        gAlarmCanvas.setTextSize(1);
        const int16_t dateWidth = static_cast<int16_t>(strlen(dateText)) * 6;
        const int16_t dateX = (kMatrixWidth - dateWidth) / 2;
        const uint16_t miaColor = color565(190, 195, 200);
        const uint16_t lanzhuColor = color565(248, 180, 190);
        bool weekday = false;
        for (uint8_t i = 0; dateText[i] != '\0'; ++i) {
            const char character = dateText[i];
            if (character == ' ') {
                weekday = true;
            }
            if (weekday) {
                gAlarmCanvas.setTextColor(lanzhuColor);
            } else if (character == '-') {
                gAlarmCanvas.setTextColor(miaColor);
            } else {
                gAlarmCanvas.setTextColor(digitColor(character));
            }
            gAlarmCanvas.setCursor(dateX + i * 6, 23);
            gAlarmCanvas.print(character);
        }
    }

    Hub75Display::drawFrame(gAlarmCanvas.getBuffer());
}

}  // namespace TrainBoardAppInternal
