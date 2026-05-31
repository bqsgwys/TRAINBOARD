#pragma once

#include <Arduino.h>
#include <SD_MMC.h>
#include <PNGdec.h>
#undef INTELSHORT
#undef INTELLONG
#undef MOTOSHORT
#undef MOTOLONG
#include <JPEGDEC.h>

#include "config.h"

namespace TrainBoardAppInternal {

enum class PlayMode { Video, Image };
enum class VideoFormat { None, Tbv, Mjpg };

struct TbvHeader {
    uint16_t width = 0;
    uint16_t height = 0;
    uint16_t fps = 0;
    uint16_t format = 0;
    uint32_t frameCount = 0;
};

struct MjpgHeader {
    uint16_t width = 0;
    uint16_t height = 0;
    uint16_t fps = 0;
    uint16_t format = 0;
    uint32_t frameCount = 0;
};

extern PNG pngDecoder;
extern JPEGDEC jpegDecoder;
extern File imageDecodeFile;
extern uint16_t* frameBuffer;
extern uint16_t* transitionBuffer;
extern uint8_t* jpegBuffer;
extern char videoFiles[kMaxMediaFiles][kMaxPathLength];
extern char imageFiles[kMaxMediaFiles][kMaxPathLength];
extern size_t videoFileCount;
extern size_t imageFileCount;
extern size_t videoIndex;
extern size_t imageIndex;
extern PlayMode playMode;
extern bool playbackPaused;
extern bool imageSlideshowEnabled;
extern File videoFile;
extern TbvHeader currentVideo;
extern MjpgHeader currentMjpg;
extern VideoFormat currentVideoFormat;
extern uint32_t currentVideoFrame;
extern uint32_t lastMediaFrameAt;
extern TaskHandle_t mediaTaskHandle;

void mediaSetup(bool sdReady);
void mediaStartTask();
void mediaTask(void*);
void mediaRun();
void scanMediaDir(const char* dirPath, char files[][kMaxPathLength], size_t& count, bool videos);
bool openVideo(size_t index);
bool showImage(size_t index, int8_t transitionDirection = 0);
void closeVideo();
void switchMode();
void nextItem();
void prevItem();
void togglePause();
void toggleImageSlideshow();
void updateVideo();
void updateImage();
void drawFrameBuffer();
bool decodeJpegBuffer(const uint8_t* data, size_t length);

}  // namespace TrainBoardAppInternal
