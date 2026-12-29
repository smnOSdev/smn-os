#include <unistd.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <errno.h>
#define _POSIX_C_SOURCE 200809L

#include "smn-settings.h"
#include "smn-font.h"

#include <stdio.h>
#include <string.h>
#include <sys/utsname.h>

#define BG_COLOR       0x0B1421
#define PANEL_COLOR    0x192638
#define TEXT_COLOR     0xE8EEF5
#define MUTED_COLOR    0x9DABB9
#define ACCENT_COLOR   0x91B6D8
#define ACTIVE_COLOR   0x6A9BC8

static void read_value(const char *path,
                       char *buffer,
                       size_t size,
                       const char *fallback)
{
    FILE *file = fopen(path, "r");

    if (!file) {
        snprintf(buffer, size, "%s", fallback);
        return;
    }

    if (!fgets(buffer, (int)size, file))
        snprintf(buffer, size, "%s", fallback);

    fclose(file);

    buffer[strcspn(buffer, "\r\n")] = '\0';
}

static int load_settings_font(SMNFont *font, int bold)
{
    const char *system_path = bold
        ? "/usr/share/smn/DejaVuSans-Bold.ttf"
        : "/usr/share/smn/DejaVuSans.ttf";

    const char *local_path = bold
        ? "fonts/DejaVuSans-Bold.ttf"
        : "fonts/DejaVuSans.ttf";

    if (smn_font_load(font, system_path) == 0)
        return 0;

    return smn_font_load(font, local_path);
}

static void draw_text(
    SMNGfx *g,
    const SMNFont *font,
    const char *text,
    int x, int y,
    int size,
    uint32_t color,
    uint8_t alpha)
{
    if (font && font->info)
        (void)smn_font_draw(
            g, font, text, x, y, size, color, alpha);
}

static void draw_centered(
    SMNGfx *g,
    const SMNFont *font,
    const char *text,
    int cx, int y,
    int size,
    uint32_t color,
    uint8_t alpha)
{
    int width = smn_font_width(font, text, size);

    if (width >= 0)
        draw_text(g, font, text, cx - width / 2,
                  y, size, color, alpha);
}

static void panel(
    SMNGfx *g,
    const SMNSettingsState *state,
    int x, int y, int w, int h)
{
    if (state->reduce_transparency) {
        smn_gfx_rounded_rect(g, x, y, w, h, 17, 0x202A3B, 255);
        smn_gfx_rounded_rect_outline(g, x, y, w, h, 17, 1,
            state->high_contrast ? 0x8B9DB5 : 0x344155, 255);
        return;
    }
    unsigned alpha = 175U;

    smn_gfx_rounded_rect(
        g, x, y + 3, w, h, 17, 0x030810, 70);

    smn_gfx_rounded_rect(
        g, x, y, w, h, 17, PANEL_COLOR, (uint8_t)alpha);

    smn_gfx_rounded_rect_outline(
        g, x, y, w, h, 17, 1,
        state->high_contrast ? 0xEAF4FF : 0x8095AD,
        state->high_contrast ? 150 : 65);
}

static void draw_back(
    SMNGfx *g,
    int x, int y,
    const SMNFont *font)
{
    smn_gfx_rounded_rect(
        g, x, y, 46, 42, 13, PANEL_COLOR, 190);

    smn_gfx_line(g, x + 27, y + 21,
                 x + 15, y + 21, ACCENT_COLOR, 230);

    smn_gfx_line(g, x + 15, y + 21,
                 x + 23, y + 13, ACCENT_COLOR, 230);

    smn_gfx_line(g, x + 15, y + 21,
                 x + 23, y + 29, ACCENT_COLOR, 230);

    (void)font;
}

static void draw_header(
    SMNGfx *g,
    const SMNSettingsState *state,
    const SMNFont *regular,
    const SMNFont *bold,
    const char *title,
    const char *subtitle)
{
    int margin = g->width / 12;

    draw_back(g, margin, 42, regular);

    draw_text(
        g, bold, title, margin, 112, 32,
        TEXT_COLOR, 255);

    draw_text(
        g, regular, subtitle, margin, 154, 15,
        state->high_contrast ? 0xD4DFEC : MUTED_COLOR, 240);
}

