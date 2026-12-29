#ifndef SMN_KMS_H
#define SMN_KMS_H

#include "smn-gfx.h"

/* Standalone Linux KMS backend. No libdrm/GBM dependency; rendering
 * is still CPU-side. Only an inactive scanout buffer is ever written. */
int smn_kms_init(SMNGfx *gfx);
void smn_kms_destroy(SMNGfx *gfx);
int smn_kms_present(SMNGfx *gfx);
int smn_kms_present_rows(SMNGfx *gfx,int top,int count);

/* Pixel-copy primitive: back buffer has its own RAM shadow. */
size_t smn_kms_copy_damage(uint8_t *dst, size_t pitch, uint32_t *shadow,
                           const uint32_t *src, int width, int height);

#endif
