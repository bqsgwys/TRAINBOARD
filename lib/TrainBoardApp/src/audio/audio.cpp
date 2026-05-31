#define MINIMP3_IMPLEMENTATION
#include <minimp3.h>

#include "../../../../include/trainboard_pins.h"
#include "../common/task_config.h"
#include "../common/utils.h"
#include "../log/log.h"
#include "audio.h"

namespace TrainBoardAppInternal {

uint8_t audioReadBuffer[kAudioReadBytes];
uint8_t sdReadBuffer[kSdReadBytes];
int16_t monoExpandBuffer[kAudioReadBytes];
mp3d_sample_t mp3PcmBuffer[MINIMP3_MAX_SAMPLES_PER_FRAME];
mp3dec_t mp3ProbeDecoder;
mp3dec_t mp3StreamDecoder;
mp3dec_frame_info_t mp3FrameInfo;
uint8_t* audioRing = nullptr;
uint8_t* mp3InputBuffer = nullptr;
size_t ringRead = 0;
size_t ringWrite = 0;
size_t ringUsed = 0;
portMUX_TYPE ringMux = portMUX_INITIALIZER_UNLOCKED;
WavInfo wav;
uint16_t audioChannels = 0;
uint32_t audioSampleRate = 0;
bool audioReady = false;
volatile bool audioOutputEnabled = false;
bool i2sInstalled = false;
TaskHandle_t audioTaskHandle = nullptr;
TaskHandle_t sdTaskHandle = nullptr;
TaskHandle_t logTaskHandle = nullptr;
volatile uint32_t audioUnderflows = 0;
volatile uint32_t sdReadRetries = 0;
volatile uint32_t sdBytesTotal = 0;
volatile uint32_t audioBytesTotal = 0;
volatile uint32_t beepSamplesRemaining = 0;
volatile uint32_t beepHalfPeriodSamples = 80;
volatile uint32_t beepEvents = 0;

void startBeep(uint16_t frequencyHz)
{
    if (!audioReady || !audioOutputEnabled || audioSampleRate == 0) {
        Serial.printf("[BEEP] skipped freq=%u audioReady=%d output=%d rate=%lu\r\n",
                      frequencyHz,
                      audioReady,
                      audioOutputEnabled,
                      static_cast<unsigned long>(audioSampleRate));
        return;
    }
    beepHalfPeriodSamples = max<uint32_t>(1, audioSampleRate / (frequencyHz * 2UL));
    beepSamplesRemaining = audioSampleRate * kBeepMs / 1000UL;
    ++beepEvents;
    Serial.printf("[BEEP] freq=%u samples=%lu\r\n",
                  frequencyHz,
                  static_cast<unsigned long>(beepSamplesRemaining));
}

void fillBeep(uint8_t* buffer, size_t bytes)
{
    static uint32_t phase = 0;
    int16_t* samples = reinterpret_cast<int16_t*>(buffer);
    const size_t sampleCount = bytes / sizeof(int16_t);

    for (size_t i = 0; i < sampleCount; ++i) {
        if (beepSamplesRemaining == 0) {
            samples[i] = 0;
            continue;
        }

        samples[i] = ((phase / beepHalfPeriodSamples) & 1U) ? 14000 : -14000;
        ++phase;
        --beepSamplesRemaining;
    }
}


bool parseWav(File& file, WavInfo& info)
{
    uint8_t header[12];
    if (file.read(header, sizeof(header)) != sizeof(header)) {
        return false;
    }
    if (memcmp(header, "RIFF", 4) != 0 || memcmp(header + 8, "WAVE", 4) != 0) {
        Serial.println("[WAV] not RIFF/WAVE");
        return false;
    }

    bool foundFmt = false;
    bool foundData = false;

    while (file.available()) {
        uint8_t chunkHeader[8];
        if (file.read(chunkHeader, sizeof(chunkHeader)) != sizeof(chunkHeader)) {
            break;
        }

        const uint32_t chunkSize = readLe32(chunkHeader + 4);
        const uint32_t chunkDataPos = file.position();

        if (memcmp(chunkHeader, "fmt ", 4) == 0) {
            uint8_t fmt[16];
            if (chunkSize < sizeof(fmt) || file.read(fmt, sizeof(fmt)) != sizeof(fmt)) {
                return false;
            }

            const uint16_t audioFormat = readLe16(fmt + 0);
            info.channels = readLe16(fmt + 2);
            info.sampleRate = readLe32(fmt + 4);
            info.bitsPerSample = readLe16(fmt + 14);

            if (audioFormat != 1) {
                Serial.printf("[WAV] unsupported format=%u, need PCM\r\n", audioFormat);
                return false;
            }
            foundFmt = true;
        } else if (memcmp(chunkHeader, "data", 4) == 0) {
            info.dataOffset = chunkDataPos;
            info.dataSize = chunkSize;
            info.remaining = chunkSize;
            foundData = true;
        }

        const uint32_t nextChunk = chunkDataPos + chunkSize + (chunkSize & 1U);
        if (!file.seek(nextChunk)) {
            break;
        }
        if (foundFmt && foundData) {
            break;
        }
    }

    if (!foundFmt || !foundData) {
        Serial.println("[WAV] missing fmt/data");
        return false;
    }
    if (info.bitsPerSample != 16 || (info.channels != 1 && info.channels != 2)) {
        Serial.printf("[WAV] need 16-bit mono/stereo, got ch=%u bits=%u\r\n",
                      info.channels,
                      info.bitsPerSample);
        return false;
    }

    Serial.printf("[WAV] PCM %lu Hz, %u ch, data=%lu bytes\r\n",
                  static_cast<unsigned long>(info.sampleRate),
                  info.channels,
                  static_cast<unsigned long>(info.dataSize));
    return file.seek(info.dataOffset);
}

bool initAudio(uint32_t sampleRate)
{
    const i2s_config_t config = {
        .mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_TX),
        .sample_rate = sampleRate,
        .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
        .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
        .communication_format = I2S_COMM_FORMAT_STAND_I2S,
        .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count = 8,
        .dma_buf_len = 256,
        .use_apll = false,
        .tx_desc_auto_clear = true,
        .fixed_mclk = 0,
        .mclk_multiple = I2S_MCLK_MULTIPLE_256,
        .bits_per_chan = I2S_BITS_PER_CHAN_16BIT,
    };

