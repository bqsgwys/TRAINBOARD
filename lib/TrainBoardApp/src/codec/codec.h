#pragma once

#include <Arduino.h>
#include <SD_MMC.h>
#include <PNGdec.h>
#undef INTELSHORT
#undef INTELLONG
#undef MOTOSHORT
#undef MOTOLONG
#include <JPEGDEC.h>

namespace TrainBoardAppInternal {

extern PNG pngDecoder;
extern JPEGDEC jpegDecoder;
extern File imageDecodeFile;

void* pngOpen(const char* filename, int32_t* size);
void pngClose(void*);
int32_t pngRead(PNGFILE*, uint8_t* buffer, int32_t length);
int32_t pngSeek(PNGFILE*, int32_t position);
int pngDraw(PNGDRAW* draw);
void* jpegOpen(const char* filename, int32_t* size);
void jpegClose(void*);
int32_t jpegRead(JPEGFILE*, uint8_t* buffer, int32_t length);
int32_t jpegSeek(JPEGFILE*, int32_t position);
int jpegDraw(JPEGDRAW* draw);

}  // namespace TrainBoardAppInternal
