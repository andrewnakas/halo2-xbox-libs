// Network library: more public entry points, the settings on the disk, packet lists and packet layout, timers,
// digests, the heap of the stack, its random numbers, start and stop of these parts, keys of a session.
// @flags /O1 /Oi
#include "xnet.h"

// one less; returns the new value
inline long decrement(long *number)
{
	__asm
	{
		mov eax, 0xffffffff
		mov ecx, number
		xadd [ecx], eax
		dec eax
	}
}

long __stdcall function_3cf91e(long a)
{
	return data_48481c->function_3d3c01(a);
}

long __stdcall function_3cf929(long a)
{
	return data_48481c->function_3d197f(a);
}

long __stdcall function_3cf934(long a, long b, long c)
{
	return data_48481c->function_3d19ad(a, b, c);
}

long __stdcall function_3cf93f(long a, long b, long c)
{
	return data_48481c->function_3d1a9b(a, b, c);
}

long __stdcall function_3cf94a(long a, long b)
{
	return data_48481c->function_3d1b75(a, b);
}

long __stdcall function_3cf955(long a, long b)
{
	return data_48481c->function_3d1bf3(a, b);
}

long __stdcall function_3cf960(long a, long b, long c, long d, long e, long f)
{
	return data_48481c->function_3d2fea(a, b, c, d, e, f);
}

long __stdcall function_3cf96f(long a, long b)
{
	return data_48481c->function_3d1c46(a, b);
}

long __stdcall function_3cf97a()
{
	return data_48481c->function_3d1ccc();
}

long __stdcall function_3cf985()
{
	return data_48481c->function_3d30ee();
}

long __stdcall function_3cf990(long a, long b, long c)
{
	return data_48481c->function_3d1cef(a, b, c);
}

void __stdcall function_3cf99b(long a)
{
	data_48481c->function_3d0d22(a);
}

long __stdcall function_3cf9a6()
{
	return 0x518;
}

// the sum of all dwords, with the carries added
// @asm 0x3cf9ac
dword __stdcall function_3cf9ac(const void *data, dword byte_count)
{
	__asm
	{
		mov ecx, data
		mov edx, byte_count
		xor eax, eax
		xor ebx, ebx
		shr edx, 2
		test edx, edx
		je done
next:
		add eax, [ecx]
		adc ebx, 0
		add ecx, 4
		dec edx
		jne next
done:
		add eax, ebx
		adc eax, 0
	}
}

struct s_sector                   // one sector of the settings area
{
	dword magic;
	dword version;                // 0x4
	dword count;                  // 0x8
	byte data[0x1ec];             // 0xc
	dword checksum;               // 0x1f8
	dword end_magic;              // 0x1fc
};

enum { k_sector_magic = 0x79132568, k_sector_end = 0xaa550000 };

long __stdcall function_3cf9d6(HANDLE disk, dword index, void *data, dword)
{
	if (disk == (HANDLE)-1)
		return 0;
	if (index >= 24)
		return 0;
	s_sector sector;
	IO_STATUS_BLOCK status;
	LARGE_INTEGER offset;
	offset.QuadPart = (index + 8) * sizeof(sector);
	if (FAILED(NtReadFile(disk, 0, 0, 0, &status, &sector, sizeof(sector), &offset)))
		return 0;
	dword checksum = sector.checksum;
	sector.checksum = 0;
	sector.checksum = ~function_3cf9ac(&sector, sizeof(sector));
	if (sector.magic != k_sector_magic || sector.end_magic != k_sector_end || sector.version < 1 || sector.count < 1 || sector.checksum != checksum)
		return 0;
	memcpy(data, sector.data, sizeof(sector.data));
	return 1;
}

long __stdcall function_3cfa8d(HANDLE disk, dword index, const void *data, dword)
{
	if (disk == (HANDLE)-1)
		return 0;
	if (index >= 24)
		return 0;
	s_sector sector;
	IO_STATUS_BLOCK status;
	LARGE_INTEGER offset;
	offset.QuadPart = (index + 8) * sizeof(sector);
	sector.magic = k_sector_magic;
	sector.version = 1;
	sector.count = 1;
	sector.end_magic = k_sector_end;
	memcpy(sector.data, data, sizeof(sector.data));
	sector.checksum = 0;
	sector.checksum = ~function_3cf9ac(&sector, sizeof(sector));
	if (FAILED(NtWriteFile(disk, 0, 0, 0, &status, &sector, sizeof(sector), &offset)))
		return 0;
	return 1;
}

