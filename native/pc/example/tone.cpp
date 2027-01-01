// The part of the example that calls the sound library. The kernel hands over what the sound chip plays (sound_goes_out); a program with a real sound device
// would give that to it, and this one keeps it for a file. Begin with play_tone.
#include "example.h"
#include <math.h>
#include "dsound_entries.h"
#include "title_memory.h"
#include "win32_functions.h"
#include "win32_values.h"

const dword k_rate = 44000, k_period = k_rate / k_tone_hertz;         // samples: in a second, and in one wave
const dword k_attributes = k_attribute_physical | 'T';                // memory that the sound chip can read. The letter says what it is for: the tone
const dword k_output_rate = 48000, k_heard_size = k_output_rate / 1000 * k_tone_milliseconds;

static short g_heard[k_heard_size][2];                                 // what the chip has played: left and right
static dword g_heard_count = k_heard_size;                             // of these; when all are there it does not listen

void sound_goes_out(const short *samples, dword count)
{
	for (dword i = 0; i < count && g_heard_count < k_heard_size; i++, g_heard_count++)
		memcpy(g_heard[g_heard_count], samples + 2 * i, sizeof(g_heard[0]));
}

// Writes the samples with the head of a WAV file, a public format, in front of them.
static bool write_wav(const char *path)
{
	const struct { char riff[4]; dword rest; char wave[8]; dword format_size; word format, channels; dword rate, bytes_per_second; word block, bits; char data[4];
		dword size; } head = { { 'R', 'I', 'F', 'F' }, 36 + sizeof(g_heard), { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' }, 16, WAVE_FORMAT_PCM, 2, k_output_rate,
		k_output_rate * sizeof(g_heard[0]), sizeof(g_heard[0]), 16, { 'd', 'a', 't', 'a' }, sizeof(g_heard) };
	dword written;
	void *file = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);

	if (file == INVALID_HANDLE_VALUE)
		return false;
	const bool good = WriteFile(file, &head, sizeof(head), &written, 0) && WriteFile(file, g_heard, sizeof(g_heard), &written, 0);
	CloseHandle(file);
	return good;
}

bool play_tone(const char *path)
{
	s_wave_format format = { WAVE_FORMAT_PCM, 1, k_rate, k_rate * sizeof(short), sizeof(short), 16, 0, 0, 0 };         // one channel, 16 bits
	s_buffer_description description = { sizeof(description), 0, 0, &format, 0, 0 };
	s_device *device;
	s_buffer *tone;

	if (FAILED(DirectSoundCreate(0, &device, 0)) || FAILED(IDirectSound_CreateSoundBuffer(device, &description, &tone, 0)))
		return false;
	// one wave, which the chip plays again and again. It reads the samples there, so the memory must stay
	short *samples = (short *)XMemAlloc(k_period * sizeof(short), k_attributes);
	for (dword i = 0; i < k_period; i++)
		samples[i] = (short)(16384 * sin(2 * M_PI * i / k_period));    // half as loud as it can be
	IDirectSoundBuffer_SetBufferData(tone, samples, k_period * sizeof(short));
	// the library makes each sound softer to leave room for others, by itself and in the mix bins that lead to the speakers. Here it is the only one
	IDirectSoundBuffer_SetHeadroom(tone, 0);
	IDirectSound_SetMixBinHeadroom(device, _mixbin_front_left, 0);
	IDirectSound_SetMixBinHeadroom(device, _mixbin_front_right, 0);
	IDirectSoundBuffer_Play(tone, 0, 0, k_play_looping);

	Sleep(20);                                          // until the tone is there
	for (g_heard_count = 0; g_heard_count < k_heard_size;)
		DirectSoundDoWork();                            // the library has no thread of its own. The sound goes on in these calls, too

	sound_buffer_stop(tone);
	IDirectSoundBuffer_Release(tone);
	IDirectSound_Release(device);
	XMemFree(samples, k_attributes);
	printf("%s has %u ms of %u hertz\n", path, (unsigned int)k_tone_milliseconds, (unsigned int)k_tone_hertz);
	return write_wav(path);
}
