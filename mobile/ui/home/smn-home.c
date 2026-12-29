#define _POSIX_C_SOURCE 200809L
#include "smn-home.h"
#include "smn-font.h"

#include <dirent.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

typedef struct { int x, y, w, h; } Rect;
typedef struct { int w, h; uint8_t *rgb; } Image;
typedef struct { float scale; int ox, h; } Layout;

static const char *app_names[] = {
    "Phone", "Messages", "Camera", "Gallery", "Music", "Browser",
    "Files", "Settings"
};
static const char *asset_names[] = {
    "tide-phone.ppm", "tide-messages.ppm", "tide-camera.ppm",
    "tide-gallery.ppm", "tide-music.ppm", "tide-browser.ppm",
    "tide-files.ppm", "tide-settings.ppm", "tide-photo.ppm"
};
static const int dock_apps[] = {0, 1, 5, 2};
static const int simple_apps[] = {6, 3, 4, 7};
static const int everyday_apps[] = {0, 1, 5, 6, 3, 4};
static const int media_apps[] = {2, 3, 4, 6};
static Image images[9];
static SMNFont font;
static SMNFont control_regular,control_bold;
static uint32_t *wall, *soft_wall;
static int cached_w, cached_h;
static uint32_t *scenes[4];
/* Both folders share one full-resolution blurred Home backdrop. */
static uint32_t *folder_back;
static uint32_t *status_bg;
static uint32_t *clock_cache;
static char clock_cache_text[16];
static int clock_cache_solid;
static void free_clock_cache(void)
{
    free(clock_cache);clock_cache=NULL;clock_cache_text[0]=0;
}
/* One bounded backdrop, invalidated alongside the Home scene cache. */
static uint32_t *control_base;
static SMNHomeView control_view;
static int control_wifi, control_battery;
static int render_year=-1, render_day=-1, render_opaque=-1, render_contrast=-1;

static void free_scenes(void)
{
    free(control_base);control_base=NULL;
    free(folder_back);folder_back=NULL;
    for(int i=0;i<4;i++){free(scenes[i]);scenes[i]=NULL;}
}

static void save_scene(SMNHomeView view,const uint32_t *pixels,size_t n)
{
    /* Bound the total page-cache allocation to 32 MiB. */
    if(n<=2097152U && !scenes[view]) {
        scenes[view]=malloc(n*sizeof(*pixels));
        if(scenes[view])memcpy(scenes[view],pixels,n*sizeof(*pixels));
    }
}

static int u(Layout l, float value)
{
    int n=(int)lroundf(value * l.scale);
    return value>0 && n<1 ? 1 : n;
}

static Layout layout(int w, int h)
{
    Layout l;
    l.scale = fminf((float)w / 484.0f, (float)h / 874.0f);
    l.ox = (w - u(l, 484)) / 2;
    l.h = h;
    return l;
}

static Rect rect(Layout l, float x, float y, float w, float h)
{
    return (Rect){l.ox + u(l,x), u(l,y), u(l,w), u(l,h)};
}

static Rect dock_rect(Layout l)
{
    Rect r = rect(l, 39, 0, 406, 88);
    r.y = l.h - u(l, 133);
    return r;
}

static Rect dock_icon(Layout l, int i)
{
    Rect d = dock_rect(l);
    return (Rect){d.x + u(l, 21 + 100 * (float)i), d.y + u(l, 12),
                  u(l, 64), u(l, 64)};
}

static Rect simple_icon(Layout l, int i)
{
    Rect r = rect(l, 48 + 108 * (float)i, 0, 74, 74);
    r.y = dock_rect(l).y - u(l, 132);
    return r;
}

static Rect folder_tile(Layout l, int i)
{
    return rect(l, 35 + 171 * (float)i, 382, 150, 123);
}

static Rect standalone(Layout l, int i)
{
    return rect(l, 383, 372 + 86 * (float)i, 70, 70);
}

static Rect folder_panel(Layout l)
{
    Rect r = rect(l, 26, 0, 432, 376);
    r.y = l.h - u(l, 486);
    return r;
}

static Rect folder_icon(Layout l, int i)
{
    Rect p = folder_panel(l);
    return (Rect){p.x + u(l, 47 + 132 * (float)(i%3)),
                  p.y + u(l, 102 + 130 * (float)(i/3)),
                  u(l, 76), u(l, 76)};
}

static int contains(Rect r, int x, int y)
{
    return x >= r.x && y >= r.y && x < r.x+r.w && y < r.y+r.h;
}

static int clamp(int x, int lo, int hi)
{
    return x < lo ? lo : x > hi ? hi : x;
}

static uint32_t blend(uint32_t a, uint32_t b, unsigned alpha)
{
    unsigned inv = 255U-alpha;
    unsigned r = (((a>>16)&255U)*inv + ((b>>16)&255U)*alpha + 127U)/255U;
    unsigned g = (((a>>8)&255U)*inv + ((b>>8)&255U)*alpha + 127U)/255U;
    unsigned v = ((a&255U)*inv + (b&255U)*alpha + 127U)/255U;
    return (r<<16)|(g<<8)|v;
}

/* Images are immutable, local, P6 raster resources (no external decoder). */
static int image_load(Image *im, const char *path, const char *fallback)
{
    if (im->rgb) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) f = fopen(fallback, "rb");
    if (!f) return -1;
    int w=0,h=0,max=0;
    char magic[3]={0};
    if (fscanf(f, "%2s %d %d %d", magic, &w,&h,&max)!=4 ||
        strcmp(magic,"P6") || w<1 || h<1 || w>4096 || h>4096 ||
        max!=255 || fgetc(f)==EOF) {
        fclose(f);
        return -1;
    }
    size_t n=(size_t)w*(size_t)h*3U;
    uint8_t *data=malloc(n);
    if (!data || fread(data,1,n,f)!=n) {
        free(data); fclose(f); return -1;
    }
    fclose(f);
    im->w=w; im->h=h; im->rgb=data;
    return 0;
}

static uint32_t sample(const Image *im, float x, float y)
{
    x=fmaxf(0.0f,fminf(x,(float)(im->w-1)));
    y=fmaxf(0.0f,fminf(y,(float)(im->h-1)));
    int x0=(int)x,y0=(int)y;
    int x1=clamp(x0+1,0,im->w-1),y1=clamp(y0+1,0,im->h-1);
    float fx=x-(float)x0, fy=y-(float)y0;
    size_t a=((size_t)y0*(size_t)im->w+(size_t)x0)*3U;
    size_t b=((size_t)y0*(size_t)im->w+(size_t)x1)*3U;
    size_t c=((size_t)y1*(size_t)im->w+(size_t)x0)*3U;
    size_t d=((size_t)y1*(size_t)im->w+(size_t)x1)*3U;
    uint32_t out=0;
    for(size_t i=0;i<3;i++){
        float top=(float)im->rgb[a+i]*(1-fx)+(float)im->rgb[b+i]*fx;
        float bot=(float)im->rgb[c+i]*(1-fx)+(float)im->rgb[d+i]*fx;
        out=(out<<8)|(uint32_t)(top*(1-fy)+bot*fy+0.5f);
    }
    return out;
}

typedef struct { int x0,x1; float fx; } SampleX;

static void scale_wallpaper(uint32_t *out,int w,int h,const Image *im)
{
    float scale=fmaxf((float)w/(float)im->w,(float)h/(float)im->h);
    float ox=((float)im->w-(float)w/scale)*.5f;
    float oy=((float)im->h-(float)h/scale)*.5f;
    SampleX *cols=malloc((size_t)w*sizeof(*cols));
    if(!cols){
        for(int y=0;y<h;y++)for(int x=0;x<w;x++)
            out[(size_t)y*(size_t)w+(size_t)x]=
                sample(im,ox+((float)x+.5f)/scale-.5f,oy+((float)y+.5f)/scale-.5f);
        return;
    }
    for(int x=0;x<w;x++){
        float xx=fmaxf(0.0f,fminf(ox+((float)x+.5f)/scale-.5f,(float)(im->w-1)));
        int x0=(int)xx;
        cols[x]=(SampleX){x0,clamp(x0+1,0,im->w-1),xx-(float)x0};
    }
    for(int y=0;y<h;y++){
        float yy=fmaxf(0.0f,fminf(oy+((float)y+.5f)/scale-.5f,(float)(im->h-1)));
        int y0=(int)yy,y1=clamp(y0+1,0,im->h-1);
        float fy=yy-(float)y0;
        const uint8_t *row0=im->rgb+(size_t)y0*(size_t)im->w*3U;
        const uint8_t *row1=im->rgb+(size_t)y1*(size_t)im->w*3U;
        uint32_t *dst=out+(size_t)y*(size_t)w;
        for(int x=0;x<w;x++){
            size_t x0=(size_t)cols[x].x0*3U,x1=(size_t)cols[x].x1*3U;
            float fx=cols[x].fx;
            uint32_t value=0;
            for(size_t c=0;c<3;c++){
                float top=(float)row0[x0+c]*(1-fx)+(float)row0[x1+c]*fx;
                float bot=(float)row1[x0+c]*(1-fx)+(float)row1[x1+c]*fx;
                value=(value<<8)|(uint32_t)(top*(1-fy)+bot*fy+0.5f);
            }
            dst[x]=value;
        }
    }
    free(cols);
}

