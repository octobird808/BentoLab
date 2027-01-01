// Test double only. No device ABI.
typedef struct {unsigned offset,type,channel,note,velocity,flags;} mp_note_evt;
typedef struct {unsigned key_root,scale_mask,playing; double beats_per_sample;} mp_transport;
typedef struct {float sample_rate;} mp_init_info;
typedef struct {
 mp_transport *transport; float *params; mp_note_evt *in,*out;
 unsigned in_count,out_count,out_max,frames;
} mp_note_block;
enum {MP_NOTE_OFF,MP_NOTE_ON,mp_unit_choice,mp_unit_int,mp_unit_percent,mp_curve_linear,
 MP_ABI_VERSION,MP_CATEGORY_ARPEGGIATOR,MP_CC_PASS,MP_MIDI_PASS};
typedef struct {const char *key,*name;float min,max,def;int unit,curve;} mp_param_desc;
typedef struct {
 int abi;const char *id,*name;int version,count;const mp_param_desc *params;unsigned size;
 void (*init)(void*,const mp_init_info*);void (*reset)(void*);void (*process)(void*,mp_note_block*);
 const char *const *const *choices;const char *author;int category,cc[4],cm,mi,mm;
} mp_note_desc;
#define MP_VERSION(a,b,c) (a)
#define MP_NOTE_ENTRY(x)
static int mp_note_in_key(const mp_transport *t,unsigned n){
 return (t->scale_mask>>((n+12-t->key_root)%12))&1;
}
static int mp_note_out(mp_note_block *b,unsigned at,unsigned type,unsigned ch,unsigned n,unsigned vel,unsigned f){
 if(b->out_count>=b->out_max)return 0;
 b->out[b->out_count++]=(mp_note_evt){at,type,ch,n,vel,f};return 1;
}
