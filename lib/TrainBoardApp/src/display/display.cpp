#include "../../../../include/trainboard_pins.h"
#include "../log/log.h"
#include "display.h"

#include <Preferences.h>

namespace TrainBoardAppInternal {

namespace {
MatrixPanel_I2S_DMA* gDisplay = nullptr;
uint16_t* gBaseFrame = nullptr;
TaskHandle_t gOverlayTaskHandle = nullptr;
uint8_t gBrightness = kBrightness;
volatile bool gOverlayActive = false;
volatile StatusIcon gOverlayIcon = StatusIcon::Play;
volatile bool gOverlayTimezone = false;
volatile bool gOverlayDirectoryInitial = false;
volatile char gOverlayInitial = 'I';
volatile int8_t gOverlayTimezoneHours = 8;
volatile uint32_t gOverlayUntil = 0;
uint16_t gBlack;
uint16_t gRed;
uint16_t gGreen;
uint16_t gBlue;
uint16_t gWhite;
uint16_t gYellow;
uint16_t gCyan;

constexpr int16_t kIconSize = 16;
constexpr int16_t kIconX = kMatrixWidth - kIconSize;
constexpr int16_t kIconY = 0;
constexpr uint32_t kIconDurationMs = 2000;
constexpr char kDisplayNamespace[] = "tb_display";
constexpr char kBrightnessKey[] = "brightness";

void loadBrightness()
{
    Preferences preferences;
    if (!preferences.begin(kDisplayNamespace, true)) {
        Serial.println("[DISPLAY] brightness NVS open failed");
        return;
    }
    const uint16_t saved = preferences.getUShort(kBrightnessKey, kBrightness);
    preferences.end();
    if (saved >= kBrightnessMin && saved <= 255) {
        gBrightness = static_cast<uint8_t>(saved);
    }
    Serial.printf("[DISPLAY] brightness loaded=%u\r\n", gBrightness);
}

void saveBrightness()
{
    Preferences preferences;
    if (!preferences.begin(kDisplayNamespace, false)) {
        Serial.println("[DISPLAY] brightness NVS open failed");
        return;
    }
    const size_t written = preferences.putUShort(kBrightnessKey, gBrightness);
    preferences.end();
    if (written == 0) {
        Serial.println("[DISPLAY] brightness save failed");
    }
}

void drawIcon(StatusIcon icon)
{
    if (!gDisplay) return;
    gDisplay->fillRect(kIconX, kIconY, kIconSize, kIconSize, gBlack);
    const uint16_t color = gWhite;
    switch (icon) {
    case StatusIcon::Play:
        gDisplay->fillTriangle(kIconX + 5, 3, kIconX + 5, 12, kIconX + 12, 7, color);
        break;
    case StatusIcon::Pause:
        gDisplay->fillRect(kIconX + 4, 3, 3, 10, color);
        gDisplay->fillRect(kIconX + 9, 3, 3, 10, color);
        break;
    case StatusIcon::AudioOn:
    case StatusIcon::AudioOff:
        gDisplay->fillRect(kIconX + 3, 6, 3, 5, color);
        gDisplay->fillTriangle(kIconX + 6, 6, kIconX + 10, 3, kIconX + 10, 13, color);
        if (icon == StatusIcon::AudioOn) {
            gDisplay->drawLine(kIconX + 12, 5, kIconX + 14, 7, color);
            gDisplay->drawLine(kIconX + 14, 7, kIconX + 12, 10, color);
        } else {
            gDisplay->drawLine(kIconX + 11, 5, kIconX + 14, 11, color);
            gDisplay->drawLine(kIconX + 14, 5, kIconX + 11, 11, color);
        }
        break;
    case StatusIcon::BrightnessDown:
    case StatusIcon::BrightnessUp:
        gDisplay->drawCircle(kIconX + 6, 8, 3, color);
        gDisplay->drawLine(kIconX + 1, 8, kIconX + 2, 8, color);
        gDisplay->drawLine(kIconX + 10, 8, kIconX + 11, 8, color);
        gDisplay->drawLine(kIconX + 6, 3, kIconX + 6, 4, color);
        gDisplay->drawLine(kIconX + 6, 12, kIconX + 6, 13, color);
        gDisplay->drawLine(kIconX + 12, 11, kIconX + 15, 11, color);
        if (icon == StatusIcon::BrightnessUp) {
            gDisplay->drawLine(kIconX + 13, 10, kIconX + 13, 12, color);
        }
        break;
    }
}

void drawTimezoneOffset()
{
    if (!gDisplay) return;
    char text[4] = {};
    snprintf(text, sizeof(text), "%+d", gOverlayTimezoneHours);
    gDisplay->fillRect(kIconX, kIconY, kIconSize, kIconSize, gBlack);
    gDisplay->setTextWrap(false);
    gDisplay->setTextSize(1);
    gDisplay->setTextColor(gWhite);
    gDisplay->setCursor(kIconX + (strlen(text) == 2 ? 2 : 0), kIconY + 5);
    gDisplay->print(text);
}

void drawDirectoryInitial()
{
    if (!gDisplay) return;
    gDisplay->fillRect(kIconX, kIconY, kIconSize, kIconSize, gBlack);
    gDisplay->setTextWrap(false);
    gDisplay->setTextSize(2);
    gDisplay->setTextColor(gWhite);
    gDisplay->setCursor(kIconX + 2, kIconY + 1);
    gDisplay->print(static_cast<char>(gOverlayInitial));
}

void restoreIconArea()
{
    if (!gDisplay || !gBaseFrame) return;
    for (int16_t row = 0; row < kIconSize; ++row) {
        gDisplay->drawRGBBitmap(kIconX,
                                kIconY + row,
                                gBaseFrame + (kIconY + row) * kMatrixWidth + kIconX,
                                kIconSize,
                                1);
    }
}

void overlayTask(void*)
{
    while (true) {
        if (gOverlayActive) {
            if (static_cast<int32_t>(millis() - gOverlayUntil) >= 0) {
                gOverlayActive = false;
                restoreIconArea();
            } else {
                if (gOverlayTimezone) drawTimezoneOffset();
                else if (gOverlayDirectoryInitial) drawDirectoryInitial();
                else drawIcon(gOverlayIcon);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
}

bool Hub75Display::setup()
{
    loadBrightness();
    HUB75_I2S_CFG config(kPanelWidth, kPanelHeight, kChainLength);

    config.gpio.r1 = TrainBoard::Hub75::R1;
    // This panel's HUB75 G/B data channels are wired in reverse.
    // Correct them here so all GFX, image and video RGB565 data use standard RGB.
    config.gpio.g1 = TrainBoard::Hub75::B1_PIN;
    config.gpio.b1 = TrainBoard::Hub75::G1;
    config.gpio.r2 = TrainBoard::Hub75::R2;
    config.gpio.g2 = TrainBoard::Hub75::B2;
    config.gpio.b2 = TrainBoard::Hub75::G2;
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

    gDisplay = new MatrixPanel_I2S_DMA(config);
    if (!gDisplay || !gDisplay->begin()) {
        Serial.println("[HUB75] DMA begin failed");
        return false;
    }

    gDisplay->setRotation(2);
    gDisplay->setBrightness8(gBrightness);
    gBlack = gDisplay->color565(0, 0, 0);
    gRed = gDisplay->color565(255, 0, 0);
    gGreen = gDisplay->color565(0, 255, 0);
    gBlue = gDisplay->color565(0, 0, 255);
    gWhite = gDisplay->color565(255, 255, 255);
    gYellow = gDisplay->color565(255, 255, 0);
    gCyan = gDisplay->color565(0, 255, 255);
    gDisplay->clearScreen();
    gBaseFrame = static_cast<uint16_t*>(psramFound() ? ps_malloc(kMatrixWidth * kMatrixHeight * sizeof(uint16_t))
                                                     : malloc(kMatrixWidth * kMatrixHeight * sizeof(uint16_t)));
    if (!gBaseFrame) {
        Serial.println("[HUB75] overlay buffer alloc failed");
        return false;
    }
    memset(gBaseFrame, 0, kMatrixWidth * kMatrixHeight * sizeof(uint16_t));
    if (xTaskCreate(overlayTask, "display_overlay", 3072, nullptr, 2, &gOverlayTaskHandle) != pdPASS) {
        gOverlayTaskHandle = nullptr;
        Serial.println("[HUB75] overlay task create failed");
        return false;
    }
    return true;
}

MatrixPanel_I2S_DMA* Hub75Display::panel() { return gDisplay; }
void Hub75Display::clear()
{
    if (!gDisplay) return;
    gDisplay->clearScreen();
    if (gBaseFrame) memset(gBaseFrame, 0, kMatrixWidth * kMatrixHeight * sizeof(uint16_t));
    if (gOverlayActive) {
        if (gOverlayTimezone) drawTimezoneOffset();
        else if (gOverlayDirectoryInitial) drawDirectoryInitial();
        else drawIcon(gOverlayIcon);
    }
}
void Hub75Display::drawFrame(const uint16_t* frame)
{
    if (!gDisplay || !frame) return;
    if (gBaseFrame) memcpy(gBaseFrame, frame, kMatrixWidth * kMatrixHeight * sizeof(uint16_t));
    gDisplay->drawRGBBitmap(0, 0, frame, kMatrixWidth, kMatrixHeight);
    if (gOverlayActive) {
        if (gOverlayTimezone) drawTimezoneOffset();
        else if (gOverlayDirectoryInitial) drawDirectoryInitial();
        else drawIcon(gOverlayIcon);
    }
}
void Hub75Display::drawRows(int16_t y, const uint16_t* rows, uint16_t rowCount)
{
    if (!gDisplay || !rows || rowCount == 0) return;
    if (gBaseFrame && y >= 0 && y + rowCount <= kMatrixHeight) {
        memcpy(gBaseFrame + y * kMatrixWidth, rows, rowCount * kMatrixWidth * sizeof(uint16_t));
    }
    gDisplay->drawRGBBitmap(0, y, rows, kMatrixWidth, rowCount);
    if (gOverlayActive) {
        if (gOverlayTimezone) drawTimezoneOffset();
        else if (gOverlayDirectoryInitial) drawDirectoryInitial();
        else drawIcon(gOverlayIcon);
    }
}
void Hub75Display::adjustBrightness(int16_t delta)
{
    if (!gDisplay) return;
    const int16_t next = constrain(static_cast<int16_t>(gBrightness) + delta,
                                   static_cast<int16_t>(kBrightnessMin),
                                   static_cast<int16_t>(255));
    gBrightness = static_cast<uint8_t>(next);
    gDisplay->setBrightness8(gBrightness);
    saveBrightness();
    Serial.printf("[DISPLAY] brightness=%u\r\n", gBrightness);
}
uint8_t Hub75Display::brightness() { return gBrightness; }
void Hub75Display::showStatusIcon(StatusIcon icon)
{
    if (!gDisplay) return;
    gOverlayTimezone = false;
    gOverlayDirectoryInitial = false;
    gOverlayIcon = icon;
    gOverlayUntil = millis() + kIconDurationMs;
    gOverlayActive = true;
    drawIcon(icon);
}
void Hub75Display::showDirectoryInitial(char initial)
{
    if (!gDisplay) return;
    if (initial >= 'a' && initial <= 'z') {
        initial = static_cast<char>(initial - 'a' + 'A');
    }
    if (initial < 32 || initial > 126) {
        initial = '?';
    }
    gOverlayInitial = initial;
    gOverlayTimezone = false;
    gOverlayDirectoryInitial = true;
    gOverlayUntil = millis() + kIconDurationMs;
    gOverlayActive = true;
    drawDirectoryInitial();
}
void Hub75Display::showTimezoneOffset(int8_t offsetHours)
{
    if (!gDisplay) return;
    gOverlayTimezoneHours = offsetHours;
    gOverlayTimezone = true;
    gOverlayDirectoryInitial = false;
    gOverlayUntil = millis() + kIconDurationMs;
    gOverlayActive = true;
    drawTimezoneOffset();
}
uint16_t Hub75Display::black() { return gBlack; }
uint16_t Hub75Display::red() { return gRed; }
uint16_t Hub75Display::green() { return gGreen; }
uint16_t Hub75Display::blue() { return gBlue; }
uint16_t Hub75Display::white() { return gWhite; }
uint16_t Hub75Display::yellow() { return gYellow; }
uint16_t Hub75Display::cyan() { return gCyan; }

}  // namespace TrainBoardAppInternal