    const i2s_pin_config_t pins = {
        .mck_io_num = I2S_PIN_NO_CHANGE,
        .bck_io_num = TrainBoard::Audio::BCLK,
        .ws_io_num = TrainBoard::Audio::LRCLK,
        .data_out_num = TrainBoard::Audio::SDATA,
        .data_in_num = I2S_PIN_NO_CHANGE,
    };

    if (i2sInstalled) {
        i2s_driver_uninstall(kAudioPort);
        i2sInstalled = false;
    }

    if (i2s_driver_install(kAudioPort, &config, 0, nullptr) != ESP_OK) {
        Serial.println("[I2S] driver install failed");
        return false;
    }
    i2sInstalled = true;

    if (i2s_set_pin(kAudioPort, &pins) != ESP_OK) {
        Serial.println("[I2S] set pin failed");
        return false;
    }

    Serial.printf("[I2S] OK SDATA=%d BCLK=%d LRCLK=%d\r\n",
                  TrainBoard::Audio::SDATA,
                  TrainBoard::Audio::BCLK,
                  TrainBoard::Audio::LRCLK);
    return true;
}

size_t ringFreeBytes()
{
    size_t freeBytes = 0;
    portENTER_CRITICAL(&ringMux);
    freeBytes = kAudioRingBytes - ringUsed;
    portEXIT_CRITICAL(&ringMux);
    return freeBytes;
}

size_t ringUsedBytes()
{
    size_t usedBytes = 0;
    portENTER_CRITICAL(&ringMux);
    usedBytes = ringUsed;
    portEXIT_CRITICAL(&ringMux);
    return usedBytes;
}

size_t ringWriteBytes(const uint8_t* data, size_t length)
{
    portENTER_CRITICAL(&ringMux);
    const size_t writable = min(length, kAudioRingBytes - ringUsed);
    const size_t first = min(writable, kAudioRingBytes - ringWrite);
    memcpy(audioRing + ringWrite, data, first);
    if (writable > first) {
        memcpy(audioRing, data + first, writable - first);
    }
    ringWrite = (ringWrite + writable) % kAudioRingBytes;
    ringUsed += writable;
    portEXIT_CRITICAL(&ringMux);
    return writable;
}

