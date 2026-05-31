#pragma once

#include <Arduino.h>
#include "config.h"

namespace TrainBoardAppInternal {

extern uint16_t* frameBuffer;
extern uint16_t* transitionBuffer;
extern uint8_t* jpegBuffer;
extern uint8_t* mediaRing;
extern uint8_t* mediaReadScratch;
extern uint16_t* imagePreloadBuffer;
extern uint16_t* imageDecodeTarget;
extern size_t mediaRingRead;
extern size_t mediaRingWrite;
extern size_t mediaRingUsed;
extern portMUX_TYPE mediaRingMux;

void buffersSetup();
void drawFrameBuffer();
void mediaRingReset();
size_t mediaRingUsedBytes();
size_t mediaRingFreeBytes();
size_t mediaRingWriteBytes(const uint8_t* data, size_t length);
size_t mediaRingReadBytes(uint8_t* data, size_t length);
size_t mediaRingPeekBytes(uint8_t* data, size_t length);

}  // namespace TrainBoardAppInternal
