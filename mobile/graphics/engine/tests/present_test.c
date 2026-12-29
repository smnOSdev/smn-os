#include "smn-gfx.h"

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>

static void check_damage(void)
{
    enum { W=73,H=4,PITCH=(W+3)*4+1 };
    uint32_t canvas[W*H];
    uint8_t fb[(H+2)*PITCH];
    memset(fb,0xCC,sizeof(fb));
    for(size_t i=0;i<W*H;i++)canvas[i]=0xAB123456U+(uint32_t)i;
    SMNGfx g={0};
    g.width=W;g.height=H;g.canvas=canvas;g.framebuffer=fb;
    g.framebuffer_size=sizeof(fb);g.fix.line_length=PITCH;
    g.var.xoffset=1;g.var.yoffset=1;
    g.var.red.offset=16;g.var.red.length=8;
    g.var.green.offset=8;g.var.green.length=8;
    g.var.blue.offset=0;g.var.blue.length=8;
    assert(smn_gfx_enable_damage(&g)==0);
    assert(smn_gfx_present_rect(&g,0,0,1,1)==0);
    assert(!g.damage_valid && g.last_present_pixels==1);
    assert(smn_gfx_present(&g)==0);
    assert(g.damage_valid && g.last_present_pixels==W*H);
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        uint32_t got;
        size_t offset=(size_t)(y+1)*PITCH+(size_t)(x+1)*4U;
        memcpy(&got,fb+offset,4);
        assert(got==(canvas[y*W+x]&0xFFFFFFU));
    }
    assert(smn_gfx_present(&g)==0 && g.last_present_pixels==0);
    canvas[2*W+40]=0xDEFF0000U;
    assert(smn_gfx_present(&g)==0);
    assert(g.last_present_pixels>0 && g.last_present_pixels<=64U);
    uint32_t got;
    memcpy(&got,fb+3U*PITCH+41U*4U,4);
    assert(got==0xFF0000U);
    assert(fb[0]==0xCC && fb[PITCH]==0xCC && fb[2*PITCH-1]==0xCC);
    /* Partial update must update the shadow for later full presents. */
    canvas[W+10]=0x00FF00;
    assert(smn_gfx_present_rect(&g,10,1,1,1)==0);
    assert(smn_gfx_present(&g)==0 && g.last_present_pixels==0);
    /* External write or incompatible format requires invalidation. */
    memset(fb,0,sizeof(fb));
    smn_gfx_invalidate_damage(&g);
    assert(smn_gfx_present(&g)==0 && g.last_present_pixels==W*H);
    g.var.red.offset=11;g.var.red.length=5;
    g.var.green.offset=5;g.var.green.length=6;
    g.var.blue.offset=0;g.var.blue.length=5;
    smn_gfx_invalidate_damage(&g);
    assert(smn_gfx_present(&g)==0);
    memcpy(&got,fb+3U*PITCH+41U*4U,4);
    assert(got==0xF800U);
    memcpy(&got,fb+2U*PITCH+11U*4U,4);
    assert(got==0x07E0U);
    free(g.damage_shadow);
    puts("PASS: damage cache, partial updates, invalidation, unaligned pitch and RGB565 fields");
}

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

    /* XRGB fast path must discard any unused high canvas byte. */
    gfx.var.transp.length = 0;
    canvas[0] = 0x12FF0000;
    if (smn_gfx_present_rect(&gfx, 0, 0, 1, 1) != 0) return 1;
    uint32_t pixel;
    memcpy(&pixel, framebuffer + 24, sizeof(pixel));
    if (pixel != 0x00FF0000) return 1;
    /* BGR format must go through the existing generic channel packer. */
    gfx.var.red.offset = 0; gfx.var.blue.offset = 16;
    if (smn_gfx_present_rect(&gfx, 0, 0, 1, 1) != 0) return 1;
    memcpy(&pixel, framebuffer + 24, sizeof(pixel));
    if (pixel != 0x000000FF) return 1;
    puts("PASS: RGB888 fast path, clipped rectangle, BGR fallback");
    puts("PASS: RGB channel packing");
    puts("PASS: 32-bit pixel output");
    puts("PASS: framebuffer offsets");
    puts("PASS: row pitch");
    puts("PASS: untouched padding");
    check_damage();
    puts("SMN GFX PRESENT TEST: ALL PASSED");

    return 0;
}
