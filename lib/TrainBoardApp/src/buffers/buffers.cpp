#include "../display/display.h"
#include "../log/log.h"
#include "buffers.h"

namespace TrainBoardAppInternal {

uint16_t* frameBuffer = nullptr;
uint16_t* transitionBuffer = nullptr;
uint8_t* jpegBuffer = nullptr;
uint8_t* mediaRing = nullptr;
uint8_t* mediaReadScratch = nullptr;
uint16_t* imagePreloadBuffer = nullptr;
uint16_t* imageDecodeTarget = nullptr;
size_t mediaRingRead = 0;
size_t mediaRingWrite = 0;
size_t mediaRingUsed = 0;
portMUX_TYPE mediaRingMux = portMUX_INITIALIZER_UNLOCKED;

void buffersSetup()
{
    frameBuffer = static_cast<uint16_t*>(malloc(kFrameBytes));
    if (!frameBuffer && psramFound()) {
        frameBuffer = static_cast<uint16_t*>(ps_malloc(kFrameBytes));
    }
    if (!frameBuffer) {
        Serial.printf("[BUFFER] frame buffer alloc failed: %u bytes\r\n",
                      static_cast<unsigned>(kFrameBytes));
        while (true) {
            delay(1000);
        }
    }

    transitionBuffer = static_cast<uint16_t*>(malloc(kFrameBytes));
    if (!transitionBuffer && psramFound()) {
        transitionBuffer = static_cast<uint16_t*>(ps_malloc(kFrameBytes));
    }
    if (!transitionBuffer) {
        Serial.printf("[BUFFER] transition buffer alloc failed: %u bytes\r\n",
                      static_cast<unsigned>(kFrameBytes));
    }

    jpegBuffer = static_cast<uint8_t*>(psramFound() ? ps_malloc(kJpegBufferBytes) : malloc(kJpegBufferBytes));
    if (!jpegBuffer) {
        Serial.printf("[BUFFER] jpeg buffer alloc failed: %u bytes\r\n",
                      static_cast<unsigned>(kJpegBufferBytes));
        while (true) {
            delay(1000);
        }
    }

    mediaRing = static_cast<uint8_t*>(psramFound() ? ps_malloc(kMediaRingBytes) : malloc(kMediaRingBytes));
    if (!mediaRing) {
        Serial.printf("[BUFFER] read ring alloc failed: %u bytes\r\n",
                      static_cast<unsigned>(kMediaRingBytes));
    } else {
        Serial.printf("[BUFFER] read ring=%u bytes\r\n", static_cast<unsigned>(kMediaRingBytes));
    }

    mediaReadScratch = static_cast<uint8_t*>(malloc(kMediaReadChunkBytes));
    if (!mediaReadScratch) {
        Serial.printf("[BUFFER] read scratch alloc failed: %u bytes\r\n",
                      static_cast<unsigned>(kMediaReadChunkBytes));
    }

    imagePreloadBuffer = static_cast<uint16_t*>(psramFound() ? ps_malloc(kFrameBytes) : malloc(kFrameBytes));
    if (!imagePreloadBuffer) {
        Serial.printf("[IMAGE] preload buffer alloc failed: %u bytes\r\n",
                      static_cast<unsigned>(kFrameBytes));
    }
}

void drawFrameBuffer()
{
    if (display && frameBuffer) {
        display->drawRGBBitmap(0, 0, frameBuffer, kMatrixWidth, kMatrixHeight);
    }
}

void mediaRingReset()
{
    portENTER_CRITICAL(&mediaRingMux);
    mediaRingRead = 0;
    mediaRingWrite = 0;
    mediaRingUsed = 0;
    portEXIT_CRITICAL(&mediaRingMux);
}

size_t mediaRingUsedBytes()
{
    size_t used = 0;
    portENTER_CRITICAL(&mediaRingMux);
    used = mediaRingUsed;
    portEXIT_CRITICAL(&mediaRingMux);
    return used;
}

size_t mediaRingFreeBytes()
{
    size_t freeBytes = 0;
    portENTER_CRITICAL(&mediaRingMux);
    freeBytes = mediaRing ? kMediaRingBytes - mediaRingUsed : 0;
    portEXIT_CRITICAL(&mediaRingMux);
    return freeBytes;
}

size_t mediaRingWriteBytes(const uint8_t* data, size_t length)
{
    if (!mediaRing) {
        return 0;
    }

    portENTER_CRITICAL(&mediaRingMux);
    const size_t writable = min(length, kMediaRingBytes - mediaRingUsed);
    const size_t first = min(writable, kMediaRingBytes - mediaRingWrite);
    memcpy(mediaRing + mediaRingWrite, data, first);
    if (writable > first) {
        memcpy(mediaRing, data + first, writable - first);
    }
    mediaRingWrite = (mediaRingWrite + writable) % kMediaRingBytes;
    mediaRingUsed += writable;
    portEXIT_CRITICAL(&mediaRingMux);
    return writable;
}

size_t mediaRingReadBytes(uint8_t* data, size_t length)
{
    if (!mediaRing) {
        return 0;
    }

    portENTER_CRITICAL(&mediaRingMux);
    const size_t readable = min(length, mediaRingUsed);
    const size_t first = min(readable, kMediaRingBytes - mediaRingRead);
    memcpy(data, mediaRing + mediaRingRead, first);
    if (readable > first) {
        memcpy(data + first, mediaRing, readable - first);
    }
    mediaRingRead = (mediaRingRead + readable) % kMediaRingBytes;
    mediaRingUsed -= readable;
    portEXIT_CRITICAL(&mediaRingMux);
    return readable;
}

size_t mediaRingPeekBytes(uint8_t* data, size_t length)
{
    if (!mediaRing) {
        return 0;
    }

    portENTER_CRITICAL(&mediaRingMux);
    const size_t readable = min(length, mediaRingUsed);
    const size_t first = min(readable, kMediaRingBytes - mediaRingRead);
    memcpy(data, mediaRing + mediaRingRead, first);
    if (readable > first) {
        memcpy(data + first, mediaRing, readable - first);
    }
    portEXIT_CRITICAL(&mediaRingMux);
    return readable;
}

}  // namespace TrainBoardAppInternal
