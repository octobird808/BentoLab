// Holdit 1.1.0 | Octobird
#include "1010music_plugin.h"

static const char *const modes[]={"Legato","Sync","Time"};
static const char *const times[]={"1/32","1/16","1/8","1/4","1/2","1/1","2/1","3/1","4/1"};
static const float bars[]={.03125f,.0625f,.125f,.25f,.5f,1,2,3,4};
static const char *const limits[]={"Mono","2","3","4","5","6"};
static const char *const *const choices[]={modes,times,0,limits,0};
static const mp_param_desc params[]={
 {"mode","Mode",0,2,0,mp_unit_choice,mp_curve_linear},
 {"sync","SyncTime",0,8,5,mp_unit_choice,mp_curve_linear},
 {"time","Time",10,10000,500,mp_unit_ms,mp_curve_exp},
 {"poly","Poly",0,5,0,mp_unit_choice,mp_curve_linear},
 {"panic","Panic",0,1,0,mp_unit_button,mp_curve_linear}
};

typedef struct {
 mp_note_evt event;
 int mode;
 double left;
} Voice;
typedef struct {
 Voice voices[6]; // oldest first
 unsigned count,playing;
 float rate;
} State;

static void reset(void *v){
 State *s=v;
 *s=(State){.rate=s->rate};
}
static void init(void *v,const mp_init_info *info){
 *(State*)v=(State){.rate=info->sample_rate};
}
static int same(mp_note_evt a,mp_note_evt b){
 return a.note==b.note && a.channel==b.channel;
}
static int release(State *s,mp_note_block *b,unsigned i,unsigned at){
 mp_note_evt e=s->voices[i].event;
 if(!mp_note_out(b,at,MP_NOTE_OFF,e.channel,e.note,0,e.flags))return 0;
 --s->count;
 for(;i<s->count;i++)s->voices[i]=s->voices[i+1];
 return 1;
}
static int attack(mp_note_evt e){return e.type==MP_NOTE_ON && e.velocity;}

// Select the last distinct keys before emitting anything. Bento sorts offs
// before ons at equal offsets, so a zero-length voice could otherwise stick.
static void chord(State *s,mp_note_block *b,unsigned first,unsigned end,unsigned limit){
 mp_note_evt keys[6];
 unsigned n=0,at=b->in[first].offset;
 while(end>first && n<limit){
  mp_note_evt e=b->in[--end];
  if(!attack(e))continue;
  unsigned j=0;
  while(j<n && !same(keys[j],e))j++;
  if(j==n)keys[n++]=e;
 }
 if(!n)return;
 // Reserve an off for every live key, including new ones.
 while(n && b->out_count+s->count+2*n>b->out_max)n--;
 if(!n)return;
 for(unsigned i=s->count;i>0;i--){
  for(unsigned j=0;j<n;j++)if(same(s->voices[i-1].event,keys[j])){
   if(!release(s,b,i-1,at))return;
   break;
  }
 }
 while(s->count+n>limit)if(!release(s,b,0,at))return;
 const float *p=b->params;
 int mode=(int)(p[0]+.5f);
 unsigned meter=b->transport->beats_per_bar;
 double duration=mode==1?(double)bars[(int)(p[1]+.5f)]*(meter?meter:4):
                           (double)p[2]*(double)s->rate/1000.;
 while(n){
  mp_note_evt e=keys[--n];
  if(mp_note_out(b,at,MP_NOTE_ON,e.channel,e.note,e.velocity,e.flags))
   s->voices[s->count++]=(Voice){e,mode,duration};
 }
}
static void process(void *v,mp_note_block *b){
 State *s=v;
 unsigned limit=1+(unsigned)(b->params[3]+.5f);
 if(limit>6)limit=6; // Legacy 1.0.0 index 6 allowed seven voices.
 int clear=b->params[4]>=.5f || (s->playing && !b->transport->playing);
 s->playing=b->transport->playing;
 while(s->count>(clear?0:limit))if(!release(s,b,0,0))return;
 if(clear)return;
 double beat=b->transport->beats_per_sample;
 unsigned ix=0;
 for(unsigned at=0;at<b->frames;at++){
  for(unsigned i=s->count;i>0;i--){
   Voice *q=&s->voices[i-1];
   if(q->mode && q->left<=(q->mode==1?beat:1.)*.5)
    if(!release(s,b,i-1,at))return;
  }
  unsigned first=ix;
  while(ix<b->in_count && b->in[ix].offset==at)ix++;
  if(first!=ix)chord(s,b,first,ix,limit);
  for(unsigned i=0;i<s->count;i++){
   Voice *q=&s->voices[i];
   if(q->mode)q->left-=q->mode==1?beat:1.;
  }
 }
}
const mp_note_desc holdit_desc={
 MP_ABI_VERSION,"local.octobird.holdit","Holdit",MP_VERSION(1,1,0),
 5,params,sizeof(State),init,reset,process,choices,"Octobird",MP_CATEGORY_ARPEGGIATOR,
 {0,0,0,0},MP_CC_PASS,0,MP_MIDI_PASS
};
MP_NOTE_ENTRY(holdit_desc);
