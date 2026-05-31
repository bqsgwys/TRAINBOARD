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

class Codec {
public:
    static bool setup();
    static bool decodePngFile(const char* path, uint16_t* target);
    static bool decodeJpegFile(const char* path, uint16_t* target);
    static bool decodeJpegMemory(const uint8_t* data, size_t length, uint16_t* target);
    static SemaphoreHandle_t mutex();

private:
    static void* pngOpen(const char* filename, int32_t* size);
    static void pngClose(void*);
    static int32_t pngRead(PNGFILE*, uint8_t* buffer, int32_t length);
    static int32_t pngSeek(PNGFILE*, int32_t position);
    static int pngDraw(PNGDRAW* draw);
    static void* jpegOpen(const char* filename, int32_t* size);
    static void jpegClose(void*);
    static int32_t jpegRead(JPEGFILE*, uint8_t* buffer, int32_t length);
    static int32_t jpegSeek(JPEGFILE*, int32_t position);
    static int jpegDraw(JPEGDRAW* draw);
};

}  // namespace TrainBoardAppInternal
