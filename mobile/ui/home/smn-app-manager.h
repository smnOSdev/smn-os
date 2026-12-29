#ifndef SMN_APP_MANAGER_H
#define SMN_APP_MANAGER_H
#include "smn-ipc.h"
#include "smn-settings.h"
#include <sys/types.h>

enum { SMN_APP_IDLE=3, SMN_APP_STOPPED=4 };
#define SMN_TASK_CAPACITY 2
typedef struct {
    pid_t pid;
    int socket, app, width, height, frame_valid;
    uint32_t sequence;
    const uint32_t *pixels;
    uint32_t *snapshot;
    size_t bytes;
    int pending, stopping, killed, dirty;
    int64_t deadline;
    SMNAppRequest sent;
    SMNSettingsState frame_preferences;
    uint64_t last_used;
} SMNAppManager;

typedef struct {
    SMNAppManager slots[SMN_TASK_CAPACITY];
    uint64_t use_counter;
} SMNTaskManager;

const char *smn_app_name(int app);
/* Launch and send INIT without waiting for a reply. */
int smn_app_start(SMNAppManager *m,int app,int width,int height,const SMNSettingsState *settings);
/* 1 = queued to socket, 0 = busy, -1 = failure. Never waits for worker. */
int smn_app_request(SMNAppManager *m,int command,int x,int y,int direction,
                    const SMNSettingsState *settings);
/* Nonblocking poll/read/reap. A FRAME makes a stable private snapshot.
 * Returns reply result, IDLE (no event), STOPPED or ERROR. */
int smn_app_pump(SMNAppManager *m,SMNSettingsState *settings);
int smn_app_copy(const SMNAppManager *m,int app,SMNGfx *g);
int smn_app_alive(const SMNAppManager *m);
void smn_app_stop(SMNAppManager *m);
SMNAppManager *smn_task_get(SMNTaskManager *t,int app);
const SMNAppManager *smn_task_peek(const SMNTaskManager *t,int app);
int smn_task_open(SMNTaskManager *t,int app,int width,int height,const SMNSettingsState *settings);
int smn_tasks_fds(const SMNTaskManager *t,int fds[SMN_TASK_CAPACITY]);
int smn_tasks_timeout(const SMNTaskManager *t,int timeout);
void smn_tasks_shutdown(SMNTaskManager *t);
#endif
