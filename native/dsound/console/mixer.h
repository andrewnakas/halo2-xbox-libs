// Set g_chip.mixes to collect stereo frames in g_chip.sound. Follow mixer_hear, mixer_voice and mixer_frame in mixer.c.
// The mixer models volume envelopes, oscillators and filters for each ear. See docs/NATIVE_SOUND.md for the measurements
// and assumptions.
//
// The mixer omits pitch and filter envelopes and encoded output. Supply effects such as reverb through g_mixer_effects.
// The callback receives the current frame. Voices can play its returns in the next frame.
#pragma once
#include "chip.h"

#ifdef __cplusplus
extern "C" {
#endif

#define k_mixbins 32
#define k_mixbin_returns 11                   // from this one on the effects give the sums back, see mixer_frame

// Optional callback. Each bin holds 32 samples in [-1, 1). Bins k_mixbin_returns through 30 feed k_voice_plays_return buffers.
extern void (*g_mixer_effects)(float bins[k_mixbins][k_chip_frame]);

void mixer_reset(void);
void mixer_start(uint32_t voice);             // a voice begins

// Hears one of the 32 samples of a voice in this frame: `t` is its number, `place` where the voice is, `fraction` how far it is from there to the next sample,
// in 1/65536, and `moved` by how many samples it has gone on since the last call.
void mixer_hear(uint32_t voice, uint32_t t, const s_chip_place *place, uint32_t moved, uint32_t fraction);
void mixer_voice(uint32_t voice);             // the voice is done with this frame
void mixer_frame(void);                       // all voices are

#ifdef __cplusplus
}
#endif
