#include "trainboard_context.h"

namespace TrainBoardAppInternal {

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

int pngDraw(PNGDRAW* draw)
{
    if (draw->y < 0 || draw->y >= kMatrixHeight) {
        return 1;
    }

    uint16_t* row = frameBuffer + draw->y * kMatrixWidth;
    pngDecoder.getLineAsRGB565(draw, row, PNG_RGB565_LITTLE_ENDIAN, 0x00000000);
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
                if (endsWithIgnoreCase(name, ".tbv")) {
                    addMediaFile(files, count, dirPath, name);
                }
            } else {
                if (endsWithIgnoreCase(name, ".565") ||
                    endsWithIgnoreCase(name, ".rgb565") ||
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

void drawFrameBuffer()
{
    display->drawRGBBitmap(0, 0, frameBuffer, kMatrixWidth, kMatrixHeight);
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

    drawFrameBuffer();
    return true;
}

void closeVideo()
{
    if (videoFile) {
        videoFile.close();
    }
    currentVideo = {};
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
    if (!videoFile || !readTbvHeader(videoFile, currentVideo)) {
        Serial.printf("[VIDEO] open failed: %s\r\n", videoFiles[videoIndex]);
        closeVideo();
        return false;
    }

    lastMediaFrameAt = millis();
    Serial.printf("[VIDEO] %s fps=%u frames=%lu\r\n",
                  videoFiles[videoIndex],
                  currentVideo.fps,
                  static_cast<unsigned long>(currentVideo.frameCount));
    return true;
}

bool showImage(size_t index)
{
    if (imageFileCount == 0) {
        display->clearScreen();
        return false;
    }

    imageIndex = index % imageFileCount;
    if (endsWithIgnoreCase(imageFiles[imageIndex], ".png")) {
        if (!showPngImage(imageFiles[imageIndex])) {
            return false;
        }
        lastMediaFrameAt = millis();
        Serial.printf("[IMAGE] %s\r\n", imageFiles[imageIndex]);
        return true;
    }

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

    drawFrameBuffer();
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
        showImage(imageIndex);
    }
}

void nextItem()
{
    if (playMode == PlayMode::Video && videoFileCount > 0) {
        openVideo(videoIndex + 1);
    } else if (playMode == PlayMode::Image && imageFileCount > 0) {
        showImage(imageIndex + 1);
    }
    startBeep(880);
}

void prevItem()
{
    if (playMode == PlayMode::Video && videoFileCount > 0) {
        openVideo((videoIndex + videoFileCount - 1) % videoFileCount);
    } else if (playMode == PlayMode::Image && imageFileCount > 0) {
        showImage((imageIndex + imageFileCount - 1) % imageFileCount);
    }
    startBeep(440);
}

void togglePause()
{
    playbackPaused = !playbackPaused;
    startBeep(660);
    Serial.printf("[MEDIA] %s\r\n", playbackPaused ? "pause" : "play");
}

}  // namespace TrainBoardAppInternal
