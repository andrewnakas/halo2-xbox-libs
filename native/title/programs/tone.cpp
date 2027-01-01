// The part of the title that makes the tone. It calls the sound library src/dsound; docs/NATIVE_SOUND.md says more about it, and native/dsound/tune.cpp is a
// longer program.
#include "dsound_entries.h"
#include "title.h"

enum { k_rate = 22050, k_sample_count = 1024, k_tag = 0x2000 };
const float k_pixels_in_a_meter = 64.0f;

static s_device *g_sound;
static s_buffer *g_tone;
static short *g_samples;
static bool g_plays;

extern "C"
{
	// the memory of the game, include/title_memory.h
	void *__stdcall XMemAlloc(unsigned long size, unsigned long attributes);
	void __stdcall XMemFree(void *memory, unsigned long attributes);
}

bool sound_begin()
{
	s_wave_format format = { WAVE_FORMAT_PCM, 1, k_rate, k_rate * sizeof(short), sizeof(short), 16, 0, 0, 0 };         // one channel, 16 bits
	s_buffer_description description = { sizeof(description), k_voice_3d, 0, &format, 0, 0 };

	DirectSoundUseLightHRTF4Channel();                 // which functions calculate a place in space. This has to come before the first such sound
	if (FAILED(DirectSoundCreate(0, &g_sound, 0)) || FAILED(DirectSoundCreateBuffer(&description, &g_tone)))
		return false;

	// The samples: a wave that goes up and down on straight lines, eight times in the buffer. The chip reads them there, so the memory must stay
	g_samples = (short *)XMemAlloc(k_sample_count * sizeof(short), k_tag);
	for (long i = 0; i < k_sample_count; i++)
	{
		long at = i % 128;
		g_samples[i] = (short)((at < 64 ? at - 32 : 96 - at) * 256);
	}
	return SUCCEEDED(IDirectSoundBuffer_SetBufferData(g_tone, g_samples, k_sample_count * sizeof(short)));
}

void sound_step(const s_place *from)
{
	if (from != 0)
	{
		// the listener stands in the middle of the screen and looks up: x is to the right, z ahead
		IDirectSoundBuffer_SetPosition(g_tone, (from->x - k_width / 2) / k_pixels_in_a_meter, 0.0f, (k_height / 2 - from->y) / k_pixels_in_a_meter, 0);
		if (!g_plays)
			note("the tone begins: %x", IDirectSoundBuffer_Play(g_tone, 0, 0, k_play_looping));
		g_plays = true;
	}
	DirectSoundDoWork();                               // the library has no thread of its own: whatever takes time it does here
}

void sound_end()
{
	sound_buffer_stop(g_tone);
	note("IDirectSoundBuffer_Release: %u", IDirectSoundBuffer_Release(g_tone));
	note("IDirectSound_Release: %u", IDirectSound_Release(g_sound));
	XMemFree(g_samples, k_tag);
}
