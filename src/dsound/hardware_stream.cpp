// The hardware side of a stream. Begin with c_hardware_stream::add_packet and c_hardware_stream::turn_parts. The title's packets
// are cut into pieces, which fill two lists, the parts; the processor plays these in turn.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// Returns the number of the first piece of a part, among the pieces of all processor voices.
__forceinline dword first_piece(dword voice, dword number) { return (number + voice * k_parts_per_voice) * k_pieces_per_part; }

// Writes a piece into the processor's table: its address, how it is read (`kind`), and how many samples it has. `place` is its
// number among all pieces; the registers show 64 at a time.
__forceinline void write_piece(dword place, dword address, dword kind, dword samples)
{
	dword slot = place & k_piece_slot_mask;
	kind = kind & 0xffff0000 | samples;
	place &= k_piece_window_mask;
	APU(PIECE) = place;
	(&APU(PIECE_ADDRESS))[slot * 2] = address;
	(&APU(PIECE_FORMAT))[slot * 2] = kind;
}

// Shares the settings and prepares the lists of packets and the timers.
// @retail 0x37f925
c_hardware_stream::c_hardware_stream(c_processor *processor, c_stream_settings *settings) : c_hardware_voice(processor, settings)
{
	dword i;
	this->settings = SHARE(c_stream_settings, settings);
	LIST_INIT(free);
	LIST_INIT(waiting);
	LIST_INIT(finished);
	for (i = 0; i < k_parts_per_voice; i++)
		LIST_INIT(parts[i].packets);
	for (i = 0; i < k_stream_timer_count; i++)
	{
		timers[i].index = i;
		LIST_INIT(timers[i].entry);
		timers[i].voice = this;
	}
	timers[_stream_check_stop].flags |= k_timer_event | k_timer_repeats;
	timers[_stream_free].flags |= k_timer_event;
	timers[_stream_return_packets].flags |= k_timer_event | k_timer_repeats;
	timers[_stream_flush].flags |= k_timer_event | k_timer_repeats;
	set_flags(&flags, k_state_stream);
}

// Cancels timers, flushes the stream and frees its processor voices. Packet returns follow the rules of flush.
// @retail 0x37fe5a
c_hardware_stream::~c_hardware_stream()
{
	for (dword i = 0; i < k_stream_timer_count; i++)
		stop_timer(i);
	flush(0);
	free_resources();
	RELEASE(settings);
	FREE(packets);
}

// Sets the format and makes room for packets. With k_voice_takes_late the first add_packet takes processor voices. Otherwise
// open takes them. Fails if there is no memory or too few processor voices are free.
// @retail 0x37f478
HRESULT c_hardware_stream::open()
{
	HRESULT result = c_hardware_voice::open(1);
	if (SUCCEEDED(result))
	{
		packets = (s_stream_packet *)sound_allocate(k_data_tag, settings->packet_count * sizeof(s_stream_packet), 1);
		result = HRESULT_FROM_POINTER(packets);
	}
	if (SUCCEEDED(result))
	{
		for (dword i = 0; i < settings->packet_count; i++)
			list_insert_tail(&free, &packets[i].entry);
		if (!(settings->flags & k_voice_takes_late))
			result = take_voices();
	}
	return result;
}

// Queues a packet and tries to fill the parts. The first filled part starts the stream. While the title
// holds the stream back (_pause_before_start) the packet only waits. The caller must have seen k_stream_takes_packets, because this
// function does not check whether there is room. Fails if too few processor voices are free; the stream then does not take the
// packet, but the packet's status is E_PENDING anyway.
// @retail 0x37ffa6
HRESULT c_hardware_stream::add_packet(const s_media_packet *packet)
{
	c_irql_level level;
	sound_packet_begin(packet);
	if (!(flags & k_state_release_ended))
	{
		keep_flags(&flags, (word)~k_state_last_packets);
		stop_timer(_stream_flush);
		stop_timer(_stream_free);
	}
	HRESULT result = take_voices();
	if (SUCCEEDED(result))
	{
		level.raise();
		s_stream_packet *taken = (s_stream_packet *)list_unlink(free.next);
		level.lower();
		taken->packet = *packet;
		taken->position = 0;
		taken->completion_status = E_PENDING;
		dword *size = &taken->packet.size;
		MmLockUnlockBufferPages(taken->packet.data, *size, k_lock_pages);
		level.raise();
		list_insert_before(&waiting, &taken->entry);
		level.lower();
		if (!(flags & k_state_holds_packets))
			turn_parts();
	}
	return result;
}

