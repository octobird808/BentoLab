// Euclidean Counter 2.0.0 | Octobird
#include "1010music_plugin.h"

static const char *const divs[]={"1/4.","1/4","1/8.","1/8","1/16.","1/16","1/32.","1/32"};
static const float lengths[]={1.5f,1,.75f,.5f,.375f,.25f,.1875f,.125f};
static const char *const modes[]={"Semitone","Scale"};
static const char *const dirs[]={"Forward","Backward","Random"};
static const char *const switches[]={"Off","On"};
static const char *const *const choices[32]={divs,0,0,0,switches,0,0,0,modes,0,dirs,switches};
#define P(k,l,a,b,d,u) {k,l,a,b,d,mp_unit_##u,mp_curve_linear}
#define T(n) P("pitch"#n,"Step "#n,-24,24,0,int)
static const mp_param_desc params[]={
 P("division","Division",0,7,5,choice), P("steps","Steps",1,32,8,int),
 P("beats","Beats",1,32,3,int), P("decay","Decay",0,1,.5f,percent),
 P("hold","Hold",0,1,0,choice), P("accents","Accents",0,32,0,int),
 P("offset","Offset",0,31,0,int), P("low","Low Vel",0,1,1,percent),
 P("mode","P.Mode",0,1,0,choice), P("count","P.Steps",1,16,4,int),
 P("direction","Dir",0,2,0,choice), P("retrig","Retrig",0,1,1,choice),
 P("chance","Rnd Chnc",0,1,0,percent), P("range","RndPitch",0,24,7,int),
 P("octave","Octave",-3,3,0,int), P("depth","P.Depth",0,1,1,percent),
 T(1),T(2),T(3),T(4),T(5),T(6),T(7),T(8),
 T(9),T(10),T(11),T(12),T(13),T(14),T(15),T(16)
};

typedef struct {
 mp_note_evt held[8],playing[8];
 unsigned hit,running,extra;
 unsigned nh,np,step,count,rng;
 double phase,gate;
} State;

