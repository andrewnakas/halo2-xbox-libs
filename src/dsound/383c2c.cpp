// The sound library: the memory of the two signal processors, the decryption of the effects image, setting up the audio
// processor, and the codec's bus master.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
}

extern c_output *data_387120;
extern KINTERRUPT data_387128;
extern qword data_387278;         // the last number of the key stream
extern dword data_386a90[2];      // memory of the encoder's delay lines
extern const dword data_386ab4[2];   // registers of the two outputs
extern s_page_entry *data_387350;

struct s_priority { dword value, field_4; };
extern const s_priority *data_3858a8;

#define CHANNEL_BYTE(offset) CODEC_BYTE(0x100 + data_386ab4[index] + (offset))
#define CHANNEL_WORD(offset) CODEC_WORD(0x100 + data_386ab4[index] + (offset))
#define CHANNEL(offset) CODEC(0x100 + data_386ab4[index] + (offset))

// ---- signal processors

c_signal_processor::c_signal_processor(long in_kind) : end(0), kind(in_kind)
{
	memset(&scratch, 0, sizeof(scratch));
}

void c_signal_processor::function_383c46()
{
	if (scratch.address && scratch.size)
	{
		MmLockUnlockBufferPages(scratch.address, scratch.size, 1);
		if (scratch.address)
		{
			function_37d8d3(scratch.address);
			scratch.address = 0;
		}
	}
}

void c_signal_processor::function_383c74(dword in_reserved)
{
	void *address;
	dword size;
	dword used;
	dword block = kind == 1 ? 12 : 14;
	memory = &data_387280[block];
	page_table = &data_387280[block + 1];
	end = (word)(page_table->size / sizeof(s_page_entry));
	reserved = in_reserved;
	s_page_entry *table = (s_page_entry *)page_table->address;
	size = memory->size;
	used = 0;
	address = memory->address;
	for (dword i = 0; i < end - in_reserved; i++)
	{
		table[i].address = function_3845ff(&address, &size, &used);
		table[i].control = 0;
	}
	if (kind)
	{
		APU(0x2040) = page_table->physical;
		APU(0x20d4) = end - reserved;
	}
	else
	{
		APU(0x2048) = page_table->physical;
		APU(0x20dc) = end;
	}
}

void c_signal_processor::function_383d27(const s_block *blocks, dword count, dword *offset)
{
	dword page = end - reserved;
	reserved -= count;
	s_page_entry *table = (s_page_entry *)data_387280[13].address;
	for (dword i = 0; i < count; i++)
	{
		table[page + i].address = blocks[i].physical;
		table[page + i].control = 0;
	}
	APU(0x20d4) = end - reserved;
	*offset = page << 12;
}

void c_signal_processor::function_383d79(dword offset, const void *data, dword size)
{
	memcpy((byte *)memory->address + offset, data, size);
}

HRESULT c_signal_processor::function_383da1(dword size)
{
	dword page = end - reserved;
	s_page_entry *table = (s_page_entry *)data_387280[13].address;
	dword pages = size >> 12;
	if (pages > reserved)
		goto no_memory;
	if (scratch.size < size)
	{
		s_shared_memory old = scratch;
		scratch.size = size;
		scratch.address = function_37d88c(data_tag, size, 1);
		if (!scratch.address)
		no_memory:
			return 0x8007000e;
		MmLockUnlockBufferPages(scratch.address, size, 0);
		for (dword i = 0; i < pages; i++)
		{
			table[page + i].address = MmGetPhysicalAddress((byte *)scratch.address + i * 0x1000);
			table[page + i].control = 0;
		}
		APU(0x20d4) = end - reserved + pages;
		if (old.size)
		{
			MmLockUnlockBufferPages(old.address, old.size, 1);
			if (old.address)
				function_37d8d3(old.address);
		}
	}
	return 0;
}

// ---- the effects image is encrypted

