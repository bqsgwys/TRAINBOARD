#pragma once

#include <Arduino.h>

namespace TrainBoard {

// ESP32-S3-WROOM-1-N16R8 pins, derived from Schematic.asc net names.
namespace Hub75 {
constexpr int R1 = 4;    // P1.1
constexpr int G1 = 5;    // P1.2
constexpr int B1_PIN = 6;  // P1.3
constexpr int R2 = 7;    // P1.5
constexpr int G2 = 15;   // P1.6
constexpr int B2 = 16;   // P1.7
constexpr int E = 17;    // P1.8
constexpr int A = 18;    // P1.9
constexpr int ADDR_B = 8;  // P1.10
constexpr int C = 9;     // P1.11
constexpr int D = 10;    // P1.12
constexpr int CLK = 11;  // P1.13
constexpr int LAT = 12;  // P1.14
constexpr int OE = 13;   // P1.15
}  // namespace Hub75

namespace I2C {
constexpr int SDA = 2;   // DS3231 U10.7
constexpr int SCL = 1;   // DS3231 U10.8
constexpr uint32_t CLOCK_HZ = 400000;
}  // namespace I2C

namespace Audio {
constexpr int SDATA = 14;  // NS4168 U2.4
constexpr int BCLK = 21;   // NS4168 U2.3
constexpr int LRCLK = 47;  // NS4168 U2.2
constexpr int CTRL = -1;   // NS4168 CTRL is pulled up by R7; not routed to MCU.
}  // namespace Audio

namespace TfCard {
constexpr int D0 = 38;   // CARD1.7
constexpr int D1 = 48;   // CARD1.8
constexpr int D2 = 42;   // CARD1.1
constexpr int D3 = 41;   // CARD1.2
constexpr int CMD = 40;  // CARD1.3
constexpr int CLK = 39;  // CARD1.5
constexpr int CD = -1;   // No card detect pin in netlist.
}  // namespace TfCard

namespace Buttons {
constexpr int EN = -1;       // Reset line, not a GPIO input.
constexpr int BOOT = 0;      // SW2 / GPIO0.
constexpr int ANALOG_BUTTON = 3;  // SW3-SW6 resistor ladder on ADC1_CH2.
}  // namespace Buttons

namespace UsbUart {
constexpr int RXD0 = 44;  // U13 CH340C TXD -> ESP32-S3 RXD0.
constexpr int TXD0 = 43;  // ESP32-S3 TXD0 -> U13 CH340C RXD.
}  // namespace UsbUart

void initGpio();
bool initI2c();
bool initTfCard();
bool initAudio(uint32_t sampleRate = 44100);

}  // namespace TrainBoard
