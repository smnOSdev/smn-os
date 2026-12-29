#define _POSIX_C_SOURCE 200809L
#include "smn-files.h"
#include "smn-home.h"
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <math.h>

static void put(int base,const char *name,const void *bytes,size_t size)
{
    int fd=openat(base,name,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);
    assert(fd>=0);
    assert(write(fd,bytes,size)==(ssize_t)size);
    assert(close(fd)==0);
}
static unsigned find(SMNFiles *s,const char *name)
{
    for(unsigned i=0;i<s->count;i++)if(!strcmp(s->entries[i].name,name))return i;
    assert(!"entry not found");
    return 0;
}
static void check_render(SMNFiles *s,int w,int h)
{
    size_t n=(size_t)w*(size_t)h;
    SMNGfx g={.width=w,.height=h,.fd=-1,.canvas=calloc(n,4)};
    assert(g.canvas);
    SMNSettingsState settings={0};
    assert(smn_home_render(&g)==0);
    assert(smn_files_render(&g,s,&settings,time(NULL))==0);
    assert(g.canvas[n/2]!=0);
    settings.reduce_transparency=1;
    assert(smn_files_render(&g,s,&settings,time(NULL))==0);
    free(g.canvas);
}

int main(void)
{
    char temp[]="/tmp/smn-files-test.XXXXXX";
    assert(mkdtemp(temp));
    int base=open(temp,O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    assert(base>=0);
    assert(mkdirat(base,"Documents",0700)==0);
    assert(mkdirat(base,"Music",0700)==0);
    int child=openat(base,"Documents",O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    assert(child>=0);
    const char message[]="SMN OS\r\nReal file preview\nПривет\n";
    put(child,"notes.txt",message,sizeof(message)-1);
    put(base,"boot.log","boot: ready\n",12);
    unsigned char bin[]={1,0,255};
    put(base,"image.bin",bin,sizeof(bin));
    put(base,".hidden","x",1);
    assert(symlinkat("/etc/passwd",base,"outside")==0);
    assert(mkfifoat(base,"pipe",0600)==0);
    char large[SMN_FILES_PREVIEW+256];
    for(size_t i=0;i<sizeof(large);i++)large[i]=i%44==43?'\n':'a';
    put(base,"long.txt",large,sizeof(large));
    for(int i=0;i<9;i++){char name[32];snprintf(name,sizeof(name),"z%02d.txt",i);put(base,name,"hello",5);}
    SMNFiles s={0};
    assert(smn_files_open_root(&s,temp)==0);
    assert(s.depth==1&&s.count==14&&s.storage_known&&s.total>=s.available);
    assert(!strcmp(s.entries[0].name,"Documents")&&s.entries[0].directory);
    assert(!strcmp(s.entries[1].name,"Music")&&s.entries[1].directory);
    assert(smn_files_refresh(&s)==0 && s.count==14);
    for(unsigned i=0;i<s.count;i++)assert(strcmp(s.entries[i].name,"outside")&&strcmp(s.entries[i].name,"pipe")&&strcmp(s.entries[i].name,".hidden"));
    check_render(&s,240,320);check_render(&s,360,640);check_render(&s,536,960);check_render(&s,720,1280);
    assert(smn_files_page(&s,536,960,1)==SMN_FILES_REDRAW && s.page==1);
    assert(smn_files_page(&s,536,960,-1)==SMN_FILES_REDRAW && s.page==0);
    /* Touch the first visible folder at native 536x960. */
    assert(smn_files_tap(&s,536,960,150,410)==SMN_FILES_REDRAW);
    assert(s.depth==2 && s.count==1);
    assert(smn_files_select(&s,0)==SMN_FILES_REDRAW);
    assert(s.preview==SMN_FILES_TEXT && !strcmp(s.text,"SMN OS\nReal file preview\nПривет\n"));
    check_render(&s,536,960);
    assert(smn_files_back(&s)==SMN_FILES_REDRAW && !s.preview && s.depth==2);
    assert(smn_files_back(&s)==SMN_FILES_REDRAW && s.depth==1 && s.count==14);
    assert(smn_files_select(&s,find(&s,"image.bin"))==SMN_FILES_REDRAW&&s.preview==SMN_FILES_BINARY);
    assert(smn_files_back(&s)==SMN_FILES_REDRAW);
    assert(smn_files_select(&s,find(&s,"long.txt"))==SMN_FILES_REDRAW && s.preview==SMN_FILES_TEXT && s.preview_limited);
    check_render(&s,536,960);
    assert(s.line_count>20);
    assert(smn_files_page(&s,536,960,1)==SMN_FILES_REDRAW&&s.text_page==1);
    assert(smn_files_back(&s)==SMN_FILES_REDRAW);
    unsigned changed=find(&s,"boot.log");
    assert(unlinkat(base,"boot.log",0)==0);
    assert(symlinkat("/etc/passwd",base,"boot.log")==0);
    assert(smn_files_select(&s,changed)==SMN_FILES_REDRAW&&!s.preview&&s.notice[0]);
    assert(smn_files_refresh(&s)==0&&s.count==13);
    assert(smn_files_back(&s)==SMN_FILES_HOME);
    smn_files_close(&s);assert(!s.depth && !s.entries);
    assert(smn_files_open_root(&s,"/this-path-should-not-exist")==-1);
    check_render(&s,536,960);
    smn_files_close(&s);smn_files_release_fonts();smn_home_destroy();
    assert(unlinkat(child,"notes.txt",0)==0);close(child);
    const char *remove[]={"boot.log","image.bin",".hidden","outside","pipe","long.txt"};
    for(unsigned i=0;i<sizeof(remove)/sizeof(remove[0]);i++)assert(unlinkat(base,remove[i],0)==0);
    for(int i=0;i<9;i++){char name[32];snprintf(name,sizeof(name),"z%02d.txt",i);assert(unlinkat(base,name,0)==0);}
    assert(unlinkat(base,"Documents",AT_REMOVEDIR)==0&&unlinkat(base,"Music",AT_REMOVEDIR)==0);
    close(base);assert(rmdir(temp)==0);
    puts("SMN FILES: real directory traversal, storage, text/binary preview, pagination, refresh, symlink rejection and four sizes passed");
}
