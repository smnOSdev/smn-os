#define _POSIX_C_SOURCE 200809L
#include "smn-home.h"
#include "smn-font.h"

#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>


static SMNFont regular_font;
static SMNFont bold_font;
static int regular_ready;
static int bold_ready;

static int font_height(int scale)
{
    if (scale < 1) scale = 1;
    if (scale > 8) scale = 8;
    return scale * 10 + 6;
}

static int load_font_file(SMNFont *font,
                          const char *system_path,
                          const char *local_path)
{
    if (smn_font_load(font, system_path) == 0)
        return 0;

    return smn_font_load(font, local_path);
}

static void text(SMNGfx *g, const char *s, int x, int y,
                 int scale, uint32_t color, uint8_t alpha)
{
    if (regular_ready)
        smn_font_draw(g, &regular_font, s, x, y,
                      font_height(scale), color, alpha);
}

static void text_bold(SMNGfx *g, const char *s, int x, int y,
                      int scale, uint32_t color, uint8_t alpha)
{
    const SMNFont *font =
        bold_ready ? &bold_font : &regular_font;

    if (regular_ready)
        smn_font_draw(g, font, s, x, y,
                      font_height(scale), color, alpha);
}

static void centered_text(SMNGfx *g, const char *s, int cx, int y,
                          int scale, uint32_t color, uint8_t alpha)
{
    if (!regular_ready)
        return;

    int px = font_height(scale);
    int width = smn_font_width(&regular_font, s, px);

    if (width >= 0)
        text(g, s, cx - width / 2, y, scale, color, alpha);
}


static void glass_panel(SMNGfx *g, int x, int y, int w, int h,
                        int radius, uint32_t tint)
{
    (void)tint;

    smn_gfx_rounded_rect(
        g, x, y + 3, w, h, radius, 0x020610, 55);

    smn_gfx_rounded_rect(
        g, x, y, w, h, radius, 0x101A29, 150);

    smn_gfx_rounded_rect(
        g, x + 2, y + 2, w - 4, h / 2,
        radius > 3 ? radius - 3 : radius,
        0xB8C9DE, 9);

    smn_gfx_rounded_rect_outline(
        g, x, y, w, h, radius, 1, 0xC3D2E3, 75);

    smn_gfx_line(
        g, x + radius, y + 1,
        x + w - radius, y + 1,
        0xEEF4FB, 40);
}



/* SMN Aurora: antialiased icon primitives. */

static void icon_aa_line(SMNGfx *g,
                         float x0, float y0,
                         float x1, float y1,
                         float thickness,
                         uint32_t color, uint8_t alpha)
{
    if (!g || !g->canvas || thickness <= 0.0f)
        return;

    float pad = thickness * 0.5f + 1.0f;

    int min_x = (int)floorf(fminf(x0, x1) - pad);
    int max_x = (int)ceilf(fmaxf(x0, x1) + pad);
    int min_y = (int)floorf(fminf(y0, y1) - pad);
    int max_y = (int)ceilf(fmaxf(y0, y1) + pad);

    if (min_x < 0) min_x = 0;
    if (min_y < 0) min_y = 0;
    if (max_x >= g->width) max_x = g->width - 1;
    if (max_y >= g->height) max_y = g->height - 1;

    float dx = x1 - x0;
    float dy = y1 - y0;
    float len2 = dx * dx + dy * dy;
    float half = thickness * 0.5f;

    for (int y = min_y; y <= max_y; ++y) {
        for (int x = min_x; x <= max_x; ++x) {
            float px = (float)x + 0.5f;
            float py = (float)y + 0.5f;
            float t = 0.0f;

            if (len2 > 0.0001f) {
                t = ((px-x0)*dx + (py-y0)*dy) / len2;
                if (t < 0.0f) t = 0.0f;
                if (t > 1.0f) t = 1.0f;
            }

            float ex = px - (x0 + t*dx);
            float ey = py - (y0 + t*dy);
            float d = sqrtf(ex*ex + ey*ey);
            float coverage = half + 0.5f - d;

            if (coverage <= 0.0f)
                continue;
            if (coverage > 1.0f)
                coverage = 1.0f;

            unsigned a = (unsigned)(
                coverage * (float)alpha + 0.5f);

            smn_gfx_pixel(g, x, y, color, (uint8_t)a);
        }
    }
}

