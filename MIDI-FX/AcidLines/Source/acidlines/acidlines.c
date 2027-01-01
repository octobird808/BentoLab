// AcidLines 1.2.0 | Octobird
#include "1010music_plugin.h"

static const char *const divs[]={"1/4.","1/4","1/8.","1/8","1/16.","1/16","1/32.","1/32"};
static const float beats[]={1.5f,1,.75f,.5f,.375f,.25f,.1875f,.125f};
static const char *const modes[]={"Semitone","Scale"};
static const char *const switches[]={"Off","On"};
static const char *const gates[]={"Rest","25%","50%","75%","Tie"};
static const char *const lengths[]={"Random","1","2","3","4","5","6","7","8"};
#define EIGHT(x) x,x,x,x,x,x,x,x
static const char *const *const choices[32]={
 EIGHT(0),EIGHT(gates),EIGHT(switches),lengths,lengths,lengths,divs,switches,switches,modes,0
};
#define P(k,l,a,b,d,u) {k,l,a,b,d,mp_unit_##u,mp_curve_linear}
#define ROW(f) f(1),f(2),f(3),f(4),f(5),f(6),f(7),f(8)
#define T(n) P("pitch"#n,"Pitch "#n,-24,24,0,int)
#define G(n) P("gate"#n,"Gate "#n,0,4,2,choice)
#define A(n) P("accent"#n,"Accent "#n,0,1,0,choice)
static const mp_param_desc params[]={
 ROW(T),ROW(G),ROW(A),
 P("psteps","P.Steps",0,8,8,choice),P("gsteps","G.Steps",0,8,8,choice),
 P("asteps","A.Steps",0,8,8,choice),P("division","Division",0,7,5,choice),
 P("hold","Hold",0,1,0,choice),P("retrig","Retrig",0,1,1,choice),
 P("mode","P.Mode",0,1,0,choice),P("accent_amt","Accent",0,1,1,percent)
};

