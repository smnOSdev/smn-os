#include "smn-gfx.h"
#include <stdio.h>
#include <stdint.h>

int main(void)
{
    SMNGfx gfx = {0};
    uint32_t pixels[8 * 6] = {0};

    gfx.width = 8;
    gfx.height = 6;
    gfx.canvas = pixels;

    /* Test 1: clipping and opaque rectangle. */
    smn_gfx_set_clip(&gfx, 2, 1, 4, 3);
    smn_gfx_rect(&gfx, 0, 0, 6, 4, 0x123456, 255);

    for (int y = 0; y < 6; y++) {
        for (int x = 0; x < 8; x++) {
            uint32_t expected =
                (x >= 2 && x < 6 && y >= 1 && y < 4)
                ? 0x123456 : 0;

            if (pixels[y * 8 + x] != expected) {
                printf("FAIL: clipping at %d,%d\n", x, y);
                return 1;
            }
        }
    }

    /* Test 2: alpha blending over black. */
    smn_gfx_clear(&gfx, 0);
    smn_gfx_reset_clip(&gfx);
    smn_gfx_rect(&gfx, 1, 1, 2, 2, 0xFF0000, 128);

    for (int y = 0; y < 6; y++) {
        for (int x = 0; x < 8; x++) {
            uint32_t expected =
                (x >= 1 && x < 3 && y >= 1 && y < 3)
                ? 0x800000 : 0;

            if (pixels[y * 8 + x] != expected) {
                printf("FAIL: alpha at %d,%d: 0x%06X\n",
                       x, y, pixels[y * 8 + x]);
                return 1;
            }
        }
    }

    puts("PASS: clipping");
    puts("PASS: opaque rectangle");
    puts("PASS: alpha blending");
    puts("SMN GFX RECT TEST: ALL PASSED");

    return 0;
}
