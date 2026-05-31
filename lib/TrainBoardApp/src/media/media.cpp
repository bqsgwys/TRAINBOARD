#include "../audio/audio.h"
#include "../common/task_config.h"
#include "../common/utils.h"
#include "../log/log.h"
#include "../display/display.h"
#include "media.h"

namespace TrainBoardAppInternal {

PNG pngDecoder;
JPEGDEC jpegDecoder;
File imageDecodeFile;
uint16_t* frameBuffer = nullptr;
uint16_t* transitionBuffer = nullptr;
uint8_t* jpegBuffer = nullptr;
char videoFiles[kMaxMediaFiles][kMaxPathLength];
char imageFiles[kMaxMediaFiles][kMaxPathLength];
size_t videoFileCount = 0;
size_t imageFileCount = 0;
size_t videoIndex = 0;
size_t imageIndex = 0;
PlayMode playMode = PlayMode::Video;
bool playbackPaused = false;
bool imageSlideshowEnabled = false;
File videoFile;
TbvHeader currentVideo;
MjpgHeader currentMjpg;
VideoFormat currentVideoFormat = VideoFormat::None;
uint32_t currentVideoFrame = 0;
uint32_t lastMediaFrameAt = 0;
TaskHandle_t mediaTaskHandle = nullptr;

void mediaSetup(bool sdReady)
{
    frameBuffer = static_cast<uint16_t*>(malloc(kFrameBytes));
    if (!frameBuffer && psramFound()) {
        frameBuffer = static_cast<uint16_t*>(ps_malloc(kFrameBytes));
    }
    if (!frameBuffer) {
        Serial.printf("[MEDIA] frame buffer alloc failed: %u bytes\r\n",
                      static_cast<unsigned>(kFrameBytes));
        while (true) {
            delay(1000);
        }
    }

    transitionBuffer = static_cast<uint16_t*>(malloc(kFrameBytes));
    if (!transitionBuffer && psramFound()) {
        transitionBuffer = static_cast<uint16_t*>(ps_malloc(kFrameBytes));
    }
    if (!transitionBuffer) {
        Serial.printf("[MEDIA] transition buffer alloc failed: %u bytes\r\n",
                      static_cast<unsigned>(kFrameBytes));
    }

    jpegBuffer = static_cast<uint8_t*>(psramFound() ? ps_malloc(kJpegBufferBytes) : malloc(kJpegBufferBytes));
    if (!jpegBuffer) {
        Serial.printf("[MEDIA] jpeg buffer alloc failed: %u bytes\r\n",
                      static_cast<unsigned>(kJpegBufferBytes));
        while (true) {
            delay(1000);
        }
    }

    if (sdReady) {
        scanMediaDir(kVideoDir, videoFiles, videoFileCount, true);
        scanMediaDir(kImageDir, imageFiles, imageFileCount, false);
    }

    if (videoFileCount > 0) {
        playMode = PlayMode::Video;
        openVideo(0);
    } else if (imageFileCount > 0) {
        playMode = PlayMode::Image;
        showImage(0);
    } else {
        display->fillScreen(cBlack);
        Serial.println("[MEDIA] no files in /videos or /images");
    }
}

void mediaStartTask()
{
    const BaseType_t created = xTaskCreatePinnedToCore(mediaTask,
                                                       "animation",
                                                       8192,
                                                       nullptr,
                                                       kPriorityRealtime,
                                                       &mediaTaskHandle,
                                                       kCoreAnimation);
    if (created != pdPASS) {
        mediaTaskHandle = nullptr;
        Serial.println("[MEDIA] animation task create failed");
    }
}

void mediaTask(void*)
{
    while (true) {
        mediaRun();
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

void mediaRun()
{
    updateVideo();
    updateImage();
}

void* pngOpen(const char* filename, int32_t* size)
{
    imageDecodeFile = SD_MMC.open(filename, FILE_READ);
    if (!imageDecodeFile) {
        *size = 0;
        return nullptr;
    }

    *size = static_cast<int32_t>(imageDecodeFile.size());
    return &imageDecodeFile;
}

void pngClose(void*)
{
    if (imageDecodeFile) {
        imageDecodeFile.close();
    }
}

int32_t pngRead(PNGFILE*, uint8_t* buffer, int32_t length)
{
    if (!imageDecodeFile) {
        return 0;
    }
    return imageDecodeFile.read(buffer, length);
}

int32_t pngSeek(PNGFILE*, int32_t position)
{
    if (!imageDecodeFile) {
        return 0;
    }
    return imageDecodeFile.seek(position);
}

void* jpegOpen(const char* filename, int32_t* size)
{
    imageDecodeFile = SD_MMC.open(filename, FILE_READ);
    if (!imageDecodeFile) {
        *size = 0;
        return nullptr;
    }

    *size = static_cast<int32_t>(imageDecodeFile.size());
    return &imageDecodeFile;
}

void jpegClose(void*)
{
    if (imageDecodeFile) {
        imageDecodeFile.close();
    }
}

int32_t jpegRead(JPEGFILE*, uint8_t* buffer, int32_t length)
{
    if (!imageDecodeFile) {
        return 0;
    }
    return imageDecodeFile.read(buffer, length);
}

int32_t jpegSeek(JPEGFILE*, int32_t position)
{
    if (!imageDecodeFile) {
        return 0;
    }
    return imageDecodeFile.seek(position);
}

int pngDraw(PNGDRAW* draw)
{
    if (draw->y < 0 || draw->y >= kMatrixHeight) {
        return 1;
    }

    uint16_t* row = frameBuffer + draw->y * kMatrixWidth;
    pngDecoder.getLineAsRGB565(draw, row, PNG_RGB565_LITTLE_ENDIAN, 0x00000000);
    return 1;
}

inline uint16_t jpegPixelToPanel565(uint32_t pixel)
{
    const uint8_t r = pixel & 0xff;
    const uint8_t b = (pixel >> 8) & 0xff;
    const uint8_t g = (pixel >> 16) & 0xff;
    return static_cast<uint16_t>(((r & 0xf8) << 8) |
                                 ((g & 0xfc) << 3) |
                                 (b >> 3));
}

inline uint16_t swapGreenBlue565(uint16_t color)
{
    const uint16_t r = color & 0xf800;
    const uint16_t g = (color >> 5) & 0x003f;
    const uint16_t b = color & 0x001f;
    const uint16_t newG = static_cast<uint16_t>((b << 1) | (b >> 4));
    const uint16_t newB = static_cast<uint16_t>(g >> 1);
    return static_cast<uint16_t>(r | (newG << 5) | newB);
}

int jpegDraw(JPEGDRAW* draw)
{
    if (draw->y >= kMatrixHeight || draw->x >= kMatrixWidth) {
        return 1;
    }

    const int copyWidth = min(draw->iWidthUsed, static_cast<int>(kMatrixWidth) - draw->x);
    const int copyHeight = min(draw->iHeight, static_cast<int>(kMatrixHeight) - draw->y);
    for (int row = 0; row < copyHeight; ++row) {
        uint16_t* dst = frameBuffer + (draw->y + row) * kMatrixWidth + draw->x;
        if (draw->iBpp == 32) {
            const uint32_t* src = reinterpret_cast<const uint32_t*>(draw->pPixels) + row * draw->iWidth;
            for (int col = 0; col < copyWidth; ++col) {
                dst[col] = jpegPixelToPanel565(src[col]);
            }
        } else {
            const uint16_t* src = draw->pPixels + row * draw->iWidth;
            if (kJpegSwapGreenBlue) {
                for (int col = 0; col < copyWidth; ++col) {
                    dst[col] = swapGreenBlue565(src[col]);
                }
            } else {
                memcpy(dst, src, copyWidth * sizeof(uint16_t));
            }
        }
    }
    return 1;
}


void addMediaFile(char files[][kMaxPathLength], size_t& count, const char* dirPath, const char* name)
{
    if (count >= kMaxMediaFiles) {
        return;
    }

    if (name[0] == '/') {
        snprintf(files[count], kMaxPathLength, "%s", name);
    } else {
        snprintf(files[count], kMaxPathLength, "%s/%s", dirPath, name);
    }
    ++count;
}

void scanMediaDir(const char* dirPath, char files[][kMaxPathLength], size_t& count, bool videos)
{
    count = 0;
    File dir = SD_MMC.open(dirPath);
    if (!dir || !dir.isDirectory()) {
        Serial.printf("[MEDIA] missing dir: %s\r\n", dirPath);
        return;
    }

    while (true) {
        File entry = dir.openNextFile();
        if (!entry) {
            break;
        }
        if (!entry.isDirectory()) {
            const char* name = entry.name();
            if (videos) {
                if (endsWithIgnoreCase(name, ".tbv") ||
                    endsWithIgnoreCase(name, ".mjpg") ||
                    endsWithIgnoreCase(name, ".mjpeg")) {
                    addMediaFile(files, count, dirPath, name);
                }
            } else {
                if (endsWithIgnoreCase(name, ".565") ||
                    endsWithIgnoreCase(name, ".rgb565") ||
                    endsWithIgnoreCase(name, ".jpg") ||
                    endsWithIgnoreCase(name, ".jpeg") ||
                    endsWithIgnoreCase(name, ".png") ||
                    endsWithIgnoreCase(name, ".tbv")) {
                    addMediaFile(files, count, dirPath, name);
                }
            }
        }
        entry.close();
    }
    dir.close();

    Serial.printf("[MEDIA] %s count=%u\r\n", dirPath, static_cast<unsigned>(count));
}

bool readTbvHeader(File& file, TbvHeader& header)
{
    uint8_t raw[kVideoHeaderBytes];
    if (file.read(raw, sizeof(raw)) != sizeof(raw)) {
        return false;
    }
    if (memcmp(raw, "TBV1", 4) != 0) {
        return false;
    }

    header.width = readLe16(raw + 4);
    header.height = readLe16(raw + 6);
    header.fps = readLe16(raw + 8);
    header.format = readLe16(raw + 10);
    header.frameCount = readLe32(raw + 12);
    return header.width == kMatrixWidth &&
           header.height == kMatrixHeight &&
           header.format == 0 &&
           header.fps > 0;
}

bool readMjpgHeader(File& file, MjpgHeader& header)
{
    uint8_t raw[kMjpgHeaderBytes];
    if (file.read(raw, sizeof(raw)) != sizeof(raw)) {
        return false;
    }
    if (memcmp(raw, "MJPG", 4) != 0) {
        return false;
    }

    header.width = readLe16(raw + 4);
    header.height = readLe16(raw + 6);
    header.fps = readLe16(raw + 8);
    header.format = readLe16(raw + 10);
    header.frameCount = readLe32(raw + 12);
    return header.width == kMatrixWidth &&
           header.height == kMatrixHeight &&
           header.format == 0 &&
           header.fps > 0;
}

void drawFrameBuffer()
{
    display->drawRGBBitmap(0, 0, frameBuffer, kMatrixWidth, kMatrixHeight);
}

void drawRowSpan(int16_t y, const uint16_t* rows, uint16_t rowCount)
{
    if (rowCount == 0) {
        return;
    }
    display->drawRGBBitmap(0, y, rows, kMatrixWidth, rowCount);
}

void drawVerticalTransition(const uint16_t* fromFrame, const uint16_t* toFrame, int8_t direction)
{
    if (!fromFrame || !toFrame || direction == 0) {
        drawFrameBuffer();
        return;
    }

    for (uint16_t offset = 0; offset <= kMatrixHeight; offset += kTransitionStepRows) {
        display->fillScreen(cBlack);
        if (direction > 0) {
            drawRowSpan(0,
                        fromFrame + offset * kMatrixWidth,
                        kMatrixHeight - offset);
            drawRowSpan(kMatrixHeight - offset,
                        toFrame,
                        offset);
        } else {
            drawRowSpan(offset,
                        fromFrame,
                        kMatrixHeight - offset);
            drawRowSpan(0,
                        toFrame + (kMatrixHeight - offset) * kMatrixWidth,
                        offset);
        }
        delay(kTransitionFrameMs);
    }
    drawFrameBuffer();
}

bool showPngImage(const char* path)
{
    memset(frameBuffer, 0, kFrameBytes);

    const int openResult = pngDecoder.open(path, pngOpen, pngClose, pngRead, pngSeek, pngDraw);
    if (openResult != PNG_SUCCESS) {
        Serial.printf("[IMAGE] png open failed: %s err=%d\r\n", path, openResult);
        pngDecoder.close();
        return false;
    }

    if (pngDecoder.getWidth() != kMatrixWidth || pngDecoder.getHeight() != kMatrixHeight) {
        Serial.printf("[IMAGE] png size mismatch: %s %dx%d need %ux%u\r\n",
                      path,
                      pngDecoder.getWidth(),
                      pngDecoder.getHeight(),
                      kMatrixWidth,
                      kMatrixHeight);
        pngDecoder.close();
        return false;
    }

    const int decodeResult = pngDecoder.decode(nullptr, PNG_FAST_PALETTE);
    pngDecoder.close();
    if (decodeResult != PNG_SUCCESS) {
        Serial.printf("[IMAGE] png decode failed: %s err=%d\r\n", path, decodeResult);
        return false;
    }

    return true;
}

bool showJpegImage(const char* path)
{
    const int openResult = jpegDecoder.open(path, jpegOpen, jpegClose, jpegRead, jpegSeek, jpegDraw);
    if (!openResult) {
        Serial.printf("[IMAGE] jpg decoder open failed: %s err=%d\r\n",
                      path,
                      jpegDecoder.getLastError());
        return false;
    }

    if (jpegDecoder.getWidth() != kMatrixWidth || jpegDecoder.getHeight() != kMatrixHeight) {
        Serial.printf("[IMAGE] jpg size mismatch: %s %dx%d need %ux%u\r\n",
                      path,
                      jpegDecoder.getWidth(),
                      jpegDecoder.getHeight(),
                      kMatrixWidth,
                      kMatrixHeight);
        jpegDecoder.close();
        return false;
    }

    jpegDecoder.setPixelType(kJpegDirectRgb565 ? RGB565_LITTLE_ENDIAN : RGB8888);
    const int decodeResult = jpegDecoder.decode(0, 0, 0);
    jpegDecoder.close();
    if (!decodeResult) {
        Serial.printf("[IMAGE] jpg decode failed: %s err=%d\r\n",
                      path,
                      jpegDecoder.getLastError());
        return false;
    }

    return true;
}

bool decodeJpegBuffer(const uint8_t* data, size_t length)
{
    const int openResult = jpegDecoder.openRAM(const_cast<uint8_t*>(data),
                                               static_cast<int>(length),
                                               jpegDraw);
    if (!openResult) {
        Serial.printf("[MJPG] jpg open failed err=%d len=%u\r\n",
                      jpegDecoder.getLastError(),
                      static_cast<unsigned>(length));
        return false;
    }

    if (jpegDecoder.getWidth() != kMatrixWidth || jpegDecoder.getHeight() != kMatrixHeight) {
        Serial.printf("[MJPG] jpg size mismatch: %dx%d need %ux%u\r\n",
                      jpegDecoder.getWidth(),
                      jpegDecoder.getHeight(),
                      kMatrixWidth,
                      kMatrixHeight);
        jpegDecoder.close();
        return false;
    }

    jpegDecoder.setPixelType(kJpegDirectRgb565 ? RGB565_LITTLE_ENDIAN : RGB8888);
    const int decodeResult = jpegDecoder.decode(0, 0, 0);
    jpegDecoder.close();
    if (!decodeResult) {
        Serial.printf("[MJPG] jpg decode failed err=%d\r\n", jpegDecoder.getLastError());
        return false;
    }

    drawFrameBuffer();
    return true;
}

void closeVideo()
{
    if (videoFile) {
        videoFile.close();
    }
    currentVideo = {};
    currentMjpg = {};
    currentVideoFormat = VideoFormat::None;
    currentVideoFrame = 0;
}

bool openVideo(size_t index)
{
    closeVideo();
    if (videoFileCount == 0) {
        display->clearScreen();
        return false;
    }

    videoIndex = index % videoFileCount;
    videoFile = SD_MMC.open(videoFiles[videoIndex], FILE_READ);
    if (!videoFile) {
        Serial.printf("[VIDEO] open failed: %s\r\n", videoFiles[videoIndex]);
        closeVideo();
        return false;
    }

    if (endsWithIgnoreCase(videoFiles[videoIndex], ".mjpg") ||
        endsWithIgnoreCase(videoFiles[videoIndex], ".mjpeg")) {
        if (!readMjpgHeader(videoFile, currentMjpg)) {
            Serial.printf("[VIDEO] bad mjpg: %s\r\n", videoFiles[videoIndex]);
            closeVideo();
            return false;
        }
        currentVideoFormat = VideoFormat::Mjpg;
        currentVideo.fps = currentMjpg.fps;
        currentVideo.frameCount = currentMjpg.frameCount;
    } else if (readTbvHeader(videoFile, currentVideo)) {
        currentVideoFormat = VideoFormat::Tbv;
    } else {
        Serial.printf("[VIDEO] bad tbv: %s\r\n", videoFiles[videoIndex]);
        closeVideo();
        return false;
    }

    lastMediaFrameAt = millis();
    Serial.printf("[VIDEO] %s type=%s fps=%u frames=%lu\r\n",
                  videoFiles[videoIndex],
                  currentVideoFormat == VideoFormat::Mjpg ? "MJPG" : "TBV",
                  currentVideo.fps,
                  static_cast<unsigned long>(currentVideo.frameCount));
    return true;
}

bool showImage(size_t index, int8_t transitionDirection)
{
    if (imageFileCount == 0) {
        display->clearScreen();
        return false;
    }

    const bool animate = transitionDirection != 0 && transitionBuffer != nullptr;
    if (animate) {
        memcpy(transitionBuffer, frameBuffer, kFrameBytes);
    }

    imageIndex = index % imageFileCount;
    if (endsWithIgnoreCase(imageFiles[imageIndex], ".png")) {
        if (!showPngImage(imageFiles[imageIndex])) {
            return false;
        }
    } else if (endsWithIgnoreCase(imageFiles[imageIndex], ".jpg") ||
               endsWithIgnoreCase(imageFiles[imageIndex], ".jpeg")) {
        if (!showJpegImage(imageFiles[imageIndex])) {
            return false;
        }
    } else {
        File file = SD_MMC.open(imageFiles[imageIndex], FILE_READ);
        if (!file) {
            Serial.printf("[IMAGE] open failed: %s\r\n", imageFiles[imageIndex]);
            return false;
        }

        if (endsWithIgnoreCase(imageFiles[imageIndex], ".tbv")) {
            TbvHeader header;
            if (!readTbvHeader(file, header)) {
                file.close();
                Serial.printf("[IMAGE] bad tbv: %s\r\n", imageFiles[imageIndex]);
                return false;
            }
        }

        const int got = file.read(reinterpret_cast<uint8_t*>(frameBuffer), kFrameBytes);
        file.close();
        if (got != static_cast<int>(kFrameBytes)) {
            Serial.printf("[IMAGE] short read: %s\r\n", imageFiles[imageIndex]);
            return false;
        }
    }

    if (animate) {
        drawVerticalTransition(transitionBuffer, frameBuffer, transitionDirection);
    } else {
        drawFrameBuffer();
    }
    lastMediaFrameAt = millis();
    Serial.printf("[IMAGE] %s\r\n", imageFiles[imageIndex]);
    return true;
}

void switchMode()
{
    closeVideo();
    playMode = (playMode == PlayMode::Video) ? PlayMode::Image : PlayMode::Video;
    playbackPaused = false;
    lastMediaFrameAt = 0;
    startBeep(1200);
    Serial.printf("[MODE] %s\r\n", playMode == PlayMode::Video ? "video" : "image");
    if (playMode == PlayMode::Video) {
        openVideo(videoIndex);
    } else {
        showImage(imageIndex, 1);
    }
}

void nextItem()
{
    if (playMode == PlayMode::Video && videoFileCount > 0) {
        openVideo(videoIndex + 1);
    } else if (playMode == PlayMode::Image && imageFileCount > 0) {
        showImage(imageIndex + 1, 1);
    }
    startBeep(880);
}

void prevItem()
{
    if (playMode == PlayMode::Video && videoFileCount > 0) {
        openVideo((videoIndex + videoFileCount - 1) % videoFileCount);
    } else if (playMode == PlayMode::Image && imageFileCount > 0) {
        showImage((imageIndex + imageFileCount - 1) % imageFileCount, -1);
    }
    startBeep(440);
}

void togglePause()
{
    playbackPaused = !playbackPaused;
    startBeep(660);
    Serial.printf("[MEDIA] %s\r\n", playbackPaused ? "pause" : "play");
}

void toggleImageSlideshow()
{
    imageSlideshowEnabled = !imageSlideshowEnabled;
    lastMediaFrameAt = millis();
    startBeep(imageSlideshowEnabled ? 1400 : 520);
    Serial.printf("[IMAGE] slideshow %s\r\n", imageSlideshowEnabled ? "ON" : "OFF");
}

void updateVideo()
{
    if (playMode != PlayMode::Video || playbackPaused || videoFileCount == 0) {
        return;
    }

    if (!videoFile) {
        openVideo(videoIndex);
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
        if (videoFile.read(lenRaw, sizeof(lenRaw)) != sizeof(lenRaw)) {
            openVideo(videoIndex + 1);
            return;
        }

        const uint32_t jpegLength = readLe32(lenRaw);
        if (jpegLength == 0 || jpegLength > kJpegBufferBytes) {
            Serial.printf("[MJPG] bad frame len=%lu\r\n", static_cast<unsigned long>(jpegLength));
            openVideo(videoIndex + 1);
            return;
        }

        const int got = videoFile.read(jpegBuffer, jpegLength);
        if (got != static_cast<int>(jpegLength)) {
            openVideo(videoIndex + 1);
            return;
        }

        if (!decodeJpegBuffer(jpegBuffer, jpegLength)) {
            openVideo(videoIndex + 1);
            return;
        }
    } else {
        const int got = videoFile.read(reinterpret_cast<uint8_t*>(frameBuffer), kFrameBytes);
        if (got != static_cast<int>(kFrameBytes)) {
            openVideo(videoIndex + 1);
            return;
        }

        drawFrameBuffer();
    }
    ++currentVideoFrame;
    if (currentVideo.frameCount > 0 && currentVideoFrame >= currentVideo.frameCount) {
        openVideo(videoIndex + 1);
    }
}

void updateImage()
{
    if (playMode != PlayMode::Image || playbackPaused || imageFileCount == 0) {
        return;
    }

    const uint32_t now = millis();
    if (lastMediaFrameAt == 0) {
        showImage(imageIndex);
    } else if (imageSlideshowEnabled && now - lastMediaFrameAt >= kImageHoldMs) {
        showImage(imageIndex + 1, 1);
    }
}

}  // namespace TrainBoardAppInternal
