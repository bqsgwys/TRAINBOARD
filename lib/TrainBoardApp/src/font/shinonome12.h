#pragma once

#include <Arduino.h>
#include <Adafruit_GFX.h>

namespace TrainBoardAppInternal {

extern const uint16_t kShinonome12Codepoints[] PROGMEM;
extern const uint8_t kShinonome12Advances[] PROGMEM;
extern const uint16_t kShinonome12Rows[] PROGMEM;
extern const size_t kShinonome12GlyphCount;

class Shinonome12 {
public:
    static int16_t textWidth(const char* text);
    static void drawText(GFXcanvas16& canvas, int16_t x, int16_t y, const char* text, uint16_t color);

private:
    static uint32_t nextCodepoint(const char*& text);
    static int32_t findGlyph(uint32_t codepoint);
};

}  // namespace TrainBoardAppInternal
