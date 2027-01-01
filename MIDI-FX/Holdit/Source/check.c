#include <assert.h>
#include <stdio.h>
#include "holdit/holdit.c"
int main(void){
 State s;
 mp_init_info info={.sample_rate=48000};
 init(&s,&info);
 mp_transport t={.playing=1,.beats_per_sample=1./24000,.beats_per_bar=4};
 float p[]={0,5,500,0,0};
 mp_note_evt in[10],out[32];
 for(int i=0;i<10;i++)in[i]=(mp_note_evt){.type=MP_NOTE_ON,.channel=1,.note=60+i,.velocity=95,.flags=MP_NOTE_PERFORMED};
 mp_note_block b={.transport=&t,.params=p,.in=in,.out=out,.out_max=32};
 #define RUN(n,f) do{b.frames=f;b.in_count=n;b.out_count=0;process(&s,&b);}while(0)
 assert(sizeof limits/sizeof limits[0]==6);
 for(int i=1;i<6;i++)assert(limits[i][0]==48+i+1 && !limits[i][1]);
 for(unsigned cap=1;cap<=6;cap++){
  reset(&s);p[3]=cap-1;
  RUN(10,128);
  assert(b.out_count==cap && s.count==cap && out[0].note==70-cap);
  assert(out[0].velocity==95 && out[0].flags==MP_NOTE_PERFORMED);
  RUN(1,128);
  assert(b.out_count==2 && out[0].type==MP_NOTE_OFF && out[0].note==70-cap);
  RUN(1,128);
  assert(b.out_count==2 && out[0].note==60 && out[1].note==60);
  in[0].type=MP_NOTE_OFF;RUN(1,128);assert(!b.out_count && s.count==cap);
  in[0].type=MP_NOTE_ON;p[4]=1;RUN(1,128);
  assert(!s.count && b.out_count==cap);
  RUN(1,128);assert(!b.out_count);
  p[4]=0;RUN(cap,128);t.playing=0;RUN(0,128);
  assert(!s.count && b.out_count==cap);
  t.playing=1;
 }
 p[3]=6;RUN(7,128);assert(s.count==6);p[3]=0;RUN(0,128);
 assert(b.out_count==5 && s.voices[0].event.note==66);
 p[0]=1;in[0].offset=17;
 const int lengths[]={3000,6000,12000,24000,48000,96000,192000,288000,384000};
 for(int i=0;i<9;i++){
  reset(&s);p[1]=i;
  RUN(1,128);assert(b.out_count==1 && out[0].offset==17);
  for(int j=128;j<=lengths[i]+17;j+=128){
   RUN(0,128);
   if(j+128<=lengths[i]+17)assert(!b.out_count);
   else assert(b.out_count==1 && out[0].offset==lengths[i]+17-j && out[0].type==MP_NOTE_OFF);
  }
  assert(!s.count);
 }
 in[0].offset=0;p[1]=5;t.beats_per_bar=3;
 RUN(1,24000);t.beats_per_sample=1./12000;RUN(0,24001);
 assert(b.out_count==1 && out[0].offset==24000);
 p[0]=2;
 int times[]={10,500,10000};
 for(int i=0;i<3;i++){
  p[2]=times[i];RUN(1,48*times[i]);
  assert(b.out_count==1 && s.count==1);
  RUN(0,128);assert(b.out_count==1 && out[0].offset==0 && !s.count);
 }
 p[3]=5;b.out_max=4;RUN(7,128);assert(s.count==2);
 p[4]=1;RUN(0,128);assert(!s.count && b.out_count==2);
 puts("Holdit timing, voice limits, retrigger, panic, stop and capacity checks passed.");
}
