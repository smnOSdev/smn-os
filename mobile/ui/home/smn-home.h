#ifndef SMN_HOME_H
#define SMN_HOME_H

#include "smn-gfx.h"
#include "smn-settings.h"
#include <time.h>

typedef enum {
    SMN_HOME_PERSONAL = 0,
    SMN_HOME_SIMPLE,
    SMN_HOME_EVERYDAY,
    SMN_HOME_MEDIA
} SMNHomeView;

enum {
    SMN_HOME_PAGE_PERSONAL = 100,
    SMN_HOME_PAGE_SIMPLE,
    SMN_HOME_OPEN_EVERYDAY,
    SMN_HOME_OPEN_MEDIA,
    SMN_HOME_CLOSE_FOLDER,
    SMN_HOME_OPEN_CONTROL
};

int smn_home_render(SMNGfx *gfx);
int smn_home_render_view(SMNGfx *gfx, SMNHomeView view,
                         int reduce_transparency, int high_contrast);
int smn_home_hit_test(int width, int height, int x, int y);
int smn_home_hit_test_view(int width, int height, int x, int y,
                           SMNHomeView view);
/* Refresh only the status bar. 1 means a full redraw is needed (new day);
 * 0 means status rows were refreshed, -1 means invalid arguments. */
int smn_home_refresh_status(SMNGfx *gfx, time_t now);
int smn_home_status_height(const SMNGfx *gfx);
/* Control Center shares Home's layout and graphics resources. */
enum {
    SMN_CONTROL_NONE = 0,
    SMN_CONTROL_CHANGED,
    SMN_CONTROL_CLOSE,
    SMN_CONTROL_SETTINGS,
    SMN_CONTROL_LOCK
};
int smn_home_render_control(SMNGfx *gfx, SMNHomeView view,
                            const SMNSettingsState *settings, time_t now);
int smn_control_handle_tap(SMNSettingsState *settings, int width, int height,
                           int x, int y);
int smn_home_render_lock(SMNGfx *gfx, const SMNSettingsState *settings,
                         time_t now, int progress);
/* Gesture feedback touches only the lower portion of the canvas. */
int smn_home_lock_gesture_top(const SMNGfx *gfx);
int smn_home_refresh_lock_gesture(SMNGfx *gfx,
                                 const SMNSettingsState *settings, int progress);
int smn_home_prepare_app(SMNGfx *gfx);
const uint32_t *smn_home_wallpaper(const SMNGfx *gfx);
void smn_home_draw_status(SMNGfx *gfx,time_t now);
void smn_home_draw_surface(SMNGfx *gfx,int x,int y,int w,int h,int radius,
                          int opaque,int contrast,int active);
void smn_home_destroy(void);

#endif
