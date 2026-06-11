#include "../audio/audio.h"
#include "../buffers/buffers.h"
#include "../codec/codec.h"
#include "../common/task_config.h"
#include "../common/utils.h"
#include "../display/display.h"
#include "../log/log.h"
#include "../video/video.h"
#include "config.h"
#include "image.h"

namespace TrainBoardAppInternal {

ImageSlider imageSlider;

namespace {
constexpr uint32_t kImageAudioPostDelayMs = 3000;
}

bool ImageSlider::Setup(ModuleContext& context)
{
    if (context.sdReady) {
        scan();
    }
    return true;
}

bool ImageSlider::Start()
{
    running_ = true;
    const BaseType_t preloadCreated = xTaskCreate(preloadTaskEntry, "image_preload", kStackMediaRead, this, kPriorityAudioDecode, &preloadTaskHandle_);
    if (preloadCreated != pdPASS) {
        preloadTaskHandle_ = nullptr;
        Serial.println("[IMAGE] preload task create failed");
    }
    const BaseType_t created = xTaskCreatePinnedToCore(taskEntry, "image", kStackAnimation, this, kPriorityRealtime, &taskHandle_, kCoreAnimation);
    if (created != pdPASS) {
        taskHandle_ = nullptr;
        Serial.println("[IMAGE] task create failed");
    }
    return true;
}

void ImageSlider::Stop()
{
    running_ = false;
    active_ = false;
    if (taskHandle_) {
        vTaskDelete(taskHandle_);
        taskHandle_ = nullptr;
    }
    if (preloadTaskHandle_) {
        vTaskDelete(preloadTaskHandle_);
        preloadTaskHandle_ = nullptr;
    }
}

bool ImageSlider::Control(const ModuleControl& control)
{
    switch (control.command) {
    case ModuleCommand::Next: next(); return true;
    case ModuleCommand::Previous: previous(); return true;
    case ModuleCommand::TogglePause: paused_ = !paused_; return true;
    case ModuleCommand::ToggleSlideshow:
        slideshowEnabled_ = !slideshowEnabled_;
        lastFrameAt_ = millis();
        Serial.printf("[IMAGE] slideshow %s\r\n", slideshowEnabled_ ? "ON" : "OFF");
        return true;
    case ModuleCommand::ToggleMode:
        active_ = control.value != 0;
        if (active_ && fileCount_ > 0) {
            show(index_, 1);
        }
        return true;
    default:
        return false;
    }
}

bool ImageSlider::Set(ModuleParam param, int32_t value)
{
    if (param == ModuleParam::Paused) {
        paused_ = value != 0;
        return true;
    }
    if (param == ModuleParam::Slideshow) {
        slideshowEnabled_ = value != 0;
        lastFrameAt_ = millis();
        Serial.printf("[IMAGE] slideshow %s\r\n", slideshowEnabled_ ? "ON" : "OFF");
        return true;
    }
    return false;
}

bool ImageSlider::Get(ModuleParam param, int32_t& value) const
{
    if (param == ModuleParam::Paused) {
        value = paused_ ? 1 : 0;
        return true;
    }
    if (param == ModuleParam::Slideshow) {
        value = slideshowEnabled_ ? 1 : 0;
        return true;
    }
    return false;
}

bool ImageSlider::setIndex(size_t index)
{
    if (fileCount_ == 0) {
        return false;
    }
    const size_t normalized = index % fileCount_;
    if (active_) {
        return show(normalized);
    }
    index_ = normalized;
    preloadReady_ = false;
    return true;
}

void ImageSlider::taskEntry(void* context)
{
    auto* self = static_cast<ImageSlider*>(context);
    while (self->running_) {
        self->run();
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    vTaskDelete(nullptr);
}

void ImageSlider::preloadTaskEntry(void* context)
{
    auto* self = static_cast<ImageSlider*>(context);
    while (self->running_) {
        self->preloadRun();
        vTaskDelay(pdMS_TO_TICKS(2));
    }
    vTaskDelete(nullptr);
}

void ImageSlider::scan()
{
    fileCount_ = 0;
    File dir = SD_MMC.open(kImageDir);
    if (!dir || !dir.isDirectory()) {
        Serial.printf("[IMAGE] missing dir: %s\r\n", kImageDir);
        return;
    }
    while (fileCount_ < kMaxMediaFiles) {
        File entry = dir.openNextFile();
        if (!entry) break;
        if (!entry.isDirectory()) {
            const char* name = entry.name();
            if (endsWithIgnoreCase(name, ".565") ||
                endsWithIgnoreCase(name, ".rgb565") ||
                endsWithIgnoreCase(name, ".jpg") ||
                endsWithIgnoreCase(name, ".jpeg") ||
                endsWithIgnoreCase(name, ".png") ||
                endsWithIgnoreCase(name, ".tbv")) {
                int pathLength = 0;
                if (name[0] == '/') {
                    pathLength = snprintf(files_[fileCount_], kMaxPathLength, "%s", name);
                } else {
                    pathLength = snprintf(files_[fileCount_], kMaxPathLength, "%s/%s", kImageDir, name);
                }
                if (pathLength < 0 || static_cast<size_t>(pathLength) >= kMaxPathLength) {
                    Serial.printf("[IMAGE] path too long: %s\r\n", name);
                } else {
                    ++fileCount_;
                }
            }
        }
        entry.close();
    }
    dir.close();
    Serial.printf("[IMAGE] %s count=%u\r\n", kImageDir, static_cast<unsigned>(fileCount_));
}

void ImageSlider::preloadRun()
{
    if (!active_ || fileCount_ == 0 || !psBuffer.imagePreload()) return;
    const size_t nextImage = (index_ + 1) % fileCount_;
    if (!preloadReady_ || preloadIndex_ != nextImage) {
        if (loadToBuffer(nextImage, psBuffer.imagePreload())) {
            preloadIndex_ = nextImage;
            preloadReady_ = true;
        }
    }
}

bool ImageSlider::loadToBuffer(size_t index, uint16_t* target)
{
    if (!target || fileCount_ == 0) return false;
    const size_t normalized = index % fileCount_;
    bool ok = false;
    if (endsWithIgnoreCase(files_[normalized], ".png")) {
        ok = Codec::decodePngFile(files_[normalized], target);
    } else if (endsWithIgnoreCase(files_[normalized], ".jpg") || endsWithIgnoreCase(files_[normalized], ".jpeg")) {
        ok = Codec::decodeJpegFile(files_[normalized], target);
    } else {
        File file = SD_MMC.open(files_[normalized], FILE_READ);
        if (!file) {
            Serial.printf("[IMAGE] open failed: %s\r\n", files_[normalized]);
        } else {
            if (endsWithIgnoreCase(files_[normalized], ".tbv")) {
                TbvHeader header;
                if (!VideoPlayer::readTbvHeader(file, header)) {
                    Serial.printf("[IMAGE] bad tbv: %s\r\n", files_[normalized]);
                    file.close();
                    return false;
                }
            }
            const int got = file.read(reinterpret_cast<uint8_t*>(target), kFrameBytes);
            file.close();
            if (got != static_cast<int>(kFrameBytes)) {
                Serial.printf("[IMAGE] short read: %s\r\n", files_[normalized]);
            } else {
                ok = true;
            }
        }
    }
    return ok;
}

void ImageSlider::drawVerticalTransition(const uint16_t* fromFrame, const uint16_t* toFrame, int8_t direction)
{
    if (!fromFrame || !toFrame || direction == 0) {
        psBuffer.drawFrame();
        return;
    }
    for (uint16_t offset = 0; offset <= kMatrixHeight; offset += kTransitionStepRows) {
        auto* panel = Hub75Display::panel();
        if (panel) panel->fillScreen(Hub75Display::black());
        if (direction > 0) {
            Hub75Display::drawRows(0, fromFrame + offset * kMatrixWidth, kMatrixHeight - offset);
            Hub75Display::drawRows(kMatrixHeight - offset, toFrame, offset);
        } else {
            Hub75Display::drawRows(offset, fromFrame, kMatrixHeight - offset);
            Hub75Display::drawRows(0, toFrame + (kMatrixHeight - offset) * kMatrixWidth, offset);
        }
        delay(kTransitionFrameMs);
    }
    psBuffer.drawFrame();
}

bool ImageSlider::show(size_t index, int8_t transitionDirection)
{
    if (fileCount_ == 0) {
        Hub75Display::clear();
        return false;
    }
    const bool animate = transitionDirection != 0 && psBuffer.transition() != nullptr;
    if (animate) {
        memcpy(psBuffer.transition(), psBuffer.frame(), kFrameBytes);
    }
    index_ = index % fileCount_;
    if (preloadReady_ && preloadIndex_ == index_ && psBuffer.imagePreload()) {
        memcpy(psBuffer.frame(), psBuffer.imagePreload(), kFrameBytes);
        preloadReady_ = false;
    } else if (!loadToBuffer(index_, psBuffer.frame())) {
        return false;
    }
    if (animate) {
        drawVerticalTransition(psBuffer.transition(), psBuffer.frame(), transitionDirection);
    } else {
        psBuffer.drawFrame();
    }
    lastFrameAt_ = millis();
    waitingForAudio_ = false;
    audioFinishedAt_ = 0;
    audioPlayer.stopPlayback();
    char mp3Path[kMaxPathLength] = {};
    if (sameNameMp3Path(index_, mp3Path, sizeof(mp3Path)) && audioPlayer.outputEnabled()) {
        Serial.printf("[IMAGE] audio %s\r\n", mp3Path);
        waitingForAudio_ = audioPlayer.playMp3File(mp3Path, false);
    }
    Serial.printf("[IMAGE] %s\r\n", files_[index_]);
    if (changeCallback_) {
        changeCallback_();
    }
    return true;
}

bool ImageSlider::sameNameMp3Path(size_t index, char* path, size_t pathSize) const
{
    if (!path || pathSize == 0 || fileCount_ == 0) {
        return false;
    }
    const char* source = files_[index % fileCount_];
    const char* dot = strrchr(source, '.');
    if (!dot) {
        return false;
    }
    const size_t prefixLen = static_cast<size_t>(dot - source);
    if (prefixLen + 4 >= pathSize) {
        return false;
    }
    memcpy(path, source, prefixLen);
    strcpy(path + prefixLen, ".mp3");
    File file = SD_MMC.open(path, FILE_READ);
    if (file) {
        file.close();
        return true;
    }
    strcpy(path + prefixLen, ".MP3");
    file = SD_MMC.open(path, FILE_READ);
    if (file) {
        file.close();
        return true;
    }
    return false;
}

void ImageSlider::run()
{
    if (!active_ || paused_ || fileCount_ == 0) return;
    const uint32_t now = millis();
    if (lastFrameAt_ == 0) {
        show(index_);
    } else if (slideshowEnabled_ && waitingForAudio_) {
        if (audioPlayer.playbackFinished()) {
            if (audioFinishedAt_ == 0) {
                audioFinishedAt_ = now;
            } else if (now - audioFinishedAt_ >= kImageAudioPostDelayMs) {
                show(index_ + 1, 1);
            }
        }
    } else if (slideshowEnabled_ && now - lastFrameAt_ >= kImageHoldMs) {
        show(index_ + 1, 1);
    }
}

void ImageSlider::next()
{
    if (fileCount_ > 0) show(index_ + 1, 1);
}

void ImageSlider::previous()
{
    if (fileCount_ > 0) show((index_ + fileCount_ - 1) % fileCount_, -1);
}

}  // namespace TrainBoardAppInternal
