// The hardware side of a buffer: playing, pausing and stopping, and the events at positions that the title has chosen. Begin with
// c_hardware_buffer::play, and for the events with c_hardware_buffer::check_positions.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// Shares the settings and prepares the timers.
// @retail 0x382b22
c_hardware_buffer::c_hardware_buffer(c_processor *processor, c_buffer_settings *in) : c_hardware_voice(processor, in)
{
	settings = SHARE(c_buffer_settings, in);
	for (dword i = 0; i < k_buffer_timer_count; i++)
	{
		timers[i].index = i;
		LIST_INIT(timers[i].entry);
		timers[i].voice = this;
	}
	timers[_buffer_check_stop].flags |= k_timer_event | k_timer_repeats;
	timers[_buffer_free].flags |= k_timer_event | k_timer_repeats;
	timers[_buffer_check_positions].flags |= k_timer_event | k_timer_repeats;
}

// Frees the processor voices, ends the timers and gives back the settings.
// @retail 0x38308f
c_hardware_buffer::~c_hardware_buffer()
{
	free_resources();
	for (dword i = 0; i < k_buffer_timer_count; i++)
		stop_timer(i);
	RELEASE(settings);
}

// Sets the format and takes what the buffer needs, unless it is to do that only when it plays (k_voice_takes_late). Fails as
// prepare does.
// @retail 0x382f58
HRESULT c_hardware_buffer::open()
{
	HRESULT result = c_hardware_voice::open(0);
	if (SUCCEEDED(result) && !(settings->flags & k_voice_takes_late))
		result = prepare();
	return result;
}

// Takes all that the buffer needs to play: processor voices, and pages through which the processor can read the samples. Fails if
// too few are free.
// @retail 0x382cd4
HRESULT c_hardware_buffer::prepare()
{
	HRESULT result = take_voices();
	if (SUCCEEDED(result) && !(settings->flags & k_voice_mixes))
	{
		if (settings->flags & k_voice_plays_returns)
			use_returns();
		else if (settings->data && settings->size)
			result = map_data();
	}
	return result;
}

// Lets the processor read the samples. Fails if too few pages are free; that also stops the buffer.
// @retail 0x382b7e
HRESULT c_hardware_buffer::map_data()
{
	HRESULT result = 0;
	if (!(flags & k_state_mapped))
	{
		set_flags(&flags, k_state_mapped);
		pages = processor->pages.map(settings->data, settings->size);
		if (!pages)
			result = E_OUTOFMEMORY;
		else
			set_address(settings->play_start);
		if (FAILED(result))
			unmap_data();
	}
	return result;
}

// Lets the buffer play what the effects return in its mix bin: one frame of 32 samples, which the effects write again and again.
// @retail 0x382be3
void c_hardware_buffer::use_returns()
{
	if (!(flags & k_state_mapped))
	{
		set_flags(&flags, k_state_mapped);
		dword bytes = samples_to_bytes(k_frame_samples);
		settings->set_data((byte *)g_shared_memory[_shared_returns].address + (settings->input_mixbin - _mixbin_returns) * bytes, bytes);
		set_address(settings->play_start);
	}
}

// Plays the buffer; `play_flags` holds k_play_ bits. A buffer that was stopped goes on where it was, unless k_play_from_start is set
// or it has a reason for a pause, as with k_play_with_group: then it begins at the start. For a buffer that reads a mix bin the bits
// do not count: one that plays what the effects return always loops, and one with k_voice_mixes has no range at all. Fails if too few
// processor voices or pages are free, or if the group with which the buffer is to start is too large. In the second case it does not start,
// but counts as waiting for the group all the same (set_pause).
// @retail 0x382d22
HRESULT c_hardware_buffer::play(dword play_flags)
{
	if (settings->flags & k_voice_reads_mixbin)
		play_flags = k_play_looping;
	HRESULT result = prepare();
	if (SUCCEEDED(result) && (play_flags & k_play_with_group) && !(flags & (k_state_paused_for_group | k_state_started)))
		result = set_pause(k_state_paused_for_group);
	if (SUCCEEDED(result))
	{
		if (settings->flags & k_voice_mixes)
			start();
		else
		{
			dword start = (play_flags & k_play_from_start) || (flags & (k_state_any_pause | k_state_started)) ? 0 : position;
			position = 0;
			if (start)
				play_from(start, play_flags);
			else
				play_range(play_flags);
			if (settings->position_event_count)
				start_timer(_buffer_check_positions, 0, 0);
		}
	}
	return result;
}

