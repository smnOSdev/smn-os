#include "smn-home.h"
#include "smn-input.h"
#include "smn-settings.h"

#include <stdint.h>
#include <stdio.h>

#define CURSOR_W 18
#define CURSOR_H 24

typedef enum {
    SCREEN_HOME = 0,
    SCREEN_SETTINGS
} SMNScreen;

typedef struct {
    int x;
    int y;
    int valid;
    uint32_t saved[CURSOR_H][CURSOR_W];
} SMNCursor;

static void cursor_restore(SMNGfx *gfx, SMNCursor *cursor)
{
    if (!cursor->valid)
        return;

    for (int y = 0; y < CURSOR_H; ++y) {
        for (int x = 0; x < CURSOR_W; ++x) {
            int sx = cursor->x + x;
            int sy = cursor->y + y;

            if (sx >= 0 && sx < gfx->width &&
                sy >= 0 && sy < gfx->height) {
                gfx->canvas[
                    (size_t)sy * (size_t)gfx->width + (size_t)sx
                ] = cursor->saved[y][x];
            }
        }
    }

    cursor->valid = 0;
}

static void cursor_capture(SMNGfx *gfx, SMNCursor *cursor)
{
    for (int y = 0; y < CURSOR_H; ++y) {
        for (int x = 0; x < CURSOR_W; ++x) {
            int sx = cursor->x + x;
            int sy = cursor->y + y;

            cursor->saved[y][x] = 0;

            if (sx >= 0 && sx < gfx->width &&
                sy >= 0 && sy < gfx->height) {
                cursor->saved[y][x] =
                    gfx->canvas[
                        (size_t)sy * (size_t)gfx->width + (size_t)sx
                    ];
            }
        }
    }

    cursor->valid = 1;
}

static void cursor_draw(SMNGfx *gfx, SMNCursor *cursor)
{
    int x = cursor->x;
    int y = cursor->y;

    smn_gfx_line(gfx, x, y, x, y+20, 0x101820, 255);
    smn_gfx_line(gfx, x, y, x+15, y+13, 0x101820, 255);
    smn_gfx_line(gfx, x+15, y+13, x+8, y+14, 0x101820, 255);
    smn_gfx_line(gfx, x+8, y+14, x+12, y+22, 0x101820, 255);
    smn_gfx_line(gfx, x+12, y+22, x+9, y+23, 0x101820, 255);
    smn_gfx_line(gfx, x+9, y+23, x+5, y+15, 0x101820, 255);
    smn_gfx_line(gfx, x+5, y+15, x, y+20, 0x101820, 255);

    smn_gfx_line(gfx, x+1, y+2, x+1, y+17, 0xFFFFFF, 255);
    smn_gfx_line(gfx, x+1, y+2, x+12, y+12, 0xFFFFFF, 255);
    smn_gfx_line(gfx, x+12, y+12, x+7, y+13, 0xFFFFFF, 255);
    smn_gfx_line(gfx, x+7, y+13, x+10, y+20, 0xFFFFFF, 255);
    smn_gfx_line(gfx, x+10, y+20, x+9, y+20, 0xFFFFFF, 255);
    smn_gfx_line(gfx, x+9, y+20, x+5, y+13, 0xFFFFFF, 255);
}

static void cursor_present(SMNGfx *gfx, SMNCursor *cursor)
{
    cursor_capture(gfx, cursor);
    cursor_draw(gfx, cursor);

    (void)smn_gfx_present_rect(
        gfx, cursor->x, cursor->y, CURSOR_W, CURSOR_H);
}

static int render_screen(
    SMNGfx *gfx,
    SMNCursor *cursor,
    SMNScreen screen,
    const SMNSettingsState *settings)
{
    cursor_restore(gfx, cursor);

    int result;

    if (screen == SCREEN_SETTINGS)
        result = smn_settings_render(gfx, settings);
    else
        result = smn_home_render(gfx);

    if (result < 0)
        return -1;

    cursor->valid = 0;

    if (smn_gfx_present(gfx) < 0)
        return -1;

    if (settings->show_cursor)
        cursor_present(gfx, cursor);

    return 0;
}

static void report_unavailable_app(int target)
{
    static const char *apps[8] = {
        "PHONE", "MESSAGES", "CAMERA", "GALLERY",
        "MUSIC", "BROWSER", "FILES", "SETTINGS"
    };

    if (target >= 0 && target < 8)
        printf("SMN APP MANAGER: %s is not implemented yet\n",
               apps[target]);
    else if (target >= 100 && target < 104)
        printf("SMN DOCK: selected item %d\n", target - 100);
}

