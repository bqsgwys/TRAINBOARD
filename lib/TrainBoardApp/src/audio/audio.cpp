#define MINIMP3_IMPLEMENTATION
#include <minimp3.h>

#include <esp_heap_caps.h>

#include "../../../../include/trainboard_pins.h"
#include "../buffers/buffers.h"
#include "../common/task_config.h"
#include "../common/utils.h"
#include "../log/log.h"
#include "audio.h"

namespace TrainBoardAppInternal {

AudioPlayer audioPlayer;

namespace {

void* allocPsramFirst(size_t bytes)
{
    void* ptr = psramFound() ? ps_malloc(bytes) : nullptr;
    if (!ptr) {
        ptr = malloc(bytes);
    }
    return ptr;
}

void* allocInternal(size_t bytes)
{
    return heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

}  // namespace

bool AudioPlayer::Setup(ModuleContext& context)
{
    prepared_ = false;
    ready_ = false;
    tasksRunning_ = false;
    if (!kAudioEnabled) {
        Serial.println("[AUDIO] disabled");
        return true;
    }

    if (context.sdReady) {
        scanMusic();
    }

    if (allocateDecodeBuffers()) {
        ready_ = initI2S(44100);
    } else {
        Serial.println("[AUDIO] no media audio, module idle");
    }
    return true;
}

bool AudioPlayer::Start()
{
    running_ = true;
    if (!outputEnabled_) {
        Serial.println("[AUDIO] idle, tasks not started");
        return true;
    }
    if (!prepared_) {
        Serial.println("[AUDIO] output armed, waiting for MP3");
        return true;
    }
    return startTasks();
}

bool AudioPlayer::startTasks()
{
    if (decodeTaskHandle_ && audioTaskHandle_) {
        tasksRunning_ = true;
        return true;
    }
    if (!ready_ || !prepared_) {
        Serial.println("[AUDIO] start skipped, no playable audio");
        return false;
    }

    running_ = true;
    if (!decodeTaskHandle_) {
        const BaseType_t created = xTaskCreate(decodeTaskEntry,
                                               kUseMp3Audio ? "mp3_audio" : "sd_audio",
                                               kUseMp3Audio ? kStackAudioMp3 : kStackAudioWav,
                                               this,
                                               kPriorityAudioDecode,
                                               &decodeTaskHandle_);
        if (created != pdPASS) {
            decodeTaskHandle_ = nullptr;
            Serial.println("[AUDIO] decode task create failed");
            return false;
        }
    }

    if (!audioTaskHandle_) {
        const BaseType_t created = xTaskCreatePinnedToCore(audioTaskEntry,
                                                           "audio_i2s",
                                                           kStackAudioI2s,
                                                           this,
                                                           kPriorityRealtime,
                                                           &audioTaskHandle_,
                                                           kCoreAudio);
        if (created != pdPASS) {
            audioTaskHandle_ = nullptr;
            Serial.println("[AUDIO] i2s task create failed");
            if (decodeTaskHandle_) {
                vTaskDelete(decodeTaskHandle_);
                decodeTaskHandle_ = nullptr;
            }
            return false;
        }
    }

    tasksRunning_ = true;
    Serial.println("[AUDIO] tasks started");
    return true;
}

void AudioPlayer::stopTasks()
{
    if (!audioTaskHandle_ && !decodeTaskHandle_) {
        tasksRunning_ = false;
        return;
    }

    running_ = false;
    if (i2sInstalled_) {
        i2s_zero_dma_buffer(kAudioPort);
    }

    const uint32_t start = millis();
    while ((audioTaskHandle_ || decodeTaskHandle_) && millis() - start < 750) {
        vTaskDelay(pdMS_TO_TICKS(5));
    }

    if (audioTaskHandle_ || decodeTaskHandle_) {
        Serial.printf("[AUDIO] stop timeout audio=%d decode=%d\r\n",
                      audioTaskHandle_ != nullptr,
                      decodeTaskHandle_ != nullptr);
    }
}

void AudioPlayer::stopDecodeTask()
{
    if (!decodeTaskHandle_) {
        return;
    }
    running_ = false;
    const uint32_t start = millis();
    while (decodeTaskHandle_ && millis() - start < 750) {
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    if (decodeTaskHandle_) {
        Serial.println("[AUDIO] decode stop timeout");
    }
    tasksRunning_ = audioTaskHandle_ != nullptr;
}

void AudioPlayer::flushAudioBuffers()
{
    psBuffer.audioRingReset();
    if (i2sInstalled_) {
        i2s_zero_dma_buffer(kAudioPort);
    }
}

void AudioPlayer::Stop()
{
    running_ = false;
    stopTasks();
}

bool AudioPlayer::Control(const ModuleControl& control)
{
    if (control.command == ModuleCommand::ToggleOutput) {
        outputEnabled_ = !outputEnabled_;
        if (!outputEnabled_) {
            beepSamplesRemaining_ = 0;
            stopTasks();
            if (audioTaskHandle_ || decodeTaskHandle_) {
                Serial.println("[AUDIO] output stop incomplete");
                return true;
            }
            flushAudioBuffers();
        } else {
            if (!prepared_) {
                Serial.println("[AUDIO] output armed, waiting for MP3");
            } else if (!startTasks()) {
                outputEnabled_ = false;
            }
        }
        Serial.printf("[AUDIO] output %s\r\n", outputEnabled_ ? "ON" : "OFF");
        return true;
    }
    if (control.command == ModuleCommand::Beep) {
        beep(static_cast<uint16_t>(control.value));
        return true;
    }
    return false;
}

bool AudioPlayer::playMp3File(const char* path, bool loop)
{
    if (!kAudioEnabled || !path || path[0] == '\0') {
        return false;
    }
    stopTasks();
    if (audioTaskHandle_ || decodeTaskHandle_) {
        playbackFinished_ = true;
        return false;
    }
    flushAudioBuffers();
    if (!prepareMp3Path(path)) {
        currentMp3Path_[0] = '\0';
        prepared_ = false;
        playbackFinished_ = true;
        return false;
    }
    loopPlayback_ = loop;
    musicPlaylistMode_ = false;
    playbackFinished_ = false;
    decodeFinished_ = false;
    playbackPaused_ = false;
    resumeByteOffset_ = 0;
    audioByteOffset_ = 0;
    if (outputEnabled_) {
        return startTasks();
    }
    return true;
}

bool AudioPlayer::playMusic()
{
    if (musicCount_ == 0) {
        Serial.printf("[MUSIC] no mp3 files in %s\r\n", kMusicDir);
        return false;
    }
    stopTasks();
    if (audioTaskHandle_ || decodeTaskHandle_) {
        playbackFinished_ = true;
        return false;
    }
    flushAudioBuffers();
    musicPlaylistMode_ = true;
    loopPlayback_ = false;
    playbackFinished_ = false;
    decodeFinished_ = false;
    playbackPaused_ = false;
    resumeByteOffset_ = 0;
    audioByteOffset_ = 0;
    if (!prepareMp3Path(musicFiles_[musicIndex_])) {
        playbackFinished_ = true;
        return false;
    }
    if (outputEnabled_) {
        return startTasks();
    }
    return true;
}

bool AudioPlayer::nextMusic()
{
    return advanceMusic(1);
}

bool AudioPlayer::previousMusic()
{
    return advanceMusic(-1);
}

void AudioPlayer::setPlaybackPaused(bool paused)
{
    playbackPaused_ = paused;
    Serial.printf("[AUDIO] playback %s\r\n", paused ? "paused" : "resumed");
}

bool AudioPlayer::copyCurrentMusicTitle(char* title, size_t titleSize) const
{
    if (!title || titleSize == 0 || musicCount_ == 0) {
        return false;
    }

    const char* path = musicFiles_[musicIndex_ % musicCount_];
    const char* filename = strrchr(path, '/');
    filename = filename ? filename + 1 : path;

    const char* song = filename;
    const char* separator = strchr(filename, '-');
    if (separator) {
        song = separator + 1;
        while (*song == ' ' || *song == '\t') {
            ++song;
        }
    }

    size_t length = strlen(song);
    if (length >= 4 && strcasecmp(song + length - 4, ".mp3") == 0) {
        length -= 4;
    }
    while (length > 0 && (song[length - 1] == ' ' || song[length - 1] == '\t')) {
        --length;
    }
    length = min(length, titleSize - 1);
    memcpy(title, song, length);
    title[length] = '\0';
    return length > 0;
}

void AudioPlayer::stopPlayback()
{
    stopTasks();
    if (audioTaskHandle_ || decodeTaskHandle_) {
        currentMp3Path_[0] = '\0';
        prepared_ = false;
        musicPlaylistMode_ = false;
        playbackFinished_ = true;
        decodeFinished_ = false;
        return;
    }
    flushAudioBuffers();
    currentMp3Path_[0] = '\0';
    prepared_ = false;
    musicPlaylistMode_ = false;
    playbackFinished_ = true;
    decodeFinished_ = false;
    playbackPaused_ = false;
    audioByteOffset_ = 0;
    resumeByteOffset_ = 0;
}

bool AudioPlayer::Set(ModuleParam param, int32_t value)
{
    if (param == ModuleParam::OutputEnabled) {
        outputEnabled_ = value != 0;
        return true;
    }
    return false;
}

bool AudioPlayer::Get(ModuleParam param, int32_t& value) const
{
    if (param == ModuleParam::OutputEnabled) {
        value = outputEnabled_ ? 1 : 0;
        return true;
    }
    return false;
}

void AudioPlayer::beep(uint16_t frequencyHz)
{
    if (!ready_ || !outputEnabled_ || sampleRate_ == 0) {
        Serial.printf("[BEEP] skipped freq=%u audioReady=%d output=%d rate=%lu\r\n",
                      frequencyHz,
                      ready_,
                      outputEnabled_,
                      static_cast<unsigned long>(sampleRate_));
        return;
    }
    beepHalfPeriodSamples_ = max<uint32_t>(1, sampleRate_ / (frequencyHz * 2UL));
    beepSamplesRemaining_ = sampleRate_ * kBeepMs / 1000UL;
    ++beepEvents_;
    Serial.printf("[BEEP] freq=%u samples=%lu\r\n",
                  frequencyHz,
                  static_cast<unsigned long>(beepSamplesRemaining_));
}

size_t AudioPlayer::bufferUsed() const
{
    return psBuffer.audioRingUsed();
}

bool AudioPlayer::parseWav(File& file, WavInfo& info)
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
        Serial.printf("[WAV] need 16-bit mono/stereo, got ch=%u bits=%u\r\n", info.channels, info.bitsPerSample);
        return false;
    }
    Serial.printf("[WAV] PCM %lu Hz, %u ch, data=%lu bytes\r\n",
                  static_cast<unsigned long>(info.sampleRate),
                  info.channels,
                  static_cast<unsigned long>(info.dataSize));
    return file.seek(info.dataOffset);
}

bool AudioPlayer::initI2S(uint32_t sampleRate)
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