static void draw_chevron(SMNGfx *g, int x, int y)
{
    smn_gfx_line(
        g, x - 5, y - 6, x + 1, y,
        ACCENT_COLOR, 200);

    smn_gfx_line(
        g, x + 1, y, x - 5, y + 6,
        ACCENT_COLOR, 200);
}

static void draw_row(
    SMNGfx *g,
    const SMNSettingsState *state,
    const SMNFont *regular,
    const SMNFont *bold,
    int x, int y, int w, int h,
    const char *title,
    const char *subtitle)
{
    panel(g, state, x, y, w, h);

    draw_text(
        g, bold, title,
        x + 19, y + 15, 18, TEXT_COLOR, 255);

    draw_text(
        g, regular, subtitle,
        x + 19, y + 42, 13, MUTED_COLOR, 235);

    draw_chevron(g, x + w - 23, y + h / 2);
}

static void draw_toggle(
    SMNGfx *g,
    int x, int y,
    int enabled)
{
    uint32_t color = enabled ? ACTIVE_COLOR : 0x455363;

    smn_gfx_rounded_rect(
        g, x, y, 51, 29, 15, color, 230);

    int knob_x = enabled ? x + 36 : x + 15;

    smn_gfx_rounded_rect(
        g, knob_x - 10, y + 4, 21, 21, 11,
        0xF4F7FB, 255);
}

static void draw_option(
    SMNGfx *g,
    const SMNSettingsState *state,
    const SMNFont *regular,
    const SMNFont *bold,
    int x, int y, int w, int h,
    const char *title,
    const char *subtitle,
    int enabled)
{
    panel(g, state, x, y, w, h);

    draw_text(
        g, bold, title,
        x + 17, y + 13, 17, TEXT_COLOR, 255);

    draw_text(
        g, regular, subtitle,
        x + 17, y + 39, 12, MUTED_COLOR, 235);

    draw_toggle(
        g, x + w - 68, y + (h - 29) / 2, enabled);
}

static void draw_info(
    SMNGfx *g,
    const SMNSettingsState *state,
    const SMNFont *regular,
    const SMNFont *bold,
    int x, int y, int w,
    const char *title,
    const char *value)
{
    int h = 65;

    panel(g, state, x, y, w, h);

    draw_text(
        g, regular, title,
        x + 17, y + 9, 13, MUTED_COLOR, 240);

    draw_text(
        g, bold, value,
        x + 17, y + 32, 16, TEXT_COLOR, 255);
}

static void render_main(
    SMNGfx *g,
    const SMNSettingsState *state,
    const SMNFont *regular,
    const SMNFont *bold)
{
    int margin = g->width / 12;
    int width = g->width - margin * 2;
    int top = g->height * 22 / 100;
    int row_h = g->height / 10;

    draw_header(
        g, state, regular, bold,
        "Settings", "System preferences and controls");

    draw_text(
        g, bold, "PREFERENCES",
        margin, top - 21, 12, MUTED_COLOR, 230);

    draw_row(g, state, regular, bold,
             margin, top, width, row_h - 9,
             "Display", "Screen resolution and format");

    draw_row(g, state, regular, bold,
             margin, top + row_h, width, row_h - 9,
             "Appearance", "Cursor, contrast and glass");

    draw_row(g, state, regular, bold,
             margin, top + row_h * 2, width, row_h - 9,
             "Input & controls", "Keyboard and pointer devices");

    draw_row(g, state, regular, bold,
             margin, top + row_h * 3, width, row_h - 9,
             "About SMN OS", "Kernel and system information");

    draw_centered(
        g, regular, "SMN OS  |  DEVELOPMENT BUILD",
        g->width / 2, g->height - 55,
        11, MUTED_COLOR, 190);
}

