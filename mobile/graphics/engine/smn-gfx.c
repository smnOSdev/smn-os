#include "smn-gfx.h"

#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>


static int valid_field(struct fb_bitfield field, int required)
{
    if (field.length == 0)
        return !required;

    if (field.length > 32 ||
        field.offset > 32 ||
        field.length > 32 - field.offset ||
        field.msb_right != 0)
        return 0;

    return 1;
}

static uint32_t field_mask(struct fb_bitfield field)
{
    if (!field.length)
        return 0;

    uint64_t mask = ((1ULL << field.length) - 1ULL)
                    << field.offset;

    return (uint32_t)mask;
}

static int valid_fb_format(const struct fb_var_screeninfo *var)
{
    if (!valid_field(var->red, 1) ||
        !valid_field(var->green, 1) ||
        !valid_field(var->blue, 1) ||
        !valid_field(var->transp, 0))
        return 0;

    uint32_t red = field_mask(var->red);
    uint32_t green = field_mask(var->green);
    uint32_t blue = field_mask(var->blue);
    uint32_t transp = field_mask(var->transp);

    if ((red & green) || (red & blue) || (green & blue) ||
        (red & transp) || (green & transp) || (blue & transp))
        return 0;

    return 1;
}

static uint32_t pack_channel(unsigned value,
                             struct fb_bitfield field)
{
    if (!field.length)
        return 0;

    uint64_t max = (1ULL << field.length) - 1ULL;
    uint64_t scaled = ((uint64_t)value * max) / 255ULL;

    return (uint32_t)(scaled << field.offset);
}


int smn_gfx_init(SMNGfx *gfx)
{
    if (!gfx)
        return -1;

    memset(gfx, 0, sizeof(*gfx));
    gfx->fd = -1;

    gfx->fd = open("/dev/fb0", O_RDWR);

    if (gfx->fd < 0) {
        perror("SMN GFX: open framebuffer");
        return -1;
    }

    if (ioctl(gfx->fd, FBIOGET_VSCREENINFO, &gfx->var) < 0 ||
        ioctl(gfx->fd, FBIOGET_FSCREENINFO, &gfx->fix) < 0) {
        perror("SMN GFX: framebuffer info");
        smn_gfx_destroy(gfx);
        return -1;
    }

    if (gfx->var.bits_per_pixel != 32 ||
        gfx->var.xres == 0 ||
        gfx->var.yres == 0 ||
        gfx->var.xres > INT_MAX ||
        gfx->var.yres > INT_MAX ||
        !valid_fb_format(&gfx->var)) {
        fprintf(stderr, "SMN GFX: unsupported framebuffer format\n");
        smn_gfx_destroy(gfx);
        return -1;
    }

    uint64_t x_end =
        (uint64_t)gfx->var.xoffset + gfx->var.xres;
    uint64_t y_end =
        (uint64_t)gfx->var.yoffset + gfx->var.yres;

    if (x_end > gfx->var.xres_virtual ||
        y_end > gfx->var.yres_virtual) {
        fprintf(stderr, "SMN GFX: invalid framebuffer offsets\n");
        smn_gfx_destroy(gfx);
        return -1;
    }

    uint64_t row_bytes = x_end * 4ULL;

    if (row_bytes > gfx->fix.line_length) {
        fprintf(stderr, "SMN GFX: invalid framebuffer pitch\n");
        smn_gfx_destroy(gfx);
        return -1;
    }

    uint64_t last_row = y_end - 1;

    if (last_row != 0 &&
        gfx->fix.line_length >
            (UINT64_MAX - row_bytes) / last_row) {
        fprintf(stderr, "SMN GFX: framebuffer size overflow\n");
        smn_gfx_destroy(gfx);
        return -1;
    }

    uint64_t required_size =
        last_row * gfx->fix.line_length + row_bytes;

    uint64_t fb_size = gfx->fix.smem_len;

    if (fb_size == 0) {
        fb_size = (uint64_t)gfx->fix.line_length *
                  gfx->var.yres_virtual;
    }

    if (fb_size == 0 ||
        fb_size > SIZE_MAX ||
        required_size > fb_size) {
        fprintf(stderr, "SMN GFX: framebuffer memory range invalid\n");
        smn_gfx_destroy(gfx);
        return -1;
    }

    gfx->width = (int)gfx->var.xres;
    gfx->height = (int)gfx->var.yres;
    gfx->framebuffer_size = (size_t)fb_size;

    if ((size_t)gfx->width >
        SIZE_MAX / (size_t)gfx->height / sizeof(uint32_t)) {
        fprintf(stderr, "SMN GFX: canvas size overflow\n");
        smn_gfx_destroy(gfx);
        return -1;
    }

    gfx->framebuffer = mmap(
        NULL,
        gfx->framebuffer_size,
        PROT_READ | PROT_WRITE,
        MAP_SHARED,
        gfx->fd,
        0
    );

    if (gfx->framebuffer == MAP_FAILED) {
        gfx->framebuffer = NULL;
        perror("SMN GFX: mmap");
        smn_gfx_destroy(gfx);
        return -1;
    }

    gfx->canvas = calloc(
        (size_t)gfx->width * (size_t)gfx->height,
        sizeof(uint32_t)
    );

    if (!gfx->canvas) {
        perror("SMN GFX: canvas allocation");
        smn_gfx_destroy(gfx);
        return -1;
    }

    smn_gfx_reset_clip(gfx);

    printf("SMN GFX initialized: %dx%d, %u bpp\n",
           gfx->width,
           gfx->height,
           gfx->var.bits_per_pixel);

    return 0;
}

