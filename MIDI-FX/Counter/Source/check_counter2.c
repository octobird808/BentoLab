#include <assert.h>
#include "counter2/counter2.c"
int main(void){
 State s;
 mp_transport t={.scale_mask=0xab5,.beats_per_sample=1./24000,.playing=1};
 float p[32]={5,8,3,1,1,1,1,.6f,0,16,0,1,0,7,0,1};
 mp_note_evt in[]={{.type=MP_NOTE_ON,.velocity=100,.note=60},{.offset=10,.type=MP_NOTE_OFF,.note=60}};
 mp_note_evt out[32];
 mp_note_block b={.transport=&t,.params=p,.in=in,.in_count=2,.out=out,.out_max=32,.frames=48001};
 reset(&s);process(&s,&b);
 assert(b.out_count==7 && out[0].velocity==60 && out[2].velocity==100 && out[4].velocity==60);
 assert(out[1].offset==18000 && out[2].offset==18000 && out[4].offset==36000 && out[6].offset==48000);
 in[0].note=65;b.frames=12;b.out_count=0;process(&s,&b);
 assert(out[0].type==MP_NOTE_OFF && out[1].note==65);
 t.playing=0;b.in_count=0;b.out_count=0;process(&s,&b);
 assert(b.out_count==1 && out[0].type==MP_NOTE_OFF && !s.nh);
 in[0].note=60;b.in_count=1;p[1]=p[2]=1;b.frames=6000;
 for(int i=0;i<16;i++)p[16+i]=i;
 for(int dir=0;dir<2;dir++){
  reset(&s);p[10]=dir;
  for(int j=0;j<33;j++){
   b.in_count=!j;b.out_count=0;process(&s,&b);
   assert(out[b.out_count-1].note==60+(dir?15-j%16:j%16));
  }
 }
 b.in_count=1;b.frames=1;p[10]=0;p[16]=-7;p[15]=.5f;p[14]=3;
 reset(&s);b.out_count=0;process(&s,&b);assert(out[0].note==92);
 p[11]=0;b.out_count=0;process(&s,&b);assert(out[1].note==97);
 p[11]=1;p[8]=1;p[16]=24;p[14]=-3;b.out_count=0;process(&s,&b);assert(out[1].note==36);
 p[15]=0;p[14]=0;p[12]=1;p[13]=1;
 for(int i=0;i<500;i++){
  b.out_count=0;process(&s,&b);assert(out[1].note==59||out[1].note==62);
 }
 p[13]=0;b.out_count=0;process(&s,&b);assert(out[1].note==60);
 b.in_count=2;b.frames=11;b.out_count=0;process(&s,&b);assert(s.nh);
 p[4]=0;b.in_count=0;b.out_count=0;process(&s,&b);assert(!s.nh&&!s.np);
 for(int n=1;n<=32;n++)for(int k=1;k<=32;k++){
  reset(&s);p[1]=n;p[2]=k;t.beats_per_sample=.025;b.frames=10;
  int hits=0;
  for(int j=0;j<n;j++){
   b.in_count=!j;b.out_count=0;process(&s,&b);
   for(unsigned a=0;a<b.out_count;a++)hits+=out[a].type==MP_NOTE_ON;
  }
  assert(hits==(k>n?n:k));
 }
}
