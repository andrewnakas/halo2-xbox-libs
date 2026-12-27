// The hardware side of a stream. Begin with c_hardware_stream::add_packet and c_hardware_stream::turn_parts. The title's packets
// are cut into pieces, which fill two lists, the parts; the processor plays these in turn.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// Writes a piece into the processor's table: its address, how it is read (`kind`), and how many samples it has. `place` is its
// number among all pieces; the registers show 64 at a time.
__forceinline void write_piece(dword place, dword address, dword kind, dword samples)
{
	dword slot = place & PIECE_SLOT_MASK;
	kind = kind & 0xffff0000 | samples;
	place &= PIECE_WINDOW_MASK;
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
	for (i = 0; i < PARTS_PER_VOICE; i++)
		LIST_INIT(parts[i].packets);
	for (i = 0; i < STREAM_TIMER_COUNT; i++)
	{
		timers[i].index = i;
		LIST_INIT(timers[i].entry);
		timers[i].voice = this;
	}
	timers[STREAM_CHECK_STOP].flags |= TIMER_EVENT | TIMER_REPEATS;
	timers[STREAM_FREE].flags |= TIMER_EVENT;
	timers[STREAM_RETURN_PACKETS].flags |= TIMER_EVENT | TIMER_REPEATS;
	timers[STREAM_FLUSH].flags |= TIMER_EVENT | TIMER_REPEATS;
	set_flags(&flags, STATE_STREAM);
}

// Ends the timers, gives back all packets and frees the processor voices.
// @retail 0x37fe5a
c_hardware_stream::~c_hardware_stream()
{
	for (dword i = 0; i < STREAM_TIMER_COUNT; i++)
		stop_timer(i);
	flush(0);
	free_resources();
	RELEASE(settings);
	FREE(packets);
}

// Sets the format, makes the room for packets, and takes processor voices unless it is to do that only when it plays
// (VOICE_TAKES_LATE). Fails if there is no memory, or if too few processor voices are free.
// @retail 0x37f478
HRESULT c_hardware_stream::open()
{
	HRESULT result = c_hardware_voice::open(1);
	if (SUCCEEDED(result))
	{
		packets = (s_stream_packet *)sound_allocate(data_tag, settings->packet_count * sizeof(s_stream_packet), 1);
		result = HRESULT_FROM_POINTER(packets);
	}
	if (SUCCEEDED(result))
	{
		for (dword i = 0; i < settings->packet_count; i++)
			list_insert_tail(&free, &packets[i].entry);
		if (!(settings->flags & VOICE_TAKES_LATE))
			result = take_voices();
	}
	return result;
}

// Puts a packet of the title into the list of those that wait and fills the parts, which also starts the stream; while the title
// holds the stream back (PAUSE_BEFORE_START) the packet only waits. The caller must have seen STREAM_TAKES_PACKETS, because this
// function does not check whether there is room. Fails if too few processor voices are free; the packet's status is then
// E_PENDING all the same.
// @retail 0x37ffa6
HRESULT c_hardware_stream::add_packet(const void *in)
{
	c_irql_level level;
	const s_packet *packet = (const s_packet *)in;
	sound_packet_begin(packet);
	if (!(flags & STATE_RELEASE_ENDED))
	{
		keep_flags(&flags, (word)~STATE_LAST_PACKETS);
		stop_timer(STREAM_FLUSH);
		stop_timer(STREAM_FREE);
	}
	HRESULT result = take_voices();
	if (SUCCEEDED(result))
	{
		level.raise();
		s_stream_packet *taken = (s_stream_packet *)list_unlink(free.next);
		level.lower();
		taken->packet = *packet;
		taken->position = 0;
		taken->status = E_PENDING;
		dword *size = &taken->packet.size;
		MmLockUnlockBufferPages(taken->packet.data, *size, 0);
		level.raise();
		list_insert_before(&waiting, &taken->entry);
		level.lower();
		if (!(flags & STATE_HOLDS_PACKETS))
			turn_parts();
	}
	return result;
}

// Empties the parts that were played and fills them again, until there is nothing more to fill. Returns PART_PLAYED if something
// was played, and PART_FILLED if something was filled.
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
		for (i = 0; i < PARTS_PER_VOICE; i++)
		{
			if (!notifier.is_done(number))
				break;
			empty_part(number, 0);
			result |= PART_PLAYED;
			if ((flags & STATE_ENDS_AFTER_RELEASE) && !notifier.entries[number].envelope_runs)
			{
				flags &= ~STATE_ENDS_AFTER_RELEASE;
				flags |= STATE_RELEASE_ENDED;
			}
			number = OTHER_PART(number);
		}
		if (flags & STATE_RELEASE_ENDED)
			break;

		// what is empty now, first the part that plays next
		number = parts_filled + part & 1;
		for (i = 0; i < PARTS_PER_VOICE; i++)
		{
			if (!fill_part(number))
			{
				more = 0;
				break;
			}
			result |= PART_FILLED;
			number = OTHER_PART(number);
		}
	}
	while (more);
	if (settings->flags & VOICE_PACKETS_AT_ONCE)
		return_finished();
	return result;
}

