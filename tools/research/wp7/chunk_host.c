/* SPDX-License-Identifier: GPL-3.0-only
 * WP7 host proxy: per-call (64-frame) cost distribution of px_engine_process, all factory presets.
 * Host time is not the pedal's time and the host clock is coarse (a call is 1-8 us here): only the SHAPE is used (even/odd balance), and it is weak evidence;
 * the pedal's own per-service figures come from E3 (tools/research/e3/e3dump.mjs). Build: cc -O2 -Iengine tools/research/wp7/chunk_host.c engine/px_dsp.c -lm */
#include "px_dsp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static uint64_t now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return (uint64_t)t.tv_sec*1000000000ull+t.tv_nsec; }
static int cmp(const void*a,const void*b){ double x=*(const double*)a,y=*(const double*)b; return x<y?-1:x>y; }
static float sig(unsigned n){ /* plucked saw + fifth, walking notes (as OP_TESTSIG) */
    static const float HZ[8]={82.4f,110.f,146.8f,196.f,246.9f,329.6f,196.f,110.f};
    static float ph[2],env; static unsigned k;
    if(n%17640u==0){ k=(n/17640u)&7u; env=0.25f; }
    float f=HZ[k]/44100.f; ph[0]+=f; if(ph[0]>=1)ph[0]-=1; ph[1]+=f*1.4983f; if(ph[1]>=1)ph[1]-=1;
    env*=0.99995f; return env*((2*ph[0]-1)+0.6f*(2*ph[1]-1)); }
int main(int argc,char**argv){
    int secs=argc>1?atoi(argv[1]):20; unsigned N=(unsigned)secs*44100u/64u; 
    static px_engine e; double *t=malloc(sizeof(double)*N);
    printf("%-3s %-16s %8s %6s %6s %6s %7s %7s %7s\n","#","preset","mean_us","p99/m","p999/m","max/m","odd/ev","pairmax/m","hostvar");
    for(int pi=0;pi<px_preset_count();pi++){
        px_engine_init(&e,44100.f); px_preset_t p; px_preset_factory(&p,pi); px_engine_set(&e,&p);
        float in[64],out[64]; unsigned n=0;
        for(unsigned c=0;c<N;c++){ for(int i=0;i<64;i++) in[i]=sig(n++);
            uint64_t a=now(); px_engine_process(&e,in,out,64); t[c]=(double)(now()-a)/1000.0; }
        unsigned skip=200; /* warm-up */
        double sum=0,se=0,so=0,pm=0; unsigned ne=0,no=0; 
        for(unsigned c=skip;c<N;c++){ sum+=t[c]; if(c&1){so+=t[c];no++;} else {se+=t[c];ne++;} }
        double mean=sum/(N-skip);
        double *s=malloc(sizeof(double)*(N-skip)); memcpy(s,t+skip,sizeof(double)*(N-skip)); qsort(s,N-skip,sizeof(double),cmp);
        for(unsigned c=skip&~1u;c+1<N;c+=2){ double q=t[c]+t[c+1]; if(q>pm)pm=q; }
        printf("%-3d %-16s %8.1f %6.2f %6.2f %6.2f %7.2f %7.2f\n",pi+1,p.name,mean,s[(size_t)((N-skip)*0.99)]/mean,s[(size_t)((N-skip)*0.999)]/mean,s[N-skip-1]/mean,(so/no)/(se/ne),pm/(2*mean));
        free(s);
    }
    return 0; }
