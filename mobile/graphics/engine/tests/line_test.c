#include "smn-gfx.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define W 8
#define H 6
#define COLOR 0x12AB34U

static uint32_t pixels[W * H];
static SMNGfx gfx;

static void reset(void)
{
    memset(pixels, 0, sizeof(pixels));
    memset(&gfx, 0, sizeof(gfx));
    gfx.width = W;
    gfx.height = H;
    gfx.canvas = pixels;
    smn_gfx_reset_clip(&gfx);
}

static int check(const char *name, int x, int y, uint32_t expected)
{
    uint32_t actual = pixels[y * W + x];

    if (actual != expected) {
        printf("FAIL: %s at (%d,%d): expected 0x%06X, got 0x%06X\n",
               name, x, y, expected, actual);
        return 0;
    }

    return 1;
}

static int test_horizontal(void)
{
    reset();
    smn_gfx_line(&gfx, 1, 2, 6, 2, COLOR, 255);

    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if (!check("horizontal", x, y,
                       y == 2 && x >= 1 && x <= 6 ? COLOR : 0))
                return 0;

    puts("PASS: horizontal line");
    return 1;
}

static int test_vertical(void)
{
    reset();
    smn_gfx_line(&gfx, 3, 1, 3, 5, COLOR, 255);

    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if (!check("vertical", x, y,
                       x == 3 && y >= 1 && y <= 5 ? COLOR : 0))
                return 0;

    puts("PASS: vertical line");
    return 1;
}

static int test_diagonal(void)
{
    reset();
    smn_gfx_line(&gfx, -10, -10, 20, 20, COLOR, 255);

    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if (!check("diagonal", x, y, x == y ? COLOR : 0))
                return 0;

    puts("PASS: clipped diagonal");
    return 1;
}

static int test_reverse_diagonal(void)
{
    reset();
    smn_gfx_line(&gfx, 5, 5, 0, 0, COLOR, 255);

    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if (!check("reverse diagonal", x, y,
                       x == y && x <= 5 ? COLOR : 0))
                return 0;

    puts("PASS: reverse diagonal");
    return 1;
}

static int test_clip(void)
{
    reset();
    smn_gfx_set_clip(&gfx, 2, 1, 4, 3);
    smn_gfx_line(&gfx, INT_MIN, 2, INT_MAX, 2, COLOR, 255);

    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if (!check("clip", x, y,
                       y == 2 && x >= 2 && x <= 5 ? COLOR : 0))
                return 0;

    puts("PASS: clip rectangle");
    return 1;
}

static int test_extreme_horizontal(void)
{
    reset();
    smn_gfx_line(&gfx, INT_MIN, 3, INT_MAX, 3, COLOR, 255);

    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if (!check("extreme horizontal", x, y,
                       y == 3 ? COLOR : 0))
                return 0;

    puts("PASS: INT_MIN/INT_MAX horizontal");
    return 1;
}

static int test_extreme_diagonal(void)
{
    reset();
    smn_gfx_line(&gfx, INT_MIN, INT_MIN,
                 INT_MAX, INT_MAX, COLOR, 255);

    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if (!check("extreme diagonal", x, y,
                       x == y ? COLOR : 0))
                return 0;

    puts("PASS: INT_MIN/INT_MAX diagonal");
    return 1;
}

int main(void)
{
    if (!test_horizontal() ||
        !test_vertical() ||
        !test_diagonal() ||
        !test_reverse_diagonal() ||
        !test_clip() ||
        !test_extreme_horizontal() ||
        !test_extreme_diagonal())
        return 1;

    puts("SMN GFX LINE TEST: ALL PASSED");
    return 0;
}
