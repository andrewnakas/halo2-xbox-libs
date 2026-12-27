// Sound output of the movie player through the console's sound buffers: one looping buffer for each track,
// filled ahead of the play position, with volume, mix bins, pause and stop.
// @flags /O2 /QIfist
#include "bink_lib.h"

int __cdecl abs(int);
double __cdecl log10(double);
void *__cdecl memcpy(void *, const void *, unsigned int);
void *__cdecl memset(void *, int, unsigned int);

typedef struct s_wave_format
{
	u16 tag;
	u16 channels;                  // 0x2
	u32 rate;                      // 0x4
	u32 bytes_per_second;          // 0x8
	u16 block_size;                // 0xc
	u16 bits;                      // 0xe
	u16 extra;                     // 0x10
} s_wave_format;

typedef struct s_buffer_description
{
	u32 size;
	u32 flags;                     // 0x4
	u32 bytes;                     // 0x8
	s_wave_format *format;         // 0xc
	void *bins;                    // 0x10
	u32 input_bin;                 // 0x14
} s_buffer_description;

typedef struct s_bin { u32 bin; s32 volume; } s_bin;
typedef struct s_bins { u32 count; const s_bin *bins; } s_bins;

typedef s32 (__stdcall *create_sound)(void *, void **, void *);

s32 __stdcall sound_buffer_set_volume(void *buffer, s32 volume);
s32 __stdcall sound_buffer_set_headroom(void *buffer, u32 headroom);
s32 __stdcall sound_buffer_set_mixbin_volumes(void *buffer, const s_bins *bins);
s32 __stdcall sound_buffer_play(void *buffer, u32, u32, u32 flags);
s32 __stdcall sound_buffer_stop(void *buffer);
s32 __stdcall sound_buffer_get_status(void *buffer, u32 *status);
s32 __stdcall sound_buffer_get_play_position(void *buffer, u32 *play, u32 *write);
s32 __stdcall sound_buffer_set_play_position(void *buffer, u32 position);
s32 __stdcall sound_buffer_lock(void *buffer, u32 offset, u32 bytes, void **data, u32 *size, void **data_2, u32 *size_2, u32 flags);
s32 __stdcall sound_buffer_set_rate(void *buffer, u32 rate);
s32 __stdcall sound_buffer_set_mixbins(void *buffer, const s_bins *bins);
s32 __stdcall sound_buffer_set_data(void *buffer, void *data, u32 size);
s32 __stdcall sound_device_create_buffer(void *system, const s_buffer_description *description, void **buffer, void *);
s32 __stdcall sound_create_device(void *, void **system, void *);
u32 __stdcall sound_device_release(void *system);
s32 __stdcall sound_buffer_unlock(void *buffer, void *data, u32 size, void *data_2, u32 size_2);
u32 __stdcall sound_buffer_release(void *buffer);

static void *data_5709ec = (void *)-1;     // the sound system, -1 when none was chosen
static s32 data_5709f0;            // the sound system is ours
static s32 data_5709f4;
static s32 data_5709f8;
static create_sound data_5709fc;
static s32 data_570a08;
static s32 data_570a0c;            // users of the sound system

#define OUTPUT(sound) ((s_sound_output *)(sound)->output)

static __inline s32 to_decibel(s32 volume)
{
	s32 result;
	float level;

	if (volume == 0)
		return -10000;
	level = volume * (1.0f / 32767.0f);
	level = (float)log10(level);
	result = (s32)(__int64)(level * 3333.33333f);
	if (result < -10000)
		result = -10000;
	return result;
}

// sends rate, volume and mix bins to the buffer
static void update_3e3120(s_sound_output *output)
{
	s_bin entries[8];
	s_bins bins;
	u32 i;
	u32 rate;
	s32 volume;

	if (output->buffer != 0)
	{
		rate = output->rate;
		volume = output->volume;
		if (volume > 0x7fff)
			volume = 0x7fff;
		sound_buffer_set_rate(output->buffer, rate);
		sound_buffer_set_volume(output->buffer, to_decibel(volume));
		sound_buffer_set_headroom(output->buffer, 0);
		bins.bins = entries;
		if (output->bin_count == 0)
		{
			bins.count = 6;
			entries[0].bin = 0;
			entries[0].volume = 0;
			entries[1].bin = 1;
			entries[1].volume = 0;
			entries[2].bin = 2;
			entries[2].volume = 0;
			entries[3].bin = 3;
			entries[3].volume = 0;
			entries[4].bin = 4;
			entries[4].volume = 0;
			entries[5].bin = 5;
			entries[5].volume = 0;
		}
		else
		{
			bins.count = output->bin_count;
			for (i = 0; i < bins.count; i++)
			{
				entries[i].bin = output->bins[i];
				entries[i].volume = 0;
			}
		}
		sound_buffer_set_mixbins(output->buffer, &bins);
		if (output->bin_volume_count != 0)
		{
			bins.count = output->bin_volume_count;
			for (i = 0; i < bins.count; i++)
			{
				entries[i].bin = output->volume_bins[i];
				entries[i].volume = output->bin_volumes[i];
			}
			sound_buffer_set_mixbin_volumes(output->buffer, &bins);
		}
	}
}