// Stops the buffer, at once or by the release of its envelopes; `stop_flags` holds k_stop_ bits. Does nothing if it does not play.
// Can fail only if the buffer is to leave its loop first; then it plays on.
// @retail 0x382dd2
HRESULT c_hardware_buffer::stop(dword stop_flags)
{
	HRESULT result = 0;
	if ((flags & k_state_plays) == k_state_plays)
	{
		if (stop_flags & k_stop_by_release)
		{
			if ((stop_flags & k_stop_leave_loop) && (flags & (k_state_loops | k_state_plays)) == (k_state_loops | k_state_plays))
				result = play(0);
			if (SUCCEEDED(result))
				release_note();
		}
		else
		{
			if (!(settings->flags & k_voice_reads_mixbin))
				get_position(&position, 0);
			stop_voice(0);
			check_positions();
			if (settings->flags & k_voice_takes_late)
				start_timer(_buffer_free, 0, 0);
		}
	}
	return result;
}

// Stops the buffer at a time, or at once if the time is 0 or has passed; `stop_flags` holds k_stop_ bits. The time is a system time
// in units of 100 ns; a negative one counts from now.
// @retail 0x38303b
HRESULT c_hardware_buffer::stop_at(qword time, dword stop_flags)
{
	HRESULT result = 0;
	if (!time || !start_timer(_buffer_stop, time, stop_flags))
		result = stop(stop_flags);
	return result;
}

// Goes on at another place, `to` bytes from the beginning; the processor takes the start of the block of the format in which that lies.
// If the buffer loops and `to` is the end of the loop or lies after it, the buffer first leaves the loop; if that fails, so does the
// function. A buffer that does not play keeps the place for its next start.
// @retail 0x382e62
HRESULT c_hardware_buffer::set_position(dword to)
{
	HRESULT result = 0;
	c_irql_level level;
	if ((flags & k_state_plays) == k_state_plays)
	{
		volatile dword *state = &PROCESSOR_VOICES[voices[voice_count - 1]].state;
		while (*state & k_voice_state_new) {}
		if ((flags & (k_state_loops | k_state_plays)) == (k_state_loops | k_state_plays) && to >= settings->loop_start + settings->loop_length)
			result = play(0);
		if (SUCCEEDED(result))
		{
			dword sample = bytes_to_samples(to);
			level.raise();
			wait_for_room(voice_count * 4);
			for (dword i = 0; i < voice_count; i++)
			{
				APU(VOICE) = voices[i];
				APU(VOICE_LOCK) = 1;
				APU(VOICE_POSITION) = sample;
				APU(VOICE_LOCK) = 0;
			}
			level.lower();
		}
	}
	else
		position = to;
	check_positions();
	return result;
}

// Gets where the buffer plays, and from where on the title may write new samples; both in bytes, and either pointer may be null.
// The second place lies ahead of the first by one frame, or by one block of the format if that is larger, and goes on at the
// start of the loop or of the buffer. As in the original this second place is wrong in a loop that does not begin at 0 or at a
// multiple of its length: the start of the loop is not taken off before the remainder is calculated. In a buffer that does not
// play both are where it will go on. Always returns 0.
// @retail 0x382918
HRESULT c_hardware_buffer::get_position(dword *play, dword *write)
{
	c_irql_lock lock;
	if ((flags & k_state_plays) == k_state_plays)
	{
		dword now = play_position_bytes();
		if (play)
			*play = now;
		if (write)
		{
			dword ahead = samples_to_bytes(k_frame_samples);
			if (ahead < settings->format.block_size)
				ahead = settings->format.block_size;
			*write = now + ahead;
			if ((flags & k_state_loops) && now >= settings->loop_start && now < settings->loop_start + settings->loop_length)
			{
				*write %= settings->loop_length;
				*write += settings->loop_start;
			}
			else
				*write %= settings->size;
		}
	}
	else
	{
		if (play)
			*play = position;
		if (write)
			*write = position;
	}
	return 0;
}