size_t ringReadBytes(uint8_t* data, size_t length)
{
    portENTER_CRITICAL(&ringMux);
    const size_t readable = min(length, ringUsed);
    const size_t first = min(readable, kAudioRingBytes - ringRead);
    memcpy(data, audioRing + ringRead, first);
    if (readable > first) {
        memcpy(data + first, audioRing, readable - first);
    }
    ringRead = (ringRead + readable) % kAudioRingBytes;
    ringUsed -= readable;
    portEXIT_CRITICAL(&ringMux);
    return readable;
}

void ringReset()
{
    portENTER_CRITICAL(&ringMux);
    ringRead = 0;
    ringWrite = 0;
    ringUsed = 0;
    portEXIT_CRITICAL(&ringMux);
}

void toggleAudioOutput()
{
    audioOutputEnabled = !audioOutputEnabled;
    if (!audioOutputEnabled) {
        beepSamplesRemaining = 0;
        ringReset();
    } else {
        startBeep(1000);
    }
    Serial.printf("[AUDIO] output %s\r\n", audioOutputEnabled ? "ON" : "OFF");
}

void audioSetup(bool sdReady)
{
    bool audioPrepared = false;
    if (kAudioEnabled) {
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
    } else {
        audioReady = false;
        Serial.println("[AUDIO] disabled");
    }

    audioStartTasks(audioPrepared);
}

void audioStartTasks(bool audioPrepared)
{
    const BaseType_t logCreated = xTaskCreate(logTask,
                                             "log",
                                             4096,
                                             nullptr,
                                             kPriorityLog,
                                             &logTaskHandle);
    if (logCreated != pdPASS) {
        logTaskHandle = nullptr;
        Serial.println("[LOG] task create failed");
    }

    if (!audioReady) {
        return;
    }

    if (audioPrepared) {
        const BaseType_t created = xTaskCreate(kUseMp3Audio ? mp3DecodeTask : sdReadTask,
                                              kUseMp3Audio ? "mp3_audio" : "sd_audio",
                                              kUseMp3Audio ? 32768 : 8192,
                                              nullptr,
                                              kPriorityAudioDecode,
                                              &sdTaskHandle);
        if (created != pdPASS) {
            sdTaskHandle = nullptr;
            Serial.println("[AUDIO] decode task create failed");
        }
    }

    const BaseType_t audioCreated = xTaskCreatePinnedToCore(audioTask,
                                                            "audio_i2s",
                                                            8192,
                                                            nullptr,
                                                            kPriorityRealtime,
                                                            &audioTaskHandle,
                                                            kCoreAudio);
    if (audioCreated != pdPASS) {
        audioTaskHandle = nullptr;
        Serial.println("[AUDIO] i2s task create failed");
    }
}