enum { k_settings_magic = 0x58425632, k_settings_end = 0x58424350 };

long __stdcall function_3cfb30(s_settings *settings)
{
	HANDLE disk = data_48481c != 0 ? data_48481c->disk : function_3cf8ae();
	s_settings copy = *settings;
	copy.magic = k_settings_magic;
	copy.end_magic = k_settings_end;
	function_3d0003(&XboxHDKey, 16, &copy.magic, 0x1b0, &copy.magic, 4, copy.digest, sizeof(copy.digest));
	long result = function_3cfa8d(disk, 0, &copy, sizeof(copy));
	if (data_48481c == 0)
		function_3cf8fc(disk);
	return result;
}

long __stdcall function_3cfbc6(long a, long b, long c)
{
	return data_48481c->function_3d3b16(a, b, c);
}

long __stdcall function_3cfbd1(long a, long b)
{
	return data_48481c->function_3d3d5c(a, b);
}

long __stdcall function_3cfbdc(s_settings *settings)
{
	HANDLE disk = data_48481c != 0 ? data_48481c->disk : function_3cf8ae();
	function_3cf9d6(disk, 0, settings, sizeof(*settings));
	dword magic = k_settings_magic;
	if (!function_3d0043(&XboxHDKey, 16, &settings->magic, 0x1b0, &magic, 4, settings->digest, sizeof(settings->digest)))
	{
		memset(&settings->magic, 0, 0x1b0);
		settings->field_14 = 0;
		settings->magic = k_settings_magic;
		settings->end_magic = k_settings_end;
		function_3cfb30(settings);
	}
	if (data_48481c == 0)
		function_3cf8fc(disk);
	return 1;
}

long __stdcall function_3cfc76(long always, long clear)
{
	if (data_48481c != 0 && (always || data_48481c->function_3d9873(0)))
	{
		s_settings settings;
		function_3cfbdc(&settings);
		data_48481c->function_3d9873(&settings);
		if (clear)
		{
			memset(settings.field_194, 0, sizeof(settings.field_194));
			settings.field_19a = 0;
		}
		function_3cfb30(&settings);
	}
	return 1;
}

long __stdcall function_3cfce0(long a)
{
	if (data_48481c != 0)
	{
		s_settings settings;
		if (function_3cfbdc(&settings) && data_48481c->function_3d99be(&settings, a))
			function_3cfb30(&settings);
	}
	return 1;
}

void __stdcall function_3cfd2e()
{
	if (data_48481c->online_state == 0)
	{
		s_settings settings;
		if (function_3cfbdc(&settings))
			function_3cd0aa(&settings, 0);
	}
}

dword __stdcall function_3cfd65(void *address, long b)
{
	dword changed = 0;
	dword result = data_48481c->function_3d2d0f(address, &changed, b);
	if (changed)
		function_3cfc76(1, 0);
	return result;
}

void s_packet::function_3cfd9b(dword *out_size, dword *out_padding, dword *out_common, dword *out_extra, dword *out_rest, byte *out_code, byte *out_units)
{
	dword length = (flags >> 5) & 0x7f8;
	dword padding = (flags >> 4) & 7;
	dword extra, rest, common;
	rest = extra = common = 0;
	byte type = (byte)(flags & 7);
	byte code = (byte)(padding << 5);
	if (type > 4)
	{
		extra = (flags >> 16) & 3;
		code += (byte)extra;
		extra <<= 1;
		if (type == 6)
			code += 4;
		else if (type == 5)
		{
			code++;
			extra += 12;
		}
		common = padding < extra ? padding : extra;
		if (type == 7)
		{
			rest = size - extra - length + common - 0x2c;
			if (flags & 0x80)
				code += 7;
			else if (length > 0)
				code += 13;
			else
				code += 10;
		}
	}
	*out_size = length;
	*out_padding = padding;
	*out_common = common;
	*out_extra = extra;
	*out_rest = rest;
	if (out_code != 0)
		*out_code = code;
	if (out_units != 0 && (flags & 0x80))
		*out_units = (byte)(length >> 3);
}

