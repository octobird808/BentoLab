// Transport-synced Euclidean gate for the 1010music Bento Plugin SDK 1.0.
#include "1010music_plugin.h"

enum { DIVISION, STEPS, BEATS, ATTACK, HOLD, DECAY, MIX, PARAM_COUNT };

static const mp_param_desc params[PARAM_COUNT] = {
    { "division", "Division",  0.0f,   3.0f,  2.0f, mp_unit_choice,  mp_curve_linear },
    { "steps",    "Steps",     1.0f,  32.0f,  8.0f, mp_unit_int,     mp_curve_linear },
    { "beats",    "Beats",     1.0f,  32.0f,  3.0f, mp_unit_int,     mp_curve_linear },
    { "attack",   "Attack",    0.5f, 200.0f,  3.0f, mp_unit_ms,      mp_curve_exp },
    { "hold",     "Hold",      0.0f, 500.0f, 35.0f, mp_unit_ms,      mp_curve_linear },
    { "decay",    "Decay",     1.0f,1000.0f, 65.0f, mp_unit_ms,      mp_curve_exp },
    { "mix",      "Mix",       0.0f,   1.0f,  1.0f, mp_unit_percent, mp_curve_linear },
};

static const char* const divisions[] = { "1/4", "1/8", "1/16", "1/32" };
static const char* const* const choices[PARAM_COUNT] = { [DIVISION] = divisions };

typedef struct {
    float start;
    float age;
    float attack_end;
    float hold_end;
    float decay_end;
    float attack_slope;
    float decay_slope;
} gate_envelope;

typedef struct {
    float sample_rate;
    float mix_smoothing;
    float mix;
    float tick_fraction;
    float block_ticks;
    unsigned long long song_ticks;
    unsigned synced;
    unsigned initialized;
    unsigned steps;
    unsigned beats;
    unsigned division;
    unsigned pattern;
    unsigned long long last_grid_tick;
    float gain;
    gate_envelope envelope;
} gate_state;

static void gate_reset(void* state)
{
    gate_state* st = state;
    st->synced = 0;
    st->initialized = 0;
    st->steps = 0;
    st->beats = 0;
    st->gain = 0.0f;
    st->envelope = (gate_envelope){0};
}

static void gate_init(void* state, const mp_init_info* info)
{
    gate_state* st = state;
    st->sample_rate = info->sample_rate;
    st->mix_smoothing = 1.0f - expf(-330.0f / info->sample_rate);
    gate_reset(state);
}

static unsigned euclidean_pattern(unsigned steps, unsigned beats)
{
    // Distribute hits evenly with an integer accumulator, starting on step 1.
    unsigned pattern = 0;
    unsigned bucket = steps - beats;
    for (unsigned i = 0; i < steps; ++i) {
        bucket += beats;
        if (bucket >= steps) {
            bucket -= steps;
            pattern |= 1u << i;
        }
    }
    return pattern;
}

static gate_envelope start_envelope(const float* values, float samples_per_ms,
                                    float gain, float elapsed)
{
    float attack = values[ATTACK] * samples_per_ms;
    float hold_end = attack + values[HOLD] * samples_per_ms;
    float decay = values[DECAY] * samples_per_ms;
    return (gate_envelope){gain, elapsed, attack, hold_end, hold_end + decay,
                           (1.0f - gain) / attack, 1.0f / decay};
}

static inline float envelope_sample(gate_envelope* env)
{
    float age = env->age;
    if (age >= env->decay_end)
        return 0.0f;

    env->age += 1.0f;
    if (age < env->attack_end)
        return env->start + age * env->attack_slope;
    if (age < env->hold_end)
        return 1.0f;
    return fmaxf(0.0f, 1.0f - (age - env->hold_end) * env->decay_slope);
}

