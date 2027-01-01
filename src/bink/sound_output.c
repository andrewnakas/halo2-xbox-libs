// The sound of a movie through DirectSound. Each track has a looping buffer sized for about 600 ms, filled ahead of the
// place where it plays. Begin at the end: sound_output_system gives movie.c the function sound_output_open, and that one sets
// the other functions into the track. movie_feed_sounds (movie.c) then calls sound_output_ready, sound_output_lock and
// sound_output_unlock again and again. Positions and sizes are in bytes. The player caps the game's mix bin volumes at 32767
// and converts them to hundredths of a decibel for the sound buffer.
// @flags /O2 /QIfist
#include "bink_lib.h"
#include "layout_checks.h"

int __cdecl abs(int);
double __cdecl log10(double);
void *__cdecl memcpy(void *, const void *, unsigned int);
void *__cdecl memset(void *, int, unsigned int);

// Public structures of DirectSound.
typedef struct s_wave_format       // WAVEFORMATEX
{
	u16 tag;                       // 0x0: WAVE_FORMAT_PCM
	u16 channels;                  // 0x2
	u32 rate;                      // 0x4: samples per second
	u32 bytes_per_second;          // 0x8
	u16 block_size;                // 0xc: bytes of one sample of all channels
	u16 bits;                      // 0xe: of a sample
	u16 extra_size;                // 0x10: bytes that follow this field
} s_wave_format;
CHECK_SIZE(s_wave_format, 0x14);

typedef struct s_buffer_description
{
	u32 size;                      // 0x0: of this structure
	u32 flags;                     // 0x4: DSBCAPS_...
	u32 bytes;                     // 0x8: of the sound; 0 = its memory is set later
	s_wave_format *format;         // 0xc
	const void *mixbins;           // 0x10: an s_mixbins; 0 = the usual ones
	u32 input_mixbin;              // 0x14
} s_buffer_description;
CHECK_SIZE(s_buffer_description, 0x18);

// A mix bin, and the volume in it in hundredths of a decibel.
typedef struct s_mixbin_volume { u32 mixbin; s32 volume; } s_mixbin_volume;
CHECK_SIZE(s_mixbin_volume, 0x8);
typedef struct s_mixbins { u32 count; const s_mixbin_volume *entries; } s_mixbins;
CHECK_SIZE(s_mixbins, 0x8);

typedef s32 (__stdcall *create_sound)(void *, void **device, void *);

// src/dsound
s32 __stdcall IDirectSoundBuffer_SetVolume(void *buffer, s32 volume);
s32 __stdcall IDirectSoundBuffer_SetHeadroom(void *buffer, u32 headroom);
s32 __stdcall IDirectSoundBuffer_SetMixBinVolumes(void *buffer, const s_mixbins *mixbins);
s32 __stdcall IDirectSoundBuffer_Play(void *buffer, u32, u32, u32 flags);
s32 __stdcall sound_buffer_stop(void *buffer);
s32 __stdcall IDirectSoundBuffer_GetStatus(void *buffer, u32 *status);
s32 __stdcall sound_buffer_get_play_position(void *buffer, u32 *play, u32 *write);
s32 __stdcall IDirectSoundBuffer_SetCurrentPosition(void *buffer, u32 position);
s32 __stdcall IDirectSoundBuffer_Lock(void *buffer, u32 offset, u32 size, void **first, u32 *first_size, void **second, u32 *second_size, u32 flags);
s32 __stdcall sound_buffer_set_rate(void *buffer, u32 rate);
s32 __stdcall IDirectSoundBuffer_SetMixBins(void *buffer, const s_mixbins *mixbins);
s32 __stdcall IDirectSoundBuffer_SetBufferData(void *buffer, void *data, u32 size);
s32 __stdcall IDirectSound_CreateSoundBuffer(void *device, const s_buffer_description *description, void **out, void *unused);
s32 __stdcall DirectSoundCreate(void *unused, void **out, void *unused_2);
u32 __stdcall IDirectSound_Release(void *device);
s32 __stdcall sound_buffer_unlock(void *buffer, void *first, u32 first_size, void *second, u32 second_size);
u32 __stdcall IDirectSoundBuffer_Release(void *buffer);

