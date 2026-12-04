#ifndef Z_OS_FONT_H
#define Z_OS_FONT_H

#include "gfx.h"
#include "types.h"

#define FONT_CHAR_WIDTH 8
#define FONT_CHAR_HEIGHT 16
#define FONT_CN_WIDTH 16
#define FONT_CN_HEIGHT 16

u32 font_utf8_decode(const char *text, u32 *codepoint);
u16 utf8_to_gb2312(const char *text, u32 *consumed);
int draw_char_cn(struct gfx_surface *surface, i32 x, i32 y, const char *character, u32 color,
                 bool opaque, u32 background);
int draw_text_cn(struct gfx_surface *surface, i32 x, i32 y, const char *text, u32 color);
u32 text_width_cn(const char *text);

const u8 *font_glyph(char character);
u32 font_glyph_pixels(char character);
u32 font_glyph_row(char character, u32 row);
int font_draw_char(struct gfx_surface *surface, i32 x, i32 y, char character, u32 color,
                   bool opaque, u32 background);
int font_draw_text(struct gfx_surface *surface, i32 x, i32 y, const char *text, u32 color);
u32 font_text_width(const char *text);

#endif
