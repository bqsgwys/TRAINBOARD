#include "../buffers/buffers.h"
#include "../common/media_config.h"
#include "../image/config.h"
#include "codec.h"

namespace TrainBoardAppInternal {

PNG pngDecoder;
JPEGDEC jpegDecoder;
File imageDecodeFile;

void* pngOpen(const char* filename, int32_t* size)
{
    imageDecodeFile = SD_MMC.open(filename, FILE_READ);
    if (!imageDecodeFile) {
        *size = 0;
        return nullptr;
    }

    *size = static_cast<int32_t>(imageDecodeFile.size());
    return &imageDecodeFile;
}

void pngClose(void*)
{
    if (imageDecodeFile) {
        imageDecodeFile.close();
    }
}

int32_t pngRead(PNGFILE*, uint8_t* buffer, int32_t length)
{
    if (!imageDecodeFile) {
        return 0;
    }
    return imageDecodeFile.read(buffer, length);
}

int32_t pngSeek(PNGFILE*, int32_t position)
{
    if (!imageDecodeFile) {
        return 0;
    }
    return imageDecodeFile.seek(position);
}

int pngDraw(PNGDRAW* draw)
{
    if (draw->y < 0 || draw->y >= kMatrixHeight) {
        return 1;
    }

    uint16_t* target = imageDecodeTarget ? imageDecodeTarget : frameBuffer;
    uint16_t* row = target + draw->y * kMatrixWidth;
    pngDecoder.getLineAsRGB565(draw, row, PNG_RGB565_LITTLE_ENDIAN, 0x00000000);
    return 1;
}

void* jpegOpen(const char* filename, int32_t* size)
{
    imageDecodeFile = SD_MMC.open(filename, FILE_READ);
    if (!imageDecodeFile) {
        *size = 0;
        return nullptr;
    }

    *size = static_cast<int32_t>(imageDecodeFile.size());
    return &imageDecodeFile;
}

void jpegClose(void*)
{
    if (imageDecodeFile) {
        imageDecodeFile.close();
    }
}

int32_t jpegRead(JPEGFILE*, uint8_t* buffer, int32_t length)
{
    if (!imageDecodeFile) {
        return 0;
    }
    return imageDecodeFile.read(buffer, length);
}

int32_t jpegSeek(JPEGFILE*, int32_t position)
{
    if (!imageDecodeFile) {
        return 0;
    }
    return imageDecodeFile.seek(position);
}

inline uint16_t jpegPixelToPanel565(uint32_t pixel)
{
    const uint8_t r = pixel & 0xff;
    const uint8_t b = (pixel >> 8) & 0xff;
    const uint8_t g = (pixel >> 16) & 0xff;
    return static_cast<uint16_t>(((r & 0xf8) << 8) |
                                 ((g & 0xfc) << 3) |
                                 (b >> 3));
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

int jpegDraw(JPEGDRAW* draw)
{
    if (draw->y >= kMatrixHeight || draw->x >= kMatrixWidth) {
        return 1;
    }

    const int copyWidth = min(draw->iWidthUsed, static_cast<int>(kMatrixWidth) - draw->x);
    const int copyHeight = min(draw->iHeight, static_cast<int>(kMatrixHeight) - draw->y);
    uint16_t* target = imageDecodeTarget ? imageDecodeTarget : frameBuffer;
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