static void icon_aa_disc(SMNGfx *g, float cx, float cy,
                         float radius, uint32_t color,
                         uint8_t alpha)
{
    if (!g || radius <= 0.0f)
        return;

    int x0 = (int)floorf(cx-radius-1.0f);
    int x1 = (int)ceilf(cx+radius+1.0f);
    int y0 = (int)floorf(cy-radius-1.0f);
    int y1 = (int)ceilf(cy+radius+1.0f);

    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= g->width) x1 = g->width-1;
    if (y1 >= g->height) y1 = g->height-1;

    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            float dx = (float)x + 0.5f - cx;
            float dy = (float)y + 0.5f - cy;
            float d = sqrtf(dx*dx + dy*dy);
            float coverage = radius + 0.5f - d;

            if (coverage <= 0.0f)
                continue;
            if (coverage > 1.0f)
                coverage = 1.0f;

            unsigned a = (unsigned)(
                coverage * (float)alpha + 0.5f);

            smn_gfx_pixel(g, x, y, color, (uint8_t)a);
        }
    }
}

static void icon_aa_ring(SMNGfx *g, float cx, float cy,
                         float radius, float thickness,
                         uint32_t color, uint8_t alpha)
{
    if (!g || radius <= 0.0f || thickness <= 0.0f)
        return;

    float outer = radius + thickness*0.5f + 1.0f;

    int x0 = (int)floorf(cx-outer);
    int x1 = (int)ceilf(cx+outer);
    int y0 = (int)floorf(cy-outer);
    int y1 = (int)ceilf(cy+outer);

    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= g->width) x1 = g->width-1;
    if (y1 >= g->height) y1 = g->height-1;

    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            float dx = (float)x+0.5f-cx;
            float dy = (float)y+0.5f-cy;
            float d = sqrtf(dx*dx+dy*dy);

            float coverage =
                thickness*0.5f + 0.5f - fabsf(d-radius);

            if (coverage <= 0.0f)
                continue;
            if (coverage > 1.0f)
                coverage = 1.0f;

            unsigned a = (unsigned)(
                coverage * (float)alpha + 0.5f);

            smn_gfx_pixel(g, x, y, color, (uint8_t)a);
        }
    }
}

static void draw_wifi(SMNGfx *g, int x, int y, int size)
{
    float s = (float)size;
    float fx = (float)x;
    float fy = (float)y;
    float t = s*0.085f;
    uint32_t c = 0xEFF7FF;

    icon_aa_line(g,fx + s*.12f,fy + s*.38f,
                   fx + s*.50f,fy + s*.10f,t,c,240);
    icon_aa_line(g,fx + s*.50f,fy + s*.10f,
                   fx + s*.88f,fy + s*.38f,t,c,240);
    icon_aa_line(g,fx + s*.27f,fy + s*.58f,
                   fx + s*.50f,fy + s*.40f,t,c,240);
    icon_aa_line(g,fx + s*.50f,fy + s*.40f,
                   fx + s*.73f,fy + s*.58f,t,c,240);
    icon_aa_disc(g,fx + s*.50f,fy + s*.81f,s*.085f,c,255);
}

