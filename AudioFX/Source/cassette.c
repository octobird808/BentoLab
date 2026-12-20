// Stereo cassette effect for the 1010music Bento Plugin SDK 1.0.
#include "1010music_plugin.h"

#define DELAY_LENGTH 512u
#define DELAY_MASK (DELAY_LENGTH - 1u)
#define CONTROL_FRAMES 16u

enum { WOW, FLUTTER, SPEED, SATURATION, AGE, MIX, PARAM_COUNT };

static const mp_param_desc params[PARAM_COUNT] = {
    { "wow",        "Wow",    0.0f, 1.0f, 0.24f, mp_unit_percent, mp_curve_linear },
    { "flutter",    "Flutter",0.0f, 1.0f, 0.18f, mp_unit_percent, mp_curve_linear },
    { "speed",      "Speed",  0.25f,4.0f, 1.00f, mp_unit_none,    mp_curve_exp },
    { "saturation", "Sat",    0.0f, 1.0f, 0.26f, mp_unit_percent, mp_curve_linear },
    { "age",        "Age",    0.0f, 1.0f, 0.28f, mp_unit_percent, mp_curve_linear },
    { "mix",        "Mix",    0.0f, 1.0f, 1.00f, mp_unit_percent, mp_curve_linear },
};

typedef struct {
    float left;
    float right;
} stereo_frame;

typedef struct {
    float phase;
    float rate;
    float previous;
    float next;
} transport_cycle;

typedef struct {
    float bass;
    float dc;
    float tone;
} wear_filter;

typedef struct {
    float delay;
    float age_gain;
} modulation;

typedef struct {
    float sat_drive;
    float sat_dry;
    float sat_wet;
    float age_drive;
    float age_tone;
    float age_dry;
    float mix;
} audio_controls;

typedef struct {
    stereo_frame* tape;
    float samples_per_ms;
    float inverse_rate;
    float bass_coeff;
    float dc_coeff;
    transport_cycle wow;
    transport_cycle flutter;
    transport_cycle surge;
    unsigned random;
    float flutter_phase_2;
    float current[PARAM_COUNT];
    audio_controls controls;
    modulation start;
    modulation end;
    unsigned control_remaining;
    wear_filter wear_l;
    wear_filter wear_r;
    unsigned write_index;
    unsigned valid;
} cassette_state;

static void cassette_reset(void* state)
{
    cassette_state* st = state;
    st->wow = (transport_cycle){0.0f, 1.0f, -0.5f, 0.32f};
    st->flutter = (transport_cycle){0.0f, 1.0f, 0.4f, -0.4f};
    st->surge = (transport_cycle){0.0f, 1.0f, 0.0f, 0.85f};
    st->random = 0x9e3779b9u;
    st->flutter_phase_2 = 0.25f;
    st->wear_l = (wear_filter){0.0f, 0.0f, 0.0f};
    st->wear_r = (wear_filter){0.0f, 0.0f, 0.0f};
    st->write_index = 0;
    st->valid = 0;
    st->control_remaining = 0;
}

static void cassette_init(void* state, const mp_init_info* info)
{
    cassette_state* st = state;
    st->tape = info->buffer;
    // Keep the entire modulation excursion inside the ring at higher rates.
    st->samples_per_ms = fminf(0.001f * info->sample_rate, (DELAY_LENGTH - 2u) / 4.3f);
    st->inverse_rate = 1.0f / info->sample_rate;
    st->bass_coeff = 1.0f - expf(-6.2831853f * 480.0f * st->inverse_rate);
    st->dc_coeff = 1.0f - expf(-6.2831853f * 35.0f * st->inverse_rate);
    cassette_reset(state);
}

static float lfo(float phase)
{
    // Continuous parabolic approximation of a sine, with matching wrap slopes.
    float x = 2.0f * phase - 1.0f;
    return 4.0f * x * (1.0f - fabsf(x));
}

static float advance(float phase, float increment)
{
    phase += increment;
    return phase < 1.0f ? phase : phase - 1.0f;
}

