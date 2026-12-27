// The hardware side of a voice, a buffer's or a stream's: taking processor voices, starting, pausing and stopping. Begin with
// c_hardware_voice::start. At the end stands c_notifier: the memory in which the processor reports that a voice has ended, or
// that a part of a stream was played.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern dword g_forced_ends;

#define STOP_TIMEOUT 5000000                  // half a second, in units of 100 ns

struct s_list_registers { dword top, current, next; };
extern const s_list_registers g_list_registers[VOICE_LIST_COUNT];

// Sets flags in one instruction, because the interrupt also changes them. That is what the cast is for: through the volatile
// pointer the compiler would load, change and store them.
// @retail 0x3808be
void __fastcall set_flags(volatile word *flags, word set) { *(word *)flags |= set; }

// Clears all flags but these in one instruction, because the interrupt also changes them.
// @retail 0x3824ea
void __fastcall keep_flags(volatile word *flags, word kept) { *(word *)flags &= kept; }

// Shares processor and settings; has no processor voice yet. take_voices gets them.
// @retail 0x381e93
c_hardware_voice::c_hardware_voice(c_processor *in_processor, c_voice_settings *in_settings)
{
	processor = SHARE(c_processor, in_processor);
	settings = SHARE(c_voice_settings, in_settings);
	LIST_INIT(active_entry);
	LIST_INIT(ended_entry);
	LIST_INIT(input_entry);
	LIST_INIT(inputs);
	list_index = LIST_NONE;
	for (dword i = 0; i < MAX_PROCESSOR_VOICES; i++)
		voices[i] = VOICE_NUMBER_NONE;
}

// Leaves the buffer that it plays into, and gives back settings and processor.
// @retail 0x3822cb
c_hardware_voice::~c_hardware_voice()
{
	disconnect_output();
	RELEASE(settings);
	RELEASE(processor);
}

// Sets the first values of the registers and the format. `stream` is 1 for the hardware side of a stream, 0 for that of a buffer.
// @retail 0x380900
HRESULT c_hardware_voice::open(dword stream)
{
	HRESULT result = 0;
	if (stream)
		format_bits |= FORMAT_STREAM;
	if (settings->flags & VOICE_MIXES)
		format_bits |= FORMAT_MIXES;
	if (stream)
		mode_bits |= MODE_STREAM;
	if (!(settings->flags & VOICE_READS_MIXBIN))
		format_bits |= FORMAT_PLAYS_MEMORY;
	if (settings->flags & VOICE_MIXES)
		voice_count = 1;
	else
		result = set_format();
	return result;
}

// Takes over the format from the settings. Fails if the voice has processor voices and the format needs another number of them.
// @retail 0x38094b
HRESULT c_hardware_voice::set_format()
{
	HRESULT result = 0;
	c_irql_lock lock;
	byte count = settings->processor_voices();
	if (count != voice_count)
	{
		if (flags & STATE_HAS_VOICES)
		{
			result = DSERR_INVALIDCALL;
			goto done;
		}
		voice_count = count;
	}
	switch (settings->format.tag)
	{
	case WAVE_FORMAT_PCM:
		switch (settings->format.bits)
		{
		case 8:
			sample_size = SAMPLES_8;
			break;
		case 16:
			sample_size = SAMPLES_16;
			break;
		case 24:
			sample_size = SAMPLES_24;
			break;
		case 32:
			sample_size = SAMPLES_32;
			break;
		}
		break;
	case WAVE_FORMAT_PACKED:
		sample_size = SAMPLES_PACKED;
		break;
	}
	channels_minus_one = settings->format.channels - 1;
	if (settings->format.channels == 1)
		stereo = 0;
	else
		stereo = 1;
	if (flags & STATE_HAS_VOICES)
	{
		wait_for_room(voice_count * 2);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(VOICE) = voices[i];
			APU(VOICE_FORMAT) = voice_format(i);
		}
	}
done:
	return result;
}

