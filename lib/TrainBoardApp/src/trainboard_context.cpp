#define MINIMP3_IMPLEMENTATION
#include <minimp3.h>

#include "trainboard_context.h"

namespace TrainBoardAppInternal {

MatrixPanel_I2S_DMA* display = nullptr;
PNG pngDecoder;
JPEGDEC jpegDecoder;
File imageDecodeFile;

uint8_t audioReadBuffer[kAudioReadBytes];
uint8_t sdReadBuffer[kSdReadBytes];
int16_t monoExpandBuffer[kAudioReadBytes];
mp3d_sample_t mp3PcmBuffer[MINIMP3_MAX_SAMPLES_PER_FRAME];
mp3dec_t mp3ProbeDecoder;
mp3dec_t mp3StreamDecoder;
mp3dec_frame_info_t mp3FrameInfo;
uint8_t* audioRing = nullptr;
uint8_t* mp3InputBuffer = nullptr;
uint16_t* frameBuffer = nullptr;
uint8_t* jpegBuffer = nullptr;
size_t ringRead = 0;
size_t ringWrite = 0;
size_t ringUsed = 0;
portMUX_TYPE ringMux = portMUX_INITIALIZER_UNLOCKED;

WavInfo wav;
char videoFiles[kMaxMediaFiles][kMaxPathLength];
char imageFiles[kMaxMediaFiles][kMaxPathLength];
size_t videoFileCount = 0;
size_t imageFileCount = 0;
size_t videoIndex = 0;
size_t imageIndex = 0;
PlayMode playMode = PlayMode::Video;
bool playbackPaused = false;
File videoFile;
TbvHeader currentVideo;
MjpgHeader currentMjpg;
VideoFormat currentVideoFormat = VideoFormat::None;
uint32_t currentVideoFrame = 0;
uint32_t lastMediaFrameAt = 0;
uint32_t lastButtonAdcLogAt = 0;
ButtonState buttonState;
uint16_t audioChannels = 0;
uint32_t audioSampleRate = 0;
bool audioReady = false;
bool i2sInstalled = false;
TaskHandle_t audioTaskHandle = nullptr;
TaskHandle_t sdTaskHandle = nullptr;
volatile uint32_t audioUnderflows = 0;
volatile uint32_t sdReadRetries = 0;
volatile uint32_t sdBytesTotal = 0;
volatile uint32_t audioBytesTotal = 0;
volatile uint32_t beepSamplesRemaining = 0;
volatile uint32_t beepHalfPeriodSamples = 80;
volatile uint32_t beepEvents = 0;

uint16_t cBlack;
uint16_t cRed;
uint16_t cGreen;
uint16_t cBlue;
uint16_t cWhite;
uint16_t cYellow;
uint16_t cCyan;

uint16_t readLe16(const uint8_t* p)
{
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t readLe32(const uint8_t* p)
{
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

bool endsWithIgnoreCase(const char* text, const char* suffix)
{
    const size_t textLen = strlen(text);
    const size_t suffixLen = strlen(suffix);
    if (suffixLen > textLen) {
        return false;
    }
    return strcasecmp(text + textLen - suffixLen, suffix) == 0;
}

}  // namespace TrainBoardAppInternal