static __inline void lock_output(s_sound_output *output, u32 offset, u32 bytes)
{
	output->locked = 0;
	output->locked_size = 0;
	sound_buffer_lock(output->buffer, offset, bytes, &output->locked, &output->locked_size, &output->locked_2, &output->locked_size_2, 0);
}

static __inline void stop_output(s_sound_output *output)
{
	sound_buffer_stop(output->buffer);
	output->paused = 1;
}

static __inline void unlock_output(s_sound_output *output)
{
	sound_buffer_unlock(output->buffer, output->locked, output->locked_size, output->locked_2, output->locked_size_2);
}

// fills a part of the buffer with silence
static void clear_3e3260(s_sound_output *output, u32 offset, u32 bytes)
{
	u32 silence;

	lock_output(output, offset, bytes);
	silence = output->bits == 16 ? 0 : 0x80808080;
	memset(output->locked, silence, output->locked_size);
	if (output->locked_2 != 0)
		memset(output->locked_2, silence, output->locked_size_2);
	unlock_output(output);
}

// reads the positions until two readings in a row agree
static void get_position_3e3310(void *buffer, u32 *play_out, u32 *write_out)
{
	u32 play_1, write_1, play, write;

	do
	{
		sound_buffer_get_play_position(buffer, &play_1, &write_1);
		sound_buffer_get_play_position(buffer, &play, &write);
		sound_buffer_get_play_position(buffer, &play, &write);
	} while (play - play_1 >= 0x400 || write - write_1 >= 0x400);
	*play_out = play;
	*write_out = write;
}

static s32 __stdcall ready_3e3380(s_sound *sound)
{
	u32 play, write, now, size;
	s32 play_moved, write_moved;

	if (OUTPUT(sound)->paused || sound->on == 0)
		return 0;
	if (OUTPUT(sound)->playing == 0)
		return 1;
	write = OUTPUT(sound)->last_write;
	play = OUTPUT(sound)->last_play;
	if (function_3e4560() - OUTPUT(sound)->last_time > 12)
	{
		get_position_3e3310(OUTPUT(sound)->buffer, &play, &write);
		now = function_3e4560();
		if (OUTPUT(sound)->last_write <= write)
			write_moved = write - OUTPUT(sound)->last_write;
		else
			write_moved = OUTPUT(sound)->size - OUTPUT(sound)->last_write + write;
		if (OUTPUT(sound)->last_play <= play)
			play_moved = play - OUTPUT(sound)->last_play;
		else
			play_moved = OUTPUT(sound)->size - OUTPUT(sound)->last_play + play;
		if (abs(play_moved - write_moved) > (s32)(OUTPUT(sound)->size >> 1))
			return 0;
		OUTPUT(sound)->last_write = write;
		OUTPUT(sound)->last_play = play;
		if (now - OUTPUT(sound)->last_time >= OUTPUT(sound)->max_time)
		{
			OUTPUT(sound)->last_time = now;
			goto restart;
		}
		OUTPUT(sound)->last_time = now;
	}
	for (;;)
	{
		if (play < OUTPUT(sound)->position)
			size = OUTPUT(sound)->size - OUTPUT(sound)->position + play;
		else
			size = play - OUTPUT(sound)->position;
		if (size < 0x400)
			size = 0;
		else
			size = (size - 0x400) & ~3;
		if (size < OUTPUT(sound)->chunk && (OUTPUT(sound)->available == 0 || size == 0))
			return 0;
		if (size < OUTPUT(sound)->limit)
			break;
restart:
		sound->restarted = 1;
		clear_3e3260(OUTPUT(sound), OUTPUT(sound)->last_write, OUTPUT(sound)->chunk * 2);
		OUTPUT(sound)->position = OUTPUT(sound)->last_write + OUTPUT(sound)->chunk * 2;
		if (OUTPUT(sound)->position >= OUTPUT(sound)->size)
			OUTPUT(sound)->position -= OUTPUT(sound)->size;
	}
	OUTPUT(sound)->available = size;
	return 1;
}

static s32 __stdcall lock_3e3530(s_sound *sound, u8 **data, u32 *size)
{
	lock_output(OUTPUT(sound), OUTPUT(sound)->position, OUTPUT(sound)->available);
	*data = (u8 *)OUTPUT(sound)->locked;
	*size = OUTPUT(sound)->locked_size;
	if (OUTPUT(sound)->locked != 0 && OUTPUT(sound)->locked_size != 0)
		return 1;
	return 0;
}