// a shift register: the next number goes to *out; a seed other than 0 starts it anew
void __stdcall function_383e79(qword seed, void *out, dword size)
{
	if (!seed)
	{
		((dword *)&seed)[1] = ((dword *)&data_387278)[1];
		((dword *)&seed)[0] = ((dword *)&data_387278)[0];
	}
	data_387278 = (((((seed << 2) ^ seed) << 1 ^ seed) << 60 ^ seed) & 0x8000000000000000) | seed >> 1;
	if (out)
		memcpy(out, &data_387278, size);
}

void __stdcall function_383ef2(void *key)
{
	function_383e79(0x7fa49bca49de12ba, 0, 0);
	for (long i = 80; i != 0; i--)
		function_383e79(0, key, 8);
}

long __stdcall function_383f1f(void *vector, byte *in, dword size, byte *out, long own_vector)
{
	byte key[8];
	byte state[8];
	dword i;
	function_383ef2(key);
	if (own_vector)
	{
		for (i = 0; i < 8; i++)
			state[i] = in[i] ^ key[i];
		if (vector)
			*(qword *)vector = *(qword *)state;
	}
	else
	{
		if (!vector)
			return -1;
		*(qword *)state = *(qword *)vector;
	}
	function_383e79(*(qword *)key, 0, 0);
	if (own_vector)
	{
		in += 8;
		size -= 8;
	}
	for (i = 0; i < size; i++)
	{
		byte random;
		byte value = in[i] - state[i & 7] * key[i & 7];
		byte k = key[i & 7];
		function_383e79(0, &random, 1);
		out[i] = k ^ random ^ value;
	}
	return 0;
}

// ---- setting up the audio processor

HRESULT c_hardware::function_383fee()
{
	APU_WAIT(0x20)
	for (dword i = 0; i < 0x100; i++)
		data_3872b0[i].field_00[31] = i & 0xffff;
	APU(0x202c) = data_387280[3].physical;
	APU(0x2038) = data_387280[7].physical;
	APU(0x203c) = data_387280[8].physical;
	APU(0x2030) = data_387280[5].physical;
	APU(0x2034) = data_387280[6].physical;
	APU(0x115c) = data_387280[4].physical;
	APU(0x202a4) = 0xfff;
	APU(0x202b0) = 0xfff;
	APU(0x202a0) = 0xfff;
	APU(0x202a8) = 0xfff;
	APU(0x202ac) = 0xfff;
	APU(0x20804) = 0x7ff;
	APU(0x20808) = data_387280[11].physical;
	APU(0x202c0) = (((data_3858a8[3].value & 0x1f) << 8 | data_3858a8[2].value & 0x1f) << 8 | data_3858a8[1].value & 0x1f) << 8 | data_3858a8[0].value & 0x1f;
	return 0;
}

#define NEW(p, type) p = new type; result = HRESULT_FROM_POINTER(p)

union u_control { dword value; struct { dword field_0_0 : 1; dword field_0_1 : 2; dword field_0_3 : 1; dword rest : 28; }; };

HRESULT c_hardware::function_3840c1()
{
	HRESULT result = 0;
	APU(0x2044) = data_387280[9].physical;
	APU(0x3ff00) = 0;
	APU(0x3ff04) = 0;
	dword last = (data_387280[0].size >> 12) - 1;
	APU(0x20d8) = last;
	APU(0x1148) = last;
	APU(0x3024) = 0;
	APU(0x3028) = 0x2000;
	s_page_entry *table = (s_page_entry *)data_387280[9].address;
	dword offset = 0;
	for (dword i = 0; i < 2; i++, table++)
	{
		dword address = data_387280[0].physical + offset;
		offset += 0x1000;
		APU_WAIT(8)
		APU(0x21800) = i;
		APU(0x21808) = address;
		table->address = address;
		table->control = 0;
	}
	APU_WAIT(8)
	APU(0x21000) = 0;
	APU(0x21004) = 0x2000;
	if (!effects)
	{
		effects = new c_effects;
		result = HRESULT_FROM_POINTER(effects);
		if (SUCCEEDED(result))
			effects->function_37e1b4();
	}
	u_control control;
	APU(0x3fffc) = 1;
	control.field_0_3 = 0;
	control.field_0_0 = 1;
	APU(0x3ff10) = control.value;
	APU(0x3ff14) = 0xff;
	APU(0x302c) = APU(0x3024);
	APU(0x303c) = APU(0x3034);
	APU(0x304c) = APU(0x3044);
	APU(0x305c) = APU(0x3054);
	APU(0x3fffc) = 3;
	return result;
}

