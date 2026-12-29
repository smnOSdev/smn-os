#ifndef SMN_TASK_VIEW_H
#define SMN_TASK_VIEW_H
#include "smn-app-manager.h"
enum { SMN_TASK_VIEW_HOME=100 };
int smn_task_view_render(SMNGfx *g,const SMNTaskManager *tasks,const SMNSettingsState *s);
int smn_task_view_hit(const SMNTaskManager *tasks,int w,int h,int x,int y);
int smn_task_loading_render(SMNGfx *g,int app,const SMNSettingsState *s);
void smn_task_view_destroy(void);
#endif
