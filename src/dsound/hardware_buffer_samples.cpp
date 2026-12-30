// The hardware side of a buffer: where its samples are, and how they begin to play. Begin with play_range. These functions are
// in a file of their own because the compiler must not see them when it compiles their callers.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// Calculates where the processor sees the samples that begin `offset` bytes after the start of the data. What the effects return
// lies in a page of its own; `offset` does not count there.
// @retail 0x3824ee
void c_hardware_buffer::set_address(dword offset)
{
	dword page;
	c_irql_lock lock;
	if (settings->flags & k_voice_plays_returns)
	{
		offset = ADDRESS_BITS(settings->data, k_page_mask);
		page = k_returns_page;
	}
	else
	{
		offset += ADDRESS_BITS(settings->data, k_page_mask);
		page = pages->first + (offset >> PAGE_SHIFT);
		offset &= k_page_mask;
	}
	address = page << PAGE_SHIFT | offset;
}

// Stops the buffer, waits until the processor has let go of it, and gives the pages of its samples back.
// @retail 0x382560
void c_hardware_buffer::unmap_data()
{
	stop(0);
	wait_for_stop();
	if (flags & k_state_mapped)
	{
		keep_flags(&flags, (word)~k_state_mapped);
		if (pages)
		{
			processor->pages.unmap(pages);
			pages = 0;
		}
	}
}

// Starts the buffer and sets where it ends: with k_play_looping it goes back to the start of the loop after the loop's last sample,
// else it ends after the last sample of all. Where it begins stays as it is; only k_play_from_start sets that to 0. A buffer that
// plays already goes on with the new end.
// @retail 0x3825a3
void c_hardware_buffer::play_range(dword play_flags)
{
	{
		dword loop_start_sample, last_sample;
		c_irql_lock lock;
		if (play_flags & k_play_looping)
		{
			// worded for the compiler: the two pointers keep the order of the loads
			dword *control = &format_bits;
			*control |= k_format_loops;
			c_buffer_settings *loop = settings;
			dword start = loop->loop_start;
			loop_start_sample = bytes_to_samples(start);
			last_sample = bytes_to_samples(loop->loop_length + start);
			set_flags(&flags, k_state_loops);
		}
		else
		{
			format_bits &= ~k_format_loops;
			loop_start_sample = 0;
			last_sample = bytes_to_samples(settings->play_length);
			keep_flags(&flags, (word)~k_state_loops);
		}
		dword step = settings->format.bits * 2 / 8;     // bytes of two samples, one for each of the two channels
		last_sample--;
		wait_for_room(voice_count * 8);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(VOICE) = voices[i];
			APU(VOICE_LOCK) = 1;
			APU(VOICE_FORMAT) = voice_format(i);
			APU(VOICE_SAMPLES) = address + i * step;
			APU(VOICE_LAST_SAMPLE) = last_sample;
			APU(VOICE_LOOP_START) = loop_start_sample;
			if (play_flags & k_play_from_start)
				APU(VOICE_POSITION) = 0;
			APU(VOICE_LOCK) = 0;
		}
	}
	start();
	stop_timer(_buffer_free);
}

// Plays from a position on, given in bytes; one within a block of the format counts as the start of the block. The processor takes
// a position only for a voice that it has begun to play. So the samples 0 to 32 are first played in a loop, silently, until the
// state of the last processor voice no longer has k_voice_state_new. Then the function sets the range, the volumes and the
// position.
// @retail 0x3826e4
void c_hardware_buffer::play_from(dword position, dword play_flags)
{
	dword volumes[k_volume_values];
	memset(volumes, 0xff, sizeof(volumes));     // silent: 0xfff in the 12 bits of each mix bin, see compute_volumes
	dword i;
	c_irql_level level;
	level.raise();
	format_bits |= k_format_loops;
	wait_for_room(voice_count * 10);
	for (i = 0; i < voice_count; i++)
	{
		APU(VOICE) = voices[i];
		APU(VOICE_LOCK) = 1;
		APU(VOICE_FORMAT) = voice_format(i);
		WRITE_VOLUMES(volumes, i);
		APU(VOICE_SAMPLES) = address;
		APU(VOICE_LAST_SAMPLE) = k_frame_samples;
		APU(VOICE_LOOP_START) = 0;
		APU(VOICE_LOCK) = 0;
	}
	level.lower();
	start();
	while (PROCESSOR_VOICES[voices[voice_count - 1]].state & k_voice_state_new) {}
	play_range(play_flags);
	level.raise();
	compute_volumes(volumes);
	dword samples = bytes_to_samples(position);
	wait_for_room(voice_count * 7);
	for (i = 0; i < voice_count; i++)
	{
		APU(VOICE) = voices[i];
		APU(VOICE_LOCK) = 1;
		WRITE_VOLUMES(volumes, i);
		APU(VOICE_POSITION) = samples;
		APU(VOICE_LOCK) = 0;
	}
	level.lower();
}
