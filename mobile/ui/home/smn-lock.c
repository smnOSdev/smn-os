#include "smn-lock.h"

#include <stdint.h>
#include <string.h>

void smn_lock_reset(SMNLockState *state)
{
    if (state)
        *state = (SMNLockState){0};
}

static int progress_at(const SMNLockState *state, const SMNInput *input,
                       int x, int y)
{
    int64_t dx = (int64_t)x - state->start_x;
    int64_t dy = (int64_t)state->start_y - y;
    if (dx < 0) dx = -dx;
    if (dy <= 0 || dx > input->width / 3) return 0;
    int64_t percent = dy * 600 / input->height;
    if (percent >= 100) return 100;
    return (int)(percent / 5 * 5);
}

int smn_lock_update(SMNLockState *state, const SMNInput *input)
{
    if (!state || !input || input->width <= 0 || input->height <= 0)
        return SMN_LOCK_NO_CHANGE;

    int old = state->progress;
    if (input->pointer_cancelled) {
        smn_lock_reset(state);
        return old ? SMN_LOCK_REDRAW : SMN_LOCK_NO_CHANGE;
    }

    if (input->enter_pressed) {
        smn_lock_reset(state);
        return SMN_LOCK_UNLOCK;
    }

    if (input->lock_pressed || input->escape_pressed) {
        smn_lock_reset(state);
        return old ? SMN_LOCK_REDRAW : SMN_LOCK_NO_CHANGE;
    }

    if (input->left_pressed) {
        state->tracking = input->press_y >= input->height * 7 / 10;
        state->start_x = input->press_x;
        state->start_y = input->press_y;
        state->progress = 0;
    }

    if (state->tracking && input->left_released && !input->left_down) {
        int complete = progress_at(state, input,
                                   input->release_x, input->release_y) >= 100;
        smn_lock_reset(state);
        return complete ? SMN_LOCK_UNLOCK :
               old ? SMN_LOCK_REDRAW : SMN_LOCK_NO_CHANGE;
    }

    if (state->tracking && input->left_down)
        state->progress = progress_at(state, input,
                                      input->pointer_x, input->pointer_y);
    else
        smn_lock_reset(state);

    return state->progress != old ? SMN_LOCK_REDRAW : SMN_LOCK_NO_CHANGE;
}

int smn_lock_slide(uint32_t *out,const uint32_t *locked,const uint32_t *home,
                   int width,int height,int shift)
{
    if(!out || !locked || !home || width<=0 || height<=0 ||
       shift<0 || shift>height ||
       (size_t)width>SIZE_MAX/(size_t)height/sizeof(*out))
        return -1;
    size_t row=(size_t)width;
    size_t cut=(size_t)(height-shift)*row;
    if(cut)memmove(out,locked+(size_t)shift*row,cut*sizeof(*out));
    if(shift)memcpy(out+cut,home+cut,(size_t)shift*row*sizeof(*out));
    return 0;
}
