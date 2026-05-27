# TRAINBOARD

PlatformIO project for the ESP32-S3-WROOM-1-N16R8 board in `../Schematic.asc`.

## Netlist-derived interfaces

| Interface | Net names | ESP32-S3 GPIO |
| --- | --- | --- |
| HUB75 P1 | R1/G1/B1/R2/G2/B2/E/A/B/C/D/CLK/LAT/OE | 4/5/6/7/15/16/17/18/8/9/10/11/12/13 |
| DS3231 RTC | SDA/SCL | 2/1 |
| NS4168 I2S amp | SDATA/BCLK/LRCLK | 14/21/47 |
| TF card SDMMC | D0/D1/D2/D3/CMD/CLK | 38/48/42/41/40/39 |
| Buttons | BOOT/ANABTN | 0/3 |
| CH340C UART | RXD/TXD | RXD0/TXD0, GPIO44/GPIO43 |

`src/main.cpp` initializes GPIO, I2C RTC, SD_MMC TF card, and I2S output as a bring-up skeleton.