// Notes that the release for which the stream has waited is over. `flags`: those of the stream.
#define MARK_RELEASE_ENDED(flags) \
	{ \
		flags &= ~k_state_ends_after_release; \
		flags |= k_state_release_ended; \
	}

// Empties the parts that were played and fills them again, until there is nothing more to fill or the release has ended. Returns
// _part_played if the processor was done with a part, even an empty one, and _part_filled if one was filled.
// @retail 0x37fcee
dword c_hardware_stream::turn_parts()
{
	dword result = 0;
	long more = 1;
	c_irql_lock lock;
	do
	{
		// what was played, in the order in which it plays
		dword i;
		dword number = part;
		for (i = 0; i < k_parts_per_voice; i++)
		{
			if (!notifier.is_done(number))
				break;
			empty_part(number, 0);
			result |= _part_played;
			if ((flags & k_state_ends_after_release) && !notifier.entries[number].envelope_runs)
				MARK_RELEASE_ENDED(flags)
			number = OTHER_PART(number);
		}
		if (flags & k_state_release_ended)
			break;

		// what is empty now, first the part that plays next
		number = parts_filled + part & 1;
		for (i = 0; i < k_parts_per_voice; i++)
		{
			if (!fill_part(number))
			{
				more = 0;
				break;
			}
			result |= _part_filled;
			number = OTHER_PART(number);
		}
	}
	while (more);
	if (settings->flags & k_voice_packets_at_once)
		return_finished();
	return result;
}

// Fills a part with the packets that wait and lets the processor play it. True if anything was added. False if the part is not
// empty, if no packet waits, or if not even the first piece would hold one whole block of samples. With k_voice_packet_per_part or
// k_voice_packets_at_once a part gets samples of one packet only.
// @retail 0x37fa09
long c_hardware_stream::fill_part(dword number)
{
	long added = 0;
	if (!parts[number].count)
	{
		while (parts[number].count < k_pieces_per_part && waiting.next != &waiting && add_to_part(number, (s_stream_packet *)waiting.next))
		{
			added = 1;
			if (settings->flags & (k_voice_packets_at_once | k_voice_packet_per_part))
				break;
		}
		if (added)
			play_part(number);
	}
	return added;
}

// Cuts what is left of a packet into pieces, each without a gap between its physical pages, and adds them to a part, as many as
// fit. Returns how many bytes were added. A packet that does not fit goes on waiting, and `position` says where it goes on; the
// packet belongs to the part that takes its last piece. A piece only takes whole blocks of samples. So the size of a packet must
// be a multiple of a block: as in the original a rest that is smaller never fits, and the packet, with all that come after it,
// waits until the stream is flushed.
// @retail 0x37f618
dword c_hardware_stream::add_to_part(dword number, s_stream_packet *packet)
{
	dword written = 0;
	s_stream_part *to = &parts[number];
	byte *data = (byte *)packet->packet.data;
	dword size = packet->packet.size;
	if (packet->position)
	{
		data += packet->position;
		size -= packet->position;
	}
	dword most = samples_to_bytes(0xffff);     // a piece has 16 bits for the number of samples
	while (written < size && to->count < k_pieces_per_part)
	{
		dword length;
		dword address = physical_run(data + written, size - written < most ? size - written : most, 0, &length);
		dword samples = bytes_to_samples(length);
		length = samples_to_bytes(samples);
		if (!samples)
			break;
		dword step = settings->format.bits * 2 / 8;     // bytes of two samples, one for each of the two channels
		// each processor voice starts at its own channel or pair of channels
		wait_for_room(voice_count * 3);
		for (dword i = 0; i < voice_count; i++)
		{
			write_piece(first_piece(voices[i], number) + to->count, address, piece_bits, samples);
			address += step;
		}
		written += length;
		to->bytes += length;
		to->count++;
	}
	if (written >= size)
		list_move_to_tail(&to->packets, &packet->entry);
	else
		packet->position += written;
	return written;
}

// Writes the register of a part for one processor voice: the number of the part's first piece from bit 8 on, and below it how many
// pieces are filled.
__forceinline void write_part(dword voice, dword number, dword count)
{
	dword value = first_piece(voice, number) << 8 & 0xffff00 | count;
	APU(VOICE) = voice;
	if (!number)
		APU(VOICE_PART_0) = value;
	else
		APU(VOICE_PART_1) = value;
}

