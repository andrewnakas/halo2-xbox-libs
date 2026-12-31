// The run with the sound library: a tone that becomes quieter. Each sample that the chip plays goes into a file.
#include <math.h>
#include "pc.h"
#include "dsound_entries.h"
#include "title_memory.h"
#include "win32_functions.h"
#include "win32_values.h"

void say(const char *format, ...);

static void *g_samples;           // the file, while the tone plays

void sound_goes_out(const short *samples, dword count)
{
	dword written;
	if (g_samples != 0)
		WriteFile(g_samples, samples, count * 2 * sizeof(short), &written, 0);
}

void sound()
{
	const dword k_rate = 22050, k_length = 2205, k_attributes = k_attribute_physical | 'T';
	s_wave_format format = { WAVE_FORMAT_PCM, 1, k_rate, k_rate * sizeof(short), sizeof(short), 16, 0, 0, 0 };
	s_buffer_description description = { sizeof(description), 0, 0, &format, 0, 0 };
	s_device *device;
	s_buffer *tone;

	say("a device: %x\n", (unsigned int)DirectSoundCreate(0, &device, 0));
	say("a buffer: %x\n", (unsigned int)IDirectSound_CreateSoundBuffer(device, &description, &tone, 0));
	short *samples = (short *)XMemAlloc(k_length * sizeof(short), k_attributes);
	for (dword i = 0; i < k_length; i++)
		samples[i] = (short)(i * 25 % 20000 - 10000);   // a saw: whole numbers, which are the same on each processor
	IDirectSoundBuffer_SetBufferData(tone, samples, k_length * sizeof(short));
	void *file = CreateFileA("T:\\samples.raw", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
	g_samples = file;
	IDirectSoundBuffer_Play(tone, 0, 0, k_play_looping);
	for (dword i = 0; i < 20; i++)
	{
		IDirectSoundBuffer_SetVolume(tone, -100 * (long)i);
		DirectSoundDoWork();
		Sleep(10);
	}
	g_samples = 0;
	CloseHandle(file);
	// The device stays. At its end it asks again and again whether its own voices have come to theirs, and the clock of a test stands still then.
}
