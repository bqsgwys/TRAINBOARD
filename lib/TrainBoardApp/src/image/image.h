#pragma once

#include <Arduino.h>

#include "../common/media_config.h"
#include "../core/module.h"

namespace TrainBoardAppInternal {

class ImageSlider : public Module {
public:
    using ChangeCallback = void (*)();

    const char* name() const override { return "ImageSlider"; }
    bool Setup(ModuleContext& context) override;
    bool Start() override;
    void Stop() override;
    bool Control(const ModuleControl& control) override;
    bool Set(ModuleParam param, int32_t value) override;
    bool Get(ModuleParam param, int32_t& value) const override;

    bool hasFiles() const { return fileCount_ > 0; }
    size_t currentIndex() const { return index_; }
    bool slideshowEnabled() const { return slideshowEnabled_; }
    bool setIndex(size_t index);
    bool setDirectoryIndex(size_t index);
    bool nextDirectory();
    void setDirectorySwitchHeld(bool held) { directorySwitchHeld_ = held; }
    size_t currentDirectoryIndex() const { return directoryIndex_; }
    char currentDirectoryInitial() const;
    void handleAudioOutputChanged(bool enabled);
    void setChangeCallback(ChangeCallback callback) { changeCallback_ = callback; }
    void run();
    void preloadRun();
    bool show(size_t index, int8_t transitionDirection = 0);

private:
    static void taskEntry(void* context);
    static void preloadTaskEntry(void* context);
    void scan();
    bool scanDirectory(size_t directoryIndex);
    bool addImageFile(const char* directory, const char* name);
    bool directoryHasImages(const char* path);
    void orderDirectories();
    void writeDirectoryList();
    static const char* pathName(const char* path);
    size_t findImageByBaseName(const char* baseName) const;
    bool currentImageBaseName(char* baseName, size_t baseNameSize) const;
    bool loadToBuffer(size_t index, uint16_t* target);
    void drawVerticalTransition(const uint16_t* fromFrame, const uint16_t* toFrame, int8_t direction);
    bool sameNameMp3Path(size_t index, char* path, size_t pathSize) const;
    void next();
    void previous();

    char files_[kMaxMediaFiles][kMaxPathLength] = {};
    char directories_[kMaxImageDirectories][kMaxPathLength] = {};
    size_t directoryCount_ = 0;
    size_t directoryIndex_ = 0;
    size_t fileCount_ = 0;
    size_t index_ = 0;
    bool slideshowEnabled_ = true;
    ChangeCallback changeCallback_ = nullptr;
    bool preloadReady_ = false;
    size_t preloadIndex_ = 0;
    uint32_t lastFrameAt_ = 0;
    uint32_t audioFinishedAt_ = 0;
    bool waitingForAudio_ = false;
    TaskHandle_t taskHandle_ = nullptr;
    TaskHandle_t preloadTaskHandle_ = nullptr;
    volatile bool active_ = false;
    volatile bool paused_ = false;
    volatile bool directorySwitchHeld_ = false;
    volatile bool running_ = false;
};

extern ImageSlider imageSlider;

}  // namespace TrainBoardAppInternal
