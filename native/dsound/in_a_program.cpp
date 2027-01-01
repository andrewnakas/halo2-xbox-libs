// The sound library inside a program of the PC that has threads, a clock and memory of its own, such as a port of a game: what the program has to write itself.
// docs/NATIVE_GAME.md has a chapter on it. The made-up console of the folder console/ stands below the library, as it does below tune.cpp.
//
// The library belongs to a console on which one thing happens after the other. So a lock lets one thread of the program in at a time: begin with c_in_library.
// The clock of the console goes on only while somebody takes sound out of the chip: take_sound, for the thread that feeds the sound card. Samples lie wherever
// the program has them. The effects are a function of the program (echo), because the library has no code for them.
//
// The program says in words what it hears, and test_dsound.py has the same words.
#pragma push_macro("long")        // the headers of the system need that of the compiler: see native/port.h
#undef long
#include <pthread.h>
#include <time.h>
#pragma pop_macro("long")
#include <string.h>
#include "dsound_entries.h"
#include "system.h"
#include "mixer.h"
#include "message.h"
#include "rounding.h"
#include "values.h"

#define k_rate           48000                    // samples a second of all sounds here, as many as the chip plays
#define k_level          8000                     // of a sound: all of its samples are the same number
#define k_sound_length   4800
#define k_packets        200                      // for each stream,
#define k_packet_samples 480                      // of so many samples
#define k_packets_ahead  4
#define k_long_blocks    1000                     // of compressed samples in one packet: 36 bytes each
#define k_block_samples  64

// ---- one thread at a time

static pthread_mutex_t g_library_lock = PTHREAD_MUTEX_INITIALIZER;

// As long as there is one of these the thread that has made it is the only one in the library. Each call stands in a block with one: also those of a stream's
// methods, and those that only ask. The library's interrupts and deferred calls run in the clock (kernel_pass_time), and so under this lock as well.
class c_in_library
{
public:
	c_in_library() { pthread_mutex_lock(&g_library_lock); }
	~c_in_library() { pthread_mutex_unlock(&g_library_lock); }
};

// Leaves the library to the other threads for a moment. A lock alone does not see to it that each of them gets its turn.
static void rest()
{
	const timespec moment = { 0, 200000 };        // nanoseconds

	nanosleep(&moment, 0);
}

// ---- the clock, and the sound that comes out

// What the chip has played but silence, on the left and on the right: the smallest and the largest sample, and how many there were.
struct s_heard { int least[2], most[2], count[2]; };
static s_heard g_heard;
static dword g_taken;                             // frames that were taken out of the chip

// Lets the console go on for some milliseconds and takes what the chip has played meanwhile. A program with a sound card gives it the samples instead, and
// calls this whenever the card has room.
static void take_sound(dword milliseconds)
{
	c_in_library here;

	for (; milliseconds; milliseconds--)
	{
		kernel_pass_time(k_100ns_per_millisecond);
		for (; g_taken < g_chip.frames; g_taken++)
		{
			for (dword i = 0; i < k_chip_frame * 2; i++)
			{
				const int sample = g_chip.sound[(g_taken + 1) % k_chip_sound][i / 2][i % 2], side = i % 2;

				g_heard.count[side] += sample != 0;
				if (sample && (sample < g_heard.least[side] || !g_heard.least[side]))
					g_heard.least[side] = sample;
				if (sample > g_heard.most[side])
					g_heard.most[side] = sample;
			}
		}
	}
}

// ---- memory

// Room for samples. With 32 bits the chip finds any memory of the program. With 64 a physical address is too short for that, and the samples have to come from
// the memory of the console: from the part that has no gaps for the chip.
static void *room_for(dword bytes)
{
#if __SIZEOF_POINTER__ == 4
	static byte memory[0x10000];
	static dword used;

	used += bytes;
	return &memory[used - bytes];
#else
	return MmAllocateContiguousMemoryEx(bytes, 0, 0xffffffff, 0, PAGE_READWRITE);
#endif
}

static short *make_samples(dword count, short level)
{
	short *samples = (short *)room_for(count * sizeof(short));

	for (dword i = 0; i < count; i++)
		samples[i] = level;
	return samples;
}

// ---- effects