#define k_no_device ((void *)-1)

static void *g_player_sound_device = k_no_device;     // the DirectSound device; k_no_device = none was chosen yet
static s32 g_sound_device_is_ours;           // the player makes the device, and releases it
static s32 g_sound_device_fixed;             // another device is refused; nothing sets it
static s32 g_sound_output_unused_1;          // only ever set to 0
static create_sound g_create_sound_device;   // makes the device
static s32 g_sound_output_unused_2;          // only ever set to 0
static s32 g_sound_device_users;             // device users, including the probe and any failed buffer creations

#define OUTPUT(track) ((s_track_output *)(track)->output)

#define k_most_volume        0x7fff
#define k_most_pan           0x10000
#define k_middle_pan         0x7fff
#define k_least_decibel      (-10000)        // silence, in hundredths of a decibel
#define k_usual_bin_count    6               // the mix bins 0 to 5: the speakers
#define k_safe_distance      0x400           // the writing stops this many bytes before it meets the play position
#define k_write_unit         4               // bytes: the room for a write is rounded down to a multiple of this
#define k_reading_distance   0x400           // accept an unchanged position or an advance of fewer than this many bytes
#define k_buffer_time        600             // target duration in ms before rounding the byte capacity up
#define k_chunk_time         50              // ms: usually no less than this is written at once
#define k_buffer_unit        1024            // bytes; the size of the sound buffer is a multiple of this
#define k_chunk_unit         256             // and that of a chunk of this
#define k_late_percent       90              // percent of the rounded buffer size or of the nominal time. At either limit playback
                                             // counts as having overtaken the writing.
#define k_position_period    12              // ms that must have gone by before the positions are read again
#define k_start_timeout      50              // retry after more than this many ms without movement while waiting for the first chunk
#define DSBCAPS_CTRLFREQUENCY 0x20
#define DSBCAPS_CTRLVOLUME   0x80
#define k_dsbplay_looping    1

// Turns a volume of 0 to 32767 into hundredths of a decibel for the sound buffer. A tenth of the volume is 33 dB less, which is
// quieter than a tenth of the amplitude (20 dB less); 0 is silence.
static __inline s32 to_decibel(s32 volume)
{
	s32 result;
	float level;

	if (volume == 0)
		return k_least_decibel;
	level = volume * (1.0f / k_most_volume);
	level = (float)log10(level);
	result = (s32)ROUNDED(level * 3333.33333f);
	if (result < k_least_decibel)
		result = k_least_decibel;
	return result;
}

// Sends sample rate, volume and mix bins of a track to its sound buffer, if it has one. If no mix bins were chosen, the track
// goes to the first six, which are the speakers.
// @retail 0x3e3120
static void sound_output_update(s_track_output *output)
{
	s_mixbin_volume entries[k_most_bins];
	s_mixbins mixbins;
	u32 i;
	u32 rate;
	s32 volume;

	if (output->buffer != 0)
	{
		rate = output->rate;
		volume = output->volume;
		if (volume > k_most_volume)
			volume = k_most_volume;
		sound_buffer_set_rate(output->buffer, rate);
		IDirectSoundBuffer_SetVolume(output->buffer, to_decibel(volume));
		IDirectSoundBuffer_SetHeadroom(output->buffer, 0);
		// the mix bins, each as loud as the track
		mixbins.entries = entries;
		if (output->bin_count == 0)
		{
			mixbins.count = k_usual_bin_count;
			entries[0].mixbin = 0;
			entries[0].volume = 0;
			entries[1].mixbin = 1;
			entries[1].volume = 0;
			entries[2].mixbin = 2;
			entries[2].volume = 0;
			entries[3].mixbin = 3;
			entries[3].volume = 0;
			entries[4].mixbin = 4;
			entries[4].volume = 0;
			entries[5].mixbin = 5;
			entries[5].volume = 0;
		}
		else
		{
			mixbins.count = output->bin_count;
			for (i = 0; i < mixbins.count; i++)
			{
				entries[i].mixbin = output->bins[i];
				entries[i].volume = 0;
			}
		}
		IDirectSoundBuffer_SetMixBins(output->buffer, &mixbins);
		// and the volumes that were chosen for some of them
		if (output->bin_volume_count != 0)
		{
			mixbins.count = output->bin_volume_count;
			for (i = 0; i < mixbins.count; i++)
			{
				entries[i].mixbin = output->volume_bins[i];
				entries[i].volume = output->bin_volumes[i];
			}
			IDirectSoundBuffer_SetMixBinVolumes(output->buffer, &mixbins);
		}
	}
}

