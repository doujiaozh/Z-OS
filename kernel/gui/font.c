#include "font.h"
#include "font_cn_data.h"
#include "font_data.h"
#include "string.h"

u32 font_utf8_decode(const char *text, u32 *codepoint) {
    if (codepoint != NULL) {
        *codepoint = 0;
    }
    if (text == NULL || text[0] == 0) {
        return 0;
    }
    u8 first = (u8)text[0];
    if (first < 0x80) {
        if (codepoint != NULL) {
            *codepoint = first;
        }
        return 1;
    }
    u32 length = 0;
    u32 value = 0;
    if ((first & 0xE0U) == 0xC0U) {
        length = 2;
        value = first & 0x1FU;
    } else if ((first & 0xF0U) == 0xE0U) {
        length = 3;
        value = first & 0x0FU;
    } else if ((first & 0xF8U) == 0xF0U) {
        length = 4;
        value = first & 0x07U;
    } else {
        if (codepoint != NULL) {
            *codepoint = 0xFFFDU;
        }
        return 1;
    }
    for (u32 index = 1; index < length; index++) {
        u8 next = (u8)text[index];
        if ((next & 0xC0U) != 0x80U) {
            if (codepoint != NULL) {
                *codepoint = 0xFFFDU;
            }
            return 1;
        }
        value = (value << 6) | (next & 0x3FU);
    }
    if (value > 0x10FFFFU || (value >= 0xD800U && value <= 0xDFFFU)) {
        if (codepoint != NULL) {
            *codepoint = 0xFFFDU;
        }
        return 1;
    }
    if (length == 2 && value < 0x80U) {
        if (codepoint != NULL) {
            *codepoint = 0xFFFDU;
        }
        return 1;
    }
    if (length == 3 && value < 0x800U) {
        if (codepoint != NULL) {
            *codepoint = 0xFFFDU;
        }
        return 1;
    }
    if (length == 4 && value < 0x10000U) {
        if (codepoint != NULL) {
            *codepoint = 0xFFFDU;
        }
        return 1;
    }
    if (codepoint != NULL) {
        *codepoint = value;
    }
    return length;
}