// Takes processor voices, if the voice has none, and sets all their registers. Fails if too few are free.
// @retail 0x381aa9
HRESULT c_hardware_voice::take_voices()
{
	HRESULT result = 0;
	c_irql_lock lock;
	if (!(flags & STATE_HAS_VOICES))
	{
		result = processor->take_voices(this);
		if (SUCCEEDED(result))
		{
			dword bins, pitch, volumes[VOLUME_VALUES];
			notifier.set_voice(voices[0]);
			set_flags(&flags, STATE_HAS_VOICES);
			compute_mixbins(&bins, &format_bits);
			compute_volumes(volumes);
			compute_pitch(&pitch);
			for (dword i = 0; i < voice_count; i++)
			{
				APU_WAIT(18 * 4);
				APU(VOICE) = voices[i];
				APU(VOICE_FORMAT) = voice_format(i);
				APU(VOICE_MODES) = mode_bits;
				APU(VOICE_ENVELOPE_2_ATTACK) = envelope_2_attack_bits;
				APU(VOICE_ENVELOPE_2_DECAY) = envelope_2_decay_bits;
				APU(VOICE_ENVELOPE_ATTACK) = envelope_attack_bits;
				APU(VOICE_ENVELOPE_DECAY) = envelope_decay_bits;
				APU(VOICE_LFO_DELAY) = lfo_delay_bits;
				APU(VOICE_LFO_DELTA) = lfo_delta_bits;
				APU(VOICE_LFO_AMOUNT) = lfo_amount_bits;
				APU(VOICE_FILTER_0) = filter_bits;
				APU(VOICE_FILTER_1) = filter_bits_2;
				APU(VOICE_MIXBINS) = bins;
				WRITE_VOLUMES(volumes, i);
				APU(VOICE_PITCH) = pitch;
				APU(VOICE_HEAD_FILTER) = VOICE_NUMBER_NONE;
			}
			if (settings->flags & VOICE_FIRST_64)
				update_head_filter(0, 0);
		}
	}
	return result;
}

// Clears the processor voices and gives them back. Does nothing if the voice has none.
// @retail 0x380a5e
void c_hardware_voice::return_voices()
{
	c_irql_lock lock;
	if (flags & STATE_HAS_VOICES)
	{
		for (dword i = 0; i < voice_count; i++)
		{
			memset(&g_processor_voices[voices[i]], 0, sizeof(s_voice_registers));
			g_processor_voices[voices[i]].next_and_pitch = voices[i];
		}
		notifier.clear();
		processor->return_voices(this);
		keep_flags(&flags, STATE_STREAM);
	}
}

// Starts the voice: puts its processor voices into the right list of the processor. If it plays into a buffer it also starts
// that. Does nothing if it has been started already.
// @retail 0x382303
void c_hardware_voice::start()
{
	c_irql_level level;
	if (!(flags & STATE_STARTED))
	{
		wait_for_stop();
		set_flags(&flags, STATE_STARTED);
		if (settings->flags & VOICE_3D)
			update_3d();
		if (settings->output)
		{
			c_hardware_buffer *output = settings->output->hardware;
			if (output && (output->settings->flags & VOICE_IS_OUTPUT))
				output->play(0);
		}

		// what the processor still has to do comes first; then the list may change
		level.raise();
		APU_WAIT(QUEUE_SIZE);
		processor->busy++;
		notifier.reset();
		if (flags & STATE_STREAM)
			format_bits |= FORMAT_STAYS;
		else
			format_bits &= ~FORMAT_STAYS;
		byte list;
		c_hardware_voice *after;
		dword place;              // a voice, or the head of a list, behind which the processor puts the next voice
		find_place(&list, &after);
		if (after)
			place = after->voices[after->voice_count - 1];
		else
			place = (list + 1) << 16 & 0x30000 | VOICE_NUMBER_NONE;   // the head of this list
		dword pause = flags & STATE_ANY_PAUSE ? VOICE_PAUSED : 0;
		// each one is put behind the same place, so the last one goes first
		wait_for_room(voice_count * 7);
		for (long i = voice_count - 1; i >= 0; i--)
		{
			dword start = start_bits & 0xffff0000 | voices[i];
			pause = pause & 0xffff0000 | voices[i];
			APU(VOICE) = voices[i];
			APU(VOICE_LOCK) = 1;
			APU(VOICE_FORMAT) = voice_format(i);
			APU(VOICE_PLACE) = place;
			APU(VOICE_START) = start;
			APU(VOICE_PAUSE) = pause;
			APU(VOICE_LOCK) = 0;
		}

		// the same in the library's own lists
		if (after)
			list_insert_head(&after->active_entry, &active_entry);
		else
			list_insert_head(&processor->active[list], &active_entry);
		list_index = list;
		APU_WAIT(QUEUE_SIZE);
		processor->busy--;
		level.lower();
		flags;                    // the executable reads them here once more, for nothing
	}
}