// Gets access to `bytes` bytes of the sound buffer from `offset` on; `locked` is null if that fails. Where the ring ends the part
// goes on at its start, and that piece is `locked_2`.
static __inline void lock_output(s_track_output *output, u32 offset, u32 bytes)
{
	output->locked = 0;
	output->locked_size = 0;
	IDirectSoundBuffer_Lock(output->buffer, offset, bytes, &output->locked, &output->locked_size, &output->locked_2, &output->locked_size_2, 0);
}

// Stops the sound buffer where it is.
static __inline void stop_output(s_track_output *output)
{
	sound_buffer_stop(output->buffer);
	output->paused = 1;
}

// Gives back what lock_output got. The sound library does nothing here (src/dsound/public_entries.cpp).
static __inline void unlock_output(s_track_output *output)
{
	sound_buffer_unlock(output->buffer, output->locked, output->locked_size, output->locked_2, output->locked_size_2);
}

// Fills `bytes` bytes of the sound buffer with silence, from `offset` on.
// @retail 0x3e3260
static void sound_output_clear(s_track_output *output, u32 offset, u32 bytes)
{
	u32 silence;

	lock_output(output, offset, bytes);
	silence = output->bits == 16 ? 0 : 0x80808080;          // samples of 8 bits have no sign: 80h is the middle
	memset(output->locked, silence, output->locked_size);
	if (output->locked_2 != 0)
		memset(output->locked_2, silence, output->locked_size_2);
	unlock_output(output);
}

// Reads where the sound buffer plays and where it may be written. Each try reads three times and compares the first time with
// the third: if a position has gone back, or on by 1,024 bytes or more, it tries again. So it does when a position has just
// passed the end of the ring.
// @retail 0x3e3310
static void sound_output_get_position(void *buffer, u32 *play_out, u32 *write_out)
{
	u32 play_1, write_1, play, write;

	do
	{
		sound_buffer_get_play_position(buffer, &play_1, &write_1);
		sound_buffer_get_play_position(buffer, &play, &write);
		sound_buffer_get_play_position(buffer, &play, &write);
	} while (play - play_1 >= k_reading_distance || write - write_1 >= k_reading_distance);
	*play_out = play;
	*write_out = write;
}

// Returns the way from one position in a ring of `size` bytes forward to another.
static __inline u32 distance_in_ring(u32 from, u32 to, u32 size)
{
	return from <= to ? to - from : size - from + to;
}

