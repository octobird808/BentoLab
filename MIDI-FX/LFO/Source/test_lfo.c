#include <assert.h>
#include "lfo/lfo.c"
int main(void){
 State s;
 mp_init_info info={.sample_rate=48000};
 init(&s,&info);
 mp_transport t={.scale_mask=0xab5,.beats_per_sample=1./24000,.playing=1};
 float p[]={5,8,3,1,1,1,1,.6f,1,4,7,0,4,1,1,0};
 mp_note_evt in[]={{.type=MP_NOTE_ON,.velocity=100,.note=60},{.offset=10,.type=MP_NOTE_OFF,.note=60}};
 mp_note_evt out[32];
 mp_note_block b={.transport=&t,.params=p,.in=in,.in_count=2,.out=out,.out_max=32,.frames=48001};
 process(&s,&b);
 assert(b.out_count==7 && out[0].velocity==60 && out[2].velocity==100 && out[4].velocity==60);
 assert(out[0].note==60 && out[2].offset==18000 && out[2].note==69 && out[4].note==48 && out[6].note==60);
 in[0].note=65;b.frames=12;b.out_count=0;process(&s,&b);
 assert(out[0].type==MP_NOTE_OFF && out[1].note==65 && s.down);
 t.playing=0;b.in_count=0;b.out_count=0;process(&s,&b);
 assert(b.out_count==1 && out[0].type==MP_NOTE_OFF && !s.active);
 reset(&s);p[11]=1;p[13]=2;p[14]=0;b.frames=6000;process(&s,&b);
 assert(fabs(s.phase-.25)<1e-8);
 b.in_count=1;b.out_count=0;process(&s,&b);assert(out[0].note==77);
 p[14]=1;b.out_count=0;process(&s,&b);assert(out[1].note==65);
 in[1].note=65;b.in_count=2;b.out_count=0;process(&s,&b);assert(!s.down && s.active);
 p[4]=0;b.in_count=0;b.out_count=0;process(&s,&b);assert(!s.active&&!s.sounding);
 for(int i=0;i<9;i++)for(int j=0;j<100;j++){
  float y=wave(i,j*.01f,-.2f);assert(y>=-1.0001f&&y<=1.0001f);
  if(i==3||i==5||i==7)assert(y>=0);
 }
 p[4]=1;p[15]=.5f;p[10]=0;p[8]=0;
 int changed=0;
 for(int i=0;i<10000;i++){
  b.in_count=1;b.frames=1;b.out_count=0;process(&s,&b);
  assert(s.note>=53 && s.note<=77);changed+=s.note!=65;
 }
 assert(changed>4700 && changed<5300);
 b.in_count=0;b.frames=12000;p[11]=1;
 for(int h=2;h<=200;h++){
  reset(&s);p[13]=((float)h+.4f)/100.f;
  process(&s,&b);assert(fabs(s.phase-h/400.0)<1e-9);
 }
 for(int h=2;h<=200;h+=198){
  reset(&s);p[13]=h/100.f;
  for(int j=0;j<400/h;j++)process(&s,&b);
  assert(s.phase<1e-8||s.phase>1-1e-8);
 }
}