// Tells the processor that a part is filled, and starts the stream if it does not play yet. The stream is not starved anymore.
// @retail 0x37f77b
void c_hardware_stream::play_part(dword number)
{
	wait_for_room(voice_count * 2);
	for (dword i = 0; i < voice_count; i++)
		write_part(voices[i], number, parts[number].count & 0xff);
	notifier.entries[number].state = _notification_pending;
	if (!parts_filled++)
		part = number;
	if (!(settings->flags & k_voice_packets_at_once))
		start_timer(_stream_return_packets, 0, 0);
	start();
	set_pause(flags & ~k_state_starved);
}

// Empties a part; its packets are finished with this status. Does nothing if the part is empty.
// @retail 0x37fb3b
void c_hardware_stream::empty_part(dword number, dword status)
{
	c_irql_lock lock;
	if (parts[number].count)
	{
		wait_for_room(voice_count * 2);
		for (dword i = 0; i < voice_count; i++)
			write_part(voices[i], number, 0);
		finish_packets(&parts[number].packets, status);
		parts[number].bytes = 0;
		parts[number].count = 0;
		parts_filled--;
		part = OTHER_PART(part);
	}
}

// Moves all packets of a list to the finished ones and notes their status. If the list is that of the finished ones itself, it
// gives them back to the title. `status` then only counts for packets that have none yet.
// @retail 0x37fa70
void c_hardware_stream::finish_packets(s_list *list, dword status)
{
	c_irql_level level;
	s_list *entry;
	s_list *from = list;
	list = &finished;
	level.raise();
	if (list == from)
	{
		while (true)
		{
			entry = list_move_first(&free, from);
			level.lower();
			if (entry == from)
				break;
			return_packet((s_stream_packet *)entry, status);
			level.raise();
		}
	}
	else
	{
		while ((entry = list_move_first(list, from)) != from)
			((s_stream_packet *)entry)->completion_status = status;
		level.lower();
	}
}

// Gives a packet back to the title: unlocks its memory and reports all its bytes as done, also if it was not played. `status`
// only counts if the packet has none yet.
// @retail 0x37f850
void c_hardware_stream::return_packet(s_stream_packet *packet, dword status)
{
	if (packet->completion_status != E_PENDING)
		status = packet->completion_status;
	MmLockUnlockBufferPages(packet->packet.data, packet->packet.size, k_unlock_pages);
	sound_packet_finish(&packet->packet, packet->packet.size, settings->callback, settings->callback_context, status);
}

// Handles the event _stream_return_packets: gives the finished packets back to the title. The event comes again as long as the
// stream plays.
// @retail 0x37fae6
void c_hardware_stream::return_finished()
{
	if ((flags & k_state_plays) != k_state_plays)
		stop_timer(_stream_return_packets);
	finish_packets(&finished, E_PENDING);
}

// Sets the two numbers with which the title follows a packet, as far as it wants them: 0 bytes are done, and the status is
// E_PENDING. At this time it is not certain yet that the stream can take the packet.
// @retail 0x37f38a
void __stdcall sound_packet_begin(const s_media_packet *packet)
{
	if (packet->completed)
		*packet->completed = 0;
	if (packet->status)
		*packet->status = E_PENDING;
}

// Reports to the title that a packet is finished: stores the number of bytes and the status, and calls the title's function. If
// there is none it signals the event in place of it, if the packet has one.
// @retail 0x37f3a8
void __stdcall sound_packet_finish(const s_media_packet *packet, dword done, packet_function callback, void *context, dword status)
{
	if (packet->completed)
		*packet->completed = done;
	if (packet->status)
		*packet->status = status;
	if (callback)
		callback(context, packet->context, status);
	else if (packet->context)
		NtSetEvent(packet->context, 0);
}

// Looks at what was played and goes on with the next packets. When the processor reports the end, flush handles packet returns.
// When the last part drains, the stream stops if these were the last packets or the release ended. Otherwise it waits for more.
// Always returns 1.
// @retail 0x37fdd2
dword c_hardware_stream::poll()
{
	if (notifier.is_done(_notification_end))
	{
		notifier.entries[_notification_end].state = _notification_pending;
		if (flags & k_state_ends_after_release)
			MARK_RELEASE_ENDED(flags)
		flush(1);
	}
	else if ((flags & k_state_plays) == k_state_plays)
	{
		if ((turn_parts() & (_part_played | _part_filled)) == _part_played && !parts_filled)
		{
			if (flags & (k_state_last_packets | k_state_release_ended))
				end();
			else if (!(flags & k_state_starved))
				set_pause(k_state_starved);
		}
	}
	return 1;
}

