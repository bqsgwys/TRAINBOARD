#include "trainboard_context.h"

namespace TrainBoardAppInternal {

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

    Serial.printf("[SD] try %s %lu kHz\r\n",
                  kSdOneBitMode ? "1-bit" : "4-bit",
                  static_cast<unsigned long>(kSdFastFreqKhz));
    if (!SD_MMC.begin("/sdcard", kSdOneBitMode, false, kSdFastFreqKhz, 5)) {
        Serial.printf("[SD] %s %lu kHz failed, retry %lu kHz\r\n",
                      kSdOneBitMode ? "1-bit" : "4-bit",
                      static_cast<unsigned long>(kSdFastFreqKhz),
                      static_cast<unsigned long>(kSdSafeFreqKhz));
        SD_MMC.end();
        if (!SD_MMC.begin("/sdcard", kSdOneBitMode, false, kSdSafeFreqKhz, 5)) {
            Serial.printf("[SD] %s %lu kHz failed, retry %lu kHz\r\n",
                          kSdOneBitMode ? "1-bit" : "4-bit",
                          static_cast<unsigned long>(kSdSafeFreqKhz),
                          static_cast<unsigned long>(kSdSlowFreqKhz));
            SD_MMC.end();
            if (!SD_MMC.begin("/sdcard", kSdOneBitMode, false, kSdSlowFreqKhz, 5)) {
                Serial.println("[SD] mount failed");
                return false;
            }
        }
    }

    Serial.printf("[SD] OK size=%llu MB\r\n", SD_MMC.cardSize() / (1024ULL * 1024ULL));
    return true;
}

void printRate(const char* label, size_t bytes, uint32_t elapsedMs)
{
    const uint64_t rate = elapsedMs > 0 ? static_cast<uint64_t>(bytes) * 1000ULL / elapsedMs : 0;
    Serial.printf("[SDTEST] %s: %u bytes in %lu ms = %llu B/s\r\n",
                  label,
                  static_cast<unsigned>(bytes),
                  static_cast<unsigned long>(elapsedMs),
                  static_cast<unsigned long long>(rate));
}

void benchmarkFileRead(const char* path, size_t chunkBytes)
{
    uint8_t* buffer = static_cast<uint8_t*>(malloc(chunkBytes));
    if (!buffer) {
        Serial.printf("[SDTEST] malloc failed for %u bytes\r\n", static_cast<unsigned>(chunkBytes));
        return;
    }

    File file = SD_MMC.open(path, FILE_READ);
    if (!file) {
        Serial.printf("[SDTEST] open read failed: %s\r\n", path);
        free(buffer);
        return;
    }

    size_t total = 0;
    const uint32_t start = millis();
    while (file.available()) {
        const int got = file.read(buffer, chunkBytes);
        if (got <= 0) {
            break;
        }
        total += static_cast<size_t>(got);
    }
    const uint32_t elapsed = millis() - start;

    file.close();
    char label[48];
    snprintf(label, sizeof(label), "read %s chunk=%u", path, static_cast<unsigned>(chunkBytes));
    printRate(label, total, elapsed);
    free(buffer);
}

void benchmarkWriteRead(size_t chunkBytes, size_t totalBytes)
{
    uint8_t* buffer = static_cast<uint8_t*>(malloc(chunkBytes));
    if (!buffer) {
        Serial.printf("[SDTEST] malloc failed for %u bytes\r\n", static_cast<unsigned>(chunkBytes));
        return;
    }
    for (size_t i = 0; i < chunkBytes; ++i) {
        buffer[i] = static_cast<uint8_t>(i);
    }

    const char* path = "/sd_bench.bin";
    File file = SD_MMC.open(path, FILE_WRITE);
    if (!file) {
        Serial.printf("[SDTEST] open write failed: %s\r\n", path);
        free(buffer);
        return;
    }

    size_t written = 0;
    uint32_t start = millis();
    while (written < totalBytes) {
        const size_t request = min(chunkBytes, totalBytes - written);
        const size_t done = file.write(buffer, request);
        if (done == 0) {
            break;
        }
        written += done;
    }
    file.flush();
    uint32_t elapsed = millis() - start;
    file.close();

    char label[48];
    snprintf(label, sizeof(label), "write chunk=%u", static_cast<unsigned>(chunkBytes));
    printRate(label, written, elapsed);

    file = SD_MMC.open(path, FILE_READ);
    if (!file) {
        Serial.printf("[SDTEST] reopen read failed: %s\r\n", path);
        free(buffer);
        return;
    }

    size_t readTotal = 0;
    start = millis();
    while (file.available()) {
        const int got = file.read(buffer, chunkBytes);
        if (got <= 0) {
            break;
        }
        readTotal += static_cast<size_t>(got);
    }
    elapsed = millis() - start;
    file.close();

    snprintf(label, sizeof(label), "read bench chunk=%u", static_cast<unsigned>(chunkBytes));
    printRate(label, readTotal, elapsed);
    SD_MMC.remove(path);
    free(buffer);
}

void runSdBenchmark()
{
    Serial.println("[SDTEST] boot SD benchmark, HUB75/I2S disabled");
    Serial.printf("[SDTEST] pins CLK=%d CMD=%d D0=%d D1=%d D2=%d D3=%d\r\n",
                  TrainBoard::TfCard::CLK,
                  TrainBoard::TfCard::CMD,
                  TrainBoard::TfCard::D0,
                  TrainBoard::TfCard::D1,
                  TrainBoard::TfCard::D2,
                  TrainBoard::TfCard::D3);

    const char* audioPath = kUseMp3Audio ? kMp3Path : kWavPath;
    benchmarkWriteRead(16 * 1024, 512 * 1024);
    benchmarkFileRead(audioPath, 16 * 1024);
    benchmarkWriteRead(32 * 1024, 512 * 1024);
    benchmarkFileRead(audioPath, 32 * 1024);
    benchmarkWriteRead(64 * 1024, 512 * 1024);
    benchmarkFileRead(audioPath, 64 * 1024);
    Serial.println("[SDTEST] done");
}

}  // namespace TrainBoardAppInternal
