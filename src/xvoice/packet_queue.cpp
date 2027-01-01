// The queue between the network and the decoder: puts the packets of a remote talker into order, keeps them until late ones can
// have come too, and fits that delay to what the network does. Begin with add_packet and take_packet at the end; adapt_delay
// chooses the delay.
// @flags /O1 /Oi
#include "xhv_lib.h"
extern "C" double __cdecl fabs(double);

// what set_defaults fills in; the delays are in ms
#define k_default_min_delay 80
#define k_default_max_delay 500
#define k_default_initial_delay 240
#define k_default_wanted_loss 0.005    // the share of packets that may come too late
#define k_default_max_out_of_range 10  // packets in a row

#define k_loss_memory 30000.0          // ms: a spurt with packets for that time replaces what was measured before, a shorter one a part of it

struct s_packet_header { word spurt : 4; word index : 12; };
CHECK_SIZE(s_packet_header, 0x2);

// Makes a packet that is in no list.
// @retail 0x336191
s_queued_packet::s_queued_packet() : time(0), data(0), previous(0), next(0)
{
}

// Frees the saved packet data if present and clears its pointer.
// @retail 0x3361a5
void s_last_packet::free()
{
	if (data)
	{
		voice_engine_free(data, k_tag_buffers);
		data = 0;
	}
}

// Allocates memory for the copy, `size` bytes, and marks it as used: there is nothing to give out again yet. False if there
// is no memory.
// @retail 0x3361bb
BOOL s_last_packet::allocate(DWORD size)
{
	data = (byte *)voice_engine_allocate(size, k_tag_buffers);
	if (data == 0)
		return 0;
	used = 1;
	return 1;
}

// Returns the time since the console was started, in ms.
// @retail 0x3361d9
ULONGLONG c_packet_queue::get_time()
{
	LARGE_INTEGER count;
	QueryPerformanceCounter(&count);
	return count.QuadPart * 1000 / frequency.QuadPart;
}

// Sets the delay: how many ms after its time in the queue a packet is taken out.
// @retail 0x336212
void c_packet_queue::set_delay(ULONGLONG time)
{
	delay = time;
	delay_packets = (DWORD)(time / packet_time);
}

// Moves a time to a multiple of the first queue's packet time, counted from its start, so that all queues take out their packets
// at the same moment. As in the original it rounds down only if the time since startup is less than half a period,
// otherwise up to the next multiple even at an exact boundary. As in the original the first queue with the usual 20 ms
// period therefore adds 20 ms unless it starts in the first 10 ms.
// @retail 0x33626e
ULONGLONG __stdcall c_packet_queue::round_to_common_start(ULONGLONG time)
{
	ULONGLONG result;
	ULONGLONG rest = (time - g_first_queue_start) % g_first_queue_period;
	if (time < g_first_queue_period / 2)
		result = time - rest;
	else
		result = g_first_queue_period - rest + time;
	return result;
}

// Fills in what the caller left at 0. Only packet_size has no default, the caller must give it.
// @retail 0x336326
void c_packet_queue::set_defaults(s_queue_settings *settings)
{
	if (settings->packet_time == 0)
		settings->packet_time = k_frame_time;
	if (settings->min_delay == 0)
		settings->min_delay = k_default_min_delay;
	if (settings->max_delay == 0)
		settings->max_delay = k_default_max_delay;
	if (settings->initial_delay == 0)
		settings->initial_delay = k_default_initial_delay;
	if (0.0 == settings->wanted_loss)
		settings->wanted_loss = k_default_wanted_loss;
	if (settings->max_out_of_range == 0)
		settings->max_out_of_range = k_default_max_out_of_range;
}

// Finds out from the number of a packet, which has 12 bits, whether it is still in time. If so `time` gets its place in the
// queue, in ms since the start of the queue; it is played when `delay` has gone by after that. Else `time` gets 0. _packet_out_of_range: it is
// further from the number that is expected than the longest delay, before or after it; out_of_range counts how often that happens in a row.
// @retail 0x336384
c_packet_queue::e_packet_state c_packet_queue::get_packet_time(DWORD index, ULONGLONG *time)
{
	e_packet_state result;

	*time = 0;
	DWORD expected = ((DWORD)(output_time / packet_time) + start_index) & k_packet_number_mask;
	DWORD base = expected + k_packet_number_mask + 1;
	DWORD low = (base - max_delay_packets) & k_packet_number_mask;
	DWORD high = (base + max_delay_packets) & k_packet_number_mask;

	if (low < high)                              // the usual case; in the others the range goes over the end of the numbers
	{
		if (index < low || index > high)
			result = _packet_out_of_range;
		else if (index >= expected)
			result = _packet_valid;
		else
			result = _packet_late;
	}
	else
	{
		if (index < low && index > high)
			result = _packet_out_of_range;
		else if (expected < high)                // the numbers start over between `low` and `expected`
		{
			if (expected <= index && index <= high)
				result = _packet_valid;
			else
				result = _packet_late;
		}
		else                                     // they start over between `expected` and `high`
		{
			if (low > index || index >= expected)
				result = _packet_valid;
			else
				result = _packet_late;
		}
	}
	if (result == _packet_valid)
		*time = ((index - expected) & k_packet_number_mask) * packet_time + output_time;
	if (result == _packet_out_of_range)
		out_of_range++;
	else
		out_of_range = 0;
	return result;
}

