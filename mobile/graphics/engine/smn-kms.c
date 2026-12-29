#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#include "smn-kms.h"
#include "third_party/drm/drm.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/kd.h>
#include <poll.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

enum { MAX_OBJECTS=128, MAX_MODES=256, KMS_TIMEOUT_MS=500 };
#define XRGB8888 ((uint32_t)'X' | (uint32_t)'R'<<8 | (uint32_t)'2'<<16 | (uint32_t)'4'<<24)

typedef struct {
    uint32_t handle, fb_id, pitch;
    size_t size;
    uint8_t *map;
    uint32_t *shadow;
    int dirty_top,dirty_bottom;
} KmsBuffer;

struct SMNKms {
    int fd, tty_fd, tty_mode, changed_tty;
    uint32_t connector, crtc;
    struct drm_mode_crtc previous;
    uint32_t previous_connectors[MAX_OBJECTS];
    unsigned previous_count;
    struct drm_mode_modeinfo mode;
    int modeset, front, pending, broken;
    uint64_t serial;
    KmsBuffer buf[2];
};

static int call(int fd,unsigned long request,void *arg)
{
    int rc;
    do rc=ioctl(fd,request,arg);while(rc<0 && errno==EINTR);
    return rc;
}
static uint64_t ptr(const void *p){return (uint64_t)(uintptr_t)p;}