// Stops the stream after its last packet. With k_voice_takes_late an event then gives its processor voices back.
// @retail 0x37f5eb
void c_hardware_stream::end()
{
	stop_voice(0);
	part = 0;
	if (settings->flags & k_voice_takes_late)
		start_timer(_stream_free, 0, 0);
}

// Lets the stream stop after the last packet that it has. If it has none it is stopped now, see stop. A new packet takes this back, unless the
// release of the envelopes for which the stream waited has ended (add_packet).
// @retail 0x37fb0e
HRESULT c_hardware_stream::end_after_packets()
{
	HRESULT result = 0;
	if (has_packets())
		set_flags(&flags, k_state_last_packets);
	else
		result = stop(k_flush_later);
	return result;
}

// Stops the stream and gives its packets back. Those that wait or are in a part get the status E_ABORT; those that were played
// before keep theirs. At a raised interrupt level two steps are left to events: giving back the packets and, with
// k_voice_takes_late, the processor voices. The event that frees the voices comes first. If it runs, it cancels the event for the
// packets (free_resources). An intervening add_packet can cancel the first event. With `keep_release_flags` the title
// can still see that the release has ended, until the processor voices are given back; else that is cleared. Nothing else happens to a
// stream without processor voices.
// @retail 0x37fbfe
void c_hardware_stream::flush(dword keep_release_flags)
{
	byte irql = current_irql();
	c_irql_level level;
	if (flags & k_state_has_voices)
	{
		dword i;
		level.raise();
		for (i = 0; i < k_stream_timer_count; i++)
			stop_timer(i);
		dword number = part;
		for (i = 0; i < k_parts_per_voice; i++)
		{
			empty_part(number, E_ABORT);
			number = OTHER_PART(number);
		}
		part = 0;
		stop_voice(0);
		level.lower();
		wait_for_stop();
		finish_packets(&waiting, E_ABORT);
		if (settings->flags & k_voice_takes_late)
		{
			if (!irql)
				free_resources();
			else
				start_timer(_stream_free, 0, 0);
		}
		if (!irql)
			return_finished();
		else
			start_timer(_stream_return_packets, 0, 0);
	}
	if (!keep_release_flags)
		flags &= (word)~(k_state_ends_after_release | k_state_release_ended);
}

// Handles the event _stream_flush: gives all packets back when the stream no longer plays. The event comes again until then.
// @retail 0x37fcde
void c_hardware_stream::flush_if_stopped()
{
	if (!(flags & (k_state_stopping | k_state_started)))
		flush(0);
}

// Stops the stream, at once or by the release of its envelopes; `flush_flags` holds k_flush_ bits. The packets come back later: by
// an event, or with k_flush_after_release when the processor reports that the voice has ended (poll). If a part of the stream reports the end of
// the release before that, the stream only stops, and packets that still wait stay with it. A stream that does not play keeps its packets.
// Always returns 0.
// @retail 0x37f51f
HRESULT c_hardware_stream::stop(dword flush_flags)
{
	c_irql_lock lock;
	if ((flags & k_state_plays) == k_state_plays)
	{
		if (flush_flags & (k_flush_by_release | k_flush_after_release))
		{
			if (flush_flags & k_flush_after_release)
				flags |= k_state_ends_after_release;
			else
				flags &= ~k_state_ends_after_release;
			release_note();
		}
		else
			stop_voice(0);
		if (!(flush_flags & k_flush_after_release))
			start_timer(_stream_flush, 0, 0);
	}
	return 0;
}

// Stops the stream at a time, or at once if the time is 0 or has passed; `flush_flags` holds k_flush_ bits. The time is a system
// time in units of 100 ns; a negative one counts from now.
// @retail 0x37f9d0
HRESULT c_hardware_stream::stop_at(qword time, dword flush_flags)
{
	HRESULT result = 0;
	if (!time || !start_timer(_stream_stop, time, flush_flags))
		result = stop(flush_flags);
	return result;
}

// Pauses the stream (_pause_now, or _pause_for_group until IDirectSound_SynchPlayback) or lets it go on (_pause_over). With
// _pause_before_start a stream that does not play yet only collects its packets; for one that plays it ends the first two pauses.
// Fails for any other `mode`, or if the group with which the stream is to start becomes too large; in that case it waits all the
// same (set_pause).
// @retail 0x380074
HRESULT c_hardware_stream::pause(dword mode)
{
	if (mode == _pause_over)
	{
		if (flags & k_state_holds_packets)
		{
			flags &= ~k_state_holds_packets;
			turn_parts();
		}
		return set_pause(flags & ~(k_state_paused | k_state_paused_for_group));
	}
	else if (mode == _pause_now)
		return set_pause(flags & ~k_state_paused_for_group | k_state_paused);
	else if (mode == _pause_for_group)
		return set_pause(flags & ~k_state_paused | k_state_paused_for_group);
	else if (mode == _pause_before_start)
	{
		if ((flags & k_state_plays) == k_state_plays)
			return set_pause(flags & ~(k_state_paused | k_state_paused_for_group));
		else
		{
			flags |= k_state_holds_packets;
			return 0;
		}
	}
	return E_FAIL;
}