/* Signed distance gives smooth, symmetric corners at every DPI. */
static float rounded_distance(Rect r, int radius, int x, int y)
{
    float rr=(float)radius;
    float dx=fabsf((float)x+0.5f-((float)r.x+(float)r.w*.5f))-
        ((float)r.w*.5f-rr);
    float dy=fabsf((float)y+0.5f-((float)r.y+(float)r.h*.5f))-
        ((float)r.h*.5f-rr);
    if(dx<=0 || dy<=0)return (dx>dy?dx:dy)-rr;
    return sqrtf(dx*dx+dy*dy)-rr;
}

static void draw_image(SMNGfx *g,const Image *im,Rect r,int radius)
{
    if (!im->rgb || r.w<1 || r.h<1) return;
    for(int y=clamp(r.y,0,g->height);y<clamp(r.y+r.h,0,g->height);y++){
        for(int x=clamp(r.x,0,g->width);x<clamp(r.x+r.w,0,g->width);x++){
            float a=fminf(1.0f,0.5f-rounded_distance(r,radius,x,y));
            if(a<=0) continue;
            float sx=((float)(x-r.x)+.5f)*(float)im->w/(float)r.w-.5f;
            float sy=((float)(y-r.y)+.5f)*(float)im->h/(float)r.h-.5f;
            smn_gfx_pixel(g,x,y,sample(im,sx,sy),(uint8_t)(a*255.0f+.5f));
        }
    }
}

/* Pack independent 16-bit channel accumulators. At radius <=64,
 * even adding an entering pixel before removing one cannot overflow a lane. */
static uint64_t blur_pack(uint32_t c)
{
    return ((uint64_t)(c&0xFF0000U)<<16) |
           ((uint64_t)(c&0x00FF00U)<<8) | (uint64_t)(c&255U);
}

static uint32_t blur_color(uint64_t sum,const uint8_t *avg)
{
    return ((uint32_t)avg[(sum>>32)&65535U]<<16) |
           ((uint32_t)avg[(sum>>16)&65535U]<<8) |
           (uint32_t)avg[sum&65535U];
}

/* Full-resolution Gaussian-like blur: three sliding box filters for
 * natural, soft edges, no reduced-resolution pixel grid. Horizontal
 * rows and vertical column accumulators both access contiguous memory.
 * Reuse the same scratch allocation across passes. */
static int blur_passes(uint32_t *dest,const uint32_t *src,int w,int h,
                       int rad,int passes)
{
    size_t n=(size_t)w*(size_t)h;
    uint32_t *tmp=malloc(n*sizeof(*tmp));
    uint64_t *sums=calloc((size_t)w,sizeof(*sums));
    if(!tmp || !sums){free(tmp);free(sums);return -1;}
    rad=clamp(rad,1,64);
    int count=rad*2+1;
    uint8_t avg[129*255+1];
    for(int i=0;i<=count*255;i++)avg[i]=(uint8_t)((i+count/2)/count);
    for(int pass=0;pass<passes;pass++){
        const uint32_t *in=pass?dest:src;
        for(int y=0;y<h;y++){
            const uint32_t *row=in+(size_t)y*(size_t)w;
            uint32_t *out=tmp+(size_t)y*(size_t)w;
            uint64_t sum=blur_pack(row[0])*(unsigned)(rad+1);
            for(int k=1;k<=rad;k++)sum+=blur_pack(row[clamp(k,0,w-1)]);
            for(int x=0;x<w;x++){
                out[x]=blur_color(sum,avg);
                sum+=blur_pack(row[clamp(x+rad+1,0,w-1)]);
                sum-=blur_pack(row[clamp(x-rad,0,w-1)]);
            }
        }
        for(int x=0;x<w;x++)sums[x]=blur_pack(tmp[x])*(unsigned)(rad+1);
        for(int k=1;k<=rad;k++){
            const uint32_t *row=tmp+(size_t)clamp(k,0,h-1)*(size_t)w;
            for(int x=0;x<w;x++)sums[x]+=blur_pack(row[x]);
        }
        for(int y=0;y<h;y++){
            const uint32_t *enter=tmp+(size_t)clamp(y+rad+1,0,h-1)*(size_t)w;
            const uint32_t *leave=tmp+(size_t)clamp(y-rad,0,h-1)*(size_t)w;
            uint32_t *out=dest+(size_t)y*(size_t)w;
            for(int x=0;x<w;x++){
                uint64_t sum=sums[x];
                out[x]=blur_color(sum,avg);
                sums[x]=sum+blur_pack(enter[x])-blur_pack(leave[x]);
            }
        }
    }
    free(sums);free(tmp);
    return 0;
}

static int blur(uint32_t *dest,const uint32_t *src,int w,int h,int rad)
{
    return blur_passes(dest,src,w,h,rad,1);
}

static int prepare(SMNGfx *g,Layout l)
{
    if(!font.info && smn_font_load(&font,"/usr/share/smn/DejaVuSans.ttf")<0 &&
       smn_font_load(&font,"fonts/DejaVuSans.ttf")<0) return -1;
    if(wall && soft_wall && cached_w==g->width && cached_h==g->height)return 0;
    for(int i=0;i<9;i++){
        char system[128],local[128];
        snprintf(system,sizeof(system),"/usr/share/smn/%s",asset_names[i]);
        snprintf(local,sizeof(local),"assets/%s",asset_names[i]);
        if(image_load(&images[i],system,local)<0) {
            fprintf(stderr,"SMN HOME: missing %s\n",asset_names[i]);
            return -1;
        }
    }
    free_scenes();free_clock_cache();free(status_bg);status_bg=NULL;
    render_year=-1;render_day=-1;render_opaque=-1;render_contrast=-1;
    free(wall);free(soft_wall);wall=NULL;soft_wall=NULL;
    size_t n=(size_t)g->width*(size_t)g->height;
    wall=malloc(n*sizeof(*wall));soft_wall=malloc(n*sizeof(*soft_wall));
    if(!wall || !soft_wall){free(wall);free(soft_wall);wall=NULL;soft_wall=NULL;return -1;}
    Image bg={0};
    if(image_load(&bg,"/usr/share/smn/wallpaper.ppm","smn-wallpaper.ppm")==0){
        /* Same full-resolution bilinear cover, precomputed coordinates. */
        scale_wallpaper(wall,g->width,g->height,&bg);
        free(bg.rgb);
    }else{
        for(size_t i=0;i<n;i++)wall[i]=0x0B1424;
    }
    if(blur(soft_wall,wall,g->width,g->height,u(l,12))<0)
        memcpy(soft_wall,wall,n*sizeof(*wall));
    cached_w=g->width;cached_h=g->height;
    status_bg=malloc((size_t)g->width*(size_t)u(l,55)*sizeof(*status_bg));
    return 0;
}

void smn_home_destroy(void)
{
    smn_font_destroy(&font);
    smn_font_destroy(&control_regular);
    smn_font_destroy(&control_bold);
    for(int i=0;i<9;i++){free(images[i].rgb);images[i]=(Image){0};}
    free(wall);free(soft_wall);wall=NULL;soft_wall=NULL;
    free_scenes();free_clock_cache();free(status_bg);status_bg=NULL;
    cached_w=0;cached_h=0;
    render_year=-1;render_day=-1;render_opaque=-1;render_contrast=-1;
}

static void label(SMNGfx *g,const char *s,int x,int y,int size,uint32_t color)
{
    (void)smn_font_draw(g,&font,s,x,y,size,color,255);
}

static void center(SMNGfx *g,const char *s,int x,int y,int size)
{
    label(g,s,x-smn_font_width(&font,s,size)/2,y,size,0xF2F4FA);
}

/* Opaque theme: a clean solid material, without reflection, gradient,
 * refraction, translucency or blur. Only the outer AA edge blends. */
static void matte_panel(SMNGfx *g,Rect r,int radius,int contrast,int active)
{
    uint32_t fill=active?0x3C618D:0x202A3B;
    uint32_t border=contrast?0x8B9DB5:(active?0x5779A3:0x344155);
    for(int y=clamp(r.y,0,g->height);y<clamp(r.y+r.h,0,g->height);y++)
        for(int x=clamp(r.x,0,g->width);x<clamp(r.x+r.w,0,g->width);x++){
            float d=rounded_distance(r,radius,x,y);
            if(d>=.5f)continue;
            float rim=fminf(1.0f,fmaxf(0.0f,d+1.2f));
            uint32_t c=rim>0.0f?blend(fill,border,(unsigned)(rim*255.0f+.5f)):fill;
            smn_gfx_pixel(g,x,y,c,(uint8_t)(fminf(1.0f,.5f-d)*255.0f+.5f));
        }
}

/* Keep the original wallpaper sharp in reduced-transparency modal
 * screens, but hide the previous page's widgets and icons. */
static void matte_backdrop(SMNGfx *g)
{
    size_t n=(size_t)g->width*(size_t)g->height;
    for(size_t i=0;i<n;i++)g->canvas[i]=blend(wall[i],0x080D19,104U);
}

/* Smoky glass: blurred wallpaper sampled underneath, tint and thin
 * antialiased optical rim. No continuous per-frame animation or blur. */
