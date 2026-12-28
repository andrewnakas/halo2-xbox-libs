// The queue between the network and the decoder: puts the packets of a remote talker into order, keeps them until late ones can
// have come too, and fits that delay to what the network does. Begin with add_packet and take_packet at the end.
// @flags /O1 /Oi
#include "xhv_lib.h"
#include "layout_checks.h"
extern "C" double __cdecl fabs(double);

struct s_packet_header { word spurt : 4; word index : 12; };
CHECK_SIZE(s_packet_header, 0x2);

// An empty one, in no list.
// @retail 0x336191
s_queued_packet::s_queued_packet() : time(0), data(0), previous(0), next(0)
{
}

// Frees the copy.
// @retail 0x3361a5
void s_last_packet::free()
{
	if (data)
	{
		voice_engine_free(data, k_tag_buffers);
		data = 0;
	}
}

// Allocates the copy. False if there is no memory.
// @retail 0x3361bb
BOOL s_last_packet::allocate(DWORD size)
{
	data = (byte *)voice_engine_allocate(size, k_tag_buffers);
	if (data == 0)
		return 0;
	used = 1;
	return 1;
}

// The time since the console was started, in ms.
// @retail 0x3361d9
ULONGLONG c_packet_queue::get_time()
{
	LARGE_INTEGER count;
	QueryPerformanceCounter(&count);
	return count.QuadPart * 1000 / frequency.QuadPart;
}

// Sets how many ms of voice should be in the queue before one packet is taken out.
// @retail 0x336212
void c_packet_queue::set_delay(ULONGLONG time)
{
	delay = time;
	delay_packets = (DWORD)(time / packet_time);
}

// Moves a time to a multiple of the period since the first queue started, so that all queues take out their packets at the same
// moment. It was to be the nearest multiple, but as in the original the time itself is compared with half a period, not the
// rest; so it is always the next one.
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

// Fills in what the caller left at 0.
// @retail 0x336326
void c_packet_queue::set_defaults(s_queue_settings *config)
{
	if (config->packet_time == 0)
		config->packet_time = k_frame_time;
	if (config->min_delay == 0)
		config->min_delay = 80;
	if (config->max_delay == 0)
		config->max_delay = 500;
	if (config->initial_delay == 0)
		config->initial_delay = 240;
	if (0.0 == config->wanted_loss)
		config->wanted_loss = 0.005;
	if (config->max_out_of_range == 0)
		config->max_out_of_range = 10;
}

// Calculates from the number of a packet, which has 12 bits, when it must be played. `time` gets that, in ms since the start of
// the queue. Tells whether the packet is too late, or so far away that the numbers must have started anew.
// @retail 0x336384
c_packet_queue::e_packet_state c_packet_queue::get_packet_time(DWORD index, ULONGLONG *time)
{
	e_packet_state result;

	*time = 0;
	DWORD expected = ((DWORD)(output_time / packet_time) + start_index) & k_packet_number_mask;
	DWORD base = expected + k_packet_number_mask + 1;
	DWORD low = (base - max_delay_packets) & k_packet_number_mask;
	DWORD high = (base + max_delay_packets) & k_packet_number_mask;

	if (low < high)
	{
		if (index < low || index > high)
			result = packet_out_of_range;
		else if (index >= expected)
			result = packet_valid;
		else
			result = packet_late;
	}
	else
	{
		if (index < low && index > high)
			result = packet_out_of_range;
		else if (expected < high)
		{
			if (expected <= index && index <= high)
				result = packet_valid;
			else
				result = packet_late;
		}
		else
		{
			if (low > index || index >= expected)
				result = packet_valid;
			else
				result = packet_late;
		}
	}
	if (result == packet_valid)
		*time = ((index - expected) & k_packet_number_mask) * packet_time + output_time;
	if (result == packet_out_of_range)
		out_of_range++;
	else
		out_of_range = 0;
	return result;
}

// Takes the first packet out of a list. `tail` is null for the list of free packets.
// @retail 0x336431
s_queued_packet *c_packet_queue::take_first(s_queued_packet **head, s_queued_packet **tail)
{
	s_queued_packet *buffer = *head;
	*head = buffer->next;
	if (*head)
		(*head)->previous = 0;
	buffer->next = 0;
	if (tail && *head == 0)
		*tail = 0;
	return buffer;
}