HRESULT c_hardware::function_384200()
{
	HRESULT result = 0;
	APU(0x5fffc) = 1;
	long created = encoder == 0;
	if (created)
	{
		encoder = new c_encoder;
		result = HRESULT_FROM_POINTER(encoder);
		if (SUCCEEDED(result))
			encoder->function_385614(effects);
	}
	APU(0x204c) = data_387280[10].physical;
	APU(0x5ff00) = 0;
	APU(0x5ff04) = 0;
	APU(0x20e0) = (data_387280[1].size >> 12) - 1;
	s_page_entry *table = (s_page_entry *)data_387280[10].address;
	dword page = 0;
	for (dword i = 0; i < 2; i++)
	{
		dword n;
		for (n = 0; n < data_386a90[i] >> 12; n++)
		{
			table[page + n].address = data_387280[1].physical + (page + n) * 0x1000;
			table[page + n].control = 0;
		}
		dword start = page << 12;
		APU(0x4024 + i * 0x10) = start;
		APU(0x4028 + i * 0x10) = data_386a90[i] + start;
		page += n;
	}
	if (SUCCEEDED(result) && created)
	{
		encoder->function_38558a(0, 0x2000);
		encoder->function_3855b2(1, 0x4000);
		effects->function_37e43e((const s_block *)&data_387280[11], 1);
		if ((data_386b04 & 0xffff) != 2 && !(data_386b04 & 0x10000))
		{
			dword *settings = encoder->function_38550f();
			settings[1] = 0;
			settings[2] = 0;
			settings[3] = (data_386b04 & 0xffff) != 1 ? 2 : 1;
		}
	}
	APU(0x5ff5c) = 0;
	APU(0x5ff10) = 1;
	APU(0x5ff14) = 0xffffffff;
	APU(0x5fffc) = 3;
	return result;
}

HRESULT c_hardware::function_3843a4()
{
	dword address = data_387280[1].physical;
	HRESULT result = output.function_38537f(1);
	if (SUCCEEDED(result))
		result = output.function_384e11(0, 0);
	if (SUCCEEDED(result))
		result = output.channels[0]->function_385024(0, 0, 0);
	if (SUCCEEDED(result))
	{
		output.channels[0]->function_384e79(address, 0x2000);
		result = output.function_384e11(1, 0);
	}
	if (SUCCEEDED(result))
		result = output.channels[1]->function_385024(0, 0, 0);
	if (SUCCEEDED(result))
	{
		if (data_386b04 & 0x10000)
		{
			output.channels[1]->function_384e79(address + 0x2000, 0x4000);
			output.channels[1]->function_384da4(0x2000002);
		}
		else
		{
			output.channels[1]->function_384e79(address, 0x2000);
			output.channels[1]->function_384da4(0x2000000);
		}
	}
	return result;
}

union u_switch { dword value; struct { dword on : 1; dword rest : 31; }; };

void c_hardware::function_38445d(long on)
{
	c_irql_lock lock;
	u_switch control;
	control.value = APU(0x1004);
	control.on = on != 0;
	APU(0x1004) = control.value;
}

void c_hardware::function_384494(long on)
{
	c_irql_lock lock;
	u_switch control;
	control.value = APU(0x1510);
	control.on = on != 0;
	APU(0x1510) = control.value;
}

void c_hardware::function_3844cb(dword mode)
{
	c_irql_lock lock;
	dword value = APU(0x1100);
	switch (mode)
	{
	case 0:
		value = value & ~0x60 | 0x80;
		break;
	case 1:
		value &= ~0xe0;
		break;
	case 2:
		value |= 0x1007;
		break;
	case 3:
		value &= ~0x1007;
		break;
	}
	APU(0x1100) = value;
}