// Returns 1 if the sound buffer takes data; `available` says how much. Returns 0 if the track is paused or off. If the sound
// buffer has not been started yet, nothing else is tested. If it plays, the positions are read again if the last time was more
// than 12 ms ago, and the result is 0 if they make no sense. It is also 0 if there is no room, or less than a chunk; less is
// enough only if the last write has not used up all of `available`.
//
// If the last reading was longest_time or more ago, or there is as much room as most_available or more, playing counts as having
// overtaken the writing: two chunks from the hardware's write position on are filled with silence, the writing goes on after
// them, and `ran_dry` is set.
// @retail 0x3e3380
static s32 __stdcall sound_output_ready(s_track *track)
{
	u32 play, write, now, size;
	s32 play_moved, write_moved;

	if (OUTPUT(track)->paused || track->on == 0)
		return 0;
	if (OUTPUT(track)->playing == 0)
		return 1;
	write = OUTPUT(track)->last_write;
	play = OUTPUT(track)->last_play;
	if (movie_get_time() - OUTPUT(track)->last_time > k_position_period)
	{
		sound_output_get_position(OUTPUT(track)->buffer, &play, &write);
		now = movie_get_time();
		// how far the two positions have moved; if one has gone on by more than half a ring more than the other, the reading is wrong
		write_moved = distance_in_ring(OUTPUT(track)->last_write, write, OUTPUT(track)->size);
		play_moved = distance_in_ring(OUTPUT(track)->last_play, play, OUTPUT(track)->size);
		if (abs(play_moved - write_moved) > (s32)(OUTPUT(track)->size >> 1))
			return 0;
		OUTPUT(track)->last_write = write;
		OUTPUT(track)->last_play = play;
		if (now - OUTPUT(track)->last_time >= OUTPUT(track)->longest_time)
		{
			OUTPUT(track)->last_time = now;
			goto restart;
		}
		OUTPUT(track)->last_time = now;
	}
	for (;;)
	{
		// the room from the place of the next data up to the play position; distance_in_ring gives other code here
		size = play < OUTPUT(track)->position ? OUTPUT(track)->size - OUTPUT(track)->position + play : play - OUTPUT(track)->position;
		if (size < k_safe_distance)
			size = 0;
		else
			size = (size - k_safe_distance) & ~(k_write_unit - 1);
		if (size < OUTPUT(track)->chunk_size && (OUTPUT(track)->available == 0 || size == 0))
			return 0;
		if (size < OUTPUT(track)->most_available)
			break;
restart:
		// the next data comes too late, old sound may be playing already: two chunks of silence, and on after them
		track->ran_dry = 1;
		sound_output_clear(OUTPUT(track), OUTPUT(track)->last_write, OUTPUT(track)->chunk_size * 2);
		OUTPUT(track)->position = OUTPUT(track)->last_write + OUTPUT(track)->chunk_size * 2;
		if (OUTPUT(track)->position >= OUTPUT(track)->size)
			OUTPUT(track)->position -= OUTPUT(track)->size;
	}
	OUTPUT(track)->available = size;
	return 1;
}

// Gives the place in the sound buffer where the next data goes, and its size; it ends at the end of the ring at the latest.
// Returns 1, or 0 if there is no room or no access. sound_output_unlock must follow in the first case.
// @retail 0x3e3530
static s32 __stdcall sound_output_lock(s_track *track, u8 **data, u32 *size)
{
	lock_output(OUTPUT(track), OUTPUT(track)->position, OUTPUT(track)->available);
	*data = (u8 *)OUTPUT(track)->locked;
	*size = OUTPUT(track)->locked_size;
	if (OUTPUT(track)->locked != 0 && OUTPUT(track)->locked_size != 0)
		return 1;
	return 0;
}

// Lets the sound buffer play in a loop. `time` and `play` get the time and the play position of the start, and `moved` becomes 0,
// because the position has not changed since.
static __forceinline void start_playing(s_track_output *output, s32 *moved, u32 *time, u32 *play)
{
	u32 write;

	*moved = 0;
	IDirectSoundBuffer_Play(output->buffer, 0, 0, k_dsbplay_looping);
	output->paused = 0;
	*time = movie_get_time();
	sound_buffer_get_play_position(output->buffer, play, &write);
}

// Plays the sound buffer in a loop, and waits until the play position is no further than the end of the first chunk. Starts it
// again if the position has not moved at all within 50 ms. As in the original it waits without a limit and does not give way to
// other threads: when a paused movie goes on, that can keep the processor busy for half a second, until the ring has come round
// to its start. This game pauses a movie only to close it.
// @retail 0x3e35c0
static void sound_output_start(s_track_output *output)
{
	u32 play, time;
	s32 moved;

	output->playing = 1;
	start_playing(output, &moved, &time, &play);
	do
	{
		sound_buffer_get_play_position(output->buffer, &output->last_play, &output->last_write);
		if (output->last_play != play)
			moved = 1;
		else if (!moved && movie_get_time() - time > k_start_timeout)
			start_playing(output, &moved, &time, &play);
	} while (output->last_play > output->chunk_size);
	output->last_time = movie_get_time();
}

