// The hardware side of a voice, a buffer's or a stream's: taking processor voices, starting, pausing and stopping. Begin with
// c_hardware_voice::start. At the end is c_notifier: the memory in which the processor reports that a voice has ended, or
// that a part of a stream was played.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"
#include "layout_checks.h"

extern dword g_forced_ends;                     // how often a voice was stopped by force; nothing reads it

#define k_stop_timeout 5000000                  // half a second, in units of 100 ns

struct s_list_registers { dword top, current, next; };
CHECK_SIZE(s_list_registers, 0xc);
extern const s_list_registers g_list_registers[k_voice_list_count];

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
	list_index = _list_none;
	for (dword i = 0; i < k_max_processor_voices; i++)
		voices[i] = k_voice_number_none;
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
		format_bits |= k_format_stream;
	if (settings->flags & k_voice_mixes)
		format_bits |= k_format_mixes;
	if (stream)
		mode_bits |= k_mode_stream;
	if (!(settings->flags & k_voice_reads_mixbin))
		format_bits |= k_format_plays_memory;
	if (settings->flags & k_voice_mixes)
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
		if (flags & k_state_has_voices)
		{
			result = k_dserr_invalidcall;
			goto done;
		}
		voice_count = count;
	}
	// the size of a sample, and mono or stereo
	switch (settings->format.tag)
	{
	case WAVE_FORMAT_PCM:
		switch (settings->format.bits)
		{
		case 8:
			sample_size = k_samples_8;
			break;
		case 16:
			sample_size = k_samples_16;
			break;
		case 24:
			sample_size = k_samples_24;
			break;
		case 32:
			sample_size = k_samples_32;
			break;
		}
		break;
	case WAVE_FORMAT_PACKED:
		sample_size = k_samples_packed;
		break;
	}
	channels_minus_one = settings->format.channels - 1;
	if (settings->format.channels == 1)
		stereo = 0;
	else
		stereo = 1;
	// the processor voices, if it has them already
	if (flags & k_state_has_voices)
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