void s_packet_list::function_3cfe7d(s_packet *packet)
{
	s_packet *old_head = head;
	packet->next = old_head;
	if (old_head == 0)
		tail = packet;
	head = packet;
}

void s_packet_list::function_3cfe92(s_packet *packet)
{
	if (tail != 0)
		tail->next = packet;
	else
		head = packet;
	tail = packet;
	packet->next = 0;
}

s_packet *s_packet_list::function_3cfeae()
{
	s_packet *packet = head;
	head = packet->next;
	if (head == 0)
		tail = 0;
	else
		packet->next = 0;
	return packet;
}

void s_packet_list::function_3cfec2(s_packet *packet)
{
	s_packet **link = &head;
	s_packet *previous = 0;
	for (s_packet *p = head; p != 0; p = *link)
	{
		if (p == packet)
		{
			*link = p->next;
			if (head == 0)
				tail = 0;
			else if (tail == p)
				tail = previous;
			break;
		}
		link = &p->next;
		previous = p;
	}
}

void c_stack::function_3cfefc(s_timer *timer, dword time)
{
	if (timer->next != 0)
	{
		LINK_REMOVE((LIST_ENTRY *)timer);
		timer->next = 0;
	}
	timer->time = time;
	if (time < 0xffffffff)
	{
		s_timer *first = (s_timer *)timers.Flink;
		if (first != (s_timer *)&timers && time > first->time)
		{
			s_timer *before = (s_timer *)timers.Blink;
			while (time < before->time)
				before = before->previous;
			{
				timer->next = before->next;
				timer->previous = before;
				before->next->previous = timer;
				before->next = timer;
			}
		}
		else
			LINK_INSERT_FIRST(&timers, (LIST_ENTRY *)timer);
	}
}

dword c_stack::function_3cff61(s_timer *timer, dword delay)
{
	dword due = time + delay;
	if (due < timer->time)
		function_3cfefc(timer, due);
	return due;
}

void __stdcall function_3cff82(const void *a, dword a_size, const void *b, dword b_size, const void *c, dword c_size, void *out, dword out_size)
{
	byte digest[20];
	byte context[116];
	XcSHAInit_2d6f90(context);
	if (a_size > 0)
		XcSHAUpdate_2d6f8a(context, a, a_size);
	if (b_size > 0)
		XcSHAUpdate_2d6f8a(context, b, b_size);
	if (c_size > 0)
		XcSHAUpdate_2d6f8a(context, c, c_size);
	XcSHAFinal_2d6f84(context, digest);
	memcpy(out, digest, out_size);
}

void __stdcall function_3d0003(const void *key, dword key_size, const void *a, dword a_size, const void *b, dword b_size, void *out, dword out_size)
{
	byte digest[20];
	XcHMAC_2d6f96(key, key_size, a, a_size, b, b_size, digest);
	memcpy(out, digest, out_size);
}

long __stdcall function_3d0043(const void *key, dword key_size, const void *a, dword a_size, const void *b, dword b_size, const void *expected, dword expected_size)
{
	byte digest[20];
	XcHMAC_2d6f96(key, key_size, a, a_size, b, b_size, digest);
	return memcmp(expected, digest, expected_size) == 0;
}

struct s_attribute { word type; word size; };   // size with this header

long __stdcall function_3d007c(const s_attribute *attribute, dword size)
{
	while (size > 0)
	{
		if (size < 4 || attribute->size < 4 || size < attribute->size)
			return 0;
		size -= attribute->size;
		attribute = (const s_attribute *)((const byte *)attribute + attribute->size);
	}
	return 1;
}

const s_attribute *__stdcall function_3d00b4(const s_attribute *attribute, dword size, word type)
{
	while (size > 0)
	{
		if (attribute->type == type)
			return attribute;
		size -= attribute->size;
		attribute = (const s_attribute *)((const byte *)attribute + attribute->size);
	}
	return 0;
}

extern const dword data_3e0130[24];   // the prime of the key exchange, low dword first
extern const byte data_3e0190[96];    // zeros