// plays the buffer and waits until it moves
static void start_3e35c0(s_sound_output *output)
{
	u32 play, write, time;
	s32 moved;

	output->playing = 1;
	moved = 0;
	sound_buffer_play(output->buffer, 0, 0, 1);
	output->paused = 0;
	time = function_3e4560();
	sound_buffer_get_play_position(output->buffer, &play, &write);
	do
	{
		sound_buffer_get_play_position(output->buffer, &output->last_play, &output->last_write);
		if (output->last_play != play)
			moved = 1;
		else if (!moved && function_3e4560() - time > 50)
		{
			moved = 0;
			sound_buffer_play(output->buffer, 0, 0, 1);
			output->paused = 0;
			time = function_3e4560();
			sound_buffer_get_play_position(output->buffer, &play, &write);
		}
	} while (output->last_play > output->chunk);
	output->last_time = function_3e4560();
}

static s32 __stdcall unlock_3e3670(s_sound *sound, u32 size)
{
	OUTPUT(sound)->position += size;
	if (OUTPUT(sound)->position >= OUTPUT(sound)->size)
		OUTPUT(sound)->position -= OUTPUT(sound)->size;
	OUTPUT(sound)->available -= size;
	unlock_output(OUTPUT(sound));
	OUTPUT(sound)->locked = 0;
	if (!OUTPUT(sound)->playing && !OUTPUT(sound)->available && !OUTPUT(sound)->paused)
		start_3e35c0(OUTPUT(sound));
	return 1;
}

static void __stdcall set_volume_3e3700(s_sound *sound, s32 volume)
{
	if (volume > 0x7fff)
		volume = 0x7fff;
	OUTPUT(sound)->volume = volume;
	update_3e3120(OUTPUT(sound));
}

static void __stdcall set_pan_3e3730(s_sound *sound, s32 pan)
{
	if (pan > 0x10000)
		pan = 0x10000;
	OUTPUT(sound)->pan = pan;
	update_3e3120(OUTPUT(sound));
}

static void __stdcall set_bins_3e3760(s_sound *sound, const u32 *bins, u32 count)
{
	if (count > 8)
		count = 8;
	OUTPUT(sound)->bin_count = count;
	memcpy(OUTPUT(sound)->bins, bins, count * 4);
	update_3e3120(OUTPUT(sound));
}

static void __stdcall set_bin_volumes_3e37a0(s_sound *sound, const u32 *bins, const s32 *volumes, u32 count)
{
	u32 i;
	s32 volume;

	if (count > 8)
		count = 8;
	OUTPUT(sound)->bin_volume_count = count;
	memcpy(OUTPUT(sound)->volume_bins, bins, count * 4);
	for (i = 0; i < count; i++)
	{
		volume = volumes[i];
		if (volume > 0x7fff)
			volume = 0x7fff;
		OUTPUT(sound)->bin_volumes[i] = to_decibel(volume);
	}
	update_3e3120(OUTPUT(sound));
}

static s32 __stdcall turn_on_3e3850(s_sound *sound, s32 on)
{
	u32 status;

	if (on)
	{
		if (sound->on == 0)
		{
			OUTPUT(sound)->playing = 0;
			sound->on = 1;
			OUTPUT(sound)->position = 0;
			OUTPUT(sound)->available = OUTPUT(sound)->first_available;
		}
	}
	else if (sound->on)
	{
		sound_buffer_stop(OUTPUT(sound)->buffer);
		do
		{
			status = 0;
			sound_buffer_get_status(OUTPUT(sound)->buffer, &status);
		} while (status != 0);
		sound_buffer_set_play_position(OUTPUT(sound)->buffer, 0);
		clear_3e3260(OUTPUT(sound), 0, OUTPUT(sound)->size);
		sound->on = 0;
	}
	return sound->on;
}

static s32 __stdcall pause_3e38e0(s_sound *sound, s32 pause)
{
	if (pause)
	{
		if (OUTPUT(sound)->playing)
		{
			stop_output(OUTPUT(sound));
		}
		OUTPUT(sound)->paused = 1;
	}
	else
	{
		if (OUTPUT(sound)->playing || !OUTPUT(sound)->available)
			start_3e35c0(OUTPUT(sound));
		OUTPUT(sound)->paused = 0;
	}
	return OUTPUT(sound)->paused;
}

static s32 open_system_3e3950(void)
{
	if (++data_570a0c == 1)
	{
		if (data_5709f0)
		{
			if (data_5709fc == 0)
			{
				data_570a0c = 0;
				return 0;
			}
			if (data_5709fc(0, &data_5709ec, 0) < 0)
			{
				data_570a0c--;
				return 0;
			}
		}
		data_570a08 = 0;
	}
	return 1;
}