static void activate(
    int target,
    SMNGfx *gfx,
    SMNCursor *cursor,
    SMNScreen *screen,
    SMNSettingsState *settings)
{
    if (*screen == SCREEN_HOME) {
        if (target == 7) {
            settings->page = SMN_SETTINGS_MAIN;
            *screen = SCREEN_SETTINGS;

            puts("SMN APP MANAGER: opening Settings");

            if (render_screen(gfx, cursor, *screen, settings) < 0)
                puts("SMN SETTINGS: render failed");

            return;
        }

        report_unavailable_app(target);
        return;
    }

    int old_cursor = settings->show_cursor;
    int old_transparency = settings->reduce_transparency;
    int old_contrast = settings->high_contrast;

    int action = smn_settings_handle_tap(
        settings, gfx->width, gfx->height,
        cursor->x, cursor->y);

    if (action == SMN_SETTINGS_HOME) {
        *screen = SCREEN_HOME;
        puts("SMN SETTINGS: returning to Home");
    } else if (action == SMN_SETTINGS_REDRAW) {
        puts("SMN SETTINGS: state changed");
    } else {
        return;
    }

    if (old_cursor != settings->show_cursor ||
        old_transparency != settings->reduce_transparency ||
        old_contrast != settings->high_contrast) {

        if (smn_settings_save(settings) < 0)
            perror("SMN SETTINGS: save failed");
        else
            puts("SMN SETTINGS: saved");
    }

    if (old_cursor != settings->show_cursor)
        printf("SMN SETTINGS: cursor %s\n",
               settings->show_cursor ? "enabled" : "disabled");

    if (render_screen(gfx, cursor, *screen, settings) < 0)
        puts("SMN UI: render failed");
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    SMNGfx gfx;

    if (smn_gfx_init(&gfx) < 0) {
        perror("SMN Home: framebuffer");
        return 1;
    }

    SMNSettingsState settings;
    smn_settings_init(&settings);

    if (smn_settings_load(&settings) < 0)
        puts("SMN SETTINGS: using defaults");
    else
        puts("SMN SETTINGS: configuration loaded");

    SMNCursor cursor = {0};
    SMNScreen screen = SCREEN_HOME;

    if (smn_home_render(&gfx) < 0) {
        fprintf(stderr, "SMN Home: initial render failed\n");
        smn_gfx_destroy(&gfx);
        return 1;
    }

    if (smn_gfx_present(&gfx) < 0) {
        fprintf(stderr, "SMN Home: initial framebuffer present failed\n");
        smn_gfx_destroy(&gfx);
        return 1;
    }

    SMNInput input;

    if (smn_input_open(&input, gfx.width, gfx.height) < 0) {
        smn_gfx_destroy(&gfx);
        return 1;
    }

    cursor.x = input.pointer_x;
    cursor.y = input.pointer_y;

    if (settings.show_cursor)
        cursor_present(&gfx, &cursor);

    puts("SMN HOME PROCESS: running");
    puts("SMN INPUT: mouse click / keyboard Enter");
    puts("SMN INPUT: ESC returns Home or exits Home");

    int running = 1;

    while (running) {
        int rc = smn_input_poll(&input, 50);

        if (rc < 0)
            break;

        if (input.escape_pressed) {
            if (screen == SCREEN_SETTINGS) {
                screen = SCREEN_HOME;

                if (render_screen(
                        &gfx, &cursor, screen, &settings) < 0)
                    break;

                puts("SMN SETTINGS: closed");
            } else {
                puts("SMN HOME: exit requested");
                running = 0;
            }

            continue;
        }

        if (input.home_pressed && screen != SCREEN_HOME) {
            screen = SCREEN_HOME;

            if (render_screen(
                    &gfx, &cursor, screen, &settings) < 0)
                break;

            continue;
        }

        if (input.delta_x != 0 || input.delta_y != 0) {
            int next_x = input.pointer_x;
            int next_y = input.pointer_y;

            if (next_x != cursor.x || next_y != cursor.y) {
                int old_x = cursor.x;
                int old_y = cursor.y;
                int old_cursor_visible = cursor.valid;

                cursor_restore(&gfx, &cursor);

                if (old_cursor_visible) {
                    (void)smn_gfx_present_rect(
                        &gfx, old_x, old_y, CURSOR_W, CURSOR_H);
                }

                cursor.x = next_x;
                cursor.y = next_y;

                if (settings.show_cursor)
                    cursor_present(&gfx, &cursor);
            }
        }

        if (input.left_pressed || input.enter_pressed) {
            int target = -1;

            if (screen == SCREEN_HOME) {
                target = smn_home_hit_test(
                    gfx.width, gfx.height,
                    cursor.x, cursor.y);

                if (target >= 0)
                    activate(target, &gfx, &cursor,
                             &screen, &settings);
            } else {
                activate(-1, &gfx, &cursor,
                         &screen, &settings);
            }
        }
    }

    cursor_restore(&gfx, &cursor);
    (void)smn_gfx_present(&gfx);

    smn_input_close(&input);
    smn_gfx_destroy(&gfx);

    puts("SMN HOME PROCESS: stopped");
    return 0;
}