// Finds out into which of the processor's lists the voice belongs, and behind which other voice; 0 = at the head. A voice that
// plays into a buffer comes directly in front of that buffer, because the processor must play it first.
// @retail 0x380e6d
void c_hardware_voice::find_place(byte *list, c_hardware_voice **after)
{
	c_hardware_buffer *output;
	if (settings->output && (output = settings->output->hardware) != 0 && (((c_hardware_voice *)output)->settings->flags & VOICE_IS_OUTPUT))
	{
		*list = LIST_MIXING;
		s_list *entry = output->active_entry.prev;
		if (&processor->active[LIST_MIXING] == entry)
			*after = 0;
		else
			*after = active_voice(entry);
	}
	else
	{
		if (settings->flags & VOICE_READS_MIXBIN)
		{
			*list = LIST_MIXING;
			*after = 0;
		}
		else if (settings->flags & VOICE_FIRST_64)
		{
			*list = LIST_3D;
			*after = 0;
		}
		else
		{
			*list = LIST_PLAIN;
			*after = 0;
		}
	}
}

// Takes the voice out of the list that the processor works through, without stopping the processor. If the voice was stopped
// before, the stop is complete now. If not, it has come to its end: that is noted, and with `report` the deferred procedure looks
// at it afterwards.
// @retail 0x380ee1
void c_hardware_voice::unlink(long report)
{
	dword top = APU_AT(g_list_registers[list_index].top);
	dword current = APU_AT(g_list_registers[list_index].current);
	dword next = APU_AT(g_list_registers[list_index].next);
	s_list *list = &processor->active[list_index];
	c_hardware_voice *before, *after;
	dword before_number, after_number;
	volatile dword *link;
	dword value;

	// the voice before this one and the one behind it
	if (list == active_entry.prev)
	{
		before = 0;
		before_number = VOICE_NUMBER_NONE;
	}
	else
	{
		before = active_voice(active_entry.prev);
		before_number = before->voices[before->voice_count - 1];
	}
	if (list == active_entry.next)
	{
		after = 0;
		after_number = VOICE_NUMBER_NONE;
	}
	else
	{
		after = active_voice(active_entry.next);
		after_number = after->voices[0];
	}

	// whoever leads to this voice leads to the one behind it from now on
	if (before)
	{
		link = (dword *)&g_processor_voices[before_number].next_and_pitch;
		value = *link & 0xffff0000 | after_number;
		*link = value;
	}
	else
	{
		top = after_number;
		APU_AT(g_list_registers[list_index].top) = top;
	}

	// its own processor voices stand alone again: each one is its own next one
	dword i = 0;
	long is_current = 0, is_next = 0;
	for (; i < voice_count; i++)
	{
		if (current == voices[i])
			is_current = 1;
		if (next == voices[i])
			is_next = 1;
		link = (dword *)&g_processor_voices[voices[i]].next_and_pitch;
		value = *link & 0xffff0000 | voices[i];
		*link = value;
	}

	// if the processor is just at this voice, or comes to it next, it is sent on
	if (is_current)
	{
		if (after)
		{
			current = after_number;
			next = g_processor_voices[after_number].next_and_pitch;
			next &= 0xffff;
			if (next == VOICE_NUMBER_NONE)
				next = top;
			after_number = next;
		}
		else
		{
			current = VOICE_NUMBER_NONE;
			after_number = top;
		}
		APU_AT(g_list_registers[list_index].current) = current;
		APU_AT(g_list_registers[list_index].next) = after_number;
	}
	else if (is_next)
	{
		if (after)
			next = after_number;
		else
			next = top;
		APU_AT(g_list_registers[list_index].next) = next;
	}

	// the same in the library's own list
	list_unlink(&active_entry);
	list_index = LIST_NONE;

	// a stop is complete, or an end is noted and reported
	if (flags & STATE_STOPPING)
		keep_flags(&flags, (word)~STATE_STOPPING);
	else
	{
		notifier.entries[NOTIFICATION_END].state = NOTIFICATION_WRITTEN;
		if (report)
		{
			list_insert_before(&processor->ended, &ended_entry);
			processor->interrupts |= INTERRUPT_VOICES;
			KeInsertQueueDpc(&processor->dpc, 0, 0);
		}
	}
}