// 1 for a public number that must not be used: 0, 1, the prime minus one and all above
long __stdcall function_3d00de(const byte *number)
{
	if (number[0] <= 1 && memcmp(number + 1, data_3e0190 + 1, 95) == 0)
		return 1;
	const dword *prime = &data_3e0130[23];
	const dword *part = (const dword *)number + 23;
	for (; prime > data_3e0130; prime--, part--)
		if (*prime != *part)
			return *prime < *part;
	return *part >= *prime - 1;
}

// the list for free blocks of a size
__forceinline dword block_list(word units)
{
	if (units <= 5)
		return units - 1;
	return 5;
}

void *c_stack::function_3d0130(dword size, dword tag)
{
	void *result;
	s_heap_block *block;
	s_irql irql;
	dword asked = size;
	size = (size + 8 + 31) / 32;   // in units from here on
	irql.raise();
	if (size <= 5)
	{
		for (dword i = size - 1; i <= 5; i++)
			if (free_blocks[i].Flink != &free_blocks[i])
			{
				block = BLOCK_OF_LINK(free_blocks[i].Flink);
				goto found;
			}
	}
	else
	{
		for (LIST_ENTRY *entry = free_blocks[5].Flink; entry != &free_blocks[5]; entry = entry->Flink)
		{
			block = BLOCK_OF_LINK(entry);
			if ((word)size <= block->size)
				goto found;
		}
	}
	result = 0;
	goto done;
found:
	LINK_REMOVE(&block->link);
	if (block->size > size)
	{
		s_heap_block *rest = block + (word)size;
		dword left = block->size - size;
		block->size = (word)size;
		rest->size = (word)left;
		rest->previous_size = (word)size;
		rest->tag = block->tag;
		rest->used = 0;
		LINK_INSERT_FIRST(&free_blocks[block_list((word)left)], &rest->link);
		rest[rest->size].previous_size = (word)left;
	}
	block->used = 1;
	block->tag = (word)(tag >> 16);
	block->unused = (byte)(size * 32 - asked);
	result = &block->link;
done:
	irql.lower();
	return result;
}

void *c_stack::function_3d0233(dword size, dword tag)
{
	void *result = function_3d0130(size, tag);
	if (result != 0)
		memset(result, 0, size);
	return result;
}

void c_stack::function_3d0265(void *data)
{
	if (data == 0)
		return;
	s_heap_block *block = BLOCK_OF_LINK(data);
	s_irql irql;
	irql.raise();
	word units = block->size;
	s_heap_block *previous = block - block->previous_size;
	block->used = 0;
	if (!previous->used)
	{
		LINK_REMOVE(&previous->link);
		previous->size += units;
		block = previous;
	}
	s_heap_block *next = block + block->size;
	if (!next->used)
	{
		LINK_REMOVE(&next->link);
		block->size += next->size;
	}
	if (block->size != units)
		block[block->size].previous_size = block->size;
	LINK_INSERT_FIRST(&free_blocks[block_list(block->size)], &block->link);
	irql.lower();
}

struct s_random_start             // the part of the start structure used here
{
	const byte *parameters;
	void *field_4;
	byte counter[8];              // 0x8
	byte random[20];              // 0x10
};

void c_stack::function_3d031b(void *start_data)
{
	s_random_start *start = (s_random_start *)start_data;
	byte noise[512];
	byte digest[20];
	dword size = function_3dd082(noise, sizeof(noise));
	function_3cff82(start->random, sizeof(start->random), start->counter, sizeof(start->counter), noise, size, digest, sizeof(digest));
	XcRC4Key_36d1ee(random_state, sizeof(digest), digest);
	XcRC4Crypt_36d1e8(random_state, 256, noise);
	XcRC4Crypt_36d1e8(random_state, sizeof(start->random), start->random);
}

void c_stack::function_3d038e(void *data, dword size)
{
	s_irql irql;
	irql.raise();
	XcRC4Crypt_36d1e8(random_state, size, data);
	irql.lower();
}

dword c_stack::function_3d03bb()
{
	dword result;
	function_3d038e(&result, sizeof(result));
	return result;
}

void c_stack::function_3d03cf(s_packet *packet)
{
	if (packet->flags & 0x40000)
		function_3d0265(packet);
	else
		ExFreePool(packet);
}

byte *s_packet::function_3d03ea()
{
	return data - (((flags >> 19) & 1) << 3) - 14;
}