static void render_display(
    SMNGfx *g,
    const SMNSettingsState *state,
    const SMNFont *regular,
    const SMNFont *bold)
{
    char resolution[64];
    char bpp[64];

    read_value(
        "/sys/class/graphics/fb0/virtual_size",
        resolution, sizeof(resolution), "Unavailable");

    read_value(
        "/sys/class/graphics/fb0/bits_per_pixel",
        bpp, sizeof(bpp), "Unavailable");

    char value[96];

    int margin = g->width / 12;
    int width = g->width - margin * 2;
    int top = g->height * 25 / 100;

    draw_header(
        g, state, regular, bold,
        "Display", "Current graphics configuration");

    snprintf(value, sizeof(value), "%s pixels", resolution);
    draw_info(g, state, regular, bold,
              margin, top, width, "Resolution", value);

    snprintf(value, sizeof(value), "%s-bit", bpp);
    draw_info(g, state, regular, bold,
              margin, top + 77, width, "Color depth", value);

    draw_info(g, state, regular, bold,
              margin, top + 154, width,
              "Graphics backend", "Linux framebuffer");

    draw_info(g, state, regular, bold,
              margin, top + 231, width,
              "Display driver", "DRM / VirtIO GPU");
}

static void render_appearance(
    SMNGfx *g,
    const SMNSettingsState *state,
    const SMNFont *regular,
    const SMNFont *bold)
{
    int margin = g->width / 12;
    int width = g->width - margin * 2;
    int top = g->height * 25 / 100;
    int row_h = g->height / 10;

    draw_header(
        g, state, regular, bold,
        "Appearance", "Customize your interface");

    draw_option(
        g, state, regular, bold,
        margin, top, width, row_h,
        "Show pointer", "Display the mouse cursor",
        state->show_cursor);

    draw_option(
        g, state, regular, bold,
        margin, top + row_h + 10, width, row_h,
        "Reduce transparency", "Use more opaque panels",
        state->reduce_transparency);

    draw_option(
        g, state, regular, bold,
        margin, top + (row_h + 10) * 2, width, row_h,
        "High contrast", "Improve text and border contrast",
        state->high_contrast);
}

static void render_input(
    SMNGfx *g,
    const SMNSettingsState *state,
    const SMNFont *regular,
    const SMNFont *bold)
{
    int margin = g->width / 12;
    int width = g->width - margin * 2;
    int top = g->height * 25 / 100;

    draw_header(
        g, state, regular, bold,
        "Input & controls", "Detected Linux input devices");

    FILE *file = fopen("/proc/bus/input/devices", "r");

    int row = 0;
    char line[256];

    if (file) {
        while (fgets(line, sizeof(line), file) &&
               row < 5) {
            if (strncmp(line, "N: Name=", 8) != 0)
                continue;

            char *begin = strchr(line, '"');
            if (!begin)
                continue;

            begin++;

            char *end = strchr(begin, '"');
            if (!end)
                continue;

            *end = '\0';

            draw_info(
                g, state, regular, bold,
                margin, top + row * 77, width,
                "Input device", begin);

            row++;
        }

        fclose(file);
    }

    if (row == 0) {
        draw_info(
            g, state, regular, bold,
            margin, top, width,
            "Input devices", "No devices detected");
    }
}

static void render_about(
    SMNGfx *g,
    const SMNSettingsState *state,
    const SMNFont *regular,
    const SMNFont *bold)
{
    struct utsname info;
    char value[128];
    char uptime[64];
    char memory[144];
    char total[64] = "Unknown";
    char available[64] = "Unknown";

    int margin = g->width / 12;
    int width = g->width - margin * 2;
    int top = g->height * 25 / 100;

    draw_header(
        g, state, regular, bold,
        "About SMN OS", "System information");

    if (uname(&info) == 0) {
        draw_info(
            g, state, regular, bold,
            margin, top, width,
            "Kernel", info.release);

        snprintf(value, sizeof(value), "%.48s / %.48s",
                 info.sysname, info.machine);

        draw_info(
            g, state, regular, bold,
            margin, top + 77, width,
            "Platform", value);
    }

    read_value("/proc/uptime", uptime, sizeof(uptime), "Unknown");
    char *space = strchr(uptime, ' ');
    if (space)
        *space = '\0';

    draw_info(
        g, state, regular, bold,
        margin, top + 154, width,
        "System uptime", uptime);

    FILE *file = fopen("/proc/meminfo", "r");

    if (file) {
        char line[128];

        while (fgets(line, sizeof(line), file)) {
            if (sscanf(line, "MemTotal: %63s", total) == 1)
                continue;

            if (sscanf(line, "MemAvailable: %63s", available) == 1)
                break;
        }

        fclose(file);
    }

    snprintf(memory, sizeof(memory), "%s / %s kB",
             available, total);

    draw_info(
        g, state, regular, bold,
        margin, top + 231, width,
        "Memory available / total", memory);
}



