#include "../../../../include/trainboard_pins.h"
#include "../log/log.h"
#include "display.h"

namespace TrainBoardAppInternal {

MatrixPanel_I2S_DMA* display = nullptr;
uint16_t cBlack;
uint16_t cRed;
uint16_t cGreen;
uint16_t cBlue;
uint16_t cWhite;
uint16_t cYellow;
uint16_t cCyan;

void displaySetup()
{
    initDisplay();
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

}  // namespace TrainBoardAppInternal
