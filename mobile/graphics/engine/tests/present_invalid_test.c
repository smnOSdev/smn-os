#include "smn-gfx.h"

#include <stdio.h>
#include <stdint.h>
#include <string.h>

static int check_invalid_case(size_t framebuffer_size,
                              uint32_t line_length,
                              uint32_t xoffset,
                              uint32_t yoffset,
                              const char *name)
{
    SMNGfx gfx = {0};

    uint32_t canvas[4] = {
        0xFF0000, 0x00FF00,
        0x0000FF, 0xFFFFFF
    };

    uint8_t framebuffer[32];
    uint8_t original[32];

    memset(framebuffer, 0xCC, sizeof(framebuffer));
    memcpy(original, framebuffer, sizeof(framebuffer));

    gfx.width = 2;
    gfx.height = 2;
    gfx.canvas = canvas;

    gfx.framebuffer = framebuffer;
    gfx.framebuffer_size = framebuffer_size;

    gfx.fix.line_length = line_length;

    gfx.var.xoffset = xoffset;
    gfx.var.yoffset = yoffset;

    gfx.var.red.offset = 16;
    gfx.var.red.length = 8;

    gfx.var.green.offset = 8;
    gfx.var.green.length = 8;

    gfx.var.blue.offset = 0;
    gfx.var.blue.length = 8;

    gfx.var.transp.offset = 24;
    gfx.var.transp.length = 8;

    if (smn_gfx_present(&gfx) != -1) {
        printf("FAIL: %s: expected error\n", name);
        return 1;
    }

    if (memcmp(framebuffer, original, sizeof(framebuffer)) != 0) {
        printf("FAIL: %s: framebuffer was modified\n", name);
        return 1;
    }

    printf("PASS: %s\n", name);
    return 0;
}

int main(void)
{
    int failures = 0;

    failures += check_invalid_case(
        27, 20, 1, 1,
        "buffer ends inside first pixel"
    );

    failures += check_invalid_case(
        15, 8, 0, 0,
        "last row out of bounds; no partial writes"
    );

    failures += check_invalid_case(
        32, 7, 0, 0,
        "row pitch too small"
    );

    if (failures != 0) {
        printf("SMN GFX INVALID PRESENT TEST: %d FAILURE(S)\n",
               failures);
        return 1;
    }

    puts("SMN GFX INVALID PRESENT TEST: ALL PASSED");
    return 0;
}
