#pragma once

#include <Arduino.h>
#include <SD_MMC.h>

#include "../common/media_config.h"
#include "../core/module.h"

namespace TrainBoardAppInternal {

enum class VideoFormat { None, Tbv, Mjpg };

struct TbvHeader {
    uint16_t width = 0;
    uint16_t height = 0;
    uint16_t fps = 0;
    uint16_t format = 0;
    uint32_t frameCount = 0;
};

struct MjpgHeader {
    uint16_t width = 0;
    uint16_t height = 0;
    uint16_t fps = 0;
    uint16_t format = 0;
    uint32_t frameCount = 0;
};

class VideoPlayer : public Module {
public:
    const char* name() const override { return "VideoPlayer"; }
    bool Setup(ModuleContext& context) override;
    bool Start() override;
    void Stop() override;
    bool Control(const ModuleControl& control) override;
    bool Set(ModuleParam param, int32_t value) override;
    bool Get(ModuleParam param, int32_t& value) const override;

    bool hasFiles() const { return fileCount_ > 0; }
    size_t currentIndex() const { return index_; }
    uint32_t currentFrame() const { return frame_; }
    bool setIndex(size_t index);
    void setFrameIndex(uint32_t frame);
    void run();
    void readRun();
    bool open(size_t index);
    void close();
    static bool readTbvHeader(File& file, TbvHeader& header);

private:
    static void taskEntry(void* context);
    static void readTaskEntry(void* context);
    static bool readMjpgHeader(File& file, MjpgHeader& header);
    static bool readVideoHeader(File& file, const char* magic, uint8_t* raw);
    void scan();
    bool decodeJpegFrame(const uint8_t* data, size_t length);
    void next();
    void previous();
    bool seekFrame(uint32_t frame);

    char files_[kMaxMediaFiles][kMaxPathLength] = {};
    size_t fileCount_ = 0;
    size_t index_ = 0;
    File file_;
    TbvHeader currentVideo_;
    MjpgHeader currentMjpg_;
    VideoFormat format_ = VideoFormat::None;
    uint32_t frame_ = 0;
    uint32_t resumeFrame_ = 0;
    uint32_t lastFrameAt_ = 0;
    SemaphoreHandle_t fileMutex_ = nullptr;
    TaskHandle_t taskHandle_ = nullptr;
    TaskHandle_t readTaskHandle_ = nullptr;
    volatile bool active_ = false;
    volatile bool paused_ = false;
    volatile bool running_ = false;
    volatile bool readActive_ = false;
    volatile bool readEof_ = false;
};

extern VideoPlayer videoPlayer;

}  // namespace TrainBoardAppInternal
