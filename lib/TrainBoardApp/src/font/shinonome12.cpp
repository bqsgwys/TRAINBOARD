#include "shinonome12.h"

namespace TrainBoardAppInternal {

uint32_t Shinonome12::nextCodepoint(const char*& text)
{
    const uint8_t first = static_cast<uint8_t>(*text++);
    if (first < 0x80) return first;
    if ((first & 0xe0) == 0xc0 && *text) {
        const uint8_t second = static_cast<uint8_t>(*text++);
        return ((first & 0x1f) << 6) | (second & 0x3f);
    }
    if ((first & 0xf0) == 0xe0 && text[0] && text[1]) {
        const uint8_t second = static_cast<uint8_t>(*text++);
        const uint8_t third = static_cast<uint8_t>(*text++);
        return ((first & 0x0f) << 12) | ((second & 0x3f) << 6) | (third & 0x3f);
    }
    if ((first & 0xf8) == 0xf0) {
        while ((*text & 0xc0) == 0x80) ++text;
    }
    return 0xfffd;
}

int32_t Shinonome12::findGlyph(uint32_t codepoint)
{
    if (codepoint > 0xffff) return -1;
    int32_t low = 0;
    int32_t high = static_cast<int32_t>(kShinonome12GlyphCount) - 1;
    while (low <= high) {
        const int32_t middle = low + (high - low) / 2;
        const uint16_t candidate = pgm_read_word(kShinonome12Codepoints + middle);
        if (candidate == codepoint) return middle;
        if (candidate < codepoint) low = middle + 1;
        else high = middle - 1;
    }
    return -1;
}

int16_t Shinonome12::textWidth(const char* text)
{
    if (!text) return 0;
    int16_t width = 0;
    while (*text) {
        const int32_t glyph = findGlyph(nextCodepoint(text));
        width += glyph >= 0 ? pgm_read_byte(kShinonome12Advances + glyph) : 12;
    }
    return width;
}

void Shinonome12::drawText(GFXcanvas16& canvas, int16_t x, int16_t y, const char* text, uint16_t color)
{
    if (!text) return;
    while (*text) {
        const int32_t glyph = findGlyph(nextCodepoint(text));
        if (glyph < 0) {
            x += 12;
            continue;
        }
        for (uint8_t row = 0; row < 12; ++row) {
            const uint16_t bits = pgm_read_word(kShinonome12Rows + glyph * 12 + row);
            for (uint8_t column = 0; column < 12; ++column) {
                if (bits & (1U << (11 - column))) {
                    canvas.drawPixel(x + column, y + row, color);
                }
            }
        }
        x += pgm_read_byte(kShinonome12Advances + glyph);
    }
}

}  // namespace TrainBoardAppInternal
