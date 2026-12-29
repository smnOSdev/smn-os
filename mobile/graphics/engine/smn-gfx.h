#ifndef SMN_GFX_H
#define SMN_GFX_H

#include <stdint.h>
#include <stddef.h>
#include <linux/fb.h>

#define SMN_GFX_CLIP_STACK_MAX 16

typedef struct {
    int fd;
    int width;
    int height;
    /* Drawing clip rectangle. */
    int clip_x;
    int clip_y;
    int clip_width;
    int clip_height;
    /* Nested clipping stack. */
    int clip_stack_x[SMN_GFX_CLIP_STACK_MAX];
    int clip_stack_y[SMN_GFX_CLIP_STACK_MAX];
    int clip_stack_width[SMN_GFX_CLIP_STACK_MAX];
    int clip_stack_height[SMN_GFX_CLIP_STACK_MAX];
    int clip_stack_depth;


    uint8_t *framebuffer;
    size_t framebuffer_size;

    uint32_t *canvas;
    /* Optional last submitted frame, in ordinary RAM (never read fb0).
       Enable only while this process exclusively owns a stable framebuffer. */
    uint32_t *damage_shadow;
    int damage_width, damage_height, damage_valid;
    size_t last_present_pixels;

    /* DRM/KMS owns its own mapped scanout buffers. When non-NULL,
       framebuffer is not a drawable fbdev mapping. */
    struct SMNKms *kms;
    int refresh_hz;
    uint64_t completed_flips, last_flip_us;
    uint32_t last_flip_sequence;

    struct fb_var_screeninfo var;
    struct fb_fix_screeninfo fix;
} SMNGfx;

int smn_gfx_init(SMNGfx *gfx);
void smn_gfx_destroy(SMNGfx *gfx);

void smn_gfx_clear(SMNGfx *gfx, uint32_t color);
void smn_gfx_pixel(SMNGfx *gfx, int x, int y,
                   uint32_t color, uint8_t alpha);

void smn_gfx_rect(SMNGfx *gfx, int x, int y,
                  int width, int height,
                  uint32_t color, uint8_t alpha);

void smn_gfx_set_clip(SMNGfx *gfx,
                      int x, int y,
                      int width, int height);

void smn_gfx_reset_clip(SMNGfx *gfx);

int smn_gfx_push_clip(SMNGfx *gfx,
                      int x, int y,
                      int width, int height);

int smn_gfx_pop_clip(SMNGfx *gfx);	

void smn_gfx_rounded_rect(SMNGfx *gfx,
                          int x, int y,
                          int width, int height,
                          int radius,
                          uint32_t color,
                          uint8_t alpha);

void smn_gfx_rounded_rect_outline(SMNGfx *gfx,
                                  int x, int y,
                                  int width, int height,
                                  int radius,
                                  int thickness,
                                  uint32_t color,
                                  uint8_t alpha);



void smn_gfx_line(SMNGfx *gfx,
                  int x0, int y0, int x1, int y1,
                  uint32_t color, uint8_t alpha);


int smn_gfx_enable_damage(SMNGfx *gfx);
void smn_gfx_invalidate_damage(SMNGfx *gfx);
int smn_gfx_present_rect(SMNGfx *gfx,
                          int x, int y,
                          int width, int height);
int smn_gfx_present(SMNGfx *gfx);

#endif