static __inline void close_system(void)
{
	if (--data_570a0c == 0 && data_5709f0 && data_5709ec != 0 && data_5709ec != (void *)-1)
	{
		sound_device_release(data_5709ec);
		data_5709ec = (void *)-1;
	}
}

static void __stdcall close_3e39a0(s_sound *sound)
{
	if (OUTPUT(sound)->buffer != 0)
	{
		stop_output(OUTPUT(sound));
		sound_buffer_release(OUTPUT(sound)->buffer);
		OUTPUT(sound)->buffer = 0;
		function_36d420(OUTPUT(sound)->memory);
		close_system();
	}
}

static s32 __stdcall open_3e3a10(s_sound *sound, u32 rate, s32 bits, s32 channels, u32 flags, s_movie *movie)
{
	s_wave_format format;
	s_buffer_description description;
	u32 size;

	memset(sound, 0, sizeof(*sound));
	if (!open_system_3e3950())
		return 0;
	OUTPUT(sound)->bits = bits;
	sound->bits = bits;
	OUTPUT(sound)->channels = channels;
	sound->channels = channels;
	OUTPUT(sound)->rate = rate;
	sound->rate = rate;
	format.tag = 1;
	format.channels = (u8)channels;
	format.bits = (u16)sound->bits;
	format.rate = rate;
	format.bytes_per_second = (format.bits >> 3) * format.channels * rate;
	format.block_size = (u16)((format.bits >> 3) * format.channels);
	sound->restarted = 0;
	format.extra = 0;
	OUTPUT(sound)->size = (format.bytes_per_second * 600 / 1000 + 1023) & ~1023;
	OUTPUT(sound)->chunk = (format.bytes_per_second * 50 / 1000 + 255) & ~255;
	OUTPUT(sound)->limit = OUTPUT(sound)->size * 90 / 100;
	OUTPUT(sound)->max_time = 600 * 90 / 100;
	sound->latency = 0;
	if (movie->frame_rate != 0 && movie->frame_rate_divisor != 0)
		size = (u32)((unsigned __int64)movie->frame_count * movie->frame_rate_divisor * format.bytes_per_second / movie->frame_rate);
	else
		size = OUTPUT(sound)->chunk;
	OUTPUT(sound)->memory = function_36d3b0(OUTPUT(sound)->size);
	memset(&description, 0, sizeof(description));
	description.size = sizeof(description);
	description.flags = 0xa0;
	description.bytes = 0;
	description.format = &format;
	if (sound_device_create_buffer(data_5709ec, &description, &OUTPUT(sound)->buffer, 0) < 0)
		return 0;
	sound_buffer_set_data(OUTPUT(sound)->buffer, OUTPUT(sound)->memory, OUTPUT(sound)->size);
	sound->best_size = OUTPUT(sound)->chunk;
	if (sound->bits == 8)
		sound->best_size = OUTPUT(sound)->chunk * 2;
	OUTPUT(sound)->volume = 0x7fff;
	OUTPUT(sound)->pan = 0x7fff;
	OUTPUT(sound)->bin_count = 0;
	OUTPUT(sound)->bin_volume_count = 0;
	update_3e3120(OUTPUT(sound));
	clear_3e3260(OUTPUT(sound), 0, OUTPUT(sound)->size);
	OUTPUT(sound)->position = 0;
	OUTPUT(sound)->playing = 0;
	OUTPUT(sound)->first_available = size < OUTPUT(sound)->size ? size : OUTPUT(sound)->size;
	OUTPUT(sound)->available = OUTPUT(sound)->first_available;
	OUTPUT(sound)->paused = 0;
	sound->on = 1;
	sound->ready = ready_3e3380;
	sound->lock = lock_3e3530;
	sound->unlock = unlock_3e3670;
	sound->set_volume = set_volume_3e3700;
	sound->set_pan = set_pan_3e3730;
	sound->pause = pause_3e38e0;
	sound->turn_on = turn_on_3e3850;
	sound->close = close_3e39a0;
	sound->set_bins = set_bins_3e3760;
	sound->set_bin_volumes = set_bin_volumes_3e37a0;
	return 1;
}

// chooses the sound system (0: make one when needed) and checks that it works
sound_open __stdcall function_3e3c90(void *parameter)
{
	if (data_5709ec == (void *)-1)
		data_5709ec = parameter;
	else if (data_5709ec != parameter)
	{
		if (data_5709f4)
			return 0;
		data_5709ec = parameter;
	}
	if (data_5709ec != 0)
	{
		data_5709f0 = 0;
		data_5709f8 = 0;
	}
	else
	{
		data_5709f0 = 1;
		data_5709fc = sound_create_device;
	}
	if (!open_system_3e3950())
		return 0;
	close_system();
	return open_3e3a10;
}