// Ends the writing: `size` bytes were written. Starts the sound buffer once first_available bytes are in it, unless the track is
// paused. With so many it is full or holds the sound of the whole movie; if the length of the movie is not known, one chunk is
// enough. Returns 1.
// @retail 0x3e3670
static s32 __stdcall sound_output_unlock(s_track *track, u32 size)
{
	OUTPUT(track)->position += size;
	if (OUTPUT(track)->position >= OUTPUT(track)->size)
		OUTPUT(track)->position -= OUTPUT(track)->size;
	OUTPUT(track)->available -= size;
	unlock_output(OUTPUT(track));
	OUTPUT(track)->locked = 0;
	if (!OUTPUT(track)->playing && !OUTPUT(track)->available && !OUTPUT(track)->paused)
		sound_output_start(OUTPUT(track));
	return 1;
}

// Sets the volume, 0 to 32767; more counts as 32767.
// @retail 0x3e3700
static void __stdcall sound_output_set_volume(s_track *track, s32 volume)
{
	if (volume > k_most_volume)
		volume = k_most_volume;
	OUTPUT(track)->volume = volume;
	sound_output_update(OUTPUT(track));
}

// Keeps the pan (left or right), at most 65536. As in the original nothing reads it, so that it has no effect on the sound.
// @retail 0x3e3730
static void __stdcall sound_output_set_pan(s_track *track, s32 pan)
{
	if (pan > k_most_pan)
		pan = k_most_pan;
	OUTPUT(track)->pan = pan;
	sound_output_update(OUTPUT(track));
}

// Sets the mix bins that the track goes to: `count` numbers in `bins`, of which the first 8 count. A count of 0 means the first
// six mix bins.
// @retail 0x3e3760
static void __stdcall sound_output_set_mixbins(s_track *track, const u32 *bins, u32 count)
{
	if (count > k_most_bins)
		count = k_most_bins;
	OUTPUT(track)->bin_count = count;
	memcpy(OUTPUT(track)->bins, bins, count * sizeof(u32));
	sound_output_update(OUTPUT(track));
}

// Sets mix bin volumes from `count` bin numbers and as many volumes. Takes the first 8 pairs and caps each volume
// at 32767 before converting it to hundredths of a decibel.
// @retail 0x3e37a0
static void __stdcall sound_output_set_mixbin_volumes(s_track *track, const u32 *bins, const s32 *volumes, u32 count)
{
	u32 i;
	s32 volume;

	if (count > k_most_bins)
		count = k_most_bins;
	OUTPUT(track)->bin_volume_count = count;
	memcpy(OUTPUT(track)->volume_bins, bins, count * sizeof(u32));
	for (i = 0; i < count; i++)
	{
		volume = volumes[i];
		if (volume > k_most_volume)
			volume = k_most_volume;
		OUTPUT(track)->bin_volumes[i] = to_decibel(volume);
	}
	sound_output_update(OUTPUT(track));
}

// Turning an active track off stops the buffer, waits for it to stop and clears it. Turning it back on starts a fresh fill.
// Playback waits for that fill and for any pause to end. Returns whether the track is on now.
// @retail 0x3e3850
static s32 __stdcall sound_output_turn_on(s_track *track, s32 on)
{
	u32 status;

	if (on)
	{
		if (track->on == 0)
		{
			OUTPUT(track)->playing = 0;
			track->on = 1;
			OUTPUT(track)->position = 0;
			OUTPUT(track)->available = OUTPUT(track)->first_available;
		}
	}
	else if (track->on)
	{
		sound_buffer_stop(OUTPUT(track)->buffer);
		do
		{
			status = 0;
			IDirectSoundBuffer_GetStatus(OUTPUT(track)->buffer, &status);
		} while (status != 0);
		IDirectSoundBuffer_SetCurrentPosition(OUTPUT(track)->buffer, 0);
		sound_output_clear(OUTPUT(track), 0, OUTPUT(track)->size);
		track->on = 0;
	}
	return track->on;
}

