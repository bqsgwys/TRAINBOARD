#pragma once

#include <Arduino.h>
#include <SD_MMC.h>
#include <driver/i2s.h>
#include <minimp3.h>

#include "config.h"

namespace TrainBoardAppInternal {

struct WavInfo {
    uint16_t channels = 0;
    uint32_t sampleRate = 0;
    uint16_t bitsPerSample = 0;
    uint32_t dataOffset = 0;
    uint32_t dataSize = 0;
    uint32_t remaining = 0;
};

extern uint8_t audioReadBuffer[kAudioReadBytes];
extern uint8_t sdReadBuffer[kSdReadBytes];
extern int16_t monoExpandBuffer[kAudioReadBytes];
extern mp3d_sample_t mp3PcmBuffer[MINIMP3_MAX_SAMPLES_PER_FRAME];
extern mp3dec_t mp3ProbeDecoder;
extern mp3dec_t mp3StreamDecoder;
extern mp3dec_frame_info_t mp3FrameInfo;
extern uint8_t* audioRing;
extern uint8_t* mp3InputBuffer;
extern size_t ringRead;
extern size_t ringWrite;
extern size_t ringUsed;
extern portMUX_TYPE ringMux;
extern WavInfo wav;
extern uint16_t audioChannels;
extern uint32_t audioSampleRate;
extern bool audioReady;
extern volatile bool audioOutputEnabled;
extern bool i2sInstalled;
extern TaskHandle_t audioTaskHandle;
extern TaskHandle_t sdTaskHandle;
extern TaskHandle_t logTaskHandle;
extern volatile uint32_t audioUnderflows;
extern volatile uint32_t sdReadRetries;
extern volatile uint32_t sdBytesTotal;
extern volatile uint32_t audioBytesTotal;
extern volatile uint32_t beepSamplesRemaining;
extern volatile uint32_t beepHalfPeriodSamples;
extern volatile uint32_t beepEvents;

void startBeep(uint16_t frequencyHz);
void fillBeep(uint8_t* buffer, size_t bytes);
void toggleAudioOutput();
void audioSetup(bool sdReady);
void audioStartTasks(bool audioPrepared);
void audioRunStats();
void logTask(void*);
bool initAudio(uint32_t sampleRate);
bool prepareWavBuffer();
bool allocateAudioRing();
bool prepareMp3Buffer();
void sdReadTask(void*);
void mp3DecodeTask(void*);
void audioTask(void*);
size_t ringUsedBytes();
size_t ringReadBytes(uint8_t* data, size_t length);

}  // namespace TrainBoardAppInternal