// True if a packet for this time is waiting.
// @retail 0x33645b
BOOL c_packet_queue::has_time(ULONGLONG time)
{
	BOOL result = 0;
	for (s_queued_packet *buffer = first; buffer; buffer = buffer->next)
	{
		if (time < buffer->time)
			break;
		if (time == buffer->time)
		{
			result = 1;
			break;
		}
	}
	return result;
}

// Puts a packet into the waiting list by its time. E_FAIL if there is one for this time.
// @retail 0x336494
HRESULT c_packet_queue::insert(s_queued_packet *buffer)
{
	HRESULT result = 0;

	in_use++;
	if (first == 0)
	{
		last = buffer;
		first = buffer;
	}
	else
	{
		s_queued_packet *before = last;
		while (before && buffer->time < before->time)
			before = before->previous;
		if (before == 0)
		{
			first->previous = buffer;
			buffer->next = first;
			first = buffer;
		}
		else if (buffer->time != before->time)
		{
			buffer->next = before->next;
			buffer->previous = before;
			before->next = buffer;
			if (buffer->next == 0)
				last = buffer;
			else
				buffer->next->previous = buffer;
		}
		else
		{
			in_use--;
			result = E_FAIL;
		}
	}
	return result;
}

// True if the next packet has waited as long as it should.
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

// Takes out the packet that must be played now. Null if it is not time yet, or, with `missing` set, if the packet has not come.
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

// Puts a packet into the list of free ones.
// @retail 0x3365a1
void c_packet_queue::add_free(s_queued_packet *buffer)
{
	if (free_list)
	{
		free_list->previous = buffer;
		buffer->next = free_list;
	}
	free_list = buffer;
}

// Between two spurts: notes which share of the packets came too late with the current delay, and makes the delay a packet
// longer or shorter if the share with that one is nearer to the wanted share. A delay that was never tried counts as if it had
// exactly the wanted share, so it is tried.
// @retail 0x3365bb
void c_packet_queue::adapt_delay()
{
	KFLOATING_SAVE save;

	if (in_deferred_call())
		KeSaveFloatingPointState(&save);

	DWORD i = delay_packets - min_delay_packets;
	double count = received;
	double loss = late / count;
	loss = loss < 1.0 ? loss : 1.0;
	double weight = count * packet_weight;
	weight = weight < 1.0 ? weight : 1.0;
	last_weight = weight;
	losses[i] = (1.0 - weight) * losses[i] + weight * loss;
	received = 0;
	late = 0;

	if (losses[i] < wanted_loss)
	{
		if (i > 0 && fabs(losses[i - 1] - wanted_loss) < fabs(losses[i] - wanted_loss))
		{
			set_delay(delay - packet_time);
			output_time += packet_time;
			if (in_use > 0 && output_time > first->time)
			{
				if (has_time(first->time + packet_time))
				{
					s_queued_packet *buffer = take_first(&first, &last);
					in_use--;
					add_free(buffer);
				}
				else
					first->time += packet_time;
			}
		}
	}
	else
	{
		if (i + 1 < loss_count && fabs(losses[i + 1] - wanted_loss) < fabs(losses[i] - wanted_loss) && 0 != output_time)
		{
			set_delay(delay + packet_time);
			output_time -= packet_time;
		}
	}

	if (in_deferred_call())
		KeRestoreFloatingPointState(&save);
}

// Frees everything.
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

