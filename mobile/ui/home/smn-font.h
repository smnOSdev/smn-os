#ifndef SMN_FONT_H
#define SMN_FONT_H

#include "smn-gfx.h"

#include <stddef.h>

typedef struct {
    unsigned char *data;
    size_t data_size;
    void *info;
    int ascent;
    int descent;
    int line_gap;
} SMNFont;

int smn_font_load(SMNFont *font, const char *path);
void smn_font_destroy(SMNFont *font);

int smn_font_width(const SMNFont *font,
                   const char *text, int pixel_height);

int smn_font_draw(SMNGfx *gfx, const SMNFont *font,
                  const char *text, int x, int y,
                  int pixel_height, unsigned color,
                  unsigned char alpha);

#endif
