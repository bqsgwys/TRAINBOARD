#include "trainboard_context.h"
#include "trainboard_app.h"

namespace TrainBoardAppInternal {

void handleButton()
{
    ButtonKey key = ButtonKey::None;
    const ButtonEvent event = updateButton(key);
    if (event == ButtonEvent::None) {
        return;
    }

    if (key == ButtonKey::Mode) {
        switchMode();
        return;
    }

    if (key == ButtonKey::Prev) {
        prevItem();
    } else if (key == ButtonKey::Pause) {
        togglePause();
    } else if (key == ButtonKey::Next) {
        nextItem();
    }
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

    const int got = videoFile.read(reinterpret_cast<uint8_t*>(frameBuffer), kFrameBytes);
    if (got != static_cast<int>(kFrameBytes)) {
        openVideo(videoIndex + 1);
        return;
    }

    drawFrameBuffer();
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
    if (lastMediaFrameAt == 0 || now - lastMediaFrameAt >= kImageHoldMs) {
        showImage(imageIndex + (lastMediaFrameAt == 0 ? 0 : 1));
    }
}

void audioTask(void*)
{
    while (true) {
        if (!audioReady || !audioRing) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }

        const size_t bytesRead = ringReadBytes(audioReadBuffer, kAudioReadBytes);
        audioBytesTotal += static_cast<uint32_t>(bytesRead);
        if (bytesRead == 0) {
            ++audioUnderflows;
            memset(audioReadBuffer, 0, kAudioReadBytes);
        } else if (bytesRead < kAudioReadBytes) {
            ++audioUnderflows;
            memset(audioReadBuffer + bytesRead, 0, kAudioReadBytes - bytesRead);
        }
        const size_t playBytes = kAudioReadBytes;

        size_t bytesWritten = 0;
        const bool playingBeep = beepSamplesRemaining > 0;
        if (playingBeep) {
            fillBeep(audioReadBuffer, playBytes);
        }

        if (audioChannels == 2 && !playingBeep) {
            i2s_write(kAudioPort, audioReadBuffer, playBytes, &bytesWritten, portMAX_DELAY);
        } else {
            const size_t samples = playBytes / sizeof(int16_t);
            const int16_t* in = reinterpret_cast<const int16_t*>(audioReadBuffer);
            for (size_t i = 0; i < samples; ++i) {
                monoExpandBuffer[i * 2 + 0] = in[i];
                monoExpandBuffer[i * 2 + 1] = in[i];
            }
            i2s_write(kAudioPort,
                      monoExpandBuffer,
                      samples * 2 * sizeof(int16_t),
                      &bytesWritten,
                      portMAX_DELAY);
        }
    }
}

void drawAnimationFrame()
{
    static uint16_t x = 0;

    display->fillScreen(cBlack);
    display->fillRect(x, 0, 5, kMatrixHeight, cWhite);

    x = (x + 1) % kMatrixWidth;
}

void trainboardSetupImpl()
{
    delay(5000);
    Serial.begin(115200);
    const uint32_t start = millis();
    while (!Serial && millis() - start < 2000) {
        delay(10);
    }

    Serial.println();
    Serial.println("TRAINBOARD media player");
    pinMode(TrainBoard::Buttons::ANALOG_BUTTON, INPUT);
    analogReadResolution(12);
    analogSetPinAttenuation(TrainBoard::Buttons::ANALOG_BUTTON, ADC_11db);

    const bool sdReady = mountSdCard();
    if (sdReady && kRunSdBenchmarkOnBoot) {
        runSdBenchmark();
    }

    initDisplay();
    frameBuffer = static_cast<uint16_t*>(psramFound() ? ps_malloc(kFrameBytes) : malloc(kFrameBytes));
    if (!frameBuffer) {
        Serial.printf("[MEDIA] frame buffer alloc failed: %u bytes\r\n",
                      static_cast<unsigned>(kFrameBytes));
        while (true) {
            delay(1000);
        }
    }

    if (sdReady) {
        scanMediaDir(kVideoDir, videoFiles, videoFileCount, true);
        scanMediaDir(kImageDir, imageFiles, imageFileCount, false);
    }

    bool audioPrepared = false;
    if (sdReady) {
        audioPrepared = kUseMp3Audio ? prepareMp3Buffer() : prepareWavBuffer();
    }
    if (audioPrepared) {
        audioReady = initAudio(audioSampleRate);
    } else {
        audioSampleRate = 44100;
        audioChannels = 1;
        if (allocateAudioRing()) {
            audioReady = initAudio(audioSampleRate);
            Serial.println("[AUDIO] no media audio, beep-only mode");
        }
    }

    if (audioReady) {
        if (audioPrepared) {
            const BaseType_t created = xTaskCreatePinnedToCore(kUseMp3Audio ? mp3DecodeTask : sdReadTask,
                                                               kUseMp3Audio ? "mp3_audio" : "sd_audio",
                                                               kUseMp3Audio ? 32768 : 8192,
                                                               nullptr,
                                                               4,
                                                               &sdTaskHandle,
                                                               0);
            if (created != pdPASS) {
                Serial.println("[AUDIO] decode task create failed");
            }
        }

        const BaseType_t audioCreated = xTaskCreatePinnedToCore(audioTask,
                                                                "audio",
                                                                8192,
                                                                nullptr,
                                                                5,
                                                                &audioTaskHandle,
                                                                0);
        if (audioCreated != pdPASS) {
            Serial.println("[AUDIO] i2s task create failed");
        }
    }

    Serial.printf("[RUN] display=%ux%u fps=%u audio=%s\r\n",
                  kMatrixWidth,
                  kMatrixHeight,
                  1000 / kFrameMs,
                  audioReady ? "OK" : "OFF");
    if (audioReady) {
        Serial.printf("[AUDIO] buffer=%u/%u bytes\r\n",
                      static_cast<unsigned>(ringUsedBytes()),
                      static_cast<unsigned>(kAudioRingBytes));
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

void trainboardLoopImpl()
{
    static uint32_t lastAudioStat = 0;
    static uint32_t lastSdBytes = 0;
    static uint32_t lastAudioBytes = 0;
    const uint32_t now = millis();

    handleButton();
    updateVideo();
    updateImage();

    if (audioReady && now - lastAudioStat >= 2000) {
        const uint32_t elapsed = now - lastAudioStat;
        lastAudioStat = now;
        const uint32_t sdBytes = sdBytesTotal;
        const uint32_t audioBytes = audioBytesTotal;
        const uint32_t sdRate = (sdBytes - lastSdBytes) * 1000UL / elapsed;
        const uint32_t audioRate = (audioBytes - lastAudioBytes) * 1000UL / elapsed;
        lastSdBytes = sdBytes;
        lastAudioBytes = audioBytes;
        Serial.printf("[AUDIO] port=%d buffer=%u/%u underflow=%lu sd_retry=%lu sd=%luB/s audio=%luB/s\r\n",
                      static_cast<int>(kAudioPort),
                      static_cast<unsigned>(ringUsedBytes()),
                      static_cast<unsigned>(kAudioRingBytes),
                      static_cast<unsigned long>(audioUnderflows),
                      static_cast<unsigned long>(sdReadRetries),
                      static_cast<unsigned long>(sdRate),
                      static_cast<unsigned long>(audioRate));
    }
    delay(1);
}

}  // namespace TrainBoardAppInternal
