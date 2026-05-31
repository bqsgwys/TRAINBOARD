#include "../buffers/buffers.h"
#include "../common/media_config.h"
#include "../image/config.h"
#include "../log/log.h"
#include "codec.h"

namespace TrainBoardAppInternal {

namespace {
PNG gPngDecoder;
JPEGDEC gJpegDecoder;
File gDecodeFile;
SemaphoreHandle_t gCodecMutex = nullptr;
}

bool Codec::setup()
{
    if (!gCodecMutex) {
        gCodecMutex = xSemaphoreCreateMutex();
    }
    return gCodecMutex != nullptr;
}

SemaphoreHandle_t Codec::mutex()
{
    return gCodecMutex;
}

bool Codec::decodePngFile(const char* path, uint16_t* target)
{
    if (!target || xSemaphoreTake(gCodecMutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return false;
    }

    memset(target, 0, kFrameBytes);
    psBuffer.setImageDecodeTarget(target);
    const int openResult = gPngDecoder.open(path, pngOpen, pngClose, pngRead, pngSeek, pngDraw);
    if (openResult != PNG_SUCCESS) {
        Serial.printf("[IMAGE] png open failed: %s err=%d\r\n", path, openResult);
        gPngDecoder.close();
        psBuffer.setImageDecodeTarget(nullptr);
        xSemaphoreGive(gCodecMutex);
        return false;
    }

    if (gPngDecoder.getWidth() != kMatrixWidth || gPngDecoder.getHeight() != kMatrixHeight) {
        Serial.printf("[IMAGE] png size mismatch: %s %dx%d need %ux%u\r\n",
                      path,
                      gPngDecoder.getWidth(),
                      gPngDecoder.getHeight(),
                      kMatrixWidth,
                      kMatrixHeight);
        gPngDecoder.close();
        psBuffer.setImageDecodeTarget(nullptr);
        xSemaphoreGive(gCodecMutex);
        return false;
    }

    const int decodeResult = gPngDecoder.decode(nullptr, PNG_FAST_PALETTE);
    gPngDecoder.close();
    psBuffer.setImageDecodeTarget(nullptr);
    xSemaphoreGive(gCodecMutex);
    if (decodeResult != PNG_SUCCESS) {
        Serial.printf("[IMAGE] png decode failed: %s err=%d\r\n", path, decodeResult);
        return false;
    }
    return true;
}

bool Codec::decodeJpegFile(const char* path, uint16_t* target)
{
    if (!target || xSemaphoreTake(gCodecMutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return false;
    }

    psBuffer.setImageDecodeTarget(target);
    const int openResult = gJpegDecoder.open(path, jpegOpen, jpegClose, jpegRead, jpegSeek, jpegDraw);
    if (!openResult) {
        Serial.printf("[IMAGE] jpg decoder open failed: %s err=%d\r\n", path, gJpegDecoder.getLastError());
        psBuffer.setImageDecodeTarget(nullptr);
        xSemaphoreGive(gCodecMutex);
        return false;
    }

    if (gJpegDecoder.getWidth() != kMatrixWidth || gJpegDecoder.getHeight() != kMatrixHeight) {
        Serial.printf("[IMAGE] jpg size mismatch: %s %dx%d need %ux%u\r\n",
                      path,
                      gJpegDecoder.getWidth(),
                      gJpegDecoder.getHeight(),
                      kMatrixWidth,
                      kMatrixHeight);
        gJpegDecoder.close();
        psBuffer.setImageDecodeTarget(nullptr);
        xSemaphoreGive(gCodecMutex);
        return false;
    }

    gJpegDecoder.setPixelType(kJpegDirectRgb565 ? RGB565_LITTLE_ENDIAN : RGB8888);
    const int decodeResult = gJpegDecoder.decode(0, 0, 0);
    gJpegDecoder.close();
    psBuffer.setImageDecodeTarget(nullptr);
    xSemaphoreGive(gCodecMutex);
    if (!decodeResult) {
        Serial.printf("[IMAGE] jpg decode failed: %s err=%d\r\n", path, gJpegDecoder.getLastError());
        return false;
    }
    return true;
}

bool Codec::decodeJpegMemory(const uint8_t* data, size_t length, uint16_t* target)
{
    if (!target || xSemaphoreTake(gCodecMutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return false;
    }

    psBuffer.setImageDecodeTarget(target);
    const int openResult = gJpegDecoder.openRAM(const_cast<uint8_t*>(data), static_cast<int>(length), jpegDraw);
    if (!openResult) {
        Serial.printf("[MJPG] jpg open failed err=%d len=%u\r\n",
                      gJpegDecoder.getLastError(),
                      static_cast<unsigned>(length));
        psBuffer.setImageDecodeTarget(nullptr);
        xSemaphoreGive(gCodecMutex);
        return false;
    }

    if (gJpegDecoder.getWidth() != kMatrixWidth || gJpegDecoder.getHeight() != kMatrixHeight) {
        Serial.printf("[MJPG] jpg size mismatch: %dx%d need %ux%u\r\n",
                      gJpegDecoder.getWidth(),
                      gJpegDecoder.getHeight(),
                      kMatrixWidth,
                      kMatrixHeight);
        gJpegDecoder.close();
        psBuffer.setImageDecodeTarget(nullptr);
        xSemaphoreGive(gCodecMutex);
        return false;
    }

    gJpegDecoder.setPixelType(kJpegDirectRgb565 ? RGB565_LITTLE_ENDIAN : RGB8888);
    const int decodeResult = gJpegDecoder.decode(0, 0, 0);
    gJpegDecoder.close();
    psBuffer.setImageDecodeTarget(nullptr);
    xSemaphoreGive(gCodecMutex);
    if (!decodeResult) {
        Serial.printf("[MJPG] jpg decode failed err=%d\r\n", gJpegDecoder.getLastError());
        return false;
    }
    return true;
}

void* Codec::pngOpen(const char* filename, int32_t* size)
{
    gDecodeFile = SD_MMC.open(filename, FILE_READ);
    if (!gDecodeFile) {
        *size = 0;
        return nullptr;
    }
    *size = static_cast<int32_t>(gDecodeFile.size());
    return &gDecodeFile;
}

void Codec::pngClose(void*) { if (gDecodeFile) gDecodeFile.close(); }
int32_t Codec::pngRead(PNGFILE*, uint8_t* buffer, int32_t length) { return gDecodeFile ? gDecodeFile.read(buffer, length) : 0; }
int32_t Codec::pngSeek(PNGFILE*, int32_t position) { return gDecodeFile ? gDecodeFile.seek(position) : 0; }

int Codec::pngDraw(PNGDRAW* draw)
{
    if (draw->y < 0 || draw->y >= kMatrixHeight) {
        return 1;
    }
    uint16_t* target = psBuffer.imageDecodeTarget() ? psBuffer.imageDecodeTarget() : psBuffer.frame();
    uint16_t* row = target + draw->y * kMatrixWidth;
    gPngDecoder.getLineAsRGB565(draw, row, PNG_RGB565_LITTLE_ENDIAN, 0x00000000);
    return 1;
}

void* Codec::jpegOpen(const char* filename, int32_t* size)
{
    gDecodeFile = SD_MMC.open(filename, FILE_READ);
    if (!gDecodeFile) {
        *size = 0;
        return nullptr;
    }
    *size = static_cast<int32_t>(gDecodeFile.size());
    return &gDecodeFile;
}

void Codec::jpegClose(void*) { if (gDecodeFile) gDecodeFile.close(); }
int32_t Codec::jpegRead(JPEGFILE*, uint8_t* buffer, int32_t length) { return gDecodeFile ? gDecodeFile.read(buffer, length) : 0; }
int32_t Codec::jpegSeek(JPEGFILE*, int32_t position) { return gDecodeFile ? gDecodeFile.seek(position) : 0; }

inline uint16_t jpegPixelToPanel565(uint32_t pixel)
{
    const uint8_t r = pixel & 0xff;
    const uint8_t b = (pixel >> 8) & 0xff;
    const uint8_t g = (pixel >> 16) & 0xff;
    return static_cast<uint16_t>(((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3));
}

inline uint16_t swapGreenBlue565(uint16_t color)
{
    const uint16_t r = color & 0xf800;
    const uint16_t g = (color >> 5) & 0x003f;
    const uint16_t b = color & 0x001f;
    const uint16_t newG = static_cast<uint16_t>((b << 1) | (b >> 4));
    const uint16_t newB = static_cast<uint16_t>(g >> 1);
    return static_cast<uint16_t>(r | (newG << 5) | newB);
}

int Codec::jpegDraw(JPEGDRAW* draw)
{
    if (draw->y >= kMatrixHeight || draw->x >= kMatrixWidth) {
        return 1;
    }

    const int copyWidth = min(draw->iWidthUsed, static_cast<int>(kMatrixWidth) - draw->x);
    const int copyHeight = min(draw->iHeight, static_cast<int>(kMatrixHeight) - draw->y);
    uint16_t* target = psBuffer.imageDecodeTarget() ? psBuffer.imageDecodeTarget() : psBuffer.frame();
    for (int row = 0; row < copyHeight; ++row) {
        uint16_t* dst = target + (draw->y + row) * kMatrixWidth + draw->x;
        if (draw->iBpp == 32) {
            const uint32_t* src = reinterpret_cast<const uint32_t*>(draw->pPixels) + row * draw->iWidth;
            for (int col = 0; col < copyWidth; ++col) {
                dst[col] = jpegPixelToPanel565(src[col]);
            }
        } else {
            const uint16_t* src = draw->pPixels + row * draw->iWidth;
            if (kJpegSwapGreenBlue) {
                for (int col = 0; col < copyWidth; ++col) {
                    dst[col] = swapGreenBlue565(src[col]);
                }
            } else {
                memcpy(dst, src, copyWidth * sizeof(uint16_t));
            }
        }
    }
    return 1;
}

}  // namespace TrainBoardAppInternal
