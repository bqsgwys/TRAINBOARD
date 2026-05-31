#include "../audio/audio.h"
#include "../buffers/buffers.h"
#include "../codec/codec.h"
#include "../common/utils.h"
#include "../display/display.h"
#include "../log/log.h"
#include "config.h"
#include "image.h"
#include "../video/video.h"

namespace TrainBoardAppInternal {

size_t imageIndex = 0;
bool imageSlideshowEnabled = false;
SemaphoreHandle_t imageCodecMutex = nullptr;
bool imagePreloadReady = false;
size_t imagePreloadIndex = 0;

void imagePlaybackResourcesSetup()
{
    imageCodecMutex = xSemaphoreCreateMutex();
}

void imagePreloadRun()
{
    if (playMode != PlayMode::Image || imageFileCount == 0 || !imagePreloadBuffer) {
        return;
    }

    const size_t nextImage = (imageIndex + 1) % imageFileCount;
    if (!imagePreloadReady || imagePreloadIndex != nextImage) {
        if (loadImageToBuffer(nextImage, imagePreloadBuffer)) {
            imagePreloadIndex = nextImage;
            imagePreloadReady = true;
        }
    }
}

void drawRowSpan(int16_t y, const uint16_t* rows, uint16_t rowCount)
{
    if (rowCount == 0) {
        return;
    }
    display->drawRGBBitmap(0, y, rows, kMatrixWidth, rowCount);
}

void drawVerticalTransition(const uint16_t* fromFrame, const uint16_t* toFrame, int8_t direction)
{
    if (!fromFrame || !toFrame || direction == 0) {
        drawFrameBuffer();
        return;
    }

    for (uint16_t offset = 0; offset <= kMatrixHeight; offset += kTransitionStepRows) {
        display->fillScreen(cBlack);
        if (direction > 0) {
            drawRowSpan(0,
                        fromFrame + offset * kMatrixWidth,
                        kMatrixHeight - offset);
            drawRowSpan(kMatrixHeight - offset,
                        toFrame,
                        offset);
        } else {
            drawRowSpan(offset,
                        fromFrame,
                        kMatrixHeight - offset);
            drawRowSpan(0,
                        toFrame + (kMatrixHeight - offset) * kMatrixWidth,
                        offset);
        }
        delay(kTransitionFrameMs);
    }
    drawFrameBuffer();
}

bool decodePngImage(const char* path, uint16_t* target)
{
    memset(target, 0, kFrameBytes);
    imageDecodeTarget = target;

    const int openResult = pngDecoder.open(path, pngOpen, pngClose, pngRead, pngSeek, pngDraw);
    if (openResult != PNG_SUCCESS) {
        Serial.printf("[IMAGE] png open failed: %s err=%d\r\n", path, openResult);
        pngDecoder.close();
        imageDecodeTarget = nullptr;
        return false;
    }

    if (pngDecoder.getWidth() != kMatrixWidth || pngDecoder.getHeight() != kMatrixHeight) {
        Serial.printf("[IMAGE] png size mismatch: %s %dx%d need %ux%u\r\n",
                      path,
                      pngDecoder.getWidth(),
                      pngDecoder.getHeight(),
                      kMatrixWidth,
                      kMatrixHeight);
        pngDecoder.close();
        imageDecodeTarget = nullptr;
        return false;
    }

    const int decodeResult = pngDecoder.decode(nullptr, PNG_FAST_PALETTE);
    pngDecoder.close();
    imageDecodeTarget = nullptr;
    if (decodeResult != PNG_SUCCESS) {
        Serial.printf("[IMAGE] png decode failed: %s err=%d\r\n", path, decodeResult);
        return false;
    }

    return true;
}

bool decodeJpegImage(const char* path, uint16_t* target)
{
    imageDecodeTarget = target;
    const int openResult = jpegDecoder.open(path, jpegOpen, jpegClose, jpegRead, jpegSeek, jpegDraw);
    if (!openResult) {
        Serial.printf("[IMAGE] jpg decoder open failed: %s err=%d\r\n",
                      path,
                      jpegDecoder.getLastError());
        imageDecodeTarget = nullptr;
        return false;
    }

    if (jpegDecoder.getWidth() != kMatrixWidth || jpegDecoder.getHeight() != kMatrixHeight) {
        Serial.printf("[IMAGE] jpg size mismatch: %s %dx%d need %ux%u\r\n",
                      path,
                      jpegDecoder.getWidth(),
                      jpegDecoder.getHeight(),
                      kMatrixWidth,
                      kMatrixHeight);
        jpegDecoder.close();
        imageDecodeTarget = nullptr;
        return false;
    }

    jpegDecoder.setPixelType(kJpegDirectRgb565 ? RGB565_LITTLE_ENDIAN : RGB8888);
    const int decodeResult = jpegDecoder.decode(0, 0, 0);
    jpegDecoder.close();
    imageDecodeTarget = nullptr;
    if (!decodeResult) {
        Serial.printf("[IMAGE] jpg decode failed: %s err=%d\r\n",
                      path,
                      jpegDecoder.getLastError());
        return false;
    }

    return true;
}

bool loadImageToBuffer(size_t index, uint16_t* target)
{
    if (!target || imageFileCount == 0) {
        return false;
    }

    const size_t normalized = index % imageFileCount;
    if (xSemaphoreTake(imageCodecMutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return false;
    }

    bool ok = false;
    if (endsWithIgnoreCase(imageFiles[normalized], ".png")) {
        ok = decodePngImage(imageFiles[normalized], target);
    } else if (endsWithIgnoreCase(imageFiles[normalized], ".jpg") ||
               endsWithIgnoreCase(imageFiles[normalized], ".jpeg")) {
        ok = decodeJpegImage(imageFiles[normalized], target);
    } else {
        File file = SD_MMC.open(imageFiles[normalized], FILE_READ);
        if (!file) {
            Serial.printf("[IMAGE] open failed: %s\r\n", imageFiles[normalized]);
        } else {
            if (endsWithIgnoreCase(imageFiles[normalized], ".tbv")) {
                TbvHeader header;
                if (!readTbvHeader(file, header)) {
                    Serial.printf("[IMAGE] bad tbv: %s\r\n", imageFiles[normalized]);
                    file.close();
                    xSemaphoreGive(imageCodecMutex);
                    return false;
                }
            }

            const int got = file.read(reinterpret_cast<uint8_t*>(target), kFrameBytes);
            file.close();
            if (got != static_cast<int>(kFrameBytes)) {
                Serial.printf("[IMAGE] short read: %s\r\n", imageFiles[normalized]);
            } else {
                ok = true;
            }
        }
    }

    xSemaphoreGive(imageCodecMutex);
    return ok;
}

void imagePlaybackStop()
{
    imagePreloadReady = false;
    imageDecodeTarget = nullptr;
    lastMediaFrameAt = 0;
}

bool imagePlaybackSetup(size_t index, int8_t transitionDirection)
{
    if (imageFileCount == 0) {
        display->clearScreen();
        return false;
    }

    const bool animate = transitionDirection != 0 && transitionBuffer != nullptr;
    if (animate) {
        memcpy(transitionBuffer, frameBuffer, kFrameBytes);
    }

    imageIndex = index % imageFileCount;
    if (imagePreloadReady && imagePreloadIndex == imageIndex && imagePreloadBuffer) {
        memcpy(frameBuffer, imagePreloadBuffer, kFrameBytes);
        imagePreloadReady = false;
    } else if (!loadImageToBuffer(imageIndex, frameBuffer)) {
        return false;
    }

    if (animate) {
        drawVerticalTransition(transitionBuffer, frameBuffer, transitionDirection);
    } else {
        drawFrameBuffer();
    }
    lastMediaFrameAt = millis();
    Serial.printf("[IMAGE] %s\r\n", imageFiles[imageIndex]);
    return true;
}

bool showImage(size_t index, int8_t transitionDirection)
{
    return imagePlaybackSetup(index, transitionDirection);
}

void imagePlaybackRun()
{
    if (imageFileCount == 0) {
        return;
    }

    const uint32_t now = millis();
    if (lastMediaFrameAt == 0) {
        imagePlaybackSetup(imageIndex);
    } else if (imageSlideshowEnabled && now - lastMediaFrameAt >= kImageHoldMs) {
        imagePlaybackSetup(imageIndex + 1, 1);
    }
}

void updateImage()
{
    if (playMode == PlayMode::Image && !playbackPaused) {
        imagePlaybackRun();
    }
}

void toggleImageSlideshow()
{
    imageSlideshowEnabled = !imageSlideshowEnabled;
    lastMediaFrameAt = millis();
    startBeep(imageSlideshowEnabled ? 1400 : 520);
    Serial.printf("[IMAGE] slideshow %s\r\n", imageSlideshowEnabled ? "ON" : "OFF");
}

}  // namespace TrainBoardAppInternal