// The effects of this program: what goes to the reverb comes back in the first mix bin for returns, half as loud. A game has its rooms here.
static void echo(float bins[k_mixbins][k_chip_frame])
{
	for (dword t = 0; t < k_chip_frame; t++)
		bins[k_mixbin_returns][t] += bins[_mixbin_reverb][t] / 2;
}

// ---- the sounds

static s_wave_format one_channel()
{
	const s_wave_format format = { WAVE_FORMAT_PCM, 1, k_rate, k_rate * 2, 2, 16, 0, 0, 0 };

	return format;
}

// Makes a buffer that plays into one mix bin at full volume: `samples`, or without any the sum that the effects return in the mix bin `returned`.
static s_buffer *play_into(dword mixbin, short *samples, dword returned)
{
	s_wave_format format = one_channel();
	s_mixbin_volume entry = { mixbin, 0 };
	s_mixbins mixbins = { 1, &entry };
	s_buffer_description description = { sizeof(description), samples ? 0u : k_voice_plays_return_only, 0, samples ? &format : 0, &mixbins, returned };
	s_buffer *buffer = 0;
	c_in_library here;

	if (FAILED(DirectSoundCreateBuffer(&description, &buffer)))
		give_up("there is no buffer");
	if (samples)
		IDirectSoundBuffer_SetBufferData(buffer, samples, k_sound_length * sizeof(short));
	IDirectSoundBuffer_SetHeadroom(buffer, 0);
	IDirectSoundBuffer_Play(buffer, 0, 0, k_play_looping);
	return buffer;
}

// Plays a sound of two channels with filter mode 3 and zeros for its values, which is no filter then. A low-pass filter with these values would never stop ringing.
static s_buffer *play_two_channels(short *samples)
{
	s_wave_format format = one_channel();
	s_mixbin_volume entries[2] = { { _mixbin_front_left, 0 }, { _mixbin_front_right, 0 } };
	s_mixbins mixbins = { 2, entries };
	s_buffer_description description = { sizeof(description), 0, 0, &format, &mixbins, 0 };
	const s_filter filter = { 3, 0, { 0, 0, 0, 0 } };
	s_buffer *buffer = 0;
	c_in_library here;

	format.channels = 2;
	format.block_size *= 2;
	format.bytes_per_second *= 2;
	if (FAILED(DirectSoundCreateBuffer(&description, &buffer)))
		give_up("there is no buffer with two channels");
	IDirectSoundBuffer_SetBufferData(buffer, samples, k_sound_length * sizeof(short));
	IDirectSoundBuffer_SetHeadroom(buffer, 0);
	IDirectSoundBuffer_SetFilter(buffer, &filter);
	IDirectSoundBuffer_Play(buffer, 0, 0, k_play_looping);
	return buffer;
}

static void release(s_buffer *buffer)
{
	c_in_library here;

	IDirectSoundBuffer_Release(buffer);
}

// ---- a long packet

// Plays one packet of compressed samples on the left, 1.3 seconds. A block of 36 bytes begins with its first sample, and 63 steps of four bits lead to the
// others; no bit set means no change. The last four bits belong to no sample: here they would change the next one.
static void play_long_packet()
{
	s_wave_format format = { WAVE_FORMAT_PACKED, 1, k_rate, k_rate / k_block_samples * 36, 36, 4, 2, k_block_samples, 0 };
	s_mixbin_volume entry = { _mixbin_front_left, 0 };
	s_mixbins mixbins = { 1, &entry };
	const s_stream_description description = { 0, 1, &format, 0, 0, &mixbins };
	byte *blocks = (byte *)room_for(k_long_blocks * 36);
	s_media_packet packet = { blocks, k_long_blocks * 36, 0, 0, 0, 0 };
	c_media_object *stream = 0;

	memset(blocks, 0, k_long_blocks * 36);
	for (dword i = 0; i < k_long_blocks; i++)
	{
		*(short *)&blocks[i * 36] = k_level;
		blocks[i * 36 + 35] = 0xf0;
	}
	{
		c_in_library here;

		if (FAILED(sound_create_stream(&description, &stream)))
			give_up("there is no stream");
		IDirectSoundStream_SetHeadroom(stream, 0);
		stream->add_packet(&packet, 0);
	}
	take_sound(2000);
	c_in_library here;
	stream->release();
}

// ---- two threads of a game, each with a stream

struct s_player { pthread_t thread; dword mixbin; short level; dword packets_back; };

