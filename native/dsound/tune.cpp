// Plays a tune through the sound library and writes a WAV file to standard output. Set RETAIL_XBE to your default.xbe first.
// For two tones without the game see docs/examples/tune.cpp and the commands in docs/NATIVE.md.
//
//   build/native/x86-32-clang/tune > build/tune.wav
//
// Begin with main. The program does what a game does, in this order: it makes the device, starts the hum, then plays notes and feeds the stream
// while calling DirectSoundDoWork. Below the library the made-up console of the folder console/ stands in for the real one; play_for shows what a
// port has to do there: the clock goes on, the chip plays another 32 samples, and somebody takes them away.
//
// Three sounds take part: a plucked string for the melody, which is a buffer that plays once for each note; two soft voices, a stream that gets its
// samples in packets and has an envelope and a filter; and a humming that goes in a circle around the listener.
#include <string.h>
#include "dsound_entries.h"
#include "system.h"
#include "message.h"
#include "rounding.h"
#include "values.h"

#define k_rate           22050                    // samples a second of all sounds here
#define k_beat           250                      // milliseconds
#define k_string_period  100                      // samples: the string sounds with k_rate / 100 = 220.5 hertz
#define k_string_length  (2 * k_rate)
#define k_hum_length     1024
#define k_packet_samples (k_rate / 5)             // of each channel in a packet of the stream

static short *g_string, *g_hum, *g_soft;          // the samples

// ---- the output

static uint32_t g_taken;                          // last frame accounted for, including those skipped at startup

// Lets time pass. The kernel calls the library's interrupts and timers meanwhile, and the chip mixes a frame of 32 samples every 2/3 millisecond.
static void play_for(uint32_t milliseconds)
{
	for (; milliseconds; milliseconds--)
	{
		kernel_pass_time(k_100ns_per_millisecond);
		for (; g_taken < g_chip.frames; g_taken++)
			put_bytes(g_chip.sound[(g_taken + 1) % k_chip_sound], sizeof(g_chip.sound[0]));
		if (milliseconds % 10 == 0)
			DirectSoundDoWork();
	}
}

