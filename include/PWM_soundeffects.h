#ifndef PWM_SOUNDEFFECTS_H
#define PWM_SOUNDEFFECTS_H

#include <stdbool.h>

typedef enum { SFX_CLICK, SFX_PURCHASE, SFX_DENIED } sound_effect_t;

// Call from the main loop's core. The default alarm pool must run on that core.
bool sound_init(unsigned gpio);
void sound_play(sound_effect_t effect); // Immediately replaces any current cue.
void sound_stop(void);

#endif
