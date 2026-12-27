#include "smn-gfx.h"

#include <stdio.h>
#include <stdint.h>
#include <string.h>

int main(void)
{
    SMNGfx gfx = {0};

    uint32_t canvas[4] = {
        0xFF0000, 0x00FF00,
        0x0000FF, 0xFFFFFF
    };

    uint8_t framebuffer[80];
    memset(framebuffer, 0xCC, sizeof(framebuffer));

    gfx.width = 2;
    gfx.height = 2;
    gfx.canvas = canvas;

    gfx.framebuffer = framebuffer;
    gfx.framebuffer_size = sizeof(framebuffer);

    gfx.fix.line_length = 20;

    gfx.var.xoffset = 1;
    gfx.var.yoffset = 1;

    gfx.var.red.offset = 16;
    gfx.var.red.length = 8;

    gfx.var.green.offset = 8;
    gfx.var.green.length = 8;

    gfx.var.blue.offset = 0;
    gfx.var.blue.length = 8;

    gfx.var.transp.offset = 24;
    gfx.var.transp.length = 8;

    if (smn_gfx_present(&gfx) != 0) {
        puts("FAIL: present returned error");
        return 1;
    }

    const uint32_t expected[4] = {
        0xFFFF0000, 0xFF00FF00,
        0xFF0000FF, 0xFFFFFFFF
    };

    for (int y = 0; y < 2; y++) {
        for (int x = 0; x < 2; x++) {
            size_t offset =
                (size_t)(y + 1) * 20 + (size_t)(x + 1) * 4;

            uint32_t actual;
            memcpy(&actual, framebuffer + offset, sizeof(actual));

            uint32_t want = expected[y * 2 + x];

            if (actual != want) {
                printf("FAIL at %d,%d: got 0x%08X expected 0x%08X\n",
                       x, y, actual, want);
                return 1;
            }
        }
    }

    if (framebuffer[0] != 0xCC ||
        framebuffer[4] != 0xCC ||
        framebuffer[20] != 0xCC) {
        puts("FAIL: framebuffer padding was modified");
        return 1;
    }

    puts("PASS: RGB channel packing");
    puts("PASS: 32-bit pixel output");
    puts("PASS: framebuffer offsets");
    puts("PASS: row pitch");
    puts("PASS: untouched padding");
    puts("SMN GFX PRESENT TEST: ALL PASSED");

    return 0;
}
