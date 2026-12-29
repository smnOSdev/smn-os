#ifndef SMN_FILES_H
#define SMN_FILES_H
#include "smn-gfx.h"
#include "smn-settings.h"
#include <stdint.h>
#include <time.h>
#include <sys/types.h>

#define SMN_FILES_DEPTH 16
#define SMN_FILES_CAP 1024
#define SMN_FILES_PREVIEW 8192

typedef struct {
    char name[256];
    uint64_t size;
    ino_t inode;
    dev_t device;
    int directory;
} SMNFileEntry;

typedef struct {
    int depth, fd[SMN_FILES_DEPTH];
    char folder[SMN_FILES_DEPTH][256];
    dev_t device;
    SMNFileEntry *entries;
    unsigned count, page;
    int limited, error, storage_known;
    uint64_t total, available, used;
    int preview, preview_limited;
    unsigned text_page, line_count;
    char selected[256];
    uint64_t selected_size;
    char text[SMN_FILES_PREVIEW+5];
    uint16_t line_start[SMN_FILES_PREVIEW+1];
    uint16_t line_end[SMN_FILES_PREVIEW+1];
    char notice[128];
} SMNFiles;

enum { SMN_FILES_NONE, SMN_FILES_REDRAW, SMN_FILES_HOME };
enum { SMN_FILES_LIST, SMN_FILES_TEXT, SMN_FILES_BINARY, SMN_FILES_ERROR };

void smn_files_close(SMNFiles *state);
void smn_files_release_fonts(void);
int smn_files_open_storage(SMNFiles *state);
/* Explicit root for local tests/preview only. The device app opens /mnt/data. */
int smn_files_open_root(SMNFiles *state,const char *path);
int smn_files_refresh(SMNFiles *state);
int smn_files_select(SMNFiles *state,unsigned index);
int smn_files_back(SMNFiles *state);
int smn_files_page(SMNFiles *state,int width,int height,int direction);
int smn_files_tap(SMNFiles *state,int width,int height,int x,int y);
int smn_files_render(SMNGfx *g,SMNFiles *state,const SMNSettingsState *settings,time_t now);
#endif