// Pauses the sound buffer, or plays it again if it had been started or is filled. Returns whether it is paused now.
// @retail 0x3e38e0
static s32 __stdcall sound_output_pause(s_track *track, s32 pause)
{
	if (pause)
	{
		if (OUTPUT(track)->playing)
			stop_output(OUTPUT(track));
		OUTPUT(track)->paused = 1;
	}
	else
	{
		if (OUTPUT(track)->playing || !OUTPUT(track)->available)
			sound_output_start(OUTPUT(track));
		OUTPUT(track)->paused = 0;
	}
	return OUTPUT(track)->paused;
}

// Counts one more user of the sound device, and makes the device for the first one if the game gave none. Returns 1, or 0 if
// that fails; then the user is not counted.
// @retail 0x3e3950
static s32 sound_output_open_device(void)
{
	if (++g_sound_device_users == 1)
	{
		if (g_sound_device_is_ours)
		{
			if (g_create_sound_device == 0)
			{
				g_sound_device_users = 0;
				return 0;
			}
			if (g_create_sound_device(0, &g_player_sound_device, 0) < 0)
			{
				g_sound_device_users--;
				return 0;
			}
		}
		g_sound_output_unused_2 = 0;
	}
	return 1;
}

// Gives back one use of the device; the last one releases it if it is ours.
static __inline void release_device(void)
{
	if (--g_sound_device_users == 0 && g_sound_device_is_ours && g_player_sound_device != 0 && g_player_sound_device != k_no_device)
	{
		IDirectSound_Release(g_player_sound_device);
		g_player_sound_device = k_no_device;
	}
}

// Stops and frees the sound buffer of a track with its memory. The device goes with the last track, if the player has made it.
// @retail 0x3e39a0
static void __stdcall sound_output_close(s_track *track)
{
	if (OUTPUT(track)->buffer != 0)
	{
		stop_output(OUTPUT(track));
		IDirectSoundBuffer_Release(OUTPUT(track)->buffer);
		OUTPUT(track)->buffer = 0;
		movie_memory_free(OUTPUT(track)->memory);
		release_device();
	}
}