byte *s_packet::function_3d03fe()
{
	return data + ((flags >> 18) & 0x3c) + 20;
}

void s_packet::function_3d040e(word source, word destination)
{
	byte *ports = data + ((flags >> 18) & 0x3c) + 20;
	if ((flags & 7) >= 4)
	{
		dword count = (flags >> 16) & 3;
		if (count == 0)
			return;
		dword length = (flags >> 5) & 0x7f8;
		dword padding = (flags >> 4) & 7;
		dword extra = count * 2 + (has_stream() ? 12 : 0);
		ports += length - (padding < extra ? padding : extra) + 12;
		if (count == 1)
		{
			source = _byteswap_ushort(source);
			destination = _byteswap_ushort(destination);
			ports[0] = (byte)source + 24;
			ports[1] = (byte)destination + 24;
			return;
		}
	}
	((word *)ports)[0] = source;
	((word *)ports)[1] = destination;
}

long __stdcall function_3d04b9(word a, word b)
{
	if (a == _byteswap_ushort(1000) && b == _byteswap_ushort(1000))
		return 0;
	if ((word)((_byteswap_ushort(a) - 1000) | (_byteswap_ushort(b) - 1000)) < 256)
		return 1;
	return 2;
}

byte *s_packet::function_3d0501()
{
	byte *result = data + ((flags >> 18) & 0x3c) + 20;
	if ((flags & 7) >= 4)
		return result + 12;
	if (has_datagram())
		return result + 8;
	if (has_stream())
		return result + 20;
	return result;
}

byte *s_packet::function_3d0542()
{
	dword length = (flags >> 5) & 0x7f8;
	dword padding = (flags >> 4) & 7;
	dword extra = ((flags >> 16) & 3) * 2;
	return data + ((flags >> 18) & 0x3c) - (padding < extra ? padding : extra) + extra + length + 32;
}

void s_packet_list::function_3d057e(s_packet_list *other)
{
	if (tail == 0)
		tail = other->tail;
	other->tail->next = head;
	head = other->head;
	other->head = 0;
	other->tail = 0;
}

void s_packet_list::function_3d05a7(c_stack *stack)
{
	while (head != 0)
	{
		s_packet *packet = function_3cfeae();
		(stack->*packet->release)(packet);
	}
}

void s_packet_list::function_3d05c4(c_stack *stack)
{
	while (head != 0)
		stack->function_3d03cf(function_3cfeae());
}

void s_ip_address::function_3d05e3(dword *mask)
{
	if (class_a())
		*mask = 0xff;
	else if (class_b())
		*mask = 0xffff;
	else if (class_c())
		*mask = 0xffffff;
	else if (multicast())
		*mask = 0xf0;
	else if (value == 0xffffffff)
		*mask = 0;
	else
		*mask = 0;
}

void c_stack::function_3d0645()
{
	last_tick_count = KeTickCount;
	dword now = ++time;
	s_timer *timer;
	while ((timer = (s_timer *)timers.Flink) != (s_timer *)&timers)
	{
		if (now < timer->time)
			break;
		LINK_REMOVE((LIST_ENTRY *)timer);
		timer->next = 0;
		timer->time = 0xffffffff;
		(this->*timer->callback)(timer);
	}
	function_3d63cd();
	function_3d2c05();
	function_3dbb61();
}

void c_stack::function_3d06a3()
{
	LARGE_INTEGER due;
	due.QuadPart = -2000000;
	KeSetTimerEx(&timer, due, 200, &timer_dpc);
}

void c_stack::function_3d06c9()
{
	if (!(flags & 0x100))
	{
		if (flags & 0x40)
		{
			KeCancelTimer(&timer);
			KeRemoveQueueDpc(&timer_dpc);
		}
		function_3dd052(0x100);
	}
}

void c_stack::function_3d0701()
{
	function_3d06c9();
	if (flags & 0x80)
	{
		if (heap != 0)
			ExFreePool(heap);
		heap = 0;
		heap_end = 0;
	}
	function_3dd052(0x200);
}