// Pauses the buffer or lets it go on; `mode` is an e_pause. Fails for _pause_before_start, and if the group becomes too large; in
// that case it waits all the same (set_pause). As in the original a buffer that does not play stays as it is, and `mode` itself
// comes back: a number that is no failure.
// @retail 0x382863
HRESULT c_hardware_buffer::pause(dword mode)
{
	c_irql_lock lock;
	if ((flags & k_state_plays) == k_state_plays)
	{
		if (mode == _pause_over)
			return set_pause(flags & ~(k_state_paused | k_state_paused_for_group));
		if (mode == _pause_now)
			return set_pause(flags & ~k_state_paused_for_group | k_state_paused);
		if (mode == _pause_for_group)
			return set_pause(flags & ~k_state_paused | k_state_paused_for_group);
		return E_FAIL;
	}
	return mode;
}

// Reports playing, paused and looping flags, counting a buffer still stopping as playing.
// @retail 0x3828d6
HRESULT c_hardware_buffer::get_status(dword *status)
{
	dword state = flags;
	if ((state & k_state_plays) == k_state_plays)
	{
		if (state & k_state_any_pause)
			*status = k_buffer_paused;
		else
			*status = k_buffer_playing;
		if (state & k_state_loops)
			*status |= k_buffer_looping;
	}
	else                          // one that is still stopping counts as playing: the comparison gives 1, k_buffer_playing
		*status = (state & k_state_still_stopping) == k_state_still_stopping;
	return 0;
}

// Checks whether the buffer has ended, and if so stops it. True if it has.
// @retail 0x3829f7
dword c_hardware_buffer::poll()
{
	dword result = notifier.is_done(_notification_end);
	if (result)
	{
		notifier.entries[_notification_end].state = _notification_pending;
		stop_voice(0);
		if (settings->flags & k_voice_takes_late)
			start_timer(_buffer_free, 0, 0);
	}
	return result;
}

// Signals the events of all positions that were passed since the last look, and those that wait for the stop if the buffer has
// stopped. If the buffer is now at an earlier position than at the last look, it counts as having begun the loop again, unless the last
// position lies behind the end of the loop, as after a change of the loop.
// @retail 0x382c35
void c_hardware_buffer::check_positions()
{
	if (settings->position_event_count)
	{
		dword start, end, now;
		if (format_bits & k_format_loops)
		{
			start = settings->loop_start;
			end = settings->loop_length + start;
		}
		else
		{
			end = settings->play_length;
			start = 0;
		}
		get_position(&now, 0);
		if (now > last_position || last_position > end)
			pass_events(now, 1);
		else if (now < last_position)
		{
			// The position went back. That counts as a new round of the loop, also when the title has set it: first to the end,
			// then from the start of the loop on.
			pass_events(end, 1);
			next_event = 0;
			pass_events(start, 0);
			pass_events(now, 1);
		}
		if (!(flags & (k_state_stopping | k_state_started)))
		{
			stop_timer(_buffer_check_positions);
			signal_stop_events();
		}
	}
}

// Goes over the title's positions that lie before `to`, in bytes, and with `signal` signals their events. Ends at the first event
// that waits for the stop.
// @retail 0x382a3e
void c_hardware_buffer::pass_events(dword to, dword signal)
{
	while (next_event < settings->position_event_count)
	{
		s_position_event *next = &settings->position_events[next_event];
		if (next->position == k_dsbpn_offsetstop || next->position >= to)
			break;
		if (signal)
			NtSetEvent(next->event, 0);
		next_event++;
	}
	last_position = to;
}

