#ifndef SMN_SETTINGS_H
#define SMN_SETTINGS_H

#include "smn-gfx.h"

typedef enum {
    SMN_SETTINGS_MAIN = 0,
    SMN_SETTINGS_DISPLAY,
    SMN_SETTINGS_APPEARANCE,
    SMN_SETTINGS_INPUT,
    SMN_SETTINGS_ABOUT
} SMNSettingsPage;

typedef struct {
    SMNSettingsPage page;
    int show_cursor;
    int reduce_transparency;
    int high_contrast;
} SMNSettingsState;

enum {
    SMN_SETTINGS_NO_CHANGE = 0,
    SMN_SETTINGS_REDRAW = 1,
    SMN_SETTINGS_HOME = 2
};

int smn_settings_load(SMNSettingsState *state);
int smn_settings_save(const SMNSettingsState *state);

void smn_settings_init(SMNSettingsState *state);

void smn_settings_release_fonts(void);

int smn_settings_render(
    SMNGfx *gfx,
    const SMNSettingsState *state
);

int smn_settings_handle_tap(
    SMNSettingsState *state,
    int width,
    int height,
    int x,
    int y
);

#endif
