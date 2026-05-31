#include "../buffers/buffers.h"
#include "../codec/codec.h"
#include "../common/utils.h"
#include "../display/display.h"
#include "../image/config.h"
#include "../image/image.h"
#include "../log/log.h"
#include "config.h"
#include "video.h"

namespace TrainBoardAppInternal {

size_t videoIndex = 0;
File videoFile;
TbvHeader currentVideo;
MjpgHeader currentMjpg;
VideoFormat currentVideoFormat = VideoFormat::None;
uint32_t currentVideoFrame = 0;
SemaphoreHandle_t videoFileMutex = nullptr;
volatile bool mediaReadActive = false;
volatile bool mediaReadEof = false;

void videoPlaybackResourcesSetup()
{
    videoFileMutex = xSemaphoreCreateMutex();
}

bool readVideoHeader(File& file, const char* magic, uint8_t* raw)
{
    if (file.read(raw, kVideoHeaderBytes) != static_cast<int>(kVideoHeaderBytes)) {
        return false;
    }
    if (memcmp(raw, magic, 4) != 0) {
        return false;
    }
    const uint16_t width = readLe16(raw + 4);
    const uint16_t height = readLe16(raw + 6);
    const uint16_t fps = readLe16(raw + 8);
    return width == kMatrixWidth && height == kMatrixHeight && fps > 0;
}

bool readTbvHeader(File& file, TbvHeader& header)
{
    uint8_t raw[kVideoHeaderBytes];
    if (!readVideoHeader(file, "TBV1", raw)) {
        return false;
    }
    header.width = readLe16(raw + 4);
    header.height = readLe16(raw + 6);
    header.fps = readLe16(raw + 8);
    header.format = readLe16(raw + 10);
    header.frameCount = readLe32(raw + 12);
    return header.format == 0;
}

bool readMjpgHeader(File& file, MjpgHeader& header)
{
    uint8_t raw[kMjpgHeaderBytes];
    if (!readVideoHeader(file, "MJPG", raw)) {
        return false;
    }
    header.width = readLe16(raw + 4);
    header.height = readLe16(raw + 6);
    header.fps = readLe16(raw + 8);
    header.format = readLe16(raw + 10);
    header.frameCount = readLe32(raw + 12);
    return header.format == 0;
}

void videoReadRun()
{
    if (!mediaReadActive || !videoFile || !mediaRing || !mediaReadScratch) {
        return;
    }

    const size_t freeBytes = mediaRingFreeBytes();
    if (freeBytes == 0) {
        return;
    }

    const size_t request = min(freeBytes, kMediaReadChunkBytes);
    int got = 0;
    if (xSemaphoreTake(videoFileMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        if (videoFile) {
            got = videoFile.read(mediaReadScratch, request);
        }
        xSemaphoreGive(videoFileMutex);
    }

    if (got > 0) {
        mediaRingWriteBytes(mediaReadScratch, static_cast<size_t>(got));
    } else {
        mediaReadEof = true;
    }
}

void videoPlaybackStop()
{
    mediaReadActive = false;
    mediaReadEof = false;
    mediaRingReset();

    if (xSemaphoreTake(videoFileMutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
        if (videoFile) {
            videoFile.close();
        }
        xSemaphoreGive(videoFileMutex);
    }
    currentVideo = {};
    currentMjpg = {};
    currentVideoFormat = VideoFormat::None;
    currentVideoFrame = 0;
}

bool videoPlaybackSetup(size_t index)
{
    videoPlaybackStop();
    if (videoFileCount == 0) {
        display->clearScreen();
        return false;
    }

    videoIndex = index % videoFileCount;
    videoFile = SD_MMC.open(videoFiles[videoIndex], FILE_READ);
    if (!videoFile) {
        Serial.printf("[VIDEO] open failed: %s\r\n", videoFiles[videoIndex]);
        videoPlaybackStop();
        return false;
    }

    if (endsWithIgnoreCase(videoFiles[videoIndex], ".mjpg") ||
        endsWithIgnoreCase(videoFiles[videoIndex], ".mjpeg")) {
        if (!readMjpgHeader(videoFile, currentMjpg)) {
            Serial.printf("[VIDEO] bad mjpg: %s\r\n", videoFiles[videoIndex]);
            videoPlaybackStop();
            return false;
        }
        currentVideoFormat = VideoFormat::Mjpg;
        currentVideo.fps = currentMjpg.fps;
        currentVideo.frameCount = currentMjpg.frameCount;
    } else if (readTbvHeader(videoFile, currentVideo)) {
        currentVideoFormat = VideoFormat::Tbv;
    } else {
        Serial.printf("[VIDEO] bad tbv: %s\r\n", videoFiles[videoIndex]);
        videoPlaybackStop();
        return false;
    }

    lastMediaFrameAt = millis();
    mediaRingReset();
    mediaReadEof = false;
    mediaReadActive = mediaRing != nullptr && mediaReadScratch != nullptr;
    Serial.printf("[VIDEO] %s type=%s fps=%u frames=%lu\r\n",
                  videoFiles[videoIndex],
                  currentVideoFormat == VideoFormat::Mjpg ? "MJPG" : "TBV",
                  currentVideo.fps,
                  static_cast<unsigned long>(currentVideo.frameCount));
    return true;
}

void closeVideo()
{
    videoPlaybackStop();
}

bool openVideo(size_t index)
{
    return videoPlaybackSetup(index);
}

bool decodeJpegBuffer(const uint8_t* data, size_t length)
{
    if (xSemaphoreTake(imageCodecMutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return false;
    }
    imageDecodeTarget = frameBuffer;

    const int openResult = jpegDecoder.openRAM(const_cast<uint8_t*>(data),
                                               static_cast<int>(length),
                                               jpegDraw);
    if (!openResult) {
        Serial.printf("[MJPG] jpg open failed err=%d len=%u\r\n",
                      jpegDecoder.getLastError(),
                      static_cast<unsigned>(length));
        imageDecodeTarget = nullptr;
        xSemaphoreGive(imageCodecMutex);
        return false;
    }

    if (jpegDecoder.getWidth() != kMatrixWidth || jpegDecoder.getHeight() != kMatrixHeight) {
        Serial.printf("[MJPG] jpg size mismatch: %dx%d need %ux%u\r\n",
                      jpegDecoder.getWidth(),
                      jpegDecoder.getHeight(),
                      kMatrixWidth,
                      kMatrixHeight);
        jpegDecoder.close();
        imageDecodeTarget = nullptr;
        xSemaphoreGive(imageCodecMutex);
        return false;
    }

    jpegDecoder.setPixelType(kJpegDirectRgb565 ? RGB565_LITTLE_ENDIAN : RGB8888);
    const int decodeResult = jpegDecoder.decode(0, 0, 0);
    jpegDecoder.close();
    imageDecodeTarget = nullptr;
    xSemaphoreGive(imageCodecMutex);
    if (!decodeResult) {
        Serial.printf("[MJPG] jpg decode failed err=%d\r\n", jpegDecoder.getLastError());
        return false;
    }

    drawFrameBuffer();
    return true;
}

void videoPlaybackRun()
{
    if (videoFileCount == 0) {
        return;
    }

    if (!videoFile) {
        videoPlaybackSetup(videoIndex);
        return;
    }

    const uint32_t now = millis();
    const uint32_t frameMs = max<uint32_t>(1, 1000UL / currentVideo.fps);
    if (now - lastMediaFrameAt < frameMs) {
        return;
    }
    lastMediaFrameAt = now;

    if (currentVideoFormat == VideoFormat::Mjpg) {
        uint8_t lenRaw[4];
        if (mediaRingPeekBytes(lenRaw, sizeof(lenRaw)) != sizeof(lenRaw)) {
            if (mediaReadEof) {
                videoPlaybackSetup(videoIndex + 1);
            }
            return;
        }

        const uint32_t jpegLength = readLe32(lenRaw);
        if (jpegLength == 0 || jpegLength > kJpegBufferBytes) {
            Serial.printf("[MJPG] bad frame len=%lu\r\n", static_cast<unsigned long>(jpegLength));
            videoPlaybackSetup(videoIndex + 1);
            return;
        }

        if (mediaRingUsedBytes() < sizeof(lenRaw) + jpegLength) {
            if (mediaReadEof) {
                videoPlaybackSetup(videoIndex + 1);
            }
            return;
        }

        mediaRingReadBytes(lenRaw, sizeof(lenRaw));
        mediaRingReadBytes(jpegBuffer, jpegLength);
        if (!decodeJpegBuffer(jpegBuffer, jpegLength)) {
            videoPlaybackSetup(videoIndex + 1);
            return;
        }
    } else {
        if (mediaRingUsedBytes() < kFrameBytes) {
            if (mediaReadEof) {
                videoPlaybackSetup(videoIndex + 1);
            }
            return;
        }

        mediaRingReadBytes(reinterpret_cast<uint8_t*>(frameBuffer), kFrameBytes);
        drawFrameBuffer();
    }
    ++currentVideoFrame;
    if (currentVideo.frameCount > 0 && currentVideoFrame >= currentVideo.frameCount) {
        videoPlaybackSetup(videoIndex + 1);
    }
}

void updateVideo()
{
    if (playMode == PlayMode::Video && !playbackPaused) {
        videoPlaybackRun();
    }
}

}  // namespace TrainBoardAppInternal
