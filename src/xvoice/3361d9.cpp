// Voice engine: the queue between the network and the decoder. Orders the packets of one remote talker by time, holds
// them back until enough is there, and adjusts that amount to the measured losses.
// @flags /O1 /Oi
#include "xhv_lib.h"

extern "C" double __cdecl fabs(double);

namespace XHVNamespace
{
struct s_packet_header { word spurt : 4; word index : 12; };

ULONGLONG CNetworkQueue::GetTickCount()
{
	LARGE_INTEGER count;
	QueryPerformanceCounter(&count);
	return count.QuadPart * 1000 / frequency.QuadPart;
}

void CNetworkQueue::SetHighWaterMark(ULONGLONG time)
{
	high_water = time;
	high_water_packets = (DWORD)(time / packet_time);
}

ULONGLONG __stdcall CNetworkQueue::GetRealOutputTime(ULONGLONG time)
{
	ULONGLONG result;
	ULONGLONG rest = (time - data_484398) % data_4843a0;
	if (time < data_4843a0 / 2)
		result = time - rest;
	else
		result = data_4843a0 - rest + time;
	return result;
}

void CNetworkQueue::SetConfigDefaults(QueueConfig *config)
{
	if (config->packet_time == 0)
		config->packet_time = 20;
	if (config->field_c == 0)
		config->field_c = 80;
	if (config->field_8 == 0)
		config->field_8 = 500;
	if (config->field_10 == 0)
		config->field_10 = 240;
	if (0.0 == config->field_18)
		config->field_18 = 0.005;
	if (config->field_20 == 0)
		config->field_20 = 10;
}

CNetworkQueue::StateOfPacket CNetworkQueue::GetTimestamp(DWORD index, ULONGLONG *time)
{
	StateOfPacket result;

	*time = 0;
	DWORD expected = ((DWORD)(output_time / packet_time) + start_index) & 0xfff;
	DWORD base = expected + 0x1000;
	DWORD low = (base - field_4c) & 0xfff;
	DWORD high = (base + field_4c) & 0xfff;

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
		*time = ((index - expected) & 0xfff) * packet_time + output_time;
	if (result == packet_out_of_range)
		out_of_range++;
	else
		out_of_range = 0;
	return result;
}

DLBufferList *CNetworkQueue::RemoveFirstBuffer(DLBufferList **head, DLBufferList **tail)
{
	DLBufferList *buffer = *head;
	*head = buffer->next;
	if (*head)
		(*head)->previous = 0;
	buffer->next = 0;
	if (tail && *head == 0)
		*tail = 0;
	return buffer;
}

BOOL CNetworkQueue::IsTimeStampInList(ULONGLONG time)
{
	BOOL result = 0;
	for (DLBufferList *buffer = first; buffer; buffer = buffer->next)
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

HRESULT CNetworkQueue::AddInUseBuffer(DLBufferList *buffer)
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
		DLBufferList *before = last;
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
			result = E_FAIL_;
		}
	}
	return result;
}

BOOL CNetworkQueue::IsHWMReached()
{
	BOOL result = 0;
	if (started)
	{
		ULONGLONG time = GetTickCount() - start_time;
		if ((LONG)time - (LONG)output_time >= (LONG)high_water)
			result = 1;
	}
	return result;
}

DLBufferList *CNetworkQueue::GetOutputWorkingBuffer(BOOL *missing)
{
	DLBufferList *result = 0;

	*missing = 0;
	if (IsHWMReached())
	{
		if (in_use > 0 && output_time == first->time)
		{
			result = RemoveFirstBuffer(&first, &last);
			in_use--;
		}
		else
			*missing = 1;
	}
	return result;
}

void CNetworkQueue::AddFreeBuffer(DLBufferList *buffer)
{
	if (free_list)
	{
		free_list->previous = buffer;
		buffer->next = free_list;
	}
	free_list = buffer;
}

void CNetworkQueue::RecomputeQueueParameters()
{
	KFLOATING_SAVE save;

	if (in_deferred_call())
		KeSaveFloatingPointState(&save);

	DWORD i = high_water_packets - field_50;
	double count = received;
	double loss = late / count;
	loss = loss < 1.0 ? loss : 1.0;
	double weight = count * field_70;
	weight = weight < 1.0 ? weight : 1.0;
	field_78 = weight;
	losses[i] = (1.0 - weight) * losses[i] + weight * loss;
	received = 0;
	late = 0;

	if (losses[i] < field_68)
	{
		if (i > 0 && fabs(losses[i - 1] - field_68) < fabs(losses[i] - field_68))
		{
			SetHighWaterMark(high_water - packet_time);
			output_time += packet_time;
			if (in_use > 0 && output_time > first->time)
			{
				if (IsTimeStampInList(first->time + packet_time))
				{
					DLBufferList *buffer = RemoveFirstBuffer(&first, &last);
					in_use--;
					AddFreeBuffer(buffer);
				}
				else
					first->time += packet_time;
			}
		}
	}
	else
	{
		if (i + 1 < loss_count && fabs(losses[i + 1] - field_68) < fabs(losses[i] - field_68) && 0 != output_time)
		{
			SetHighWaterMark(high_water + packet_time);
			output_time -= packet_time;
		}
	}

	if (in_deferred_call())
		KeRestoreFloatingPointState(&save);
}

void CNetworkQueue::Shutdown()
{
	XHVSysFree(losses, 0x21);
	losses = 0;
	if (lists)
	{
		delete[] lists;
		lists = 0;
	}
	XHVSysFree(memory, 0x21);
	memory = 0;
	backup.Shutdown();
}

