import os
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "kernel" / "gui" / "font_cn_data.h"
WIDTH = 16
HEIGHT = 16
FIRST_QU = 0xB0
LAST_QU = 0xD7
CELL_WIDTH = 94
CELL_COUNT = (LAST_QU - FIRST_QU + 1) * CELL_WIDTH
THRESHOLD = 96


def font_candidates():
    font_dir = Path(os.environ.get("WINDIR", r"C:\Windows")) / "Fonts"
    return [
        font_dir / "simsun.ttc",
        font_dir / "simhei.ttf",
        font_dir / "msyh.ttc",
        font_dir / "msyhbd.ttc",
        Path("/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc"),
        Path("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"),
    ]


def load_fonts():
    loaded = []
    for path in font_candidates():
        if path.exists():
            try:
                loaded.append((path.name, ImageFont.truetype(str(path), HEIGHT)))
            except OSError:
                pass
    if not loaded:
        raise SystemExit("no cjk font available")
    return loaded


def render(fonts, character):
    for name, font in fonts:
        image = Image.new("L", (WIDTH, HEIGHT), 0)
        draw = ImageDraw.Draw(image)
        draw.text((0, 0), character, fill=255, font=font)
        pixels = image.load()
        glyph = bytearray()
        lit = 0
        for row in range(HEIGHT):
            value = 0
            for col in range(WIDTH):
                if pixels[col, row] > THRESHOLD:
                    value |= 1 << (15 - col)
                    lit += 1
            glyph.append((value >> 8) & 0xFF)
            glyph.append(value & 0xFF)
        if lit > 0:
            return bytes(glyph), name, lit
    return bytes(WIDTH * HEIGHT // 8), "blank", 0


def gb2312_character(qu, wei):
    try:
        return bytes((qu, wei)).decode("gb2312")
    except UnicodeDecodeError:
        return None


def main():
    fonts = load_fonts()
    data = bytearray()
    entries = []
    valid = 0
    fallback = 0
    blank = []
    for qu in range(FIRST_QU, LAST_QU + 1):
        for wei in range(0xA1, 0xFF):
            cell = (qu - FIRST_QU) * CELL_WIDTH + (wei - 0xA1)
            character = gb2312_character(qu, wei)
            if character is None:
                data.extend(bytes(WIDTH * HEIGHT // 8))
                continue
            glyph, source, lit = render(fonts, character)
            if source != fonts[0][0]:
                fallback += 1
            if lit == 0:
                blank.append((qu, wei, character))
            data.extend(glyph)
            entries.append((ord(character), cell))
            valid += 1
    if len(data) != CELL_COUNT * 32:
        raise SystemExit(f"unexpected data size {len(data)}")
    if len(entries) != valid:
        raise SystemExit("entry mismatch")
    duplicate = len(entries) - len({entry[0] for entry in entries})
    if duplicate:
        raise SystemExit(f"duplicate unicode entries {duplicate}")
    entries.sort()
    lines = []
    lines.append("#ifndef Z_OS_FONT_CN_DATA_H")
    lines.append("#define Z_OS_FONT_CN_DATA_H")
    lines.append("")
    lines.append('#include "types.h"')
    lines.append("")
    lines.append("#define FONT_CN_WIDTH 16")
    lines.append("#define FONT_CN_HEIGHT 16")
    lines.append(f"#define FONT_CN_FIRST_QU 0x{FIRST_QU:02X}")
    lines.append(f"#define FONT_CN_LAST_QU 0x{LAST_QU:02X}")
    lines.append(f"#define FONT_CN_CELL_WIDTH {CELL_WIDTH}")
    lines.append(f"#define FONT_CN_CELL_COUNT {CELL_COUNT}")
    lines.append(f"#define FONT_CN_LOOKUP_COUNT {len(entries)}")
    lines.append("")
    lines.append("static const u8 font_cn_data[FONT_CN_CELL_COUNT * 32] = {")
    for offset in range(0, len(data), 16):
        chunk = data[offset:offset + 16]
        lines.append("    " + ", ".join(f"0x{value:02X}" for value in chunk) + ",")
    lines.append("};")
    lines.append("")
    lines.append("static const u32 font_cn_lookup[FONT_CN_LOOKUP_COUNT] = {")
    for offset in range(0, len(entries), 8):
        chunk = entries[offset:offset + 8]
        values = ", ".join(f"0x{(unicode_value << 16) | cell:08X}" for unicode_value, cell in chunk)
        lines.append("    " + values + ",")
    lines.append("};")
    lines.append("")
    lines.append("#endif")
    OUT.write_text("\n".join(lines) + "\n", encoding="ascii")
    print(f"font={fonts[0][0]} cells={CELL_COUNT} chars={valid} fallback={fallback}")
    print(f"blank={len(blank)} bytes={len(data)} lookup={len(entries) * 4}")
    if blank:
        print("blank-characters=" + " ".join(f"{value[2]}({value[0]:02X}{value[1]:02X})" for value in blank[:20]))


if __name__ == "__main__":
    main()