static void draw_icon(SMNGfx *g, int type, int x, int y,
                      int size, uint32_t color)
{
    float s = (float)size;
    float fx = (float)x;
    float fy = (float)y;
    float t = s*0.035f;

    if (t < 2.0f) t = 2.0f;

    switch (type) {
    case 0: /* Phone */
        smn_gfx_rounded_rect_outline(
            g,x + size/3,y + size/10,size/3,size*4/5,
            size/9,(int)t+1,color,245);
        icon_aa_line(g,fx + s*.43f,fy + s*.20f,
                       fx + s*.57f,fy + s*.20f,t,color,230);
        icon_aa_line(g,fx + s*.43f,fy + s*.78f,
                       fx + s*.57f,fy + s*.78f,t,color,245);
        icon_aa_disc(g,fx + s*.50f,fy + s*.85f,s*.025f,color,230);
        break;

    case 1: /* Messages */
        smn_gfx_rounded_rect_outline(
            g,x + size/9,y + size/6,size*7/9,size*3/5,
            size/7,(int)t+1,color,245);
        icon_aa_line(g,fx + s*.32f,fy + s*.70f,
                       fx + s*.20f,fy + s*.85f,t,color,245);
        icon_aa_line(g,fx + s*.20f,fy + s*.85f,
                       fx + s*.48f,fy + s*.72f,t,color,245);
        for (int i=0;i<3;++i)
            icon_aa_disc(g,fx + s*(.32f+.18f*(float)i),
                         fy + s*.43f,s*.035f,color,245);
        break;

    case 2: /* Camera */
        smn_gfx_rounded_rect_outline(
            g,x + size/10,y + size*3/10,size*8/10,size*55/100,
            size/9,(int)t+1,color,245);
        smn_gfx_rounded_rect_outline(
            g,x + size*28/100,y + size*18/100,
            size*28/100,size*15/100,
            size/12,(int)t,color,240);
        icon_aa_ring(g,fx + s*.52f,fy + s*.57f,s*.18f,t*1.4f,color,250);
        icon_aa_ring(g,fx + s*.52f,fy + s*.57f,s*.10f,t*.7f,color,230);
        icon_aa_disc(g,fx + s*.77f,fy + s*.42f,s*.035f,color,245);
        break;

    case 3: /* Gallery */
        smn_gfx_rounded_rect_outline(
            g,x + size/8,y + size/8,size*3/4,size*3/4,
            size/9,(int)t+1,color,245);
        icon_aa_disc(g,fx + s*.68f,fy + s*.34f,s*.07f,color,245);
        icon_aa_line(g,fx + s*.20f,fy + s*.72f,
                       fx + s*.43f,fy + s*.45f,t*1.2f,color,245);
        icon_aa_line(g,fx + s*.43f,fy + s*.45f,
                       fx + s*.58f,fy + s*.61f,t*1.2f,color,245);
        icon_aa_line(g,fx + s*.58f,fy + s*.61f,
                       fx + s*.82f,fy + s*.45f,t*1.2f,color,245);
        break;

    case 4: /* Music */
        icon_aa_line(g,fx + s*.62f,fy + s*.18f,
                       fx + s*.62f,fy + s*.72f,t*1.5f,color,245);
        icon_aa_line(g,fx + s*.62f,fy + s*.18f,
                       fx + s*.85f,fy + s*.12f,t*1.5f,color,245);
        icon_aa_line(g,fx + s*.85f,fy + s*.12f,
                       fx + s*.85f,fy + s*.62f,t*1.5f,color,245);
        icon_aa_disc(g,fx + s*.39f,fy + s*.76f,s*.12f,color,245);
        icon_aa_disc(g,fx + s*.73f,fy + s*.67f,s*.12f,color,245);
        break;

    case 5: /* Browser */
        icon_aa_ring(g,fx + s*.50f,fy + s*.50f,s*.37f,t,color,245);
        icon_aa_line(g,fx + s*.13f,fy + s*.50f,
                       fx + s*.87f,fy + s*.50f,t*.8f,color,235);
        icon_aa_line(g,fx + s*.24f,fy + s*.30f,
                       fx + s*.76f,fy + s*.30f,t*.7f,color,210);
        icon_aa_line(g,fx + s*.24f,fy + s*.70f,
                       fx + s*.76f,fy + s*.70f,t*.7f,color,210);
        icon_aa_line(g,fx + s*.50f,fy + s*.13f,
                       fx + s*.50f,fy + s*.87f,t*.7f,color,205);
        break;

    case 6: /* Files */
        smn_gfx_rounded_rect(
            g,x + size/10,y + size/3,size*8/10,size/2,
            size/10,color,85);
        smn_gfx_rounded_rect_outline(
            g,x + size/10,y + size/3,size*8/10,size/2,
            size/10,(int)t+1,color,245);
        smn_gfx_rounded_rect_outline(
            g,x + size/7,y + size/5,size*4/10,size/4,
            size/10,(int)t,color,245);
        break;

    default: /* Settings */
        for (int i=0;i<8;++i) {
            float a=(float)i*0.78539816339f;
            float c=cosf(a);
            float sn=sinf(a);
            icon_aa_line(g,
                fx + s*(.50f+c*.25f),fy + s*(.50f+sn*.25f),
                fx + s*(.50f+c*.38f),fy + s*(.50f+sn*.38f),
                t*1.8f,color,245);
        }
        icon_aa_ring(g,fx + s*.50f,fy + s*.50f,s*.25f,t*1.7f,color,245);
        icon_aa_ring(g,fx + s*.50f,fy + s*.50f,s*.10f,t*1.4f,color,245);
        icon_aa_disc(g,fx + s*.50f,fy + s*.50f,s*.04f,color,245);
        break;
    }
}
static int load_ppm_wallpaper(SMNGfx *g)
{
    FILE *fp = fopen("/usr/share/smn/wallpaper.ppm", "rb");

    if (!fp)
        fp = fopen("smn-wallpaper.ppm", "rb");

    if (!fp)
        return -1;

    char magic[3] = {0};
    int sw = 0, sh = 0, maxval = 0;

    if (fscanf(fp, "%2s %d %d %d",
               magic, &sw, &sh, &maxval) != 4 ||
        strcmp(magic, "P6") != 0 ||
        sw <= 0 || sh <= 0 || maxval != 255) {
        fclose(fp);
        return -1;
    }

    if (fgetc(fp) == EOF ||
        (size_t)sw > SIZE_MAX / (size_t)sh / 3U) {
        fclose(fp);
        return -1;
    }

    size_t bytes = (size_t)sw * (size_t)sh * 3U;
    uint8_t *source = malloc(bytes);

    if (!source) {
        fclose(fp);
        return -1;
    }

    if (fread(source, 1, bytes, fp) != bytes) {
        free(source);
        fclose(fp);
        return -1;
    }

    fclose(fp);

    for (int y = 0; y < g->height; ++y) {
        double fy = ((double)y + 0.5) *
                    (double)sh / (double)g->height - 0.5;

        if (fy < 0.0) fy = 0.0;
        if (fy > (double)(sh - 1)) fy = (double)(sh - 1);

        int y0 = (int)fy;
        int y1 = y0 + 1 < sh ? y0 + 1 : y0;
        double ty = fy - (double)y0;

        for (int x = 0; x < g->width; ++x) {
            double fx = ((double)x + 0.5) *
                        (double)sw / (double)g->width - 0.5;

            if (fx < 0.0) fx = 0.0;
            if (fx > (double)(sw - 1)) fx = (double)(sw - 1);

            int x0 = (int)fx;
            int x1 = x0 + 1 < sw ? x0 + 1 : x0;
            double tx = fx - (double)x0;

            size_t i00 = ((size_t)y0 * (size_t)sw + (size_t)x0) * 3U;
            size_t i10 = ((size_t)y0 * (size_t)sw + (size_t)x1) * 3U;
            size_t i01 = ((size_t)y1 * (size_t)sw + (size_t)x0) * 3U;
            size_t i11 = ((size_t)y1 * (size_t)sw + (size_t)x1) * 3U;

            unsigned rgb[3];

            for (int c = 0; c < 3; ++c) {
                double top = source[i00 + (size_t)c] * (1.0 - tx) +
                             source[i10 + (size_t)c] * tx;

                double bottom = source[i01 + (size_t)c] * (1.0 - tx) +
                                source[i11 + (size_t)c] * tx;

                double value = top * (1.0 - ty) + bottom * ty;

                rgb[c] = (unsigned)(value + 0.5);
            }

            g->canvas[(size_t)y * (size_t)g->width + (size_t)x] =
                (rgb[0] << 16) | (rgb[1] << 8) | rgb[2];
        }
    }

    free(source);
    return 0;
}