// Fills a part with the packets that wait and lets the processor play it. True if anything was added, false if the part is not
// empty or no packet waits. With VOICE_PACKET_PER_PART or VOICE_PACKETS_AT_ONCE a part gets only one packet.
// @retail 0x37fa09
long c_hardware_stream::fill_part(dword number)
{
	long added = 0;
	if (!parts[number].count)
	{
		while (parts[number].count < PIECES_PER_PART && waiting.next != &waiting && add_to_part(number, (s_stream_packet *)waiting.next))
		{
			added = 1;
			if (settings->flags & (VOICE_PACKETS_AT_ONCE | VOICE_PACKET_PER_PART))
				break;
		}
		if (added)
			play_part(number);
	}
	return added;
}

// Cuts a packet into pieces, each without a gap between its physical pages, and adds them to a part, as many as fit. Returns how
// many bytes were added. A packet that does not fit goes on waiting, and `position` says where it goes on; the packet belongs to
// the part that takes its last piece.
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
	while (written < size && to->count < PIECES_PER_PART)
	{
		dword length;
		dword address = physical_run(data + written, size - written < most ? size - written : most, 0, &length);
		dword samples = bytes_to_samples(length);
		length = samples_to_bytes(samples);
		if (!samples)
			break;
		dword step = settings->format.bits * 2 / 8;     // bytes of two samples, one for each of the two channels
		// each processor voice has pieces of its own, which begin at the samples of its two channels
		wait_for_room(voice_count * 3);
		for (dword i = 0; i < voice_count; i++)
		{
			write_piece((number + voices[i] * 2) * PIECES_PER_PART + to->count, address, piece_bits, samples);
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

// Writes the register of a part for one processor voice: the number of the part's first piece, shifted left by 8, and how many
// pieces are filled.
__forceinline void write_part(dword voice, dword number, dword count)
{
	dword value = (number + voice * 2) << 12 & 0xffff00 | count;
	APU(VOICE) = voice;
	if (!number)
		APU(VOICE_PART_0) = value;
	else
		APU(VOICE_PART_1) = value;
}

// Tells the processor that a part is filled, and starts the stream if it does not play yet. The stream is not starved any more.
// @retail 0x37f77b
void c_hardware_stream::play_part(dword number)
{
	wait_for_room(voice_count * 2);
	for (dword i = 0; i < voice_count; i++)
		write_part(voices[i], number, parts[number].count & 0xff);
	notifier.entries[number].state = NOTIFICATION_PENDING;
	if (!parts_filled++)
		part = number;
	if (!(settings->flags & VOICE_PACKETS_AT_ONCE))
		start_timer(STREAM_RETURN_PACKETS, 0, 0);
	start();
	set_pause(flags & ~STATE_STARVED);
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
			((s_stream_packet *)entry)->status = status;
		level.lower();
	}
}

// Gives a packet back to the title: unlocks its memory and reports all its bytes as done. `status` only counts if the packet has
// none yet.
// @retail 0x37f850
void c_hardware_stream::return_packet(s_stream_packet *packet, dword status)
{
	if (packet->status != E_PENDING)
		status = packet->status;
	MmLockUnlockBufferPages(packet->packet.data, packet->packet.size, 1);
	sound_packet_finish(&packet->packet, packet->packet.size, (packet_function)settings->callback, (void *)settings->callback_context, status);
}

// Handles the event STREAM_RETURN_PACKETS: gives the finished packets back to the title. The event comes again as long as the
// stream plays.
// @retail 0x37fae6
void c_hardware_stream::return_finished()
{
	if ((flags & STATE_PLAYS) != STATE_PLAYS)
		stop_timer(STREAM_RETURN_PACKETS);
	finish_packets(&finished, E_PENDING);
}

// Reports to the title that a packet was taken: 0 bytes are done, and its status is E_PENDING. Leaves out what the title does not
// want.
// @retail 0x37f38a
void __stdcall sound_packet_begin(const s_packet *packet)
{
	if (packet->done)
		*packet->done = 0;
	if (packet->status)
		*packet->status = E_PENDING;
}

// Reports to the title that a packet is through: stores the number of bytes and the status, and calls the title's function. If
// there is none it signals the event in place of it, if the packet has one.
// @retail 0x37f3a8
void __stdcall sound_packet_finish(const s_packet *packet, dword done, packet_function callback, void *context, dword status)
{
	if (packet->done)
		*packet->done = done;
	if (packet->status)
		*packet->status = status;
	if (callback)
		callback(context, packet->context, status);
	else if (packet->context)
		NtSetEvent(packet->context, 0);
}

// Looks at what was played and goes on with the next packets. When the processor has ended the stream it gives all packets back;
// when the last packets were played it stops, or pauses until new ones come. Always returns 1.
// @retail 0x37fdd2
dword c_hardware_stream::poll()
{
	if (notifier.is_done(NOTIFICATION_END))
	{
		notifier.entries[NOTIFICATION_END].state = NOTIFICATION_PENDING;
		if (flags & STATE_ENDS_AFTER_RELEASE)
		{
			flags &= ~STATE_ENDS_AFTER_RELEASE;
			flags |= STATE_RELEASE_ENDED;
		}
		flush(1);
	}
	else if ((flags & STATE_PLAYS) == STATE_PLAYS)
	{
		if ((turn_parts() & (PART_PLAYED | PART_FILLED)) == PART_PLAYED && !parts_filled)
		{
			if (flags & (STATE_LAST_PACKETS | STATE_RELEASE_ENDED))
				end();
			else if (!(flags & STATE_STARVED))
				set_pause(STATE_STARVED);
		}
	}
	return 1;
}

// Stops the stream after its last packet. With VOICE_TAKES_LATE an event then gives its processor voices back.
// @retail 0x37f5eb
void c_hardware_stream::end()
{
	stop_voice(0);
	part = 0;
	if (settings->flags & VOICE_TAKES_LATE)
		start_timer(STREAM_FREE, 0, 0);
}

// Lets the stream stop after the last packet that it has, because no more will come. If it has none it stops at once.
// @retail 0x37fb0e
HRESULT c_hardware_stream::end_after_packets()
{
	HRESULT result = 0;
	if (has_packets())
		set_flags(&flags, STATE_LAST_PACKETS);
	else
		result = stop(FLUSH_LATER);
	return result;
}

// Stops the stream and gives all packets back with the status E_ABORT. At a raised interrupt level events do the last steps
// later: giving back the packets, and the processor voices with VOICE_TAKES_LATE. With `keep` the title can still see that the
// release has ended. Does nothing to a stream without processor voices.
// @retail 0x37fbfe
void c_hardware_stream::flush(dword keep)
{
	byte irql = current_irql();
	c_irql_level level;
	if (flags & STATE_HAS_VOICES)
	{
		dword i;
		level.raise();
		for (i = 0; i < STREAM_TIMER_COUNT; i++)
			stop_timer(i);
		dword number = part;
		for (i = 0; i < PARTS_PER_VOICE; i++)
		{
			empty_part(number, E_ABORT);
			number = OTHER_PART(number);
		}
		part = 0;
		stop_voice(0);
		level.lower();
		wait_for_stop();
		finish_packets(&waiting, E_ABORT);
		if (settings->flags & VOICE_TAKES_LATE)
		{
			if (!irql)
				free_resources();
			else
				start_timer(STREAM_FREE, 0, 0);
		}
		if (!irql)
			return_finished();
		else
			start_timer(STREAM_RETURN_PACKETS, 0, 0);
	}
	if (!keep)
		flags &= (word)~(STATE_ENDS_AFTER_RELEASE | STATE_RELEASE_ENDED);
}

// Handles the event STREAM_FLUSH: gives all packets back when the stream no longer plays. The event comes again until then.
// @retail 0x37fcde
void c_hardware_stream::flush_if_stopped()
{
	if (!(flags & (STATE_STOPPING | STATE_STARTED)))
		flush(0);
}

// Stops the stream, at once or by the release of its envelopes; `how` holds FLUSH_ bits. The packets come back later: by an
// event, or with FLUSH_AFTER_RELEASE when the release is over. Always returns 0.
// @retail 0x37f51f
HRESULT c_hardware_stream::stop(dword how)
{
	c_irql_lock lock;
	if ((flags & STATE_PLAYS) == STATE_PLAYS)
	{
		if (how & (FLUSH_BY_RELEASE | FLUSH_AFTER_RELEASE))
		{
			if (how & FLUSH_AFTER_RELEASE)
				flags |= STATE_ENDS_AFTER_RELEASE;
			else
				flags &= ~STATE_ENDS_AFTER_RELEASE;
			release_note();
		}
		else
			stop_voice(0);
		if (!(how & FLUSH_AFTER_RELEASE))
			start_timer(STREAM_FLUSH, 0, 0);
	}
	return 0;
}

// Stops the stream at a time, or at once if the time is 0 or has passed; `how` holds FLUSH_ bits.
// @retail 0x37f9d0
HRESULT c_hardware_stream::stop_at(qword time, dword how)
{
	HRESULT result = 0;
	if (!time || !start_timer(STREAM_STOP, time, how))
		result = stop(how);
	return result;
}

// Pauses the stream or lets it go on; `mode` is a PAUSE_ number. Fails for any other number, or if the group with which the
// stream is to start becomes too large.
// @retail 0x380074
HRESULT c_hardware_stream::pause(dword mode)
{
	if (mode == PAUSE_OVER)
	{
		if (flags & STATE_HOLDS_PACKETS)
		{
			flags &= ~STATE_HOLDS_PACKETS;
			turn_parts();
		}
		return set_pause(flags & ~(STATE_PAUSED | STATE_PAUSED_FOR_GROUP));
	}
	else if (mode == PAUSE_NOW)
		return set_pause(flags & ~STATE_PAUSED_FOR_GROUP | STATE_PAUSED);
	else if (mode == PAUSE_FOR_GROUP)
		return set_pause(flags & ~STATE_PAUSED | STATE_PAUSED_FOR_GROUP);
	else if (mode == PAUSE_BEFORE_START)
	{
		if ((flags & STATE_PLAYS) == STATE_PLAYS)
			return set_pause(flags & ~(STATE_PAUSED | STATE_PAUSED_FOR_GROUP));
		else
		{
			flags |= STATE_HOLDS_PACKETS;
			return 0;
		}
	}
	return E_FAIL;
}

// Tells what the stream does at the moment, as STREAM_ bits.
// @retail 0x37f591
HRESULT c_hardware_stream::get_status(dword *status)
{
	dword now = flags;
	if (free.next != &free)
		*status = STREAM_TAKES_PACKETS;
	else
		*status = 0;
	if (now & STATE_RELEASE_ENDED)
		*status |= STREAM_RELEASE_ENDED;
	if ((now & STATE_PLAYS) == STATE_PLAYS)
	{
		if (now & STATE_ANY_PAUSE)
		{
			*status |= STREAM_PAUSED;
			if (now & STATE_STARVED)
				*status |= STREAM_STARVED;
		}
		else
			*status |= STREAM_PLAYING;
	}
	else if ((now & (STATE_STOPPING | STATE_HAS_VOICES)) == (STATE_STOPPING | STATE_HAS_VOICES))   // still stopping
		*status |= STREAM_PLAYING;
	return 0;
}

// Returns how many bytes the stream reads ahead: what it plays in two frames of the processor, or two blocks if these are larger.
// @retail 0x379eeb
dword c_hardware_stream::lookahead()
{
	return (settings->sample_size() * FRAME_SAMPLES > settings->format.block_size ? settings->sample_size() * FRAME_SAMPLES : settings->format.block_size) * 2;
}

// Stops the stream, waits until the processor has let go of it, and gives its processor voices back.
// @retail 0x37f89c
void c_hardware_stream::free_resources()
{
	stop_voice(1);
	for (dword i = 0; i < STREAM_TIMER_COUNT; i++)
	{
		if (timers[i].flags & TIMER_EVENT)
			stop_timer(i);
	}
	keep_flags(&flags, STATE_KEPT_BY_STOP);
	return_voices();
}

// Gives all packets back and takes over another format from the settings. If the new format needs another number of processor
// voices the old ones are given back first. Fails if too few are free.
// @retail 0x37feb7
HRESULT c_hardware_stream::set_format()
{
	dword had_voices = flags & STATE_HAS_VOICES;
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
				piece_size = PIECE_8;
				break;
			case 16:
				piece_size = PIECE_16;
				break;
			case 32:
				piece_size = PIECE_32;
				break;
			}
			break;
		case WAVE_FORMAT_PACKED:
			piece_size = PIECE_PACKED;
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

// Starts one of the stream's timers, or one of its events, for which the time does not count; `index` is a number from
// STREAM_CHECK_STOP to STREAM_PAUSE. True if it waits now, false if the time of a timer is 0 or has passed.
// @retail 0x37f8dc
long c_hardware_stream::start_timer(dword index, qword time, dword value)
{
	s_voice_timer *timer = &timers[index];
	timer->time = time;
	timer->value = value;
	return processor->start_timer(timer);
}

// Ends one of the stream's timers or events.
// @retail 0x37f90b
void c_hardware_stream::stop_timer(dword index)
{
	processor->cancel_timer(&timers[index]);
}

// Does what one of the stream's timers or events stands for. `value` holds the flags or the mode that it was started with.
// @retail 0x380102
void c_hardware_stream::handle(dword index, dword value)
{
	switch (index)
	{
	case STREAM_PAUSE:
		pause(value);
		break;
	case STREAM_STOP:
		stop(value);
		break;
	case STREAM_FLUSH:
		flush_if_stopped();
		break;
	case STREAM_RETURN_PACKETS:
		return_finished();
		break;
	case STREAM_FREE:
		free_resources();
		break;
	case STREAM_CHECK_STOP:
		check_stop();
		break;
	}
}
