// The sound library: running the codec's bus master and its interrupt, and the encoder for digital receivers.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern "C" void *memcpy(void *, const void *, unsigned int);

extern c_output *data_387120;
extern KINTERRUPT data_387128;
extern const dword data_386ab4[2];   // registers of the two outputs
extern const dword data_386ac0[2];   // and their bits in the interrupt status
extern const dword data_563b80[], data_563ea0[], data_5644a0[], data_565068[], data_5671f0[], data_568b38[], data_56a688[], data_56a978[], data_56aca0[];

#define CHANNEL_BYTE(offset) CODEC_BYTE(0x100 + data_386ab4[index] + (offset))

void c_output_channel::function_384fca(dword bytes)
{
	c_irql_lock lock;
	if (CHANNEL_BYTE(6) & 1)
		function_384f0a();
	if (bytes != -1)
		function_384dd5(bytes);
	CHANNEL_BYTE(0xb) = 0x1d;
}

HRESULT c_output_channel::function_385024(dword in_flags, void (__stdcall *in_callback)(dword), dword value)
{
	c_irql_lock lock;
	flags = in_flags;
	callback = in_callback;
	callback_value = value;
	blocks = (s_sample_block *)function_37d8eb(0x100, 0x1000, 4, 1);
	HRESULT result = HRESULT_FROM_POINTER(blocks);
	if (SUCCEEDED(result))
	{
		blocks_physical = MmGetPhysicalAddress(blocks);
		if (in_flags & 1)
		{
			buffer = function_37d8eb(0x2000, 0x1000, 4, 1);
			result = HRESULT_FROM_POINTER(buffer);
		}
		if (SUCCEEDED(result))
			function_384f0a();
	}
	return result;
}

#define FREE_CONTIGUOUS(p) if (p) { function_37d93a(p); (p) = 0; }

void c_output_channel::function_3850c6()
{
	c_irql_lock lock;
	function_384f7c(1);
	FREE_CONTIGUOUS(blocks);
	FREE_CONTIGUOUS(buffer);
	blocks_physical = 0;
}

// one block has been played
void c_output_channel::function_385114()
{
	if (count)
	{
		position += blocks[first].count;
		if (flags & 1)
		{
			if (count > 2)
				function_384d14(first + 1, count - 1, 0, 0);
			else
				function_384f7c(0);
		}
		else
			function_384d14(first + 1, count, 0, 0);
		if (callback)
			callback(callback_value);
	}
}

// reads the interrupt status; high bit: the interrupt is ours, low bits: which outputs
dword c_output::function_38516b()
{
	dword result;
	dword status = CODEC(0x130) & 0x51;
	if (status)
	{
		result = 0x80000000;
		for (dword i = 0; i < 2; i++)
		{
			if ((data_386ac0[i] & status) && channels[i])
			{
				word state = CODEC_WORD(0x106 + data_386ab4[channels[i]->index]);
				if (state & 8)
				{
					result |= 1 << i;
					if (flags & 1)
						channels[i]->function_385114();
					else
						interrupts[i].seen++;
				}
				CODEC_WORD(0x106 + data_386ab4[channels[i]->index]) = state;
			}
		}
		if (!(flags & 1) && (result & 3))
			KeInsertQueueDpc(&dpc, 0, 0);
		CODEC(0x130) = status & ~1;
	}
	else
		result = 0;
	return result;
}

BOOLEAN __stdcall function_384e03(void *output);

void c_output::function_38523f()
{
	long more;
	do
	{
		KeSynchronizeExecution(&data_387128, function_384e03, this);
		more = 0;
		for (dword i = 0; i < 2; i++)
		{
			if (interrupts[i].done)
			{
				more = 1;
				if (channels[i])
				{
					do
						channels[i]->function_385114();
					while (--interrupts[i].done);
				}
				else
					interrupts[i].done = 0;
			}
		}
	} while (more);
}

BOOLEAN __stdcall function_385298(PKINTERRUPT, void *output)
{
	return ((c_output *)output)->function_38516b() != 0;
}

void __stdcall function_3852a9(PKDPC, void *output, void *, void *)
{
	((c_output *)output)->function_38523f();
}

void c_output::function_3852b5(dword index)
{
	c_irql_lock lock;
	if (channels[index])
	{
		c_output_channel *channel = channels[index];
		channel->function_3850c6();
		function_37d9ba(channel);
		channels[index] = 0;
	}
}

void c_output::function_3852f4()
{
	c_irql_lock lock;
	if (data_387128.ServiceRoutine)
	{
		KeDisconnectInterrupt(&data_387128);
		data_387128.ServiceRoutine = 0;
	}
	if (dpc.Type == 0x13)
	{
		KeRemoveQueueDpc(&dpc);
		dpc.Type = ~dpc.Type;
	}
	if (shutdown.NotificationRoutine)
	{
		HalRegisterShutdownNotification(&shutdown, 0);
		shutdown.NotificationRoutine = 0;
	}
	for (dword i = 0; i < 2; i++)
		function_3852b5(i);
}

