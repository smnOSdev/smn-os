#include "smn-lock.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static SMNInput input(void)
{
    return (SMNInput){.width=536,.height=960,.pointer_x=268,.pointer_y=880};
}

int main(void)
{
    SMNLockState state={0};
    SMNInput in=input();
    in.home_pressed=1;
    assert(smn_lock_update(&state,&in)==SMN_LOCK_NO_CHANGE);
    in=input();in.escape_pressed=1;
    assert(smn_lock_update(&state,&in)==SMN_LOCK_NO_CHANGE);
    in=input();in.left_pressed=1;in.left_down=1;
    in.press_x=268;in.press_y=880;
    assert(smn_lock_update(&state,&in)==SMN_LOCK_NO_CHANGE && state.tracking);
    in=input();in.left_released=1;in.release_x=268;in.release_y=880;
    assert(smn_lock_update(&state,&in)==SMN_LOCK_NO_CHANGE && !state.tracking);
    /* Complete gesture in a single input batch. */
    in=input();in.left_pressed=1;in.left_released=1;
    in.press_x=268;in.press_y=880;in.release_x=275;in.release_y=650;
    assert(smn_lock_update(&state,&in)==SMN_LOCK_UNLOCK);
    assert(!state.tracking && !state.progress);
    in.release_x=40;
    assert(smn_lock_update(&state,&in)==SMN_LOCK_NO_CHANGE);
    in.release_x=268;in.press_y=300;in.release_y=100;
    assert(smn_lock_update(&state,&in)==SMN_LOCK_NO_CHANGE);
    /* Drag feedback, then release. */
    in=input();in.left_pressed=1;in.left_down=1;in.press_y=880;in.press_x=268;
    assert(smn_lock_update(&state,&in)==SMN_LOCK_NO_CHANGE);
    in=input();in.left_down=1;in.pointer_y=800;
    assert(smn_lock_update(&state,&in)==SMN_LOCK_REDRAW && state.progress==50);
    in.pointer_y=600;
    assert(smn_lock_update(&state,&in)==SMN_LOCK_REDRAW && state.progress==100);
    in=input();in.left_released=1;in.release_x=268;in.release_y=600;
    assert(smn_lock_update(&state,&in)==SMN_LOCK_UNLOCK);
    /* Existing held input after locking cannot unlock. */
    in=input();in.left_down=1;in.pointer_y=500;
    assert(smn_lock_update(&state,&in)==SMN_LOCK_NO_CHANGE);
    in.left_down=0;in.left_released=1;in.release_y=400;in.release_x=268;
    assert(smn_lock_update(&state,&in)==SMN_LOCK_NO_CHANGE);
    in=input();in.left_pressed=1;in.left_down=1;in.press_y=880;in.press_x=268;
    (void)smn_lock_update(&state,&in);
    in=input();in.left_down=1;in.pointer_y=700;
    assert(smn_lock_update(&state,&in)==SMN_LOCK_REDRAW);
    in.pointer_cancelled=1;
    assert(smn_lock_update(&state,&in)==SMN_LOCK_REDRAW && !state.tracking);
    in=input();in.enter_pressed=1;
    assert(smn_lock_update(&state,&in)==SMN_LOCK_UNLOCK);
    uint32_t a[6]={1,2,3,4,5,6},b[6]={7,8,9,10,11,12},out[6]={0};
    assert(smn_lock_slide(out,a,b,2,3,0)==0 && !memcmp(out,a,sizeof(a)));
    assert(smn_lock_slide(out,a,b,2,3,1)==0);
    assert(out[0]==3 && out[1]==4 && out[2]==5 && out[3]==6 &&
           out[4]==11 && out[5]==12);
    assert(smn_lock_slide(out,a,b,2,3,3)==0 && !memcmp(out,b,sizeof(b)));
    assert(smn_lock_slide(out,a,b,2,3,4)==-1);
    puts("SMN LOCK: gesture, cancellation, keyboard and slide tests passed");
    return 0;
}