HRESULT CNetworkQueue::InitializeQueue(QueueConfig *in)
{
	HRESULT result = 0;
	DWORD i;

	if (!QueryPerformanceFrequency(&frequency))
		result = HRESULT_FROM_WIN32(GetLastError());
	else
	{
		QueueConfig config;
		config.packet_time = in->packet_time;
		config.field_18 = in->field_18;
		config.field_c = in->field_c;
		config.field_8 = in->field_8;
		config.field_10 = in->field_10;
		config.packet_size = in->packet_size;
		config.field_20 = in->field_20;
		SetConfigDefaults(&config);

		packet_time = config.packet_time;
		buffer_count = config.field_8 / config.packet_time;
		initial_high_water = config.field_10;
		SetHighWaterMark(initial_high_water);
		field_68 = config.field_18;
		field_70 = config.packet_time * (1.0 / 30000.0);
		field_78 = 0;
		max_out_of_range = config.field_20;
		received = 0;
		spurt = 0;
		late = 0;
		field_50 = config.field_c / packet_time;
		field_4c = config.field_8 / packet_time;
		packet_size = config.packet_size;
		loss_count = field_4c - field_50 + 1;
		losses = (double *)XHVSysAlloc(loss_count * sizeof(double), 0x21);
		if (losses == 0)
		{
			result = E_NOMEMORY_;
			goto done;
		}
		memory = (byte *)XHVSysAlloc(packet_size * buffer_count, 0x21);
		if (memory == 0)
		{
			result = E_NOMEMORY_;
			goto done;
		}
		lists = new DLBufferList[buffer_count];
		if (lists == 0)
		{
			result = E_NOMEMORY_;
			goto done;
		}
		if (!backup.Initialize(packet_size))
		{
			result = E_NOMEMORY_;
			goto done;
		}
		for (i = 1; i < buffer_count - 1; i++)
		{
			lists[i].data = memory + i * packet_size;
			lists[i].previous = &lists[i - 1];
			lists[i].next = &lists[i + 1];
		}
		free_list = lists;
		lists[0].next = &lists[1];
		lists[0].data = memory;
		lists[buffer_count - 1].previous = &lists[buffer_count - 2];
		lists[buffer_count - 1].data = memory + (buffer_count - 1) * packet_size;
		for (i = 0; i < loss_count; i++)
			losses[i] = field_68;
	}
done:
	if (FAILED(result))
		Shutdown();
	return result;
}

HRESULT CNetworkQueue::Flush()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();

	SetHighWaterMark(initial_high_water);
	output_time = 0;
	start_time = 0;
	started = 0;
	*(ULONGLONG *)&field_78 = 0;    // no floating point here: the state is not saved
	received = 0;
	spurt = 0;
	late = 0;
	while (in_use)
	{
		DLBufferList *buffer = RemoveFirstBuffer(&first, &last);
		in_use--;
		AddFreeBuffer(buffer);
	}
	for (DWORD i = 0; i < loss_count; i++)
		*(ULONGLONG *)&losses[i] = *(ULONGLONG *)&field_68;
	KfLowerIrql(irql);
	return 0;
}

void CNetworkQueue::Reset(DWORD index)
{
	start_time += output_time;
	start_index = (index - high_water_packets) & 0xfff;
	output_time = 0;
	late = 0;
	received = 0;
	while (in_use)
	{
		DLBufferList *buffer = RemoveFirstBuffer(&first, &last);
		in_use--;
		AddFreeBuffer(buffer);
	}
}

HRESULT CNetworkQueue::OutputProcess(byte *out, DWORD *size)
{
	HRESULT result = 0;
	BOOL missing;

	*size = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	DLBufferList *buffer = GetOutputWorkingBuffer(&missing);
	if (buffer == 0)
	{
		if (!missing)
		{
			result = E_FAIL_;
			goto done;
		}
		if (!backup.used)
		{
			memcpy(out, backup.data, packet_size);
			*size = packet_size;
			backup.used = 1;
			((s_packet_header *)out)->index++;
		}
	}
	else
	{
		memcpy(out, buffer->data, packet_size);
		*size = packet_size;
		memcpy(backup.data, buffer->data, packet_size);
		backup.used = 0;
		AddFreeBuffer(buffer);
	}
	output_time += packet_time;
done:
	KfLowerIrql(irql);
	return result;
}

DLBufferList *CNetworkQueue::GetInputWorkingBuffer()
{
	if (free_list == 0)
		return 0;
	return RemoveFirstBuffer(&free_list, 0);
}

HRESULT CNetworkQueue::InputProcess(byte *packet)
{
	HRESULT result = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	DWORD index = ((s_packet_header *)packet)->index;
	byte packet_spurt = ((s_packet_header *)packet)->spurt;
	ULONGLONG time;
	DLBufferList *buffer;

	if (!started)
	{
		if (synchronized)
		{
			time = GetTickCount();
			SetActivationTime(time, packet_time);
			start_time = GetRealOutputTime(time);
		}
		else
			start_time = GetTickCount();
		output_time = 0;
		spurt = packet_spurt;
		start_index = index;
		started = 1;
	}
	if (packet_spurt != spurt)
	{
		RecomputeQueueParameters();
		spurt = packet_spurt;
	}
	StateOfPacket state = GetTimestamp(index, &time);
	received++;
	switch (state)
	{
	case packet_out_of_range:
		if (max_out_of_range >= out_of_range)
			break;
		Reset(index);
		GetTimestamp(index, &time);
	case packet_valid:
		buffer = GetInputWorkingBuffer();
		if (buffer)
		{
			buffer->time = time;
			memcpy(buffer->data, packet, packet_size);
			result = AddInUseBuffer(buffer);
			if (FAILED(result))
			{
				AddFreeBuffer(buffer);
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
}