static void glass(SMNGfx *g,Rect r,int radius,int opaque,int contrast,int overlay)
{
    if(opaque){matte_panel(g,r,radius,contrast,0);return;}
    smn_gfx_rounded_rect(g,r.x,r.y+3,r.w,r.h,radius,0x01040C,65);
    for(int y=clamp(r.y,0,g->height);y<clamp(r.y+r.h,0,g->height);y++){
        float t=(float)(y-r.y)/(float)r.h;
        uint32_t tone=blend(0x344158,0x141C2D,(unsigned)(t*255.0f));
        for(int x=clamp(r.x,0,g->width);x<clamp(r.x+r.w,0,g->width);x++){
            float d=rounded_distance(r,radius,x,y);
            if(d>=.5f) continue;
            size_t i=(size_t)y*(size_t)g->width+(size_t)x;
            uint32_t back=overlay?g->canvas[i]:soft_wall[i];
            uint32_t c=blend(back,tone,150U);
            float edge=fmaxf(0.0f,1.0f+d/5.0f);
            c=blend(c,0xA7B7D5,(unsigned)(edge*(t<.5f?64.0f:32.0f)));
            if(d>-1.1f)c=blend(c,0xD1D9E8,contrast?155U:82U);
            float cov=fminf(1.0f,.5f-d);
            smn_gfx_pixel(g,x,y,c,(uint8_t)(cov*255.0f+.5f));
        }
    }
}

static void app(SMNGfx *g,Rect r,int id,int names,Layout l)
{
    int radius=(int)lroundf((float)r.w*.29f);
    draw_image(g,&images[id],r,radius);
    if(names)center(g,app_names[id],r.x+r.w/2,r.y+r.h+u(l,5),u(l,19));
}

static int wifi_active(void)
{
    DIR *dir=opendir("/sys/class/net");
    if(!dir)return 0;
    struct dirent *e;int active=0;
    while((e=readdir(dir))){
        if(e->d_name[0]=='.')continue;
        char path[512];struct stat st;
        int n=snprintf(path,sizeof(path),"/sys/class/net/%s/wireless",e->d_name);
        if(n<0 || (size_t)n>=sizeof(path) || stat(path,&st)<0)continue;
        snprintf(path,sizeof(path),"/sys/class/net/%s/operstate",e->d_name);
        FILE *f=fopen(path,"r");char s[16]={0};
        if(f){if(fgets(s,sizeof(s),f)&&!strncmp(s,"up",2))active=1;fclose(f);}
        if(active)break;
    }
    closedir(dir);return active;
}

static int battery_level(void)
{
    DIR *dir=opendir("/sys/class/power_supply");
    if(!dir)return -1;
    struct dirent *e;int level=-1;
    while((e=readdir(dir))){
        if(e->d_name[0]=='.')continue;
        char path[512],type[32]={0};
        snprintf(path,sizeof(path),"/sys/class/power_supply/%s/type",e->d_name);
        FILE *f=fopen(path,"r");if(!f)continue;
        if (!fgets(type,sizeof(type),f)) {
            fclose(f);
            continue;
        }
        fclose(f);
        if(strncmp(type,"Battery",7))continue;
        snprintf(path,sizeof(path),"/sys/class/power_supply/%s/capacity",e->d_name);
        f=fopen(path,"r");
        if(f){int v;if(fscanf(f,"%d",&v)==1 && v>=0 && v<=100)level=v;fclose(f);}
        if(level>=0)break;
    }
    closedir(dir);return level;
}

/* Tiny status glyphs are coverage-antialiased, not scaled bitmap icons. */
static void status_shape(SMNGfx *g,Rect r,int radius,float stroke,uint32_t c)
{
    for(int y=r.y-1;y<=r.y+r.h;y++)for(int x=r.x-1;x<=r.x+r.w;x++){
        float d=rounded_distance(r,radius,x,y);
        float a=stroke>0 ? fminf(.5f-d,.5f+d+stroke) : .5f-d;
        if(a>0)smn_gfx_pixel(g,x,y,c,(uint8_t)(fminf(1.0f,a)*255.0f+.5f));
    }
}

static void status(SMNGfx *g,Layout l,const char *clock)
{
    uint32_t white=0xF1F4FC, muted=0x8491AA;
    if(*clock)label(g,clock,l.ox+u(l,35),u(l,12),u(l,25),white);
    int level=battery_level();
    int gap=level<0?36:0;
    /* No modem backend yet: do not display fabricated signal strength. */
    for(int i=0;i<4;i++){
        int hh=u(l,4+3*(float)i);
        Rect r={l.ox+u(l,310+(float)gap+6*(float)i),u(l,31)-hh,u(l,4),hh};
        status_shape(g,r,r.w/2,0,0x566178);
    }
    uint32_t wifi=wifi_active()?white:muted;
    float cx=(float)(l.ox+u(l,357+(float)gap)),cy=(float)u(l,31);
    float scale=l.scale;
    int pad=u(l,17);
    for(int y=(int)cy-pad;y<=(int)cy+u(l,3);y++){
        for(int x=(int)cx-pad;x<=(int)cx+pad;x++){
            float dx=(float)x+.5f-cx,dy=(float)y+.5f-cy;
            float d=hypotf(dx,dy);
            float angle=atan2f(fabsf(dx),-dy);
            float a=fminf(1.0f,1.7f*scale+.5f-d);
            if(dy<0 && angle<.94f){
                for(int j=0;j<3;j++){
                    float r=(5.0f+5.0f*(float)j)*scale;
                    float cov=1.1f*scale+.5f-fabsf(d-r);
                    cov=fminf(cov,(.94f-angle)*r+.25f);
                    a=fmaxf(a,cov);
                }
            }
            if(a>0)smn_gfx_pixel(g,x,y,wifi,(uint8_t)(fminf(1.0f,a)*255.0f+.5f));
        }
    }
    Rect b=rect(l,423,17,31,15);
    char percentage[12];
    if(level>=0)snprintf(percentage,sizeof(percentage),"%d%%",level);
    else snprintf(percentage,sizeof(percentage),"--%%");
    int font_px=u(l,19);
    int text_width=smn_font_width(&font,percentage,font_px);
    if(level>=0)label(g,percentage,b.x-u(l,5)-text_width,u(l,13),font_px,
          level>=0?white:muted);
    status_shape(g,b,u(l,4),1.25f*scale,white);
    Rect cap={b.x+b.w+u(l,2),b.y+u(l,4),u(l,3),u(l,7)};
    status_shape(g,cap,u(l,1),0,white);
    if(level>0){
        int fill=(b.w-u(l,6))*level/100;
        Rect r={b.x+u(l,3),b.y+u(l,3),fill,b.h-u(l,6)};
        if(r.w>0)status_shape(g,r,r.w<r.h?r.w/2:u(l,2),0,white);
    }else if(level<0){
        smn_gfx_rect(g,b.x+b.w/2-u(l,3),b.y+b.h/2,u(l,6),u(l,1),muted,220);
    }
}

static void date_widget(SMNGfx *g,Layout l,Rect r,int compact,
                        const struct tm *t,int opaque,int contrast)
{
    glass(g,r,u(l,24),opaque,contrast,0);
    char day[32]="--",date[32]="--";
    if(t){
        strftime(day,sizeof(day),compact?"%a,":"%a, %d %B",t);
        strftime(date,sizeof(date),"%d %B",t);
    }
    int x=r.x+u(l,19),y=r.y+u(l,16);
    int size=u(l,24);
    /* For the narrower personal card, keep long month names within bounds. */
    if(compact){
        label(g,day,x,y,size,0xF2F4FA);
        int sz=size;
        while(sz>u(l,12) && smn_font_width(&font,date,sz)>r.w-u(l,32))sz--;
        label(g,date,x,y+u(l,29),sz,0xF2F4FA);
        label(g,"Weather",x,r.y+r.h-u(l,70),u(l,18),0xB5C4DD);
        label(g,"Offline",x,r.y+r.h-u(l,44),u(l,25),0xEAF0FC);
    }else{
        int sz=size;
        while(sz>u(l,12) && smn_font_width(&font,day,sz)>r.w-u(l,32))sz--;
        label(g,day,x,y,sz,0xF2F4FA);
        label(g,"Weather offline",x,y+u(l,36),u(l,19),0xB5C4DD);
    }
}

static void mini_folder(SMNGfx *g,Layout l,int index,int opaque,int contrast)
{
    Rect r=folder_tile(l,index);
    glass(g,r,u(l,25),opaque,contrast,0);
    const int *ids=index?media_apps:everyday_apps;
    int count=index?4:6;
    int cols=index?2:3;
    for(int i=0;i<count;i++){
        Rect q={r.x+u(l,index?30:15)+u(l,43*(float)(i%cols)),
                r.y+u(l,20+47*(float)(i/cols)),u(l,35),u(l,35)};
        app(g,q,ids[i],0,l);
    }
}

static void bottom(SMNGfx *g,Layout l,SMNHomeView page,int opaque,int contrast)
{
    Rect d=dock_rect(l);
    glass(g,d,u(l,35),opaque,contrast,0);
    for(int i=0;i<4;i++)app(g,dock_icon(l,i),dock_apps[i],0,l);
    /* Two unobtrusive clickable page indicators. */
    int cy=d.y-u(l,19);
    for(int i=0;i<2;i++){
        int active=(i==0 && page==SMN_HOME_PERSONAL)||(i==1 && page==SMN_HOME_SIMPLE);
        smn_gfx_rounded_rect(g,l.ox+u(l,231+17*(float)i),cy,u(l,7),u(l,7),
                             u(l,4),active?0xE9EEFA:0x8A9BB7,active?255:110);
    }
    smn_gfx_rounded_rect(g,l.ox+u(l,208),l.h-u(l,29),u(l,68),u(l,4),u(l,2),0xFFFFFF,240);
}

