#include "app.h"
#include "audio/audio.h"
#include "buffers/buffers.h"
#include "buttons/buttons.h"
#include "clock/clock.h"
#include "codec/codec.h"
#include "core/module.h"
#include "display/display.h"
#include "image/image.h"
#include "log/log.h"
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
void onSlideshowToggle() { trainBoardApp.toggleSlideshow(); }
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
        onSlideshowToggle,
    });

    core.Register(audioPlayer);
    core.Register(videoPlayer);
    core.Register(imageSlider);
    core.Register(clockModule);
    core.Register(buttonModule);
    core.Register(loggerModule);

    core.Setup();
    activateInitialMode();
    core.Start();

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
    if (videoPlayer.hasFiles()) {
        activateMode(PlayMode::Video);
    } else if (imageSlider.hasFiles()) {
        activateMode(PlayMode::Image);
    } else {
        Hub75Display::clear();
        Serial.println("[PLAYBACK] no files in /videos or /images");
    }
}

void TrainBoardApp::activateMode(PlayMode mode)
{
    mode_ = mode;
    videoPlayer.Control({ModuleCommand::ToggleMode, mode == PlayMode::Video ? 1U : 0U});
    imageSlider.Control({ModuleCommand::ToggleMode, mode == PlayMode::Image ? 1U : 0U});
    Serial.printf("[MODE] %s\r\n", mode == PlayMode::Video ? "video" : "image");
}

void TrainBoardApp::switchMode()
{
    paused_ = false;
    audioPlayer.beep(1200);
    activateMode(mode_ == PlayMode::Video ? PlayMode::Image : PlayMode::Video);
}

void TrainBoardApp::next()
{
    if (mode_ == PlayMode::Video) {
        videoPlayer.Control({ModuleCommand::Next, 0});
    } else {
        imageSlider.Control({ModuleCommand::Next, 0});
    }
    audioPlayer.beep(880);
}

void TrainBoardApp::previous()
{
    if (mode_ == PlayMode::Video) {
        videoPlayer.Control({ModuleCommand::Previous, 0});
    } else {
        imageSlider.Control({ModuleCommand::Previous, 0});
    }
    audioPlayer.beep(440);
}

void TrainBoardApp::togglePause()
{
    paused_ = !paused_;
    videoPlayer.Set(ModuleParam::Paused, paused_ ? 1 : 0);
    imageSlider.Set(ModuleParam::Paused, paused_ ? 1 : 0);
    audioPlayer.beep(660);
    Serial.printf("[PLAYBACK] %s\r\n", paused_ ? "pause" : "play");
}

void TrainBoardApp::toggleAudio()
{
    audioPlayer.Control({ModuleCommand::ToggleOutput, 0});
}

void TrainBoardApp::toggleSlideshow()
{
    imageSlider.Control({ModuleCommand::ToggleSlideshow, 0});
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
