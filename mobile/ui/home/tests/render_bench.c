#define _POSIX_C_SOURCE 200809L
#include "smn-home.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
static double ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return 1e3*t.tv_sec+t.tv_nsec/1e6;}
#define BENCH(tag,N,expr) do{double a=ms(); for(int i=0;i<N;i++){assert((expr)==0);}printf("%s %.3f ms\n",tag,(ms()-a)/N);}while(0)
int main(void){
SMNGfx g={.width=536,.height=960,.fd=-1}; g.canvas=calloc(536*960,4);SMNSettingsState s={.show_cursor=1};time_t now=time(NULL);
smn_home_render_lock(&g,&s,now,0);
BENCH("Lock",30,smn_home_render_lock(&g,&s,now+i*60,0));
BENCH("Drag",100,smn_home_refresh_lock_gesture(&g,&s,i%21*5));
smn_home_render(&g);
BENCH("Home",100,smn_home_render(&g));
BENCH("Control",12,smn_home_render_control(&g,0,&s,now));
BENCH("Settings",20,smn_settings_render(&g,&s));
smn_settings_release_fonts();smn_home_destroy();free(g.canvas);}