void __stdcall function_385363(HAL_SHUTDOWN_REGISTRATION *registration)
{
	CONTAINING_RECORD(registration, c_output, shutdown)->function_3852f4();
}

c_output::~c_output()
{
	function_3852f4();
	data_387120 = 0;
}

HRESULT c_output::function_38537f(dword in_flags)
{
	HRESULT result = 0;
	flags = in_flags;
	if (!function_384c4c())
		result = 0x88780078;
	if (SUCCEEDED(result))
		result = function_384ccd();
	if (SUCCEEDED(result))
	{
		for (dword i = 0; i < 2; i++)
			CODEC_BYTE(0x10b + data_386ab4[i]) = 2;
		if (!(flags & 1))
			KeInitializeDpc(&dpc, function_3852a9, this);
		KIRQL irql;
		dword vector = HalGetInterruptVector(6, &irql);
		KeInitializeInterrupt(&data_387128, function_385298, this, vector, irql, LevelSensitive, 1);
		if (!KeConnectInterrupt(&data_387128))
			result = 0x80004005;
		if (SUCCEEDED(result))
		{
			if (!function_384cb0(1, 0))
				result = 0x80004005;
		}
		if (SUCCEEDED(result))
		{
			if (!function_384cb0(0xc, 0x808))
				result = 0x80004005;
		}
		if (SUCCEEDED(result))
		{
			shutdown.NotificationRoutine = function_385363;
			HalRegisterShutdownNotification(&shutdown, 1);
		}
	}
	return result;
}

// ---- the encoder

dword __stdcall function_38545e()
{
	return 0xf458;
}

// the six parts of its program
void __stdcall function_385464(dword index, const dword **data, dword *count)
{
	switch (index)
	{
	case 0:
		*data = data_5644a0;
		*count = 0x2f2;
		break;
	case 1:
		*data = data_565068;
		*count = 0x862;
		break;
	case 2:
		*data = data_5671f0;
		*count = 0x652;
		break;
	case 3:
		*data = data_568b38;
		*count = 0x6d3;
		break;
	case 4:
		*data = data_56a688;
		*count = 0xbc;
		break;
	case 5:
		*data = data_56a978;
		*count = 0xc9;
		break;
	default:
		*data = 0;
		*count = 0;
		break;
	}
}

c_encoder::c_encoder() : effects(0)
{
	processor = 0;
	settings = 0;
}

dword *c_encoder::function_38550f()
{
	return settings;
}

#define MEMORY(offset) (((dword *)processor->memory->address)[(offset) / 4])

void c_encoder::function_385513(dword offset)
{
	s_block blocks[3];
	MEMORY(0x438) = offset >> 2;
	MEMORY(0x43c) = 0x600;
	for (dword i = 0; i < 3; i++)
	{
		blocks[i].address = (byte *)processor->memory->address + offset;
		blocks[i].physical = processor->memory->physical + offset;
		blocks[i].size = 0x1000;
		offset += 0x1000;
	}
	effects->function_37e42a(blocks, 3);
}

void c_encoder::function_38558a(dword address, dword size)
{
	MEMORY(0x440) = address;
	MEMORY(0x444) = size >> 2;
}

void c_encoder::function_3855b2(dword address, dword size)
{
	MEMORY(0x448) = address;
	MEMORY(0x460) = 1;
	MEMORY(0x468) = 1;
	MEMORY(0x44c) = size >> 2;
}

void c_encoder::function_3855f7()
{
	if (processor)
	{
		c_signal_processor *old = processor;
		old->function_383c46();
		function_37d9ba(old);
		processor = 0;
	}
}

void c_encoder::function_385614(c_effects *in_effects)
{
	struct { dword start, count; } parts[18];
	const dword *data;
	dword count;
	effects = in_effects;
	processor = new c_signal_processor(0);
	processor->function_383c74(0);
	processor->function_383d79(0, data_563b80, 0x320);
	data = data_563ea0;
	count = 0x17f;
	processor->function_383d79(0x600, data, count * 4);
	parts[0].start = 0x24;
	parts[0].count = 6;
	dword position = 0x300;
	for (dword i = 0; i < 6; i++)
	{
		function_385464(i, &data, &count);
		processor->function_383d79(position * 4, data, count * 4);
		parts[1 + i].start = position;
		parts[1 + i].count = count;
		position += count;
	}
	parts[10].start = position;
	parts[10].count = 0x18;
	processor->function_383d79(position * 4, data_56aca0, 0x60);
	settings = (dword *)((byte *)processor->memory->address + position * 4);
	position += 0x18;
	parts[11].start = 0;
	parts[11].count = 0;
	parts[12].count = 0;
	parts[13].count = 0;
	parts[17].start = position;
	parts[17].count = 0x2000;
	processor->function_383d79(0x400, parts, sizeof(parts));
	function_385513(data_387280[14].size - 0x3000);
}
