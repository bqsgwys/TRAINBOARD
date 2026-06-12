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

int compareNamesIgnoreCase(const char* left, const char* right)
{
    return strcasecmp(left, right);
}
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
    directoryCount_ = 0;
    fileCount_ = 0;
    File dir = SD_MMC.open(kImageDir);
    if (!dir || !dir.isDirectory()) {
        Serial.printf("[IMAGE] missing dir: %s\r\n", kImageDir);
        return;
    }
    while (directoryCount_ < kMaxImageDirectories) {
        File entry = dir.openNextFile();
        if (!entry) break;
        if (entry.isDirectory()) {
            const char* name = entry.name();
            char path[kMaxPathLength] = {};
            const int pathLength = name[0] == '/'
                                       ? snprintf(path, sizeof(path), "%s", name)
                                       : snprintf(path, sizeof(path), "%s/%s", kImageDir, name);
            if (pathLength >= 0 && static_cast<size_t>(pathLength) < sizeof(path) &&
                directoryHasImages(path)) {
                snprintf(directories_[directoryCount_++], kMaxPathLength, "%s", path);
            }
        }
        entry.close();
    }
    dir.close();
    orderDirectories();
    if (directoryCount_ > 0) {
        directoryIndex_ %= directoryCount_;
        scanDirectory(directoryIndex_);
    }
    Serial.printf("[IMAGE] directories=%u\r\n", static_cast<unsigned>(directoryCount_));
}

const char* ImageSlider::pathName(const char* path)
{
    if (!path) return "";
    const char* slash = strrchr(path, '/');
    return slash && slash[1] != '\0' ? slash + 1 : path;
}

void ImageSlider::writeDirectoryList()
{
    SD_MMC.remove(kImageDirectoryListPath);
    File list = SD_MMC.open(kImageDirectoryListPath, FILE_WRITE);
    if (!list) {
        Serial.printf("[IMAGE] list write failed: %s\r\n", kImageDirectoryListPath);
        return;
    }
    for (size_t i = 0; i < directoryCount_; ++i) {
        list.println(pathName(directories_[i]));
    }
    list.close();
}

void ImageSlider::orderDirectories()
{
    for (size_t i = 0; i < directoryCount_; ++i) {
        for (size_t j = i + 1; j < directoryCount_; ++j) {
            if (compareNamesIgnoreCase(pathName(directories_[i]), pathName(directories_[j])) > 0) {
                char swap[kMaxPathLength] = {};
                memcpy(swap, directories_[i], kMaxPathLength);
                memcpy(directories_[i], directories_[j], kMaxPathLength);
                memcpy(directories_[j], swap, kMaxPathLength);
            }
        }
    }

    char ordered[kMaxImageDirectories][kMaxPathLength] = {};
    bool used[kMaxImageDirectories] = {};
    size_t orderedCount = 0;
    File list = SD_MMC.open(kImageDirectoryListPath, FILE_READ);
    if (list) {
        while (list.available() && orderedCount < directoryCount_) {
            String line = list.readStringUntil('\n');
            line.trim();
            if (line.isEmpty()) continue;
            const char* requested = pathName(line.c_str());
            for (size_t i = 0; i < directoryCount_; ++i) {
                if (!used[i] && strcasecmp(requested, pathName(directories_[i])) == 0) {
                    memcpy(ordered[orderedCount++], directories_[i], kMaxPathLength);
                    used[i] = true;
                    break;
                }
            }
        }
        list.close();
    }

    for (size_t i = 0; i < directoryCount_; ++i) {
        if (used[i]) continue;
        memcpy(ordered[orderedCount++], directories_[i], kMaxPathLength);
    }
    memcpy(directories_, ordered, sizeof(ordered));
    writeDirectoryList();
}

bool ImageSlider::directoryHasImages(const char* path)
{
    File dir = SD_MMC.open(path);
    if (!dir || !dir.isDirectory()) return false;
    while (true) {
        File entry = dir.openNextFile();
        if (!entry) break;
        const char* name = entry.name();
        const bool found = !entry.isDirectory() &&
                           (endsWithIgnoreCase(name, ".565") ||
                            endsWithIgnoreCase(name, ".rgb565") ||
                            endsWithIgnoreCase(name, ".jpg") ||
                            endsWithIgnoreCase(name, ".jpeg") ||
                            endsWithIgnoreCase(name, ".png") ||
                            endsWithIgnoreCase(name, ".tbv"));
        entry.close();
        if (found) {
            dir.close();
            return true;
        }
    }
    dir.close();
    return false;
}

bool ImageSlider::addImageFile(const char* directory, const char* name)
{
    if (fileCount_ >= kMaxMediaFiles) return false;
    const int pathLength = name[0] == '/'
                               ? snprintf(files_[fileCount_], kMaxPathLength, "%s", name)
                               : snprintf(files_[fileCount_], kMaxPathLength, "%s/%s", directory, name);
    if (pathLength < 0 || static_cast<size_t>(pathLength) >= kMaxPathLength) {
        Serial.printf("[IMAGE] path too long: %s\r\n", name);
        return false;
    }
    ++fileCount_;
    return true;
}