s_packet *c_stack::function_3d0732(dword tag, dword flags, dword size, dword extra, dword header, packet_callback release)
{
	dword type = flags & 7;
	dword total = header;
	if (total == 0)
		total = 20;
	total += 24;
	dword offset = total;
	if (type >= 1)
	{
		total += 20;
		if (type >= 4)
		{
			dword padding = ((size + 7) & ~7) - size;
			total += 24;
			flags |= padding << 4;
			size += padding;
			if (type > 4)
			{
				dword more = ((flags >> 16) & 3) * 2;
				if (type == 5)
					more += 12;
				if (more > padding)
					total += more - padding;
				if (type == 7 && extra > 0)
				{
					total += extra;
					if (size > 0)
					{
						flags |= 0x80;
						total++;
					}
				}
			}
			flags |= (size & ~7) << 5;
		}
		else if (type == 3)
			total += 8;
		else if (type == 2)
			total += 20;
	}
	total += size;
	s_packet *packet = (s_packet *)((flags & 0x40000) ? function_3d0130(total, tag) : ExAllocatePoolWithTag(total, tag));
	if (packet != 0)
	{
		if (release == 0)
			release = &c_stack::function_3d03cf;
		packet->data = (byte *)packet + offset;
		packet->size = (word)(total - offset);
		packet->field_6 = 0;
		packet->flags = flags | 8;
		packet->next = 0;
		packet->release = release;
	}
	return packet;
}

byte *s_packet::function_3d0821()
{
	if ((flags & 7) >= 4)
		return data + size - 24;
	return data + ((flags >> 18) & 0x3c) + 24;
}

long s_ip_address::function_3d0846()
{
	if (value == 0 || (value & 0xff) == 0 || value == 0xffffffff || (value & 0xf0) == 0xe0 || (value & 0xff) == 0x7f)
		return 0;
	return 1;
}

void __stdcall function_3d086f(KDPC *, void *stack, void *, void *)
{
	((c_stack *)stack)->function_3d0645();
}

extern const s_parameters data_3e01f0;   // default settings
extern const byte data_3e0240[0x4c];     // the lowest ones
extern const byte data_3e0290[0x4c];     // the highest ones

long c_stack::function_3d087b(void *start_data)
{
	s_random_start *start = (s_random_start *)start_data;
	function_3dd052(0x20);
	parameters = data_3e01f0;
	if (start->parameters != 0 && (start->parameters[0] == 12 || start->parameters[0] == 0x4c))
	{
		// 0 stands for the default, everything else is kept within its limits
		const byte *highest = data_3e0290;
		const byte *lowest = data_3e0240;
		const byte *standard = (const byte *)&data_3e01f0;
		const byte *in = start->parameters;
		byte *out = (byte *)&parameters;
		for (long i = start->parameters[0] - 1; i >= 0; i--)
		{
			if (*in == 0)
				*out = *standard;
			else if (*in < *lowest)
				*out = *lowest;
			else if (*in > *highest)
				*out = *highest;
			else
				*out = *in;
			in++;
			lowest++;
			out++;
			standard++;
			highest++;
		}
	}
	function_3d031b(start);
	LINK_INITIALIZE(&timers);
	KeInitializeDpc(&timer_dpc, function_3d086f, this);
	KeInitializeTimerEx(&timer, NotificationTimer);
	time = 0x69780;
	last_tick_count = KeTickCount;
	function_3dd052(0x40);

	dword size = parameters.heap_pages << 12;
	s_heap_block *block = (s_heap_block *)ExAllocatePoolWithTag(size, 'eTEN');
	if (block == 0)
		return NET_ERROR(k_error_no_buffers);
	heap = (byte *)block;
	heap_end = (byte *)block + size;
	function_3dd052(0x80);
	for (long i = 0; i < 6; i++)
		LINK_INITIALIZE(&free_blocks[i]);

	// a used block at both ends, one free block between them
	block->previous_size = 0;
	block->used = 1;
	block->tag = 0x6654;
	block->unused = 32;
	block->size = 1;
	block++;
	block->tag = 0;
	word units = (word)(size / 32 - 2);
	block->used = 0;
	block->previous_size = 1;
	block->size = units;
	LINK_INSERT_FIRST(&free_blocks[block_list(units)], &block->link);
	block = block + block->size;
	block->used = 1;
	block->tag = 0x6754;
	block->unused = 32;
	block->previous_size = units;
	block->size = 1;
	return 0;
}