void c_hardware::function_384526(dword mode)
{
	c_irql_lock lock;
	dword value = APU(0x2000);
	switch (mode)
	{
	case 0:
		value &= ~0x18;
		break;
	case 1:
		value = value & ~0x10 | 8;
		break;
	case 2:
		value = value & ~8 | 0x10;
		break;
	case 3:
		value |= 0x18;
		break;
	case 4:
		value |= 7;
		break;
	case 5:
		value &= ~7;
		break;
	}
	APU(0x2000) = value;
}

HRESULT __stdcall function_38463c(s_shared_memory *memory, dword alignment, dword protection)
{
	memory->address = function_37d8eb(memory->size, alignment, protection, 1);
	HRESULT result = HRESULT_FROM_POINTER(memory->address);
	if (SUCCEEDED(result))
		memory->physical = MmGetPhysicalAddress(memory->address);
	return result;
}

inline dword mix_buffer_size() { return 0x800; }

// @symbol ?size@?1??function_38467b@c_hardware@@QAEXXZ@4KA 0x385768
void c_hardware::function_38467b()
{
	static dword size = mix_buffer_size();
	APU(0x2008) = size;
	APU(0x200c) = 0;
	APU(0x2010) = size;
	APU(0x2014) = size >> 1;
	APU(0x2018) = size - 1;
	APU(0x201c) = 0;
	APU(0x2020) = 0x600;
	APU(0x2024) = 0x100;
	APU(0x2028) = 0x100;
	APU(0x402c) = 0x600;
	APU(0x403c) = 0x3800;
}

HRESULT c_hardware::function_3846f5()
{
	HRESULT result = function_3840c1();
	if (SUCCEEDED(result))
	{
		result = function_384200();
		if (SUCCEEDED(result))
			KeStallExecutionProcessor(10000);
	}
	return result;
}

c_hardware::c_hardware(c_device_settings *in)
{
	settings = SHARE(c_device_settings, in);
}

c_hardware::~c_hardware()
{
	if (effects)
	{
		delete effects;
		effects = 0;
	}
	if (encoder)
	{
		c_encoder *old = encoder;
		old->function_3855f7();
		function_37d9ba(old);
		encoder = 0;
	}
	for (dword i = 0; i < 16; i++)
	{
		if (data_387280[i].owned)
		{
			if (data_387280[i].address)
			{
				function_37d93a(data_387280[i].address);
				data_387280[i].address = 0;
			}
		}
		else
			data_387280[i].address = 0;
		data_387280[i].physical = 0;
		data_387280[i].size = 0;
	}
	RELEASE(settings);
	RELEASE(heap);
}

HRESULT c_hardware::function_3847e9()
{
	APU(0x1004) = 0xd8;
	APU(0x1100) = 0x88;
	APU(0x2000) = 0;
	APU(0x1500) = 0;
	APU(0x1504) = 0x8000;
	APU(0x1508) = 0x800040;
	APU(0x150c) = 0;
	function_38467b();
	APU(0x1104) = 0xff;
	APU(0x1108) = 0x3f;
	APU(0x111c) = 0x7f;
	APU(0x1124) = 0x1fff;
	APU(0x1138) = 0x7ff;
	APU(0x1158) = 0x20;
	APU(0x112c) = 0;
	APU(0x1130) = 0x8000000;
	APU(0x1140) = 0;
	APU(0x1144) = 0x8000000;
	APU(0x1150) = 0;
	APU(0x1154) = 0x8000000;
	function_384494(0);
	function_3844cb(1);
	function_3844cb(2);
	function_384526(4);
	return 0;
}

__forceinline dword encoder_memory_size()
{
	dword size = 0;
	for (dword i = 0; i < 2; i++)
		size += data_386a90[i];
	return size;
}