// Takes the first packet out of a list. `tail` is null for the list of free packets.
// @retail 0x336431
s_queued_packet *c_packet_queue::take_first(s_queued_packet **head, s_queued_packet **tail)
{
	s_queued_packet *record = *head;
	*head = record->next;
	if (*head)
		(*head)->previous = 0;
	record->next = 0;
	if (tail && *head == 0)
		*tail = 0;
	return record;
}

// Returns true if a packet for this time is waiting.
// @retail 0x33645b
BOOL c_packet_queue::has_packet_at(ULONGLONG time)
{
	BOOL result = 0;
	for (s_queued_packet *record = first; record; record = record->next)
	{
		if (time < record->time)
			break;
		if (time == record->time)
		{
			result = 1;
			break;
		}
	}
	return result;
}

// Puts a packet into the waiting list by its time. Returns E_FAIL if there is one for this time.
// @retail 0x336494
HRESULT c_packet_queue::insert(s_queued_packet *record)
{
	HRESULT result = 0;

	in_use++;
	if (first == 0)
	{
		last = record;
		first = record;
	}
	else
	{
		s_queued_packet *before = last;
		while (before && record->time < before->time)
			before = before->previous;
		if (before == 0)
		{
			first->previous = record;
			record->next = first;
			first = record;
		}
		else if (record->time != before->time)
		{
			record->next = before->next;
			record->previous = before;
			before->next = record;
			if (record->next == 0)
				last = record;
			else
				record->next->previous = record;
		}
		else
		{
			in_use--;
			result = E_FAIL;
		}
	}
	return result;
}

// Returns true if it is time to play the next packet, whether it has come or not. False before the queue has started.
// @retail 0x336525
BOOL c_packet_queue::is_delay_over()
{
	BOOL result = 0;
	if (started)
	{
		ULONGLONG time = get_time() - start_time;
		if ((LONG)time - (LONG)output_time >= (LONG)delay)
			result = 1;
	}
	return result;
}

// Takes out the packet that must be played now. Returns null if it is not time yet, or, with `missing` set, if the packet has
// not come.
// @retail 0x336551
s_queued_packet *c_packet_queue::take_due_packet(BOOL *missing)
{
	s_queued_packet *result = 0;

	*missing = 0;
	if (is_delay_over())
	{
		if (in_use > 0 && output_time == first->time)
		{
			result = take_first(&first, &last);
			in_use--;
		}
		else
			*missing = 1;
	}
	return result;
}

// Returns a packet record to the head of the free list for reuse without clearing its data.
// @retail 0x3365a1
void c_packet_queue::add_free(s_queued_packet *record)
{
	if (free_list)
	{
		free_list->previous = record;
		record->next = free_list;
	}
	free_list = record;
}

// Chooses the delay again between two spurts, so that about the share wanted_loss of the packets comes too late. If fewer were
// late than that, a delay shorter by one packet may do; if more, one longer by a packet. It is taken only if its share is
// nearer to the wanted one, and a longer one only if output_time, which goes back then, is not 0. For each delay the queue
// remembers the share of packets that came too late with it, a mean in which spurts
// with many packets count more. An untried delay starts at the wanted share.
// @retail 0x3365bb
void c_packet_queue::adapt_delay()
{
	KFLOATING_SAVE save;

	if (in_deferred_call())
		KeSaveFloatingPointState(&save);

	// the share of this spurt goes into the mean for the current delay, with a weight for its length
	DWORD delay_index = delay_packets - min_delay_packets;
	double count = received;
	double loss = late / count;
	loss = loss < 1.0 ? loss : 1.0;
	double weight = count * packet_weight;
	weight = weight < 1.0 ? weight : 1.0;
	last_weight = weight;
	losses[delay_index] = (1.0 - weight) * losses[delay_index] + weight * loss;
	received = 0;
	late = 0;

	// too few are late: a shorter delay. The output goes a packet ahead; the first packet, which would now be late, moves to the
	// place after it, or is dropped if that is taken
	if (losses[delay_index] < wanted_loss)
	{
		if (delay_index > 0 && fabs(losses[delay_index - 1] - wanted_loss) < fabs(losses[delay_index] - wanted_loss))
		{
			set_delay(delay - packet_time);
			output_time += packet_time;
			if (in_use > 0 && output_time > first->time)
			{
				if (has_packet_at(first->time + packet_time))
				{
					s_queued_packet *record = take_first(&first, &last);
					in_use--;
					add_free(record);
				}
				else
					first->time += packet_time;
			}
		}
	}
	else                                         // enough or too many are late: a longer one
	{
		if (delay_index + 1 < loss_count && fabs(losses[delay_index + 1] - wanted_loss) < fabs(losses[delay_index] - wanted_loss)
			&& 0 != output_time)
		{
			set_delay(delay + packet_time);
			output_time -= packet_time;
		}
	}

	if (in_deferred_call())
		KeRestoreFloatingPointState(&save);
}