static i32 font_cn_gb2312_for_codepoint(u32 codepoint) {
    u32 low = 0;
    u32 high = FONT_CN_LOOKUP_COUNT;
    while (low < high) {
        u32 middle = low + (high - low) / 2;
        u32 key = font_cn_lookup[middle] >> 16;
        if (key == codepoint) {
            u32 cell = font_cn_lookup[middle] & 0xFFFFU;
            u16 qu = (u16)(FONT_CN_FIRST_QU + cell / FONT_CN_CELL_WIDTH);
            u16 wei = (u16)(0xA1U + cell % FONT_CN_CELL_WIDTH);
            return (i32)((qu << 8) | wei);
        }
        if (key < codepoint) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return -1;
}

static const u8 *font_cn_glyph(u32 cell) {
    return font_cn_data + cell * 32;
}

static void font_draw_cn_glyph(struct gfx_surface *surface, i32 x, i32 y, const u8 *glyph,
                               u32 color, bool opaque, u32 background) {
    for (u32 row = 0; row < FONT_CN_HEIGHT; row++) {
        u32 bits = ((u32)glyph[row * 2] << 8) | glyph[row * 2 + 1];
        for (u32 column = 0; column < FONT_CN_WIDTH; column++) {
            bool set = (bits & (0x8000U >> column)) != 0;
            if (set) {
                gfx_plot(surface, x + (i32)column, y + (i32)row, color);
            } else if (opaque) {
                gfx_plot(surface, x + (i32)column, y + (i32)row, background);
            }
        }
    }
}

static void font_draw_cn_fallback(struct gfx_surface *surface, i32 x, i32 y, u32 color) {
    gfx_frame_rect(surface, x + 1, y + 1, FONT_CN_WIDTH - 2, FONT_CN_HEIGHT - 2, color);
    font_draw_char(surface, x + 4, y, '?', color, false, 0);
}

u16 utf8_to_gb2312(const char *text, u32 *consumed) {
    u32 codepoint = 0;
    u32 length = font_utf8_decode(text, &codepoint);
    if (consumed != NULL) {
        *consumed = length;
    }
    if (length == 0) {
        return 0;
    }
    if (codepoint < 0x80U) {
        return (u16)codepoint;
    }
    i32 gb2312 = font_cn_gb2312_for_codepoint(codepoint);
    if (gb2312 < 0) {
        return 0;
    }
    return (u16)gb2312;
}

int draw_char_cn(struct gfx_surface *surface, i32 x, i32 y, const char *character, u32 color,
                 bool opaque, u32 background) {
    if (surface == NULL || !surface->valid || character == NULL) {
        return -1;
    }
    u32 codepoint = 0;
    u32 advance = font_utf8_decode(character, &codepoint);
    if (advance == 0) {
        return 0;
    }
    if (codepoint < 0x80U) {
        font_draw_char(surface, x, y, (char)codepoint, color, opaque, background);
        return (int)advance;
    }
    i32 gb2312 = font_cn_gb2312_for_codepoint(codepoint);
    if (gb2312 < 0) {
        font_draw_cn_fallback(surface, x, y, color);
        return (int)advance;
    }
    u32 qu = (u32)gb2312 >> 8;
    u32 wei = (u32)gb2312 & 0xFFU;
    u32 cell = (qu - FONT_CN_FIRST_QU) * FONT_CN_CELL_WIDTH + (wei - 0xA1U);
    font_draw_cn_glyph(surface, x, y, font_cn_glyph(cell), color, opaque, background);
    return (int)advance;
}

int draw_text_cn(struct gfx_surface *surface, i32 x, i32 y, const char *text, u32 color) {
    if (surface == NULL || !surface->valid || text == NULL) {
        return -1;
    }
    i32 cursor = x;
    u32 index = 0;
    while (text[index] != 0) {
        u32 codepoint = 0;
        u32 advance = font_utf8_decode(text + index, &codepoint);
        if (advance == 0) {
            break;
        }
        u32 width = codepoint < 0x80U ? FONT_CHAR_WIDTH : FONT_CN_WIDTH;
        if (cursor + (i32)width > (i32)surface->width) {
            break;
        }
        draw_char_cn(surface, cursor, y, text + index, color, false, 0);
        cursor += (i32)width;
        index += advance;
    }
    return 0;
}

u32 text_width_cn(const char *text) {
    if (text == NULL) {
        return 0;
    }
    u32 width = 0;
    u32 index = 0;
    while (text[index] != 0) {
        u32 codepoint = 0;
        u32 advance = font_utf8_decode(text + index, &codepoint);
        if (advance == 0) {
            break;
        }
        width += codepoint < 0x80U ? FONT_CHAR_WIDTH : FONT_CN_WIDTH;
        index += advance;
    }
    return width;
}

const u8 *font_glyph(char character) {
    u32 code = (u8)character;
    if (code < FONT_FIRST_CHAR || code > FONT_LAST_CHAR) {
        code = (u32)'?';
    }
    return font8x16[code - FONT_FIRST_CHAR];
}

u32 font_glyph_pixels(char character) {
    const u8 *rows = font_glyph(character);
    u32 count = 0;
    for (u32 row = 0; row < FONT_CHAR_HEIGHT; row++) {
        u8 value = rows[row];
        while (value != 0) {
            count += value & 1U;
            value >>= 1;
        }
    }
    return count;
}

u32 font_glyph_row(char character, u32 row) {
    if (row >= FONT_CHAR_HEIGHT) {
        return 0;
    }
    return font_glyph(character)[row];
}

int font_draw_char(struct gfx_surface *surface, i32 x, i32 y, char character, u32 color,
                   bool opaque, u32 background) {
    if (surface == NULL || !surface->valid) {
        return -1;
    }
    const u8 *rows = font_glyph(character);
    for (u32 row = 0; row < FONT_CHAR_HEIGHT; row++) {
        u8 bits = rows[row];
        for (u32 column = 0; column < FONT_CHAR_WIDTH; column++) {
            bool set = (bits & (0x80U >> column)) != 0;
            if (set) {
                gfx_plot(surface, x + (i32)column, y + (i32)row, color);
            } else if (opaque) {
                gfx_plot(surface, x + (i32)column, y + (i32)row, background);
            }
        }
    }
    return 0;
}

int font_draw_text(struct gfx_surface *surface, i32 x, i32 y, const char *text, u32 color) {
    if (surface == NULL || !surface->valid || text == NULL) {
        return -1;
    }
    i32 cursor = x;
    for (u32 index = 0; text[index] != 0; index++) {
        if (surface->width != 0 && cursor + FONT_CHAR_WIDTH > (i32)surface->width) {
            break;
        }
        font_draw_char(surface, cursor, y, text[index], color, false, 0);
        cursor += FONT_CHAR_WIDTH;
    }
    return 0;
}

u32 font_text_width(const char *text) {
    if (text == NULL) {
        return 0;
    }
    return (u32)strlen(text) * FONT_CHAR_WIDTH;
}
