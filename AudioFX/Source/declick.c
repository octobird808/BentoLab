// Bento SDK 1.0. One sample of lookahead to distinguish steps from ramps.
#include "1010music_plugin.h"
enum { MODE, THRESH, TIME_MS, AMOUNT, COUNT };
static const mp_param_desc params[COUNT] = {
    {"mode", "Mode", 0,1,0,mp_unit_choice,mp_curve_linear},
    {"thresh", "Thresh", -60,-6,-32,mp_unit_db,mp_curve_linear},
    {"time", "Time", 0.2f,5,1.5f,mp_unit_ms,mp_curve_exp},
    {"amount", "Amount", 0,1,1,mp_unit_percent,mp_curve_linear},
};
static const char* const modes[] = {"Auto","Notes"};
static const char* const* const choices[COUNT] = { [MODE] = modes };

typedef struct {
    float sample, jump, before;
    float offset, phase, speed;
} channel;
typedef struct {
    channel ch[2];
    float samples_ms;
    unsigned window;
} state_t;

static void reset(void* ptr)
{
    state_t* s = ptr;
    s->ch[0] = s->ch[1] = (channel){0};
    s->window = 0;
}
static void init(void* ptr, const mp_init_info* info)
{
    ((state_t*)ptr)->samples_ms = info->sample_rate * 0.001f;
    reset(ptr);
}

static inline float repair(channel* c, float input, int enabled,
                           float threshold, float speed, float amount)
{
    float next = input - c->sample;
    float jump = c->jump;
    float t = c->phase;
    // Cubic fade with zero slope at both ends. Retain any residual on retrigger.
    float residual = c->offset * (1.0f - t*t*(3.0f - 2.0f*t));
    if (enabled && amount > 0 && fabsf(jump) >= threshold &&
        fabsf(jump) > 6.0f * fmaxf(fabsf(c->before), fabsf(next))) {
        float expected = 0.5f * (c->before + next);
        residual -= (jump - expected) * amount;
        // Bound accumulation on repeated same-direction edges.
        c->offset = residual = fmaxf(-2.0f, fminf(2.0f, residual));
        c->speed = speed;
        t = 0;
    }
    t += c->speed;
    if (t >= 1) {
        c->offset = c->speed = 0;
        t = 0;
    }
    c->phase = t;
    float output = c->sample + residual;
    c->before = jump;
    c->jump = next;
    c->sample = input;
    return output;
}

static void process(void* ptr, const mp_fx_block* b)
{
    state_t* s = ptr;
    const float* p = b->params;
    float threshold = powf(10.0f, p[THRESH] * 0.05f);
    float speed = 1.0f / (s->samples_ms * p[TIME_MS]);
    unsigned event = 0;
    for (unsigned i = 0; i < b->frames; ++i) {
        // Test the previous sample before consuming events for the current one.
        int enabled = p[MODE] < 0.5f || s->window;
        if (s->window) --s->window;
        while (event < b->note_count && b->notes[event].offset == i) {
            s->window = (unsigned)(2.0f * s->samples_ms);
            ++event;
        }
        float l = b->in_l[i], r = b->in_r[i];
        b->out_l[i] = repair(&s->ch[0], l, enabled, threshold, speed, p[AMOUNT]);
        b->out_r[i] = repair(&s->ch[1], r, enabled, threshold, speed, p[AMOUNT]);
    }
}
const mp_fx_desc mp_declick_desc = {
    MP_ABI_VERSION, "com.octobird.declick", "DeClick", MP_VERSION(1,0,0),
    COUNT, params, -1,-1,sizeof(state_t),0,init,reset,process,0,
    MP_FX_CONTEXT_INSERT, choices, "Octobird", MP_CATEGORY_OTHER,
};
MP_FX_ENTRY(mp_declick_desc);