// Frees the loss history, packet records, queue storage and copy of the last packet.
// @retail 0x336782
void c_packet_queue::shut_down()
{
	voice_engine_free(losses, k_tag_buffers);
	losses = 0;
	if (records)
	{
		delete[] records;
		records = 0;
	}
	voice_engine_free(memory, k_tag_buffers);
	memory = 0;
	last_packet.free();
}

// Prepares the queue: copies the settings, makes the records with their memory and puts them all into the list of free
// ones. Returns E_OUTOFMEMORY or the error of the system; everything is freed then.
// @retail 0x3367bd
HRESULT c_packet_queue::open(s_queue_settings *in)
{
	HRESULT result = 0;
	DWORD i;

	if (!QueryPerformanceFrequency(&frequency))
		result = HRESULT_FROM_WIN32(GetLastError());
	else
	{
		// the settings, with defaults for those that are 0
		s_queue_settings settings;
		settings.packet_time = in->packet_time;
		settings.wanted_loss = in->wanted_loss;
		settings.min_delay = in->min_delay;
		settings.max_delay = in->max_delay;
		settings.initial_delay = in->initial_delay;
		settings.packet_size = in->packet_size;
		settings.max_out_of_range = in->max_out_of_range;
		set_defaults(&settings);

		packet_time = settings.packet_time;
		record_count = settings.max_delay / settings.packet_time;
		initial_delay = settings.initial_delay;
		set_delay(initial_delay);
		wanted_loss = settings.wanted_loss;
		packet_weight = settings.packet_time * (1.0 / k_loss_memory);
		last_weight = 0;
		max_out_of_range = settings.max_out_of_range;
		received = 0;
		spurt = 0;
		late = 0;
		min_delay_packets = settings.min_delay / packet_time;
		max_delay_packets = settings.max_delay / packet_time;
		packet_size = settings.packet_size;
		loss_count = max_delay_packets - min_delay_packets + 1;
		// the memory: a share of late packets for each delay, the packets, their records
		losses = (double *)voice_engine_allocate(loss_count * sizeof(double), k_tag_buffers);
		if (losses == 0)
		{
			result = E_OUTOFMEMORY;
			goto done;
		}
		memory = (byte *)voice_engine_allocate(packet_size * record_count, k_tag_buffers);
		if (memory == 0)
		{
			result = E_OUTOFMEMORY;
			goto done;
		}
		records = new s_queued_packet[record_count];
		if (records == 0)
		{
			result = E_OUTOFMEMORY;
			goto done;
		}
		if (!last_packet.allocate(packet_size))
		{
			result = E_OUTOFMEMORY;
			goto done;
		}
		// links all records into the list of free ones
		for (i = 1; i < record_count - 1; i++)
		{
			records[i].data = memory + i * packet_size;
			records[i].previous = &records[i - 1];
			records[i].next = &records[i + 1];
		}
		free_list = records;
		records[0].next = &records[1];
		records[0].data = memory;
		records[record_count - 1].previous = &records[record_count - 2];
		records[record_count - 1].data = memory + (record_count - 1) * packet_size;
		// no delay has been tried yet
		for (i = 0; i < loss_count; i++)
			losses[i] = wanted_loss;
	}
done:               // A failed allocation closes the partially built queue.
	if (FAILED(result))
		shut_down();
	return result;
}

