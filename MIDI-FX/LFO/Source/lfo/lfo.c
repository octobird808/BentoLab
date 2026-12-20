#include "1010music_plugin.h"

static const char *const divs[]={"1/4.","1/4","1/8.","1/8","1/16.","1/16","1/32.","1/32"};
static const float lengths[]={1.5f,1,.75f,.5f,.375f,.25f,.1875f,.125f};
static const char *const modes[]={"Semitone","Scale"};
#include "1010music_math.h"
static const char *const toggle[]={"Off","On"};
static const char *const waves[]={"Rev Saw","Saw","Triangle","Pos Tri","Sine","Pos Sine","Square","Pos Square","Random"};
static const char *const clocks[]={"Synced","Free"};
static const char *const rates[]={"8 bars","4 bars","2 bars","1 bar","1/2","1/2 T","1/4","1/4 T","1/8","1/8 T","1/16","1/16 T","1/32","1/32 T","1/64"};
static const double bars[]={8,4,2,1,.5,1./3,.25,1./6,.125,1./12,.0625,1./24,.03125,1./48,.015625};
static const char *const *const choices[16]={divs,0,0,0,toggle,0,0,0,modes,waves,0,clocks,rates,0,toggle,0};
#define P(k,l,a,b,d,u) {k,l,a,b,d,mp_unit_##u,mp_curve_linear}
static const mp_param_desc params[]={
 P("division","Division",0,7,5,choice), P("steps","Steps",1,32,8,int),
 P("beats","Beats",1,32,5,int), P("decay","Decay",0,1,.65f,percent),
 P("hold","Hold",0,1,0,choice), P("accents","Accents",0,32,2,int),
 P("offset","Offset",0,31,0,int), P("low","Low Vel",0,1,.6f,percent),
 P("mode","P.Mode",0,1,0,choice), P("wave","Wave",0,8,4,choice),
 P("depth","Depth",-24,24,7,int), P("clock","Tempo",0,1,0,choice),
 P("sync","SyncRate",0,14,3,choice), P("free","Free Hz",.02f,2,1,hz),
 P("reset","Reset",0,1,1,choice), P("random","Random",0,1,0,percent)
};
typedef struct {
 mp_note_evt input;
 unsigned active,down,sounding,note,step,hit,running;
 double phase,wait,gate;
 float sampleRate,noise;
 mp_rand shape,extra;
} State;
static void reset(void *v){
 State *s=v;
 float rate=s->sampleRate;
 *s=(State){.sampleRate=rate};
 mp_rand_seed(&s->shape,45399);
 mp_rand_seed(&s->extra,78523);
 s->noise=mp_rand_bipolar(&s->shape);
}
static void init(void *v,const mp_init_info *info){
 ((State*)v)->sampleRate=info->sample_rate;
 reset(v);
}
static int rounded(float x){return (int)(x+(x<0?-.5f:.5f));}
static int pitch(const mp_transport *t,int n,int delta,int scale){
 if(!scale)return n+delta;
 int sign=delta<0?-1:1;
 while(delta){
  n+=sign;
  if(n<0||n>127)break;
  if(!(t->scale_mask&4095)||mp_note_in_key(t,n))delta-=sign;
 }
 return n;
}
static float wave(unsigned shape,float x,float noise){
 float tri=1-4*fabsf(x-.5f);
 switch(shape){
 case 0:return 1-2*x;
 case 1:return 2*x-1;
 case 2:return tri;
 case 3:return .5f*(tri+1);
 case 4:return mp_sinf(x*6.2831853f);
 case 5:return .5f+.5f*mp_sinf(x*6.2831853f);
 case 6:return x<.5f?1:-1;
 case 7:return x<.5f?1:0;
 default:return noise;
 }
}
static void stop(State *s,mp_note_block *b,unsigned at){
 if(s->sounding && mp_note_out(b,at,MP_NOTE_OFF,s->input.channel,s->note,0,s->input.flags))
  s->sounding=0;
}
static void trigger(State *s,mp_note_block *b,unsigned at){
 const float *p=b->params;
 unsigned n=rounded(p[1]),k=rounded(p[2]),a=rounded(p[5]);
 if(k>n)k=n;
 if(a>k)a=k;
 unsigned gap=1;
 while(((s->step+gap)*k)%n>=k)gap++;
 s->step=(s->step+gap)%n;
 s->wait+=gap;
 s->gate=p[3]>=1?100:s->wait*(double)p[3];
 unsigned index=(s->hit+k-rounded(p[6])%k)%k;
 s->hit=(s->hit+1)%k;
 unsigned vel=s->input.velocity;
 if((index*a)%k>=a)vel=rounded((float)vel*p[7]);
 int scale=p[8]>=.5f,limit=scale?14:24;
 int depth=rounded(p[10]);
 if(depth>limit)depth=limit;
 if(depth< -limit)depth=-limit;
 int delta=rounded((float)depth*wave(rounded(p[9]),(float)s->phase,s->noise));
 if(mp_rand_unit(&s->extra)<p[15]){
  int span=rounded(p[15]*(float)limit);
  int d=1+(int)mp_rand_below(&s->extra,span>0?(unsigned)span:1);
  delta+=mp_rand_below(&s->extra,2)?d:-d;
 }
 int note=pitch(b->transport,s->input.note,delta,scale);
 stop(s,b,at);
 if(!s->sounding && vel && note>=0 && note<=127 && b->out_count+1<b->out_max){
  s->note=note;
  s->sounding=mp_note_out(b,at,MP_NOTE_ON,s->input.channel,note,vel,s->input.flags);
 }
}
static void process(void *v,mp_note_block *b){
 State *s=v;
 const float *p=b->params;
 const mp_transport *t=b->transport;
 int hold=p[4]>=.5f;
 double grid=t->beats_per_sample/(double)lengths[rounded(p[0])];
 unsigned meter=t->beats_per_bar?t->beats_per_bar:4;
 // Round real Hz to whole hundredths, including modulated values.
 int centihz=rounded(p[13]*100.f);
 if(centihz<2)centihz=2;
 if(centihz>200)centihz=200;
 double speed=p[11]>=.5f?(double)centihz/(100.0*(double)s->sampleRate):
  t->beats_per_sample/(bars[rounded(p[12])]*meter);
 if((s->running && !t->playing)||(!hold && !s->down)){
  stop(s,b,0);
  s->active=s->down=0;
 }
 s->running=t->playing;
 unsigned ix=0;
 for(unsigned at=0;at<b->frames;at++){
  while(ix<b->in_count && b->in[ix].offset==at){
   mp_note_evt e=b->in[ix++];
   if(e.type==MP_NOTE_ON){
    stop(s,b,at);
    s->input=e;s->active=s->down=1;
    s->step=s->hit=0;s->wait=0;
    if(p[14]>=.5f){
     s->phase=0;
     s->noise=mp_rand_bipolar(&s->shape);
    }
   }else if(e.note==s->input.note && e.channel==s->input.channel){
    s->down=0;
    if(!hold){s->active=0;stop(s,b,at);}
   }
  }
  if(s->active){
   if(s->wait<=grid*.5)trigger(s,b,at);
   else if(s->sounding && s->gate<=grid*.5)stop(s,b,at);
   s->wait-=grid;s->gate-=grid;
  }
  s->phase+=speed;
  if(s->phase>=1-1e-10){
   s->phase-=1;
   if(s->phase<0)s->phase=0;
   s->noise=mp_rand_bipolar(&s->shape);
  }
 }
}
const mp_note_desc lfo_desc={
 MP_ABI_VERSION,"local.midilab.euclideanlfo","Euclidean LFO",MP_VERSION(1,1,0),
 16,params,sizeof(State),init,reset,process,choices,"Octobird",MP_CATEGORY_ARPEGGIATOR,
 {0,0,0,0},MP_CC_PASS,0,MP_MIDI_PASS
};
MP_NOTE_ENTRY(lfo_desc);
