#include "smn-gfx.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>

#define W 12
#define H 10

#define CHECK(condition, message) do { \
    if (!(condition)) { \
        printf("FAIL: %s\n", message); \
        return 1; \
    } \
} while (0)

int main(void)
{
    SMNGfx gfx = {0};
    uint32_t pixels[W * H] = {0};

    gfx.width = W;
    gfx.height = H;
    gfx.canvas = pixels;

    const uint32_t color = 0x3366CC;

    /* Test 1: rounded rectangle corners and center. */
    smn_gfx_reset_clip(&gfx);
    smn_gfx_rounded_rect(&gfx, 0, 0, 8, 8, 2, color, 255);

    CHECK(pixels[0] == 0, "rounded top-left corner");
    CHECK(pixels[1 * W + 1] == color, "rounded corner interior");
    CHECK(pixels[4 * W + 4] == color, "rounded rectangle center");

    puts("PASS: rounded rectangle geometry");

    /* Test 2: radius zero behaves like a normal rectangle. */
    smn_gfx_clear(&gfx, 0);
    smn_gfx_rounded_rect(&gfx, 2, 2, 4, 3, 0, color, 255);

    CHECK(pixels[2 * W + 2] == color, "zero radius first pixel");
    CHECK(pixels[4 * W + 5] == color, "zero radius last pixel");
    CHECK(pixels[1 * W + 2] == 0, "zero radius outside");

    puts("PASS: zero radius fallback");

    /* Test 3: oversized radius is clamped. */
    smn_gfx_clear(&gfx, 0);
    smn_gfx_rounded_rect(&gfx, 0, 0, 6, 4, 100, color, 255);

    CHECK(pixels[2 * W + 3] == color, "clamped radius center");
    CHECK(pixels[0] == 0, "clamped radius corner");

    puts("PASS: oversized radius");

    /* Test 4: clip rectangle is respected. */
    smn_gfx_clear(&gfx, 0);
    smn_gfx_set_clip(&gfx, 3, 2, 4, 4);
    smn_gfx_rounded_rect(&gfx, 0, 0, 10, 8, 2, color, 255);

    CHECK(pixels[3 * W + 4] == color, "inside clip");
    CHECK(pixels[1 * W + 4] == 0, "above clip");
    CHECK(pixels[3 * W + 2] == 0, "left of clip");
    CHECK(pixels[3 * W + 7] == 0, "right of clip");

    puts("PASS: rounded rectangle clipping");

    /* Test 5: alpha blending. */
    smn_gfx_clear(&gfx, 0);
    smn_gfx_reset_clip(&gfx);
    smn_gfx_rounded_rect(&gfx, 1, 1, 8, 8, 1,
                         0xFF0000, 128);

    CHECK(pixels[4 * W + 4] == 0x800000,
          "rounded rectangle alpha blend");

    puts("PASS: rounded rectangle alpha blending");

    /* Test 6: outline border and transparent center. */
    smn_gfx_clear(&gfx, 0);
    smn_gfx_rounded_rect_outline(
        &gfx, 0, 0, 12, 10, 4, 2, color, 255);

    CHECK(pixels[0 * W + 6] == color, "outline top border");
    CHECK(pixels[5 * W + 6] == 0, "outline inner center");

    puts("PASS: rounded rectangle outline");

    /* Test 7: thick outline fills the available shape. */
    smn_gfx_clear(&gfx, 0);
    smn_gfx_rounded_rect_outline(
        &gfx, 1, 1, 8, 6, 2, 20, color, 255);

    CHECK(pixels[3 * W + 4] == color,
          "thick outline fills center");

    puts("PASS: thick outline");

    /* Test 8: alpha zero must not modify pixels. */
    smn_gfx_clear(&gfx, 0x123456);
    smn_gfx_rounded_rect_outline(
        &gfx, 0, 0, 8, 8, 2, 2, color, 0);

    CHECK(pixels[4 * W + 4] == 0x123456,
          "zero alpha leaves canvas unchanged");

    puts("PASS: zero alpha");

    /* Test 9: invalid dimensions must not draw. */
    smn_gfx_clear(&gfx, 0);
    smn_gfx_rounded_rect(&gfx, 1, 1, 0, 5, 2, color, 255);
    smn_gfx_rounded_rect_outline(
        &gfx, 1, 1, 5, 5, 2, 0, color, 255);

    CHECK(pixels[2 * W + 2] == 0,
          "invalid dimensions leave canvas unchanged");

    puts("PASS: invalid dimensions");

    /* Test 10: extreme coordinates must remain safe. */
    smn_gfx_rounded_rect(
        &gfx, INT_MIN, INT_MIN, INT_MAX, INT_MAX,
        4, color, 255);

    smn_gfx_rounded_rect(
        &gfx, INT_MAX, INT_MAX, INT_MAX, INT_MAX,
        4, color, 255);

    smn_gfx_rounded_rect_outline(
        &gfx, INT_MAX, INT_MAX, INT_MAX, INT_MAX,
        4, 2, color, 255);

    puts("PASS: extreme coordinates");

    puts("SMN GFX ROUNDED RECT TEST: ALL PASSED");
    return 0;
}