void smn_gfx_destroy(SMNGfx *gfx)
{
    if (!gfx)
        return;

    free(gfx->canvas);
    gfx->canvas = NULL;

    if (gfx->framebuffer)
        munmap(gfx->framebuffer, gfx->framebuffer_size);

    gfx->framebuffer = NULL;

    if (gfx->fd >= 0)
        close(gfx->fd);

    gfx->fd = -1;
}

void smn_gfx_clear(SMNGfx *gfx, uint32_t color)
{
    if (!gfx || !gfx->canvas)
        return;

    size_t count = (size_t)gfx->width * (size_t)gfx->height;

    for (size_t i = 0; i < count; i++)
        gfx->canvas[i] = color & 0x00FFFFFF;
}

void smn_gfx_pixel(SMNGfx *gfx, int x, int y,
                   uint32_t color, uint8_t alpha)
{
    if (!gfx || !gfx->canvas || alpha == 0)
        return;

    if (x < 0 || y < 0 ||
        x >= gfx->width || y >= gfx->height)
        return;

    if (x < gfx->clip_x ||
        y < gfx->clip_y ||
        (int64_t)x >= (int64_t)gfx->clip_x + gfx->clip_width ||
        (int64_t)y >= (int64_t)gfx->clip_y + gfx->clip_height)
        return;

    uint32_t *dst = &gfx->canvas[
        (size_t)y * (size_t)gfx->width + (size_t)x
    ];

    if (alpha == 255) {
        *dst = color & 0x00FFFFFF;
        return;
    }

    unsigned a = alpha;
    unsigned inv_a = 255U - a;

    unsigned r = (color >> 16) & 255U;
    unsigned g = (color >> 8) & 255U;
    unsigned b = color & 255U;

    unsigned old_r = (*dst >> 16) & 255U;
    unsigned old_g = (*dst >> 8) & 255U;
    unsigned old_b = *dst & 255U;

    r = (r * a + old_r * inv_a) / 255U;
    g = (g * a + old_g * inv_a) / 255U;
    b = (b * a + old_b * inv_a) / 255U;

    *dst = (r << 16) | (g << 8) | b;
}

