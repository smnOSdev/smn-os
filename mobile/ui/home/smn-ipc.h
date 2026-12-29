#ifndef SMN_IPC_H
#define SMN_IPC_H
#include <stdint.h>
#include <stddef.h>

/* Private local protocol, version 2. Pixels are canonical XRGB8888 in a
 * bounded shared memory region. Only Home submits buffers to the display. */
#define SMN_IPC_MAGIC UINT32_C(0x534D4E41)
#define SMN_IPC_VERSION 2U
enum { SMN_APP_FILES=1, SMN_APP_SETTINGS=2 };
enum { SMN_APP_INIT=1, SMN_APP_TAP, SMN_APP_BACK, SMN_APP_SCROLL,
       SMN_APP_REFRESH, SMN_APP_QUIT };
enum { SMN_APP_ERROR=-1, SMN_APP_NONE=0, SMN_APP_FRAME=1, SMN_APP_HOME=2 };

typedef struct {
    uint32_t magic, version, sequence, app, command;
    int32_t width, height, x, y, direction;
    int32_t show_cursor, reduce_transparency, high_contrast;
} SMNAppRequest;
typedef struct {
    uint32_t magic, version, sequence, app;
    int32_t result, show_cursor, reduce_transparency, high_contrast;
} SMNAppReply;
_Static_assert(sizeof(SMNAppRequest)==52, "IPC request layout");
_Static_assert(sizeof(SMNAppReply)==32, "IPC reply layout");

int smn_ipc_send(int fd,const void *packet,size_t size);
int smn_ipc_receive(int fd,void *packet,size_t size,int timeout_ms);
int smn_ipc_size(int width,int height,size_t *bytes);
int smn_ipc_preferences(int cursor,int opaque,int contrast);
#endif