static int64_t now_ms(void)
{
    struct timespec ts;
    if(clock_gettime(CLOCK_MONOTONIC,&ts)<0)return -1;
    return (int64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;
}

static int mode_hz(const struct drm_mode_modeinfo *m)
{
    if(m->vrefresh>0 && m->vrefresh<1000)return (int)m->vrefresh;
    uint64_t total=(uint64_t)m->htotal*m->vtotal;
    if(!total)return 0;
    return (int)(((uint64_t)m->clock*1000+total/2)/total);
}

static int valid_mode(const struct drm_mode_modeinfo *m)
{
    return m->hdisplay>=240 && m->vdisplay>=320 &&
        m->hdisplay<=4096 && m->vdisplay<=4096 &&
        !(m->flags&(DRM_MODE_FLAG_INTERLACE|DRM_MODE_FLAG_DBLSCAN)) &&
        m->clock && m->htotal>=m->hdisplay && m->vtotal>=m->vdisplay &&
        mode_hz(m)>=24 && mode_hz(m)<=240;
}
static int preferred_rate(void)
{
    const char *v=getenv("SMN_KMS_REFRESH");
    if(v && !strcmp(v,"90"))return 90;
    return 60;
}

static int get_resources(int fd,struct drm_mode_card_res *r,
                         uint32_t *connectors,uint32_t *crtcs)
{
    for(int i=0;i<3;i++){
        *r=(struct drm_mode_card_res){0};
        if(call(fd,DRM_IOCTL_MODE_GETRESOURCES,r)<0)return -1;
        if(!r->count_connectors || !r->count_crtcs ||
           r->count_connectors>MAX_OBJECTS || r->count_crtcs>MAX_OBJECTS){
            errno=ENODEV;return -1;
        }
        unsigned nc=r->count_connectors,cr=r->count_crtcs;
        r->connector_id_ptr=ptr(connectors);r->crtc_id_ptr=ptr(crtcs);
        /* Unrequested arrays must have zero capacity. */
        r->count_fbs=0;r->count_encoders=0;
        if(call(fd,DRM_IOCTL_MODE_GETRESOURCES,r)<0)return -1;
        if(r->count_connectors<=nc && r->count_crtcs<=cr)return 0;
    }
    errno=EAGAIN;return -1;
}

static int get_connector(int fd,uint32_t id,struct drm_mode_get_connector *c,
                         struct drm_mode_modeinfo *modes,uint32_t *encoders)
{
    for(int attempt=0;attempt<3;attempt++){
        struct drm_mode_modeinfo scratch={0};
        *c=(struct drm_mode_get_connector){.connector_id=id,
                                          .count_modes=1,.modes_ptr=ptr(&scratch)};
        if(call(fd,DRM_IOCTL_MODE_GETCONNECTOR,c)<0)return -1;
        if(c->count_modes>MAX_MODES || c->count_encoders>MAX_OBJECTS){
            errno=EOVERFLOW;return -1;
        }
        unsigned nm=c->count_modes,ne=c->count_encoders;
        if(!nm || c->connection!=1)return 0;
        c->modes_ptr=ptr(modes);c->encoders_ptr=ptr(encoders);
        c->count_props=0;
        if(call(fd,DRM_IOCTL_MODE_GETCONNECTOR,c)<0)return -1;
        if(c->count_modes<=nm && c->count_encoders<=ne)return 0;
    }
    errno=EAGAIN;return -1;
}

static int choose_mode(struct drm_mode_modeinfo *out,
                       const struct drm_mode_modeinfo *modes,unsigned count,
                       const struct drm_mode_crtc *active,int rate)
{
    int have_active=active->mode_valid && valid_mode(&active->mode);
    /* Preserve the current dimensions, including user-defined CVT modes.
       Select another refresh only if the connector offers the same size. */
    int best=-1;
    if(have_active){
        *out=active->mode;
        int delta=abs(mode_hz(out)-rate);
        for(unsigned i=0;i<count;i++){
            const struct drm_mode_modeinfo *m=&modes[i];
            if(!valid_mode(m) || m->hdisplay!=out->hdisplay ||
               m->vdisplay!=out->vdisplay)continue;
            int d=abs(mode_hz(m)-rate);
            if(d<delta){*out=*m;delta=d;}
        }
        return 0;
    }
    int64_t score=-1;
    for(unsigned i=0;i<count;i++){
        const struct drm_mode_modeinfo *m=&modes[i];
        if(!valid_mode(m))continue;
        /* Prefer portrait, then native EDID, then nearest desired refresh.
           Do not arbitrarily downscale the existing active mode. */
        int64_t s=(m->vdisplay>m->hdisplay?1000000000LL:0)+
            ((m->type&DRM_MODE_TYPE_PREFERRED)?100000000LL:0)+
            (1000-abs(mode_hz(m)-rate))*1000LL+
            (int64_t)m->hdisplay*m->vdisplay/100;
        if(s>score){score=s;best=(int)i;}
    }
    if(best<0)return -1;
    *out=modes[best];return 0;
}

static int save_connectors(struct SMNKms *k,const uint32_t *ids,unsigned count)
{
    for(unsigned i=0;i<count;i++){
        struct drm_mode_modeinfo scratch={0};
        struct drm_mode_get_connector c={.connector_id=ids[i],
                                        .count_modes=1,.modes_ptr=ptr(&scratch)};
        if(call(k->fd,DRM_IOCTL_MODE_GETCONNECTOR,&c)<0)return -1;
        if(!c.encoder_id)continue;
        struct drm_mode_get_encoder e={.encoder_id=c.encoder_id};
        if(call(k->fd,DRM_IOCTL_MODE_GETENCODER,&e)<0)return -1;
        if(e.crtc_id==k->crtc)k->previous_connectors[k->previous_count++]=ids[i];
    }
    return 0;
}

static int select_output(struct SMNKms *k)
{
    struct drm_mode_card_res r;
    uint32_t connectors[MAX_OBJECTS],crtcs[MAX_OBJECTS];
    if(get_resources(k->fd,&r,connectors,crtcs)<0)return -1;
    int rate=preferred_rate();
    for(unsigned i=0;i<r.count_connectors;i++){
        struct drm_mode_get_connector c;
        struct drm_mode_modeinfo modes[MAX_MODES];
        uint32_t encoders[MAX_OBJECTS];
        if(get_connector(k->fd,connectors[i],&c,modes,encoders)<0 ||
           c.connection!=1 || !c.count_modes)continue;
        struct drm_mode_crtc old={0};
        if(c.encoder_id){
            struct drm_mode_get_encoder enc={.encoder_id=c.encoder_id};
            if(call(k->fd,DRM_IOCTL_MODE_GETENCODER,&enc)==0 && enc.crtc_id){
                old.crtc_id=enc.crtc_id;
                if(call(k->fd,DRM_IOCTL_MODE_GETCRTC,&old)<0)
                    old=(struct drm_mode_crtc){0};
            }
        }
        /* For an inactive connector, use only a free compatible CRTC. */
        if(!old.crtc_id){
            for(unsigned j=0;j<c.count_encoders && !old.crtc_id;j++){
                struct drm_mode_get_encoder enc={.encoder_id=encoders[j]};
                if(call(k->fd,DRM_IOCTL_MODE_GETENCODER,&enc)<0)continue;
                for(unsigned x=0;x<r.count_crtcs && x<32;x++){
                    if(!(enc.possible_crtcs&(1U<<x)))continue;
                    struct drm_mode_crtc test={.crtc_id=crtcs[x]};
                    if(call(k->fd,DRM_IOCTL_MODE_GETCRTC,&test)==0 && !test.mode_valid){
                        old=test;break;
                    }
                }
            }
        }
        if(!old.crtc_id || choose_mode(&k->mode,modes,c.count_modes,&old,rate)<0)
            continue;
        k->connector=c.connector_id;k->crtc=old.crtc_id;k->previous=old;
        if(save_connectors(k,connectors,r.count_connectors)<0)return -1;
        /* This first implementation owns one display only; avoid disrupting
           an existing multi-output clone configuration. */
        if(k->previous_count>1){errno=EBUSY;return -1;}
        return 0;
    }
    errno=ENODEV;return -1;
}

static void destroy_buffer(int fd,KmsBuffer *b)
{
    if(b->map)munmap(b->map,b->size);
    if(b->fb_id)call(fd,DRM_IOCTL_MODE_RMFB,&b->fb_id);
    if(b->handle){
        struct drm_mode_destroy_dumb d={.handle=b->handle};
        call(fd,DRM_IOCTL_MODE_DESTROY_DUMB,&d);
    }
    free(b->shadow);
    *b=(KmsBuffer){0};
}

static int create_buffer(int fd,KmsBuffer *b,int w,int h)
{
    struct drm_mode_create_dumb d={.width=(uint32_t)w,.height=(uint32_t)h,.bpp=32};
    if(call(fd,DRM_IOCTL_MODE_CREATE_DUMB,&d)<0)return -1;
    b->handle=d.handle;b->pitch=d.pitch;
    if(!d.handle || d.pitch<(uint32_t)w*4U || d.size>SIZE_MAX ||
       d.size<(uint64_t)d.pitch*(unsigned)h){
        errno=EINVAL;return -1;
    }
    b->size=(size_t)d.size;
    struct drm_mode_fb_cmd2 fb={.width=(uint32_t)w,.height=(uint32_t)h,.pixel_format=XRGB8888};
    fb.handles[0]=b->handle;fb.pitches[0]=b->pitch;
    if(call(fd,DRM_IOCTL_MODE_ADDFB2,&fb)<0)return -1;
    b->fb_id=fb.fb_id;
    struct drm_mode_map_dumb m={.handle=b->handle};
    if(call(fd,DRM_IOCTL_MODE_MAP_DUMB,&m)<0)return -1;
    if(m.offset>INT64_MAX){errno=EOVERFLOW;return -1;}
    void *p=mmap(NULL,b->size,PROT_READ|PROT_WRITE,MAP_SHARED,fd,(off_t)m.offset);
    if(p==MAP_FAILED)return -1;
    b->map=p;
    b->shadow=calloc((size_t)w*(size_t)h,sizeof(uint32_t));
    if(!b->shadow)return -1;
    memset(b->map,0,b->size);
    return 0;
}

static int set_mode(struct SMNKms *k,uint32_t fb)
{
    struct drm_mode_crtc crtc={.set_connectors_ptr=ptr(&k->connector),
        .count_connectors=1,.crtc_id=k->crtc,.fb_id=fb,.mode_valid=1,.mode=k->mode};
    return call(k->fd,DRM_IOCTL_MODE_SETCRTC,&crtc);
}

static void restore(struct SMNKms *k)
{
    if(!k)return;
    if(k->modeset){
        struct drm_mode_crtc old=k->previous;
        old.set_connectors_ptr=ptr(k->previous_connectors);
        old.count_connectors=k->previous_count;
        if(!old.count_connectors || !old.fb_id){
            old.mode_valid=0;old.fb_id=0;old.count_connectors=0;
            old.set_connectors_ptr=0;
        }
        if(call(k->fd,DRM_IOCTL_MODE_SETCRTC,&old)<0)
            fprintf(stderr,"SMN KMS: previous mode restore delayed until driver last-close\n");
    }
    destroy_buffer(k->fd,&k->buf[0]);destroy_buffer(k->fd,&k->buf[1]);
    if(k->fd>=0){
        (void)call(k->fd,DRM_IOCTL_DROP_MASTER,NULL);
        close(k->fd);
    }
    if(k->tty_fd>=0){
        if(k->changed_tty)(void)ioctl(k->tty_fd,KDSETMODE,k->tty_mode);
        close(k->tty_fd);
    }
    free(k);
}

/* Read complete events, match our flip cookie, and never reuse a buffer
 * while its completion is unknown. A missing/failed event is fatal to
 * this scanout session; it cannot be treated as a successful flip. */
static int wait_flip(struct SMNKms *k,uint64_t cookie,struct drm_event_vblank *event)
{
    int64_t deadline=now_ms();
    if(deadline<0)return -1;
    deadline+=KMS_TIMEOUT_MS;
    for(;;){
        int64_t now=now_ms();
        if(now<0 || now>=deadline){errno=ETIMEDOUT;return -1;}
        struct pollfd p={.fd=k->fd,.events=POLLIN};
        int rc=poll(&p,1,(int)(deadline-now));
        if(rc<0 && errno==EINTR)continue;
        if(rc<=0){if(!rc)errno=ETIMEDOUT;return -1;}
        if(p.revents&(POLLERR|POLLHUP|POLLNVAL)){errno=EIO;return -1;}
        if(!(p.revents&POLLIN))continue;
        uint8_t bytes[4096];
        ssize_t n=read(k->fd,bytes,sizeof(bytes));
        if(n<0 && (errno==EINTR || errno==EAGAIN))continue;
        if(n<=0){if(!n)errno=EIO;return -1;}
        for(size_t off=0;off<(size_t)n;){
            struct drm_event hdr;
            if((size_t)n-off<sizeof(hdr)){errno=EPROTO;return -1;}
            memcpy(&hdr,bytes+off,sizeof(hdr));
            if(hdr.length<sizeof(hdr) || hdr.length>(size_t)n-off){
                errno=EPROTO;return -1;
            }
            if(hdr.type==DRM_EVENT_FLIP_COMPLETE && hdr.length>=sizeof(*event)){
                struct drm_event_vblank v;
                memcpy(&v,bytes+off,sizeof(v));
                if(v.user_data==cookie && (!v.crtc_id || v.crtc_id==k->crtc)){
                    *event=v;return 0;
                }
            }
            off+=hdr.length;
        }
    }
}

static int flip(struct SMNKms *k,int next,struct drm_event_vblank *event)
{
    if(k->broken || k->pending || next==k->front){errno=EIO;return -1;}
    struct drm_mode_crtc_page_flip f={.crtc_id=k->crtc,.fb_id=k->buf[next].fb_id,
        .flags=DRM_MODE_PAGE_FLIP_EVENT,.user_data=++k->serial};
    atomic_thread_fence(memory_order_release);
    if(call(k->fd,DRM_IOCTL_MODE_PAGE_FLIP,&f)<0)return -1;
    k->pending=1;
    if(wait_flip(k,f.user_data,event)<0){k->broken=1;return -1;}
    k->pending=0;k->front=next;
    return 0;
}

int smn_kms_init(SMNGfx *g)
{
    for(int card=0;card<8;card++){
        char path[32];
        snprintf(path,sizeof(path),"/dev/dri/card%d",card);
        int fd=open(path,O_RDWR|O_CLOEXEC|O_NONBLOCK);
        if(fd<0)continue;
        struct SMNKms *k=calloc(1,sizeof(*k));
        if(!k){close(fd);return -1;}
        k->fd=fd;k->tty_fd=-1;
        struct drm_get_cap cap={.capability=DRM_CAP_DUMB_BUFFER};
        if(call(fd,DRM_IOCTL_GET_CAP,&cap)<0 || !cap.value ||
           call(fd,DRM_IOCTL_SET_MASTER,NULL)<0 ||
           select_output(k)<0){
            fprintf(stderr,"SMN KMS: %s not available: %s\n",path,strerror(errno));
            restore(k);continue;
        }
        int w=k->mode.hdisplay,h=k->mode.vdisplay;
        if((size_t)w>SIZE_MAX/(size_t)h/4U ||
           create_buffer(fd,&k->buf[0],w,h)<0 ||
           create_buffer(fd,&k->buf[1],w,h)<0){
            perror("SMN KMS: scanout buffers");restore(k);continue;
        }
        uint32_t *canvas=calloc((size_t)w*(size_t)h,4U);
        if(!canvas){restore(k);return -1;}
        k->tty_fd=open("/dev/tty0",O_RDWR|O_CLOEXEC|O_NOCTTY);
        if(k->tty_fd>=0 && ioctl(k->tty_fd,KDGETMODE,&k->tty_mode)==0 &&
           k->tty_mode!=KD_GRAPHICS && ioctl(k->tty_fd,KDSETMODE,KD_GRAPHICS)==0)
            k->changed_tty=1;
        if(set_mode(k,k->buf[0].fb_id)<0){
            perror("SMN KMS: modeset");free(canvas);restore(k);continue;
        }
        k->modeset=1;
        /* Test real flip events before committing to this backend. */
        struct drm_event_vblank event;
        if(flip(k,1,&event)<0){
            perror("SMN KMS: first page flip");free(canvas);restore(k);continue;
        }
        g->kms=k;g->canvas=canvas;g->width=w;g->height=h;g->refresh_hz=mode_hz(&k->mode);
        g->var.bits_per_pixel=32;g->var.xres=g->var.xres_virtual=(uint32_t)w;
        g->var.yres=g->var.yres_virtual=(uint32_t)h;
        g->var.red.offset=16;g->var.red.length=8;
        g->var.green.offset=8;g->var.green.length=8;g->var.blue.length=8;
        g->fix.line_length=k->buf[0].pitch;
        smn_gfx_reset_clip(g);
        printf("SMN GFX: DRM/KMS %s, %dx%d @ %d Hz, XRGB8888, double buffer\n",
               path,w,h,g->refresh_hz);
        printf("SMN KMS: page-flip event received (sequence %u)\n",event.sequence);
        return 0;
    }
    return -1;
}

void smn_kms_destroy(SMNGfx *g)
{
    if(g && g->kms){restore(g->kms);g->kms=NULL;}
}

size_t smn_kms_copy_damage(uint8_t *dst,size_t pitch,uint32_t *shadow,
                           const uint32_t *src,int w,int h)
{
    if(!dst || !shadow || !src || w<=0 || h<=0 || pitch<(size_t)w*4U ||
       (size_t)w>SIZE_MAX/(size_t)h/4U || pitch>SIZE_MAX/(size_t)h)return 0;
    size_t total=0,row_bytes=(size_t)w*4U;
    for(int y=0;y<h;y++){
        size_t offset=(size_t)y*(size_t)w;
        uint32_t *old=shadow+offset;
        const uint32_t *row=src+offset;
        if(!memcmp(old,row,row_bytes))continue;
        size_t lo=0,hi=(size_t)w;
        while(hi-lo>=32 && !memcmp(old+lo,row+lo,128))lo+=32;
        while(hi-lo>=32 && !memcmp(old+hi-32,row+hi-32,128))hi-=32;
        if(hi<=lo)continue;
        memcpy(dst+(size_t)y*pitch+lo*4U,row+lo,(hi-lo)*4U);
        memcpy(old+lo,row+lo,(hi-lo)*4U);
        total+=hi-lo;
    }
    return total;
}

int smn_kms_present_rows(SMNGfx *g,int top,int count)
{
    if(!g || !g->kms || !g->canvas || top<0 || count<=0 ||
       top>=g->height || count>g->height-top)return -1;
    struct SMNKms *k=g->kms;
    if(k->broken || k->pending)return -1;
    /* Both buffers accumulate the rows changed since their last use.
       Each one is brought fully up to date before it becomes visible. */
    for(int i=0;i<2;i++){
        KmsBuffer *b=&k->buf[i];
        if(b->dirty_bottom<=b->dirty_top){
            b->dirty_top=top;b->dirty_bottom=top+count;
        }else{
            if(top<b->dirty_top)b->dirty_top=top;
            if(top+count>b->dirty_bottom)b->dirty_bottom=top+count;
        }
    }
    int back=1-k->front;
    KmsBuffer *b=&k->buf[back];
    int y=b->dirty_top,rows=b->dirty_bottom-y;
    size_t offset=(size_t)y*(size_t)g->width;
    g->last_present_pixels=smn_kms_copy_damage(b->map+(size_t)y*b->pitch,b->pitch,
                  b->shadow+offset,g->canvas+offset,g->width,rows);
    b->dirty_top=b->dirty_bottom=0;
    struct drm_event_vblank event;
    if(flip(k,back,&event)<0){perror("SMN KMS: page flip");k->broken=1;return -1;}
    g->completed_flips++;
    g->last_flip_sequence=event.sequence;
    g->last_flip_us=(uint64_t)event.tv_sec*1000000U+event.tv_usec;
    return 0;
}

int smn_kms_present(SMNGfx *g)
{
    return g?smn_kms_present_rows(g,0,g->height):-1;
}
