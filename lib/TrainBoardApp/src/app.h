#pragma once

#include <Arduino.h>

#include "state/playback_state.h"

namespace TrainBoardAppInternal {

enum class PlayMode { Video, Image, MusicAlarm };

class TrainBoardApp {
public:
    void Setup();
    void Loop();
    void switchMode();
    void next();
    void previous();
    void togglePause();
    void toggleAudio();
    void toggleSlideshow();
    void brightnessDown();
    void brightnessUp();
    void requestPlaybackSave(bool immediate);

private:
    static void stateTaskEntry(void* context);
    void activateInitialMode();
    void activateMode(PlayMode mode);
    void restorePlaybackRecord();
    void savePlaybackRecord(bool immediate);
    PlaybackRecord makePlaybackRecord() const;
    void stateTask();

    PlayMode mode_ = PlayMode::Video;
    bool paused_ = false;
    PlaybackRecord playbackRecord_;
    TaskHandle_t stateTaskHandle_ = nullptr;
    volatile bool running_ = false;
};

extern TrainBoardApp trainBoardApp;

}  // namespace TrainBoardAppInternal

void trainboardSetup();
void trainboardLoop();