// Makes a looping sound buffer for about 600 ms, rounded up to a multiple of 1024 bytes. `rate` is in samples per second, `bits` 8 or 16.
// Fills in the functions of `track`; its `close` gives back what was made here. Returns 1, or 0 if there is no device or no sound
// buffer. As in the original, without a sound buffer its memory is not freed, and the user of the device stays counted, so that a
// device that the player has made is never released. Nothing checks whether there was memory. `flags` is not used.
// @retail 0x3e3a10
static s32 __stdcall sound_output_open(s_track *track, u32 rate, s32 bits, s32 channels, u32 flags, s_movie *movie)
{
	s_wave_format format;
	s_buffer_description description;
	u32 movie_bytes;

	memset(track, 0, sizeof(*track));
	if (!sound_output_open_device())
		return 0;
	// the format, and the sizes of the ring and of a chunk
	OUTPUT(track)->bits = bits;
	track->bits = bits;
	OUTPUT(track)->channels = channels;
	track->channels = channels;
	OUTPUT(track)->rate = rate;
	track->rate = rate;
	format.tag = WAVE_FORMAT_PCM;
	format.channels = (u8)channels;
	format.bits = (u16)track->bits;
	format.rate = rate;
	format.bytes_per_second = (format.bits >> 3) * format.channels * rate;
	format.block_size = (u16)((format.bits >> 3) * format.channels);
	track->ran_dry = 0;
	format.extra_size = 0;
	OUTPUT(track)->size = ROUND_UP(format.bytes_per_second * k_buffer_time / 1000, k_buffer_unit);
	OUTPUT(track)->chunk_size = ROUND_UP(format.bytes_per_second * k_chunk_time / 1000, k_chunk_unit);
	OUTPUT(track)->most_available = OUTPUT(track)->size * k_late_percent / 100;
	OUTPUT(track)->longest_time = k_buffer_time * k_late_percent / 100;
	track->latency = 0;
	// the bytes of the sound of the whole movie; if its length is not known, one chunk
	if (movie->frame_rate != 0 && movie->frame_rate_divisor != 0)
		movie_bytes = (u32)((unsigned __int64)movie->frame_count * movie->frame_rate_divisor * format.bytes_per_second / movie->frame_rate);
	else
		movie_bytes = OUTPUT(track)->chunk_size;

	// Give DirectSound the player's ring as backing memory for the new buffer.
	OUTPUT(track)->memory = movie_memory_allocate(OUTPUT(track)->size);
	memset(&description, 0, sizeof(description));
	description.size = sizeof(description);
	description.flags = DSBCAPS_CTRLFREQUENCY | DSBCAPS_CTRLVOLUME;
	description.bytes = 0;
	description.format = &format;
	if (IDirectSound_CreateSoundBuffer(g_player_sound_device, &description, &OUTPUT(track)->buffer, 0) < 0)
		return 0;
	IDirectSoundBuffer_SetBufferData(OUTPUT(track)->buffer, OUTPUT(track)->memory, OUTPUT(track)->size);
	track->wanted_size = OUTPUT(track)->chunk_size;
	if (track->bits == 8)          // the ring of decoded sound holds 16 bits for each sample
		track->wanted_size = OUTPUT(track)->chunk_size * 2;
	// full volume, silence in the ring, and nothing written yet
	OUTPUT(track)->volume = k_most_volume;
	OUTPUT(track)->pan = k_middle_pan;
	OUTPUT(track)->bin_count = 0;
	OUTPUT(track)->bin_volume_count = 0;
	sound_output_update(OUTPUT(track));
	sound_output_clear(OUTPUT(track), 0, OUTPUT(track)->size);
	OUTPUT(track)->position = 0;
	OUTPUT(track)->playing = 0;
	OUTPUT(track)->first_available = movie_bytes < OUTPUT(track)->size ? movie_bytes : OUTPUT(track)->size;
	OUTPUT(track)->available = OUTPUT(track)->first_available;
	OUTPUT(track)->paused = 0;
	track->on = 1;
	// movie.c uses these callbacks except for set_volume and set_pan
	track->ready = sound_output_ready;
	track->lock = sound_output_lock;
	track->unlock = sound_output_unlock;
	track->set_volume = sound_output_set_volume;
	track->set_pan = sound_output_set_pan;
	track->pause = sound_output_pause;
	track->turn_on = sound_output_turn_on;
	track->close = sound_output_close;
	track->set_mixbins = sound_output_set_mixbins;
	track->set_mixbin_volumes = sound_output_set_mixbin_volumes;
	return 1;
}

// Sets the DirectSound device for all tracks and returns the function that opens a track: the sound system for
// movie_set_sound_system. `parameter` is the game's device, or null to ask the player to create one for the first user.
// Tests the choice by adding and releasing a user. Returns 0 if that fails or if g_sound_device_fixed bars a change
// of device.
// @retail 0x3e3c90
open_track __stdcall sound_output_system(void *parameter)
{
	if (g_player_sound_device == k_no_device)
		g_player_sound_device = parameter;
	else if (g_player_sound_device != parameter)
	{
		if (g_sound_device_fixed)
			return 0;
		g_player_sound_device = parameter;
	}
	if (g_player_sound_device != 0)
	{
		g_sound_device_is_ours = 0;
		g_sound_output_unused_1 = 0;
	}
	else
	{
		g_sound_device_is_ours = 1;
		g_create_sound_device = DirectSoundCreate;
	}
	if (!sound_output_open_device())
		return 0;
	release_device();
	return sound_output_open;
}
