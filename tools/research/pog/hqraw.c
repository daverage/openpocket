/* raw float32 mono 44.1 kHz in -> POLY OCTAVE HQ (type, params) alone -> raw float32 out
   usage: hqraw in.raw out.raw type dry oct-1 oct+1 range oct-2 [p5] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "px_dsp.h"
static void tune_env(void){ const char *v=getenv("POG"); if(!v) return; char buf[512]; strncpy(buf,v,511); buf[511]=0;
  for(char *t=strtok(buf,","); t; t=strtok(0,",")){ char k[32]; float f; if(sscanf(t,"%31[^=]=%f",k,&f)!=2) continue;
#define T(n) if(!strcmp(k,#n)) px_pog_tune.n=f;
    T(h1)T(h3)T(h4)T(tr)T(tr_fc)T(up_hp)T(up_pres_f)T(up_pres_db)T(dn_hp)T(dn_peak_f)T(dn_peak_db)T(dn_peak_q)T(trim_db)T(hx)T(dn_sq)T(dn_trim_db) } }
static px_engine e;
int main(int argc,char**argv){
  px_preset_t p; px_preset_factory(&p,51); for(int b=0;b<PX_NBLK;b++) p.on[b]=0;
  int type=atoi(argv[3]); p.on[PX_B_PITCH]=1; p.type[PX_B_PITCH]=type; px_type_defaults(PX_B_PITCH,type,p.p[PX_B_PITCH]);
  for(int k=0;k<5 && 4+k<argc;k++) p.p[PX_B_PITCH][k]=atoi(argv[4+k]);
  tune_env(); px_engine_init(&e,44100.f); px_engine_set(&e,&p);
  FILE*fi=fopen(argv[1],"rb"),*fo=fopen(argv[2],"wb"); float in[64],out[64]; size_t n;
  while((n=fread(in,4,64,fi))>0){ for(size_t k=n;k<64;k++) in[k]=0; px_engine_process(&e,in,out,64); fwrite(out,4,n,fo);} fclose(fo); return 0;}