typedef struct {
 mp_note_evt keys[16],current,tail;
 int count,released,running,pos[3],active,overlap,tie,delay,slide;
 unsigned rng[3];
 unsigned char order[3][8],random_mode[3];
 double next,off;
} State;
static void reset(void *v){
 State *s=v;
 *s=(State){.slide=s->slide};
}
static void init(void *v,const mp_init_info *info){
 *(State*)v=(State){.slide=(int)(info->sample_rate*.005f+.5f)};
}
static int rnd(float x){return (int)(x+(x<0?-.5f:.5f));}
static int pitch(const mp_transport *t,int n,int d,int scale){
 if(!scale)return n+d;
 if(d>14)d=14;
 if(d< -14)d=-14;
 if(!(t->scale_mask&4095))return n+d;
 // Quantize the tonic first, including zero intervals.
 for(int i=0;i<12;i++){
  if(n>=i && mp_note_in_key(t,n-i)){n-=i;break;}
  if(n+i<=127 && mp_note_in_key(t,n+i)){n+=i;break;}
 }
 int dir=d<0?-1:1;
 while(d){
  n+=dir;
  if(n<0 || n>127)break;
  if(mp_note_in_key(t,n))d-=dir;
 }
 return n;
}
static void release_note(mp_note_block *b,unsigned at,mp_note_evt e,int *live){
 if(*live && mp_note_out(b,at,MP_NOTE_OFF,e.channel,e.note,0,e.flags))*live=0;
}
static void silence(State *s,mp_note_block *b,unsigned at){
 release_note(b,at,s->tail,&s->overlap);
 release_note(b,at,s->current,&s->active);
 s->tie=0;s->off=0;s->delay=0;
}
// Independent streams keep one row's sequence stable when another changes.
static int next_step(State *s,int row,int length){
 if(s->random_mode[row] != (length==0)){
  s->random_mode[row]=(length==0);
  s->pos[row]=0;
 }
 int pos=s->pos[row]%(length?length:8);
 s->pos[row]=(pos+1)%(length?length:8);
 if(length)return pos;
 unsigned char *order=s->order[row];
 if(!pos){
  // Fisher-Yates: shuffle positions, including rests and duplicate values.
  unsigned x=s->rng[row];
  if(!x)x=0x9e3779b9u*(row+1u);
  for(int i=0;i<8;i++)order[i]=i;
  for(int i=7;i>0;i--){
   x^=x<<13;x^=x>>17;x^=x<<5;
   unsigned j=x%(i+1u);
   unsigned char tmp=order[i];order[i]=order[j];order[j]=tmp;
  }
  s->rng[row]=x;
 }
 return order[pos];
}
static void tick(State *s,mp_note_block *b,unsigned at){
 const float *p=b->params;
 int value[3];
 for(int i=0;i<3;i++){
  int len=rnd(p[24+i]);
  int j=next_step(s,i,len);
  value[i]=rnd(p[8*i+j]);
 }
 mp_note_evt e=s->keys[s->count-1];
 int n=pitch(b->transport,e.note,value[0],p[30]>=.5f);
 if(value[2])e.velocity=rnd(e.velocity+(127-e.velocity)*p[31]);
 int gate=value[1];
 if(!gate || !e.velocity || n<0 || n>127){silence(s,b,at);return;}
 e.note=n;
 if(!s->tie)silence(s,b,at);
 if(s->active && !s->tie)return;
 if(!s->active || e.note!=s->current.note || e.channel!=s->current.channel){
  if(s->overlap || b->out_count+2u+s->active>b->out_max ||
     !mp_note_out(b,at,MP_NOTE_ON,e.channel,e.note,e.velocity,e.flags)){
   silence(s,b,at);return;
  }
  if(s->active){
   s->tail=s->current;s->overlap=1;s->delay=s->slide;
  }
  s->current=e;s->active=1;
 }
 s->tie=gate==4;
 s->off=s->next-1+gate*.25;
}
static int input(State *s,mp_note_evt e,int hold){
 int j=0;
 while(j<s->count && (s->keys[j].note!=e.note || s->keys[j].channel!=e.channel))j++;
 int on=e.type==MP_NOTE_ON && e.velocity;
 if(!on && j==s->count)return 0;
 if(!on && hold && s->count==1){s->released=1;return 0;}
 int top=j==s->count-1;
 if(on && hold)s->count=0;
 else {
  if(j==16)j=0;
  if(j<s->count){
   for(int k=j+1;k<s->count;k++)s->keys[k-1]=s->keys[k];
   s->count--;
  }
 }
 if(on){s->keys[s->count++]=e;s->released=0;}
 return on || top;
}
static void process(void *v,mp_note_block *b){
 State *s=v;
 const float *p=b->params;
 double inc=b->transport->beats_per_sample/(double)beats[rnd(p[27])];
 int hold=p[28]>=.5f;
 if((s->running && !b->transport->playing) || (!hold && s->released)){
  silence(s,b,0);s->count=s->released=0;
 }
 s->running=b->transport->playing;
 unsigned ix=0;
 for(unsigned at=0;at<b->frames;at++){
  int was=s->count,change=0;
  while(ix<b->in_count && b->in[ix].offset==at)
   change|=input(s,b->in[ix++],hold);
  if(!s->count){
   if(s->active || s->overlap)silence(s,b,at);
   continue;
  }
  if(change && (!was || p[29]>=.5f)){
   silence(s,b,at);s->next=0;
   if(p[29]>=.5f)for(int i=0;i<3;i++)s->pos[i]=0;
  }
  if(s->overlap && --s->delay<=0)release_note(b,at,s->tail,&s->overlap);
  if(s->next<=inc*.5){s->next+=1;tick(s,b,at);}
  else if(s->active && !s->tie && s->off<=inc*.5)
   release_note(b,at,s->current,&s->active);
  s->next-=inc;s->off-=inc;
 }
}
const mp_note_desc acid_desc={
 MP_ABI_VERSION,"local.octobird.acidlines","AcidLines",MP_VERSION(1,2,0),
 32,params,sizeof(State),init,reset,process,choices,"Octobird",MP_CATEGORY_ARPEGGIATOR,
 {0,0,0,0},MP_CC_PASS,0,MP_MIDI_PASS
};
MP_NOTE_ENTRY(acid_desc);
