#include "utils.h"

namespace TrainBoardAppInternal {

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

bool endsWithIgnoreCase(const char* text, const char* suffix)
{
    const size_t textLen = strlen(text);
    const size_t suffixLen = strlen(suffix);
    if (suffixLen > textLen) {
        return false;
    }
    return strcasecmp(text + textLen - suffixLen, suffix) == 0;
}

}  // namespace TrainBoardAppInternal
