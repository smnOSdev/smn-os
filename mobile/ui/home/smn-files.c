#define _POSIX_C_SOURCE 200809L
#include "smn-files.h"
#include "smn-home.h"
#include "smn-font.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

static SMNFont regular,bold;
static uint32_t *chrome_cache[2];
static int chrome_w,chrome_h,chrome_opaque,chrome_contrast;
static void clear_chrome(void)
{
    for(int i=0;i<2;i++){free(chrome_cache[i]);chrome_cache[i]=NULL;}
}

static uint64_t block_bytes(uint64_t blocks,uint64_t size)
{
    return size && blocks>UINT64_MAX/size?UINT64_MAX:blocks*size;
}

void smn_files_close(SMNFiles *s)
{
    if(!s)return;
    for(int i=0;i<s->depth;i++)close(s->fd[i]);
    free(s->entries);
    memset(s,0,sizeof(*s));
}

void smn_files_release_fonts(void)
{
    smn_font_destroy(&regular);smn_font_destroy(&bold);clear_chrome();
}

static int compare(const void *a,const void *b)
{
    const SMNFileEntry *x=a,*y=b;
    if(x->directory!=y->directory)return y->directory-x->directory;
    int order=strcasecmp(x->name,y->name);
    return order?order:strcmp(x->name,y->name);
}

static void storage_stats(SMNFiles *s)
{
    struct statvfs v;
    s->storage_known=0;
    if(s->depth && fstatvfs(s->fd[0],&v)==0){
        uint64_t unit=v.f_frsize?v.f_frsize:v.f_bsize;
        s->total=block_bytes(v.f_blocks,unit);
        s->available=block_bytes(v.f_bavail,unit);
        uint64_t free_bytes=block_bytes(v.f_bfree,unit);
        s->used=s->total>=free_bytes?s->total-free_bytes:0;
        s->storage_known=s->total>0;
    }
}

