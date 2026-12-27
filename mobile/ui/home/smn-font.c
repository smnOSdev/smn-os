#include "smn-font.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wunused-function"
#endif

#define STB_TRUETYPE_IMPLEMENTATION
#include "third_party/stb_truetype.h"

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

static stbtt_fontinfo *font_info(const SMNFont *font)
{
    return (stbtt_fontinfo *)font->info;
}

int smn_font_load(SMNFont *font, const char *path)
{
    if (!font || !path)
        return -1;

    memset(font, 0, sizeof(*font));

    FILE *file = fopen(path, "rb");
    if (!file)
        return -1;

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return -1;
    }

    long length = ftell(file);

    if (length <= 0 || length > 16L * 1024L * 1024L) {
        fclose(file);
        return -1;
    }

    rewind(file);

    font->data = malloc((size_t)length);
    if (!font->data) {
        fclose(file);
        return -1;
    }

    font->data_size = (size_t)length;

    if (fread(font->data, 1, font->data_size, file)
        != font->data_size) {
        fclose(file);
        smn_font_destroy(font);
        return -1;
    }

    fclose(file);

    int offset = stbtt_GetFontOffsetForIndex(font->data, 0);
    if (offset < 0) {
        smn_font_destroy(font);
        return -1;
    }

    stbtt_fontinfo *info = calloc(1, sizeof(*info));
    if (!info) {
        smn_font_destroy(font);
        return -1;
    }

    if (!stbtt_InitFont(info, font->data, offset)) {
        free(info);
        smn_font_destroy(font);
        return -1;
    }

    stbtt_GetFontVMetrics(
        info, &font->ascent, &font->descent, &font->line_gap);

    font->info = info;
    return 0;
}

void smn_font_destroy(SMNFont *font)
{
    if (!font)
        return;

    free(font->info);
    free(font->data);
    memset(font, 0, sizeof(*font));
}

/* Decode UTF-8, replacing malformed sequences with U+FFFD. */
static unsigned next_codepoint(const unsigned char **cursor)
{
    const unsigned char *p = *cursor;
    unsigned c = p[0];

    if (c < 0x80U) {
        *cursor = p + 1;
        return c;
    }

    if ((c & 0xE0U) == 0xC0U &&
        (p[1] & 0xC0U) == 0x80U) {
        unsigned cp = ((c & 0x1FU) << 6) | (p[1] & 0x3FU);
        if (cp >= 0x80U) {
            *cursor = p + 2;
            return cp;
        }
    }

    if ((c & 0xF0U) == 0xE0U &&
        (p[1] & 0xC0U) == 0x80U &&
        (p[2] & 0xC0U) == 0x80U) {
        unsigned cp = ((c & 0x0FU) << 12) |
                      ((p[1] & 0x3FU) << 6) |
                      (p[2] & 0x3FU);

        if (cp >= 0x800U && !(cp >= 0xD800U && cp <= 0xDFFFU)) {
            *cursor = p + 3;
            return cp;
        }
    }

    if ((c & 0xF8U) == 0xF0U &&
        (p[1] & 0xC0U) == 0x80U &&
        (p[2] & 0xC0U) == 0x80U &&
        (p[3] & 0xC0U) == 0x80U) {
        unsigned cp = ((c & 0x07U) << 18) |
                      ((p[1] & 0x3FU) << 12) |
                      ((p[2] & 0x3FU) << 6) |
                      (p[3] & 0x3FU);

        if (cp >= 0x10000U && cp <= 0x10FFFFU) {
            *cursor = p + 4;
            return cp;
        }
    }

    *cursor = p + 1;
    return 0xFFFDU;
}

int smn_font_width(const SMNFont *font,
                   const char *text, int pixel_height)
{
    if (!font || !font->info || !text || pixel_height <= 0)
        return -1;

    stbtt_fontinfo *info = font_info(font);
    float scale = stbtt_ScaleForPixelHeight(
        info, (float)pixel_height);

    double width = 0.0;
    unsigned previous = 0;
    const unsigned char *p = (const unsigned char *)text;

    while (*p) {
        unsigned cp = next_codepoint(&p);

        if (previous) {
            width += (double)stbtt_GetCodepointKernAdvance(
                info, (int)previous, (int)cp) * scale;
        }

        int advance = 0;
        int bearing = 0;

        stbtt_GetCodepointHMetrics(
            info, (int)cp, &advance, &bearing);

        (void)bearing;
        width += (double)advance * scale;
        previous = cp;

        if (width >= (double)INT_MAX)
            return INT_MAX;
    }

    return (int)lround(width);
}

int smn_font_draw(SMNGfx *gfx, const SMNFont *font,
                  const char *text, int x, int y,
                  int pixel_height, unsigned color,
                  unsigned char alpha)
{
    if (!gfx || !gfx->canvas || !font || !font->info ||
        !text || pixel_height <= 0)
        return -1;

    if (alpha == 0)
        return 0;

    stbtt_fontinfo *info = font_info(font);
    float scale = stbtt_ScaleForPixelHeight(
        info, (float)pixel_height);

    int baseline = y + (int)lroundf((float)font->ascent * scale);
    int pen_x = x;
    unsigned previous = 0;

    const unsigned char *p = (const unsigned char *)text;

    while (*p) {
        unsigned cp = next_codepoint(&p);

        if (previous) {
            int kern = stbtt_GetCodepointKernAdvance(
                info, (int)previous, (int)cp);

            pen_x += (int)lroundf((float)kern * scale);
        }

        int width = 0, height = 0;
        int xoff = 0, yoff = 0;

        unsigned char *bitmap = stbtt_GetCodepointBitmap(
            info, scale, scale, (int)cp,
            &width, &height, &xoff, &yoff);

        if (bitmap) {
            for (int gy = 0; gy < height; ++gy) {
                for (int gx = 0; gx < width; ++gx) {
                    unsigned coverage =
                        bitmap[(size_t)gy * (size_t)width +
                               (size_t)gx];

                    unsigned effective =
                        (coverage * (unsigned)alpha + 127U) / 255U;

                    if (effective != 0) {
                        smn_gfx_pixel(
                            gfx,
                            pen_x + xoff + gx,
                            baseline + yoff + gy,
                            color,
                            (uint8_t)effective);
                    }
                }
            }

            free(bitmap);
        }

        int advance = 0;
        int bearing = 0;

        stbtt_GetCodepointHMetrics(
            info, (int)cp, &advance, &bearing);

        (void)bearing;
        pen_x += (int)lroundf((float)advance * scale);
        previous = cp;
    }

    return pen_x - x;
}
