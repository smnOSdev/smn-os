/* Exercise the *real* KMS backend against a deterministic fake ioctl/scanout
 * device. This verifies lifecycle, buffer coherence and event validation
 * without claiming that a physical DRM driver was tested. */
#define open test_open
#define close test_close
#define ioctl test_ioctl
#define mmap test_mmap
#define munmap test_munmap
#define poll test_poll
#define read test_read
#include "../smn-kms.c"
#undef open
#undef close
#undef ioctl
#undef mmap
#undef munmap
#undef poll
#undef read

#include <assert.h>
#include <stdarg.h>

static int created, destroyed, added, removed, current_fb, queued, mode_restored;
static int fail_flip, malformed, seq, maps, unmaps;
static uint64_t cookie;
static struct drm_mode_modeinfo mode60={
    .clock=39000,.hdisplay=536,.hsync_start=560,.hsync_end=576,.htotal=640,
    .vdisplay=960,.vsync_start=963,.vsync_end=970,.vtotal=1015,.vrefresh=60,
    .type=DRM_MODE_TYPE_PREFERRED,.name="536x960"
};
static struct drm_mode_modeinfo mode90={
    .clock=58500,.hdisplay=536,.hsync_start=560,.hsync_end=576,.htotal=640,
    .vdisplay=960,.vsync_start=963,.vsync_end=970,.vtotal=1015,.vrefresh=90,
    .name="536x960"
};

int test_open(const char *path,int flags,...)
{
    (void)flags;
    if(!strcmp(path,"/dev/dri/card0"))return 100;
    errno=ENOENT;return -1;
}
int test_close(int fd){assert(fd==100);return 0;}
void *test_mmap(void *p,size_t n,int prot,int flags,int fd,off_t off)
{
    (void)p;(void)prot;(void)flags;(void)off;
    assert(fd==100);maps++;
    return calloc(1,n);
}
int test_munmap(void *p,size_t n){(void)n;unmaps++;free(p);return 0;}
int test_poll(struct pollfd *p,nfds_t n,int timeout)
{
    assert(n==1 && timeout>0);
    if(queued){p->revents=POLLIN;return 1;}
    return 0;
}
ssize_t test_read(int fd,void *p,size_t n)
{
    assert(fd==100 && queued && n>=64);
    queued=0;
    if(malformed){
        struct drm_event h={.type=DRM_EVENT_FLIP_COMPLETE,.length=1};
        memcpy(p,&h,sizeof(h));return sizeof(h);
    }
    struct drm_event_vblank v={
        .base={.type=DRM_EVENT_FLIP_COMPLETE,.length=sizeof(v)},
        .user_data=cookie-1,.tv_sec=10,.tv_usec=(uint32_t)(seq*16667),
        .sequence=(uint32_t)seq,.crtc_id=21
    };
    /* Unrelated completion before our cookie must be ignored. */
    memcpy(p,&v,sizeof(v));v.user_data=cookie;
    memcpy((uint8_t*)p+sizeof(v),&v,sizeof(v));
    return (ssize_t)(2*sizeof(v));
}

