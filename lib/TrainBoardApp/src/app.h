#pragma once

#include <Arduino.h>

#include "common/media_config.h"

namespace TrainBoardAppInternal {

enum class PlayMode { Video, Image };

extern char videoFiles[kMaxMediaFiles][kMaxPathLength];
extern char imageFiles[kMaxMediaFiles][kMaxPathLength];
extern size_t videoFileCount;
extern size_t imageFileCount;
extern PlayMode playMode;
extern bool playbackPaused;
extern uint32_t lastMediaFrameAt;
extern TaskHandle_t playbackTaskHandle;
extern TaskHandle_t playbackReadTaskHandle;

void playbackSetup(bool sdReady);
void playbackStartTasks();
void playbackTask(void*);
void playbackReadTask(void*);
void playbackRun();
void scanMediaDir(const char* dirPath, char files[][kMaxPathLength], size_t& count, bool videos);
void switchMode();
void nextItem();
void prevItem();
void togglePause();

}  // namespace TrainBoardAppInternal

void trainboardSetup();
void trainboardLoop();
