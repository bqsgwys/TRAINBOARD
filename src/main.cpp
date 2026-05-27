#include <Arduino.h>
#include <SD_MMC.h>
#include <driver/i2s.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

#include "trainboard_pins.h"

namespace {

constexpr uint16_t kPanelWidth = 64;
constexpr uint16_t kPanelHeight = 32;
constexpr uint8_t kChainLength = 2;
constexpr uint16_t kMatrixWidth = kPanelWidth * kChainLength;
constexpr uint16_t kMatrixHeight = kPanelHeight;
constexpr uint8_t kBrightness = 80;
constexpr uint16_t kFrameMs = 40;  // 25 FPS

constexpr char kWavPath[] = "/example.wav";
constexpr i2s_port_t kAudioPort = I2S_NUM_1;
constexpr size_t kAudioReadBytes = 2048;
constexpr size_t kSdReadBytes = 16 * 1024;
constexpr size_t kAudioRingBytes = 1024 * 1024;

MatrixPanel_I2S_DMA* display = nullptr;

uint8_t audioReadBuffer[kAudioReadBytes];
uint8_t sdReadBuffer[kSdReadBytes];
int16_t monoExpandBuffer[kAudioReadBytes];
uint8_t* audioRing = nullptr;
size_t ringRead = 0;
size_t ringWrite = 0;
size_t ringUsed = 0;
portMUX_TYPE ringMux = portMUX_INITIALIZER_UNLOCKED;

struct WavInfo {
    uint16_t channels = 0;
    uint32_t sampleRate = 0;
    uint16_t bitsPerSample = 0;
    uint32_t dataOffset = 0;
    uint32_t dataSize = 0;
    uint32_t remaining = 0;
};

WavInfo wav;
bool audioReady = false;
bool i2sInstalled = false;
TaskHandle_t audioTaskHandle = nullptr;
TaskHandle_t sdTaskHandle = nullptr;
volatile uint32_t audioUnderflows = 0;
volatile uint32_t sdReadRetries = 0;
volatile uint32_t sdBytesTotal = 0;
volatile uint32_t audioBytesTotal = 0;

uint16_t cBlack;
uint16_t cRed;
uint16_t cGreen;
uint16_t cBlue;
uint16_t cWhite;
uint16_t cYellow;
uint16_t cCyan;

uint16_t readLe16(const uint8_t* p)
{
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t readLe32(const uint8_t* p)
{
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

void initDisplay()
{
    HUB75_I2S_CFG config(kPanelWidth, kPanelHeight, kChainLength);

    config.gpio.r1 = TrainBoard::Hub75::R1;
    config.gpio.g1 = TrainBoard::Hub75::G1;
    config.gpio.b1 = TrainBoard::Hub75::B1_PIN;
    config.gpio.r2 = TrainBoard::Hub75::R2;
    config.gpio.g2 = TrainBoard::Hub75::G2;
    config.gpio.b2 = TrainBoard::Hub75::B2;
    config.gpio.a = TrainBoard::Hub75::A;
    config.gpio.b = TrainBoard::Hub75::ADDR_B;
    config.gpio.c = TrainBoard::Hub75::C;
    config.gpio.d = TrainBoard::Hub75::D;
    config.gpio.e = TrainBoard::Hub75::E;
    config.gpio.clk = TrainBoard::Hub75::CLK;
    config.gpio.lat = TrainBoard::Hub75::LAT;
    config.gpio.oe = TrainBoard::Hub75::OE;
    config.clkphase = false;
    config.driver = HUB75_I2S_CFG::SHIFTREG;

    display = new MatrixPanel_I2S_DMA(config);
    if (!display || !display->begin()) {
        Serial.println("[HUB75] DMA begin failed");
        while (true) {
            delay(1000);
        }
    }

    display->setBrightness8(kBrightness);
    cBlack = display->color565(0, 0, 0);
    cRed = display->color565(255, 0, 0);
    cGreen = display->color565(0, 255, 0);
    cBlue = display->color565(0, 0, 255);
    cWhite = display->color565(255, 255, 255);
    cYellow = display->color565(255, 255, 0);
    cCyan = display->color565(0, 255, 255);
    display->clearScreen();
}

bool mountSdCard()
{
    SD_MMC.setPins(TrainBoard::TfCard::CLK,
                   TrainBoard::TfCard::CMD,
                   TrainBoard::TfCard::D0,
                   TrainBoard::TfCard::D1,
                   TrainBoard::TfCard::D2,
                   TrainBoard::TfCard::D3);

    if (!SD_MMC.begin("/sdcard", true, false, 10000, 5)) {
        Serial.println("[SD] 1-bit 10MHz failed, retry 400kHz");
        SD_MMC.end();
        if (!SD_MMC.begin("/sdcard", true, false, 400, 5)) {
            Serial.println("[SD] mount failed");
            return false;
        }
    }

    Serial.printf("[SD] OK size=%llu MB\r\n", SD_MMC.cardSize() / (1024ULL * 1024ULL));
    return true;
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
    Serial.printf("[WAV] PSRAM ring=%u bytes\r\n", static_cast<unsigned>(kAudioRingBytes));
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
        if (wav.channels == 2) {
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

}  // namespace

void setup()
{
    delay(5000);
    Serial.begin(115200);
    const uint32_t start = millis();
    while (!Serial && millis() - start < 2000) {
        delay(10);
    }

    Serial.println();
    Serial.println("TRAINBOARD DMA animation + WAV audio");

    initDisplay();

    if (mountSdCard() && prepareWavBuffer()) {
        audioReady = initAudio(wav.sampleRate);
    }

    if (audioReady) {
        xTaskCreatePinnedToCore(sdReadTask,
                                "sd_audio",
                                8192,
                                nullptr,
                                4,
                                &sdTaskHandle,
                                0);

        const uint32_t waitStart = millis();
        while (ringUsedBytes() < 512 * 1024 && millis() - waitStart < 5000) {
            delay(10);
        }

        xTaskCreatePinnedToCore(audioTask,
                                "audio",
                                8192,
                                nullptr,
                                5,
                                &audioTaskHandle,
                                0);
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
}

void loop()
{
    static uint32_t lastFrame = 0;
    static uint32_t lastAudioStat = 0;
    static uint32_t lastSdBytes = 0;
    static uint32_t lastAudioBytes = 0;
    const uint32_t now = millis();

    if (now - lastFrame >= kFrameMs) {
        lastFrame += kFrameMs;
        drawAnimationFrame();
    }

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