static int settings_data_mounted(void)
{
    FILE *file = fopen("/proc/mounts", "r");
    if (!file)
        return 0;

    char line[512];
    char device[256];
    char mountpoint[256];

    while (fgets(line, sizeof(line), file)) {
        if (sscanf(line, "%255s %255s", device, mountpoint) == 2 &&
            strcmp(mountpoint, "/mnt/data") == 0) {
            fclose(file);
            return 1;
        }
    }

    fclose(file);
    return 0;
}

static int settings_get_paths(
    char *directory,
    size_t directory_size,
    char *settings_file,
    size_t settings_size,
    char *temporary_file,
    size_t temporary_size)
{
    const char *base = settings_data_mounted()
        ? "/mnt/data/smn"
        : "/etc/smn";

    if (snprintf(directory, directory_size, "%s", base) >=
            (int)directory_size ||
        snprintf(settings_file, settings_size,
                 "%s/settings.conf", base) >=
            (int)settings_size ||
        snprintf(temporary_file, temporary_size,
                 "%s/settings.conf.tmp", base) >=
            (int)temporary_size)
        return -1;

    return 0;
}

static void settings_read_bool(
    const char *line,
    const char *key,
    int *target)
{
    size_t key_length = strlen(key);

    if (strncmp(line, key, key_length) != 0 ||
        line[key_length] != '=')
        return;

    char *end = NULL;
    long value = strtol(line + key_length + 1, &end, 10);

    if (end == line + key_length + 1)
        return;

    while (*end == ' ' || *end == '\t' ||
           *end == '\r' || *end == '\n')
        end++;

    if (*end == '\0' && value >= 0 && value <= 1)
        *target = (int)value;
}

static int settings_read_file(
    const char *path,
    SMNSettingsState *state)
{
    FILE *file = fopen(path, "r");
    if (!file)
        return -1;

    char line[128];

    while (fgets(line, sizeof(line), file)) {
        settings_read_bool(line, "show_cursor",
                           &state->show_cursor);
        settings_read_bool(line, "reduce_transparency",
                           &state->reduce_transparency);
        settings_read_bool(line, "high_contrast",
                           &state->high_contrast);
    }

    int result = ferror(file) ? -1 : 0;
    fclose(file);
    return result;
}

int smn_settings_load(SMNSettingsState *state)
{
    if (!state)
        return -1;

    char directory[128];
    char settings_file[256];
    char temporary_file[256];

    if (settings_get_paths(
            directory, sizeof(directory),
            settings_file, sizeof(settings_file),
            temporary_file, sizeof(temporary_file)) < 0)
        return -1;

    if (settings_read_file(settings_file, state) == 0)
        return 0;

    /* Read the old rootfs configuration if data storage is empty. */
    if (settings_data_mounted())
        return settings_read_file("/etc/smn/settings.conf", state);

    return -1;
}

int smn_settings_save(const SMNSettingsState *state)
{
    if (!state)
        return -1;

    if (state->show_cursor < 0 || state->show_cursor > 1 ||
        state->reduce_transparency < 0 ||
        state->reduce_transparency > 1 ||
        state->high_contrast < 0 ||
        state->high_contrast > 1)
        return -1;

    char directory[128];
    char settings_file[256];
    char temporary_file[256];

    if (settings_get_paths(
            directory, sizeof(directory),
            settings_file, sizeof(settings_file),
            temporary_file, sizeof(temporary_file)) < 0)
        return -1;

    if (mkdir(directory, 0755) < 0 && errno != EEXIST)
        return -1;

    FILE *file = fopen(temporary_file, "w");
    if (!file)
        return -1;

    int written = fprintf(
        file,
        "show_cursor=%d\n"
        "reduce_transparency=%d\n"
        "high_contrast=%d\n",
        state->show_cursor,
        state->reduce_transparency,
        state->high_contrast
    );

    int close_result = fclose(file);

    if (written < 0 || close_result != 0) {
        (void)unlink(temporary_file);
        return -1;
    }

    if (rename(temporary_file, settings_file) < 0) {
        (void)unlink(temporary_file);
        return -1;
    }

    return 0;
}