int smn_home_render_view(SMNGfx *g,SMNHomeView view,int opaque,int contrast)
{
    if(!g || !g->canvas || g->width<240 || g->height<320 ||
       g->width>4096 || g->height>4096 ||
       view<SMN_HOME_PERSONAL || view>SMN_HOME_MEDIA)return -1;
    Layout l=layout(g->width,g->height);
    if(prepare(g,l)<0)return -1;
    size_t n=(size_t)g->width*(size_t)g->height;
    smn_gfx_reset_clip(g);
    time_t now=time(NULL);struct tm local;
    struct tm *t=localtime_r(&now,&local);
    char time_text[16]="--:--";
    if(t)strftime(time_text,sizeof(time_text),"%H:%M",t);
    int year=t?t->tm_year:-1, day=t?t->tm_yday:-1;
    if(year!=render_year || day!=render_day || opaque!=render_opaque ||
       contrast!=render_contrast) {
        free_scenes();
        render_year=year;render_day=day;render_opaque=opaque;render_contrast=contrast;
    }
    if(scenes[view]) {
        memcpy(g->canvas,scenes[view],n*sizeof(*wall));
        goto paint_status;
    }
    int is_folder=view==SMN_HOME_EVERYDAY || view==SMN_HOME_MEDIA;
    SMNHomeView page=is_folder?SMN_HOME_PERSONAL:view;
    if(scenes[page]) {
        memcpy(g->canvas,scenes[page],n*sizeof(*wall));
    } else {
        memcpy(g->canvas,wall,n*sizeof(*wall));
    if(page==SMN_HOME_SIMPLE){
        date_widget(g,l,rect(l,34,132,236,96),0,t,opaque,contrast);
        for(int i=0;i<4;i++)app(g,simple_icon(l,i),simple_apps[i],1,l);
    }else{
        Rect photo=rect(l,24,126,282,196);
        draw_image(g,&images[8],photo,u(l,20));
        date_widget(g,l,rect(l,325,126,140,196),1,t,opaque,contrast);
        mini_folder(g,l,0,opaque,contrast);mini_folder(g,l,1,opaque,contrast);
        app(g,standalone(l,0),3,0,l);app(g,standalone(l,1),7,0,l);
    }
    bottom(g,l,page,opaque,contrast);
    save_scene(page,g->canvas,n);
    }
    if(is_folder){
        if(opaque){
            /* Original sharp wallpaper, no duplicate Home content. */
            matte_backdrop(g);
        }else if(folder_back){
            memcpy(g->canvas,folder_back,n*sizeof(*folder_back));
        }else{
            if(blur_passes(g->canvas,g->canvas,g->width,g->height,u(l,20),3)<0)
                memcpy(g->canvas,soft_wall,n*sizeof(*wall));
            /* Keep the optical backdrop, soften high-contrast widget
               silhouettes and preserve the original Tide colors. */
            for(size_t i=0;i<n;i++)
                g->canvas[i]=blend(g->canvas[i],soft_wall[i],46U);
            smn_gfx_rect(g,0,0,g->width,g->height,0x080D19,84);
            if(n<=2097152U){
                folder_back=malloc(n*sizeof(*folder_back));
                if(folder_back)memcpy(folder_back,g->canvas,n*sizeof(*folder_back));
            }
        }
        Rect p=folder_panel(l);
        glass(g,p,u(l,36),opaque,contrast,1);
        label(g,view==SMN_HOME_EVERYDAY?"Everyday":"Media",
              p.x+u(l,30),p.y+u(l,24),u(l,34),0xF3F5FC);
        Rect close={p.x+p.w-u(l,62),p.y+u(l,21),u(l,40),u(l,40)};
        smn_gfx_rounded_rect(g,close.x,close.y,close.w,close.h,close.w/2,opaque?0x354256:0x536580,opaque?255:100);
        int a=u(l,13),b=u(l,27);
        smn_gfx_line(g,close.x+a,close.y+a,close.x+b,close.y+b,0xF4F7FF,255);
        smn_gfx_line(g,close.x+b,close.y+a,close.x+a,close.y+b,0xF4F7FF,255);
        const int *ids=view==SMN_HOME_EVERYDAY?everyday_apps:media_apps;
        int count=view==SMN_HOME_EVERYDAY?6:4;
        for(int i=0;i<count;i++)app(g,folder_icon(l,i),ids[i],1,l);
        smn_gfx_rounded_rect(g,l.ox+u(l,208),l.h-u(l,29),u(l,68),u(l,4),u(l,2),0xFFFFFF,240);
    }
    save_scene(view,g->canvas,n);
paint_status:
    if(status_bg)
        memcpy(status_bg,g->canvas,(size_t)g->width*(size_t)u(l,55)*sizeof(*status_bg));
    status(g,l,time_text);
    return 0;
}

/* Compact Control Center coordinates, used by both renderer and input. */
static Rect control_close(Layout l)
{
    return rect(l,409,19,48,48);
}

static Rect control_bottom(Layout l)
{
    Rect r=rect(l,185,0,114,42);
    r.y=l.h-u(l,49);
    return r;
}

static Rect control_quick(Layout l,int index)
{
    return rect(l,38+141*(float)index,400,126,157);
}

static Rect control_settings_row(Layout l)
{
    return rect(l,27,577,337,83);
}

static Rect control_lock_row(Layout l)
{
    return rect(l,374,577,83,83);
}

static void control_prepare_fonts(void)
{
    if(!control_regular.info &&
       smn_font_load(&control_regular,"/usr/share/smn/Manrope_400Regular.ttf")<0)
        (void)smn_font_load(&control_regular,"fonts/Manrope_400Regular.ttf");
    if(!control_bold.info &&
       smn_font_load(&control_bold,"/usr/share/smn/Manrope_700Bold.ttf")<0)
        (void)smn_font_load(&control_bold,"fonts/Manrope_700Bold.ttf");
}

static const SMNFont *control_typeface(int bold)
{
    if(bold && control_bold.info)return &control_bold;
    return control_regular.info?&control_regular:&font;
}

static void control_label(SMNGfx *g,const char *s,int x,int y,int size,uint32_t color)
{
    (void)smn_font_draw(g,control_typeface(0),s,x,y,size,color,255);
}

static void control_text(SMNGfx *g,Layout l,Rect r,const char *s,
                         int dx,int dy,int size,uint32_t color)
{
    int px=u(l,(float)size);
    while(px>u(l,10) && smn_font_width(control_typeface(0),s,px)>r.w-u(l,(float)(dx+10)))px--;
    control_label(g,s,r.x+u(l,(float)dx),r.y+u(l,(float)dy),px,color);
}

static void control_center_text(SMNGfx *g,const char *s,int x,int y,int size,uint32_t color)
{
    control_label(g,s,x-smn_font_width(control_typeface(0),s,size)/2,y,size,color);
}

/* Sample a snapshot of the pixels below a glass element. Snapshotting the
   rectangle avoids feedback when neighboring pixels have already been drawn. */
static uint32_t control_sample(const uint32_t *image,int w,int h,float x,float y)
{
    x=fminf((float)(w-1),fmaxf(0.0f,x));
    y=fminf((float)(h-1),fmaxf(0.0f,y));
    int ix=(int)x,iy=(int)y;
    int jx=clamp(ix+1,0,w-1),jy=clamp(iy+1,0,h-1);
    unsigned fx=(unsigned)((x-(float)ix)*255.0f+.5f);
    unsigned fy=(unsigned)((y-(float)iy)*255.0f+.5f);
    size_t row=(size_t)iy*(size_t)w,next=(size_t)jy*(size_t)w;
    return blend(blend(image[row+(size_t)ix],image[row+(size_t)jx],fx),
                 blend(image[next+(size_t)ix],image[next+(size_t)jx],fx),fy);
}

static void control_normal(Rect r,int radius,int x,int y,float *nx,float *ny)
{
    float dx=(float)x+.5f-((float)r.x+(float)r.w*.5f);
    float dy=(float)y+.5f-((float)r.y+(float)r.h*.5f);
    float qx=fabsf(dx)-((float)r.w*.5f-(float)radius);
    float qy=fabsf(dy)-((float)r.h*.5f-(float)radius);
    float ax=fmaxf(0.0f,qx),ay=fmaxf(0.0f,qy);
    if(ax==0.0f && ay==0.0f){
        ax=qx>=qy?1.0f:0.0f;
        ay=qx>=qy?0.0f:1.0f;
    }
    float length=sqrtf(ax*ax+ay*ay);
    *nx=copysignf(ax/length,dx);
    *ny=copysignf(ay/length,dy);
}

/* Curved glass bevel, with locally displaced backdrop samples and
   directional rim light. Only drawn when the panel needs refreshing. */