void smn_gfx_rect(SMNGfx *gfx, int x, int y,
                  int width, int height,
                  uint32_t color, uint8_t alpha)
{
    if (!gfx || !gfx->canvas ||
        gfx->width <= 0 || gfx->height <= 0 ||
        width <= 0 || height <= 0 || alpha == 0)
        return;

    int64_t left = x;
    int64_t top = y;
    int64_t right = left + (int64_t)width;
    int64_t bottom = top + (int64_t)height;

    int64_t clip_left = gfx->clip_x;
    int64_t clip_top = gfx->clip_y;
    int64_t clip_right = clip_left + gfx->clip_width;
    int64_t clip_bottom = clip_top + gfx->clip_height;

    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > gfx->width) right = gfx->width;
    if (bottom > gfx->height) bottom = gfx->height;

    if (left < clip_left) left = clip_left;
    if (top < clip_top) top = clip_top;
    if (right > clip_right) right = clip_right;
    if (bottom > clip_bottom) bottom = clip_bottom;

    if (left >= right || top >= bottom)
        return;

    size_t visible_width = (size_t)(right - left);
    uint32_t rgb = color & 0x00FFFFFF;

    for (int64_t py = top; py < bottom; py++) {
        size_t offset =
            (size_t)py * (size_t)gfx->width + (size_t)left;

        uint32_t *dst = gfx->canvas + offset;

        if (alpha == 255) {
            for (size_t px = 0; px < visible_width; px++)
                dst[px] = rgb;
            continue;
        }

        unsigned a = alpha;
        unsigned inv_a = 255U - a;

        unsigned r = (rgb >> 16) & 255U;
        unsigned g = (rgb >> 8) & 255U;
        unsigned b = rgb & 255U;

        for (size_t px = 0; px < visible_width; px++) {
            uint32_t old = dst[px];

            unsigned old_r = (old >> 16) & 255U;
            unsigned old_g = (old >> 8) & 255U;
            unsigned old_b = old & 255U;

            unsigned out_r = (r * a + old_r * inv_a) / 255U;
            unsigned out_g = (g * a + old_g * inv_a) / 255U;
            unsigned out_b = (b * a + old_b * inv_a) / 255U;

            dst[px] = (out_r << 16) | (out_g << 8) | out_b;
        }
    }
}

void smn_gfx_line(SMNGfx *gfx,
                  int x0, int y0, int x1, int y1,
                  uint32_t color, uint8_t alpha)
{
    if (!gfx || !gfx->canvas || alpha == 0 ||
        gfx->width <= 0 || gfx->height <= 0 ||
        gfx->clip_width <= 0 || gfx->clip_height <= 0)
        return;

    int64_t left = gfx->clip_x;
    int64_t top = gfx->clip_y;
    int64_t right = left + gfx->clip_width - 1;
    int64_t bottom = top + gfx->clip_height - 1;

    long double ax = x0;
    long double ay = y0;
    long double dx = (long double)x1 - x0;
    long double dy = (long double)y1 - y0;

    long double t0 = 0.0L;
    long double t1 = 1.0L;

    long double p[4] = {-dx, dx, -dy, dy};
    long double q[4] = {
        ax - left,
        right - ax,
        ay - top,
        bottom - ay
    };

    for (int i = 0; i < 4; i++) {
        if (p[i] == 0.0L) {
            if (q[i] < 0.0L)
                return;
            continue;
        }

        long double r = q[i] / p[i];

        if (p[i] < 0.0L) {
            if (r > t1)
                return;
            if (r > t0)
                t0 = r;
        } else {
            if (r < t0)
                return;
            if (r < t1)
                t1 = r;
        }
    }

    long double sx = ax + t0 * dx;
    long double sy = ay + t0 * dy;
    long double ex = ax + t1 * dx;
    long double ey = ay + t1 * dy;

    int64_t x_start = (int64_t)(sx >= 0.0L ? sx + 0.5L : sx - 0.5L);
    int64_t y_start = (int64_t)(sy >= 0.0L ? sy + 0.5L : sy - 0.5L);
    int64_t x_end = (int64_t)(ex >= 0.0L ? ex + 0.5L : ex - 0.5L);
    int64_t y_end = (int64_t)(ey >= 0.0L ? ey + 0.5L : ey - 0.5L);

    if (x_start < left) x_start = left;
    if (x_start > right) x_start = right;
    if (y_start < top) y_start = top;
    if (y_start > bottom) y_start = bottom;

    if (x_end < left) x_end = left;
    if (x_end > right) x_end = right;
    if (y_end < top) y_end = top;
    if (y_end > bottom) y_end = bottom;

    int64_t dx_line = x_end >= x_start
        ? x_end - x_start : x_start - x_end;
    int64_t dy_line = y_end >= y_start
        ? y_start - y_end : y_end - y_start;

    int64_t sx_step = x_start < x_end ? 1 : -1;
    int64_t sy_step = y_start < y_end ? 1 : -1;
    int64_t error = dx_line + dy_line;

    for (;;) {
        smn_gfx_pixel(gfx, (int)x_start, (int)y_start,
                      color, alpha);

        if (x_start == x_end && y_start == y_end)
            break;

        int64_t e2 = 2 * error;

        if (e2 >= dy_line) {
            error += dy_line;
            x_start += sx_step;
        }

        if (e2 <= dx_line) {
            error += dx_line;
            y_start += sy_step;
        }
    }
}

