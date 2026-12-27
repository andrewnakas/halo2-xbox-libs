// The hardware side of a buffer: playing, pausing and stopping, and the events at positions that the title has chosen. Begin with
// c_hardware_buffer::play, and for the events with c_hardware_buffer::check_positions.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// Shares the settings and prepares the timers.
// @retail 0x382b22
c_hardware_buffer::c_hardware_buffer(c_processor *processor, c_buffer_settings *in) : c_hardware_voice(processor, in)
{
	settings = SHARE(c_buffer_settings, in);
	for (dword i = 0; i < BUFFER_TIMER_COUNT; i++)
	{
		timers[i].index = i;
		LIST_INIT(timers[i].entry);
		timers[i].voice = this;
	}
	timers[BUFFER_CHECK_STOP].flags |= TIMER_EVENT | TIMER_REPEATS;
	timers[BUFFER_FREE].flags |= TIMER_EVENT | TIMER_REPEATS;
	timers[BUFFER_CHECK_POSITIONS].flags |= TIMER_EVENT | TIMER_REPEATS;
}

// Frees the processor voices, ends the timers and gives back the settings.
// @retail 0x38308f
c_hardware_buffer::~c_hardware_buffer()
{
	free_resources();
	for (dword i = 0; i < BUFFER_TIMER_COUNT; i++)
		stop_timer(i);
	RELEASE(settings);
}

// Sets the format and takes what the buffer needs, unless it is to do that only when it plays (VOICE_TAKES_LATE). Fails as
// prepare does.
// @retail 0x382f58
HRESULT c_hardware_buffer::open()
{
	HRESULT result = c_hardware_voice::open(0);
	if (SUCCEEDED(result) && !(settings->flags & VOICE_TAKES_LATE))
		result = prepare();
	return result;
}