static void control_glass(SMNGfx *g,Rect r,int radius,int opacity,
                          int contrast,int active)
{
    if(opacity){matte_panel(g,r,radius,contrast,active);return;}
    Layout l=layout(g->width,g->height);
    int pad=u(l,26);
    int left=clamp(r.x-pad,0,g->width),top=clamp(r.y-pad,0,g->height);
    int right=clamp(r.x+r.w+pad,0,g->width);
    int bottom=clamp(r.y+r.h+pad,0,g->height);
    int bw=right-left,bh=bottom-top;
    uint32_t *backdrop=NULL;
    if(bw>0 && bh>0 &&
       (size_t)bw*(size_t)bh<=2097152U){
        backdrop=malloc((size_t)bw*(size_t)bh*sizeof(*backdrop));
        if(backdrop)
            for(int y=0;y<bh;y++)
                memcpy(backdrop+(size_t)y*(size_t)bw,
                       g->canvas+(size_t)(top+y)*(size_t)g->width+(size_t)left,
                       (size_t)bw*sizeof(*backdrop));
    }
    smn_gfx_rounded_rect(g,r.x,r.y+u(l,5),
                         r.w,r.h,radius,0x02040B,72);
    const float band=fmaxf(2.0f,13.0f*l.scale);
    for(int y=clamp(r.y,0,g->height);y<clamp(r.y+r.h,0,g->height);y++){
        float t=(float)(y-r.y)/(float)r.h;
        uint32_t tint=active?blend(0x6194E0,0x263B74,(unsigned)(t*255)):
                            blend(0x364968,0x101A2E,(unsigned)(t*255));
        for(int x=clamp(r.x,0,g->width);x<clamp(r.x+r.w,0,g->width);x++){
            float d=rounded_distance(r,radius,x,y);
            if(d>=.5f)continue;
            float depth=fmaxf(0.0f,-d);
            float edge=fmaxf(0.0f,1.0f-depth/band);
            size_t i=(size_t)y*(size_t)g->width+(size_t)x;
            uint32_t back=backdrop?backdrop[(size_t)(y-top)*(size_t)bw+(size_t)(x-left)]:g->canvas[i];
            float nx=0,ny=0,key=0,opposite=0;
            if(edge>0){
                control_normal(r,radius,x,y,&nx,&ny);
                key=fmaxf(0.0f,-.58f*nx-.81f*ny);
                opposite=fmaxf(0.0f,.58f*nx+.81f*ny);
                if(backdrop){
                    float displacement=21.0f*l.scale*edge*edge;
                    back=control_sample(backdrop,bw,bh,
                         (float)(x-left)-nx*displacement,
                         (float)(y-top)-ny*displacement);
                }
            }
            unsigned alpha=(unsigned)((active?178.0f:84.0f)*(1.0f-.46f*edge));
            uint32_t c=blend(back,tint,alpha);
            if(edge>0){
                /* Broad, very low-opacity edge reflection and thin rim;
                   favor the top-left light and a cool secondary reflection. */
                float rim=edge*edge;
                float wide=1.0f;
                c=blend(c,0x8FB8F7,(unsigned)(wide*rim*(14.0f+key*34.0f)));
                c=blend(c,0x7398E5,(unsigned)(wide*rim*opposite*20.0f));
                float lip=fmaxf(0.0f,1.0f-depth/fmaxf(.9f,1.7f*l.scale));
                float brightness=(contrast?112.0f:52.0f)+key*88.0f+opposite*30.0f;
                c=blend(c,0xDBE9FF,(unsigned)(lip*brightness));
                float inner=fmaxf(0.0f,1.0f-fabsf(depth-4.5f*l.scale)/fmaxf(1.0f,2.7f*l.scale));
                c=blend(c,0x040A18,(unsigned)(wide*inner*(11.0f+opposite*12.0f)));
            }
            smn_gfx_pixel(g,x,y,c,(uint8_t)(fminf(1.0f,.5f-d)*255.0f+.5f));
        }
    }
    free(backdrop);
}

void smn_home_draw_surface(SMNGfx *g,int x,int y,int w,int h,int radius,
                          int opaque,int contrast,int active)
{
    control_glass(g,(Rect){x,y,w,h},radius,opaque,contrast,active);
}

void smn_home_draw_status(SMNGfx *g,time_t now)
{
    if(!g || !g->canvas || !font.info)return;
    char clock[16]="--:--";struct tm local;
    if(localtime_r(&now,&local))strftime(clock,sizeof(clock),"%H:%M",&local);
    status(g,layout(g->width,g->height),clock);
}

/* Coverage antialiasing for small line glyphs. */
static void control_line(SMNGfx *g,float x0,float y0,float x1,float y1,
                         float thickness,uint32_t col)
{
    float vx=x1-x0,vy=y1-y0,den=vx*vx+vy*vy,rad=thickness*.5f;
    for(int y=(int)floorf(fminf(y0,y1)-rad-1);y<=(int)ceilf(fmaxf(y0,y1)+rad+1);y++){
        for(int x=(int)floorf(fminf(x0,x1)-rad-1);x<=(int)ceilf(fmaxf(x0,x1)+rad+1);x++){
            float px=(float)x+.5f-x0,py=(float)y+.5f-y0;
            float t=den>0?fminf(1.0f,fmaxf(0.0f,(px*vx+py*vy)/den)):0;
            float a=fminf(1.0f,.5f+rad-hypotf(px-t*vx,py-t*vy));
            if(a>0)smn_gfx_pixel(g,x,y,col,(uint8_t)(a*255.0f+.5f));
        }
    }
}

/* New circular padlock silhouette. Draw one signed-distance mask at
 * native resolution; the keyhole is a true transparent cutout, not
 * a blue painted mark. Shared by Lock screen and Control Center. */
static void lock_glyph(SMNGfx *g,Layout l,int cx,int cy,uint32_t color)
{
    const float s=l.scale;
    int half=u(l,19)+2;
    for(int yy=cy-half;yy<=cy+half;yy++)
        for(int xx=cx-half;xx<=cx+half;xx++){
            float x=((float)xx+.5f-(float)cx)/s;
            float y=((float)yy+.5f-(float)cy)/s;
            float body=hypotf(x,y-5.8f)-12.7f;
            /* Closed arch, smoothly continues into the round body. */
            float arc=fabsf(hypotf(x,y+8.0f)-8.4f)-1.85f;
            arc=fmaxf(arc,y+8.0f);
            float leg=fmaxf(fabsf(fabsf(x)-8.4f)-1.85f,
                            fmaxf(-8.1f-y,y+1.0f));
            float shape=fminf(body,fminf(arc,leg));
            float key=hypotf(x,y-3.7f)-2.7f;
            float stem=fmaxf(fabsf(x)-1.35f,fmaxf(3.7f-y,y-11.4f));
            shape=fmaxf(shape,-fminf(key,stem));
            float a=fminf(1.0f,.5f-shape*s);
            if(a>0.0f)smn_gfx_pixel(g,xx,yy,color,(uint8_t)(255.0f*a+.5f));
        }
}

static void control_glyph(SMNGfx *g,Layout l,int cx,int cy,int id,uint32_t color)
{
    int a=u(l,17);
    float x=(float)cx,y=(float)cy,s=l.scale,th=2.6f*s;
    if(id==0){
        /* Interlocking transparent surfaces. */
        Rect back={cx-u(l,17),cy-u(l,17),u(l,27),u(l,27)};
        Rect front={cx-u(l,8),cy-u(l,8),u(l,26),u(l,26)};
        status_shape(g,back,u(l,8),2.2f*s,color);
        status_shape(g,front,u(l,8),2.2f*s,color);
    }else if(id==1){
        for(int yy=cy-a-1;yy<=cy+a+1;yy++)for(int xx=cx-a-1;xx<=cx+a+1;xx++){
            float dx=(float)xx+.5f-x,dy=(float)yy+.5f-y;
            float d=hypotf(dx,dy),cov=fminf(.5f+(float)a-d,.5f+d-(float)a+th);
            if(dx<0)cov=.5f+(float)a-d;
            if(cov>0)smn_gfx_pixel(g,xx,yy,color,(uint8_t)(255*fminf(1.0f,cov)+.5f));
        }
    }else if(id==2){
        control_line(g,x-10*s,y-17*s,x-10*s,y+13*s,th,color);
        control_line(g,x-10*s,y-17*s,x+14*s,y+4*s,th,color);
        control_line(g,x+14*s,y+4*s,x+1*s,y+6*s,th,color);
        control_line(g,x+1*s,y+6*s,x-10*s,y+13*s,th,color);
        control_line(g,x+1*s,y+6*s,x+7*s,y+17*s,th,color);
    }else if(id==3){
        for(int yy=cy-u(l,23);yy<=cy+u(l,3);yy++)
            for(int xx=cx-u(l,24);xx<=cx+u(l,24);xx++){
                float dx=(float)xx+.5f-x,dy=(float)yy+.5f-y;
                float d=hypotf(dx,dy),angle=atan2f(fabsf(dx),-dy);
                float a2=.5f+2.1f*s-d;
                if(dy<0 && angle<.98f)
                    for(int z=0;z<3;z++){
                        float rr=(8.0f+7.0f*(float)z)*s;
                        a2=fmaxf(a2,fminf(.5f+1.3f*s-fabsf(d-rr),(.98f-angle)*rr));
                    }
                if(a2>0)smn_gfx_pixel(g,xx,yy,color,(uint8_t)(fminf(a2,1.0f)*255+.5f));
            }
    }else if(id==4){
        Rect outline={cx-u(l,21),cy-u(l,10),u(l,40),u(l,20)};
        status_shape(g,outline,u(l,6),2.0f*s,color);
        Rect cap={cx+u(l,22),cy-u(l,4),u(l,3),u(l,8)};
        status_shape(g,cap,u(l,1),0,color);
    }
}

