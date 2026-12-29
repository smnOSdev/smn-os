#include "smn-home.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int parse_dimension(const char *s, int *out)
{
    char *end = NULL;
    errno = 0;

    long value = strtol(s, &end, 10);

    if (errno || end == s || *end != '\0' ||
        value < 240 || value > 4096)
        return -1;

    *out = (int)value;
    return 0;
}

int main(int argc, char **argv)
{
    int width = 480;
    int height = 800;

    SMNHomeView view = SMN_HOME_PERSONAL;
    const char *name = "personal";
    int control = 0;
    int lock = 0;
    int folder_opaque = 0;

    if (argc == 3 || argc == 4) {
        if (parse_dimension(argv[1], &width) < 0 ||
            parse_dimension(argv[2], &height) < 0) {
            fprintf(stderr, "Usage: %s [width height [personal|simple|everyday|media|everyday-opaque|media-opaque|control|control-opaque|lock|lock-opaque|lock-drag]]\n", argv[0]);
            return 1;
        }
    } else if (argc != 1) {
        fprintf(stderr, "Usage: %s [width height [personal|simple|everyday|media|everyday-opaque|media-opaque|control|control-opaque|lock|lock-opaque|lock-drag]]\n", argv[0]);
        return 1;
    }

    if (argc == 4) {
        name = argv[3];
        if (!strcmp(name,"personal")) view = SMN_HOME_PERSONAL;
        else if (!strcmp(name,"simple")) view = SMN_HOME_SIMPLE;
        else if (!strcmp(name,"everyday")) view = SMN_HOME_EVERYDAY;
        else if (!strcmp(name,"media")) view = SMN_HOME_MEDIA;
        else if (!strcmp(name,"everyday-opaque")) { view = SMN_HOME_EVERYDAY; folder_opaque=1; }
        else if (!strcmp(name,"media-opaque")) { view = SMN_HOME_MEDIA; folder_opaque=1; }
        else if (!strcmp(name,"control")) control = 1;
        else if (!strcmp(name,"control-opaque")) control = 2;
        else if (!strcmp(name,"lock")) lock = 1;
        else if (!strcmp(name,"lock-opaque")) lock = 2;
        else if (!strcmp(name,"lock-drag")) lock = 3;
        else { fputs("Unknown Home page\n",stderr); return 1; }
    }

    SMNGfx gfx = {0};

    gfx.fd = -1;
    gfx.width = width;
    gfx.height = height;

    size_t count = (size_t)width * (size_t)height;
    gfx.framebuffer_size = count * sizeof(uint32_t);

    gfx.canvas = calloc(count, sizeof(uint32_t));
    gfx.framebuffer = calloc(1, gfx.framebuffer_size);

    if (!gfx.canvas || !gfx.framebuffer) {
        perror("SMN Preview: allocation");
        free(gfx.canvas);
        free(gfx.framebuffer);
        return 1;
    }

    gfx.fix.line_length = (uint32_t)(width * 4);

    gfx.var.xres = (uint32_t)width;
    gfx.var.yres = (uint32_t)height;
    gfx.var.xres_virtual = (uint32_t)width;
    gfx.var.yres_virtual = (uint32_t)height;
    gfx.var.bits_per_pixel = 32;

    gfx.var.red.offset = 16;
    gfx.var.red.length = 8;
    gfx.var.green.offset = 8;
    gfx.var.green.length = 8;
    gfx.var.blue.offset = 0;
    gfx.var.blue.length = 8;
    gfx.var.transp.offset = 24;
    gfx.var.transp.length = 8;

    smn_gfx_reset_clip(&gfx);

    SMNSettingsState quick = { .show_cursor=1, .reduce_transparency=(control==2 || lock==2),
                               .high_contrast=0 };
    int result = lock ? smn_home_render_lock(&gfx,&quick,time(NULL),lock==3?100:0) :
                 control ? smn_home_render_control(&gfx, view, &quick, time(NULL)) :
                           smn_home_render_view(&gfx, view, folder_opaque, 0);
    if (result < 0) {
        fprintf(stderr, "SMN Preview: render failed\n");
        free(gfx.canvas);
        free(gfx.framebuffer);
        return 1;
    }

    char filename[80];
    snprintf(filename, sizeof(filename),
             "smn-home-preview-%dx%d-%s.ppm", width, height, name);

    FILE *out = fopen(filename, "wb");

    if (!out) {
        perror("SMN Preview: output");
        free(gfx.canvas);
        free(gfx.framebuffer);
        return 1;
    }

    fprintf(out, "P6\n%d %d\n255\n", width, height);

    for (size_t i = 0; i < count; ++i) {
        uint32_t pixel = gfx.canvas[i];

        uint8_t rgb[3] = {
            (uint8_t)(pixel >> 16),
            (uint8_t)(pixel >> 8),
            (uint8_t)pixel
        };

        if (fwrite(rgb, sizeof(rgb), 1, out) != 1) {
            fprintf(stderr, "SMN Preview: write failed\n");
            fclose(out);
            free(gfx.canvas);
            free(gfx.framebuffer);
            return 1;
        }
    }

    fclose(out);

    printf("SMN HOME PREVIEW: %dx%d\nSaved: %s\n",
           width, height, filename);

    smn_home_destroy();
    free(gfx.canvas);
    free(gfx.framebuffer);

    return 0;
}