void c_stack::function_3d0a14()
{
	if (field_d1c != 0)
		LocalFree(field_d1c);
}

void c_stack::function_3d0a25(s_packet *packet)
{
	reassemblies.function_3cfec2(packet);
	reassembly_count--;
	function_3cfefc(packet->timer(), 0xffffffff);
	function_3d03cf(packet);
}

void c_stack::function_3d0a59(s_timer *timer)
{
	function_3d0a25(PACKET_OF_LINK(timer));
}

struct s_counted { byte unknown_00[8]; long references; };

void c_stack::function_3d0a69(void *data)
{
	s_counted *counted = (s_counted *)data;
	if (decrement(&counted->references) == 0)
		function_3d0265(counted);
}

long c_stack::function_3d0a95(void *id, void *key)
{
	function_3d038e(id, 8);
	function_3d038e(key, 16);
	*(byte *)id &= 0xf;
	return 0;
}

byte *c_stack::function_3d0abc(const void *id)
{
	byte *entry = security_keys;
	dword count = security_key_count;
	while (count > 0)
	{
		count--;
		if (memcmp(entry, id, 8) == 0)
			return entry;
		entry += 0xf4;
	}
	return 0;
}

struct s_key_id { byte bytes[8]; };

void c_stack::function_3d0aef(const void *id, const void *session_key, void *hash_key, dword hash_size, void *cipher_key, dword cipher_size)
{
	s_key_id changed = *(const s_key_id *)id;
	const void *master = key;
	if (*(const byte *)id & 0xe0)
		master = session_key;
	byte digest[40];
	XcHMAC_2d6f96(master, 16, &changed, sizeof(changed), session_key, 16, digest);
	changed.bytes[0]++;
	XcHMAC_2d6f96(master, 16, &changed, sizeof(changed), session_key, 16, digest + 20);
	memcpy(hash_key, digest, hash_size);
	memcpy(cipher_key, digest + hash_size, cipher_size);
	XcDESKeyParity_36d200(cipher_key, cipher_size);
}

void __stdcall function_3d0b83(dword encrypt, const void *key, dword key_size, const void *vector, void *data, dword size)
{
	dword table[96];
	dword cipher = key_size != 8;
	XcKeyTable_36d1fa(cipher, table, key);
	s_key_id feedback = *(const s_key_id *)vector;
	XcBlockCryptCBC_36d1f4(cipher, size, data, data, table, encrypt, &feedback);
}

#pragma pack(push, 1)
struct s_direction { byte hash_key[16]; byte cipher_key[24]; s_key_id vector; };
struct s_association
{
	byte unknown_00[0x44];
	byte nonce[16];               // 0x44
	s_direction first;            // 0x54
	word unknown_84;
	s_direction second;           // 0x86
};
#pragma pack(pop)

void __stdcall function_3d0bd8(s_association *association, const void *key, dword key_size, byte *seed, dword seed_size, long initiator)
{
	byte vectors[20];
	byte *out = initiator ? association->second.hash_key : association->first.hash_key;
	byte seed_start = *seed;
	for (long i = 0; i < 5; i++)
	{
		XcHMAC_2d6f96(key, key_size, seed, seed_size, association->nonce, sizeof(association->nonce), out);
		out += 20;
		++*seed;
		if (i == 3)
			out = vectors;
		else if (i & 1)
			out = initiator ? association->first.hash_key : association->second.hash_key;
	}
	*seed = seed_start;
	XcDESKeyParity_36d200(association->second.cipher_key, sizeof(association->second.cipher_key));
	XcDESKeyParity_36d200(association->first.cipher_key, sizeof(association->first.cipher_key));
	association->second.vector = *(s_key_id *)(initiator ? vectors : vectors + 8);
	association->first.vector = *(s_key_id *)(initiator ? vectors + 8 : vectors);
}

// calls code that lies at `this`, 256 bytes after its data
// @asm 0x3d0c9f
__declspec(naked) void function_3d0c9f()
{
	__asm
	{
		push ebp
		pushfd
		push esi
		push edi
		push ebx
		mov ebp, ecx
		lea edi, [ebp - 0x100]
		call ebp
		pop ebx
		pop edi
		pop esi
		popfd
		pop ebp
		xor eax, eax
		xor ecx, ecx
		xor edx, edx
		ret
	}
}