HRESULT c_hardware::function_3848b6()
{
	HRESULT result = 0;
	struct { dword size, alignment; } blocks[16];
	blocks[0].size = 0x2000;
	blocks[0].alignment = 0x1000;
	blocks[1].size = encoder_memory_size();
	blocks[1].alignment = 0x1000;
	blocks[2].size = 4;
	blocks[2].alignment = 0x1000;
	blocks[3].size = 0x8000;
	blocks[3].alignment = 0x8000;
	blocks[4].size = 0x4020;
	blocks[4].alignment = 0x4000;
	blocks[5].size = 0x4000;
	blocks[5].alignment = 0x4000;
	blocks[6].size = 0x10000;
	blocks[6].alignment = 0x4000;
	blocks[7].size = 0x2000;
	blocks[7].alignment = 0x4000;
	blocks[8].size = 0x2000;
	blocks[8].alignment = 0x4000;
	blocks[9].size = 0x10;
	blocks[9].alignment = 0x4000;
	blocks[10].size = (blocks[1].size >> 12) * sizeof(s_page_entry);
	blocks[10].alignment = 0x4000;
	blocks[11].size = 0x1000;
	blocks[11].alignment = 0x4000;
	blocks[12].size = 0xc000;
	blocks[12].alignment = 0x4000;
	blocks[13].size = 0x1060;
	blocks[13].alignment = 0x4000;
	blocks[14].size = (function_38545e() / 0x1000 + 4) * 0x1000;
	blocks[14].alignment = 0x4000;
	blocks[15].size = (blocks[14].size >> 12) * sizeof(s_page_entry);
	blocks[15].alignment = 0x4000;
	if (data_38710c)
		heap = SHARE(c_shared_heap, data_38710c);
	else
	{
		heap = new c_shared_heap;
		result = HRESULT_FROM_POINTER(heap);
	}
	for (dword i = 0; i < 16 && SUCCEEDED(result); i++)
	{
		data_387280[i].size = blocks[i].size;
		result = function_38463c(&data_387280[i], blocks[i].alignment, 4);
		if (SUCCEEDED(result))
			data_387280[i].owned = !heap->function_380523(data_387280[i].address, (data_387280[i].size + 0xfff) / 0x1000 * 0x1000, data_387280[i].size);
	}
	return result;
}

union u_input { dword value; struct { dword low : 5; dword mode : 3; dword rest : 24; }; };

struct s_empty_notifier : c_notifier { s_empty_notifier() { entries = 0; count = 0; } };
long c_hardware::function_384a36(long idle)
{
	long tries = 667;
	s_empty_notifier notifier;
	c_irql_lock lock;
	long result;
	if (idle)
	{
		result = 0;
		if (!((volatile u_input *)0xfe801100)->mode && (APU(0x2000) & 0x18))
		{
			result = 1;
			APU_WAIT(4)
			APU(0x2010c) = 0;
			if (data_387280[4].address)
			{
				notifier.entries = (s_notification *)data_387280[4].address;
				notifier.count = 1;
				notifier.function_3808e4();
				APU(0x20104) = 2;
				while (!notifier.function_37f407(0))
				{
					KeStallExecutionProcessor(1);
					if (!tries--)
						break;
				}
				notifier.function_3808e4();
			}
			else
				KeStallExecutionProcessor(tries);
		}
	}
	else
	{
		APU_WAIT(4)
		APU(0x2010c) = 1;
	}
	return result;
}

void c_hardware::function_384b2e()
{
	function_384a36(1);
	function_38445d(0);
	function_384494(1);
	function_3844cb(0);
	function_384526(0);
	APU(0x2054) = 0xffff;
	APU(0x2060) = 0xffff;
	APU(0x206c) = 0xffff;
	APU(0x2058) = 0xffff;
	APU(0x2064) = 0xffff;
	APU(0x2070) = 0xffff;
	APU(0x205c) = 0xffff;
	APU(0x2068) = 0xffff;
	APU(0x2074) = 0xffff;
	APU(0x3fffc) = 0;
	APU(0x5fffc) = 1;
	output.function_3852f4();
}

HRESULT c_hardware::function_384bab()
{
	function_384b2e();
	HRESULT result = function_3848b6();
	if (SUCCEEDED(result))
		result = function_3847e9();
	if (SUCCEEDED(result))
		result = function_383fee();
	if (SUCCEEDED(result))
		result = function_3843a4();
	if (SUCCEEDED(result))
		result = function_3846f5();
	if (SUCCEEDED(result))
	{
		function_384526(1);
		output.channels[1]->function_384fca(-1);
		output.channels[0]->function_384fca(-1);
	}
	return result;
}

// ---- the codec's bus master