static void gate_process(void* state, const mp_fx_block* blk)
{
    gate_state* st = state;
    const mp_transport* transport = blk->transport;
    const float* values = blk->params;
    int playing = transport && transport->playing && transport->tempo_bpm > 0.0f;
    float target_mix = playing ? values[MIX] : 0.0f;
    if (!st->initialized) {
        st->mix = target_mix;
        st->initialized = 1;
    }

    unsigned step = 0;
    unsigned step_ticks = 0;
    unsigned long long grid_tick = 0;
    unsigned steps = 1;
    float until_step = 0.0f;
    float step_samples = 0.0f;
    float samples_per_ms = st->sample_rate * 0.001f;
    if (playing) {
        unsigned division = (unsigned)(values[DIVISION] + 0.5f);
        steps = (unsigned)(values[STEPS] + 0.5f);
        unsigned requested = (unsigned)(values[BEATS] + 0.5f);
        unsigned beats = requested < steps ? requested : steps;
        step_ticks = MP_TICKS_PER_BEAT >> division;
        float ticks_per_sample = transport->tempo_bpm *
                                 ((float)MP_TICKS_PER_BEAT / 60.0f) / st->sample_rate;
        float samples_per_tick = 1.0f / ticks_per_sample;
        step_samples = (float)step_ticks * samples_per_tick;
        unsigned long long ticks = transport->song_ticks;
        unsigned position = mp_ticks_mod(ticks, step_ticks * steps);
        int resync = !st->synced || steps != st->steps || division != st->division;
        float fraction = 0.0f;
        if (!resync) {
            unsigned long long advance = ticks - st->song_ticks;
            if (advance <= (unsigned)st->block_ticks + 2u) {
                fraction = st->tick_fraction + st->block_ticks - (float)(unsigned)advance;
                // The host gives whole ticks. Carry our sub-tick estimate between
                // blocks, re-anchoring after a transport jump or clock correction.
                if (fraction < -0.05f || fraction >= 1.05f)
                    resync = 1;
                fraction = fminf(0.99999f, fmaxf(0.0f, fraction));
            } else {
                resync = 1;
            }
        }
        if (resync)
            fraction = 0.0f;

        if (steps != st->steps || beats != st->beats)
            st->pattern = euclidean_pattern(steps, beats);

        step = position / step_ticks;
        unsigned tick_in_step = position - step * step_ticks;
        grid_tick = ticks - tick_in_step;
        float within_step = (float)tick_in_step + fraction;
        until_step = ((float)step_ticks - within_step) * samples_per_tick;
        if (resync) {
            // Recover the most recent hit when playback starts inside a pattern.
            unsigned previous = step;
            unsigned distance = 0;
            while (!(st->pattern & (1u << previous))) {
                previous = previous == 0 ? steps - 1u : previous - 1u;
                ++distance;
            }
            float elapsed = distance * step_samples + within_step * samples_per_tick;
            st->envelope = start_envelope(values, samples_per_ms, 0.0f, elapsed);
        } else if (grid_tick != st->last_grid_tick && (st->pattern & (1u << step))) {
            st->envelope = start_envelope(values, samples_per_ms, st->gain, 0.0f);
        }

        st->synced = 1;
        st->division = division;
        st->steps = steps;
        st->beats = beats;
        st->song_ticks = ticks;
        st->tick_fraction = fraction;
        st->block_ticks = ticks_per_sample * (float)blk->frames;
    } else {
        st->synced = 0;
    }

    float mix = st->mix;
    float mix_smoothing = st->mix_smoothing;
    float gain = st->gain;
    for (unsigned i = 0; i < blk->frames; ++i) {
        if (playing && until_step <= 0.0f) {
            if (++step == steps)
                step = 0;
            if (st->pattern & (1u << step))
                st->envelope = start_envelope(values, samples_per_ms, gain, 0.0f);
            grid_tick += step_ticks;
            until_step += step_samples;
        }
        until_step -= 1.0f;
        gain = envelope_sample(&st->envelope);
        mix += mix_smoothing * (target_mix - mix);
        float level = 1.0f + mix * (gain - 1.0f);
        float left = blk->in_l[i];
        float right = blk->in_r[i];
        blk->out_l[i] = left * level;
        blk->out_r[i] = right * level;
    }

    st->mix = mix < 1.0e-6f ? 0.0f : mix;
    st->gain = gain;
    st->last_grid_tick = grid_tick;
}

const mp_fx_desc mp_euclidean_gate_desc = {
    MP_ABI_VERSION,
    "com.octobird.euclidean_gate",
    "Euclidean Gate",
    MP_VERSION(1, 0, 0),
    PARAM_COUNT,
    params,
    -1,
    -1,
    sizeof(gate_state),
    0,
    gate_init,
    gate_reset,
    gate_process,
    0,
    MP_FX_CONTEXT_INSERT,
    choices,
    "Octobird",
    MP_CATEGORY_OTHER,
};

MP_FX_ENTRY(mp_euclidean_gate_desc);
