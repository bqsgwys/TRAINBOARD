#pragma once

#include <Arduino.h>

namespace TrainBoardAppInternal {

enum class PlayMode { Video, Image };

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

private:
    void activateInitialMode();
    void activateMode(PlayMode mode);

    PlayMode mode_ = PlayMode::Video;
    bool paused_ = false;
};

extern TrainBoardApp trainBoardApp;

}  // namespace TrainBoardAppInternal

void trainboardSetup();
void trainboardLoop();
