#pragma once

#include <Arduino.h>

#include "../app.h"

namespace TrainBoardAppInternal {

extern size_t imageIndex;
extern bool imageSlideshowEnabled;
extern SemaphoreHandle_t imageCodecMutex;
extern bool imagePreloadReady;
extern size_t imagePreloadIndex;

void imagePlaybackResourcesSetup();
void imagePreloadRun();
bool imagePlaybackSetup(size_t index, int8_t transitionDirection = 0);
void imagePlaybackStop();
void imagePlaybackRun();
bool showImage(size_t index, int8_t transitionDirection = 0);
bool decodePngImage(const char* path, uint16_t* target);
bool decodeJpegImage(const char* path, uint16_t* target);
bool loadImageToBuffer(size_t index, uint16_t* target);
void drawVerticalTransition(const uint16_t* fromFrame, const uint16_t* toFrame, int8_t direction);
void updateImage();
void toggleImageSlideshow();

}  // namespace TrainBoardAppInternal