static void control_quick_button(SMNGfx *g,Layout l,int i,int on,
                                int opaque,int contrast,const char *name,
                                const char *value)
{
    Rect hit=control_quick(l,i);
    int cx=hit.x+hit.w/2;
    Rect round={cx-u(l,47),hit.y+u(l,10),u(l,94),u(l,94)};
    control_glass(g,round,round.w/2,opaque,contrast,on);
    control_glyph(g,l,cx,round.y+round.h/2,i,on?0xF5F9FF:0xABBCD7);
    control_center_text(g,name,cx,hit.y+u(l,111),u(l,24),0xF1F4FB);
    control_center_text(g,value,cx,hit.y+u(l,140),u(l,18),
                        on?0xA8C8F6:0x8595B1);
}

static void control_connectivity(SMNGfx *g,Layout l,int opaque,int contrast,
                                 int online,int battery)
{
    Rect wifi=rect(l,27,225,207,149),power=rect(l,250,225,207,149);
    control_glass(g,wifi,u(l,28),opaque,contrast,0);
    control_glass(g,power,u(l,28),opaque,contrast,0);
    int x=wifi.x+u(l,39),y=wifi.y+u(l,45);
    control_glyph(g,l,x,y,3,online?0xB6D6FF:0xACBBD2);
    status_shape(g,(Rect){wifi.x+wifi.w-u(l,28),wifi.y+u(l,23),u(l,8),u(l,8)},
                 u(l,4),0,online?0x8ED9C7:0x64738C);
    control_text(g,l,wifi,"Wi-Fi",19,77,30,0xF3F5FC);
    control_text(g,l,wifi,online?"Connected":"Offline",19,114,21,0xACBCD4);
    int bx=power.x+u(l,40),by=power.y+u(l,35);
    control_glyph(g,l,bx,by,4,0xAFBDD5);
    if(battery>0){
        int width=u(l,31)*battery/100;
        if(width>0)status_shape(g,(Rect){bx-u(l,16),by-u(l,5),width,u(l,10)},
                                 clamp(width/2,1,u(l,3)),0,0xB5DBCA);
    }
    char level[16];
    if(battery>=0)snprintf(level,sizeof(level),"%d%%",battery);
    else snprintf(level,sizeof(level),"--%%");
    control_label(g,level,power.x+u(l,19),power.y+u(l,67),u(l,42),0xF3F5FC);
    control_text(g,l,power,battery>=0?"Battery":"Battery unknown",19,114,20,0xACBCD4);
}

static long memory_available_mb(void)
{
    FILE *f=fopen("/proc/meminfo","r");
    if(!f)return -1;
    char line[128];long kb=-1;
    while(fgets(line,sizeof(line),f)){
        if(sscanf(line,"MemAvailable: %ld",&kb)==1)break;
    }
    fclose(f);
    return kb>=0?kb/1024:-1;
}

static int data_mounted(void)
{
    FILE *f=fopen("/proc/mounts","r");
    if(!f)return 0;
    char line[1024],mountpoint[256];int found=0;
    while(fgets(line,sizeof(line),f)){
        if(sscanf(line,"%*s %255s",mountpoint)==1 &&
           !strcmp(mountpoint,"/mnt/data")){found=1;break;}
    }
    fclose(f);
    return found;
}

int smn_home_render_control(SMNGfx *g,SMNHomeView view,
                            const SMNSettingsState *settings,time_t now)
{
    if(!settings || !g || !g->canvas || g->width<240 || g->height<320 ||
       g->width>4096 || g->height>4096 ||
       view<SMN_HOME_PERSONAL || view>SMN_HOME_MEDIA)return -1;
    Layout l=layout(g->width,g->height);
    int opaque=settings->reduce_transparency,contrast=settings->high_contrast;
    int online=wifi_active(),battery=battery_level();
    size_t n=(size_t)g->width*(size_t)g->height;
    Rect system=rect(l,27,674,430,108);
    /* The backdrop is derived from the Home cache, which uses real time.
       Rebuild on orientation/resolution, day, view, theme or hardware-state changes.
       The clock, memory, storage and cursor button are still drawn live. */
    time_t actual=time(NULL);
    struct tm current;
    int date_ok=localtime_r(&actual,&current)!=NULL;
    int cached=control_base && control_view==view &&
        cached_w==g->width && cached_h==g->height &&
        date_ok && render_year==current.tm_year && render_day==current.tm_yday &&
        render_opaque==opaque && render_contrast==contrast &&
        control_wifi==online && control_battery==battery;
    if(cached){
        memcpy(g->canvas,control_base,n*sizeof(*control_base));
        smn_gfx_reset_clip(g);
    }else{
        if(smn_home_render_view(g,view,opaque,contrast)<0)return -1;
        control_prepare_fonts();
        if(!opaque){
            (void)blur(g->canvas,g->canvas,g->width,g->height,u(l,16));
            /* The Tide waves remain defined enough to visibly bend at the rim.
               Preserve the subdued Home colors, without readable background text. */

            for(size_t i=0;i<n;i++){
                uint32_t backdrop=blend(soft_wall[i],wall[i],70U);
                g->canvas[i]=blend(g->canvas[i],backdrop,165U);
            }
        }
        if(opaque)matte_backdrop(g);
        else smn_gfx_rect(g,0,0,g->width,g->height,0x060B17,42);
        Rect close=control_close(l);
        control_glass(g,close,close.w/2,opaque,contrast,0);
        float cx=(float)(close.x+close.w/2),cy=(float)(close.y+close.h/2),d=7*l.scale;
        control_line(g,cx-d,cy-d,cx+d,cy+d,1.9f*l.scale,0xCAD8ED);
        control_line(g,cx+d,cy-d,cx-d,cy+d,1.9f*l.scale,0xCAD8ED);

        Rect appearance=rect(l,27,392,430,174);
        control_glass(g,appearance,u(l,30),opaque,contrast,0);
        Rect settings_row=control_settings_row(l);
        control_glass(g,settings_row,u(l,26),opaque,contrast,0);
        app(g,(Rect){settings_row.x+u(l,17),settings_row.y+u(l,15),
                     u(l,53),u(l,53)},7,0,l);
        control_text(g,l,settings_row,"Settings",88,25,30,0xF2F5FC);
        float ax=(float)(settings_row.x+settings_row.w-u(l,27));
        float ay=(float)(settings_row.y+settings_row.h/2);
        control_line(g,ax-6*l.scale,ay-8*l.scale,ax+2*l.scale,ay,
                     2.0f*l.scale,0xACBBD5);
        control_line(g,ax+2*l.scale,ay,ax-6*l.scale,ay+8*l.scale,
                     2.0f*l.scale,0xACBBD5);

        Rect lock=control_lock_row(l);
        control_glass(g,lock,lock.w/2,opaque,contrast,0);
        int lx=lock.x+lock.w/2,ly=lock.y+lock.h/2;
        lock_glyph(g,l,lx,ly,contrast?0xFFFFFF:0xE4EFFF);


        control_glass(g,system,u(l,26),opaque,contrast,0);
        control_connectivity(g,l,opaque,contrast,online,battery);
        control_quick_button(g,l,0,!opaque,opaque,contrast,
                             "Glass",opaque?"Off":"On");
        control_quick_button(g,l,1,contrast,opaque,contrast,
                             "Contrast",contrast?"High":"Normal");
        if(n<=1048576U){
            if(!control_base)control_base=malloc(n*sizeof(*control_base));
            if(control_base){
                memcpy(control_base,g->canvas,n*sizeof(*control_base));
                control_view=view;
                control_wifi=online;
                control_battery=battery;
            }
        }
    }
    control_quick_button(g,l,2,settings->show_cursor,opaque,contrast,
                         "Cursor",settings->show_cursor?"On":"Off");

    char clock[16]="--:--",date[64]="";
    struct tm local;
    if(localtime_r(&now,&local)) {
        strftime(clock,sizeof(clock),"%H:%M",&local);
        strftime(date,sizeof(date),"%A, %d %B",&local);
    }
    control_label(g,"Control center",l.ox+u(l,28),u(l,29),u(l,25),0xBBC9E2);
    (void)smn_font_draw(g,control_typeface(1),clock,l.ox+u(l,24),u(l,61),u(l,101),0xF6F8FE,255);
    control_label(g,date,l.ox+u(l,29),u(l,171),u(l,27),0xC3CFE3);
    Rect left={system.x,system.y,system.w/2,system.h};
    Rect right={system.x+system.w/2,system.y,system.w-system.w/2,system.h};
    control_text(g,l,left,"Available RAM",20,17,20,0xA5B4CF);
    char mem[32];long mb=memory_available_mb();
    if(mb>=1024)snprintf(mem,sizeof(mem),"%.1f GB",(double)mb/1024.0);
    else if(mb>=0)snprintf(mem,sizeof(mem),"%ld MB",mb);
    else snprintf(mem,sizeof(mem),"Unavailable");
    control_text(g,l,left,mem,20,50,32,0xE5EEFD);
    smn_gfx_rect(g,system.x+system.w/2,system.y+u(l,22),u(l,1),u(l,64),0xA2B7D9,52);
    control_text(g,l,right,"Data storage",19,17,20,0xA5B4CF);
    int mounted=data_mounted();
    control_text(g,l,right,mounted?"Mounted":"Not mounted",19,50,28,
                 mounted?0xB0DCCD:0xC2CDE0);
    smn_gfx_rounded_rect(g,l.ox+u(l,208),l.h-u(l,29),u(l,68),u(l,4),
                         u(l,2),0xFFFFFF,240);
    return 0;
}

