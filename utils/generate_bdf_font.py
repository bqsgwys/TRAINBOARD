from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "lib" / "bdf" / "12px-shinonome-gothic-regular.bdf"
OUTPUT = ROOT / "lib" / "TrainBoardApp" / "src" / "font" / "shinonome12_data.cpp"


def parse_bdf(path):
    glyphs = []
    lines = path.read_text(encoding="ascii", errors="strict").splitlines()
    i = 0
    while i < len(lines):
        if not lines[i].startswith("STARTCHAR "):
            i += 1
            continue
        encoding = -1
        advance = 12
        bbx = (0, 0, 0, 0)
        bitmap = []
        i += 1
        while i < len(lines) and lines[i] != "ENDCHAR":
            line = lines[i]
            if line.startswith("ENCODING "):
                encoding = int(line.split()[1])
            elif line.startswith("DWIDTH "):
                advance = int(line.split()[1])
            elif line.startswith("BBX "):
                values = [int(value) for value in line.split()[1:]]
                bbx = tuple(values)
            elif line == "BITMAP":
                i += 1
                while i < len(lines) and lines[i] != "ENDCHAR":
                    bitmap.append(int(lines[i], 16))
                    i += 1
                break
            i += 1

        if 0 <= encoding <= 0xFFFF:
            width, height, x_offset, y_offset = bbx
            rows = [0] * 12
            top = 10 - (y_offset + height)
            byte_width = (width + 7) // 8
            source_bits = byte_width * 8
            for source_y, bits in enumerate(bitmap[:height]):
                destination_y = top + source_y
                if not 0 <= destination_y < 12:
                    continue
                row = 0
                for source_x in range(width):
                    if bits & (1 << (source_bits - 1 - source_x)):
                        destination_x = x_offset + source_x
                        if 0 <= destination_x < 12:
                            row |= 1 << (11 - destination_x)
                rows[destination_y] = row
            glyphs.append((encoding, max(1, min(12, advance)), rows))
        i += 1
    return sorted(glyphs)


def format_values(values, formatter, per_line):
    rows = []
    for start in range(0, len(values), per_line):
        rows.append("    " + ", ".join(formatter(value) for value in values[start:start + per_line]) + ",")
    return "\n".join(rows)


def main():
    glyphs = parse_bdf(SOURCE)
    codepoints = [glyph[0] for glyph in glyphs]
    advances = [glyph[1] for glyph in glyphs]
    bitmap_rows = [row for glyph in glyphs for row in glyph[2]]

    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    OUTPUT.write_text(
        """#include "shinonome12.h"

namespace TrainBoardAppInternal {

const uint16_t kShinonome12Codepoints[] PROGMEM = {
%s
};

const uint8_t kShinonome12Advances[] PROGMEM = {
%s
};

const uint16_t kShinonome12Rows[] PROGMEM = {
%s
};

const size_t kShinonome12GlyphCount = %d;

}  // namespace TrainBoardAppInternal
"""
        % (
            format_values(codepoints, lambda value: f"0x{value:04x}", 12),
            format_values(advances, str, 24),
            format_values(bitmap_rows, lambda value: f"0x{value:03x}", 12),
            len(glyphs),
        ),
        encoding="ascii",
        newline="\n",
    )
    print(f"generated {OUTPUT} with {len(glyphs)} glyphs")


if __name__ == "__main__":
    main()