static void reset(void *v){ *(State*)v=(State){.rng=1234567,.extra=994371}; }
static void init(void *v,const mp_init_info *info){ (void)info; reset(v); }
static int rounded(float x){return (int)(x+(x<0?-.5f:.5f));}
static int pitch(const mp_transport *t,int n,int delta,int scale){
 if(!scale)return n+delta;

 int sign=delta<0?-1:1;
 while(delta){
  n+=sign;
  if(n< -36||n>163)break;
  if(!(t->scale_mask&4095)||mp_note_in_key(t,(unsigned)(n+48)%12))delta-=sign;
 }
 return n;
}
static void stop(State *s,mp_note_block *b,unsigned at){
 while(s->np){
  mp_note_evt e=s->playing[s->np-1];
  if(!mp_note_out(b,at,MP_NOTE_OFF,e.channel,e.note,0,e.flags))break;
  s->np--;
 }
 s->gate=0;
}
static unsigned draw(unsigned *seed){
 unsigned r=*seed;
 r^=r<<13; r^=r>>17; r^=r<<5;
 return *seed=r;
}
static void trigger(State *s,mp_note_block *b,unsigned at){
 const float *p=b->params;
 unsigned n=rounded(p[1]),k=rounded(p[2]);
 if(k>n)k=n;
 // Distance to the next Euclidean pulse, measured in grid steps.
 unsigned gap=1;
 while(((s->step+gap)*k)%n>=k)gap++;
 s->step=(s->step+gap)%n;
 s->phase+=gap;
 stop(s,b,at);
 unsigned m=rounded(p[9]),i=s->count%m;
 if(rounded(p[10])==1)i=m-1-i;
 if(rounded(p[10])==2)i=draw(&s->rng)%m;
 s->count=(s->count+1)%m;
 // Accents wrap with the rhythm. The pitch counter wraps independently.
 unsigned accents=rounded(p[5]);
 unsigned pos=(s->hit+k-rounded(p[6])%k)%k;
 int strong=accents>=k || (pos*accents)%k<accents;
 s->hit=(s->hit+1)%k;
 int scale=p[8]>=.5f,limit=scale?14:24;
 int step=rounded(p[16+i]),span=rounded(p[13]);
 if(step>limit)step=limit;
 if(step< -limit)step=-limit;
 if(span>limit)span=limit;
 int delta=rounded((float)step*p[15]);
 if(span && (float)(draw(&s->extra)>>8)*0x1p-24f<p[12]){
  int d=1+(int)(draw(&s->extra)%(unsigned)span);
  delta+=(draw(&s->extra)&1)?d:-d;
 }
 if(s->np)return;
 s->gate=p[3]>=1?1000:s->phase*(double)p[3];
 for(unsigned j=0;j<s->nh;j++){
  mp_note_evt e=s->held[j];
  if(!strong)e.velocity=rounded((float)e.velocity*p[7]);
  if(!e.velocity)continue;
  e.reserved=e.note;
  int note=pitch(b->transport,e.note,delta,scale)+12*rounded(p[14]);
  if(note<0||note>127)continue;
  unsigned a=0;
  while(a<s->np && (s->playing[a].note!=note||s->playing[a].channel!=e.channel))a++;
  if(a<s->np)continue;
  e.note=note;
  if(b->out_count+s->np+2<=b->out_max && mp_note_out(b,at,MP_NOTE_ON,e.channel,e.note,e.velocity,e.flags))
   s->playing[s->np++]=e;
 }
}
static void process(void *v,mp_note_block *b){
 State *s=v;
 double inc=b->transport->beats_per_sample/(double)lengths[rounded(b->params[0])];
 unsigned ix=0;
 int hold=b->params[4]>=.5f;
 if(s->running && !b->transport->playing){
  stop(s,b,0);
  s->nh=0;
 }
 s->running=b->transport->playing;
 // In held inputs reserved marks physical release. In outputs it stores the source note.
 if(!hold){
  for(unsigned j=s->nh;j>0;j--){
   if(s->held[j-1].reserved){
    stop(s,b,0);
    s->held[j-1]=s->held[--s->nh];
   }
  }
 }
 for(unsigned at=0;at<b->frames;at++){
  int start=0;
  while(ix<b->in_count && b->in[ix].offset==at){
   mp_note_evt e=b->in[ix++];
   if(hold && !start && e.type==MP_NOTE_ON){
    stop(s,b,at);
    s->nh=0;
   }
   unsigned j=0;
   while(j<s->nh && (s->held[j].note!=e.note||s->held[j].channel!=e.channel))j++;
   if(j<s->nh){
    if(hold && e.type==MP_NOTE_OFF){s->held[j].reserved=1;continue;}
    s->held[j]=s->held[--s->nh];
    for(unsigned a=0;a<s->np;a++){
     if(s->playing[a].channel==e.channel && s->playing[a].reserved==e.note){
      mp_note_evt old=s->playing[a];
      if(mp_note_out(b,at,MP_NOTE_OFF,old.channel,old.note,0,old.flags))
       s->playing[a]=s->playing[--s->np];
      break;
     }
    }
   }
   if(e.type==MP_NOTE_ON && s->nh<8){
    e.reserved=0;
    s->held[s->nh++]=e;
    start=1;
   }
  }
  if(!s->nh){if(s->np)stop(s,b,at);continue;}
  if(start){
   s->phase=0;s->step=s->hit=0;
   if(b->params[11]>=.5f)s->count=0;
  }
  if(s->phase<=inc*0.5)trigger(s,b,at);
  else if(s->np && s->gate<=inc*0.5)stop(s,b,at);
  s->phase-=inc;
  s->gate-=inc;
 }
}
const mp_note_desc counter_desc={
 MP_ABI_VERSION,"local.midilab.euclideancounter","Euclidean Counter",MP_VERSION(2,0,0),
 32,params,sizeof(State),init,reset,process,choices,"Octobird",MP_CATEGORY_ARPEGGIATOR,
 {0,0,0,0},MP_CC_PASS,0,MP_MIDI_PASS
};
MP_NOTE_ENTRY(counter_desc);
