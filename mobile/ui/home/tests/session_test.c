/* Exercise the same screen and animation functions that run on the device,
   substituting an in-memory framebuffer so no /dev/fb0 is required. */
#define main smn_device_main
#include "../main.c"
#undef main

#include <assert.h>

int main(void)
{
    SMNGfx g={0};
    g.fd=-1;g.width=536;g.height=960;
    size_t n=(size_t)g.width*(size_t)g.height;
    g.framebuffer_size=n*sizeof(uint32_t);
    g.canvas=calloc(n,sizeof(uint32_t));
    g.framebuffer=calloc(n,sizeof(uint32_t));
    assert(g.canvas && g.framebuffer);
    g.fix.line_length=(uint32_t)(g.width*4);
    g.var.xres=g.var.xres_virtual=(uint32_t)g.width;
    g.var.yres=g.var.yres_virtual=(uint32_t)g.height;
    g.var.bits_per_pixel=32;
    g.var.red.offset=16;g.var.red.length=8;
    g.var.green.offset=8;g.var.green.length=8;
    g.var.blue.offset=0;g.var.blue.length=8;
    smn_gfx_reset_clip(&g);
    assert(can_copy_rows(&g));
    g.framebuffer_size--;
    assert(!can_copy_rows(&g));
    g.framebuffer_size++;
    if(getenv("TEST_DIRECT"))direct_rows=1;
    else assert(smn_gfx_enable_damage(&g)==0);
    profile_enabled=1;
    SMNSettingsState settings={0};
    SMNCursor cursor={0};
    SMNScreen screen=SCREEN_CONTROL;
    SMNHomeView view=SMN_HOME_SIMPLE;
    SMNUnlockAnimation animation={0};
    assert(render_screen(&g,&cursor,screen,view,&settings)==0);
    cursor.x=422;cursor.y=677; /* Control Center lock button */
    activate(-1,&g,&cursor,&screen,&view,&settings,&animation);
    assert(screen==SCREEN_LOCK && view==SMN_HOME_PERSONAL);
    SMNLockState gesture={0};
    SMNInput input={.width=g.width,.height=g.height,.pointer_x=267,.pointer_y=700};
    input.left_pressed=1;input.left_released=1;
    input.press_x=268;input.press_y=850;input.release_x=268;input.release_y=700;
    assert(smn_lock_update(&gesture,&input)==SMN_LOCK_NO_CHANGE);
    input.release_y=600;
    assert(smn_lock_update(&gesture,&input)==SMN_LOCK_UNLOCK);
    assert(begin_unlock(&g,&cursor,&screen,&view,&settings,&animation)==0);
    assert(screen==SCREEN_HOME && !animation.home);
    uint32_t *expected=malloc(n*sizeof(*expected));
    assert(expected);
    memcpy(expected,g.canvas,n*4U);
    assert(!memcmp(g.framebuffer,expected,n*4U));
    /* The legacy backend performs coherent static changes, not slow
       strip reveals. Confirm the same final image in both directions. */
    for(int i=0;i<2;++i){
        SMNScreen source=screen;
        SMNScreen dst=i==0?SCREEN_CONTROL:SCREEN_HOME;
        screen=dst;
        assert(begin_transition(&g,&cursor,&screen,view,&settings,&animation,0,
                                source,view)==0);
        assert(screen==dst && !animation.home);
        memcpy(expected,g.canvas,n*4U);
        assert(!memcmp(g.framebuffer,expected,n*4U));
    }
    if(direct_rows){
        assert(commit_changed_rows(&g,expected,0,g.height)==0);
        expected[10]=0x00010203;
        assert(commit_changed_rows(&g,expected,0,g.height)==32);
        assert(!memcmp(g.framebuffer,expected,n*4U));
        /* Restore the real Home scene. */
        assert(render_screen(&g,&cursor,SCREEN_HOME,view,&settings)==0);
        memcpy(expected,g.canvas,n*4U);
    }
    /* Dirty cursor rectangles must match the final canvas even when
       the old and new cursor overlap, cross the edge or jump far away. */
    settings.show_cursor=1;
    cursor.x=100;cursor.y=100;
    cursor_present(&g,&cursor);
    const int points[][2]={{105,105},{110,120},{530,955},{2,2},{0,0}};
    for(size_t i=0;i<sizeof(points)/sizeof(points[0]);i++){
        input.pointer_x=points[i][0];input.pointer_y=points[i][1];
        cursor_move(&g,&cursor,&input,&settings);
        assert(memcmp(g.framebuffer,g.canvas,n*sizeof(*expected))==0);
    }
    cursor_restore(&g,&cursor);
    assert(memcmp(g.canvas,expected,n*sizeof(*expected))==0);
    settings.show_cursor=0;
    assert(smn_settings_render(&g,&settings)==0);
    assert(smn_settings_render(&g,&settings)==0);
    smn_settings_release_fonts();
    assert(smn_settings_render(&g,&settings)==0);
    smn_settings_release_fonts();
    free(expected);free(g.canvas);free(g.framebuffer);free(g.damage_shadow);
    smn_home_destroy();
    puts("SMN SESSION: Control Center -> Lock -> Swipe -> Home passed");
    return 0;
}
