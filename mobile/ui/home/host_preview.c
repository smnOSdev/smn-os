#include "smn-home.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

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

    if (argc == 3) {
        if (parse_dimension(argv[1], &width) < 0 ||
            parse_dimension(argv[2], &height) < 0) {
            fprintf(stderr, "Usage: %s [width height]\n", argv[0]);
            return 1;
        }
    } else if (argc != 1) {
        fprintf(stderr, "Usage: %s [width height]\n", argv[0]);
        return 1;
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

    if (smn_home_render(&gfx) < 0) {
        fprintf(stderr, "SMN Preview: render failed\n");
        free(gfx.canvas);
        free(gfx.framebuffer);
        return 1;
    }

    char filename[80];
    snprintf(filename, sizeof(filename),
             "smn-home-preview-%dx%d.ppm", width, height);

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

    free(gfx.canvas);
    free(gfx.framebuffer);

    return 0;
}
