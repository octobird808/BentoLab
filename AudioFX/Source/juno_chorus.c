// Stereo chorus for the 1010music Bento Plugin SDK 1.0.
#include "1010music_plugin.h"

#define DELAY_LENGTH 1024u
#define DELAY_MASK (DELAY_LENGTH - 1u)

enum { MODE, MIX, RATE, DEPTH, PHASE, PARAM_COUNT };
enum { MANUAL_MODE = 3 };

static const mp_param_desc params[PARAM_COUNT] = {
    { "mode",  "Mode",    0.0f,   3.0f,   0.0f,  mp_unit_choice,  mp_curve_linear },
    { "mix",   "Mix",     0.0f,   1.0f,   0.5f,  mp_unit_percent, mp_curve_linear },
    { "rate",  "Rate",    0.1f,   8.0f,   0.5f,  mp_unit_hz,      mp_curve_exp },
    { "depth", "Depth",   0.0f,   5.0f,   2.4f,  mp_unit_ms,      mp_curve_linear },
    { "phase", "Phase",   0.0f, 180.0f, 180.0f,  mp_unit_int,     mp_curve_linear },
};

static const char* const mode_names[] = { "I", "II", "I+II", "Manual" };
static const char* const* const choices[PARAM_COUNT] = { [MODE] = mode_names };

typedef struct {
    float rate_hz;
    float depth_ms;
} chorus_mode;

static const chorus_mode modes[] = {
    { 0.50f, 2.40f },
    { 0.83f, 2.80f },
    { 6.00f, 0.65f },
};

typedef struct {
    float* left;
    float* right;
    float samples_per_ms;
    float inverse_rate;
    float tone_coefficient;
    float tone_l;
    float tone_r;
    float phase;
    float phase_offset;
    float rate;
    float depth;
    float mix;
    unsigned write_index;
    unsigned valid;
} chorus_state;

static void chorus_reset(void* state)
{
    chorus_state* st = state;
    st->phase = 0.0f;
    st->write_index = 0;
    st->valid = 0;
    st->tone_l = 0.0f;
    st->tone_r = 0.0f;
}

static void chorus_init(void* state, const mp_init_info* info)
{
    chorus_state* st = state;
    st->left = info->buffer;
    st->right = st->left + DELAY_LENGTH;
    st->samples_per_ms = 0.001f * info->sample_rate;
    st->inverse_rate = 1.0f / info->sample_rate;
    st->tone_coefficient = 1.0f - expf(-6.2831853f * 5500.0f * st->inverse_rate);
    chorus_reset(state);
}

static float read_delay(const float* buffer, unsigned write_index, unsigned valid, float delay)
{
    unsigned whole = (unsigned)delay;
    float fraction = delay - (float)whole;
    if (valid <= whole + 1u)
        return 0.0f;

    float newer = buffer[(write_index - whole) & DELAY_MASK];
    float older = buffer[(write_index - whole - 1u) & DELAY_MASK];
    return newer + fraction * (older - newer);
}

static void chorus_process(void* state, const mp_fx_block* blk)
{
    chorus_state* st = state;
    const float* values = blk->params;
    unsigned mode = (unsigned)(values[MODE] + 0.5f);
    int manual = mode == MANUAL_MODE;
    float rate = manual ? values[RATE] : modes[mode].rate_hz;
    float depth_ms = manual ? values[DEPTH] : modes[mode].depth_ms;
    float depth = depth_ms * st->samples_per_ms;
    float phase_offset = manual ? values[PHASE] / 360.0f : 0.5f;
    float mix = values[MIX];
    float center = 6.5f * st->samples_per_ms;

    if (!st->valid) {
        st->rate = rate;
        st->depth = depth;
        st->mix = mix;
        st->phase_offset = phase_offset;
    }

    // Follow control changes over several milliseconds, independent of block length.
    float smoothing = 130.0f * st->inverse_rate;
    int opposite_phase = st->phase_offset == 0.5f && phase_offset == 0.5f;
    for (unsigned i = 0; i < blk->frames; ++i) {
        float in_l = blk->in_l[i];
        float in_r = blk->in_r[i];
        st->rate += smoothing * (rate - st->rate);
        st->depth += smoothing * (depth - st->depth);
        st->mix += smoothing * (mix - st->mix);

        // Preserve the original opposite-phase LFO for the classic modes.
        // Manual phase offsets shift only the right channel's LFO.
        float triangle = 1.0f - 4.0f * fabsf(st->phase - 0.5f);
        float offset = st->depth * triangle;
        float offset_r = -offset;
        if (!opposite_phase) {
            st->phase_offset += smoothing * (phase_offset - st->phase_offset);
            float phase_r = st->phase + st->phase_offset;
            if (phase_r >= 1.0f)
                phase_r -= 1.0f;
            offset_r = st->depth * (1.0f - 4.0f * fabsf(phase_r - 0.5f));
        }
        unsigned write_index = st->write_index;
        st->left[write_index] = in_l;
        st->right[write_index] = in_r;
        if (st->valid < DELAY_LENGTH)
            ++st->valid;

        float wet_l = read_delay(st->left, write_index, st->valid,
                                 fminf(center + offset, (float)(DELAY_LENGTH - 2u)));
        float wet_r = read_delay(st->right, write_index, st->valid,
                                 fminf(center + offset_r, (float)(DELAY_LENGTH - 2u)));

        // Darken the delayed signal while keeping the dry signal unfiltered.
        st->tone_l += st->tone_coefficient * (wet_l - st->tone_l);
        st->tone_r += st->tone_coefficient * (wet_r - st->tone_r);
        blk->out_l[i] = in_l + st->mix * (st->tone_l - in_l);
        blk->out_r[i] = in_r + st->mix * (st->tone_r - in_r);

        st->write_index = (write_index + 1u) & DELAY_MASK;
        st->phase += st->rate * st->inverse_rate;
        if (st->phase >= 1.0f)
            st->phase -= 1.0f;
    }

    if (fabsf(st->phase_offset - phase_offset) < 1.0e-5f)
        st->phase_offset = phase_offset;

    if (fabsf(st->tone_l) < 1.0e-20f)
        st->tone_l = 0.0f;
    if (fabsf(st->tone_r) < 1.0e-20f)
        st->tone_r = 0.0f;
}

const mp_fx_desc mp_juno_chorus_desc = {
    MP_ABI_VERSION,
    "com.octobird.juno_chorus",
    "Juno Chorus",
    MP_VERSION(1, 1, 0),
    PARAM_COUNT,
    params,
    -1,
    -1,
    sizeof(chorus_state),
    2u * DELAY_LENGTH * sizeof(float),
    chorus_init,
    chorus_reset,
    chorus_process,
    0,
    MP_FX_CONTEXT_INSERT,
    choices,
    "Octobird",
    MP_CATEGORY_OTHER,
};

MP_FX_ENTRY(mp_juno_chorus_desc);
