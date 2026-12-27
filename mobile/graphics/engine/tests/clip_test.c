#include "smn-gfx.h"

#include <stdio.h>

#define CHECK(condition, message) \
    do { \
        if (!(condition)) { \
            printf("FAIL: %s\n", message); \
            return 1; \
        } \
    } while (0)

static int clip_is(const SMNGfx *g,
                   int x, int y, int w, int h)
{
    return g->clip_x == x &&
           g->clip_y == y &&
           g->clip_width == w &&
           g->clip_height == h;
}

int main(void)
{
    SMNGfx gfx = {0};

    gfx.width = 100;
    gfx.height = 80;

    /* Initial reset. */
    smn_gfx_reset_clip(&gfx);

    CHECK(clip_is(&gfx, 0, 0, 100, 80),
          "initial reset");

    CHECK(gfx.clip_stack_depth == 0,
          "initial stack depth");

    /* Parent intersection. */
    CHECK(smn_gfx_push_clip(&gfx, 10, 10, 60, 50) == 0,
          "first push");

    CHECK(clip_is(&gfx, 10, 10, 60, 50),
          "first clip");

    /* Nested intersection. */
    CHECK(smn_gfx_push_clip(&gfx, 30, 0, 60, 40) == 0,
          "nested push");

    CHECK(clip_is(&gfx, 30, 10, 40, 30),
          "nested intersection");

    CHECK(smn_gfx_pop_clip(&gfx) == 0,
          "first pop");

    CHECK(clip_is(&gfx, 10, 10, 60, 50),
          "parent restored");

    CHECK(smn_gfx_pop_clip(&gfx) == 0,
          "second pop");

    CHECK(clip_is(&gfx, 0, 0, 100, 80),
          "screen restored");

    /* Empty intersection. */
    CHECK(smn_gfx_push_clip(&gfx, 200, 200, 10, 10) == 0,
          "empty intersection push");

    CHECK(clip_is(&gfx, 0, 0, 0, 0),
          "empty intersection");

    CHECK(smn_gfx_pop_clip(&gfx) == 0,
          "empty intersection pop");

    CHECK(clip_is(&gfx, 0, 0, 100, 80),
          "restore after empty intersection");

    /* Empty stack underflow. */
    CHECK(smn_gfx_pop_clip(&gfx) == -1,
          "empty stack underflow");

    /* Maximum depth. */
    for (int i = 0; i < SMN_GFX_CLIP_STACK_MAX; i++) {
        CHECK(smn_gfx_push_clip(&gfx, 0, 0, 100, 80) == 0,
              "push to maximum depth");
    }

    CHECK(gfx.clip_stack_depth == SMN_GFX_CLIP_STACK_MAX,
          "maximum depth reached");

    CHECK(smn_gfx_push_clip(&gfx, 0, 0, 50, 50) == -1,
          "stack overflow rejected");

    CHECK(gfx.clip_stack_depth == SMN_GFX_CLIP_STACK_MAX,
          "overflow preserves depth");

    for (int i = 0; i < SMN_GFX_CLIP_STACK_MAX; i++) {
        CHECK(smn_gfx_pop_clip(&gfx) == 0,
              "pop maximum depth");
    }

    CHECK(gfx.clip_stack_depth == 0,
          "stack fully restored");

    /* Reset clears nested state. */
    CHECK(smn_gfx_push_clip(&gfx, 10, 10, 20, 20) == 0,
          "push before reset");

    smn_gfx_reset_clip(&gfx);

    CHECK(gfx.clip_stack_depth == 0,
          "reset clears stack");

    CHECK(clip_is(&gfx, 0, 0, 100, 80),
          "reset restores screen");

    /* Corrupted depth must never index outside the stack. */
    gfx.clip_stack_depth = -1;

    CHECK(smn_gfx_push_clip(&gfx, 0, 0, 10, 10) == -1,
          "negative depth rejected");

    CHECK(smn_gfx_pop_clip(&gfx) == -1,
          "negative depth pop rejected");

    smn_gfx_reset_clip(&gfx);

    gfx.clip_stack_depth = SMN_GFX_CLIP_STACK_MAX + 1;

    CHECK(smn_gfx_pop_clip(&gfx) == -1,
          "excessive depth pop rejected");

    puts("PASS: initial reset");
    puts("PASS: nested intersection");
    puts("PASS: parent restoration");
    puts("PASS: empty intersection");
    puts("PASS: stack underflow");
    puts("PASS: stack overflow");
    puts("PASS: reset with nested clips");
    puts("PASS: corrupted depth protection");
    puts("SMN GFX CLIP TEST: ALL PASSED");

    return 0;
}