int test_ioctl(int fd,unsigned long request,...)
{
    assert(fd==100);
    va_list ap;va_start(ap,request);void *arg=va_arg(ap,void*);va_end(ap);
    switch(request){
    case DRM_IOCTL_SET_MASTER:
    case DRM_IOCTL_DROP_MASTER:return 0;
    case DRM_IOCTL_GET_CAP:
        ((struct drm_get_cap*)arg)->value=1;return 0;
    case DRM_IOCTL_MODE_GETRESOURCES:{
        struct drm_mode_card_res *r=arg;
        if(r->count_connectors && r->connector_id_ptr)
            *(uint32_t*)(uintptr_t)r->connector_id_ptr=11;
        if(r->count_crtcs && r->crtc_id_ptr)
            *(uint32_t*)(uintptr_t)r->crtc_id_ptr=21;
        r->count_connectors=r->count_crtcs=r->count_encoders=1;
        r->count_fbs=1;return 0;
    }
    case DRM_IOCTL_MODE_GETCONNECTOR:{
        struct drm_mode_get_connector *c=arg;
        if(c->count_modes>=2 && c->modes_ptr){
            struct drm_mode_modeinfo *m=(void*)(uintptr_t)c->modes_ptr;
            m[0]=mode60;m[1]=mode90;
        }
        if(c->count_encoders && c->encoders_ptr)
            *(uint32_t*)(uintptr_t)c->encoders_ptr=31;
        c->count_modes=2;c->count_encoders=1;c->encoder_id=31;c->connection=1;
        return 0;
    }
    case DRM_IOCTL_MODE_GETENCODER:{
        struct drm_mode_get_encoder *e=arg;
        e->crtc_id=21;e->possible_crtcs=1;return 0;
    }
    case DRM_IOCTL_MODE_GETCRTC:{
        struct drm_mode_crtc *c=arg;
        c->mode_valid=1;c->mode=mode60;c->fb_id=99;return 0;
    }
    case DRM_IOCTL_MODE_CREATE_DUMB:{
        struct drm_mode_create_dumb *d=arg;
        d->handle=(uint32_t)(++created);
        d->pitch=d->width*4+16; /* Test non-tight stride. */
        d->size=(uint64_t)d->pitch*d->height;
        return 0;
    }
    case DRM_IOCTL_MODE_ADDFB2:{
        struct drm_mode_fb_cmd2 *f=arg;
        assert(f->pixel_format==XRGB8888);
        f->fb_id=(uint32_t)(200+(++added));return 0;
    }
    case DRM_IOCTL_MODE_MAP_DUMB:{
        struct drm_mode_map_dumb *m=arg;m->offset=(uint64_t)m->handle*4096;return 0;
    }
    case DRM_IOCTL_MODE_SETCRTC:{
        struct drm_mode_crtc *c=arg;
        assert(c->crtc_id==21);
        current_fb=(int)c->fb_id;
        if(current_fb==99)mode_restored++;
        return 0;
    }
    case DRM_IOCTL_MODE_PAGE_FLIP:{
        struct drm_mode_crtc_page_flip *f=arg;
        if(fail_flip){errno=EINVAL;return -1;}
        assert(f->flags==DRM_MODE_PAGE_FLIP_EVENT && f->crtc_id==21 &&
               (int)f->fb_id!=current_fb);
        current_fb=(int)f->fb_id;cookie=f->user_data;queued=1;seq++;
        return 0;
    }
    case DRM_IOCTL_MODE_RMFB:removed++;return 0;
    case DRM_IOCTL_MODE_DESTROY_DUMB:destroyed++;return 0;
    default:errno=EINVAL;return -1;
    }
}

static void check_visible(const SMNGfx *g)
{
    KmsBuffer *b=&g->kms->buf[g->kms->front];
    assert(!g->kms->pending && (int)b->fb_id==current_fb);
    for(int y=0;y<g->height;y++){
        size_t row=(size_t)y*(size_t)g->width;
        assert(!memcmp(b->map+(size_t)y*b->pitch,g->canvas+row,(size_t)g->width*4));
        assert(!memcmp(b->shadow+row,g->canvas+row,(size_t)g->width*4));
    }
}

#ifndef SMN_KMS_NO_MAIN
int main(void)
{
    SMNGfx g={.fd=-1};
    assert(setenv("SMN_KMS_REFRESH","90",1)==0);
    assert(smn_kms_init(&g)==0);
    assert(g.width==536 && g.height==960 && g.refresh_hz==90 && g.kms);
    assert(g.kms->front==1 && created==2 && added==2 && maps==2);
    size_t n=(size_t)g.width*(size_t)g.height;
    for(size_t i=0;i<n;i++)g.canvas[i]=(uint32_t)(i&0x00ffffffU);
    assert(smn_kms_present(&g)==0);
    assert(g.kms->front==0 && g.completed_flips==1 && g.last_flip_sequence==2);
    check_visible(&g);
    g.canvas[100]=0x114477;
    assert(smn_kms_present(&g)==0);
    assert(g.kms->front==1 && g.completed_flips==2);
    check_visible(&g);
    /* Back buffer must reconcile *both* previous versions, not just
       the caller's latest damage. */
    g.canvas[1000]=0x33AA99;
    assert(smn_gfx_present_rect(&g,464,1,1,1)==0);
    assert(g.kms->front==0 && g.completed_flips==3);
    check_visible(&g);
    assert(g.last_present_pixels<n/10);
    int front=g.kms->front;
    malformed=1;
    assert(smn_kms_present(&g)<0 && g.kms->broken && g.kms->front==front);
    assert(smn_kms_present(&g)<0); /* No reuse of unresolved scanout. */
    smn_gfx_destroy(&g);
    assert(!g.kms && !g.canvas && mode_restored==1 &&
           removed==2 && destroyed==2 && unmaps==2);

    /* Initial page-flip failure cleans up before the fbdev fallback. */
    g=(SMNGfx){.fd=-1};malformed=0;fail_flip=1;
    assert(smn_kms_init(&g)<0 && !g.kms && !g.canvas);
    assert(removed==4 && destroyed==4 && unmaps==4 && mode_restored==2);
    puts("SMN KMS TEST: 90 Hz selection, dual buffers, damage, events and cleanup OK");
    return 0;
}

#endif
