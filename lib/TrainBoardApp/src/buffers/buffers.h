#pragma once

#include <Arduino.h>
#include "config.h"

namespace TrainBoardAppInternal {

class PSBuffer {
public:
    bool setup();
    void drawFrame();

    uint16_t* frame() { return frameBuffer_; }
    uint16_t* transition() { return transitionBuffer_; }
    uint8_t* jpeg() { return jpegBuffer_; }
    uint8_t* mediaScratch() { return mediaReadScratch_; }
    uint16_t* imagePreload() { return imagePreloadBuffer_; }
    uint16_t* imageDecodeTarget() { return imageDecodeTarget_; }
    void setImageDecodeTarget(uint16_t* target) { imageDecodeTarget_ = target; }

    bool mediaRingReady() const { return mediaRing_.data != nullptr; }
    void mediaRingReset();
    size_t mediaRingUsed() const;
    size_t mediaRingFree() const;
    size_t mediaRingWrite(const uint8_t* data, size_t length);
    size_t mediaRingRead(uint8_t* data, size_t length);
    size_t mediaRingPeek(uint8_t* data, size_t length) const;

    bool audioRingSetup(size_t capacity);
    void audioRingReset();
    size_t audioRingUsed() const;
    size_t audioRingFree() const;
    size_t audioRingWrite(const uint8_t* data, size_t length);
    size_t audioRingRead(uint8_t* data, size_t length);

private:
    struct Ring {
        uint8_t* data = nullptr;
        size_t capacity = 0;
        size_t read = 0;
        size_t write = 0;
        size_t used = 0;
        mutable portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
    };

    static bool setupRing(Ring& ring, size_t capacity, bool preferPsram);
    static void resetRing(Ring& ring);
    static size_t ringUsed(const Ring& ring);
    static size_t ringFree(const Ring& ring);
    static size_t ringWrite(Ring& ring, const uint8_t* data, size_t length);
    static size_t ringRead(Ring& ring, uint8_t* data, size_t length);
    static size_t ringPeek(const Ring& ring, uint8_t* data, size_t length);

    uint16_t* frameBuffer_ = nullptr;
    uint16_t* transitionBuffer_ = nullptr;
    uint8_t* jpegBuffer_ = nullptr;
    uint8_t* mediaReadScratch_ = nullptr;
    uint16_t* imagePreloadBuffer_ = nullptr;
    uint16_t* imageDecodeTarget_ = nullptr;
    Ring mediaRing_;
    Ring audioRing_;
};

extern PSBuffer psBuffer;

}  // namespace TrainBoardAppInternal
