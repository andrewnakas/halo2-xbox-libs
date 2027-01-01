// Makes sound of the voices of the made-up chip: volumes, the envelope for them, oscillators, filters, and for a sound in space a filter for each ear. Begin
// with mixer_voice in mixer.c. The chip calls these functions while it plays a frame; whoever wants to hear it sets g_chip.mixes and takes the frames out of
// g_chip.sound. Most rules were measured on a console: docs/NATIVE_SOUND.md says which, and which are guesses.
//
// Not here: the envelope for pitch and filter, and the encoded output. The effects, among them the reverb, are not here either, but there is a place for them:
// g_mixer_effects.
#pragma once
#include "chip.h"

#ifdef __cplusplus
extern "C" {
#endif

#define k_mixbins 32
#define k_mixbin_returns 11                   // from this one on the effects give the sums back, see mixer_frame

// The program of the effects, or 0 for none. It gets the sums of all voices in a frame, for each mix bin 32 samples from -1 to 1, before anybody hears them,
// and may change them. What it leaves in the mix bins from k_mixbin_returns to 30 is what buffers with k_voice_plays_return play in the next frame.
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