static inline float soft_clip(float input)
{
    float x = fmaxf(-1.0f, fminf(1.0f, input));
    return x * (1.0f - x * x * (1.0f / 3.0f));
}

static float random_bipolar(unsigned* state)
{
    // Per-instance xorshift, reseeded on reset for repeatable playback.
    unsigned x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return (float)(x >> 8) * (1.0f / 8388608.0f) - 1.0f;
}

static void advance_cycle(transport_cycle* cycle, float increment, unsigned* random)
{
    cycle->phase += increment * cycle->rate;
    if (cycle->phase >= 1.0f) {
        cycle->phase -= 1.0f;
        cycle->previous = cycle->next;
        cycle->next = random_bipolar(random);
        cycle->rate = 1.0f + 0.4f * random_bipolar(random);
    }
}

static float wander(const transport_cycle* cycle)
{
    float t = cycle->phase;
    float blend = t * t * (3.0f - 2.0f * t);
    return cycle->previous + blend * (cycle->next - cycle->previous);
}

static modulation transport_position(const cassette_state* st)
{
    float flutter_2 = lfo(st->flutter_phase_2);
    float slow = 0.62f * lfo(st->wow.phase) + 0.38f * wander(&st->wow);
    float fast = (0.53f + 0.22f * wander(&st->flutter)) * lfo(st->flutter.phase)
               + 0.25f * flutter_2;

    // A brief transport excursion recurs at jittered intervals and strengths.
    float pulse = 4.0f * st->surge.phase * (1.0f - st->surge.phase);
    pulse *= pulse;
    pulse *= pulse;
    float surge = pulse * (0.65f + 0.35f * st->surge.next);
    slow = 0.72f * slow + 0.28f * surge;
    fast = 0.67f * fast + 0.33f * surge * flutter_2;

    float age = st->current[AGE];
    float delay_ms = 2.25f + 1.65f * st->current[WOW] * slow
                           + 0.32f * st->current[FLUTTER] * fast;
    float wear = 1.0f - 0.38f * age * surge;
    return (modulation){delay_ms * st->samples_per_ms,
                        age * (0.37f - 0.15f * age) * wear};
}

static void update_controls(cassette_state* st, const float* targets)
{
    // At 48 kHz, update the transport at 3 kHz and interpolate its audio-rate
    // delay and wear gain. Keep the clock continuous across host blocks.
    if (!st->valid) {
        for (unsigned p = 0; p < PARAM_COUNT; ++p)
            st->current[p] = targets[p];
        st->start = transport_position(st);
    } else {
        st->start = st->end;
        for (unsigned p = 0; p < PARAM_COUNT; ++p)
            st->current[p] += 0.04f * (targets[p] - st->current[p]);
    }

    float sat = st->current[SATURATION];
    float age = st->current[AGE];
    float drive = 1.0f + 4.0f * sat;
    st->controls = (audio_controls){ drive, 1.0f - sat, sat / drive,
                                    2.0f + 13.0f * age, 0.72f - 0.56f * age,
                                    1.0f - age, st->current[MIX] };
    float transport = (float)CONTROL_FRAMES * st->current[SPEED] * st->inverse_rate;
    advance_cycle(&st->wow, 0.58f * transport, &st->random);
    advance_cycle(&st->flutter, 6.4f * transport, &st->random);
    advance_cycle(&st->surge, 0.59f * transport, &st->random);
    st->flutter_phase_2 = advance(st->flutter_phase_2, 9.1f * transport);

    st->end = transport_position(st);
    st->control_remaining = CONTROL_FRAMES;
}

static inline float age_signal(wear_filter* filter, float input, float bass_coeff,
                               float dc_coeff, const audio_controls* controls, float gain)
{
    filter->bass += bass_coeff * (input - filter->bass);
    float thin = input - filter->bass;
    // Bias the knee so the positive and negative half-waves break up differently.
    float clipped = soft_clip(0.20f + controls->age_drive * thin) - 0.19733333f;
    filter->dc += dc_coeff * (clipped - filter->dc);
    filter->tone += controls->age_tone * (clipped - filter->dc - filter->tone);
    return controls->age_dry * input + gain * filter->tone;
}

