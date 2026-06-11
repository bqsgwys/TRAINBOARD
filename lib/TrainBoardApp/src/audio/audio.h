#pragma once

#include <Arduino.h>
#include <SD_MMC.h>
#include <driver/i2s.h>
#include <minimp3.h>

#include "../common/media_config.h"
#include "../core/module.h"
#include "config.h"

namespace TrainBoardAppInternal {

struct WavInfo {
    uint16_t channels = 0;
    uint32_t sampleRate = 0;
    uint16_t bitsPerSample = 0;
    uint32_t dataOffset = 0;
    uint32_t dataSize = 0;
};

class AudioPlayer : public Module {
public:
    const char* name() const override { return "AudioPlayer"; }
    bool Setup(ModuleContext& context) override;
    bool Start() override;
    void Stop() override;
    bool Control(const ModuleControl& control) override;
    bool Set(ModuleParam param, int32_t value) override;
    bool Get(ModuleParam param, int32_t& value) const override;

    void beep(uint16_t frequencyHz);
    void runStats();
    bool ready() const { return ready_; }
    bool outputEnabled() const { return outputEnabled_; }
    uint32_t currentByteOffset() const { return audioByteOffset_; }
    void setResumeByteOffset(uint32_t offset) { resumeByteOffset_ = offset; }
    size_t bufferUsed() const;
    bool playMp3File(const char* path, bool loop);
    bool playMusic();
    bool nextMusic();
    bool previousMusic();
    void stopPlayback();
    bool playbackFinished() const { return playbackFinished_; }
    bool hasMusic() const { return musicCount_ > 0; }
    bool musicPlaying() const { return outputEnabled_ && tasksRunning_ && !playbackFinished_ && !playbackPaused_; }
    bool playbackPaused() const { return playbackPaused_; }
    void setPlaybackPaused(bool paused);
    bool copyCurrentMusicTitle(char* title, size_t titleSize) const;

private:
    static void audioTaskEntry(void* context);
    static void decodeTaskEntry(void* context);

    bool initI2S(uint32_t sampleRate);
    bool prepareWav();
    bool prepareMp3();
    bool prepareMp3Path(const char* path);
    bool allocateRing();
    bool allocateDecodeBuffers();
    bool startTasks();
    void stopTasks();
    void stopDecodeTask();
    void flushAudioBuffers();
    void scanMusic();
    bool startCurrentPlayback();
    bool advanceMusic(int8_t direction);
    bool parseWav(File& file, WavInfo& info);
    void audioTask();
    void wavTask();
    void mp3Task();
    void fillBeep(uint8_t* buffer, size_t bytes);

    uint8_t audioReadBuffer_[kAudioReadBytes] = {};
    int16_t monoExpandBuffer_[kAudioReadBytes] = {};
    uint8_t* sdReadBuffer_ = nullptr;
    mp3d_sample_t* mp3PcmBuffer_ = nullptr;
    mp3dec_t mp3StreamDecoder_ = {};
    mp3dec_frame_info_t mp3FrameInfo_ = {};
    uint8_t* mp3InputBuffer_ = nullptr;
    WavInfo wav_;
    uint16_t channels_ = 0;
    uint32_t sampleRate_ = 0;
    bool ready_ = false;
    bool prepared_ = false;
    volatile bool outputEnabled_ = false;
    volatile bool playbackPaused_ = false;
    bool i2sInstalled_ = false;
    TaskHandle_t audioTaskHandle_ = nullptr;
    TaskHandle_t decodeTaskHandle_ = nullptr;
    volatile bool running_ = false;
    volatile bool tasksRunning_ = false;
    volatile uint32_t underflows_ = 0;
    volatile uint32_t sdReadRetries_ = 0;
    volatile uint32_t sdBytesTotal_ = 0;
    volatile uint32_t audioBytesTotal_ = 0;
    volatile uint32_t audioByteOffset_ = 0;
    uint32_t resumeByteOffset_ = 0;
    char currentMp3Path_[kMaxPathLength] = {};
    char musicFiles_[kMaxMediaFiles][kMaxPathLength] = {};
    size_t musicCount_ = 0;
    size_t musicIndex_ = 0;
    volatile bool loopPlayback_ = true;
    volatile bool playbackFinished_ = false;
    volatile bool decodeFinished_ = false;
    volatile bool musicPlaylistMode_ = false;
    volatile uint32_t beepSamplesRemaining_ = 0;
    volatile uint32_t beepHalfPeriodSamples_ = 80;
    volatile uint32_t beepEvents_ = 0;
    uint32_t lastStatAt_ = 0;
    uint32_t lastSdBytes_ = 0;
    uint32_t lastAudioBytes_ = 0;
};

extern AudioPlayer audioPlayer;

}  // namespace TrainBoardAppInternal
