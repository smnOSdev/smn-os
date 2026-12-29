#ifndef SMN_LOCK_H
#define SMN_LOCK_H

#include "smn-input.h"
#include <stdint.h>

typedef struct {
    int tracking;
    int start_x;
    int start_y;
    int progress;
} SMNLockState;

enum {
    SMN_LOCK_NO_CHANGE = 0,
    SMN_LOCK_REDRAW,
    SMN_LOCK_UNLOCK
};

/* This is a shell interaction lock. No identity authentication is performed. */
void smn_lock_reset(SMNLockState *state);
int smn_lock_update(SMNLockState *state, const SMNInput *input);

/* Composite a slide using cached frames. The shift is measured from the
 * top of the lock screen; at height the destination is exactly Home. */
int smn_lock_slide(uint32_t *out, const uint32_t *locked,
                   const uint32_t *home, int width, int height, int shift);

#endif
