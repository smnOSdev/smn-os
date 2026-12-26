#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

static int W, H;
static uint32_t *canvas;

static const uint8_t font[26][7] = {
 {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30},
 {14,17,16,16,16,17,14}, {30,17,17,17,17,17,30},
 {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
 {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17},
 {14,4,4,4,4,4,14}, {7,2,2,2,18,18,12},
 {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
 {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17},
 {14,17,17,17,17,17,14}, {30,17,17,30,16,16,16},
 {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
 {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4},
 {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4},
 {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
 {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31}
};

static void pixel(int x, int y, int r, int g, int b, int a)
{
    if (x < 0 || y < 0 || x >= W || y >= H) return;

    uint32_t *p = &canvas[y * W + x];
    uint32_t old = *p;

    int rr = (old >> 16) & 255;
    int gg = (old >> 8) & 255;
    int bb = old & 255;

    rr = (r*a + rr*(255-a))/255;
    gg = (g*a + gg*(255-a))/255;
    bb = (b*a + bb*(255-a))/255;

    *p = ((uint32_t)rr << 16) | ((uint32_t)gg << 8) | bb;
}

static void rounded_rect(int x0, int y0, int w, int h,
                         int radius, int r, int g, int b,
                         int alpha)
{
    for (int y = y0; y < y0+h; y++) {
        for (int x = x0; x < x0+w; x++) {
            float qx = fabsf(x-(x0+w/2.0f))-(w/2.0f-radius);
            float qy = fabsf(y-(y0+h/2.0f))-(h/2.0f-radius);

            float dx = fmaxf(qx, 0);
            float dy = fmaxf(qy, 0);

            float d = sqrtf(dx*dx+dy*dy)+fminf(fmaxf(qx,qy),0)-radius;

            if (d <= 0) {
                int a = d > -2 ? 190 : alpha;
                pixel(x,y,r,g,b,a);
            }
        }
    }
}

static void draw_text(const char *s, int x, int y, int scale,
                      int r, int g, int b)
{
    for (; *s; s++, x += 6*scale) {
        if (*s == ' ') continue;
        if (*s < 'A' || *s > 'Z') continue;

        const uint8_t *glyph = font[*s-'A'];

        for (int row=0; row<7; row++) {
            for (int col=0; col<5; col++) {
                if (glyph[row] & (1 << (4-col))) {
                    for (int sy=0; sy<scale; sy++)
                        for (int sx=0; sx<scale; sx++)
                            pixel(x+col*scale+sx,
                                  y+row*scale+sy,r,g,b,255);
                }
            }
        }
    }
}

static void centered_text(const char *s, int y, int scale,
                          int r, int g, int b)
{
    int width = (int)strlen(s)*6*scale-scale;
    draw_text(s,(W-width)/2,y,scale,r,g,b);
}

static uint32_t pack_channel(unsigned value, struct fb_bitfield field)
{
    if (!field.length) return 0;
    uint64_t max = (1ULL << field.length)-1;
    return (uint32_t)(((value*max)/255) << field.offset);
}

int main(void)
{
    int fd = open("/dev/fb0",O_RDWR);
    if (fd < 0) {
        perror("open /dev/fb0");
        return 1;
    }

    struct fb_var_screeninfo v;
    struct fb_fix_screeninfo f;

    if (ioctl(fd,FBIOGET_VSCREENINFO,&v) ||
        ioctl(fd,FBIOGET_FSCREENINFO,&f)) {
        perror("framebuffer ioctl");
        close(fd);
        return 1;
    }

    W = v.xres;
    H = v.yres;

    if (v.bits_per_pixel != 32 || W <= 0 || H <= 0 ||
        f.line_length < (uint32_t)(W*4)) {
        fprintf(stderr,"Unsupported framebuffer format\n");
        close(fd);
        return 1;
    }

    size_t length = f.smem_len;
    if (!length) length = (size_t)f.line_length*v.yres_virtual;

    unsigned char *fb = mmap(NULL,length,PROT_READ|PROT_WRITE,
                             MAP_SHARED,fd,0);
    if (fb == MAP_FAILED) {
        perror("mmap framebuffer");
        close(fd);
        return 1;
    }

    canvas = calloc((size_t)W*H,sizeof(uint32_t));
    if (!canvas) {
        perror("canvas");
        munmap(fb,length);
        close(fd);
        return 1;
    }

    /* Deep navy background with soft blue and violet light. */
    for (int y=0; y<H; y++) {
        for (int x=0; x<W; x++) {
            float nx=(float)x/W, ny=(float)y/H;
            float blue=expf(-((nx-.18f)*(nx-.18f)*8+
                               (ny-.62f)*(ny-.62f)*9));
            float violet=expf(-((nx-.85f)*(nx-.85f)*9+
                                 (ny-.45f)*(ny-.45f)*8));

            int r=5+(int)(42*violet);
            int g=7+(int)(22*blue);
            int b=22+(int)(95*blue+85*violet);
            pixel(x,y,r,g,b,255);
        }
    }

    /* Soft flowing liquid-light ribbons. */
    for (int x=0; x<W; x++) {
        float t=(float)x/W;
        float y1=H*.56f+32*sinf(t*7.0f)+13*sinf(t*19.0f);
        float y2=H*.67f+24*sinf(t*8.0f+1.8f);

        for (int d=-20; d<=20; d++) {
            int a=(int)(125*expf(-(float)(d*d)/100));
            pixel(x,(int)y1+d,45,130,255,a);
            pixel(x,(int)y2+d,155,75,255,a/2);
        }
    }

    /* Glass panel and delicate border. */
    int card_w=W*82/100;
    int card_x=(W-card_w)/2;
    int card_y=H*62/100;
    int card_h=H*25/100;

    rounded_rect(card_x-5,card_y-5,card_w+10,card_h+10,
                 22,50,80,180,45);
    rounded_rect(card_x,card_y,card_w,card_h,
                 20,110,135,210,45);

    centered_text("SMN",H*19/100,9,225,235,255);
    centered_text("MOBILE",H*38/100,4,150,185,255);
    centered_text("LIQUID EXPERIENCE",H*51/100,2,190,205,255);

    centered_text("WELCOME",card_y+17,3,245,248,255);
    centered_text("SYSTEM READY",card_y+53,2,175,195,255);

    rounded_rect(card_x+card_w/5,card_y+card_h-22,
                 card_w*3/5,5,3,65,90,145,100);
    rounded_rect(card_x+card_w/5,card_y+card_h-22,
                 card_w*2/5,5,3,115,145,255,240);

    /* Convert the canvas to the framebuffer's actual pixel layout. */
    for (int y=0; y<H; y++) {
        for (int x=0; x<W; x++) {
            uint32_t c=canvas[y*W+x];
            uint32_t p=pack_channel((c>>16)&255,v.red) |
                       pack_channel((c>>8)&255,v.green) |
                       pack_channel(c&255,v.blue) |
                       pack_channel(255,v.transp);

            size_t offset=(size_t)(y+v.yoffset)*f.line_length+
                          (size_t)(x+v.xoffset)*4;

            if (offset+4 <= length)
                memcpy(fb+offset,&p,4);
        }
    }

    if (msync(fb, length, MS_SYNC) == -1) {
        perror("msync framebuffer");
    } else {
        puts("Framebuffer sync: OK");
    }


    printf("SMN splash rendered: %dx%d, 32-bit framebuffer\n",W,H);

    free(canvas);
    munmap(fb,length);
    close(fd);
    return 0;
}