int smn_home_render(SMNGfx *g)
{
    if (!g || g->width < 240 || g->height < 320)
        return -1;

    smn_font_destroy(&regular_font);
    smn_font_destroy(&bold_font);
    regular_ready = 0;
    bold_ready = 0;

    if (load_font_file(&regular_font,
            "/usr/share/smn/DejaVuSans.ttf",
            "fonts/DejaVuSans.ttf") < 0) {
        fprintf(stderr, "SMN FONT: regular font unavailable\\n");
        return -1;
    }

    regular_ready = 1;

    if (load_font_file(&bold_font,
            "/usr/share/smn/DejaVuSans-Bold.ttf",
            "fonts/DejaVuSans-Bold.ttf") == 0) {
        bold_ready = 1;
    } else {
        fprintf(stderr, "SMN FONT: using regular font for bold text\\n");
    }

    const int w = g->width;
    const int h = g->height;
    const int cx = w / 2;
    const int margin = w / 12;
    const int content = w - margin * 2;

    if (load_ppm_wallpaper(g) < 0) {
        smn_gfx_clear(g, 0x080F20);

        smn_gfx_rounded_rect(g, -w/5, h/12, w*3/4, h/3,
                             w/3, 0x244B91, 42);
        smn_gfx_rounded_rect(g, w/2, h/3, w*3/4, h/3,
                             w/3, 0x573A91, 30);
    }

    smn_gfx_rect(g, 0, 0, w, h, 0x050A13, 38);

    /* Status area. */
    int status_y = h / 32;

    text_bold(g, "SMN OS", margin, status_y,
         2, 0xF0F6FF, 245);

    draw_wifi(g, w - margin - 76, status_y - 5, 29);

    smn_gfx_rounded_rect_outline(
        g, w - margin - 27, status_y + 1,
        22, 13, 4, 2, 0xE1F0FF, 225);

    smn_gfx_rect(
        g, w - margin - 24, status_y + 4,
        15, 7, 0x8FD4FF, 230);


    /* Clock glass widget. */
    int clock_panel_y = h / 12;
    int clock_panel_h = h / 6;

    glass_panel(g, margin, clock_panel_y,
                content, clock_panel_h, 26, 0x183A70);

    time_t now = time(NULL);
    struct tm local;
    char clock_text[16] = "--:--";
    char date_text[32] = "SYSTEM READY";

    if (now != (time_t)-1 && localtime_r(&now, &local)) {
        strftime(clock_text, sizeof(clock_text), "%H:%M", &local);
        strftime(date_text, sizeof(date_text), "%A %d %B", &local);

        for (char *p = date_text; *p; ++p) {
            if (*p >= 'a' && *p <= 'z')
                *p -= ('a' - 'A');
        }
    }

    int clock_scale = w / 88;
    if (clock_scale < 4) clock_scale = 4;
    if (clock_scale > 8) clock_scale = 8;

    centered_text(g, clock_text, cx,
                  clock_panel_y + 10, clock_scale,
                  0xFFFFFF, 255);

    centered_text(g, date_text, cx,
                  clock_panel_y + 91, 2,
                  0xC5D9F6, 240);

    /* Welcome glass card. */
    int card_y = h * 28 / 100;
    int card_h = h * 15 / 100;
    glass_panel(g, margin, card_y, content, card_h, 22, 0x36547F);

    text(g, "GOOD EVENING", margin + 18, card_y + 19,
         2, 0xC6DCFA, 240);

    text_bold(g, "WELCOME HOME", margin + 18, card_y + 47,
         3, 0xFFFFFF, 255);

    text(g, "YOUR SPACE. YOUR SMN.", margin + 18,
         card_y + card_h - 29, 2, 0xC5D8F4, 235);

    text_bold(g, "SMN", w - margin - 60, card_y + card_h / 2 - 10, 2, 0xE8EEF6, 235);

    /* App grid. */
    const char *names[8] = {
        "PHONE", "MESSAGES", "CAMERA", "GALLERY",
        "MUSIC", "BROWSER", "FILES", "SETTINGS"
    };
    const uint32_t colors[8] = {
        0x52677D, 0x465E60, 0x57566E, 0x496477,
        0x60566B, 0x4B6076, 0x526477, 0x566477
    };

    int columns = 4;
    int cell_w = content / columns;
    int icon_size = cell_w * 72 / 100;
    if (icon_size > 92) icon_size = 92;
    if (icon_size < 56) icon_size = 56;

    int grid_y = card_y + card_h + h/24;
    int row_gap = h/7;

    
    for (int i = 0; i < 8; ++i) {
        int row = i / columns;
        int col = i % columns;
        int cell_x = margin + col * cell_w;
        int ix = cell_x + (cell_w - icon_size) / 2;
        int iy = grid_y + row * row_gap;

        smn_gfx_rounded_rect(
            g, ix, iy + 3, icon_size, icon_size,
            icon_size / 4, 0x020610, 55);

        smn_gfx_rounded_rect(
            g, ix, iy, icon_size, icon_size,
            icon_size / 4, 0x192638, 175);

        smn_gfx_rounded_rect(
            g, ix, iy, icon_size, icon_size,
            icon_size / 4, colors[i], 35);

        smn_gfx_rounded_rect_outline(
            g, ix, iy, icon_size, icon_size,
            icon_size / 4, 1, 0xC1D0E0, 75);

        draw_icon(g, i, ix, iy, icon_size, 0xE7EDF5);

        centered_text(
            g, names[i], cell_x + cell_w / 2,
            iy + icon_size + 10, 1,
            0xE3E9F1, 245);
    }



    /* Page indicator. */
    int dock_h = h / 10;
    if (dock_h < 64) dock_h = 64;

    int dock_y = h - dock_h - h/28;
    int dots_y = dock_y - 34;

    for (int i = 0; i < 3; ++i) {
        int dot_w = i == 0 ? 18 : 10;
        int dot_x = cx - 24 + i * 20;

        smn_gfx_rounded_rect(
            g, dot_x, dots_y, dot_w, 10, 5,
            i == 0 ? 0xF0F6FF : 0x839AC7,
            i == 0 ? 245 : 150);
    }

    /* Floating navigation dock. */
    glass_panel(g, margin, dock_y, content, dock_h,
                dock_h/2, 0x294D82);

    int dock_size = dock_h * 58 / 100;
    int dock_gap = content / 4;

    
    for (int i = 0; i < 4; ++i) {
        int ix = margin + dock_gap * i +
                 (dock_gap - dock_size) / 2;

        int iy = dock_y + (dock_h - dock_size) / 2;

        draw_icon(g, i, ix, iy, dock_size, 0xE8EEF6);
    }


    /* Gesture hint. */
    smn_gfx_rounded_rect(
        g, cx - 39, h - 10, 78, 4, 2,
        0xDDEAFF, 185);

    int result = 0;

    smn_font_destroy(&regular_font);
    smn_font_destroy(&bold_font);
    regular_ready = 0;
    bold_ready = 0;

    return result;
}

