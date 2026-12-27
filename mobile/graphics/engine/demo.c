#include "smn-gfx.h"
#include <stdio.h>

static void panel(SMNGfx *g, int x, int y, int w, int h,
                  int r, uint32_t color)
{
    smn_gfx_rounded_rect(g, x, y, w, h, r, color, 95);
    smn_gfx_rounded_rect_outline(g, x, y, w, h,
                                 r, 1, 0x91BFFF, 115);
}

static void dot(SMNGfx *g, int x, int y, uint32_t color)
{
    smn_gfx_rounded_rect(g, x, y, 7, 7, 4, color, 240);
}

int main(void)
{
    SMNGfx gfx;

    if (smn_gfx_init(&gfx) < 0)
        return 1;

    int w = gfx.width;
    int h = gfx.height;

    if (w < 400 || h < 300) {
        smn_gfx_destroy(&gfx);
        return 1;
    }

    smn_gfx_clear(&gfx, 0x070B19);

    /* Ambient background lighting. */
    smn_gfx_rounded_rect(&gfx, w/2, 20, w/2, h/2,
                         100, 0x253B91, 35);
    smn_gfx_rounded_rect(&gfx, 0, h/2, w/2, h/2,
                         100, 0x572A9C, 28);

    int margin = w / 16;
    int content_w = w - margin * 2;

    /* Top navigation glass bar. */
    panel(&gfx, margin, 20, content_w, 42, 15, 0x263754);

    dot(&gfx, margin + 17, 37, 0x77AFFF);
    dot(&gfx, margin + 30, 37, 0x9A7BFF);
    dot(&gfx, margin + 43, 37, 0x55D9C0);

    smn_gfx_rounded_rect(&gfx, w - margin - 112, 32,
                         90, 16, 8, 0x718CC1, 65);

    /* Main hero panel. */
    int hero_y = 80;
    int hero_h = h * 42 / 100;

    panel(&gfx, margin, hero_y, content_w, hero_h,
          24, 0x263E70);

    /* Decorative light accents. */
    smn_gfx_rounded_rect(&gfx, w - 190, hero_y + 15,
                         130, 90, 28, 0x7651D8, 55);

    smn_gfx_rounded_rect(&gfx, margin + 20, hero_y + 20,
                         110, 8, 4, 0x9BC5FF, 170);

    smn_gfx_rounded_rect(&gfx, margin + 20, hero_y + 39,
                         72, 6, 3, 0x7898D0, 100);

    /* Main visual graph: nested clipping. */
    int chart_x = margin + 20;
    int chart_y = hero_y + 65;
    int chart_w = content_w - 40;
    int chart_h = hero_h - 85;

    if (smn_gfx_push_clip(&gfx, chart_x, chart_y,
                          chart_w, chart_h) < 0)
        goto fail;

    if (smn_gfx_push_clip(&gfx, chart_x + 10, chart_y + 5,
                          chart_w - 20, chart_h - 10) < 0)
        goto fail;

    /* Chart grid. */
    for (int i = 1; i <= 3; i++) {
        int gy = chart_y + i * chart_h / 4;
        smn_gfx_line(&gfx, chart_x, gy,
                     chart_x + chart_w, gy,
                     0xA6C4FF, 30);
    }

    /* Glowing chart line. */
    int points[6] = {72, 55, 68, 34, 43, 15};

    for (int i = 0; i < 5; i++) {
        int x1 = chart_x + i * (chart_w - 20) / 5;
        int x2 = chart_x + (i + 1) * (chart_w - 20) / 5;

        int y1 = chart_y + points[i] * chart_h / 100;
        int y2 = chart_y + points[i+1] * chart_h / 100;

        smn_gfx_line(&gfx, x1, y1, x2, y2,
                     0x477DFF, 65);
        smn_gfx_line(&gfx, x1, y1, x2, y2,
                     0xA8D4FF, 245);

        dot(&gfx, x1 - 3, y1 - 3, 0xB7D9FF);
    }

    dot(&gfx,
         chart_x + 5 * (chart_w - 20) / 5 - 3,
         chart_y + points[5] * chart_h / 100 - 3,
         0xFFFFFF);

    if (smn_gfx_pop_clip(&gfx) < 0)
        goto fail;

    if (smn_gfx_pop_clip(&gfx) < 0)
        goto fail;

    /* Bottom information cards. */
    int gap = 12;
    int card_y = hero_y + hero_h + 18;
    int card_h = h - card_y - 22;
    int card_w = (content_w - gap * 2) / 3;

    uint32_t accents[3] = {
        0x65B8FF, 0xA98AFF, 0x5BE0C2
    };

    for (int i = 0; i < 3; i++) {
        int x = margin + i * (card_w + gap);

        panel(&gfx, x, card_y, card_w, card_h,
              17, 0x263754);

        smn_gfx_rounded_rect(&gfx, x + 13, card_y + 14,
                             card_w - 26, 7, 4,
                             accents[i], 210);

        smn_gfx_rounded_rect(&gfx, x + 13, card_y + 34,
                             card_w * 2 / 3, 5, 3,
                             0xA9BDE0, 100);

        smn_gfx_rounded_rect(&gfx, x + 13, card_y + 48,
                             card_w / 2, 5, 3,
                             0xA9BDE0, 65);

        dot(&gfx, x + card_w - 22, card_y + 16,
            accents[i]);
    }

    if (smn_gfx_present(&gfx) < 0)
        goto fail;

    printf("SMN Glass Dashboard: OK\n");

    smn_gfx_destroy(&gfx);
    return 0;

fail:
    smn_gfx_reset_clip(&gfx);
    smn_gfx_destroy(&gfx);
    return 1;
}