// Reports packet space, release and playback flags, counting a stream still stopping as playing.
// @retail 0x37f591
HRESULT c_hardware_stream::get_status(dword *status)
{
	dword now = flags;
	if (free.next != &free)
		*status = k_stream_takes_packets;
	else
		*status = 0;
	if (now & k_state_release_ended)
		*status |= k_stream_release_ended;
	if ((now & k_state_plays) == k_state_plays)
	{
		if (now & k_state_any_pause)
		{
			*status |= k_stream_paused;
			if (now & k_state_starved)
				*status |= k_stream_starved;
		}
		else
			*status |= k_stream_playing;
	}
	else if ((now & k_state_still_stopping) == k_state_still_stopping)
		*status |= k_stream_playing;
	return 0;
}

// Returns how many bytes the stream reads ahead: what it plays in two frames of the processor, or two blocks if these are larger.
// @retail 0x379eeb
dword c_hardware_stream::lookahead()
{
	return (settings->sample_size() * k_frame_samples > settings->format.block_size ? settings->sample_size() * k_frame_samples
		: settings->format.block_size) * 2;
}

// Stops the stream, waits until the processor has let go of it, and gives its processor voices back.
// @retail 0x37f89c
void c_hardware_stream::free_resources()
{
	stop_voice(1);
	for (dword i = 0; i < k_stream_timer_count; i++)
	{
		if (timers[i].flags & k_timer_event)
			stop_timer(i);
	}
	keep_flags(&flags, k_state_kept_by_stop);
	return_voices();
}

// Flushes the stream if it has processor voices, then takes the format from the settings. Packet returns can wait for an event.
// If the new format needs another number of voices the old ones are given back first. Fails if too few are free.
// @retail 0x37feb7
HRESULT c_hardware_stream::set_format()
{
	dword had_voices = flags & k_state_has_voices;
	if (had_voices)
	{
		flush(0);
		if (settings->processor_voices() != voice_count)
			free_resources();
	}
	HRESULT result = c_hardware_voice::set_format();
	if (SUCCEEDED(result))
	{
		switch (settings->format.tag)
		{
		case WAVE_FORMAT_PCM:
			switch (settings->format.bits)
			{
			case 8:
				piece_size = _piece_8;
				break;
			case 16:
				piece_size = _piece_16;
				break;
			case 32:
				piece_size = _piece_32;
				break;
			}
			break;
		case WAVE_FORMAT_PACKED:
			piece_size = _piece_packed;
			break;
		}
		piece_channels_minus_one = settings->format.channels - 1;
		if (settings->format.channels > 1)
			piece_stereo = 1;
		else
			piece_stereo = 0;
		if (had_voices)
			return take_voices();
	}
	return result;
}

// Starts one of the stream's timers or events; `index` is a number from _stream_check_stop to _stream_pause. `time` is a system time in
// units of 100 ns, a negative one counts from now; for an event it does not count. True if the timer or event was accepted,
// false if the time of a timer is 0 or has passed.
// @retail 0x37f8dc
long c_hardware_stream::start_timer(dword index, qword time, dword value)
{
	s_voice_timer *timer = &timers[index];
	timer->time = time;
	timer->value = value;
	return processor->start_timer(timer);
}

// Cancels a pending stream timer or event by index and does nothing if it is no longer queued.
// @retail 0x37f90b
void c_hardware_stream::stop_timer(dword index)
{
	processor->cancel_timer(&timers[index]);
}

// Handles scheduled pauses, stops, packet returns and voice cleanup using the saved flags or pause mode.
// @retail 0x380102
void c_hardware_stream::handle(dword index, dword value)
{
	switch (index)
	{
	case _stream_pause:           // nothing in the library starts this one
		pause(value);
		break;
	case _stream_stop:
		stop(value);
		break;
	case _stream_flush:
		flush_if_stopped();
		break;
	case _stream_return_packets:
		return_finished();
		break;
	case _stream_free:
		free_resources();
		break;
	case _stream_check_stop:
		check_stop();
		break;
	}
}