/*
 * Returns:
 *   0..7   application grid
 *   100..103 dock
 *   -1     empty area
 */
int smn_home_hit_test(int width, int height, int x, int y)
{
    if (width < 240 || height < 320 ||
        x < 0 || y < 0 || x >= width || y >= height)
        return -1;

    int margin = width / 12;
    int content = width - margin * 2;

    int dock_h = height / 10;
    if (dock_h < 64)
        dock_h = 64;

    int dock_y = height - dock_h - height / 28;

    if (x >= margin && x < width - margin &&
        y >= dock_y && y < dock_y + dock_h) {
        int dock_gap = content / 4;
        int index = (x - margin) / dock_gap;

        if (index >= 0 && index < 4)
            return 100 + index;
    }

    int cell_w = content / 4;
    int icon_size = cell_w * 72 / 100;

    if (icon_size > 92) icon_size = 92;
    if (icon_size < 56) icon_size = 56;

    int card_y = height * 28 / 100;
    int card_h = height * 15 / 100;
    int grid_y = card_y + card_h + height / 24;
    int row_gap = height / 7;

    for (int i = 0; i < 8; ++i) {
        int row = i / 4;
        int col = i % 4;
        int cell_x = margin + col * cell_w;
        int icon_x = cell_x + (cell_w - icon_size) / 2;
        int icon_y = grid_y + row * row_gap;

        if (x >= icon_x - 8 &&
            x < icon_x + icon_size + 8 &&
            y >= icon_y - 8 &&
            y < icon_y + icon_size + 34)
            return i;
    }

    return -1;
}
