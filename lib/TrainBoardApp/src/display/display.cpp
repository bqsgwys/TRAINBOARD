#include "../../../../include/trainboard_pins.h"
#include "../log/log.h"
#include "display.h"

namespace TrainBoardAppInternal {

namespace {
MatrixPanel_I2S_DMA* gDisplay = nullptr;
uint16_t gBlack;
uint16_t gRed;
uint16_t gGreen;
uint16_t gBlue;
uint16_t gWhite;
uint16_t gYellow;
uint16_t gCyan;
}

bool Hub75Display::setup()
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

    gDisplay = new MatrixPanel_I2S_DMA(config);
    if (!gDisplay || !gDisplay->begin()) {
        Serial.println("[HUB75] DMA begin failed");
        return false;
    }

    gDisplay->setBrightness8(kBrightness);
    gBlack = gDisplay->color565(0, 0, 0);
    gRed = gDisplay->color565(255, 0, 0);
    gGreen = gDisplay->color565(0, 255, 0);
    gBlue = gDisplay->color565(0, 0, 255);
    gWhite = gDisplay->color565(255, 255, 255);
    gYellow = gDisplay->color565(255, 255, 0);
    gCyan = gDisplay->color565(0, 255, 255);
    gDisplay->clearScreen();
    return true;
}

MatrixPanel_I2S_DMA* Hub75Display::panel() { return gDisplay; }
void Hub75Display::clear() { if (gDisplay) gDisplay->clearScreen(); }
void Hub75Display::drawFrame(const uint16_t* frame) { if (gDisplay && frame) gDisplay->drawRGBBitmap(0, 0, frame, kMatrixWidth, kMatrixHeight); }
void Hub75Display::drawRows(int16_t y, const uint16_t* rows, uint16_t rowCount) { if (gDisplay && rows && rowCount > 0) gDisplay->drawRGBBitmap(0, y, rows, kMatrixWidth, rowCount); }
uint16_t Hub75Display::black() { return gBlack; }
uint16_t Hub75Display::red() { return gRed; }
uint16_t Hub75Display::green() { return gGreen; }
uint16_t Hub75Display::blue() { return gBlue; }
uint16_t Hub75Display::white() { return gWhite; }
uint16_t Hub75Display::yellow() { return gYellow; }
uint16_t Hub75Display::cyan() { return gCyan; }

}  // namespace TrainBoardAppInternal