int smn_gfx_present_rect(SMNGfx *gfx,
                          int x, int y,
                          int rect_width, int rect_height)
{
    if (!gfx || !gfx->canvas || !gfx->framebuffer ||
        gfx->width <= 0 || gfx->height <= 0 ||
        gfx->fix.line_length == 0 ||
        rect_width <= 0 || rect_height <= 0)
        return -1;

    /* Use 64-bit coordinates to avoid overflow during clipping. */
    int64_t left = (int64_t)x;
    int64_t top = (int64_t)y;
    int64_t right = left + (int64_t)rect_width;
    int64_t bottom = top + (int64_t)rect_height;

    if (left < 0)
        left = 0;
    if (top < 0)
        top = 0;
    if (right > (int64_t)gfx->width)
        right = (int64_t)gfx->width;
    if (bottom > (int64_t)gfx->height)
        bottom = (int64_t)gfx->height;

    /* A rectangle entirely outside the screen needs no copying. */
    if (right <= left || bottom <= top)
        return 0;

    size_t canvas_width = (size_t)gfx->width;
    size_t canvas_height = (size_t)gfx->height;

    if (canvas_width > SIZE_MAX / canvas_height)
        return -1;

    size_t source_x = (size_t)left;
    size_t source_y = (size_t)top;
    size_t copy_width = (size_t)(right - left);
    size_t copy_height = (size_t)(bottom - top);

    size_t pitch = (size_t)gfx->fix.line_length;
    size_t framebuffer_x = (size_t)gfx->var.xoffset;
    size_t framebuffer_y = (size_t)gfx->var.yoffset;

    if (framebuffer_x > SIZE_MAX - source_x)
        return -1;

    size_t x_start = framebuffer_x + source_x;

    if (copy_width > SIZE_MAX - x_start)
        return -1;

    size_t x_end = x_start + copy_width;

    if (x_end > SIZE_MAX / sizeof(uint32_t))
        return -1;

    size_t row_end_bytes = x_end * sizeof(uint32_t);

    if (row_end_bytes > pitch)
        return -1;

    if (framebuffer_y > SIZE_MAX - source_y)
        return -1;

    size_t y_start = framebuffer_y + source_y;

    if (copy_height > SIZE_MAX - y_start)
        return -1;

    size_t y_end = y_start + copy_height;
    size_t last_row = y_end - 1;

    if (last_row > SIZE_MAX / pitch)
        return -1;

    size_t last_row_offset = last_row * pitch;

    if (row_end_bytes > SIZE_MAX - last_row_offset)
        return -1;

    size_t required_size = last_row_offset + row_end_bytes;

    /* Validate the complete destination rectangle before writing. */
    if (required_size > gfx->framebuffer_size)
        return -1;

    for (size_t row = 0; row < copy_height; ++row) {
        size_t source_index =
            (source_y + row) * canvas_width + source_x;

        size_t row_offset =
            (y_start + row) * pitch;

        for (size_t col = 0; col < copy_width; ++col) {
            size_t offset =
                row_offset +
                (x_start + col) * sizeof(uint32_t);

            uint32_t c = gfx->canvas[source_index + col];

            uint32_t pixel =
                pack_channel((c >> 16) & 255U, gfx->var.red) |
                pack_channel((c >> 8) & 255U, gfx->var.green) |
                pack_channel(c & 255U, gfx->var.blue) |
                pack_channel(255U, gfx->var.transp);

            memcpy(gfx->framebuffer + offset,
                   &pixel, sizeof(pixel));
        }
    }

    return 0;
}

int smn_gfx_present(SMNGfx *gfx)
{
    if (!gfx)
        return -1;

    return smn_gfx_present_rect(
        gfx, 0, 0, gfx->width, gfx->height);
}