// Signals the events that wait for the stop (k_dsbpn_offsetstop). They are at the end of the list, because it is sorted by the
// positions.
// @retail 0x382a9f
void c_hardware_buffer::signal_stop_events()
{
	for (dword i = settings->position_event_count; i > 0; i--)
	{
		if (settings->position_events[i - 1].position != k_dsbpn_offsetstop)
			break;
		NtSetEvent(settings->position_events[i - 1].event, 0);
	}
}

// Begins at the start of new samples: forgets the old position and takes what the buffer needs, unless it is to do that only when
// it plays. Fails as prepare does.
// @retail 0x382f7c
HRESULT c_hardware_buffer::data_changed()
{
	HRESULT result = 0;
	position = 0;
	if (!(settings->flags & k_voice_takes_late))
		result = prepare();
	return result;
}

// Stops the buffer and lets go of its samples, because they will change. If there will be no new ones, a buffer with
// k_voice_takes_late also gives its processor voices back. Always returns 0.
// @retail 0x3830cc
HRESULT c_hardware_buffer::release_data(long has_new_data)
{
	if (!has_new_data && (settings->flags & k_voice_takes_late))
		free_resources();
	else
		unmap_data();
	position = 0;
	return 0;
}

// Stops the buffer, waits until the processor has let go of it, and gives back what it has taken.
// @retail 0x382f96
void c_hardware_buffer::free_resources()
{
	stop(0);
	wait_for_stop();
	for (dword i = 0; i < k_buffer_timer_count; i++)
		if (timers[i].flags & k_timer_event)
			stop_timer(i);
	unmap_data();
	keep_flags(&flags, k_state_kept_by_stop);
	return_voices();
}

// Handles the event _buffer_free: gives back what the buffer has taken, if it no longer plays. The event comes again until that is
// done.
// @retail 0x383074
void c_hardware_buffer::free_if_stopped()
{
	if (flags & k_state_has_voices)
	{
		if (!(flags & (k_state_stopping | k_state_started)))
			free_resources();
	}
	else
		stop_timer(_buffer_free);
}

// Stops the buffer and changes to another format, that of the settings. If the new format needs another number of processor voices
// the old ones are given back first. Fails if too few are free.
// @retail 0x382fe3
HRESULT c_hardware_buffer::set_format()
{
	HRESULT result;
	long active = flags & k_state_has_voices;
	if (active)
	{
		result = stop(0);
		if (FAILED(result))
			return result;
		wait_for_stop();
		if (settings->processor_voices() != voice_count)
			free_resources();
	}
	result = c_hardware_voice::set_format();
	if (SUCCEEDED(result) && active)
		result = prepare();
	return result;
}

// Starts one of the buffer's timers or events; `index` is a number from _buffer_check_stop to _buffer_pause. `time` is a system time in
// units of 100 ns, a negative one counts from now; for an event it does not count. True if the timer or event was accepted,
// false if the time of a timer is 0 or has passed.
// @retail 0x382ad9
long c_hardware_buffer::start_timer(dword index, qword time, dword value)
{
	s_voice_timer *timer = &timers[index];
	timer->time = time;
	timer->value = value;
	return processor->start_timer(timer);
}

// Cancels a pending buffer timer or event by index and does nothing if it is no longer queued.
// @retail 0x382b08
void c_hardware_buffer::stop_timer(dword index)
{
	processor->cancel_timer(&timers[index]);
}

// Handles scheduled playback changes, position checks and cleanup after a stop using the saved flags or mode. The library never
// schedules _buffer_play or _buffer_pause.
// @retail 0x3830fd
void c_hardware_buffer::handle(dword index, dword value)
{
	switch (index)
	{
	case _buffer_check_stop:
		check_stop();
		break;
	case _buffer_free:
		free_if_stopped();
		break;
	case _buffer_check_positions:
		check_positions();
		break;
	case _buffer_play:
		play(value);
		break;
	case _buffer_stop:
		stop(value);
		break;
	case _buffer_pause:
		pause(value);
		break;
	}
}
