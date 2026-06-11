#include "app.h"
#include "alarm/music_alarm.h"
#include "audio/audio.h"
#include "buffers/buffers.h"
#include "buttons/buttons.h"
#include "clock/clock.h"
#include "codec/codec.h"
#include "common/task_config.h"
#include "core/module.h"
#include "display/display.h"
#include "image/image.h"
#include "log/log.h"
#include "state/playback_state.h"
#include "storage/storage.h"
#include "video/video.h"

namespace TrainBoardAppInternal {

TrainBoardApp trainBoardApp;

namespace {
void onMode() { trainBoardApp.switchMode(); }
void onPrevious() { trainBoardApp.previous(); }
void onNext() { trainBoardApp.next(); }
void onPause() { trainBoardApp.togglePause(); }
void onAudioToggle() { trainBoardApp.toggleAudio(); }
void onBrightnessDown() { trainBoardApp.brightnessDown(); }
void onBrightnessUp() { trainBoardApp.brightnessUp(); }
void onImageChanged() { trainBoardApp.requestPlaybackSave(true); }
}

void TrainBoardApp::Setup()
{
    Serial.begin(115200);
    const uint32_t start = millis();
    while (!Serial && millis() - start < 2000) {
        delay(10);
    }

    Serial.println();
    Serial.println("TRAINBOARD media player");
    PlaybackState::begin();

    core.context().sdReady = SDStorage::setup();
    if (!Hub75Display::setup()) {
        while (true) delay(1000);
    }
    if (!psBuffer.setup()) {
        while (true) delay(1000);
    }
    if (!Codec::setup()) {
        while (true) delay(1000);
    }

    buttonModule.setCallbacks({
        onMode,
        onPrevious,
        onNext,
        onPause,
        onAudioToggle,
        onBrightnessDown,
        onBrightnessUp,
    });
    imageSlider.setChangeCallback(onImageChanged);

    core.Register(audioPlayer);
    core.Register(videoPlayer);
    core.Register(imageSlider);
    core.Register(musicAlarmModule);
    core.Register(clockModule);
    core.Register(buttonModule);
    core.Register(loggerModule);

    core.Setup();
    playbackRecord_ = PlaybackState::load();
    restorePlaybackRecord();
    running_ = true;
    core.Start();
    activateInitialMode();
    const BaseType_t stateCreated = xTaskCreate(stateTaskEntry, "app_state", kStackState, this, kPriorityLog, &stateTaskHandle_);
    if (stateCreated != pdPASS) {
        stateTaskHandle_ = nullptr;
        Serial.println("[STATE] app task create failed");
    }

    Serial.printf("[RUN] display=%ux%u fps=%u audio=%s\r\n",
                  kMatrixWidth,
                  kMatrixHeight,
                  1000 / kFrameMs,
                  kAudioEnabled ? (audioPlayer.ready() ? "OK" : "OFF") : "DISABLED");
    if (audioPlayer.ready()) {
        Serial.printf("[AUDIO] buffer=%u/%u bytes output=%s\r\n",
                      static_cast<unsigned>(audioPlayer.bufferUsed()),
                      static_cast<unsigned>(kAudioRingBytes),
                      audioPlayer.outputEnabled() ? "ON" : "OFF");
    }
}

void TrainBoardApp::Loop()
{
    vTaskDelete(nullptr);
}

void TrainBoardApp::activateInitialMode()
{
    if (playbackRecord_.valid) {
        if (playbackRecord_.mode == StoredPlayMode::Video && videoPlayer.hasFiles()) {
            activateMode(PlayMode::Video);
            return;
        }
        if (playbackRecord_.mode == StoredPlayMode::Image && imageSlider.hasFiles()) {
            activateMode(PlayMode::Image);
            return;
        }
        if (playbackRecord_.mode == StoredPlayMode::MusicAlarm && audioPlayer.hasMusic()) {
            activateMode(PlayMode::MusicAlarm);
            return;
        }
    }

    if (videoPlayer.hasFiles()) {
        activateMode(PlayMode::Video);
    } else if (imageSlider.hasFiles()) {
        activateMode(PlayMode::Image);
    } else if (audioPlayer.hasMusic()) {
        activateMode(PlayMode::MusicAlarm);
    } else {
        Hub75Display::clear();
        Serial.println("[PLAYBACK] no files in /videos, /images, or /music");
    }
}

void TrainBoardApp::activateMode(PlayMode mode)
{
    mode_ = mode;
    videoPlayer.Control({ModuleCommand::ToggleMode, mode == PlayMode::Video ? 1U : 0U});
    imageSlider.Control({ModuleCommand::ToggleMode, mode == PlayMode::Image ? 1U : 0U});
    musicAlarmModule.Control({ModuleCommand::ToggleMode, mode == PlayMode::MusicAlarm ? 1U : 0U});
    Serial.printf("[MODE] %s\r\n",
                  mode == PlayMode::Video ? "video" : (mode == PlayMode::Image ? "image" : "music_alarm"));
    savePlaybackRecord(true);
}

void TrainBoardApp::restorePlaybackRecord()
{
    if (!playbackRecord_.valid) {
        return;
    }
    videoPlayer.setIndex(playbackRecord_.videoIndex);
    videoPlayer.setFrameIndex(playbackRecord_.videoFrame);
    imageSlider.setIndex(playbackRecord_.imageIndex);
    imageSlider.Set(ModuleParam::Slideshow, playbackRecord_.slideshowEnabled ? 1 : 0);
    audioPlayer.setResumeByteOffset(playbackRecord_.audioByteOffset);
}

PlaybackRecord TrainBoardApp::makePlaybackRecord() const
{
    PlaybackRecord record;
    record.valid = true;
    record.mode = mode_ == PlayMode::Video ? StoredPlayMode::Video
                                           : (mode_ == PlayMode::Image ? StoredPlayMode::Image : StoredPlayMode::MusicAlarm);
    record.videoIndex = static_cast<uint32_t>(videoPlayer.currentIndex());
    record.videoFrame = videoPlayer.currentFrame();
    record.imageIndex = static_cast<uint32_t>(imageSlider.currentIndex());
    record.audioByteOffset = audioPlayer.currentByteOffset();
    record.slideshowEnabled = imageSlider.slideshowEnabled();
    return record;
}

void TrainBoardApp::savePlaybackRecord(bool immediate)
{
    PlaybackState::requestSave(makePlaybackRecord(), immediate);
}

void TrainBoardApp::requestPlaybackSave(bool immediate)
{
    savePlaybackRecord(immediate);
}

void TrainBoardApp::stateTaskEntry(void* context)
{
    static_cast<TrainBoardApp*>(context)->stateTask();
}

void TrainBoardApp::stateTask()
{
    while (running_) {
        savePlaybackRecord(false);
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
    vTaskDelete(nullptr);
}

void TrainBoardApp::switchMode()
{
    paused_ = false;
    if (mode_ == PlayMode::Video) {
        activateMode(PlayMode::Image);
    } else if (mode_ == PlayMode::Image) {
        activateMode(PlayMode::MusicAlarm);
    } else {
        activateMode(PlayMode::Video);
    }
}

void TrainBoardApp::next()
{
    if (mode_ == PlayMode::Video) {
        videoPlayer.Control({ModuleCommand::Next, 0});
    } else if (mode_ == PlayMode::Image) {
        imageSlider.Control({ModuleCommand::Next, 0});
    } else {
        musicAlarmModule.Control({ModuleCommand::Next, 0});
    }
    savePlaybackRecord(true);
}

void TrainBoardApp::previous()
{
    if (mode_ == PlayMode::Video) {
        videoPlayer.Control({ModuleCommand::Previous, 0});
    } else if (mode_ == PlayMode::Image) {
        imageSlider.Control({ModuleCommand::Previous, 0});
    } else {
        musicAlarmModule.Control({ModuleCommand::Previous, 0});
    }
    savePlaybackRecord(true);
}

void TrainBoardApp::togglePause()
{
    paused_ = !paused_;
    if (mode_ == PlayMode::Video) {
        videoPlayer.Set(ModuleParam::Paused, paused_ ? 1 : 0);
    } else if (mode_ == PlayMode::Image) {
        imageSlider.Set(ModuleParam::Paused, paused_ ? 1 : 0);
    } else {
        musicAlarmModule.Set(ModuleParam::Paused, paused_ ? 1 : 0);
    }
    Hub75Display::showStatusIcon(paused_ ? StatusIcon::Pause : StatusIcon::Play);
    Serial.printf("[PLAYBACK] %s\r\n", paused_ ? "pause" : "play");
    savePlaybackRecord(true);
}

void TrainBoardApp::toggleAudio()
{
    audioPlayer.Control({ModuleCommand::ToggleOutput, 0});
    Hub75Display::showStatusIcon(audioPlayer.outputEnabled() ? StatusIcon::AudioOn : StatusIcon::AudioOff);
    savePlaybackRecord(true);
}

void TrainBoardApp::toggleSlideshow()
{
    imageSlider.Control({ModuleCommand::ToggleSlideshow, 0});
    savePlaybackRecord(true);
}

void TrainBoardApp::brightnessDown()
{
    if (mode_ == PlayMode::MusicAlarm) {
        musicAlarmModule.previousTimezone();
        Hub75Display::showTimezoneOffset(musicAlarmModule.timezoneOffsetHours());
        return;
    }
    const uint8_t before = Hub75Display::brightness();
    Hub75Display::adjustBrightness(-static_cast<int16_t>(kBrightnessStep));
    if (Hub75Display::brightness() != before) {
        Hub75Display::showStatusIcon(StatusIcon::BrightnessDown);
    }
}

void TrainBoardApp::brightnessUp()
{
    if (mode_ == PlayMode::MusicAlarm) {
        musicAlarmModule.nextTimezone();
        Hub75Display::showTimezoneOffset(musicAlarmModule.timezoneOffsetHours());
        return;
    }
    const uint8_t before = Hub75Display::brightness();
    Hub75Display::adjustBrightness(kBrightnessStep);
    if (Hub75Display::brightness() != before) {
        Hub75Display::showStatusIcon(StatusIcon::BrightnessUp);
    }
}

}  // namespace TrainBoardAppInternal

void trainboardSetup()
{
    TrainBoardAppInternal::trainBoardApp.Setup();
}

void trainboardLoop()
{
    TrainBoardAppInternal::trainBoardApp.Loop();
}
