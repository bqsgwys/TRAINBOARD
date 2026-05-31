#pragma once

#include <Arduino.h>
#include <SD_MMC.h>

#include "../app.h"

namespace TrainBoardAppInternal {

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

extern size_t videoIndex;
extern File videoFile;
extern TbvHeader currentVideo;
extern MjpgHeader currentMjpg;
extern VideoFormat currentVideoFormat;
extern uint32_t currentVideoFrame;
extern SemaphoreHandle_t videoFileMutex;
extern volatile bool mediaReadActive;
extern volatile bool mediaReadEof;

void videoPlaybackResourcesSetup();
void videoReadRun();
bool videoPlaybackSetup(size_t index);
void videoPlaybackStop();
void videoPlaybackRun();
bool openVideo(size_t index);
void closeVideo();
void updateVideo();
bool decodeJpegBuffer(const uint8_t* data, size_t length);
bool readTbvHeader(File& file, TbvHeader& header);
bool readMjpgHeader(File& file, MjpgHeader& header);

}  // namespace TrainBoardAppInternal