void logTask(void*)
{
    while (true) {
        audioRunStats();
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

void audioRunStats()
{
    static uint32_t lastAudioStat = 0;
    static uint32_t lastSdBytes = 0;
    static uint32_t lastAudioBytes = 0;
    const uint32_t now = millis();

    if (!audioReady || now - lastAudioStat < 2000) {
        return;
    }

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

void audioTask(void*)
{
    while (true) {
        if (!audioReady || !audioRing) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }

        if (!audioOutputEnabled) {
            memset(audioReadBuffer, 0, kAudioReadBytes);
            size_t bytesWritten = 0;
            i2s_write(kAudioPort, audioReadBuffer, kAudioReadBytes, &bytesWritten, portMAX_DELAY);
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

bool prepareWavBuffer()
{
    File file = SD_MMC.open(kWavPath, FILE_READ);
    if (!file) {
        Serial.printf("[WAV] open failed: %s\r\n", kWavPath);
        return false;
    }

    wav = {};
    if (!parseWav(file, wav)) {
        file.close();
        return false;
    }

    Serial.printf("[PSRAM] found=%d size=%u free=%u\r\n",
                  psramFound(),
                  ESP.getPsramSize(),
                  ESP.getFreePsram());

    if (!psramFound()) {
        Serial.println("[WAV] PSRAM not found, cannot allocate audio ring");
        file.close();
        return false;
    }

    if (audioRing) {
        free(audioRing);
        audioRing = nullptr;
    }

    audioRing = static_cast<uint8_t*>(ps_malloc(kAudioRingBytes));
    if (!audioRing) {
        Serial.printf("[WAV] PSRAM ring alloc failed for %u bytes\r\n",
                      static_cast<unsigned>(kAudioRingBytes));
        file.close();
        return false;
    }

    file.close();
    ringReset();
    audioChannels = wav.channels;
    audioSampleRate = wav.sampleRate;
    Serial.printf("[WAV] PSRAM ring=%u bytes\r\n", static_cast<unsigned>(kAudioRingBytes));
    return true;
}

bool allocateAudioRing()
{
    Serial.printf("[PSRAM] found=%d size=%u free=%u\r\n",
                  psramFound(),
                  ESP.getPsramSize(),
                  ESP.getFreePsram());

    if (!psramFound()) {
        Serial.println("[AUDIO] PSRAM not found, cannot allocate audio ring");
        return false;
    }

    if (audioRing) {
        free(audioRing);
        audioRing = nullptr;
    }

    audioRing = static_cast<uint8_t*>(ps_malloc(kAudioRingBytes));
    if (!audioRing) {
        Serial.printf("[AUDIO] PSRAM ring alloc failed for %u bytes\r\n",
                      static_cast<unsigned>(kAudioRingBytes));
        return false;
    }

    ringReset();
    Serial.printf("[AUDIO] PSRAM ring=%u bytes\r\n", static_cast<unsigned>(kAudioRingBytes));
    return true;
}

bool prepareMp3Buffer()
{
    File file = SD_MMC.open(kMp3Path, FILE_READ);
    if (!file) {
        Serial.printf("[MP3] open failed: %s\r\n", kMp3Path);
        return false;
    }

    if (!mp3InputBuffer) {
        mp3InputBuffer = static_cast<uint8_t*>(malloc(kMp3InputBytes));
        if (!mp3InputBuffer) {
            Serial.printf("[MP3] input malloc failed for %u bytes\r\n",
                          static_cast<unsigned>(kMp3InputBytes));
            file.close();
            return false;
        }
    }

    const int probeBytes = file.read(mp3InputBuffer, min<size_t>(1024, kMp3InputBytes));
    bool looksLikeMp3 = false;
    for (int i = 0; i + 1 < probeBytes; ++i) {
        if (mp3InputBuffer[i] == 0xff && (mp3InputBuffer[i + 1] & 0xe0) == 0xe0) {
            looksLikeMp3 = true;
            break;
        }
    }
    if (probeBytes >= 3 && memcmp(mp3InputBuffer, "ID3", 3) == 0) {
        looksLikeMp3 = true;
    }
    file.close();

    if (!looksLikeMp3) {
        Serial.printf("[MP3] file does not look like MP3: %s\r\n", kMp3Path);
        return false;
    }

    if (!allocateAudioRing()) {
        return false;
    }

    audioChannels = 1;
    audioSampleRate = 44100;
    Serial.printf("[MP3] OK %lu Hz, %u ch, probe skipped in setup\r\n",
                  static_cast<unsigned long>(audioSampleRate),
                  audioChannels);
    return true;
}

void sdReadTask(void*)
{
    while (true) {
        File file = SD_MMC.open(kWavPath, FILE_READ);
        if (!file || !file.seek(wav.dataOffset)) {
            Serial.println("[WAV] SD reopen failed");
            if (file) {
                file.close();
            }
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }

        uint32_t fileOffset = 0;
        while (audioReady) {
            const size_t freeBytes = ringFreeBytes();
            if (freeBytes < kSdReadBytes) {
                vTaskDelay(pdMS_TO_TICKS(2));
                continue;
            }

            if (fileOffset >= wav.dataSize) {
                file.seek(wav.dataOffset);
                fileOffset = 0;
                continue;
            }

            const size_t request = min(static_cast<uint32_t>(kSdReadBytes), wav.dataSize - fileOffset);
            const int bytesRead = file.read(sdReadBuffer, request);
            if (bytesRead <= 0) {
                ++sdReadRetries;
                Serial.println("[WAV] SD read retry");
                break;
            }
            sdBytesTotal += static_cast<uint32_t>(bytesRead);

            size_t written = 0;
            while (written < static_cast<size_t>(bytesRead) && audioReady) {
                written += ringWriteBytes(sdReadBuffer + written, static_cast<size_t>(bytesRead) - written);
                if (written < static_cast<size_t>(bytesRead)) {
                    vTaskDelay(pdMS_TO_TICKS(1));
                }
            }
            fileOffset += static_cast<uint32_t>(bytesRead);
        }

        file.close();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void mp3DecodeTask(void*)
{
    while (true) {
        File file = SD_MMC.open(kMp3Path, FILE_READ);
        if (!file) {
            ++sdReadRetries;
            Serial.println("[MP3] SD reopen failed");
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }

        mp3dec_init(&mp3StreamDecoder);
        size_t buffered = 0;
        bool eof = false;

        while (audioReady) {
            while (!eof && buffered < kMp3InputBytes / 2) {
                const int got = file.read(mp3InputBuffer + buffered, kMp3InputBytes - buffered);
                if (got <= 0) {
                    eof = true;
                    break;
                }
                buffered += static_cast<size_t>(got);
                sdBytesTotal += static_cast<uint32_t>(got);
            }

            if (buffered == 0 && eof) {
                file.seek(0);
                mp3dec_init(&mp3StreamDecoder);
                eof = false;
                continue;
            }

            if (ringFreeBytes() < sizeof(mp3PcmBuffer)) {
                vTaskDelay(pdMS_TO_TICKS(2));
                continue;
            }

            memset(&mp3FrameInfo, 0, sizeof(mp3FrameInfo));
            const int samples = mp3dec_decode_frame(&mp3StreamDecoder,
                                                    mp3InputBuffer,
                                                    static_cast<int>(buffered),
                                                    mp3PcmBuffer,
                                                    &mp3FrameInfo);
            if (mp3FrameInfo.frame_bytes > 0) {
                const size_t consumed = min(static_cast<size_t>(mp3FrameInfo.frame_bytes), buffered);
                memmove(mp3InputBuffer, mp3InputBuffer + consumed, buffered - consumed);
                buffered -= consumed;

                if (samples > 0 && mp3FrameInfo.channels > 0) {
                    static bool loggedFormat = false;
                    audioChannels = static_cast<uint16_t>(mp3FrameInfo.channels);
                    if (!loggedFormat) {
                        loggedFormat = true;
                        Serial.printf("[MP3] stream %d Hz, %d ch, bitrate=%d kbps\r\n",
                                      mp3FrameInfo.hz,
                                      mp3FrameInfo.channels,
                                      mp3FrameInfo.bitrate_kbps);
                        if (mp3FrameInfo.hz != static_cast<int>(audioSampleRate)) {
                            Serial.printf("[MP3] sample-rate mismatch, I2S remains %lu Hz\r\n",
                                          static_cast<unsigned long>(audioSampleRate));
                        }
                    }
                    const size_t pcmBytes = static_cast<size_t>(samples) *
                                            static_cast<size_t>(mp3FrameInfo.channels) *
                                            sizeof(mp3d_sample_t);
                    size_t written = 0;
                    const uint8_t* pcm = reinterpret_cast<const uint8_t*>(mp3PcmBuffer);
                    while (written < pcmBytes && audioReady) {
                        written += ringWriteBytes(pcm + written, pcmBytes - written);
                        if (written < pcmBytes) {
                            vTaskDelay(pdMS_TO_TICKS(1));
                        }
                    }
                }
            } else if (eof) {
                buffered = 0;
            } else if (buffered == kMp3InputBytes) {
                memmove(mp3InputBuffer, mp3InputBuffer + 1, buffered - 1);
                --buffered;
            } else {
                vTaskDelay(pdMS_TO_TICKS(1));
            }
        }

        file.close();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

}  // namespace TrainBoardAppInternal
