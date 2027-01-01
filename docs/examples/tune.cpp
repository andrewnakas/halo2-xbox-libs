#include "dsound_entries.h"
#include "system.h"
#include "rounding.h"
#include "values.h"
#include "message.h"

static s_buffer *tone(unsigned period)
{
	s_wave_format format = { WAVE_FORMAT_PCM, 1, 48000, 96000, 2, 16 };
	s_buffer_description description = { sizeof description, 0, period * 2, &format };
	s_buffer *buffer;
	void *samples;
	dword bytes;
	if (FAILED(DirectSoundCreateBuffer(&description, &buffer))
		|| FAILED(IDirectSoundBuffer_Lock(buffer, 0, description.bytes, &samples, &bytes, 0, 0, 0)))
		give_up("Cannot create tone");
	for (unsigned i = 0; i < period; i++)
		((short *)samples)[i] = i < period / 2 ? 4000 : -4000;
	if (FAILED(IDirectSoundBuffer_Play(buffer, 0, 0, k_play_looping)))
		give_up("Cannot play tone");
	return buffer;
}

int main()
{
	round_as_the_console();
	values_read_or_end();
	system_start();
	g_chip.mixes = 1;
	s_device *device;
	if (FAILED(DirectSoundCreate(0, &device, 0)))
		give_up("Cannot create sound device");
	s_buffer *low = tone(120), *high = tone(80);  // 48,000 samples per second give 400 and 600 Hz.
	unsigned taken = g_chip.frames;
	for (int i = 0; i < 100; i++)
	{
		kernel_pass_time(10 * k_100ns_per_millisecond);
		while (taken < g_chip.frames)
			put_bytes(g_chip.sound[++taken % k_chip_sound], sizeof g_chip.sound[0]);
		DirectSoundDoWork();
	}
	IDirectSoundBuffer_Release(low);
	IDirectSoundBuffer_Release(high);
	IDirectSound_Release(device);
	return ferror(stdout) || fclose(stdout);
}