bool ImageSlider::scanDirectory(size_t directoryIndex)
{
    if (directoryCount_ == 0) return false;
    directoryIndex_ = directoryIndex % directoryCount_;
    fileCount_ = 0;
    index_ = 0;
    preloadReady_ = false;
    File dir = SD_MMC.open(directories_[directoryIndex_]);
    if (!dir || !dir.isDirectory()) return false;
    while (fileCount_ < kMaxMediaFiles) {
        File entry = dir.openNextFile();
        if (!entry) break;
        const char* name = entry.name();
        if (!entry.isDirectory() &&
            (endsWithIgnoreCase(name, ".565") ||
             endsWithIgnoreCase(name, ".rgb565") ||
             endsWithIgnoreCase(name, ".jpg") ||
             endsWithIgnoreCase(name, ".jpeg") ||
             endsWithIgnoreCase(name, ".png") ||
             endsWithIgnoreCase(name, ".tbv"))) {
            addImageFile(directories_[directoryIndex_], name);
        }
        entry.close();
    }
    dir.close();
    Serial.printf("[IMAGE] directory=%s count=%u\r\n",
                  directories_[directoryIndex_],
                  static_cast<unsigned>(fileCount_));
    return fileCount_ > 0;
}

bool ImageSlider::setDirectoryIndex(size_t index)
{
    if (!scanDirectory(index)) return false;
    if (active_) show(0, 1);
    return true;
}

bool ImageSlider::nextDirectory()
{
    if (directoryCount_ < 2) return false;
    char previousBaseName[kMaxPathLength] = {};
    const bool hasPreviousName = currentImageBaseName(previousBaseName, sizeof(previousBaseName));
    if (!scanDirectory(directoryIndex_ + 1)) return false;
    const size_t nextIndex = hasPreviousName ? findImageByBaseName(previousBaseName) : 0;
    index_ = nextIndex < fileCount_ ? nextIndex : 0;
    if (active_) show(index_);
    return true;
}

bool ImageSlider::currentImageBaseName(char* baseName, size_t baseNameSize) const
{
    if (!baseName || baseNameSize == 0 || fileCount_ == 0) return false;
    const char* path = files_[index_ % fileCount_];
    const char* name = strrchr(path, '/');
    name = name ? name + 1 : path;
    const char* dot = strrchr(name, '.');
    const size_t length = dot && dot > name ? static_cast<size_t>(dot - name) : strlen(name);
    if (length == 0 || length >= baseNameSize) return false;
    memcpy(baseName, name, length);
    baseName[length] = '\0';
    return true;
}

size_t ImageSlider::findImageByBaseName(const char* baseName) const
{
    if (!baseName || baseName[0] == '\0') return fileCount_;
    for (size_t i = 0; i < fileCount_; ++i) {
        const char* path = files_[i];
        const char* name = strrchr(path, '/');
        name = name ? name + 1 : path;
        const char* dot = strrchr(name, '.');
        const size_t length = dot && dot > name ? static_cast<size_t>(dot - name) : strlen(name);
        if (strlen(baseName) != length) continue;
        bool matches = true;
        for (size_t j = 0; j < length; ++j) {
            char left = name[j];
            char right = baseName[j];
            if (left >= 'A' && left <= 'Z') left = static_cast<char>(left - 'A' + 'a');
            if (right >= 'A' && right <= 'Z') right = static_cast<char>(right - 'A' + 'a');
            if (left != right) {
                matches = false;
                break;
            }
        }
        if (matches) return i;
    }
    return fileCount_;
}

char ImageSlider::currentDirectoryInitial() const
{
    if (directoryCount_ == 0) return '?';
    const char* path = directories_[directoryIndex_];
    const char* name = strrchr(path, '/');
    name = name && name[1] != '\0' ? name + 1 : path;
    return name[0] == '\0' ? '?' : name[0];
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
    char mp3Path[kMaxPathLength] = {};
    const bool targetHasAudio = sameNameMp3Path(index, mp3Path, sizeof(mp3Path)) &&
                                audioPlayer.outputEnabled();
    const bool animate = transitionDirection != 0 &&
                         !(targetHasAudio && !waitingForAudio_) &&
                         psBuffer.transition() != nullptr;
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
    if (targetHasAudio) {
        Serial.printf("[IMAGE] audio %s\r\n", mp3Path);
        waitingForAudio_ = audioPlayer.playMp3File(mp3Path, false);
        if (waitingForAudio_ && paused_) {
            audioPlayer.setPlaybackPaused(true);
        }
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

void ImageSlider::handleAudioOutputChanged(bool enabled)
{
    waitingForAudio_ = false;
    audioFinishedAt_ = 0;
    lastFrameAt_ = millis();
    if (!enabled || !active_ || fileCount_ == 0) return;

    char mp3Path[kMaxPathLength] = {};
    if (!sameNameMp3Path(index_, mp3Path, sizeof(mp3Path))) return;

    Serial.printf("[IMAGE] audio %s\r\n", mp3Path);
    waitingForAudio_ = audioPlayer.playMp3File(mp3Path, false);
    if (waitingForAudio_ && paused_) {
        audioPlayer.setPlaybackPaused(true);
    }
}

void ImageSlider::run()
{
    if (!active_ || paused_ || directorySwitchHeld_ || fileCount_ == 0) return;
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