void smn_gfx_rounded_rect(SMNGfx *gfx,
                          int x, int y,
                          int width, int height,
                          int radius,
                          uint32_t color,
                          uint8_t alpha)
{
    if (!gfx || !gfx->canvas || width <= 0 || height <= 0)
        return;

    if (radius <= 0) {
        smn_gfx_rect(gfx, x, y, width, height, color, alpha);
        return;
    }

    int max_radius = width < height ? width / 2 : height / 2;

    if (radius > max_radius)
        radius = max_radius;

    int64_t left = x;
    int64_t top = y;
    int64_t right = left + width;
    int64_t bottom = top + height;

    /* Clip drawing area to framebuffer boundaries. */
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > gfx->width) right = gfx->width;
    if (bottom > gfx->height) bottom = gfx->height;

    if (left >= right || top >= bottom)
        return;

    int64_t r2 = (int64_t)radius * 2;
    int64_t radius_sq = r2 * r2;

    for (int64_t sy = top; sy < bottom; sy++) {
        int64_t py = sy - y;
        int64_t cy = 2 * py + 1;

        if (cy < r2) cy = r2;
        if (cy > 2 * ((int64_t)height - radius))
            cy = 2 * ((int64_t)height - radius);

        for (int64_t sx = left; sx < right; sx++) {
            int64_t px = sx - x;
            int64_t cx = 2 * px + 1;

            if (cx < r2) cx = r2;
            if (cx > 2 * ((int64_t)width - radius))
                cx = 2 * ((int64_t)width - radius);

            int64_t dx = 2 * px + 1 - cx;
            int64_t dy = 2 * py + 1 - cy;

            if (dx * dx + dy * dy <= radius_sq) {
                smn_gfx_pixel(gfx, (int)sx, (int)sy,
                              color, alpha);
            }
        }
    }
}



static int rounded_contains(int64_t px2, int64_t py2,
                            int64_t width, int64_t height,
                            int64_t radius)
{
    if (width <= 0 || height <= 0)
        return 0;

    /*
     * Reject points outside the rectangle before distance
     * calculations. This also bounds all subsequent arithmetic.
     */
    if (px2 < 0 || py2 < 0 ||
        px2 >= 2 * width ||
        py2 >= 2 * height)
        return 0;

    if (radius <= 0)
        return 1;

    int64_t max_radius =
        width < height ? width / 2 : height / 2;

    if (radius > max_radius)
        radius = max_radius;

    int64_t cx = px2;
    int64_t cy = py2;

    int64_t left_limit = 2 * radius;
    int64_t right_limit = 2 * (width - radius);
    int64_t top_limit = 2 * radius;
    int64_t bottom_limit = 2 * (height - radius);

    if (cx < left_limit)
        cx = left_limit;
    if (cx > right_limit)
        cx = right_limit;

    if (cy < top_limit)
        cy = top_limit;
    if (cy > bottom_limit)
        cy = bottom_limit;

    int64_t dx = px2 - cx;
    int64_t dy = py2 - cy;

    /*
     * After bounds checking and radius clamping:
     * |dx| and |dy| cannot exceed INT_MAX.
     * Their squared sum fits in signed int64_t.
     */
    int64_t distance_sq = dx * dx + dy * dy;
    int64_t radius_sq = 4 * radius * radius;

    return distance_sq <= radius_sq;
}

void smn_gfx_rounded_rect_outline(SMNGfx *gfx,
                                  int x, int y,
                                  int width, int height,
                                  int radius,
                                  int thickness,
                                  uint32_t color,
                                  uint8_t alpha)
{
    if (!gfx || !gfx->canvas ||
        width <= 0 || height <= 0 ||
        thickness <= 0 || alpha == 0)
        return;

    if (radius < 0)
        radius = 0;

    int64_t left = x;
    int64_t top = y;
    int64_t right = left + width;
    int64_t bottom = top + height;

    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > gfx->width) right = gfx->width;
    if (bottom > gfx->height) bottom = gfx->height;

    if (left >= right || top >= bottom)
        return;

    int64_t inner_width = (int64_t)width - 2LL * thickness;
    int64_t inner_height = (int64_t)height - 2LL * thickness;

    int64_t inner_radius = (int64_t)radius - thickness;
    if (inner_radius < 0)
        inner_radius = 0;

    for (int64_t sy = top; sy < bottom; sy++) {
        int64_t py2 = 2 * (sy - y) + 1;

        for (int64_t sx = left; sx < right; sx++) {
            int64_t px2 = 2 * (sx - x) + 1;

            int inside_outer = rounded_contains(
                px2, py2, width, height, radius);

            if (!inside_outer)
                continue;

            int inside_inner = 0;

            if (inner_width > 0 && inner_height > 0) {
                inside_inner = rounded_contains(
                    px2 - 2LL * thickness,
                    py2 - 2LL * thickness,
                    inner_width,
                    inner_height,
                    inner_radius);
            }

            if (!inside_inner) {
                smn_gfx_pixel(gfx, (int)sx, (int)sy,
                              color, alpha);
            }
        }
    }
}


