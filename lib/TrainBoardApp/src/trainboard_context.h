#pragma once

#include <Arduino.h>
#include <SD_MMC.h>
#include <driver/i2s.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include <PNGdec.h>
#undef INTELSHORT
#undef INTELLONG
#undef MOTOSHORT
#undef MOTOLONG
#include <JPEGDEC.h>

#include "../../../include/trainboard_pins.h"
#include <minimp3.h>

namespace TrainBoardAppInternal {

constexpr uint16_t kPanelWidth = 64;
constexpr uint16_t kPanelHeight = 32;
constexpr uint8_t kChainLength = 2;
constexpr uint16_t kMatrixWidth = kPanelWidth * kChainLength;
constexpr uint16_t kMatrixHeight = kPanelHeight;
constexpr uint8_t kBrightness = 80;
constexpr uint16_t kFrameMs = 20;
constexpr bool kRunSdBenchmarkOnBoot = false;

constexpr char kWavPath[] = "/example.wav";
constexpr char kMp3Path[] = "/example.mp3";
constexpr char kVideoDir[] = "/videos";
constexpr char kImageDir[] = "/images";
constexpr bool kUseMp3Audio = true;
constexpr i2s_port_t kAudioPort = I2S_NUM_1;
constexpr size_t kAudioReadBytes = 2048;
constexpr size_t kSdReadBytes = 64 * 1024;
constexpr size_t kMp3InputBytes = 32 * 1024;
constexpr size_t kAudioRingBytes = 1024 * 1024;
constexpr bool kSdOneBitMode = false;
constexpr uint32_t kSdFastFreqKhz = 20000;
constexpr uint32_t kSdSafeFreqKhz = 10000;
constexpr uint32_t kSdSlowFreqKhz = 400;
constexpr size_t kMaxMediaFiles = 32;
constexpr size_t kMaxPathLength = 64;
constexpr size_t kVideoHeaderBytes = 32;
constexpr size_t kMjpgHeaderBytes = 32;
constexpr size_t kFrameBytes = kMatrixWidth * kMatrixHeight * sizeof(uint16_t);
constexpr size_t kJpegBufferBytes = 96 * 1024;
constexpr uint32_t kImageHoldMs = 3000;
constexpr uint32_t kLongPressMs = 1800;
constexpr uint32_t kButtonDebounceMs = 40;
constexpr uint32_t kBeepMs = 160;

struct WavInfo {
    uint16_t channels = 0;
    uint32_t sampleRate = 0;
    uint16_t bitsPerSample = 0;
    uint32_t dataOffset = 0;
    uint32_t dataSize = 0;
    uint32_t remaining = 0;
};

enum class PlayMode { Video, Image };
enum class ButtonKey { None, Prev, Pause, Next, Mode };
enum class ButtonEvent { None, Short, Long };

struct ButtonState {
    ButtonKey stable = ButtonKey::None;
    ButtonKey lastRaw = ButtonKey::None;
    uint32_t rawChangedAt = 0;
    uint32_t pressedAt = 0;
    bool longSent = false;
};

struct TbvHeader {
    uint16_t width = 0;
    uint16_t height = 0;
    uint16_t fps = 0;
    uint16_t format = 0;
    uint32_t frameCount = 0;
};

enum class VideoFormat { None, Tbv, Mjpg };

struct MjpgHeader {
    uint16_t width = 0;
    uint16_t height = 0;
    uint16_t fps = 0;
    uint16_t format = 0;
    uint32_t frameCount = 0;
};

extern MatrixPanel_I2S_DMA* display;
extern PNG pngDecoder;
extern JPEGDEC jpegDecoder;
extern File imageDecodeFile;

extern uint8_t audioReadBuffer[kAudioReadBytes];
extern uint8_t sdReadBuffer[kSdReadBytes];
extern int16_t monoExpandBuffer[kAudioReadBytes];
extern mp3d_sample_t mp3PcmBuffer[MINIMP3_MAX_SAMPLES_PER_FRAME];
extern mp3dec_t mp3ProbeDecoder;
extern mp3dec_t mp3StreamDecoder;
extern mp3dec_frame_info_t mp3FrameInfo;
extern uint8_t* audioRing;
extern uint8_t* mp3InputBuffer;
extern uint16_t* frameBuffer;
extern uint8_t* jpegBuffer;
extern size_t ringRead;
extern size_t ringWrite;
extern size_t ringUsed;
extern portMUX_TYPE ringMux;

extern WavInfo wav;
extern char videoFiles[kMaxMediaFiles][kMaxPathLength];
extern char imageFiles[kMaxMediaFiles][kMaxPathLength];
extern size_t videoFileCount;
extern size_t imageFileCount;
extern size_t videoIndex;
extern size_t imageIndex;
extern PlayMode playMode;
extern bool playbackPaused;
extern File videoFile;
extern TbvHeader currentVideo;
extern MjpgHeader currentMjpg;
extern VideoFormat currentVideoFormat;
extern uint32_t currentVideoFrame;
extern uint32_t lastMediaFrameAt;
extern uint32_t lastButtonAdcLogAt;
extern ButtonState buttonState;
extern uint16_t audioChannels;
extern uint32_t audioSampleRate;
extern bool audioReady;
extern bool i2sInstalled;
extern TaskHandle_t audioTaskHandle;
extern TaskHandle_t sdTaskHandle;
extern volatile uint32_t audioUnderflows;
extern volatile uint32_t sdReadRetries;
extern volatile uint32_t sdBytesTotal;
extern volatile uint32_t audioBytesTotal;
extern volatile uint32_t beepSamplesRemaining;
extern volatile uint32_t beepHalfPeriodSamples;
extern volatile uint32_t beepEvents;

extern uint16_t cBlack;
extern uint16_t cRed;
extern uint16_t cGreen;
extern uint16_t cBlue;
extern uint16_t cWhite;
extern uint16_t cYellow;
extern uint16_t cCyan;

uint16_t readLe16(const uint8_t* p);
uint32_t readLe32(const uint8_t* p);
bool endsWithIgnoreCase(const char* text, const char* suffix);

void startBeep(uint16_t frequencyHz);
void fillBeep(uint8_t* buffer, size_t bytes);
bool initAudio(uint32_t sampleRate);
bool prepareWavBuffer();
bool allocateAudioRing();
bool prepareMp3Buffer();
void sdReadTask(void*);
void mp3DecodeTask(void*);
void audioTask(void*);
size_t ringUsedBytes();
size_t ringReadBytes(uint8_t* data, size_t length);

void initDisplay();
bool mountSdCard();
void runSdBenchmark();
void drawFrameBuffer();

ButtonEvent updateButton(ButtonKey& keyOut);

void scanMediaDir(const char* dirPath, char files[][kMaxPathLength], size_t& count, bool videos);
bool openVideo(size_t index);
bool showImage(size_t index);
void closeVideo();
void switchMode();
void nextItem();
void prevItem();
void togglePause();
void handleButton();
void updateVideo();
void updateImage();

void trainboardSetupImpl();
void trainboardLoopImpl();

}  // namespace TrainBoardAppInternal