// Takes all that the buffer needs to play: processor voices, and pages through which the processor can read the samples. Fails if
// too few are free.
// @retail 0x382cd4
HRESULT c_hardware_buffer::prepare()
{
	HRESULT result = take_voices();
	if (SUCCEEDED(result) && !(settings->flags & VOICE_MIXES))
	{
		if (settings->flags & VOICE_PLAYS_RETURNS)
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
	if (!(flags & STATE_MAPPED))
	{
		set_flags(&flags, STATE_MAPPED);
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

// Lets the buffer play what the effects return in its mix bin: one frame of 32 samples, which the effects write anew all the time.
// @retail 0x382be3
void c_hardware_buffer::use_returns()
{
	if (!(flags & STATE_MAPPED))
	{
		set_flags(&flags, STATE_MAPPED);
		dword bytes = samples_to_bytes(FRAME_SAMPLES);
		settings->set_data((byte *)g_shared_memory[SHARED_RETURNS].address + (settings->input_mixbin - MIXBIN_RETURNS) * bytes, bytes);
		set_address(settings->play_start);
	}
}

// Plays the buffer; `play_flags` holds PLAY_ bits. A buffer that reads a mix bin always loops. Fails if too few processor voices
// or pages are free, or if the group with which it is to start is too large.
// @retail 0x382d22
HRESULT c_hardware_buffer::play(dword play_flags)
{
	if (settings->flags & VOICE_READS_MIXBIN)
		play_flags = PLAY_LOOPING;
	HRESULT result = prepare();
	if (SUCCEEDED(result) && (play_flags & PLAY_WITH_GROUP) && !(flags & (STATE_PAUSED_FOR_GROUP | STATE_STARTED)))
		result = set_pause(STATE_PAUSED_FOR_GROUP);
	if (SUCCEEDED(result))
	{
		if (settings->flags & VOICE_MIXES)
			start();
		else
		{
			dword start = (play_flags & PLAY_FROM_START) || (flags & (STATE_ANY_PAUSE | STATE_STARTED)) ? 0 : position;
			position = 0;
			if (start)
				play_from(start, play_flags);
			else
				play_range(play_flags);
			if (settings->position_event_count)
				start_timer(BUFFER_CHECK_POSITIONS, 0, 0);
		}
	}
	return result;
}

// Stops the buffer, at once or by the release of its envelopes; `stop_flags` holds STOP_ bits.
// @retail 0x382dd2
HRESULT c_hardware_buffer::stop(dword stop_flags)
{
	HRESULT result = 0;
	if ((flags & STATE_PLAYS) == STATE_PLAYS)
	{
		if (stop_flags & STOP_BY_RELEASE)
		{
			if ((stop_flags & STOP_LEAVE_LOOP) && (flags & (STATE_LOOPS | STATE_PLAYS)) == (STATE_LOOPS | STATE_PLAYS))
				result = play(0);
			if (SUCCEEDED(result))
				release_note();
		}
		else
		{
			if (!(settings->flags & VOICE_READS_MIXBIN))
				get_position(&position, 0);
			stop_voice(0);
			check_positions();
			if (settings->flags & VOICE_TAKES_LATE)
				start_timer(BUFFER_FREE, 0, 0);
		}
	}
	return result;
}

// Stops the buffer at a time, or at once if the time is 0 or has passed; `stop_flags` holds STOP_ bits.
// @retail 0x38303b
HRESULT c_hardware_buffer::stop_at(qword time, dword stop_flags)
{
	HRESULT result = 0;
	if (!time || !start_timer(BUFFER_STOP, time, stop_flags))
		result = stop(stop_flags);
	return result;
}

// Goes on at another place, `to` bytes from the beginning. Behind the end of a loop the buffer leaves the loop. A buffer that
// does not play keeps the place for its next start.
// @retail 0x382e62
HRESULT c_hardware_buffer::set_position(dword to)
{
	HRESULT result = 0;
	c_irql_level level;
	if ((flags & STATE_PLAYS) == STATE_PLAYS)
	{
		volatile dword *state = &g_processor_voices[voices[voice_count - 1]].state;
		while (*state & VOICE_STATE_NEW) {}
		if ((flags & (STATE_LOOPS | STATE_PLAYS)) == (STATE_LOOPS | STATE_PLAYS) && to >= settings->loop_start + settings->loop_length)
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

// Tells where the buffer plays, and from which place on the title may write new samples; both in bytes, and either pointer may be
// null. The second place lies ahead of the first by one frame, or by one block of the format if that is larger, and goes on at
// the start of the loop or of the buffer. In a buffer that does not play both are where it will go on.
// @retail 0x382918
HRESULT c_hardware_buffer::get_position(dword *play, dword *write)
{
	c_irql_lock lock;
	if ((flags & STATE_PLAYS) == STATE_PLAYS)
	{
		dword now = play_position_bytes();
		if (play)
			*play = now;
		if (write)
		{
			dword ahead = samples_to_bytes(FRAME_SAMPLES);
			if (ahead < settings->format.block_size)
				ahead = settings->format.block_size;
			*write = now + ahead;
			if ((flags & STATE_LOOPS) && now >= settings->loop_start && now < settings->loop_start + settings->loop_length)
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

// Pauses the buffer or lets it go on; `mode` is a PAUSE_ number. Fails for PAUSE_BEFORE_START, and if the group becomes too
// large. For a buffer that does not play it does nothing and returns `mode` itself, as the executable does.
// @retail 0x382863
HRESULT c_hardware_buffer::pause(dword mode)
{
	HRESULT result;
	c_irql_lock lock;
	if ((flags & STATE_PLAYS) == STATE_PLAYS)
	{
		if (mode == PAUSE_OVER)
			return set_pause(flags & ~(STATE_PAUSED | STATE_PAUSED_FOR_GROUP));
		if (mode == PAUSE_NOW)
			return set_pause(flags & ~STATE_PAUSED_FOR_GROUP | STATE_PAUSED);
		if (mode == PAUSE_FOR_GROUP)
			return set_pause(flags & ~STATE_PAUSED | STATE_PAUSED_FOR_GROUP);
		return E_FAIL;
	}
	return mode;
}

// Tells what the buffer does at the moment, as BUFFER_ bits.
// @retail 0x3828d6
HRESULT c_hardware_buffer::get_status(dword *status)
{
	dword state = flags;
	if ((state & STATE_PLAYS) == STATE_PLAYS)
	{
		if (state & STATE_ANY_PAUSE)
			*status = BUFFER_PAUSED;
		else
			*status = BUFFER_PLAYING;
		if (state & STATE_LOOPS)
			*status |= BUFFER_LOOPING;
	}
	else                          // one that is still stopping counts as playing: the comparison gives 1, BUFFER_PLAYING
		*status = (state & (STATE_STOPPING | STATE_HAS_VOICES)) == (STATE_STOPPING | STATE_HAS_VOICES);
	return 0;
}

// Checks whether the buffer has come to its end, and if so stops it. True if it has.
// @retail 0x3829f7
dword c_hardware_buffer::poll()
{
	dword result = notifier.is_done(NOTIFICATION_END);
	if (result)
	{
		notifier.entries[NOTIFICATION_END].state = NOTIFICATION_PENDING;
		stop_voice(0);
		if (settings->flags & VOICE_TAKES_LATE)
			start_timer(BUFFER_FREE, 0, 0);
	}
	return result;
}

// Signals the events of all positions that were passed since the last look, and those that wait for the stop if the buffer has
// stopped.
// @retail 0x382c35
void c_hardware_buffer::check_positions()
{
	if (settings->position_event_count)
	{
		dword start, end, now;
		if (format_bits & FORMAT_LOOPS)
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
		else if (now < last_position)     // the buffer has begun its loop again: first to the end, then from the start of the loop on
		{
			pass_events(end, 1);
			next_event = 0;
			pass_events(start, 0);
			pass_events(now, 1);
		}
		if (!(flags & (STATE_STOPPING | STATE_STARTED)))
		{
			stop_timer(BUFFER_CHECK_POSITIONS);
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
		if (next->position == DSBPN_OFFSETSTOP || next->position >= to)
			break;
		if (signal)
			NtSetEvent((HANDLE)next->event, 0);
		next_event++;
	}
	last_position = to;
}

// Signals the events that wait for the stop (DSBPN_OFFSETSTOP). They stand at the end of the list, because it is sorted by the
// positions.
// @retail 0x382a9f
void c_hardware_buffer::signal_stop_events()
{
	for (dword i = settings->position_event_count; i > 0; i--)
	{
		s_position_event *next = &settings->position_events[i];
		if (next[-1].position != DSBPN_OFFSETSTOP)
			break;
		NtSetEvent((HANDLE)next[-1].event, 0);
	}
}

// Begins at the start of new samples: forgets the old position and takes what the buffer needs, unless it is to do that only when
// it plays. Fails as prepare does.
// @retail 0x382f7c
HRESULT c_hardware_buffer::data_changed()
{
	HRESULT result = 0;
	position = 0;
	if (!(settings->flags & VOICE_TAKES_LATE))
		result = prepare();
	return result;
}

// Stops the buffer and lets go of its samples, because they will change. If there will be no new ones, a buffer with
// VOICE_TAKES_LATE also gives its processor voices back. Always returns 0.
// @retail 0x3830cc
HRESULT c_hardware_buffer::release_data(long has_new_data)
{
	if (!has_new_data && (settings->flags & VOICE_TAKES_LATE))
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
	for (dword i = 0; i < BUFFER_TIMER_COUNT; i++)
		if (timers[i].flags & TIMER_EVENT)
			stop_timer(i);
	unmap_data();
	keep_flags(&flags, STATE_KEPT_BY_STOP);
	return_voices();
}

// Handles the event BUFFER_FREE: gives back what the buffer has taken, if it no longer plays. The event comes again until that is
// done.
// @retail 0x383074
void c_hardware_buffer::free_if_stopped()
{
	if (flags & STATE_HAS_VOICES)
	{
		if (!(flags & (STATE_STOPPING | STATE_STARTED)))
			free_resources();
	}
	else
		stop_timer(BUFFER_FREE);
}

// Stops the buffer and takes over another format from the settings. If the new format needs another number of processor voices
// the old ones are given back first. Fails if too few are free.
// @retail 0x382fe3
HRESULT c_hardware_buffer::set_format()
{
	HRESULT result;
	long active = flags & STATE_HAS_VOICES;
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

// Starts one of the buffer's timers, or one of its events, for which the time does not count; `index` is a number from
// BUFFER_CHECK_STOP to BUFFER_PAUSE. True if it waits now, false if the time of a timer is 0 or has passed.
// @retail 0x382ad9
long c_hardware_buffer::start_timer(dword index, qword time, dword value)
{
	s_voice_timer *timer = &timers[index];
	timer->time = time;
	timer->value = value;
	return processor->start_timer(timer);
}

// Ends one of the buffer's timers or events.
// @retail 0x382b08
void c_hardware_buffer::stop_timer(dword index)
{
	processor->cancel_timer(&timers[index]);
}

// Does what one of the buffer's timers or events stands for. `value` holds the flags or the mode that it was started with.
// @retail 0x3830fd
void c_hardware_buffer::handle(dword index, dword value)
{
	switch (index)
	{
	case BUFFER_CHECK_STOP:
		check_stop();
		break;
	case BUFFER_FREE:
		free_if_stopped();
		break;
	case BUFFER_CHECK_POSITIONS:
		check_positions();
		break;
	case BUFFER_PLAY:
		play(value);
		break;
	case BUFFER_STOP:
		stop(value);
		break;
	case BUFFER_PAUSE:
		pause(value);
		break;
	}
}