int smn_files_refresh(SMNFiles *s)
{
    if(!s || !s->depth)return -1;
    s->error=s->limited=0;s->notice[0]=0;s->count=0;
    storage_stats(s);
    if(!s->entries)s->entries=calloc(SMN_FILES_CAP,sizeof(*s->entries));
    if(!s->entries){s->error=1;return -1;}
    /* An independent directory description, so repeated refresh starts at 0. */
    int fd=openat(s->fd[s->depth-1],".",O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(fd<0){s->error=1;return -1;}
    DIR *dir=fdopendir(fd);
    if(!dir){close(fd);s->error=1;return -1;}
    for(;;){
        errno=0;
        struct dirent *de=readdir(dir);
        if(!de){if(errno)s->error=1;break;}
        if(de->d_name[0]=='.')continue;
        size_t len=strlen(de->d_name);
        if(len>=sizeof(s->entries[0].name))continue;
        struct stat st;
        if(fstatat(fd,de->d_name,&st,AT_SYMLINK_NOFOLLOW)<0)continue;
        /* No symlinks, devices, pipes, sockets or nested mount devices. */
        if(st.st_dev!=s->device || (!S_ISDIR(st.st_mode)&&!S_ISREG(st.st_mode)))continue;
        if(s->count==SMN_FILES_CAP){s->limited=1;break;}
        SMNFileEntry *e=&s->entries[s->count++];
        memcpy(e->name,de->d_name,len+1);
        e->directory=S_ISDIR(st.st_mode);e->size=st.st_size>=0?(uint64_t)st.st_size:0;
        e->device=st.st_dev;e->inode=st.st_ino;
    }
    closedir(dir);
    qsort(s->entries,s->count,sizeof(*s->entries),compare);
    return s->error?-1:0;
}

int smn_files_open_root(SMNFiles *s,const char *path)
{
    if(!s || !path)return -1;
    smn_files_close(s);
    int fd=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    struct stat st;
    if(fd<0)return -1;
    if(fstat(fd,&st)<0){close(fd);return -1;}
    s->fd[0]=fd;s->depth=1;s->device=st.st_dev;
    strcpy(s->folder[0],"Internal storage");
    return smn_files_refresh(s);
}

int smn_files_open_storage(SMNFiles *s)
{
    if(!s)return -1;
    smn_files_close(s);
    FILE *f=fopen("/proc/mounts","r");
    if(!f)return -1;
    char line[2048],path[256];int mounted=0;
    while(fgets(line,sizeof(line),f))
        if(sscanf(line,"%*s %255s",path)==1 && !strcmp(path,"/mnt/data")){
            mounted=1;break;
        }
    fclose(f);
    return mounted?smn_files_open_root(s,"/mnt/data"):-1;
}

static void set_notice(SMNFiles *s,const char *message)
{
    snprintf(s->notice,sizeof(s->notice),"%s",message);
}

/* Return one valid UTF-8 sequence length, or zero. Intentionally reject
 * control characters and malformed tails; file names never become paths
 * via their display strings. */
static unsigned utf8_len(const unsigned char *p,size_t available)
{
    if(!available)return 0;
    unsigned c=p[0],n=0;
    if(c<128)return c>=32&&c!=127?1:0;
    if(c>=0xC2&&c<=0xDF)n=2;
    else if(c>=0xE0&&c<=0xEF)n=3;
    else if(c>=0xF0&&c<=0xF4)n=4;
    else return 0;
    if(available<n)return 0;
    for(unsigned i=1;i<n;i++)if((p[i]&0xC0)!=0x80)return 0;
    if(n==3&&((c==0xE0&&p[1]<0xA0)||(c==0xED&&p[1]>=0xA0)))return 0;
    if(n==4&&((c==0xF0&&p[1]<0x90)||(c==0xF4&&p[1]>=0x90)))return 0;
    return n;
}

static void clean_name(char *out,size_t capacity,const char *in)
{
    size_t len=strlen(in),a=0,b=0;
    memset(out,0,capacity);
    while(a<len && b+5<capacity){
        unsigned k=utf8_len((const unsigned char *)in+a,len-a);
        if(k){memcpy(out+b,in+a,k);a+=k;b+=k;}
        else{out[b++]='?';a++;}
    }
}

int smn_files_select(SMNFiles *s,unsigned index)
{
    if(!s || !s->depth || index>=s->count || s->preview)return SMN_FILES_NONE;
    SMNFileEntry e=s->entries[index];
    s->notice[0]=0;
    int flags=O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK|(e.directory?O_DIRECTORY:0);
    int fd=openat(s->fd[s->depth-1],e.name,flags);
    struct stat st;
    if(fd<0 || fstat(fd,&st)<0 || st.st_dev!=s->device || st.st_ino!=e.inode ||
       (e.directory?!S_ISDIR(st.st_mode):!S_ISREG(st.st_mode))){
        if(fd>=0)close(fd);
        set_notice(s,"Item changed or is unavailable. Refresh and try again.");
        return SMN_FILES_REDRAW;
    }
    if(e.directory){
        if(s->depth>=SMN_FILES_DEPTH){close(fd);set_notice(s,"Folder depth limit reached.");return SMN_FILES_REDRAW;}
        memcpy(s->folder[s->depth],e.name,sizeof(e.name));
        s->fd[s->depth++]=fd;s->page=0;
        (void)smn_files_refresh(s);
        return SMN_FILES_REDRAW;
    }
    clean_name(s->selected,sizeof(s->selected),e.name);
    s->selected_size=st.st_size>=0?(uint64_t)st.st_size:0;
    s->text_page=s->line_count=0;s->preview_limited=0;
    memset(s->text,0,sizeof(s->text));
    unsigned char raw[SMN_FILES_PREVIEW+1];size_t n=0;
    while(n<sizeof(raw)){
        ssize_t got=read(fd,raw+n,sizeof(raw)-n);
        if(got<0 && errno==EINTR)continue;
        if(got<0){close(fd);s->preview=SMN_FILES_ERROR;return SMN_FILES_REDRAW;}
        if(!got)break;
        n+=(size_t)got;
    }
    close(fd);
    s->preview_limited=n>SMN_FILES_PREVIEW || s->selected_size>SMN_FILES_PREVIEW;
    if(n>SMN_FILES_PREVIEW)n=SMN_FILES_PREVIEW;
    for(size_t i=0;i<n;i++)
        if((raw[i]<32&&raw[i]!='\n'&&raw[i]!='\r'&&raw[i]!='\t')||raw[i]==127){
            s->preview=SMN_FILES_BINARY;return SMN_FILES_REDRAW;
        }
    size_t a=0,b=0;
    while(a<n && b<SMN_FILES_PREVIEW){
        unsigned char c=raw[a];
        if(c=='\r'){a++;if(a<n&&raw[a]=='\n')continue;s->text[b++]='\n';}
        else if(c=='\n'||c=='\t'){s->text[b++]=c=='\t'?' ': '\n';a++;}
        else{
            unsigned k=utf8_len(raw+a,n-a);
            if(k && b+k<=SMN_FILES_PREVIEW){memcpy(s->text+b,raw+a,k);b+=k;a+=k;}
            else if(!k){s->text[b++]='?';a++;}
            else break;
        }
    }
    s->preview=SMN_FILES_TEXT;
    return SMN_FILES_REDRAW;
}

int smn_files_back(SMNFiles *s)
{
    if(!s)return SMN_FILES_NONE;
    if(s->preview){s->preview=SMN_FILES_LIST;s->notice[0]=0;return SMN_FILES_REDRAW;}
    if(s->depth<=1)return SMN_FILES_HOME;
    close(s->fd[--s->depth]);s->page=0;
    (void)smn_files_refresh(s);
    return SMN_FILES_REDRAW;
}

typedef struct { int x,y,w,h; } Box;
typedef struct { float s;int ox,h; } Layout;
static int u(Layout l,float x){return (int)lroundf(x*l.s);}
static Layout layout(int w,int h)
{
    Layout l={fminf((float)w/484.0f,(float)h/874.0f),0,h};
    l.ox=(w-u(l,484))/2;return l;
}
static Box box(Layout l,float x,float y,float w,float h)
{return (Box){l.ox+u(l,x),u(l,y),u(l,w),u(l,h)};}
static int contains(Box b,int x,int y)
{return x>=b.x&&x<b.x+b.w&&y>=b.y&&y<b.y+b.h;}
static Box list_box(Layout l)
{
    Box b=box(l,27,334,430,0);b.h=l.h-u(l,125)-b.y;return b;
}
static Box text_box(Layout l)
{
    Box b=box(l,27,224,430,0);b.h=l.h-u(l,125)-b.y;return b;
}
static Box prev_box(Layout l){Box b=box(l,27,0,60,48);b.y=l.h-u(l,103);return b;}
static Box next_box(Layout l){Box b=box(l,397,0,60,48);b.y=l.h-u(l,103);return b;}
static Box home_box(Layout l){Box b=box(l,172,0,140,42);b.y=l.h-u(l,44);return b;}
static unsigned rows(Layout l,int preview)
{
    Box b=preview?text_box(l):list_box(l);
    int rh=u(l,preview?28:76),usable=b.h-u(l,preview?32:10);
    return usable>=rh&&rh>0?(unsigned)(usable/rh):1;
}
static unsigned last_page(unsigned count,unsigned per)
{return count?(count-1U)/per:0;}

int smn_files_page(SMNFiles *s,int w,int h,int dir)
{
    if(!s||!dir||w<240||h<320)return SMN_FILES_NONE;
    Layout l=layout(w,h);
    unsigned *p=s->preview?&s->text_page:&s->page;
    unsigned count=s->preview?s->line_count:s->count,limit=last_page(count,rows(l,s->preview));
    unsigned old=*p;
    if(dir>0 && *p<limit)(*p)++;
    if(dir<0 && *p)(*p)--;
    return *p==old?SMN_FILES_NONE:SMN_FILES_REDRAW;
}

int smn_files_tap(SMNFiles *s,int w,int h,int x,int y)
{
    if(!s||w<240||h<320||x<0||x>=w||y<0||y>=h)return SMN_FILES_NONE;
    Layout l=layout(w,h);
    if(contains(home_box(l),x,y))return SMN_FILES_HOME;
    if(contains(box(l,27,64,49,49),x,y))return smn_files_back(s);
    if(!s->preview && contains(box(l,407,64,50,50),x,y)){
        if(s->depth)(void)smn_files_refresh(s);else (void)smn_files_open_storage(s);
        return SMN_FILES_REDRAW;
    }
    if(contains(prev_box(l),x,y))return smn_files_page(s,w,h,-1);
    if(contains(next_box(l),x,y))return smn_files_page(s,w,h,1);
    if(!s->preview && s->depth && contains(list_box(l),x,y)){
        int yy=y-list_box(l).y-u(l,5);
        if(yy>=0){
            unsigned row=(unsigned)(yy/u(l,76)),per=rows(l,0);
            if(row<per)return smn_files_select(s,s->page*per+row);
        }
    }
    return SMN_FILES_NONE;
}

static void fonts(void)
{
    if(!regular.info && smn_font_load(&regular,"/usr/share/smn/Manrope_400Regular.ttf")<0 &&
       smn_font_load(&regular,"fonts/Manrope_400Regular.ttf")<0)
        (void)smn_font_load(&regular,"fonts/DejaVuSans.ttf");
    if(!bold.info && smn_font_load(&bold,"/usr/share/smn/Manrope_700Bold.ttf")<0 &&
       smn_font_load(&bold,"fonts/Manrope_700Bold.ttf")<0)
        (void)smn_font_load(&bold,"fonts/DejaVuSans-Bold.ttf");
}
static SMNFont *face(int weight){return weight&&bold.info?&bold:&regular;}
static void text(SMNGfx *g,Layout l,const char *str,int x,int y,int px,uint32_t col,int weight)
{(void)smn_font_draw(g,face(weight),str,x,y,u(l,px),col,255);}
static void fit(SMNGfx *g,Layout l,const char *str,int x,int y,int px,int max,uint32_t col,int weight)
{
    char b[300]={0};clean_name(b,sizeof(b),str);
    SMNFont *f=face(weight);int sz=u(l,px);
    if(smn_font_width(f,b,sz)>max){
        size_t end=strlen(b);
        while(end){
            do{end--;}while(end && ((unsigned char)b[end]&0xC0)==0x80);
            b[end]=0;
            if(smn_font_width(f,b,sz)+smn_font_width(f,"...",sz)<=max)break;
        }
        memcpy(b+end,"...",4);
    }
    text(g,l,b,x,y,px,col,weight);
}
static void centered(SMNGfx *g,Layout l,const char *str,int cx,int y,int px,uint32_t col)
{text(g,l,str,cx-smn_font_width(face(0),str,u(l,px))/2,y,px,col,0);}
static void surface(SMNGfx *g,Layout l,Box b,int radius,const SMNSettingsState *s,int active)
{
    smn_home_draw_surface(g,b.x,b.y,b.w,b.h,u(l,radius),s->reduce_transparency,s->high_contrast,active);
}
static void chevron(SMNGfx *g,Layout l,int x,int y,int right,uint32_t color)
{
    int d=u(l,7),sgn=right?1:-1;
    for(int i=0;i<u(l,2);i++){
        smn_gfx_line(g,x-sgn*d/2+i,y-d,x+sgn*d/2+i,y,color,255);
        smn_gfx_line(g,x+sgn*d/2+i,y,x-sgn*d/2+i,y+d,color,255);
    }
}
static void refresh_icon(SMNGfx *g,Layout l,Box b)
{
    float cx=(float)(b.x+b.w/2),cy=(float)(b.y+b.h/2),r=(float)u(l,12);
    for(int k=0;k<24;k++){
        float a=.48f+(float)k*5.05f/24.0f,z=.48f+(float)(k+1)*5.05f/24.0f;
        smn_gfx_line(g,(int)lroundf(cx+r*cosf(a)),(int)lroundf(cy+r*sinf(a)),
                     (int)lroundf(cx+r*cosf(z)),(int)lroundf(cy+r*sinf(z)),0xDDE8F9,255);
    }
    int x=(int)lroundf(cx+r*cosf(5.53f)),y=(int)lroundf(cy+r*sinf(5.53f));
    smn_gfx_line(g,x,y,x-u(l,7),y,0xDDE8F9,255);
    smn_gfx_line(g,x,y,x,y-u(l,7),0xDDE8F9,255);
}
static void size_label(char *out,size_t limit,uint64_t n)
{
    static const char *units[]={"B","KB","MB","GB","TB","PB"};
    double amount=(double)n;unsigned unit=0;
    while(amount>=1024&&unit<5){unit++;amount/=1024;}
    if(unit)snprintf(out,limit,"%.1f %s",amount,units[unit]);
    else snprintf(out,limit,"%llu B",(unsigned long long)n);
}
static void glyph(SMNGfx *g,Layout l,int x,int y,int dir)
{
    int n=u(l,48);
    smn_gfx_rounded_rect(g,x,y,n,n,u(l,14),dir?0x473B2B:0x263B59,240);
    if(dir){
        smn_gfx_rounded_rect(g,x+u(l,9),y+u(l,12),u(l,29),u(l,25),u(l,4),0xDAA650,255);
        smn_gfx_rounded_rect(g,x+u(l,9),y+u(l,9),u(l,16),u(l,8),u(l,3),0xF2CB79,255);
        smn_gfx_rounded_rect(g,x+u(l,8),y+u(l,17),u(l,32),u(l,21),u(l,4),0xF2C269,255);
    }else{
        smn_gfx_rounded_rect(g,x+u(l,13),y+u(l,8),u(l,23),u(l,32),u(l,4),0xB9D1F2,255);
        for(int i=0;i<3;i++)
            smn_gfx_rounded_rect(g,x+u(l,18),y+u(l,16+6*i),u(l,13),u(l,2),u(l,1),0x5D7CA8,255);
    }
}

static uint32_t dim(uint32_t c,unsigned alpha)
{
    unsigned r=(((c>>16)&255U)*(255U-alpha)+5U*alpha+127U)/255U;
    unsigned g=(((c>>8)&255U)*(255U-alpha)+10U*alpha+127U)/255U;
    unsigned b=((c&255U)*(255U-alpha)+21U*alpha+127U)/255U;
    return (r<<16)|(g<<8)|b;
}
/* Cache only visual scaffolding, never file content. Navigation copies
 * this prepared native-resolution scene and draws data/text on top. */
static void chrome(SMNGfx *g,Layout l,int preview,const SMNSettingsState *s)
{
    if(chrome_w!=g->width||chrome_h!=g->height||
       chrome_opaque!=s->reduce_transparency||chrome_contrast!=s->high_contrast){
        clear_chrome();chrome_w=g->width;chrome_h=g->height;
        chrome_opaque=s->reduce_transparency;chrome_contrast=s->high_contrast;
    }
    size_t n=(size_t)g->width*(size_t)g->height;
    if(chrome_cache[preview]){
        memcpy(g->canvas,chrome_cache[preview],n*4U);return;
    }
    const uint32_t *wall=smn_home_wallpaper(g);
    if(wall)for(size_t i=0;i<n;i++)g->canvas[i]=dim(wall[i],s->reduce_transparency?125U:96U);
    else smn_gfx_clear(g,0x0B1424);
    Box back=box(l,27,64,49,49);
    surface(g,l,back,25,s,0);
    chevron(g,l,back.x+back.w/2,back.y+back.h/2,0,0xDDE9FC);
    if(!preview){
        Box refresh=box(l,407,64,50,50);
        surface(g,l,refresh,25,s,0);refresh_icon(g,l,refresh);
        surface(g,l,box(l,27,137,430,130),26,s,0);
        surface(g,l,list_box(l),26,s,0);
    }else surface(g,l,text_box(l),26,s,0);
    surface(g,l,prev_box(l),24,s,0);surface(g,l,next_box(l),24,s,0);
    smn_gfx_rounded_rect(g,g->width/2-u(l,34),l.h-u(l,29),u(l,68),u(l,4),u(l,2),0xFFFFFF,240);
    if(n<=2097152U){
        chrome_cache[preview]=malloc(n*4U);
        if(chrome_cache[preview])memcpy(chrome_cache[preview],g->canvas,n*4U);
    }
}

static void wrap(SMNFiles *s,Layout l,int max)
{
    size_t n=strlen(s->text),start=0,pos=0;
    int width=0,sz=u(l,20);
    s->line_count=0;
    while(pos<n){
        if(s->text[pos]=='\n'){
            s->line_start[s->line_count]=(uint16_t)start;
            s->line_end[s->line_count++]=(uint16_t)pos;
            start=++pos;width=0;continue;
        }
        unsigned k=utf8_len((const unsigned char*)s->text+pos,n-pos);
        if(!k)k=1;
        char c[8]={0};memcpy(c,s->text+pos,k);
        int next=smn_font_width(face(0),c,sz);
        if(width+next>max && pos>start){
            s->line_start[s->line_count]=(uint16_t)start;
            s->line_end[s->line_count++]=(uint16_t)pos;
            start=pos;width=0;
        }
        width+=next;pos+=k;
    }
    if(pos>start||!s->line_count){
        s->line_start[s->line_count]=(uint16_t)start;
        s->line_end[s->line_count++]=(uint16_t)pos;
    }
}

int smn_files_render(SMNGfx *g,SMNFiles *s,const SMNSettingsState *settings,time_t now)
{
    if(!g||!g->canvas||!s||!settings||g->width<240||g->height<320||g->width>4096||g->height>4096)return -1;
    fonts();if(!regular.info)return -1;
    Layout l=layout(g->width,g->height);
    smn_gfx_reset_clip(g);
    chrome(g,l,s->preview!=0,settings);
    smn_home_draw_status(g,now);
    text(g,l,s->preview?"Preview":"Files",l.ox+u(l,93),u(l,59),43,0xF3F7FF,1);
    if(!s->preview){
        Box disk=box(l,27,137,430,130);
        text(g,l,"Internal storage",disk.x+u(l,21),disk.y+u(l,17),27,0xF3F7FF,1);
        char size[36],free_size[36],usage[90];
        if(s->storage_known){
            size_label(size,sizeof(size),s->total);size_label(free_size,sizeof(free_size),s->available);
            snprintf(usage,sizeof(usage),"%s free of %s",free_size,size);
        }else snprintf(usage,sizeof(usage),"%s",s->depth?"Capacity unavailable":"Data partition not mounted");
        fit(g,l,usage,disk.x+u(l,21),disk.y+u(l,57),22,disk.w-u(l,42),0xBACBE6,0);
        int bx=disk.x+u(l,21),by=disk.y+u(l,99),bw=disk.w-u(l,42);
        if(s->storage_known)
            smn_gfx_rounded_rect(g,bx,by,bw,u(l,7),u(l,4),0x44526B,180);
        if(s->storage_known && s->used){
            int used=(int)lround((double)bw*fmin(1.0,(double)s->used/(double)s->total));
            if(used<1)used=1;
            smn_gfx_rounded_rect(g,bx,by,used,u(l,7),u(l,4),0x88ACEE,255);
        }
        char title[260];clean_name(title,sizeof(title),s->depth>1?s->folder[s->depth-1]:"Browse");
        fit(g,l,title,l.ox+u(l,29),u(l,278),29,u(l,422),0xF0F5FF,1);
        char count[60];
        if(!s->depth)snprintf(count,sizeof(count),"On device");
        else snprintf(count,sizeof(count),"%u%s item%s%s",s->count,s->limited?"+":"",s->count==1?"":"s",s->depth>1?"  /  Internal storage":"");
        text(g,l,count,l.ox+u(l,30),u(l,311),19,0xB1C0DA,0);
        Box list=list_box(l);
        unsigned per=rows(l,0),last=last_page(s->count,per);
        if(s->page>last)s->page=last;
        if(!s->depth||!s->count){
            const char *a=!s->depth?"Storage unavailable":s->error?"Unable to read folder":"This folder is empty";
            const char *b=!s->depth?"Mount /mnt/data, then tap refresh.":s->error?"Tap refresh to try again.":"Files will appear here.";
            glyph(g,l,list.x+list.w/2-u(l,24),list.y+u(l,51),1);
            centered(g,l,a,list.x+list.w/2,list.y+u(l,122),25,0xDFE8FA);
            centered(g,l,b,list.x+list.w/2,list.y+u(l,163),18,0xAABBD6);
        }else{
            for(unsigned i=0;i<per;i++){
                unsigned index=s->page*per+i;if(index>=s->count)break;
                SMNFileEntry *e=&s->entries[index];int y=list.y+u(l,5)+(int)i*u(l,76);
                glyph(g,l,list.x+u(l,17),y+u(l,13),e->directory);
                fit(g,l,e->name,list.x+u(l,80),y+u(l,11),26,list.w-u(l,125),0xF0F5FE,0);
                char info[36];
                if(e->directory)strcpy(info,"Folder");else size_label(info,sizeof(info),e->size);
                text(g,l,info,list.x+u(l,80),y+u(l,45),18,0xA5B7D2,0);
                chevron(g,l,list.x+list.w-u(l,23),y+u(l,36),1,0xA7BBD8);
                if(i+1<per&&index+1<s->count)
                    smn_gfx_rect(g,list.x+u(l,80),y+u(l,75),list.w-u(l,104),1,0x8B9BB5,55);
            }
        }
    }else{
        glyph(g,l,l.ox+u(l,30),u(l,138),0);
        fit(g,l,s->selected,l.ox+u(l,93),u(l,135),29,u(l,350),0xF2F6FF,1);
        char size[40];size_label(size,sizeof(size),s->selected_size);
        text(g,l,size,l.ox+u(l,94),u(l,173),20,0xAFBFDA,0);
        Box body=text_box(l);
        if(s->preview==SMN_FILES_TEXT){
            wrap(s,l,body.w-u(l,42));
            unsigned per=rows(l,1),last=last_page(s->line_count,per);
            if(s->text_page>last)s->text_page=last;
            if(!s->text[0])centered(g,l,"Empty file",body.x+body.w/2,body.y+u(l,60),23,0xCAD6E9);
            else{
                smn_gfx_set_clip(g,body.x+u(l,19),body.y+u(l,10),body.w-u(l,38),body.h-u(l,20));
                for(unsigned i=0;i<per;i++){
                    unsigned j=s->text_page*per+i;if(j>=s->line_count)break;
                    size_t a=s->line_start[j],b=s->line_end[j],len=b-a;
                    char line[SMN_FILES_PREVIEW+5]={0};memcpy(line,s->text+a,len);
                    text(g,l,line,body.x+u(l,22),body.y+u(l,18)+(int)i*u(l,28),20,0xDCE7FB,0);
                }
                smn_gfx_reset_clip(g);
            }
        }else{
            s->line_count=0;
            centered(g,l,s->preview==SMN_FILES_BINARY?"No text preview":"Unable to read file",body.x+body.w/2,body.y+u(l,55),25,0xDFE8F9);
            centered(g,l,s->preview==SMN_FILES_BINARY?"This file is not plain text.":"Return to the folder and refresh.",body.x+body.w/2,body.y+u(l,95),19,0xAABBD6);
        }
    }
    unsigned per=rows(l,s->preview),count=s->preview?s->line_count:s->count;
    unsigned page=s->preview?s->text_page:s->page,last=last_page(count,per);
    Box prev=prev_box(l),next=next_box(l);
    chevron(g,l,prev.x+prev.w/2,prev.y+prev.h/2,0,page?0xE0EAFF:0x5D6D89);
    chevron(g,l,next.x+next.w/2,next.y+next.h/2,1,page<last?0xE0EAFF:0x5D6D89);
    char indicator[64];
    snprintf(indicator,sizeof(indicator),"%u / %u",page+1,last+1);
    centered(g,l,indicator,g->width/2,l.h-u(l,94),22,0xDCE8FA);
    if(s->notice[0])fit(g,l,s->notice,l.ox+u(l,100),l.h-u(l,68),16,u(l,284),0xF2CF9A,0);
    else if(s->preview&&s->preview_limited)centered(g,l,"Preview: first 8 KB",g->width/2,l.h-u(l,68),16,0xA5B7D2);
    else if(s->limited&&!s->preview)centered(g,l,"First 1024 items",g->width/2,l.h-u(l,68),16,0xA5B7D2);
    return 0;
}