int smn_control_handle_tap(SMNSettingsState *settings,int width,int height,int x,int y)
{
    if(!settings || width<240 || height<320 || width>4096 || height>4096 ||
       x<0 || y<0 || x>=width || y>=height)return SMN_CONTROL_NONE;
    Layout l=layout(width,height);
    if(contains(control_close(l),x,y)||contains(control_bottom(l),x,y))
        return SMN_CONTROL_CLOSE;
    if(contains(control_quick(l,0),x,y))settings->reduce_transparency=!settings->reduce_transparency;
    else if(contains(control_quick(l,1),x,y))settings->high_contrast=!settings->high_contrast;
    else if(contains(control_quick(l,2),x,y))settings->show_cursor=!settings->show_cursor;
    else if(contains(control_settings_row(l),x,y))return SMN_CONTROL_SETTINGS;
    else if(contains(control_lock_row(l),x,y)){
        Rect r=control_lock_row(l);
        int dx=2*(x-r.x)+1-r.w,dy=2*(y-r.y)+1-r.h;
        int d=r.w<r.h?r.w:r.h;
        return dx*dx+dy*dy<=d*d?SMN_CONTROL_LOCK:SMN_CONTROL_NONE;
    }
    else return SMN_CONTROL_NONE;
    return SMN_CONTROL_CHANGED;
}

/* Crisp, optically shaded contours. Supersample the type, then derive
 * an inner distance field for a rounded, light-refracting glass bevel.
 * The finished glass region is cached until the clock/theme changes. */
static void distance_field(uint16_t *d,const uint8_t *alpha,int w,int h)
{
    const uint16_t far=16383;
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        size_t i=(size_t)y*(size_t)w+(size_t)x;
        d[i]=alpha[i]>127?far:0;
    }
    for(int y=1;y<h-1;y++)for(int x=1;x<w-1;x++){
        size_t i=(size_t)y*(size_t)w+(size_t)x;
        unsigned v=d[i],n=(unsigned)d[i-1]+3U;
        if(n<v)v=n;
        n=(unsigned)d[i-(size_t)w]+3U;if(n<v)v=n;
        n=(unsigned)d[i-(size_t)w-1]+4U;if(n<v)v=n;
        n=(unsigned)d[i-(size_t)w+1]+4U;if(n<v)v=n;
        d[i]=(uint16_t)v;
    }
    for(int y=h-2;y>0;y--)for(int x=w-2;x>0;x--){
        size_t i=(size_t)y*(size_t)w+(size_t)x;
        unsigned v=d[i],n=(unsigned)d[i+1]+3U;
        if(n<v)v=n;
        n=(unsigned)d[i+(size_t)w]+3U;if(n<v)v=n;
        n=(unsigned)d[i+(size_t)w-1]+4U;if(n<v)v=n;
        n=(unsigned)d[i+(size_t)w+1]+4U;if(n<v)v=n;
        d[i]=(uint16_t)v;
    }
}

static unsigned mask_at(const uint8_t *p,int w,int h,int x,int y)
{
    return x>=0 && y>=0 && x<w && y<h?p[(size_t)y*(size_t)w+(size_t)x]:0U;
}

static void glass_time(SMNGfx *g,Layout l,const char *clock,int solid)
{
    const SMNFont *face=control_typeface(1);
    int w=u(l,446),height=u(l,172),pad=u(l,10);
    int h=height+2*pad,dx=(g->width-w)/2,top=u(l,156)-pad;
    if(w<8 || height<4 || dx<0 || top<0 || top+h>g->height)return;
    if(clock_cache && clock_cache_solid==solid &&
       !strcmp(clock_cache_text,clock)){
        for(int y=0;y<h;y++)
            memcpy(g->canvas+(size_t)(top+y)*(size_t)g->width+(size_t)dx,
                   clock_cache+(size_t)y*(size_t)w,(size_t)w*4U);
        return;
    }
    free_clock_cache();
    int px=u(l,222)*2,sw=w*2;
    int width=smn_font_width(face,clock,px);
    int max_width=sw-u(l,16)*2;
    if(width>max_width)px=px*max_width/width;
    width=smn_font_width(face,clock,px);
    if(width<=0 || px<=0)return;
    int sh=px+8;
    SMNGfx mask={.width=sw,.height=sh};
    size_t n=(size_t)w*(size_t)h;
    mask.canvas=calloc((size_t)sw*(size_t)sh,4U);
    uint8_t *coverage=calloc(n,1);
    uint16_t *distance=malloc(n*sizeof(*distance));
    if(!mask.canvas || !coverage || !distance){
        free(mask.canvas);free(coverage);free(distance);
        (void)smn_font_draw(g,face,clock,(g->width-width/2)/2,
                           top+pad,px/2,0xEFF6FF,255);
        return;
    }
    smn_gfx_reset_clip(&mask);
    (void)smn_font_draw(&mask,face,clock,(sw-width)/2,0,px,0xFFFFFF,255);
    int first=sh,last=-1;
    for(int y=0;y<sh;y++)
        for(int x=0;x<sw;x++)
            if(mask.canvas[(size_t)y*(size_t)sw+(size_t)x]){
                if(first>y)first=y;
                last=y;break;
            }
    if(last<first){free(mask.canvas);free(coverage);free(distance);return;}
    /* Sample four subpixels from the 2x glyph mask. This preserves the
       anti-aliased edge after applying our slightly condensed proportions. */
    for(int y=0;y<height;y++){
        int y0=first+(int)(((int64_t)y*4+1)*(last-first+1)/(height*4));
        int y1=first+(int)(((int64_t)y*4+3)*(last-first+1)/(height*4));
        y0=clamp(y0,first,last);y1=clamp(y1,first,last);
        for(int x=1;x<w-1;x++){
            size_t a=(size_t)y0*(size_t)sw+(size_t)x*2U;
            size_t b=(size_t)y1*(size_t)sw+(size_t)x*2U;
            unsigned q=(mask.canvas[a]&255U)+(mask.canvas[a+1]&255U)+
                       (mask.canvas[b]&255U)+(mask.canvas[b+1]&255U);
            coverage[(size_t)(y+pad)*(size_t)w+(size_t)x]=(uint8_t)((q+2U)/4U);
        }
    }
    free(mask.canvas);
    /* The separator is part of our glass identity: two round lenses. */
    char hour[3]={clock[0],clock[1],0};
    int colon=((sw-width)/2+smn_font_width(face,hour,px))/2;
    int span=smn_font_width(face,":",px)/2;
    if(span>=6 && colon>0 && colon+span<w){
        for(int y=0;y<h;y++)
            memset(coverage+(size_t)y*(size_t)w+(size_t)colon,0,(size_t)span);
        float radius=fminf((float)span*.31f,(float)height*.073f);
        for(int j=0;j<2;j++){
            float cy=(float)pad+(float)height*(j==0?.39f:.73f);
            float cx=(float)colon+(float)span*.5f;
            for(int y=(int)(cy-radius-1);y<=(int)(cy+radius+1);y++)
                for(int x=colon;x<colon+span;x++){
                    if(y<0 || y>=h)continue;
                    float xx=(float)x+.5f-cx,yy=(float)y+.5f-cy;
                    float c=radius+.5f-sqrtf(xx*xx+yy*yy);
                    if(c>0.0f)
                        coverage[(size_t)y*(size_t)w+(size_t)x]=
                            (uint8_t)lroundf(fminf(c,1.0f)*255.0f);
                }
        }
    }
    distance_field(distance,coverage,w,h);
    int bevel=u(l,7)*3;
    if(bevel<6)bevel=6;
    int refract=u(l,9),shadow=u(l,2);
    if(shadow<1)shadow=1;
    clock_cache=malloc(n*4U);
    for(int y=0;y<h;y++){
        unsigned vertical=(unsigned)clamp((y-pad)*255/height,0,255);
        uint32_t tint=blend(0xD4E5FB,0xA2B9E9,vertical);
        size_t line=(size_t)(top+y)*(size_t)g->width+(size_t)dx;
        for(int x=0;x<w;x++){
            size_t i=(size_t)y*(size_t)w+(size_t)x;
            uint32_t base=wall[line+(size_t)x],final=base;
            unsigned cov=coverage[i];
            if(!solid){
                unsigned a=(mask_at(coverage,w,h,x-shadow,y-shadow)+
                    mask_at(coverage,w,h,x+shadow,y-shadow)+
                    mask_at(coverage,w,h,x,y-2*shadow)+
                    mask_at(coverage,w,h,x,y-shadow))/4U;
                final=blend(base,0x020713,a*72U/255U);
            }
            if(cov){
                uint32_t glass=0xF4F8FF;
                if(!solid){
                    int nx=0,ny=0;
                    if(x>1 && x<w-2 && y>1 && y<h-2){
                        size_t row=(size_t)w;
                        int gx=(int)distance[i+2]-(int)distance[i-2];
                        gx+=((int)distance[i+row+2]-(int)distance[i+row-2]);
                        gx+=((int)distance[i-row+2]-(int)distance[i-row-2]);
                        int gy=(int)distance[i+2*row]-(int)distance[i-2*row];
                        gy+=((int)distance[i+2*row+1]-(int)distance[i-2*row+1]);
                        gy+=((int)distance[i+2*row-1]-(int)distance[i-2*row-1]);
                        nx=clamp(gx/6,-6,6);ny=clamp(gy/6,-6,6);
                    }
                    int rim=clamp((bevel-(int)distance[i])*255/bevel,0,255);
                    int sx=clamp(dx+x+nx*refract*rim/(6*255),0,g->width-1);
                    int sy=clamp(top+y+ny*refract*rim/(6*255),0,g->height-1);
                    size_t q=(size_t)sy*(size_t)g->width+(size_t)sx;
                    uint32_t refracted=blend(wall[q],soft_wall[q],28U);
                    /* Transparent interior with warm, directional edge
                       lighting; keep the background legible through glass. */
                    glass=blend(refracted,tint,104U-vertical/7U);
                    int light=clamp(83+nx*6+ny*12,0,190);
                    int dark=clamp(-nx*3-ny*8,0,70);
                    glass=blend(glass,0x16233F,(unsigned)(dark*rim/255));
                    glass=blend(glass,0xF0F7FF,(unsigned)(light*rim/255));
                    if(distance[i]<=3)
                        glass=blend(glass,0xE4F0FF,(unsigned)clamp(88+ny*7+nx*3,36,160));
                }
                final=blend(final,glass,cov);
            }
            g->canvas[line+(size_t)x]=final;
            if(clock_cache)clock_cache[i]=final;
        }
    }
    snprintf(clock_cache_text,sizeof(clock_cache_text),"%s",clock);
    clock_cache_solid=solid;
    free(coverage);free(distance);
}

