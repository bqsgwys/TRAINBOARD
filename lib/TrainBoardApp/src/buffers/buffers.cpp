#include "../display/display.h"
#include "../log/log.h"
#include "buffers.h"

namespace TrainBoardAppInternal {

PSBuffer psBuffer;

bool PSBuffer::setup()
{
    frameBuffer_ = static_cast<uint16_t*>(malloc(kFrameBytes));
    if (!frameBuffer_ && psramFound()) {
        frameBuffer_ = static_cast<uint16_t*>(ps_malloc(kFrameBytes));
    }
    if (!frameBuffer_) {
        Serial.printf("[BUFFER] frame buffer alloc failed: %u bytes\r\n", static_cast<unsigned>(kFrameBytes));
        return false;
    }

    transitionBuffer_ = static_cast<uint16_t*>(malloc(kFrameBytes));
    if (!transitionBuffer_ && psramFound()) {
        transitionBuffer_ = static_cast<uint16_t*>(ps_malloc(kFrameBytes));
    }
    if (!transitionBuffer_) {
        Serial.printf("[BUFFER] transition buffer alloc failed: %u bytes\r\n", static_cast<unsigned>(kFrameBytes));
    }

    jpegBuffer_ = static_cast<uint8_t*>(psramFound() ? ps_malloc(kJpegBufferBytes) : malloc(kJpegBufferBytes));
    if (!jpegBuffer_) {
        Serial.printf("[BUFFER] jpeg buffer alloc failed: %u bytes\r\n", static_cast<unsigned>(kJpegBufferBytes));
        return false;
    }

    if (!setupRing(mediaRing_, kMediaRingBytes, true)) {
        Serial.printf("[BUFFER] media ring alloc failed: %u bytes\r\n", static_cast<unsigned>(kMediaRingBytes));
    } else {
        Serial.printf("[BUFFER] media ring=%u bytes\r\n", static_cast<unsigned>(kMediaRingBytes));
    }

    mediaReadScratch_ = static_cast<uint8_t*>(malloc(kMediaReadChunkBytes));
    if (!mediaReadScratch_) {
        Serial.printf("[BUFFER] read scratch alloc failed: %u bytes\r\n", static_cast<unsigned>(kMediaReadChunkBytes));
    }

    imagePreloadBuffer_ = static_cast<uint16_t*>(psramFound() ? ps_malloc(kFrameBytes) : malloc(kFrameBytes));
    if (!imagePreloadBuffer_) {
        Serial.printf("[IMAGE] preload buffer alloc failed: %u bytes\r\n", static_cast<unsigned>(kFrameBytes));
    }
    return true;
}

void PSBuffer::drawFrame()
{
    Hub75Display::drawFrame(frameBuffer_);
}

bool PSBuffer::setupRing(Ring& ring, size_t capacity, bool preferPsram)
{
    if (ring.data) {
        free(ring.data);
        ring.data = nullptr;
    }
    ring.capacity = capacity;
    ring.data = static_cast<uint8_t*>((preferPsram && psramFound()) ? ps_malloc(capacity) : malloc(capacity));
    if (!ring.data && preferPsram) {
        ring.data = static_cast<uint8_t*>(malloc(capacity));
    }
    resetRing(ring);
    return ring.data != nullptr;
}

void PSBuffer::resetRing(Ring& ring)
{
    portENTER_CRITICAL(&ring.mux);
    ring.read = 0;
    ring.write = 0;
    ring.used = 0;
    portEXIT_CRITICAL(&ring.mux);
}

size_t PSBuffer::ringUsed(const Ring& ring)
{
    size_t used = 0;
    portENTER_CRITICAL(&ring.mux);
    used = ring.used;
    portEXIT_CRITICAL(&ring.mux);
    return used;
}

size_t PSBuffer::ringFree(const Ring& ring)
{
    size_t freeBytes = 0;
    portENTER_CRITICAL(&ring.mux);
    freeBytes = ring.data ? ring.capacity - ring.used : 0;
    portEXIT_CRITICAL(&ring.mux);
    return freeBytes;
}

size_t PSBuffer::ringWrite(Ring& ring, const uint8_t* data, size_t length)
{
    if (!ring.data) {
        return 0;
    }
    portENTER_CRITICAL(&ring.mux);
    const size_t writable = min(length, ring.capacity - ring.used);
    const size_t first = min(writable, ring.capacity - ring.write);
    memcpy(ring.data + ring.write, data, first);
    if (writable > first) {
        memcpy(ring.data, data + first, writable - first);
    }
    ring.write = (ring.write + writable) % ring.capacity;
    ring.used += writable;
    portEXIT_CRITICAL(&ring.mux);
    return writable;
}

size_t PSBuffer::ringRead(Ring& ring, uint8_t* data, size_t length)
{
    if (!ring.data) {
        return 0;
    }
    portENTER_CRITICAL(&ring.mux);
    const size_t readable = min(length, ring.used);
    const size_t first = min(readable, ring.capacity - ring.read);
    memcpy(data, ring.data + ring.read, first);
    if (readable > first) {
        memcpy(data + first, ring.data, readable - first);
    }
    ring.read = (ring.read + readable) % ring.capacity;
    ring.used -= readable;
    portEXIT_CRITICAL(&ring.mux);
    return readable;
}

size_t PSBuffer::ringPeek(const Ring& ring, uint8_t* data, size_t length)
{
    if (!ring.data) {
        return 0;
    }
    portENTER_CRITICAL(&ring.mux);
    const size_t readable = min(length, ring.used);
    const size_t first = min(readable, ring.capacity - ring.read);
    memcpy(data, ring.data + ring.read, first);
    if (readable > first) {
        memcpy(data + first, ring.data, readable - first);
    }
    portEXIT_CRITICAL(&ring.mux);
    return readable;
}

void PSBuffer::mediaRingReset() { resetRing(mediaRing_); }
size_t PSBuffer::mediaRingUsed() const { return ringUsed(mediaRing_); }
size_t PSBuffer::mediaRingFree() const { return ringFree(mediaRing_); }
size_t PSBuffer::mediaRingWrite(const uint8_t* data, size_t length) { return ringWrite(mediaRing_, data, length); }
size_t PSBuffer::mediaRingRead(uint8_t* data, size_t length) { return ringRead(mediaRing_, data, length); }
size_t PSBuffer::mediaRingPeek(uint8_t* data, size_t length) const { return ringPeek(mediaRing_, data, length); }

bool PSBuffer::audioRingSetup(size_t capacity) { return setupRing(audioRing_, capacity, true); }
void PSBuffer::audioRingReset() { resetRing(audioRing_); }
size_t PSBuffer::audioRingUsed() const { return ringUsed(audioRing_); }
size_t PSBuffer::audioRingFree() const { return ringFree(audioRing_); }
size_t PSBuffer::audioRingWrite(const uint8_t* data, size_t length) { return ringWrite(audioRing_, data, length); }
size_t PSBuffer::audioRingRead(uint8_t* data, size_t length) { return ringRead(audioRing_, data, length); }

}  // namespace TrainBoardAppInternal