// Writes the head of a WAV file, a public format: 16 bits, two channels, 48,000 samples a second.
static void put_head(uint32_t milliseconds)
{
	uint32_t size = milliseconds * (k_processor_rate / 1000) * 4;
	struct { char riff[4]; uint32_t rest; char wave[8]; uint32_t format_size; uint16_t tag, channels; uint32_t rate, bytes_per_second;
		uint16_t block, bits; char data[4]; uint32_t size; } head = { { 'R', 'I', 'F', 'F' }, 36 + size, { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' },
		16, 1, 2, k_processor_rate, k_processor_rate * 4, 4, 16, { 'd', 'a', 't', 'a' }, size };

	put_bytes(&head, sizeof(head));
}

// ---- the samples. They are memory of the program, which has to stay there as long as something plays it

static short *room_for(uint32_t samples) { return (short *)ExAllocatePoolWithTag(samples * sizeof(short), k_program_tag); }

// A plucked string after Karplus and Strong: noise goes round in a circle, and each new sample is a slightly reduced mean of two neighbors.
static void make_string()
{
	uint32_t noise = 1, i;

	g_string = room_for(k_string_length);
	for (i = 0; i <= k_string_period; i++)
	{
		noise = noise * 1103515245 + 12345;
		g_string[i] = (short)((int)(noise >> 16 & 0x7fff) - 0x4000);
	}
	for (; i < k_string_length; i++)
		g_string[i] = (short)((g_string[i - k_string_period] + g_string[i - k_string_period - 1]) * 511 / 1024);
}

// One sample of a wave that goes up and down on straight lines, 2 * height at most from one end to the other.
static int triangle(uint32_t position, uint32_t period, int height)
{
	int place = (int)(position % period * 4 * height / period);

	return place < 2 * height ? place - height : 3 * height - place;
}

static void make_hum()
{
	uint32_t i;

	g_hum = room_for(k_hum_length);
	for (i = 0; i < k_hum_length; i++)
		g_hum[i] = (short)(triangle(i, 128, 6000) + triangle(i, 64, 3000));
}

// The next samples of the soft voices: the left period is twice the string period, the right pitch about a fifth above the left.
static void make_soft(uint32_t packet)
{
	uint32_t i;

	if (g_soft == 0)
		g_soft = room_for(4 * 2 * k_packet_samples);          // four packets
	for (i = 0; i < k_packet_samples; i++)
	{
		uint32_t position = packet * k_packet_samples + i;

		g_soft[(packet % 4 * k_packet_samples + i) * 2] = (short)triangle(position, 200, 8000);
		g_soft[(packet % 4 * k_packet_samples + i) * 2 + 1] = (short)triangle(position, 133, 8000);
	}
}

// ---- the voices

static s_wave_format plain_format(word channels)
{
	s_wave_format format = { WAVE_FORMAT_PCM, channels, k_rate, k_rate * channels * 2u, (word)(channels * 2), 16, 0, 0, 0 };

	return format;
}

// Makes a buffer that plays samples of one channel.
static s_buffer *make_buffer(dword flags, short *samples, uint32_t count)
{
	s_wave_format format = plain_format(1);
	s_buffer_description description = { sizeof(description), flags, 0, &format, 0, 0 };
	s_buffer *buffer = 0;

	if (FAILED(DirectSoundCreateBuffer(&description, &buffer)) || FAILED(IDirectSoundBuffer_SetBufferData(buffer, samples, count * sizeof(short))))
		give_up("there is no buffer");
	return buffer;
}

static dword g_soft_status[4];                    // of the four packets: E_PENDING as long as the library has one

// Makes the stream for the soft voices. They get loud in half a second, and silent in as much time when the stream is to end.
static c_media_object *make_stream()
{
	s_wave_format format = plain_format(2);
	s_stream_description description = { 0, 4, &format, 0, 0, 0 };
	s_envelope envelope = { 1, 2, 0, 47, 0, 0, 47, 255, 0, 0 };          // for the volume, from the attack on; the times count in 1/93.75 s
	// a low pass for each channel: -4096 for each octave below 8,000 Hz, and no resonance
	s_filter filter = { 1, 0, { (dword)-9000 & 0xffff, 0x8000, (dword)-9000 & 0xffff, 0x8000 } };
	c_media_object *stream = 0;

	if (FAILED(sound_create_stream(&description, &stream)))
		give_up("there is no stream");
	IDirectSoundStream_SetEG(stream, &envelope);
	IDirectSoundStream_SetFilter(stream, &filter);
	IDirectSoundStream_SetVolume(stream, -900);
	return stream;
}

// Gives the stream new packets in place of those that have come back.
static void feed(c_media_object *stream)
{
	static uint32_t packet;

	while (packet < 4 || g_soft_status[packet % 4] != E_PENDING)
	{
		s_media_packet next;

		make_soft(packet);
		memset(&next, 0, sizeof(next));
		next.data = (byte *)&g_soft[packet % 4 * 2 * k_packet_samples];
		next.size = 2 * k_packet_samples * sizeof(short);
		next.status = &g_soft_status[packet % 4];
		stream->add_packet(&next, 0);
		packet++;
	}
}

int main()
{
	// the melody: for each beat how many samples a second the string plays, 0 = no new note
	static const word melody[] = { 22050, 0, 26222, 29433, 33038, 0, 29433, 26222, 24750, 0, 29433, 0, 22050, 26222, 33038, 0, 39289, 0, 33038, 29433,
		26222, 0, 24750, 29433, 22050, 0, 0, 0 };
	// eight places in a circle around the listener, who looks along z; x is to the right
	static const float circle[8][2] = { { 0, 3 }, { 2, 2 }, { 3, 0 }, { 2, -2 }, { 0, -3 }, { -2, -2 }, { -3, 0 }, { -2, 2 } };
	const uint32_t beats = sizeof(melody) / sizeof(melody[0]);
	s_device *device = 0;
	s_buffer *string, *hum;
	c_media_object *soft;

	round_as_the_console();
	values_read_or_end();
	system_start();
	g_chip.mixes = 1;
	DirectSoundUseLightHRTF4Channel();
	if (FAILED(DirectSoundCreate(0, &device, 0)))
		give_up("there is no device");
	g_taken = g_chip.frames;                      // the start has taken some time, too

	make_string();
	make_hum();
	string = make_buffer(0, g_string, k_string_length);
	hum = make_buffer(k_voice_3d, g_hum, k_hum_length);
	soft = make_stream();
	IDirectSoundBuffer_SetVolume(hum, -600);
	IDirectSoundBuffer_Play(hum, 0, 0, k_play_looping);

	put_head(beats * k_beat);
	for (uint32_t beat = 0; beat < beats; beat++)
	{
		if (melody[beat])
		{
			sound_buffer_set_rate(string, melody[beat]);
			IDirectSoundBuffer_Play(string, 0, 0, k_play_from_start);
		}
		IDirectSoundBuffer_SetPosition(hum, circle[beat % 8][0], 0, circle[beat % 8][1], 0);
		if (beat < beats - 4)
			feed(soft);
		else if (beat == beats - 4)
			IDirectSoundStream_FlushEx(soft, 0, k_flush_by_release);
		play_for(k_beat);
	}

	soft->release();
	IDirectSoundBuffer_Release(string);
	IDirectSoundBuffer_Release(hum);
	IDirectSound_Release(device);
	return 0;
}