    if (i2sInstalled_) {
        i2s_driver_uninstall(kAudioPort);
        i2sInstalled_ = false;
    }
    if (i2s_driver_install(kAudioPort, &config, 0, nullptr) != ESP_OK) {
        Serial.println("[I2S] driver install failed");
        return false;
    }
    i2sInstalled_ = true;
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

bool AudioPlayer::allocateRing()
{
    Serial.printf("[PSRAM] found=%d size=%u free=%u\r\n", psramFound(), ESP.getPsramSize(), ESP.getFreePsram());
    if (!psBuffer.audioRingSetup(kAudioRingBytes)) {
        Serial.printf("[AUDIO] PSRAM ring alloc failed for %u bytes\r\n", static_cast<unsigned>(kAudioRingBytes));
        return false;
    }
    Serial.printf("[AUDIO] PSRAM ring=%u bytes\r\n", static_cast<unsigned>(kAudioRingBytes));
    return true;
}

bool AudioPlayer::allocateDecodeBuffers()
{
    if (!sdReadBuffer_) {
        sdReadBuffer_ = static_cast<uint8_t*>(allocPsramFirst(kSdReadBytes));
        if (!sdReadBuffer_) {
            Serial.printf("[AUDIO] SD read buffer alloc failed for %u bytes\r\n",
                          static_cast<unsigned>(kSdReadBytes));
            return false;
        }
        Serial.printf("[AUDIO] SD read buffer=%u bytes %s\r\n",
                      static_cast<unsigned>(kSdReadBytes),
                      psramFound() ? "PSRAM" : "DRAM");
    }

    if (!mp3InputBuffer_) {
        mp3InputBuffer_ = static_cast<uint8_t*>(allocPsramFirst(kMp3InputBytes));
        if (!mp3InputBuffer_) {
            Serial.printf("[MP3] input buffer alloc failed for %u bytes\r\n",
                          static_cast<unsigned>(kMp3InputBytes));
            return false;
        }
        Serial.printf("[MP3] input buffer=%u bytes %s\r\n",
                      static_cast<unsigned>(kMp3InputBytes),
                      psramFound() ? "PSRAM" : "DRAM");
    }

    if (!mp3PcmBuffer_) {
        const size_t pcmBytes = MINIMP3_MAX_SAMPLES_PER_FRAME * sizeof(mp3d_sample_t);
        mp3PcmBuffer_ = static_cast<mp3d_sample_t*>(allocInternal(pcmBytes));
        if (!mp3PcmBuffer_) {
            Serial.printf("[MP3] PCM buffer alloc failed for %u bytes\r\n",
                          static_cast<unsigned>(pcmBytes));
            return false;
        }
        Serial.printf("[MP3] PCM buffer=%u bytes DRAM\r\n", static_cast<unsigned>(pcmBytes));
    }

    return true;
}

bool AudioPlayer::prepareWav()
{
    if (!allocateDecodeBuffers()) {
        return false;
    }

    File file = SD_MMC.open(kWavPath, FILE_READ);
    if (!file) {
        Serial.printf("[WAV] open failed: %s\r\n", kWavPath);
        return false;
    }
    wav_ = {};
    if (!parseWav(file, wav_)) {
        file.close();
        return false;
    }
    if (!allocateRing()) {
        file.close();
        return false;
    }
    file.close();
    channels_ = wav_.channels;
    sampleRate_ = wav_.sampleRate;
    return true;
}

bool AudioPlayer::prepareMp3()
{
    return prepareMp3Path(kMp3Path);
}

bool AudioPlayer::prepareMp3Path(const char* path)
{
    if (!allocateDecodeBuffers()) {
        return false;
    }

    File file = SD_MMC.open(path, FILE_READ);
    if (!file) {
        Serial.printf("[MP3] open failed: %s\r\n", path);
        return false;
    }
    const int probeBytes = file.read(mp3InputBuffer_, min<size_t>(1024, kMp3InputBytes));
    bool looksLikeMp3 = probeBytes >= 3 && memcmp(mp3InputBuffer_, "ID3", 3) == 0;
    for (int i = 0; !looksLikeMp3 && i + 1 < probeBytes; ++i) {
        looksLikeMp3 = mp3InputBuffer_[i] == 0xff && (mp3InputBuffer_[i + 1] & 0xe0) == 0xe0;
    }
    file.close();
    if (!looksLikeMp3) {
        Serial.printf("[MP3] file does not look like MP3: %s\r\n", path);
        return false;
    }
    if (!allocateRing()) {
        return false;
    }
    snprintf(currentMp3Path_, sizeof(currentMp3Path_), "%s", path);
    channels_ = 1;
    sampleRate_ = 44100;
    prepared_ = true;
    playbackFinished_ = false;
    decodeFinished_ = false;
    Serial.printf("[MP3] OK %s %lu Hz, %u ch\r\n", currentMp3Path_, static_cast<unsigned long>(sampleRate_), channels_);
    return true;
}

void AudioPlayer::scanMusic()
{
    musicCount_ = 0;
    File dir = SD_MMC.open(kMusicDir);
    if (!dir || !dir.isDirectory()) {
        Serial.printf("[MUSIC] missing dir: %s\r\n", kMusicDir);
        return;
    }
    while (musicCount_ < kMaxMediaFiles) {
        File entry = dir.openNextFile();
        if (!entry) break;
        if (!entry.isDirectory() && endsWithIgnoreCase(entry.name(), ".mp3")) {
            int pathLength = 0;
            if (entry.name()[0] == '/') {
                pathLength = snprintf(musicFiles_[musicCount_], kMaxPathLength, "%s", entry.name());
            } else {
                pathLength = snprintf(musicFiles_[musicCount_], kMaxPathLength, "%s/%s", kMusicDir, entry.name());
            }
            if (pathLength < 0 || static_cast<size_t>(pathLength) >= kMaxPathLength) {
                Serial.printf("[MUSIC] path too long: %s\r\n", entry.name());
            } else {
                ++musicCount_;
            }
        }
        entry.close();
    }
    dir.close();
    Serial.printf("[MUSIC] %s count=%u\r\n", kMusicDir, static_cast<unsigned>(musicCount_));
}

bool AudioPlayer::advanceMusic(int8_t direction)
{
    if (musicCount_ == 0) {
        return false;
    }
    const bool wasRunning = tasksRunning_;
    if (wasRunning) {
        stopTasks();
        if (audioTaskHandle_ || decodeTaskHandle_) {
            playbackFinished_ = true;
            return false;
        }
    }
    flushAudioBuffers();
    if (direction < 0) {
        musicIndex_ = (musicIndex_ + musicCount_ - 1) % musicCount_;
    } else {
        musicIndex_ = (musicIndex_ + 1) % musicCount_;
    }
    musicPlaylistMode_ = true;
    loopPlayback_ = false;
    playbackFinished_ = false;
    decodeFinished_ = false;
    resumeByteOffset_ = 0;
    audioByteOffset_ = 0;
    if (!prepareMp3Path(musicFiles_[musicIndex_])) {
        playbackFinished_ = true;
        return false;
    }
    if (outputEnabled_) {
        return startTasks();
    }
    return true;
}

void AudioPlayer::audioTaskEntry(void* context)
{
    static_cast<AudioPlayer*>(context)->audioTask();
}

void AudioPlayer::decodeTaskEntry(void* context)
{
    AudioPlayer* self = static_cast<AudioPlayer*>(context);
    if (kUseMp3Audio) {
        self->mp3Task();
    } else {
        self->wavTask();
    }
}

void AudioPlayer::fillBeep(uint8_t* buffer, size_t bytes)
{
    static uint32_t phase = 0;
    int16_t* samples = reinterpret_cast<int16_t*>(buffer);
    const size_t sampleCount = bytes / sizeof(int16_t);
    for (size_t i = 0; i < sampleCount; ++i) {
        if (beepSamplesRemaining_ == 0) {
            samples[i] = 0;
            continue;
        }
        samples[i] = ((phase / beepHalfPeriodSamples_) & 1U) ? 14000 : -14000;
        ++phase;
        --beepSamplesRemaining_;
    }
}

void AudioPlayer::audioTask()
{
    while (running_) {
        if (playbackPaused_) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        if (!ready_) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        if (!outputEnabled_) {
            memset(audioReadBuffer_, 0, kAudioReadBytes);
            size_t bytesWritten = 0;
            i2s_write(kAudioPort, audioReadBuffer_, kAudioReadBytes, &bytesWritten, pdMS_TO_TICKS(20));
            continue;
        }
        const size_t bytesRead = psBuffer.audioRingRead(audioReadBuffer_, kAudioReadBytes);
        audioBytesTotal_ += static_cast<uint32_t>(bytesRead);
        if (bytesRead == 0) {
            ++underflows_;
            memset(audioReadBuffer_, 0, kAudioReadBytes);
        } else if (bytesRead < kAudioReadBytes) {
            ++underflows_;
            memset(audioReadBuffer_ + bytesRead, 0, kAudioReadBytes - bytesRead);
        }
        const bool playingBeep = beepSamplesRemaining_ > 0;
        if (playingBeep) {
            fillBeep(audioReadBuffer_, kAudioReadBytes);
        }
        size_t bytesWritten = 0;
        if (channels_ == 2 && !playingBeep) {
            const size_t stereoFrames = kAudioReadBytes / (2 * sizeof(int16_t));
            const int16_t* in = reinterpret_cast<const int16_t*>(audioReadBuffer_);
            for (size_t i = 0; i < stereoFrames; ++i) {
                const int32_t mixed = static_cast<int32_t>(in[i * 2]) + in[i * 2 + 1];
                const int16_t mono = static_cast<int16_t>(mixed / 2);
                monoExpandBuffer_[i * 2] = mono;
                monoExpandBuffer_[i * 2 + 1] = mono;
            }
            i2s_write(kAudioPort,
                      monoExpandBuffer_,
                      stereoFrames * 2 * sizeof(int16_t),
                      &bytesWritten,
                      pdMS_TO_TICKS(20));
        } else {
            const size_t samples = kAudioReadBytes / sizeof(int16_t);
            const int16_t* in = reinterpret_cast<const int16_t*>(audioReadBuffer_);
            for (size_t i = 0; i < samples; ++i) {
                monoExpandBuffer_[i * 2 + 0] = in[i];
                monoExpandBuffer_[i * 2 + 1] = in[i];
            }
            i2s_write(kAudioPort, monoExpandBuffer_, samples * 2 * sizeof(int16_t), &bytesWritten, pdMS_TO_TICKS(20));
        }
        if (decodeFinished_ && psBuffer.audioRingUsed() == 0) {
            decodeFinished_ = false;
            playbackFinished_ = true;
            Serial.println("[AUDIO] playback drained");
        }
    }
    audioTaskHandle_ = nullptr;
    tasksRunning_ = decodeTaskHandle_ != nullptr;
    vTaskDelete(nullptr);
}

void AudioPlayer::wavTask()
{
    while (running_) {
        File file = SD_MMC.open(kWavPath, FILE_READ);
        if (!file || !file.seek(wav_.dataOffset)) {
            Serial.println("[WAV] SD reopen failed");
            if (file) file.close();
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        uint32_t fileOffset = 0;
        if (resumeByteOffset_ > wav_.dataOffset && resumeByteOffset_ < wav_.dataOffset + wav_.dataSize) {
            fileOffset = resumeByteOffset_ - wav_.dataOffset;
            fileOffset &= ~static_cast<uint32_t>(1);
            file.seek(wav_.dataOffset + fileOffset);
        }
        while (running_ && ready_) {
            if (psBuffer.audioRingFree() < kSdReadBytes) {
                vTaskDelay(pdMS_TO_TICKS(2));
                continue;
            }
            if (fileOffset >= wav_.dataSize) {
                file.seek(wav_.dataOffset);
                fileOffset = 0;
                continue;
            }
            const size_t request = min(static_cast<uint32_t>(kSdReadBytes), wav_.dataSize - fileOffset);
            const int bytesRead = file.read(sdReadBuffer_, request);
            if (bytesRead <= 0) {
                ++sdReadRetries_;
                Serial.println("[WAV] SD read retry");
                break;
            }
            sdBytesTotal_ += static_cast<uint32_t>(bytesRead);
            audioByteOffset_ = static_cast<uint32_t>(file.position());
            size_t written = 0;
            while (written < static_cast<size_t>(bytesRead) && running_) {
                written += psBuffer.audioRingWrite(sdReadBuffer_ + written, static_cast<size_t>(bytesRead) - written);
                if (written < static_cast<size_t>(bytesRead)) {
                    vTaskDelay(pdMS_TO_TICKS(1));
                }
            }
            fileOffset += static_cast<uint32_t>(bytesRead);
        }
        file.close();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    decodeTaskHandle_ = nullptr;
    tasksRunning_ = audioTaskHandle_ != nullptr;
    vTaskDelete(nullptr);
}

void AudioPlayer::mp3Task()
{
    bool exitTask = false;
    while (running_) {
        if (playbackPaused_) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        char path[kMaxPathLength] = {};
        snprintf(path, sizeof(path), "%s", currentMp3Path_);
        if (path[0] == '\0') {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        File file = SD_MMC.open(path, FILE_READ);
        if (!file) {
            ++sdReadRetries_;
            Serial.printf("[MP3] SD reopen failed: %s\r\n", path);
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        mp3dec_init(&mp3StreamDecoder_);
        if (resumeByteOffset_ > 0 && resumeByteOffset_ < file.size()) {
            const uint32_t seekOffset = resumeByteOffset_ > 4096 ? resumeByteOffset_ - 4096 : 0;
            file.seek(seekOffset);
        }
        size_t buffered = 0;
        bool eof = false;
        while (running_ && ready_) {
            if (playbackPaused_) {
                vTaskDelay(pdMS_TO_TICKS(10));
                continue;
            }
            while (!eof && buffered < kMp3InputBytes / 2) {
                const int got = file.read(mp3InputBuffer_ + buffered, kMp3InputBytes - buffered);
                if (got <= 0) {
                    eof = true;
                    break;
                }
                buffered += static_cast<size_t>(got);
                sdBytesTotal_ += static_cast<uint32_t>(got);
                audioByteOffset_ = static_cast<uint32_t>(file.position() > buffered ? file.position() - buffered : file.position());
            }
            if (buffered == 0 && eof) {
                if (musicPlaylistMode_ && musicCount_ > 0) {
                    musicIndex_ = (musicIndex_ + 1) % musicCount_;
                    snprintf(currentMp3Path_, sizeof(currentMp3Path_), "%s", musicFiles_[musicIndex_]);
                    psBuffer.audioRingReset();
                    Serial.printf("[MUSIC] next %s\r\n", currentMp3Path_);
                    break;
                }
                if (loopPlayback_) {
                    file.seek(0);
                    mp3dec_init(&mp3StreamDecoder_);
                    eof = false;
                    continue;
                }
                decodeFinished_ = true;
                currentMp3Path_[0] = '\0';
                prepared_ = false;
                Serial.printf("[MP3] decoded: %s\r\n", path);
                exitTask = true;
                break;
            }
            const size_t mp3PcmBytes = MINIMP3_MAX_SAMPLES_PER_FRAME * sizeof(mp3d_sample_t);
            if (psBuffer.audioRingFree() < mp3PcmBytes) {
                vTaskDelay(pdMS_TO_TICKS(2));
                continue;
            }
            memset(&mp3FrameInfo_, 0, sizeof(mp3FrameInfo_));
            const int samples = mp3dec_decode_frame(&mp3StreamDecoder_,
                                                    mp3InputBuffer_,
                                                    static_cast<int>(buffered),
                                                    mp3PcmBuffer_,
                                                    &mp3FrameInfo_);
            if (mp3FrameInfo_.frame_bytes > 0) {
                const size_t consumed = min(static_cast<size_t>(mp3FrameInfo_.frame_bytes), buffered);
                memmove(mp3InputBuffer_, mp3InputBuffer_ + consumed, buffered - consumed);
                buffered -= consumed;
                audioByteOffset_ = static_cast<uint32_t>(file.position() > buffered ? file.position() - buffered : file.position());
                if (samples > 0 && mp3FrameInfo_.channels > 0) {
                    channels_ = static_cast<uint16_t>(mp3FrameInfo_.channels);
                    const size_t pcmBytes = static_cast<size_t>(samples) * static_cast<size_t>(mp3FrameInfo_.channels) * sizeof(mp3d_sample_t);
                    size_t written = 0;
                    const uint8_t* pcm = reinterpret_cast<const uint8_t*>(mp3PcmBuffer_);
                    while (written < pcmBytes && running_) {
                        written += psBuffer.audioRingWrite(pcm + written, pcmBytes - written);
                        if (written < pcmBytes) {
                            vTaskDelay(pdMS_TO_TICKS(1));
                        }
                    }
                }
            } else if (eof) {
                buffered = 0;
            } else if (buffered == kMp3InputBytes) {
                memmove(mp3InputBuffer_, mp3InputBuffer_ + 1, buffered - 1);
                --buffered;
            } else {
                vTaskDelay(pdMS_TO_TICKS(1));
            }
        }
        file.close();
        if (exitTask) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    decodeTaskHandle_ = nullptr;
    tasksRunning_ = audioTaskHandle_ != nullptr;
    vTaskDelete(nullptr);
}

void AudioPlayer::runStats()
{
    const uint32_t now = millis();
    if (!ready_ || !tasksRunning_ || now - lastStatAt_ < 2000) {
        return;
    }
    const uint32_t elapsed = now - lastStatAt_;
    lastStatAt_ = now;
    const uint32_t sdBytes = sdBytesTotal_;
    const uint32_t audioBytes = audioBytesTotal_;
    const uint32_t sdRate = elapsed > 0 ? (sdBytes - lastSdBytes_) * 1000UL / elapsed : 0;
    const uint32_t audioRate = elapsed > 0 ? (audioBytes - lastAudioBytes_) * 1000UL / elapsed : 0;
    lastSdBytes_ = sdBytes;
    lastAudioBytes_ = audioBytes;
    Serial.printf("[AUDIO] port=%d buffer=%u/%u underflow=%lu sd_retry=%lu sd=%luB/s audio=%luB/s\r\n",
                  static_cast<int>(kAudioPort),
                  static_cast<unsigned>(psBuffer.audioRingUsed()),
                  static_cast<unsigned>(kAudioRingBytes),
                  static_cast<unsigned long>(underflows_),
                  static_cast<unsigned long>(sdReadRetries_),
                  static_cast<unsigned long>(sdRate),
                  static_cast<unsigned long>(audioRate));
}

}  // namespace TrainBoardAppInternal
