// Makes sound of the voices of the made-up chip: volumes, envelope, low-pass filters, and for a sound in space a filter for each ear. Begin with
// mixer_voice in mixer.c. The chip calls these functions while it plays a frame; whoever wants to hear it sets g_chip.mixes and takes the frames
// out of g_chip.sound.
//
// Not here: the two oscillators, the envelope for pitch and filter, the equalizer (filter mode 2, and half of 3), the headroom of the mix bins, and the encoded
// output. The effects, among them the reverb, are not here either, but there is a place for them: g_mixer_effects.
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

// Hears one of the 32 samples of a voice in this frame: `t` is its number, `position` the place in the samples of the buffer or, if `piece` is not
// 0, in the piece of a stream whose registers lie there, and `fraction` how far it is from there to the next one, in 1/65536.
void mixer_hear(uint32_t voice, uint32_t t, uint32_t piece, uint32_t position, uint32_t fraction);
void mixer_voice(uint32_t voice);             // the voice is done with this frame
void mixer_frame(void);                       // all voices are

#ifdef __cplusplus
}
#endif
