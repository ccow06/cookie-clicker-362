#include "PWM_soundeffects.h"
#include "pico/stdlib.h"
#include "hardware/pwm.h"
#include "hardware/sync.h"

enum { SAMPLE_HZ = 16000, MIDPOINT = 512, PWM_TOP = 1023, FADE_SAMPLES = 32 };

typedef struct {
    uint32_t step;
    unsigned samples;
} Note;

// Phase advances by one full 32-bit turn per audio period.
#define NOTE(hz, ms) { (uint32_t)(((uint64_t)(hz) << 32) / SAMPLE_HZ), (ms) * (SAMPLE_HZ / 1000) }
static const Note click[] = { NOTE(1200, 25) };
static const Note purchase[] = { NOTE(660, 65), NOTE(880, 65), NOTE(1100, 65) };
static const Note denied[] = { NOTE(440, 100), NOTE(330, 100) };
static const struct { const Note *notes; unsigned count; } cues[] = {
    [SFX_CLICK] = { click, count_of(click) },
    [SFX_PURCHASE] = { purchase, count_of(purchase) },
    [SFX_DENIED] = { denied, count_of(denied) }
};

// One sine period, scaled to +/-5% of the PWM range.
static const int8_t sine[] = {
    0, 5, 10, 15, 20, 24, 28, 32, 36, 39, 42, 45, 47, 49, 50, 51,
    51, 51, 50, 49, 47, 45, 42, 39, 36, 32, 28, 24, 20, 15, 10, 5,
    0, -5, -10, -15, -20, -24, -28, -32, -36, -39, -42, -45, -47, -49, -50, -51,
    -51, -51, -50, -49, -47, -45, -42, -39, -36, -32, -28, -24, -20, -15, -10, -5,
};

static unsigned slice, channel, audio_pin;
static bool ready;
static const Note *note;
static unsigned notes_left, sample_index;
static uint32_t phase;

static int64_t sample_tick(alarm_id_t id, void *context) {
    (void)id;
    (void)context;
    static bool long_interval;
    if (notes_left) {
        unsigned gain = FADE_SAMPLES;
        unsigned tail = note->samples - 1 - sample_index;
        if (sample_index < gain) gain = sample_index;
        if (tail < gain) gain = tail;
        int offset = sine[phase >> 26] * (int)gain / FADE_SAMPLES;
        pwm_set_chan_level(slice, channel, MIDPOINT + offset);
        phase += note->step;
        if (++sample_index == note->samples) {
            --notes_left;
            ++note;
            sample_index = 0;
            phase = 0;
        }
    }
    // The alarm uses integer microseconds. Alternate deadlines for 16 kHz.
    long_interval = !long_interval;
    return long_interval ? -63 : -62;
}

bool sound_init(unsigned gpio) {
    if (ready) return gpio == audio_pin;
    if (gpio >= NUM_BANK0_GPIOS) return false;
    slice = pwm_gpio_to_slice_num(gpio);
    channel = pwm_gpio_to_channel(gpio);
    pwm_config config = pwm_get_default_config();
    pwm_config_set_clkdiv_int(&config, 1);
    pwm_config_set_wrap(&config, PWM_TOP);
    pwm_init(slice, &config, false);
    pwm_set_chan_level(slice, channel, MIDPOINT);
    gpio_set_function(gpio, GPIO_FUNC_PWM);
    pwm_set_enabled(slice, true);
    if (add_alarm_in_us(1000, sample_tick, NULL, true) <= 0) {
        pwm_set_enabled(slice, false);
        gpio_init(gpio);
        return false;
    }
    audio_pin = gpio;
    ready = true;
    return true;
}

void sound_play(sound_effect_t effect) {
    if (!ready || (unsigned)effect >= count_of(cues)) return;
    uint32_t irq = save_and_disable_interrupts();
    note = cues[effect].notes;
    notes_left = cues[effect].count;
    sample_index = 0;
    phase = 0;
    restore_interrupts(irq);
}

void sound_stop(void) {
    if (!ready) return;
    uint32_t irq = save_and_disable_interrupts();
    notes_left = 0;
    pwm_set_chan_level(slice, channel, MIDPOINT);
    restore_interrupts(irq);
}