static void flush_wear_filter(wear_filter* filter)
{
    if (fabsf(filter->bass) < 1.0e-20f)
        filter->bass = 0.0f;
    if (fabsf(filter->dc) < 1.0e-20f)
        filter->dc = 0.0f;
    if (fabsf(filter->tone) < 1.0e-20f)
        filter->tone = 0.0f;
}

static void cassette_process(void* state, const mp_fx_block* blk)
{
    cassette_state* st = state;
    stereo_frame* tape = st->tape;
    wear_filter wear_l = st->wear_l;
    wear_filter wear_r = st->wear_r;
    float bass_coeff = st->bass_coeff;
    float dc_coeff = st->dc_coeff;
    unsigned write = st->write_index;
    unsigned valid = st->valid;
    unsigned i = 0;

    while (i < blk->frames) {
        if (!st->control_remaining) {
            st->valid = valid;
            update_controls(st, blk->params);
        }

        unsigned remaining = blk->frames - i;
        unsigned count = remaining < st->control_remaining ? remaining : st->control_remaining;
        unsigned end = i + count;
        unsigned elapsed = CONTROL_FRAMES - st->control_remaining;
        float delay_step = (st->end.delay - st->start.delay) / (float)CONTROL_FRAMES;
        float gain_step = (st->end.age_gain - st->start.age_gain) / (float)CONTROL_FRAMES;
        audio_controls controls = st->controls;

        for (; i < end; ++i, ++elapsed) {
            float in_l = blk->in_l[i];
            float in_r = blk->in_r[i];
            float delay = st->start.delay + (float)elapsed * delay_step;
            float age_gain = st->start.age_gain + (float)elapsed * gain_step;
            unsigned whole = (unsigned)delay;
            float fraction = delay - (float)whole;

            tape[write].left = controls.sat_dry * in_l +
                               controls.sat_wet * soft_clip(controls.sat_drive * in_l);
            tape[write].right = controls.sat_dry * in_r +
                                controls.sat_wet * soft_clip(controls.sat_drive * in_r);
            if (valid < DELAY_LENGTH)
                ++valid;

            stereo_frame wet = {0.0f, 0.0f};
            if (valid > whole + 1u) {
                unsigned newer = (write - whole) & DELAY_MASK;
                unsigned older = (newer - 1u) & DELAY_MASK;
                stereo_frame a = tape[newer];
                stereo_frame b = tape[older];
                wet.left = a.left + fraction * (b.left - a.left);
                wet.right = a.right + fraction * (b.right - a.right);
            }

            wet.left = age_signal(&wear_l, wet.left, bass_coeff, dc_coeff, &controls, age_gain);
            wet.right = age_signal(&wear_r, wet.right, bass_coeff, dc_coeff, &controls, age_gain);
            blk->out_l[i] = in_l + controls.mix * (wet.left - in_l);
            blk->out_r[i] = in_r + controls.mix * (wet.right - in_r);
            write = (write + 1u) & DELAY_MASK;
        }
        st->control_remaining -= count;
    }

    flush_wear_filter(&wear_l);
    flush_wear_filter(&wear_r);
    st->wear_l = wear_l;
    st->wear_r = wear_r;
    st->write_index = write;
    st->valid = valid;
}

const mp_fx_desc mp_cassette_desc = {
    MP_ABI_VERSION,
    "com.octobird.cassette",
    "Cassette",
    MP_VERSION(1, 1, 1),
    PARAM_COUNT,
    params,
    -1,
    -1,
    sizeof(cassette_state),
    DELAY_LENGTH * sizeof(stereo_frame),
    cassette_init,
    cassette_reset,
    cassette_process,
    0,
    MP_FX_CONTEXT_INSERT,
    0,
    "Octobird",
    MP_CATEGORY_OTHER,
};

MP_FX_ENTRY(mp_cassette_desc);