c_output::c_output()
{
	data_387120 = this;
}

// waits until the codec takes a command
long __stdcall function_384c1f()
{
	long tries = 1000;
	long result = 1;
	while (CODEC(0x134) & 1)
	{
		if (!tries--)
		{
			result = 0;
			break;
		}
		KeStallExecutionProcessor(20);
	}
	return result;
}

// takes the codec out of reset
long __stdcall function_384c4c()
{
	dword control = CODEC(0x12c);
	long result = 1;
	long tries = 1000;
	if (!(control & 2))
	{
		control |= 2;
		CODEC(0x12c) = control;
	}
	if (control & 8)
	{
		control &= ~0xc;
		CODEC(0x12c) = control;
	}
	while (!(CODEC(0x130) & 0x100))
	{
		if (!tries--)
		{
			result = 0;
			break;
		}
		KeStallExecutionProcessor(20);
	}
	return result;
}

void c_output::function_384c9c()
{
	for (dword i = 0; i < 2; i++)
	{
		interrupts[i].done += interrupts[i].seen;
		interrupts[i].seen = 0;
	}
}

long __stdcall function_384cb0(dword number, word value)
{
	long result = function_384c1f();
	if (result)
		CODEC_WORD(number * 2) = value;
	return result;
}

HRESULT c_output::function_384ccd()
{
	HRESULT result = 0;
	if (!function_384cb0(0x13, 0))
		result = 0x80004005;
	return result;
}

void c_output_channel::function_384ce5()
{
	c_irql_lock lock;
	CHANNEL_BYTE(0xb) = 0;
}

void c_output_channel::function_384d14(byte in_first, byte in_count, long set_first, long set_last)
{
	c_irql_lock lock;
	byte last;
	if (in_count)
	{
		last = in_first + in_count - 1;
		if (flags & 1)
		{
			in_first &= 0x1f;
			last &= 0x1f;
		}
		else
		{
			in_first %= in_count;
			last %= in_count;
		}
	}
	else
	{
		in_first = 0;
		last = 0;
	}
	if (set_first)
		CHANNEL_BYTE(4) = in_first;
	if (set_last)
		CHANNEL_BYTE(5) = last;
	first = in_first;
	count = in_count;
}

void c_output_channel::function_384da4(dword value)
{
	c_irql_lock lock;
	if (index == 1)
	{
		control = value;
		CODEC(0x17c) = value;
	}
}

void c_output_channel::function_384dd5(dword bytes)
{
	CHANNEL_WORD(8) = (word)blocks[first].count - (word)(bytes >> 1);
	field_2c = 0;
}

BOOLEAN __stdcall function_384e03(void *output)
{
	((c_output *)output)->function_384c9c();
	return 1;
}

HRESULT c_output::function_384e11(dword index, c_output_channel **out)
{
	c_irql_lock lock;
	channels[index] = new c_output_channel(index, this);
	HRESULT result = HRESULT_FROM_POINTER(channels[index]);
	if (SUCCEEDED(result) && out)
		*out = channels[index];
	return result;
}

void c_output_channel::function_384e79(dword address, dword size)
{
	c_irql_lock lock;
	if (flags & 2)
	{
		flags &= ~2;
		count--;
	}
	byte i = (first + count) & 0x1f;
	blocks[i].address = address;
	blocks[i].count = size >> 1;
	blocks[i].reserved = 0;
	blocks[i].field_4_30 = 1;
	blocks[i].field_4_31 = 1;
	function_384d14(first, count + 1, 0, 1);
}

void c_output_channel::function_384f0a()
{
	c_irql_lock lock;
	CHANNEL_BYTE(0xb) = 2;
	while (CHANNEL_BYTE(0xb) & 2) {}
	CHANNEL(0) = blocks_physical;
	if (index == 1)
		CODEC(0x17c) = control;
	function_384d14(first, count, 1, 1);
}

void c_output_channel::function_384f7c(long reset)
{
	c_irql_lock lock;
	function_384ce5();
	function_384f0a();
	function_384d14(0, 0, 1, 1);
	flags &= ~2;
	if (reset)
	{
		position = 0;
		field_2c = 0;
	}
}
