#include "../buffers/buffers.h"
#include "../codec/codec.h"
#include "../common/task_config.h"
#include "../common/utils.h"
#include "../display/display.h"
#include "../log/log.h"
#include "config.h"
#include "video.h"

namespace TrainBoardAppInternal {

VideoPlayer videoPlayer;

bool VideoPlayer::Setup(ModuleContext& context)
{
    fileMutex_ = xSemaphoreCreateMutex();
    if (context.sdReady) {
        scan();
    }
    return true;
}

bool VideoPlayer::Start()
{
    running_ = true;
    const BaseType_t readCreated = xTaskCreate(readTaskEntry, "video_read", kStackMediaRead, this, kPriorityAudioDecode, &readTaskHandle_);
    if (readCreated != pdPASS) {
        readTaskHandle_ = nullptr;
        Serial.println("[VIDEO] read task create failed");
    }
    const BaseType_t created = xTaskCreatePinnedToCore(taskEntry, "video", kStackAnimation, this, kPriorityRealtime, &taskHandle_, kCoreAnimation);
    if (created != pdPASS) {
        taskHandle_ = nullptr;
        Serial.println("[VIDEO] task create failed");
    }
    return true;
}

void VideoPlayer::Stop()
{
    running_ = false;
    active_ = false;
    close();
    if (taskHandle_) {
        vTaskDelete(taskHandle_);
        taskHandle_ = nullptr;
    }
    if (readTaskHandle_) {
        vTaskDelete(readTaskHandle_);
        readTaskHandle_ = nullptr;
    }
}

bool VideoPlayer::Control(const ModuleControl& control)
{
    switch (control.command) {
    case ModuleCommand::Next: next(); return true;
    case ModuleCommand::Previous: previous(); return true;
    case ModuleCommand::TogglePause: paused_ = !paused_; return true;
    case ModuleCommand::ToggleMode:
        active_ = control.value != 0;
        if (active_ && fileCount_ > 0) {
            open(index_);
        } else if (!active_) {
            close();
        }
        return true;
    default:
        return false;
    }
}

bool VideoPlayer::Set(ModuleParam param, int32_t value)
{
    if (param == ModuleParam::Paused) {
        paused_ = value != 0;
        return true;
    }
    return false;
}

bool VideoPlayer::Get(ModuleParam param, int32_t& value) const
{
    if (param == ModuleParam::Paused) {
        value = paused_ ? 1 : 0;
        return true;
    }
    return false;
}

bool VideoPlayer::setIndex(size_t index)
{
    if (fileCount_ == 0) {
        return false;
    }
    const size_t normalized = index % fileCount_;
    if (active_) {
        return open(normalized);
    }
    index_ = normalized;
    return true;
}

void VideoPlayer::setFrameIndex(uint32_t frame)
{
    resumeFrame_ = frame;
    if (active_ && file_) {
        seekFrame(frame);
    }
}

void VideoPlayer::taskEntry(void* context)
{
    auto* self = static_cast<VideoPlayer*>(context);
    while (self->running_) {
        self->run();
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    vTaskDelete(nullptr);
}

void VideoPlayer::readTaskEntry(void* context)
{
    auto* self = static_cast<VideoPlayer*>(context);
    while (self->running_) {
        self->readRun();
        vTaskDelay(pdMS_TO_TICKS(2));
    }
    vTaskDelete(nullptr);
}

void VideoPlayer::scan()
{
    fileCount_ = 0;
    File dir = SD_MMC.open(kVideoDir);
    if (!dir || !dir.isDirectory()) {
        Serial.printf("[VIDEO] missing dir: %s\r\n", kVideoDir);
        return;
    }
    while (fileCount_ < kMaxMediaFiles) {
        File entry = dir.openNextFile();
        if (!entry) {
            break;
        }
        if (!entry.isDirectory()) {
            const char* name = entry.name();
            if (endsWithIgnoreCase(name, ".tbv") || endsWithIgnoreCase(name, ".mjpg") || endsWithIgnoreCase(name, ".mjpeg")) {
                int pathLength = 0;
                if (name[0] == '/') {
                    pathLength = snprintf(files_[fileCount_], kMaxPathLength, "%s", name);
                } else {
                    pathLength = snprintf(files_[fileCount_], kMaxPathLength, "%s/%s", kVideoDir, name);
                }
                if (pathLength < 0 || static_cast<size_t>(pathLength) >= kMaxPathLength) {
                    Serial.printf("[VIDEO] path too long: %s\r\n", name);
                } else {
                    ++fileCount_;
                }
            }
        }
        entry.close();
    }
    dir.close();
    Serial.printf("[VIDEO] %s count=%u\r\n", kVideoDir, static_cast<unsigned>(fileCount_));
}

bool VideoPlayer::readVideoHeader(File& file, const char* magic, uint8_t* raw)
{
    if (file.read(raw, kVideoHeaderBytes) != static_cast<int>(kVideoHeaderBytes)) return false;
    if (memcmp(raw, magic, 4) != 0) return false;
    const uint16_t width = readLe16(raw + 4);
    const uint16_t height = readLe16(raw + 6);
    const uint16_t fps = readLe16(raw + 8);
    return width == kMatrixWidth && height == kMatrixHeight && fps > 0;
}

bool VideoPlayer::readTbvHeader(File& file, TbvHeader& header)
{
    uint8_t raw[kVideoHeaderBytes];
    if (!readVideoHeader(file, "TBV1", raw)) return false;
    header.width = readLe16(raw + 4);
    header.height = readLe16(raw + 6);
    header.fps = readLe16(raw + 8);
    header.format = readLe16(raw + 10);
    header.frameCount = readLe32(raw + 12);
    return header.format == 0;
}

bool VideoPlayer::readMjpgHeader(File& file, MjpgHeader& header)
{
    uint8_t raw[kMjpgHeaderBytes];
    if (!readVideoHeader(file, "MJPG", raw)) return false;
    header.width = readLe16(raw + 4);
    header.height = readLe16(raw + 6);
    header.fps = readLe16(raw + 8);
    header.format = readLe16(raw + 10);
    header.frameCount = readLe32(raw + 12);
    return header.format == 0;
}

void VideoPlayer::readRun()
{
    if (!readActive_ || !file_ || !psBuffer.mediaRingReady() || !psBuffer.mediaScratch()) return;
    const size_t freeBytes = psBuffer.mediaRingFree();
    if (freeBytes == 0) return;
    const size_t request = min(freeBytes, kMediaReadChunkBytes);
    int got = 0;
    if (xSemaphoreTake(fileMutex_, pdMS_TO_TICKS(50)) == pdTRUE) {
        if (file_) got = file_.read(psBuffer.mediaScratch(), request);
        xSemaphoreGive(fileMutex_);
    }
    if (got > 0) {
        psBuffer.mediaRingWrite(psBuffer.mediaScratch(), static_cast<size_t>(got));
    } else {
        readEof_ = true;
    }
}

void VideoPlayer::close()
{
    readActive_ = false;
    readEof_ = false;
    psBuffer.mediaRingReset();
    if (fileMutex_ && xSemaphoreTake(fileMutex_, pdMS_TO_TICKS(1000)) == pdTRUE) {
        if (file_) file_.close();
        xSemaphoreGive(fileMutex_);
    }
    currentVideo_ = {};
    currentMjpg_ = {};
    format_ = VideoFormat::None;
    frame_ = 0;
}

bool VideoPlayer::open(size_t index)
{
    close();
    if (fileCount_ == 0) {
        Hub75Display::clear();
        return false;
    }
    index_ = index % fileCount_;
    file_ = SD_MMC.open(files_[index_], FILE_READ);
    if (!file_) {
        Serial.printf("[VIDEO] open failed: %s\r\n", files_[index_]);
        return false;
    }
    if (endsWithIgnoreCase(files_[index_], ".mjpg") || endsWithIgnoreCase(files_[index_], ".mjpeg")) {
        if (!readMjpgHeader(file_, currentMjpg_)) {
            Serial.printf("[VIDEO] bad mjpg: %s\r\n", files_[index_]);
            close();
            return false;
        }
        format_ = VideoFormat::Mjpg;
        currentVideo_.fps = currentMjpg_.fps;
        currentVideo_.frameCount = currentMjpg_.frameCount;
    } else if (readTbvHeader(file_, currentVideo_)) {
        format_ = VideoFormat::Tbv;
    } else {
        Serial.printf("[VIDEO] bad tbv: %s\r\n", files_[index_]);
        close();
        return false;
    }
    lastFrameAt_ = millis();
    psBuffer.mediaRingReset();
    seekFrame(resumeFrame_);
    readEof_ = false;
    readActive_ = psBuffer.mediaRingReady() && psBuffer.mediaScratch() != nullptr;
    Serial.printf("[VIDEO] %s type=%s fps=%u frames=%lu\r\n",
                  files_[index_],
                  format_ == VideoFormat::Mjpg ? "MJPG" : "TBV",
                  currentVideo_.fps,
                  static_cast<unsigned long>(currentVideo_.frameCount));
    return true;
}

bool VideoPlayer::seekFrame(uint32_t frame)
{
    if (!file_ || currentVideo_.fps == 0) {
        return false;
    }

    uint32_t target = frame;
    if (currentVideo_.frameCount > 0) {
        target %= currentVideo_.frameCount;
    }
    if (target == 0) {
        frame_ = 0;
        return true;
    }

    bool ok = false;
    if (xSemaphoreTake(fileMutex_, pdMS_TO_TICKS(1000)) == pdTRUE) {
        if (format_ == VideoFormat::Tbv) {
            const uint32_t offset = kVideoHeaderBytes + target * kFrameBytes;
            ok = file_.seek(offset);
        } else if (format_ == VideoFormat::Mjpg) {
            ok = file_.seek(kMjpgHeaderBytes);
            for (uint32_t i = 0; ok && i < target; ++i) {
                uint8_t lenRaw[4];
                if (file_.read(lenRaw, sizeof(lenRaw)) != static_cast<int>(sizeof(lenRaw))) {
                    ok = false;
                    break;
                }
                const uint32_t jpegLength = readLe32(lenRaw);
                if (jpegLength == 0 || jpegLength > kJpegBufferBytes) {
                    ok = false;
                    break;
                }
                ok = file_.seek(file_.position() + jpegLength);
            }
        }
        xSemaphoreGive(fileMutex_);
    }
    if (ok) {
        psBuffer.mediaRingReset();
        readEof_ = false;
        frame_ = target;
    } else {
        frame_ = 0;
    }
    return ok;
}

bool VideoPlayer::decodeJpegFrame(const uint8_t* data, size_t length)
{
    if (!Codec::decodeJpegMemory(data, length, psBuffer.frame())) {
        return false;
    }
    psBuffer.drawFrame();
    return true;
}

void VideoPlayer::run()
{
    if (!active_ || paused_ || fileCount_ == 0) return;
    if (!file_) {
        open(index_);
        return;
    }
    const uint32_t now = millis();
    const uint32_t frameMs = max<uint32_t>(1, 1000UL / currentVideo_.fps);
    if (now - lastFrameAt_ < frameMs) return;
    lastFrameAt_ = now;

    if (format_ == VideoFormat::Mjpg) {
        uint8_t lenRaw[4];
        if (psBuffer.mediaRingPeek(lenRaw, sizeof(lenRaw)) != sizeof(lenRaw)) {
            if (readEof_) next();
            return;
        }
        const uint32_t jpegLength = readLe32(lenRaw);
        if (jpegLength == 0 || jpegLength > kJpegBufferBytes) {
            Serial.printf("[MJPG] bad frame len=%lu\r\n", static_cast<unsigned long>(jpegLength));
            next();
            return;
        }
        if (psBuffer.mediaRingUsed() < sizeof(lenRaw) + jpegLength) {
            if (readEof_) next();
            return;
        }
        psBuffer.mediaRingRead(lenRaw, sizeof(lenRaw));
        psBuffer.mediaRingRead(psBuffer.jpeg(), jpegLength);
        if (!decodeJpegFrame(psBuffer.jpeg(), jpegLength)) {
            next();
            return;
        }
    } else {
        if (psBuffer.mediaRingUsed() < kFrameBytes) {
            if (readEof_) next();
            return;
        }
        psBuffer.mediaRingRead(reinterpret_cast<uint8_t*>(psBuffer.frame()), kFrameBytes);
        psBuffer.drawFrame();
    }
    ++frame_;
    if (currentVideo_.frameCount > 0 && frame_ >= currentVideo_.frameCount) {
        next();
    }
}

void VideoPlayer::next()
{
    if (fileCount_ > 0) open(index_ + 1);
}

void VideoPlayer::previous()
{
    if (fileCount_ > 0) open((index_ + fileCount_ - 1) % fileCount_);
}

}  // namespace TrainBoardAppInternal
