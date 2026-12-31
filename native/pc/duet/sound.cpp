#include "duet.h"
#include <math.h>
#include "dsound_entries.h"
#include "title_memory.h"

const dword k_samples = 100;                            // of one wave. How many of them the chip plays in a second makes the note
static s_device *g_device;
static s_buffer *g_wave;

bool sound_start()
{
	s_wave_format format = { WAVE_FORMAT_PCM, 1, 44100, 44100 * sizeof(short), sizeof(short), 16, 0, 0, 0 };         // one channel, 16 bits
	s_buffer_description description = { sizeof(description), 0, 0, &format, 0, 0 };

	loudspeaker_start();
	short *memory = (short *)XMemAlloc(k_samples * sizeof(short), k_attribute_physical | 'D');        // the sound chip reads it there, up to the end
	for (dword i = 0; i < k_samples; i++)
		memory[i] = (short)(8000 * sin(2 * M_PI * i / k_samples));
	return SUCCEEDED(DirectSoundCreate(0, &g_device, 0)) && SUCCEEDED(IDirectSound_CreateSoundBuffer(g_device, &description, &g_wave, 0))
		&& SUCCEEDED(IDirectSoundBuffer_SetBufferData(g_wave, memory, k_samples * sizeof(short)));
}

void sound_step(dword hertz)
{
	if (hertz != 0)
	{
		sound_buffer_set_rate(g_wave, hertz * k_samples);
		IDirectSoundBuffer_Play(g_wave, 0, 0, k_play_looping);
	}
	DirectSoundDoWork();
}

void sound_end()
{
	sound_buffer_stop(g_wave);
	IDirectSoundBuffer_Release(g_wave);
	IDirectSound_Release(g_device);
	loudspeaker_end();
}