// Prepares the queue. E_OUTOFMEMORY or the error of the system; everything is freed then.
// @retail 0x3367bd
HRESULT c_packet_queue::open(s_queue_settings *in)
{
	HRESULT result = 0;
	DWORD i;

	if (!QueryPerformanceFrequency(&frequency))
		result = HRESULT_FROM_WIN32(GetLastError());
	else
	{
		s_queue_settings config;
		config.packet_time = in->packet_time;
		config.wanted_loss = in->wanted_loss;
		config.min_delay = in->min_delay;
		config.max_delay = in->max_delay;
		config.initial_delay = in->initial_delay;
		config.packet_size = in->packet_size;
		config.max_out_of_range = in->max_out_of_range;
		set_defaults(&config);

		packet_time = config.packet_time;
		buffer_count = config.max_delay / config.packet_time;
		initial_delay = config.initial_delay;
		set_delay(initial_delay);
		wanted_loss = config.wanted_loss;
		packet_weight = config.packet_time * (1.0 / 30000.0);
		last_weight = 0;
		max_out_of_range = config.max_out_of_range;
		received = 0;
		spurt = 0;
		late = 0;
		min_delay_packets = config.min_delay / packet_time;
		max_delay_packets = config.max_delay / packet_time;
		packet_size = config.packet_size;
		loss_count = max_delay_packets - min_delay_packets + 1;
		losses = (double *)voice_engine_allocate(loss_count * sizeof(double), k_tag_buffers);
		if (losses == 0)
		{
			result = E_OUTOFMEMORY;
			goto done;
		}
		memory = (byte *)voice_engine_allocate(packet_size * buffer_count, k_tag_buffers);
		if (memory == 0)
		{
			result = E_OUTOFMEMORY;
			goto done;
		}
		records = new s_queued_packet[buffer_count];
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
		for (i = 1; i < buffer_count - 1; i++)
		{
			records[i].data = memory + i * packet_size;
			records[i].previous = &records[i - 1];
			records[i].next = &records[i + 1];
		}
		free_list = records;
		records[0].next = &records[1];
		records[0].data = memory;
		records[buffer_count - 1].previous = &records[buffer_count - 2];
		records[buffer_count - 1].data = memory + (buffer_count - 1) * packet_size;
		for (i = 0; i < loss_count; i++)
			losses[i] = wanted_loss;
	}
done:
	if (FAILED(result))
		shut_down();
	return result;
}

// Empties the queue and forgets what was measured. Returns 0.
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
	while (in_use)
	{
		s_queued_packet *buffer = take_first(&first, &last);
		in_use--;
		add_free(buffer);
	}
	for (DWORD i = 0; i < loss_count; i++)
		*(ULONGLONG *)&losses[i] = *(ULONGLONG *)&wanted_loss;
	KfLowerIrql(irql);
	return 0;
}

// Empties the queue and begins with the packet `index` after the numbers have jumped.
// @retail 0x336a85
void c_packet_queue::restart(DWORD index)
{
	start_time += output_time;
	start_index = (index - delay_packets) & k_packet_number_mask;
	output_time = 0;
	late = 0;
	received = 0;
	while (in_use)
	{
		s_queued_packet *buffer = take_first(&first, &last);
		in_use--;
		add_free(buffer);
	}
}

// Copies the packet that must be played now. If it has not come, the last one is given out a second time with the next number,
// but only once; then `size` is 0. E_FAIL while it is not time yet.
// @retail 0x336ae5
HRESULT c_packet_queue::take_packet(byte *out, DWORD *size)
{
	HRESULT result = 0;
	BOOL missing;

	*size = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_queued_packet *buffer = take_due_packet(&missing);
	if (buffer == 0)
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
		memcpy(out, buffer->data, packet_size);
		*size = packet_size;
		memcpy(last_packet.data, buffer->data, packet_size);
		last_packet.used = 0;
		add_free(buffer);
	}
	output_time += packet_time;
done:
	KfLowerIrql(irql);
	return result;
}

// Takes a free packet; null if there is none.
// @retail 0x336bd9
s_queued_packet *c_packet_queue::take_free()
{
	if (free_list == 0)
		return 0;
	return take_first(&free_list, 0);
}

// Takes a packet from the network. The first one starts the queue; a new spurt is the moment to adapt the delay. A packet that
// is too late is only counted; one that is far off is dropped, but with more than max_out_of_range of them in a row the queue starts
// anew. E_FAIL if there is one for the same time already; 0 also when it was dropped, or when no free packet is left. As in the
// original every other number of a spurt counts as a new one, also that of the spurt before in a packet that comes late; so the test
// for a late packet's spurt is always true.
// @retail 0x336bed
HRESULT c_packet_queue::add_packet(byte *packet)
{
	HRESULT result = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	DWORD index = ((s_packet_header *)packet)->index;
	byte packet_spurt = ((s_packet_header *)packet)->spurt;
	ULONGLONG time;
	s_queued_packet *buffer;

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
	case packet_out_of_range:
		if (max_out_of_range >= out_of_range)
			break;
		restart(index);
		get_packet_time(index, &time);
	case packet_valid:
		buffer = take_free();
		if (buffer)
		{
			buffer->time = time;
			memcpy(buffer->data, packet, packet_size);
			result = insert(buffer);
			if (FAILED(result))
			{
				add_free(buffer);
				received--;
			}
		}
		break;
	case packet_late:
		if (packet_spurt == spurt)
			late++;
		break;
	}
	KfLowerIrql(irql);
	return result;
}