// Stops the voice, and the buffer into which it plays if nothing else plays into that. The processor lets go of the voice a
// little later; with `wait` the function returns only then, else check_stop looks after it.
// @retail 0x381ef8
void c_hardware_voice::stop_voice(dword wait)
{
	c_irql_level level;
	set_pause(flags & ~STATE_PAUSED_FOR_GROUP);
	if ((flags & STATE_PLAYS) == STATE_PLAYS)
	{
		level.raise();
		processor->busy++;
		keep_flags(&flags, STATE_KEPT_BY_STOP);
		format_bits &= ~(FORMAT_STAYS | FORMAT_LOOPS);
		if (list_index < VOICE_LIST_COUNT)     // not LIST_NONE
		{
			set_flags(&flags, STATE_STOPPING);
			wait_for_room(voice_count * 3);
			for (dword i = 0; i < voice_count; i++)
			{
				APU(VOICE) = voices[i];
				APU(VOICE_FORMAT) = voice_format(i);
				APU(VOICE_STOP) = voices[i];
			}
		}
		processor->busy--;
		KeQuerySystemTime(&stop_time);
		if (!wait)
			start_timer(CHECK_STOP, 0, 0);
		if (settings->output)
		{
			c_hardware_buffer *output = settings->output->hardware;
			if (output && (output->settings->flags & VOICE_IS_OUTPUT))
			{
				s_list *entry;
				for (entry = output->inputs.next; entry != &output->inputs; entry = entry->next)
				{
					if ((input_voice(entry)->flags & STATE_PLAYS) == STATE_PLAYS)
						goto used;
				}
				output->stop(0);
			}
		}
	used:
		level.lower();
	}
	else if (!(flags & STATE_STOPPING))
		stop_timer(CHECK_STOP);
	if (wait)
		wait_for_stop();
}

// Waits until a voice that was stopped has left the processor's list, at most half a second: then check_stop takes it out.
// @retail 0x381e0e
void c_hardware_voice::wait_for_stop()
{
	if (flags & STATE_HAS_VOICES)
	{
		while (flags & STATE_STOPPING)
			check_stop();
	}
}

// Handles the event CHECK_STOP: takes a voice out of the processor's list if it was stopped half a second ago and still stands
// there. The event comes again until the voice has left the list.
// @retail 0x3811a6
void c_hardware_voice::check_stop()
{
	LARGE_INTEGER now;
	KeQuerySystemTime(&now);
	if ((flags & (STATE_STOPPING | STATE_HAS_VOICES)) == (STATE_STOPPING | STATE_HAS_VOICES))
	{
		if (now.QuadPart >= stop_time.QuadPart + STOP_TIMEOUT)
			end_now();
	}
	else
		stop_timer(CHECK_STOP);
}

