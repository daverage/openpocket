#include <stdio.h>
#include <math.h>
#include "wp10/px_tdshift.h"
static double run(int w0){ static td_t t; td_opt_t o; td_defaults(&o);
 o.W = 2048; o.L = 768; o.cl = 512; o.js = 4; o.omax = 1200; o.herm = 1; o.refine = 1; o.onset = 1; o.onth = 20.0f; o.mode = 2; o.aa = 1;
 o.dsoft = 700; o.lmin = 250; o.cthr = 0.85f; o.rehold = 128; o.ucl = 512; o.ujs = 4; o.ucs = 8; o.uomax = 1200; o.ulead = 256; o.uL = 384;
 td_init(&t,0.0,&o); td_set_ratio(&t, powf(2.f,-2/12.f));
 double err=0; int N=44100*2; float y[88200]; for(long i=0;i<(long)w0;i++) td_sample(&t, 0.3f*sinf(2*3.14159265f*220.f*(i%44100)/44100.f));
 for(int i=0;i<N;i++){ y[i]=td_sample(&t, 0.3f*sinf(2*3.14159265f*220.f*i/44100.f)); }
 /* energy of high-freq error: first difference squared vs signal */
 for(int i=44100;i<N-1;i++){ float d2=y[i+1]-2*y[i]+(y[i-1]); err+=d2*d2;} return err; }
int main(){ int ws[]={0,1<<24,1<<25}; for(int k=0;k<3;k++) printf("w0=%d  d2energy=%g\n",ws[k],run(ws[k])); }