// Takes processor voices, if the voice has none, and sets their registers for format, sound and mix bins. Where the samples are
// is not set here: the hardware side of the buffer or of the stream does that. Fails if too few processor voices are free.
// @retail 0x381aa9
HRESULT c_hardware_voice::take_voices()
{
	HRESULT result = 0;
	c_irql_lock lock;
	if (!(flags & k_state_has_voices))
	{
		result = processor->take_voices(this);
		if (SUCCEEDED(result))
		{
			dword bins, pitch, volumes[k_volume_values];
			notifier.set_voice(voices[0]);
			set_flags(&flags, k_state_has_voices);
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
				APU(VOICE_HEAD_FILTER) = k_voice_number_none;
			}
			if (settings->flags & k_voice_first_64)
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
	if (flags & k_state_has_voices)
	{
		for (dword i = 0; i < voice_count; i++)
		{
			memset(&PROCESSOR_VOICES[voices[i]], 0, sizeof(s_voice_registers));
			PROCESSOR_VOICES[voices[i]].next_and_pitch = voices[i];
		}
		notifier.clear();
		processor->return_voices(this);
		keep_flags(&flags, k_state_stream);
	}
}

// Starts the voice: puts its processor voices into the right list of the processor. If the voice has a reason for a pause they
// wait there. If it plays into a buffer it also starts that. Does nothing if it has been started already. The processor voices
// must have been taken before (take_voices).
// @retail 0x382303
void c_hardware_voice::start()
{
	c_irql_level level;
	if (!(flags & k_state_started))
	{
		wait_for_stop();
		set_flags(&flags, k_state_started);
		if (settings->flags & k_voice_3d)
			update_3d();
		if (settings->output)
		{
			c_hardware_buffer *output = settings->output->hardware;
			if (output && (output->settings->flags & k_voice_is_output))
				output->play(0);
		}

		// what the processor still has to do comes first; then the list may change
		level.raise();
		APU_WAIT(k_queue_size);
		processor->busy++;
		notifier.reset();
		if (flags & k_state_stream)
			format_bits |= k_format_stays;
		else
			format_bits &= ~k_format_stays;
		byte list;
		c_hardware_voice *after;
		dword place;              // where the processor puts the next voice: after this processor voice, or at the head of the list
		find_place(&list, &after);
		if (after)
			place = after->voices[after->voice_count - 1];
		else
			place = PLACE_AT_HEAD(list);
		dword pause = flags & k_state_any_pause ? k_voice_paused : 0;
		// each one is put after the same place, so the last one goes first
		wait_for_room(voice_count * 7);
		for (long i = voice_count - 1; i >= 0; i--)
		{
			dword start = start_bits & ~k_voice_number_mask | voices[i];
			pause = pause & ~k_voice_number_mask | voices[i];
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
		APU_WAIT(k_queue_size);
		processor->busy--;
		level.lower();
		flags;                    // read once more, for nothing
	}
}

// Finds out into which of the processor's lists the voice belongs, and after which other voice; 0 = at the head. A voice that
// plays into a buffer comes directly in front of that buffer, because the processor must play it first.
// @retail 0x380e6d
void c_hardware_voice::find_place(byte *list, c_hardware_voice **after)
{
	c_hardware_buffer *output;
	if (settings->output && (output = settings->output->hardware) != 0 && (((c_hardware_voice *)output)->settings->flags & k_voice_is_output))
	{
		*list = _list_mixing;
		s_list *entry = output->active_entry.prev;
		if (&processor->active[_list_mixing] == entry)
			*after = 0;
		else
			*after = active_voice(entry);
	}
	else
	{
		if (settings->flags & k_voice_reads_mixbin)
		{
			*list = _list_mixing;
			*after = 0;
		}
		else if (settings->flags & k_voice_first_64)
		{
			*list = _list_3d;
			*after = 0;
		}
		else
		{
			*list = _list_plain;
			*after = 0;
		}
	}
}

// Links a processor voice to the one that the processor plays after it. The pitch in the high half stays.
__forceinline void set_next_voice(dword number, dword next)
{
	volatile dword *link = &PROCESSOR_VOICES[number].next_and_pitch;
	dword value = *link & ~k_voice_number_mask | next;
	*link = value;
}

// Notes that the voice is out of the processor's list, as the last step of `unlink`. A stop that was under way is complete; else the
// voice has ended, which is noted as the processor would do it, and with `report` the deferred procedure looks at the voice
// afterward.
__forceinline void c_hardware_voice::note_stop_or_end(long report)
{
	if (flags & k_state_stopping)
		keep_flags(&flags, (word)~k_state_stopping);
	else
	{
		notifier.entries[_notification_end].state = _notification_written;
		if (report)
		{
			list_insert_before(&processor->ended, &ended_entry);
			processor->interrupts |= k_interrupt_voices;
			KeInsertQueueDpc(&processor->dpc, 0, 0);
		}
	}
}

// Takes the voice out of the list that the processor works through, without stopping the processor. If the voice was stopped
// before (k_state_stopping), the stop is complete now. If not, it has ended: that is noted as the processor would do it,
// and with `report` the deferred procedure looks at the voice afterward.
// @retail 0x380ee1
void c_hardware_voice::unlink(long report)
{
	dword top = APU_AT(g_list_registers[list_index].top);
	dword current = APU_AT(g_list_registers[list_index].current);
	dword next = APU_AT(g_list_registers[list_index].next);
	s_list *list = &processor->active[list_index];
	c_hardware_voice *before, *after;
	dword before_number, after_number;

	// the voice before this one and the one after it
	if (list == active_entry.prev)
	{
		before = 0;
		before_number = k_voice_number_none;
	}
	else
	{
		before = active_voice(active_entry.prev);
		before_number = before->voices[before->voice_count - 1];
	}
	if (list == active_entry.next)
	{
		after = 0;
		after_number = k_voice_number_none;
	}
	else
	{
		after = active_voice(active_entry.next);
		after_number = after->voices[0];
	}

	// whoever leads to this voice leads to the one after it from now on
	if (before)
		set_next_voice(before_number, after_number);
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
		set_next_voice(voices[i], voices[i]);
	}

	// if the processor is just at this voice, or comes to it next, it is sent on
	if (is_current)
	{
		dword new_next;
		if (after)
		{
			current = after_number;
			next = PROCESSOR_VOICES[after_number].next_and_pitch;
			next &= k_voice_number_mask;
			if (next == k_voice_number_none)
				next = top;
			new_next = next;
		}
		else
		{
			current = k_voice_number_none;
			new_next = top;
		}
		APU_AT(g_list_registers[list_index].current) = current;
		APU_AT(g_list_registers[list_index].next) = new_next;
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
	list_index = _list_none;

	note_stop_or_end(report);
}

// Stops the voice, and the buffer into which it plays if nothing else plays into that. The processor lets go of the voice a
// little later; with `wait` the function returns only then, else check_stop looks after it.
// @retail 0x381ef8
void c_hardware_voice::stop_voice(dword wait)
{
	c_irql_level level;
	set_pause(flags & ~k_state_paused_for_group);
	if ((flags & k_state_plays) == k_state_plays)
	{
		// tells the processor to stop its voices
		level.raise();
		processor->busy++;
		keep_flags(&flags, k_state_kept_by_stop);
		format_bits &= ~(k_format_stays | k_format_loops);
		if (list_index < k_voice_list_count)     // not _list_none
		{
			set_flags(&flags, k_state_stopping);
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
			start_timer(k_check_stop, 0, 0);
		// the buffer into which it plays: does another voice still play into that?
		if (settings->output)
		{
			c_hardware_buffer *output = settings->output->hardware;
			if (output && (output->settings->flags & k_voice_is_output))
			{
				s_list *entry;
				for (entry = output->inputs.next; entry != &output->inputs; entry = entry->next)
				{
					if ((input_voice(entry)->flags & k_state_plays) == k_state_plays)
						goto used;
				}
				output->stop(0);
			}
		}
	used:
		level.lower();
	}
	else if (!(flags & k_state_stopping))
		stop_timer(k_check_stop);
	if (wait)
		wait_for_stop();
}

// Waits until a voice that was stopped has left the processor's list, at most half a second: then check_stop takes it out.
// @retail 0x381e0e
void c_hardware_voice::wait_for_stop()
{
	if (flags & k_state_has_voices)
	{
		while (flags & k_state_stopping)
			check_stop();
	}
}

// Handles the event k_check_stop: takes a voice out of the processor's list if it was stopped half a second ago and is still
// there. The event comes again until the voice has left the list.
// @retail 0x3811a6
void c_hardware_voice::check_stop()
{
	LARGE_INTEGER now;
	KeQuerySystemTime(&now);
	if ((flags & (k_state_stopping | k_state_has_voices)) == (k_state_stopping | k_state_has_voices))
	{
		if (now.QuadPart >= stop_time.QuadPart + k_stop_timeout)
			end_now();
	}
	else
		stop_timer(k_check_stop);
}

// Takes a voice out of the processor's list that does not leave it by itself. Meanwhile the processor passes over the voices, or at
// least was asked to: set_idle waits for that only a short time. Then looks at what the voice has played.
// @retail 0x3810bd
void c_hardware_voice::end_now()
{
	c_irql_lock lock;
	g_forced_ends++;
	long was_running = processor->set_idle(1);
	if ((flags & (k_state_stopping | k_state_has_voices)) == (k_state_stopping | k_state_has_voices))
		unlink(0);
	if (was_running)
		processor->set_idle(0);
	poll();
}

// Begins the release of the envelopes; the voice ends when that has ended. Does nothing if the voice does not play.
// @retail 0x381122
void c_hardware_voice::release_note()
{
	c_irql_lock lock;
	if ((flags & k_state_plays) == k_state_plays)
	{
		set_flags(&flags, k_state_released);     // nothing in the library reads this flag
		format_bits &= ~k_format_stays;
		wait_for_room(voice_count * 3);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(VOICE) = voices[i];
			APU(VOICE_FORMAT) = voice_format(i);
			APU(VOICE_RELEASE) = voices[i];
		}
	}
}

// Sets the reasons for a pause; `reasons` holds bits of k_state_any_pause, all others are ignored. Without any reason the voice
// goes on. Fails if the voice is to wait for a group and that becomes too large. As in the original the voice then waits all the
// same, though it is not counted: c_processor::start_group starts it without a place in its list, and if it stops waiting before
// that, leave_group takes it off the count.
// @retail 0x3811fa
HRESULT c_hardware_voice::set_pause(dword reasons)
{
	HRESULT result = 0;
	c_irql_lock lock;
	reasons &= k_state_any_pause;
	if ((flags & k_state_any_pause) != reasons)
	{
		if ((reasons & k_state_paused_for_group) != (flags & k_state_paused_for_group))
		{
			if (reasons & k_state_paused_for_group)
				result = processor->join_group(this);
			else
				processor->leave_group(this);
		}
		if (((flags & k_state_any_pause) != 0) != (reasons != 0) && (flags & k_state_plays) == k_state_plays)
		{
			dword value = reasons ? k_voice_paused : 0;
			wait_for_room(voice_count);
			for (dword i = 0; i < voice_count; i++)
				APU(VOICE_PAUSE) = value & ~k_voice_number_mask | voices[i];
		}
		keep_flags(&flags, (word)~k_state_any_pause);
		set_flags(&flags, (word)reasons);
	}
	return result;
}

// Returns the place in the samples at which the processor is, in bytes. It goes back when a loop begins again. Returns 0 if the
// voice has no processor voices, or if the processor has not begun with it yet.
// @retail 0x38185a
dword c_hardware_voice::play_position_bytes()
{
	dword result = 0;
	c_irql_lock lock;
	if ((flags & k_state_has_voices) && !(PROCESSOR_VOICES[voices[voice_count - 1]].state & k_voice_state_new))
	{
		APU_WAIT(3 * 4);
		APU(VOICE) = voices[0];
		APU(VOICE_LOCK) = 1;
		dword samples = PROCESSOR_VOICES[voices[0]].position & k_voice_position_bits;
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
		entries[i].state = _notification_pending;
}

// Chooses `count` notifications from number `first` on and resets them.
// @retail 0x381a74
void c_notifier::set(dword first, dword in_count)
{
	entries = &((s_notification *)g_shared_memory[_shared_notifications].address)[first];
	count = in_count;
	reset();
}

// Chooses the four notifications of a processor voice.
// @retail 0x381a92
void c_notifier::set_voice(word voice)
{
	set(voice * k_notifications_per_voice + k_first_voice_notification, k_notifications_per_voice);
}