// Takes a voice out of the processor's list that does not leave it by itself, while the processor passes over the voices. Then
// looks at what the voice has played.
// @retail 0x3810bd
void c_hardware_voice::end_now()
{
	c_irql_lock lock;
	g_forced_ends++;
	long was_running = processor->set_idle(1);
	if ((flags & (STATE_STOPPING | STATE_HAS_VOICES)) == (STATE_STOPPING | STATE_HAS_VOICES))
		unlink(0);
	if (was_running)
		processor->set_idle(0);
	poll();
}

// Begins the release of the envelopes; the voice ends when that is over. Does nothing if the voice does not play.
// @retail 0x381122
void c_hardware_voice::release_note()
{
	c_irql_lock lock;
	if ((flags & STATE_PLAYS) == STATE_PLAYS)
	{
		set_flags(&flags, STATE_RELEASED);
		format_bits &= ~FORMAT_STAYS;
		wait_for_room(voice_count * 3);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(VOICE) = voices[i];
			APU(VOICE_FORMAT) = voice_format(i);
			APU(VOICE_RELEASE) = voices[i];
		}
	}
}

// Sets the reasons for a pause; `how` holds bits of STATE_ANY_PAUSE, all others are ignored. Without any reason the voice goes
// on. Fails if the voice is to wait for a group and that becomes too large; the voice pauses all the same.
// @retail 0x3811fa
HRESULT c_hardware_voice::set_pause(dword how)
{
	HRESULT result = 0;
	c_irql_lock lock;
	how &= STATE_ANY_PAUSE;
	if ((flags & STATE_ANY_PAUSE) != how)
	{
		if ((how & STATE_PAUSED_FOR_GROUP) != (flags & STATE_PAUSED_FOR_GROUP))
		{
			if (how & STATE_PAUSED_FOR_GROUP)
				result = processor->join_group(this);
			else
				processor->leave_group(this);
		}
		if (((flags & STATE_ANY_PAUSE) != 0) != (how != 0) && (flags & STATE_PLAYS) == STATE_PLAYS)
		{
			dword count = voice_count;
			dword value = how ? VOICE_PAUSED : 0;
			wait_for_room(count);
			for (dword i = 0; i < voice_count; i++)
				APU(VOICE_PAUSE) = value & 0xffff0000 | voices[i];
		}
		keep_flags(&flags, (word)~STATE_ANY_PAUSE);
		set_flags(&flags, (word)how);
	}
	return result;
}

// Returns the place in the samples at which the processor is, in bytes. It goes back when a loop begins again. 0 if the voice has
// no processor voices, or if the processor has not begun with it yet.
// @retail 0x38185a
dword c_hardware_voice::play_position_bytes()
{
	dword result = 0;
	c_irql_lock lock;
	if ((flags & STATE_HAS_VOICES) && !(g_processor_voices[voices[voice_count - 1]].state & VOICE_STATE_NEW))
	{
		APU_WAIT(3 * 4);
		APU(VOICE) = voices[0];
		APU(VOICE_LOCK) = 1;
		dword samples = g_processor_voices[voices[0]].position & VOICE_POSITION_BITS;
		APU(VOICE_LOCK) = 0;
		result = samples_to_bytes(samples);
	}
	return result;
}

// Marks all notifications as not written yet.
// @retail 0x3808e4
void c_notifier::reset()
{
	for (dword i = 0; i < count; i++)
		entries[i].state = NOTIFICATION_PENDING;
}

// Chooses `count` notifications from number `first` on and resets them.
// @retail 0x381a74
void c_notifier::set(dword first, dword in_count)
{
	entries = &((s_notification *)g_shared_memory[SHARED_NOTIFICATIONS].address)[first];
	count = in_count;
	reset();
}

// Chooses the four notifications of a processor voice.
// @retail 0x381a92
void c_notifier::set_voice(word voice)
{
	set(voice * NOTIFICATIONS_PER_VOICE + FIRST_VOICE_NOTIFICATION, NOTIFICATIONS_PER_VOICE);
}