// Empties the queue, goes back to the first delay and forgets how many packets came too late with each. Returns 0. `last_packet`
// and `out_of_range` stay as they are, but the first packet that comes next sets out_of_range to 0, and takes the place of
// `last_packet` when it is played.
// @retail 0x3369eb
HRESULT c_packet_queue::flush()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();

	set_delay(initial_delay);
	output_time = 0;
	start_time = 0;
	started = 0;
	*(ULONGLONG *)&last_weight = 0;    // no floating point here: the state is not saved
	received = 0;
	spurt = 0;
	late = 0;
	free_waiting_packets();
	for (DWORD i = 0; i < loss_count; i++)
		*(ULONGLONG *)&losses[i] = *(ULONGLONG *)&wanted_loss;
	KfLowerIrql(irql);
	return 0;
}

// Empties the queue and starts over after the numbers have jumped. The time at which the next packet is due stays; the packet
// `index` gets its place delay_packets after that one, and earlier ones that still come find theirs in front of it. As in the original
// that packet does not count in `received`: if the very next one begins a new spurt, adapt_delay divides 0 by 0.
// @retail 0x336a85
void c_packet_queue::restart(DWORD index)
{
	start_time += output_time;
	start_index = (index - delay_packets) & k_packet_number_mask;
	output_time = 0;
	late = 0;
	received = 0;
	free_waiting_packets();
}

// Copies the packet that must be played now, and goes on to the next one. If it has not come, the last one is given out a second
// time with the next number; if that was done already, or if there was none yet, `size` is 0 and `out` stays as it was. Returns 0
// in all these cases, and E_FAIL with a `size` of 0 while it is not time yet, or before the queue has started.
// @retail 0x336ae5
HRESULT c_packet_queue::take_packet(byte *out, DWORD *size)
{
	HRESULT result = 0;
	BOOL missing;

	*size = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_queued_packet *record = take_due_packet(&missing);
	if (record == 0)
	{
		if (!missing)
		{
			result = E_FAIL;
			goto done;
		}
		if (!last_packet.used)
		{
			memcpy(out, last_packet.data, packet_size);
			*size = packet_size;
			last_packet.used = 1;
			((s_packet_header *)out)->index++;
		}
	}
	else
	{
		memcpy(out, record->data, packet_size);
		*size = packet_size;
		memcpy(last_packet.data, record->data, packet_size);
		last_packet.used = 0;
		add_free(record);
	}
	output_time += packet_time;
done:
	KfLowerIrql(irql);
	return result;
}

// Takes a free packet. Returns null if there is none.
// @retail 0x336bd9
s_queued_packet *c_packet_queue::take_free()
{
	if (free_list == 0)
		return 0;
	return take_first(&free_list, 0);
}

// Takes a packet from the network; its header has its own number and the number of its spurt. The first packet starts the queue;
// a new spurt is the moment to adapt the delay. A packet that is too late is only counted. One that is far off is dropped, but
// with more than max_out_of_range of them in a row the queue starts over with the last of them. Returns E_FAIL if there is a
// packet for the same time already, which is found out only while a record is free; 0 also when the packet was dropped, or when
// no record is free. As in the original each change of the spurt's number counts as a new spurt, also the change back in a packet
// of the last spurt that comes late: around such a packet the delay can change twice in the middle of speech. As in the original
// the test for a late packet's spurt is always true, because `spurt` is that of the packet by then: a late packet of the last
// spurt is counted, too.
// @retail 0x336bed
HRESULT c_packet_queue::add_packet(byte *packet)
{
	HRESULT result = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	DWORD index = ((s_packet_header *)packet)->index;
	byte packet_spurt = ((s_packet_header *)packet)->spurt;
	ULONGLONG time;
	s_queued_packet *record;

	// the first packet: times and numbers count from it. `synchronized` is always 1
	if (!started)
	{
		if (synchronized)
		{
			time = get_time();
			set_common_start(time, packet_time);
			start_time = round_to_common_start(time);
		}
		else
			start_time = get_time();
		output_time = 0;
		spurt = packet_spurt;
		start_index = index;
		started = 1;
	}
	if (packet_spurt != spurt)
	{
		adapt_delay();
		spurt = packet_spurt;
	}

	e_packet_state state = get_packet_time(index, &time);
	received++;
	switch (state)
	{
	case _packet_out_of_range:
		if (max_out_of_range >= out_of_range)
			break;
		restart(index);
		get_packet_time(index, &time);
		// and on as with a valid one
	case _packet_valid:
		record = take_free();
		if (record)
		{
			record->time = time;
			memcpy(record->data, packet, packet_size);
			result = insert(record);
			if (FAILED(result))
			{
				add_free(record);
				received--;
			}
		}
		break;
	case _packet_late:
		if (packet_spurt == spurt)
			late++;
		break;
	}
	KfLowerIrql(irql);
	return result;
}
