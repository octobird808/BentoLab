// Stereo routing matrix for Bento SDK 1.0.
#include "1010music_plugin.h"

enum { SOURCE, LEFT_PAN, RIGHT_PAN, OUTPUT, COUNT };
enum { STEREO, SUM, LEFT_ONLY, RIGHT_ONLY, MID, SIDE };
static const char* const sources[] = {"Stereo", "Stereo Sum", "Left", "Right", "Mid", "Side"};
static const char* const* const choices[COUNT] = {[SOURCE] = sources};
static const mp_param_desc params[COUNT] = {
    {"source", "Source", 0, 5, STEREO, mp_unit_choice, mp_curve_linear},
    {"left_pan", "Left Pan", -100, 100, -100, mp_unit_int, mp_curve_linear},
    {"right_pan", "Right Pan", -100, 100, 100, mp_unit_int, mp_curve_linear},
    {"output", "Output", -90, 12, 0, mp_unit_db, mp_curve_linear},
};

typedef struct {
    float matrix[4]; // Rows are outputs, columns are inputs.
    unsigned ready;
} mono_state;

static void mono_reset(void* state)
{
    *(mono_state*)state = (mono_state){0};
}

static void mono_init(void* state, const mp_init_info* info)
{
    (void)info;
    mono_reset(state);
}

static void mono_process(void* state, const mp_fx_block* b)
{
    mono_state* s = state;
    const float* p = b->params;
    if (!b->frames) return;
    float gain = powf(10.0f, p[OUTPUT] / 20.0f);
    float target[4];
    int source = (int)(p[SOURCE] + 0.5f);
    if (source == STEREO) {
        for (unsigned j = 0; j < 2; ++j) {
            float pan = p[LEFT_PAN + j];
            target[j] = gain * ((100.0f - pan) * 0.005f);
            target[j+2] = gain * ((100.0f + pan) * 0.005f);
        }
    } else {
        static const float weights[][2] = {
            [SUM] = {1,1}, [LEFT_ONLY] = {1,0}, [RIGHT_ONLY] = {0,1},
            [MID] = {0.5f,0.5f}, [SIDE] = {0.5f,-0.5f}
        };
        if (source < SUM || source > SIDE) source = MID;
        target[0] = target[2] = gain * weights[source][0];
        target[1] = target[3] = gain * weights[source][1];
    }

    // Crossfade changes over one block, starting immediately at recall.
    float* m = s->matrix;
    float delta[4];
    float scale = 1.0f / (float)b->frames;
    for (unsigned j = 0; j < 4; ++j) {
        if (!s->ready) m[j] = target[j];
        delta[j] = (target[j] - m[j]) * scale;
    }
    s->ready = 1;
    for (unsigned i = 0; i < b->frames; ++i) {
        float l = b->in_l[i], r = b->in_r[i];
        for (unsigned j = 0; j < 4; ++j)
            m[j] = i+1 == b->frames ? target[j] : m[j] + delta[j];
        b->out_l[i] = l*m[0] + r*m[1];
        b->out_r[i] = l*m[2] + r*m[3];
    }
}

const mp_fx_desc mp_monomaker_desc = {
    MP_ABI_VERSION, "com.octobird.monomaker", "Monomaker", MP_VERSION(1,0,0),
    COUNT, params, -1, -1, sizeof(mono_state), 0,
    mono_init, mono_reset, mono_process, 0, MP_FX_CONTEXT_INSERT,
    choices, "Octobird", MP_CATEGORY_OTHER,
};
MP_FX_ENTRY(mp_monomaker_desc);