int smn_home_lock_gesture_top(const SMNGfx *g)
{
    if(!g || g->width<240 || g->height<320)return -1;
    return g->height-u(layout(g->width,g->height),135);
}

int smn_home_refresh_lock_gesture(SMNGfx *g,
                                 const SMNSettingsState *settings,int progress)
{
    if(!g || !g->canvas || !settings || !wall ||
       g->width!=cached_w || g->height!=cached_h)return -1;
    Layout l=layout(g->width,g->height);
    int top=smn_home_lock_gesture_top(g);
    if(top<0)return -1;
    size_t start=(size_t)top*(size_t)g->width;
    size_t count=(size_t)(g->height-top)*(size_t)g->width;
    memcpy(g->canvas+start,wall+start,count*sizeof(*wall));
    smn_gfx_reset_clip(g);
    int cx=g->width/2;
    progress=clamp(progress,0,100);
    int lift=u(l,0.29f*(float)progress);
    /* Keep the chevron inside the partial redraw region while dragging. */
    float arrow_y=(float)(l.h-u(l,91)-lift);
    float ax=(float)cx, half=6.5f*l.scale;
    uint32_t arrow=progress==100?0xB8E4FF:0xDCE8FF;
    control_line(g,ax-half,arrow_y+3.0f*l.scale,ax,arrow_y-3.0f*l.scale,
                 1.8f*l.scale,arrow);
    control_line(g,ax,arrow_y-3.0f*l.scale,ax+half,arrow_y+3.0f*l.scale,
                 1.8f*l.scale,arrow);
    control_line(g,ax,arrow_y-3.0f*l.scale,ax,arrow_y+7.0f*l.scale,
                 1.8f*l.scale,arrow);
    control_center_text(g,progress==100?"Release to open":"Swipe up to unlock",
                        cx,l.h-u(l,70)-lift,u(l,21),
                        settings->high_contrast?0xFFFFFF:0xDCE8FF);
    int bar=u(l,126+0.48f*(float)progress);
    smn_gfx_rounded_rect(g,cx-bar/2,l.h-u(l,25)-lift,bar,u(l,5),u(l,2.5f),
                         progress==100?0xB8E4FF:0xFFFFFF,245);
    return 0;
}

int smn_home_render_lock(SMNGfx *g,const SMNSettingsState *settings,
                         time_t now,int progress)
{
    if(!g || !g->canvas || !settings || g->width<240 || g->height<320 ||
       g->width>4096 || g->height>4096)return -1;
    Layout l=layout(g->width,g->height);
    if(prepare(g,l)<0)return -1;
    control_prepare_fonts();
    size_t n=(size_t)g->width*(size_t)g->height;
    memcpy(g->canvas,wall,n*sizeof(*wall));
    smn_gfx_reset_clip(g);
    status(g,l,"");
    int cx=g->width/2;
    Layout mini=l;
    mini.scale*=.72f;
    lock_glyph(g,mini,cx,u(l,64),0xEFF5FF);
    char clock[16]="--:--",date[64]="";
    struct tm local;
    if(localtime_r(&now,&local)){
        strftime(clock,sizeof(clock),"%H:%M",&local);
        strftime(date,sizeof(date),"%A, %d %B",&local);
    }
    control_center_text(g,date,cx,u(l,108),u(l,27),0xE3EDFF);
    glass_time(g,l,clock,settings->high_contrast || settings->reduce_transparency);
    return smn_home_refresh_lock_gesture(g,settings,progress);
}

int smn_home_status_height(const SMNGfx *g)
{
    if(!g || g->width<240 || g->height<320)return 0;
    return u(layout(g->width,g->height),55);
}

int smn_home_refresh_status(SMNGfx *g,time_t now)
{
    if(!g || !g->canvas || g->width!=cached_w || g->height!=cached_h)
        return -1;
    struct tm local;
    struct tm *t=localtime_r(&now,&local);
    if(!status_bg || !t || t->tm_year!=render_year || t->tm_yday!=render_day)
        return 1;
    Layout l=layout(g->width,g->height);
    memcpy(g->canvas,status_bg,(size_t)g->width*(size_t)u(l,55)*sizeof(*status_bg));
    smn_gfx_reset_clip(g);
    char clock[16];
    if(!strftime(clock,sizeof(clock),"%H:%M",t))return -1;
    status(g,l,clock);
    return 0;
}

int smn_home_prepare_app(SMNGfx *g)
{
    if(!g || !g->canvas || g->width<240 || g->height<320 ||
       g->width>4096 || g->height>4096)return -1;
    /* Independent app only needs the wallpaper and status font. Do not
       decode launcher icons or build Home's blurred scene caches. */
    if(!font.info && smn_font_load(&font,"/usr/share/smn/DejaVuSans.ttf")<0 &&
       smn_font_load(&font,"fonts/DejaVuSans.ttf")<0)return -1;
    if(wall && cached_w==g->width && cached_h==g->height)return 0;
    free(wall);free(soft_wall);wall=NULL;soft_wall=NULL;
    free_scenes();free_clock_cache();free(status_bg);status_bg=NULL;
    render_year=-1;render_day=-1;render_opaque=-1;render_contrast=-1;
    size_t n=(size_t)g->width*(size_t)g->height;
    wall=malloc(n*sizeof(*wall));
    if(!wall)return -1;
    Image bg={0};
    if(image_load(&bg,"/usr/share/smn/wallpaper.ppm","smn-wallpaper.ppm")==0){
        scale_wallpaper(wall,g->width,g->height,&bg);
        free(bg.rgb);
    }else for(size_t i=0;i<n;i++)wall[i]=0x0B1424;
    cached_w=g->width;cached_h=g->height;
    return 0;
}

const uint32_t *smn_home_wallpaper(const SMNGfx *g)
{
    return g && g->width==cached_w && g->height==cached_h?wall:NULL;
}

int smn_home_render(SMNGfx *g)
{
    return smn_home_render_view(g,SMN_HOME_PERSONAL,0,0);
}

int smn_home_hit_test_view(int width,int height,int x,int y,SMNHomeView view)
{
    if(width<240 || height<320 || width>4096 || height>4096 ||
       x<0 || y<0 || x>=width || y>=height ||
       view<SMN_HOME_PERSONAL || view>SMN_HOME_MEDIA)return -1;
    Layout l=layout(width,height);
    if(y<u(l,55) && x>=l.ox+u(l,295) && x<l.ox+u(l,484))
        return SMN_HOME_OPEN_CONTROL;
    if(view==SMN_HOME_EVERYDAY || view==SMN_HOME_MEDIA){
        Rect panel=folder_panel(l);
        Rect close={panel.x+panel.w-u(l,62),panel.y+u(l,21),u(l,40),u(l,40)};
        if(contains(close,x,y)||!contains(panel,x,y))return SMN_HOME_CLOSE_FOLDER;
        const int *ids=view==SMN_HOME_EVERYDAY?everyday_apps:media_apps;
        int count=view==SMN_HOME_EVERYDAY?6:4;
        for(int i=0;i<count;i++){
            Rect r=folder_icon(l,i);r.h+=u(l,26);
            if(contains(r,x,y))return ids[i];
        }
        return -1;
    }
    Rect d=dock_rect(l);
    for(int i=0;i<4;i++)if(contains(dock_icon(l,i),x,y))return dock_apps[i];
    Rect page=rect(l,209,0,33,29);page.y=d.y-u(l,30);
    if(contains(page,x,y))return SMN_HOME_PAGE_PERSONAL;
    page.x+=u(l,33);
    if(contains(page,x,y))return SMN_HOME_PAGE_SIMPLE;
    if(view==SMN_HOME_SIMPLE){
        for(int i=0;i<4;i++){
            Rect r=simple_icon(l,i);r.h+=u(l,27);
            if(contains(r,x,y))return simple_apps[i];
        }
    }else{
        if(contains(folder_tile(l,0),x,y))return SMN_HOME_OPEN_EVERYDAY;
        if(contains(folder_tile(l,1),x,y))return SMN_HOME_OPEN_MEDIA;
        if(contains(standalone(l,0),x,y))return 3;
        if(contains(standalone(l,1),x,y))return 7;
    }
    return -1;
}

int smn_home_hit_test(int width,int height,int x,int y)
{
    return smn_home_hit_test_view(width,height,x,y,SMN_HOME_PERSONAL);
}