void smn_settings_init(SMNSettingsState *state)
{
    if (!state)
        return;

    memset(state, 0, sizeof(*state));

    state->page = SMN_SETTINGS_MAIN;
    state->show_cursor = 1;
}

static SMNFont regular, bold;

void smn_settings_release_fonts(void)
{
    smn_font_destroy(&regular);
    smn_font_destroy(&bold);
}

int smn_settings_render(
    SMNGfx *g,
    const SMNSettingsState *state)
{
    if (!g || !state || !g->canvas)
        return -1;



    if (!regular.info && load_settings_font(&regular, 0) < 0) {
        fprintf(stderr, "SMN SETTINGS: regular font unavailable\n");
        return -1;
    }

    if (!bold.info && load_settings_font(&bold, 1) < 0)
        (void)smn_font_load(&bold, "fonts/DejaVuSans.ttf");

    /* Avoid repeated blending of the previous page into the new one. */
    smn_gfx_clear(g, BG_COLOR);

    switch (state->page) {
    case SMN_SETTINGS_MAIN:
        render_main(g, state, &regular, &bold);
        break;

    case SMN_SETTINGS_DISPLAY:
        render_display(g, state, &regular, &bold);
        break;

    case SMN_SETTINGS_APPEARANCE:
        render_appearance(g, state, &regular, &bold);
        break;

    case SMN_SETTINGS_INPUT:
        render_input(g, state, &regular, &bold);
        break;

    case SMN_SETTINGS_ABOUT:
        render_about(g, state, &regular, &bold);
        break;

    default:
        return -1;
    }

    return 0;
}

int smn_settings_handle_tap(
    SMNSettingsState *state,
    int width,
    int height,
    int x,
    int y)
{
    if (!state || width <= 0 || height <= 0)
        return SMN_SETTINGS_NO_CHANGE;

    int margin = width / 12;

    /* Back button. */
    if (y >= 35 && y <= 95 &&
        x >= margin && x <= margin + 65) {
        if (state->page == SMN_SETTINGS_MAIN)
            return SMN_SETTINGS_HOME;

        state->page = SMN_SETTINGS_MAIN;
        return SMN_SETTINGS_REDRAW;
    }

    if (state->page == SMN_SETTINGS_MAIN) {
        int top = height * 22 / 100;
        int row_h = height / 10;

        if (x < margin || x >= width - margin || y < top)
            return SMN_SETTINGS_NO_CHANGE;

        int row = (y - top) / row_h;

        switch (row) {
        case 0:
            state->page = SMN_SETTINGS_DISPLAY;
            break;
        case 1:
            state->page = SMN_SETTINGS_APPEARANCE;
            break;
        case 2:
            state->page = SMN_SETTINGS_INPUT;
            break;
        case 3:
            state->page = SMN_SETTINGS_ABOUT;
            break;
        default:
            return SMN_SETTINGS_NO_CHANGE;
        }

        return SMN_SETTINGS_REDRAW;
    }

    if (state->page == SMN_SETTINGS_APPEARANCE) {
        int top = height * 25 / 100;
        int row_h = height / 10 + 10;

        if (y < top)
            return SMN_SETTINGS_NO_CHANGE;

        int row = (y - top) / row_h;

        switch (row) {
        case 0:
            state->show_cursor = !state->show_cursor;
            break;
        case 1:
            state->reduce_transparency =
                !state->reduce_transparency;
            break;
        case 2:
            state->high_contrast = !state->high_contrast;
            break;
        default:
            return SMN_SETTINGS_NO_CHANGE;
        }

        return SMN_SETTINGS_REDRAW;
    }

    return SMN_SETTINGS_NO_CHANGE;
}
