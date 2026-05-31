#include "app.h"
#include "audio/audio.h"
#include "buffers/buffers.h"
#include "buttons/buttons.h"
#include "common/task_config.h"
#include "common/utils.h"
#include "display/display.h"
#include "image/image.h"
#include "log/log.h"
#include "storage/storage.h"
#include "video/video.h"

#include <SD_MMC.h>

namespace TrainBoardAppInternal {

char videoFiles[kMaxMediaFiles][kMaxPathLength];
char imageFiles[kMaxMediaFiles][kMaxPathLength];
size_t videoFileCount = 0;
size_t imageFileCount = 0;
PlayMode playMode = PlayMode::Video;
bool playbackPaused = false;
uint32_t lastMediaFrameAt = 0;
TaskHandle_t playbackTaskHandle = nullptr;
TaskHandle_t playbackReadTaskHandle = nullptr;

void playbackSetup(bool sdReady)
{
    buffersSetup();
    videoPlaybackResourcesSetup();
    imagePlaybackResourcesSetup();

    if (sdReady) {
        scanMediaDir(kVideoDir, videoFiles, videoFileCount, true);
        scanMediaDir(kImageDir, imageFiles, imageFileCount, false);
    }

    if (videoFileCount > 0) {
        playMode = PlayMode::Video;
        videoPlaybackSetup(0);
    } else if (imageFileCount > 0) {
        playMode = PlayMode::Image;
        imagePlaybackSetup(0);
    } else {
        display->fillScreen(cBlack);
        Serial.println("[PLAYBACK] no files in /videos or /images");
    }
}

void playbackStartTasks()
{
    const BaseType_t readCreated = xTaskCreate(playbackReadTask,
                                               "playback_read",
                                               8192,
                                               nullptr,
                                               kPriorityAudioDecode,
                                               &playbackReadTaskHandle);
    if (readCreated != pdPASS) {
        playbackReadTaskHandle = nullptr;
        Serial.println("[PLAYBACK] read task create failed");
    }

    const BaseType_t created = xTaskCreatePinnedToCore(playbackTask,
                                                       "animation",
                                                       8192,
                                                       nullptr,
                                                       kPriorityRealtime,
                                                       &playbackTaskHandle,
                                                       kCoreAnimation);
    if (created != pdPASS) {
        playbackTaskHandle = nullptr;
        Serial.println("[PLAYBACK] animation task create failed");
    }
}

void playbackTask(void*)
{
    while (true) {
        playbackRun();
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

void playbackReadTask(void*)
{
    while (true) {
        videoReadRun();
        imagePreloadRun();
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}

void playbackRun()
{
    if (playbackPaused) {
        return;
    }

    if (playMode == PlayMode::Video) {
        videoPlaybackRun();
    } else {
        imagePlaybackRun();
    }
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
        Serial.printf("[PLAYBACK] missing dir: %s\r\n", dirPath);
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

    Serial.printf("[PLAYBACK] %s count=%u\r\n", dirPath, static_cast<unsigned>(count));
}

void switchMode()
{
    if (playMode == PlayMode::Video) {
        videoPlaybackStop();
        playMode = PlayMode::Image;
    } else {
        imagePlaybackStop();
        playMode = PlayMode::Video;
    }
    playbackPaused = false;
    lastMediaFrameAt = 0;
    startBeep(1200);
    Serial.printf("[MODE] %s\r\n", playMode == PlayMode::Video ? "video" : "image");
    if (playMode == PlayMode::Video) {
        videoPlaybackSetup(videoIndex);
    } else {
        imagePlaybackSetup(imageIndex, 1);
    }
}

void nextItem()
{
    if (playMode == PlayMode::Video && videoFileCount > 0) {
        videoPlaybackSetup(videoIndex + 1);
    } else if (playMode == PlayMode::Image && imageFileCount > 0) {
        imagePlaybackSetup(imageIndex + 1, 1);
    }
    startBeep(880);
}

void prevItem()
{
    if (playMode == PlayMode::Video && videoFileCount > 0) {
        videoPlaybackSetup((videoIndex + videoFileCount - 1) % videoFileCount);
    } else if (playMode == PlayMode::Image && imageFileCount > 0) {
        imagePlaybackSetup((imageIndex + imageFileCount - 1) % imageFileCount, -1);
    }
    startBeep(440);
}

void togglePause()
{
    playbackPaused = !playbackPaused;
    startBeep(660);
    Serial.printf("[PLAYBACK] %s\r\n", playbackPaused ? "pause" : "play");
}

}  // namespace TrainBoardAppInternal

void trainboardSetup()
{
    TrainBoardAppInternal::Serial.begin(115200);
    const uint32_t start = millis();
    while (!TrainBoardAppInternal::Serial && millis() - start < 2000) {
        delay(10);
    }

    TrainBoardAppInternal::Serial.println();
    TrainBoardAppInternal::Serial.println("TRAINBOARD media player");

    TrainBoardAppInternal::buttonsSetup();
    const bool sdReady = TrainBoardAppInternal::storageSetup();
    TrainBoardAppInternal::displaySetup();
    TrainBoardAppInternal::playbackSetup(sdReady);
    TrainBoardAppInternal::audioSetup(sdReady);
    TrainBoardAppInternal::buttonsStartTask();
    TrainBoardAppInternal::playbackStartTasks();

    TrainBoardAppInternal::Serial.printf("[RUN] display=%ux%u fps=%u audio=%s\r\n",
                                         TrainBoardAppInternal::kMatrixWidth,
                                         TrainBoardAppInternal::kMatrixHeight,
                                         1000 / TrainBoardAppInternal::kFrameMs,
                                         TrainBoardAppInternal::kAudioEnabled ?
                                             (TrainBoardAppInternal::audioReady ? "OK" : "OFF") :
                                             "DISABLED");
    if (TrainBoardAppInternal::audioReady) {
        TrainBoardAppInternal::Serial.printf("[AUDIO] buffer=%u/%u bytes output=%s\r\n",
                                             static_cast<unsigned>(TrainBoardAppInternal::ringUsedBytes()),
                                             static_cast<unsigned>(TrainBoardAppInternal::kAudioRingBytes),
                                             TrainBoardAppInternal::audioOutputEnabled ? "ON" : "OFF");
    }
}

void trainboardLoop()
{
    vTaskDelete(nullptr);
}
