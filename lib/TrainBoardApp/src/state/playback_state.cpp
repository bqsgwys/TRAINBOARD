#include "playback_state.h"

#include <Preferences.h>

#include "../common/task_config.h"
#include "../log/log.h"

namespace TrainBoardAppInternal {

namespace {

Preferences gPrefs;
bool gReady = false;
PlaybackRecord gLast;
PlaybackRecord gPending;
TaskHandle_t gTaskHandle = nullptr;
portMUX_TYPE gMux = portMUX_INITIALIZER_UNLOCKED;
bool gDirty = false;
bool gImmediate = false;
uint32_t gDirtyAt = 0;

constexpr char kNamespace[] = "trainboard";
constexpr char kVersionKey[] = "pb_ver";
constexpr char kValidKey[] = "pb_valid";
constexpr char kModeKey[] = "pb_mode";
constexpr char kVideoIndexKey[] = "pb_vid";
constexpr char kVideoFrameKey[] = "pb_vfrm";
constexpr char kImageIndexKey[] = "pb_img";
constexpr char kAudioOffsetKey[] = "pb_aoff";
constexpr char kSlideshowKey[] = "pb_slide";
constexpr uint8_t kCurrentVersion = 3;
constexpr uint32_t kSaveDebounceMs = 1500;

bool sameRecord(const PlaybackRecord& a, const PlaybackRecord& b)
{
    return a.valid == b.valid &&
           a.mode == b.mode &&
           a.videoIndex == b.videoIndex &&
           a.videoFrame == b.videoFrame &&
           a.imageIndex == b.imageIndex &&
           a.audioByteOffset == b.audioByteOffset &&
           a.slideshowEnabled == b.slideshowEnabled;
}

void taskEntry(void*)
{
    while (true) {
        PlaybackRecord record;
        bool shouldSave = false;
        const uint32_t now = millis();

        portENTER_CRITICAL(&gMux);
        if (gDirty && (gImmediate || now - gDirtyAt >= kSaveDebounceMs)) {
            record = gPending;
            gDirty = false;
            gImmediate = false;
            shouldSave = true;
        }
        portEXIT_CRITICAL(&gMux);

        if (shouldSave) {
            PlaybackState::save(record);
        }
        vTaskDelay(pdMS_TO_TICKS(250));
    }
}

}  // namespace

bool PlaybackState::begin()
{
    if (gReady) {
        return true;
    }
    gReady = gPrefs.begin(kNamespace, false);
    if (!gReady) {
        Serial.println("[STATE] NVS open failed");
        return false;
    }
    if (!gTaskHandle) {
        const BaseType_t created = xTaskCreate(taskEntry, "state", kStackState, nullptr, kPriorityLog, &gTaskHandle);
        if (created != pdPASS) {
            gTaskHandle = nullptr;
            Serial.println("[STATE] task create failed");
        }
    }
    return gReady;
}

PlaybackRecord PlaybackState::load()
{
    PlaybackRecord record;
    if (!begin()) {
        return record;
    }

    record.valid = gPrefs.getBool(kValidKey, false);
    const uint8_t version = gPrefs.getUChar(kVersionKey, 0);
    const uint8_t storedMode = gPrefs.getUChar(kModeKey, static_cast<uint8_t>(StoredPlayMode::Video));
    if (storedMode == static_cast<uint8_t>(StoredPlayMode::MusicAlarm)) {
        record.mode = StoredPlayMode::MusicAlarm;
    } else if (storedMode == static_cast<uint8_t>(StoredPlayMode::Image)) {
        record.mode = StoredPlayMode::Image;
    } else {
        record.mode = StoredPlayMode::Video;
    }
    record.videoIndex = gPrefs.getUInt(kVideoIndexKey, 0);
    record.videoFrame = gPrefs.getUInt(kVideoFrameKey, 0);
    record.imageIndex = gPrefs.getUInt(kImageIndexKey, 0);
    record.audioByteOffset = gPrefs.getUInt(kAudioOffsetKey, 0);
    record.slideshowEnabled = version < 2 ? true : gPrefs.getBool(kSlideshowKey, true);
    gLast = record;

    if (record.valid) {
        Serial.printf("[STATE] restore mode=%s video=%lu frame=%lu image=%lu audio=%lu slideshow=%s\r\n",
                      record.mode == StoredPlayMode::Video ? "video" : (record.mode == StoredPlayMode::Image ? "image" : "music_alarm"),
                      static_cast<unsigned long>(record.videoIndex),
                      static_cast<unsigned long>(record.videoFrame),
                      static_cast<unsigned long>(record.imageIndex),
                      static_cast<unsigned long>(record.audioByteOffset),
                      record.slideshowEnabled ? "ON" : "OFF");
    }
    return record;
}

bool PlaybackState::save(const PlaybackRecord& record)
{
    if (!begin()) {
        return false;
    }
    if (sameRecord(record, gLast)) {
        return true;
    }

    bool ok = true;
    ok = gPrefs.putUChar(kVersionKey, kCurrentVersion) != 0 && ok;
    ok = gPrefs.putBool(kValidKey, record.valid) != 0 && ok;
    ok = gPrefs.putUChar(kModeKey, static_cast<uint8_t>(record.mode)) != 0 && ok;
    ok = gPrefs.putUInt(kVideoIndexKey, record.videoIndex) != 0 && ok;
    ok = gPrefs.putUInt(kVideoFrameKey, record.videoFrame) != 0 && ok;
    ok = gPrefs.putUInt(kImageIndexKey, record.imageIndex) != 0 && ok;
    ok = gPrefs.putUInt(kAudioOffsetKey, record.audioByteOffset) != 0 && ok;
    ok = gPrefs.putBool(kSlideshowKey, record.slideshowEnabled) != 0 && ok;
    if (ok) {
        gLast = record;
        Serial.printf("[STATE] save mode=%s video=%lu frame=%lu image=%lu audio=%lu slideshow=%s\r\n",
                      record.mode == StoredPlayMode::Video ? "video" : (record.mode == StoredPlayMode::Image ? "image" : "music_alarm"),
                      static_cast<unsigned long>(record.videoIndex),
                      static_cast<unsigned long>(record.videoFrame),
                      static_cast<unsigned long>(record.imageIndex),
                      static_cast<unsigned long>(record.audioByteOffset),
                      record.slideshowEnabled ? "ON" : "OFF");
    } else {
        Serial.println("[STATE] save failed");
    }
    return ok;
}

void PlaybackState::requestSave(const PlaybackRecord& record, bool immediate)
{
    if (!begin()) {
        return;
    }
    if (sameRecord(record, gLast)) {
        return;
    }

    portENTER_CRITICAL(&gMux);
    gPending = record;
    gDirty = true;
    gImmediate = gImmediate || immediate;
    gDirtyAt = millis();
    portEXIT_CRITICAL(&gMux);
}

}  // namespace TrainBoardAppInternal