// Plays a stream of k_packets packets into one mix bin. It gets them back while time goes on, though nobody calls DirectSoundDoWork: k_voice_packets_at_once.
static void *play_stream(void *parameter)
{
	s_player *player = (s_player *)parameter;
	s_wave_format format = one_channel();
	s_mixbin_volume entry = { player->mixbin, 0 };
	s_mixbins mixbins = { 1, &entry };
	const s_stream_description description = { k_voice_packets_at_once, k_packets_ahead, &format, 0, 0, &mixbins };
	dword status[k_packets_ahead] = { 0 };        // of each packet: E_PENDING as long as the library has it
	short *samples;
	c_media_object *stream = 0;

	{
		c_in_library here;

		samples = make_samples(k_packet_samples, player->level);
		if (FAILED(sound_create_stream(&description, &stream)))
			give_up("there is no stream");
		IDirectSoundStream_SetHeadroom(stream, 0);
	}
	for (dword packet = 0; packet < k_packets + k_packets_ahead; rest())
	{
		dword *place = &status[packet % k_packets_ahead];
		s_media_packet next = { (byte *)samples, k_packet_samples * sizeof(short), 0, place, 0, 0 };
		c_in_library here;

		if (*place == E_PENDING)
			continue;
		if (packet >= k_packets_ahead)
			player->packets_back++;
		if (packet < k_packets)
			stream->add_packet(&next, 0);
		packet++;
	}
	c_in_library here;
	stream->release();
	return 0;
}

// ---- what is heard

static void say(const char *what)
{
	char line[200];

	put_bytes(line, snprintf(line, sizeof(line), "%s: left %d to %d, right %d to %d\n", what, g_heard.least[0], g_heard.most[0], g_heard.least[1],
		g_heard.most[1]));
	memset(&g_heard, 0, sizeof(g_heard));
}

int main()
{
	s_player players[2] = { { 0, _mixbin_front_left, 1000, 0 }, { 0, _mixbin_front_right, 2000, 0 } };
	s_device *device = 0;
	s_buffer *sound, *returned;
	short *samples;
	char line[100];

	round_as_the_console();
	values_read_or_end();
	system_start();
	g_chip.mixes = 1;
	g_mixer_effects = echo;
	for (dword minute = 0; minute < 8; minute++)                          // the console was on for longer than 32 bits can say in units of 100 ns
		kernel_pass_time(60 * 1000 * k_100ns_per_millisecond);
	if (FAILED(DirectSoundCreate(0, &device, 0)))
		give_up("there is no device");
	// the library leaves room in each mix bin for the sounds that come together there, and so each is softer. Here only one plays at a time
	for (dword mixbin = 0; mixbin < k_mixbin_count; mixbin++)
		IDirectSound_SetMixBinHeadroom(device, mixbin, 0);
	g_taken = g_chip.frames;                      // the start has taken some time, too

	// 1. Samples in the memory of the program
	samples = make_samples(k_sound_length, k_level);
	sound = play_into(_mixbin_front_left, samples, 0);
	take_sound(100);
	say("a sound");
	release(sound);
	sound = play_two_channels(samples);
	take_sound(100);
	say("two channels");
	release(sound);

	// 2. The way of a sound through the effects
	sound = play_into(_mixbin_reverb, samples, 0);
	returned = play_into(_mixbin_front_right, 0, k_mixbin_returns);
	take_sound(100);
	say("its echo");
	release(sound);
	release(returned);
	take_sound(10);
	memset(&g_heard, 0, sizeof(g_heard));

	// 3. A packet that is longer than any piece of memory without gaps in the pool of the console
	play_long_packet();
	put_bytes(line, snprintf(line, sizeof(line), "a long packet: %d samples of the same level\n", g_heard.most[0] == g_heard.least[0] ? g_heard.count[0] : 0));
	memset(&g_heard, 0, sizeof(g_heard));

	// 4. Two threads play while a third one, this one, takes the sound
	for (dword i = 0; i < 2; i++)
		if (pthread_create(&players[i].thread, 0, play_stream, &players[i]))
			give_up("there is no thread");
	for (dword playing = 1; playing; rest())
	{
		take_sound(5);
		c_in_library here;
		playing = players[0].packets_back + players[1].packets_back < 2 * k_packets;
	}
	for (dword i = 0; i < 2; i++)
		pthread_join(players[i].thread, 0);
	say("two threads");
	IDirectSound_Release(device);
	return 0;
}
