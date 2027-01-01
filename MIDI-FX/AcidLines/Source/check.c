#include <assert.h>
#include <stdio.h>
#include "acidlines/acidlines.c"
int main(void){
 State s;
 mp_init_info info={.sample_rate=48000};
 init(&s,&info);
 mp_transport t={.scale_mask=0xab5,.beats_per_sample=1./24000,.playing=1};
 float p[32]={0};
 mp_note_evt in[2]={{.type=MP_NOTE_ON,.velocity=100,.note=60,.channel=2},
                    {.type=MP_NOTE_OFF,.note=60,.channel=2,.offset=10}},out[32];
 mp_note_block b={.transport=&t,.params=p,.in=in,.out=out,.out_max=32};
 #define RUN(inputs,len) do{b.in_count=inputs;b.frames=len;b.out_count=0;process(&s,&b);}while(0)
 p[27]=5;p[29]=1;p[31]=1;
 for(int vel=1;vel<=127;vel++)for(int pct=0;pct<=100;pct++)for(int accent=0;accent<=1;accent++){
  reset(&s);
  p[24]=p[25]=p[26]=1;p[8]=2;p[16]=accent;p[31]=pct/100.f;
  in[0].velocity=vel;RUN(1,1);
  unsigned expected=vel+(accent?((127-vel)*pct+50)/100:0);
  assert(b.out_count==1 && out[0].velocity==expected);
 }
 in[0].velocity=100;p[31]=.6f;
 for(int i=0;i<8;i++){p[i]=i;p[8+i]=i%4;p[16+i]=i%2;}
 for(int x=0;x<=8;x++)for(int y=0;y<=8;y++)for(int z=0;z<=8;z++){
  reset(&s);p[24]=x;p[25]=y;p[26]=z;
  unsigned seen[3]={0};
  for(int j=0;j<24;j++){
   RUN(!j,6000);
   int index[3];
   for(int r=0;r<3;r++){
    int len=(int)p[24+r];
    index[r]=len?j%len:s.order[r][j%8];
    if(!len){
     assert(index[r]>=0 && index[r]<8);
     seen[r]|=1u<<index[r];
     if(j%8==7){assert(seen[r]==255);seen[r]=0;}
    }
   }
   int gate=index[1]%4;
   assert(b.out_count==(gate?2:0));
   if(gate){
    assert(out[0].note==60u+index[0] && out[0].velocity==(index[2]%2?116:100));
    assert(out[0].offset==0 && out[1].offset==1500u*gate && out[1].type==MP_NOTE_OFF);
   }
  }
 }
 for(int root=0;root<12;root++){
  t.key_root=root;
  for(int n=0;n<128;n++)for(int d=-24;d<=24;d++){
   int m=pitch(&t,n,d,1);
   assert(m<0 || m>127 || mp_note_in_key(&t,m));
   assert(pitch(&t,n,d,0)==n+d);
  }
 }
 t.key_root=0;
 assert(pitch(&t,61,0,1)==60 && pitch(&t,61,24,1)==84);
 reset(&s);p[8]=4;p[9]=2;p[28]=1;RUN(2,9001);
 assert(b.out_count==4 && out[1].note==61 && out[1].offset==6000);
 assert(out[2].note==60 && out[2].offset==6240 && out[3].offset==9000);
 reset(&s);p[1]=0;RUN(2,9001);
 assert(b.out_count==2 && out[1].offset==9000);
 reset(&s);p[9]=0;RUN(2,6001);
 assert(b.out_count==2 && out[1].offset==6000);
 reset(&s);RUN(2,12);t.playing=0;RUN(0,20);
 assert(b.out_count==1 && !s.count && !s.active);
 reset(&s);RUN(2,12);p[28]=0;RUN(0,20);
 assert(b.out_count==1 && !s.count);
 for(int r=0;r<=1;r++){
  reset(&s);p[29]=r;p[8]=p[9]=2;p[1]=2;p[30]=1;
  in[0].note=60;RUN(1,4000);in[0].note=63;RUN(1,2100);
  assert(b.out_count==1 && out[0].offset==(r?0:2000) && out[0].note==(r?62:65));
 }
 reset(&s);p[24]=p[25]=p[26]=0;p[29]=1;
 RUN(1,1);
 unsigned seed=s.rng[0];
 assert(seed && seed!=s.rng[1] && seed!=s.rng[2]);
 RUN(1,1);
 assert(s.pos[0]==1 && s.rng[0]!=seed);
 seed=s.rng[0];p[29]=0;RUN(1,6000);
 assert(s.pos[0]==2 && s.rng[0]==seed);
 assert(next_step(&s,0,3)==0);
 next_step(&s,0,0);
 assert(s.pos[0]==1 && s.rng[0]!=seed);
 puts("AcidLines checks passed");
}