void smn_gfx_set_clip(SMNGfx *gfx,
                      int x, int y,
                      int width, int height)
{
    if (!gfx)
        return;

    if (width <= 0 || height <= 0) {
        gfx->clip_x = 0;
        gfx->clip_y = 0;
        gfx->clip_width = 0;
        gfx->clip_height = 0;
        return;
    }

    int64_t left = x;
    int64_t top = y;
    int64_t right = left + (int64_t)width;
    int64_t bottom = top + (int64_t)height;

    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > gfx->width) right = gfx->width;
    if (bottom > gfx->height) bottom = gfx->height;

    if (left >= right || top >= bottom) {
        gfx->clip_x = 0;
        gfx->clip_y = 0;
        gfx->clip_width = 0;
        gfx->clip_height = 0;
        return;
    }

    gfx->clip_x = (int)left;
    gfx->clip_y = (int)top;
    gfx->clip_width = (int)(right - left);
    gfx->clip_height = (int)(bottom - top);
}

void smn_gfx_reset_clip(SMNGfx *gfx)
{
    if (!gfx)
        return;

    gfx->clip_x = 0;
    gfx->clip_y = 0;
    gfx->clip_width = gfx->width;
    gfx->clip_height = gfx->height;
    gfx->clip_stack_depth = 0;
}

int smn_gfx_push_clip(SMNGfx *gfx,
                      int x, int y,
                      int width, int height)
{
    if (!gfx)
        return -1;

    int depth = gfx->clip_stack_depth;

    if (depth < 0 || depth >= SMN_GFX_CLIP_STACK_MAX)
        return -1;

    if (gfx->width <= 0 || gfx->height <= 0 ||
        gfx->clip_x < 0 || gfx->clip_y < 0 ||
        gfx->clip_width < 0 || gfx->clip_height < 0)
        return -1;

    int64_t parent_right =
        (int64_t)gfx->clip_x + gfx->clip_width;
    int64_t parent_bottom =
        (int64_t)gfx->clip_y + gfx->clip_height;

    if (parent_right > gfx->width ||
        parent_bottom > gfx->height)
        return -1;

    int64_t left = x;
    int64_t top = y;
    int64_t right = left + (int64_t)width;
    int64_t bottom = top + (int64_t)height;

    if (width <= 0 || height <= 0 ||
        gfx->clip_width == 0 || gfx->clip_height == 0) {
        left = top = right = bottom = 0;
    } else {
        if (left < gfx->clip_x) left = gfx->clip_x;
        if (top < gfx->clip_y) top = gfx->clip_y;
        if (right > parent_right) right = parent_right;
        if (bottom > parent_bottom) bottom = parent_bottom;

        if (left >= right || top >= bottom)
            left = top = right = bottom = 0;
    }

    gfx->clip_stack_x[depth] = gfx->clip_x;
    gfx->clip_stack_y[depth] = gfx->clip_y;
    gfx->clip_stack_width[depth] = gfx->clip_width;
    gfx->clip_stack_height[depth] = gfx->clip_height;

    gfx->clip_stack_depth = depth + 1;

    gfx->clip_x = (int)left;
    gfx->clip_y = (int)top;
    gfx->clip_width = (int)(right - left);
    gfx->clip_height = (int)(bottom - top);

    return 0;
}

int smn_gfx_pop_clip(SMNGfx *gfx)
{
    if (!gfx ||
        gfx->clip_stack_depth <= 0 ||
        gfx->clip_stack_depth > SMN_GFX_CLIP_STACK_MAX)
        return -1;

    int depth = gfx->clip_stack_depth - 1;

    gfx->clip_x = gfx->clip_stack_x[depth];
    gfx->clip_y = gfx->clip_stack_y[depth];
    gfx->clip_width = gfx->clip_stack_width[depth];
    gfx->clip_height = gfx->clip_stack_height[depth];

    gfx->clip_stack_depth = depth;

    return 0;
}
