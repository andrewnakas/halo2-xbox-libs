// Network library: a ring that keeps the last packets, the output queue, hardware addresses of the neighbours (questions,
// answers, timer), what comes in by type, start of the output, counters of the machine, noise for the random numbers,
// first helpers of the streams (window, options, lists of data, times, packets).
// @flags /O1 /Oi
#include "xnet.h"

extern "C" long __stdcall GetDiskFreeSpaceExA(const char *path, void *available, void *total, void *free);

#pragma pack(push, 1)
struct s_arp_message
{
	word hardware;
	word protocol;                // 0x2
	byte hardware_size;           // 0x4
	byte protocol_size;           // 0x5
	word operation;               // 0x6
	s_mac sender_mac;             // 0x8
	dword sender;                 // 0xe
	s_mac target_mac;             // 0x12
	dword target;                 // 0x18
};
#pragma pack(pop)

struct s_capture_entry { dword size; dword time; };

#define LOWORD(x) ((word)(x))
#define HIWORD(x) ((word)((dword)(x) >> 16))
#define LOBYTE(x) ((byte)(x))
#define HIBYTE(x) ((byte)((word)(x) >> 8))

enum
{
	k_arp_question = 0x100,           // in network order
	k_arp_answer = 0x200,
	k_neighbour_known = 1,
	k_neighbour_silent = 2,
	k_neighbour_asked = 3,
	k_answer_now = 0x20000,           // added to s_socket::unanswered
};

__forceinline dword raw_size(const s_packet *packet)
{
	return packet->size + ((packet->flags >> 19) & 1) * 8 + 14;
}

__forceinline void reset_timer(s_timer *timer, timer_callback callback)
{
	timer->next = 0;
	timer->time = 0xffffffff;
	timer->callback = callback;
}

long c_stack::function_3dc606()
{
	reset_timer(&state_timer, &c_stack::function_3dbbe6);
	transaction = function_3d03bb();
	return 0;
}

byte *c_stack::function_3dc62c(byte *at, dword size, void *data, long out)
{
	s_capture *ring = capture;
	byte *start = (byte *)(ring + 1);
	byte *end = (byte *)ring + ring->size;
	while (size > 0)
	{
		dword part = size < (dword)(end - at) ? size : end - at;
		if (data != 0)
		{
			if (out)
				memcpy(data, at, part);
			else
				memcpy(at, data, part);
			data = (byte *)data + part;
		}
		at += part;
		size -= part;
		if (at == end)
			at = start;
	}
	return at;
}

void c_stack::function_3dc6a1(long quiet)
{
	s_stack_entry *entry = field_2a0;
	for (long i = 0; i < 64; i++, entry++)
	{
		if (entry->waiting.head != 0)
		{
			if (quiet)
				entry->waiting.function_3d05c4(this);
			else
				entry->waiting.function_3d05a7(this);
		}
	}
	asked_address = 0;
	asked_flag = 0;
	last_neighbour = field_2a0;
	memset(field_2a0, 0, sizeof(field_2a0));
	function_3cfefc(&neighbour_timer, 0xffffffff);
}

void c_stack::function_3dc710()
{
	if ((flags & 0x8000) && !(flags & 0x40000))
	{
		function_3dd052(0x40000);
		KeRemoveQueueDpc(&output_dpc);
	}
	function_3d6513();
}

void c_stack::function_3dc73f()
{
	if (!(flags & 0x40000))
		KeInsertQueueDpc(&output_dpc, 0, 0);
}

void c_stack::function_3dc757(s_packet *packet, long)
{
	if (capture == 0)
		return;
	s_capture ring = *capture;
	byte *data = packet->function_3d03ea();
	dword size = raw_size(packet);
	dword capacity = ring.size - sizeof(ring);
	s_capture_entry entry;
	entry.size = size + sizeof(entry);
	dword ticks = time - 0x69780;
	entry.time = ticks * 200;
	entry.time -= last_tick_count;
	entry.time += KeTickCount;
	while (ring.free < entry.size)
	{
		if (ring.free >= capacity)
			break;
		dword length;
		function_3dc62c(ring.first, 4, &length, 1);
		ring.free += length;
		ring.first = function_3dc62c(ring.first, length, 0, 1);
	}
	if (ring.free >= entry.size)
	{
		ring.free -= entry.size;
		byte *at = function_3dc62c(ring.end, sizeof(entry), &entry, 0);
		ring.end = function_3dc62c(at, size, data, 0);
		*capture = ring;
	}
}

void c_stack::function_3dc841()
{
	function_3dc710();
	if (flags & 0x8000)
	{
		if (output.head != 0)
			output.function_3d05c4(this);
		function_3dc6a1(1);
	}
	function_3dd052(0x80000);
	function_3d657d();
}

void c_stack::function_3dc87d(s_packet *packet, s_ip_address gateway)
{
	if (!(packet->flags & 0x4080000))
		((s_ip_address *)packet->data)[-1] = gateway;
	if (packet->flags & 0x8000000)
		output.function_3cfe7d(packet);
	else
		output.function_3cfe92(packet);
	function_3dc73f();
}

void c_stack::function_3dc8b9(word operation, s_ip_address source, dword target, const s_mac *to)
{
	s_packet *packet = function_3d0732('iTEN', 0xc040000, sizeof(s_arp_message), 0, 0, 0);
	if (packet == 0)
		return;
	s_ethernet_header *ethernet = (s_ethernet_header *)packet->function_3d03ea();
	s_arp_message *message = (s_arp_message *)packet->data;
	if (to != 0)
	{
		ethernet->destination = *to;
		message->target_mac = *to;
	}
	else
	{
		*(dword *)&ethernet->destination.bytes[0] = 0xffffffff;
		*(word *)&ethernet->destination.bytes[4] = 0xffff;
		*(dword *)&message->target_mac.bytes[0] = 0;
		*(word *)&message->target_mac.bytes[4] = 0;
	}
	ethernet->source = mac;
	ethernet->type = 0x608;
	message->hardware = 0x100;
	message->protocol = 8;
	message->hardware_size = 6;
	message->protocol_size = 4;
	message->operation = operation;
	message->sender_mac = mac;
	message->sender = source.value;
	message->target = target;
	function_3dc87d(packet, 0);
}

s_stack_entry *c_stack::function_3dc970(s_ip_address address, long create)
{
	if (last_neighbour->address == address.value)
		return last_neighbour;
	s_stack_entry *entry = &field_2a0[address.value % 59];
	if (entry->address != address.value)
	{
		s_stack_entry *first = entry;
		s_stack_entry *end = first + 5;
		for (entry = first + 1; entry < end; entry++)
			if (entry->address == address.value)
				goto found;
		if (!create)
			return 0;
		entry = first;
		if (first->state != 0)
		{
			for (entry = first + 1; entry < end; entry++)
				if (entry->state == 0)
					break;
			if (entry == end)
			{
				for (entry = first + 1; entry < end; entry++)
					if (entry->state < k_neighbour_asked)
						break;
				if (entry == end)
					return 0;
			}
		}
		entry->address = address.value;
		if (create == 2)
		{
			entry->state = parameters.ask_tries + k_neighbour_asked;
			entry->time = function_3cff61(&neighbour_timer, parameters.ask_seconds * 5);
			function_3dc8b9(k_arp_question, this->address, address.value, 0);
		}
		else
			entry->state = k_neighbour_asked;
	}
found:
	last_neighbour = entry;
	return entry;
}

void c_stack::function_3dca58(s_timer *timer)
{
	dword next = 0xffffffff;
	dword now = time;
	s_stack_entry *entry = field_2a0;
	for (long i = 0; i < 64; i++, entry++)
	{
		if (entry->state == 0)
			continue;
		if (now >= entry->time)
		{
			if (entry->state > k_neighbour_asked)
			{
				entry->time = now + parameters.ask_seconds * 5;
				entry->state--;
				function_3dc8b9(k_arp_question, address, entry->address, 0);
			}
			else if (entry->state == k_neighbour_asked)
			{
				entry->waiting.function_3d05a7(this);
				entry->time = now + parameters.silent_minutes * 300;
				entry->state = k_neighbour_silent;
			}
			else
			{
				entry->time = 0xffffffff;
				entry->state = 0;
				entry->address = 0;
			}
		}
		if (next > entry->time)
			next = entry->time;
	}
	function_3cfefc(timer, next);
}

void c_stack::function_3dcb0b(s_packet *packet)
{
	packet->function_3d03ea();
	s_arp_message *message = (s_arp_message *)packet->data;
	if (packet->size < sizeof(*message))
		return;
	if (message->hardware != 0x100 && message->hardware != 0x600)
		return;
	if (message->protocol != 8 || message->hardware_size != 6 || message->protocol_size != 4)
		return;
	if (message->operation != k_arp_question && message->operation != k_arp_answer)
		return;
	s_ip_address *sender = (s_ip_address *)&message->sender;
	if (sender->value != 0 && !sender->function_3d0846())
		return;
	s_mac *sender_mac = &message->sender_mac;
	if ((sender_mac->bytes[0] & 1) || memcmp(sender_mac, &mac, 6) == 0)
		return;
	s_ip_address *target = (s_ip_address *)&message->target;
	if (target->value != 0 && !target->function_3d0846())
		return;
	dword asked = asked_address;
	if (sender->value == asked && asked != 0)
	{
		asked_address = 0;
		function_3da9b5((s_packet *)sender_mac);
		return;
	}
	if (asked_flag != 0 && target->value == asked_address && asked_address != 0)
	{
		asked_address = 0;
		function_3da9b5((s_packet *)&message->target_mac);
		return;
	}
	if (address.value != 0 && mask != 0)
	{
	if (sender->value != 0 && sender->value != address.value && sender->value != target->value)
	{
		s_stack_entry *entry = function_3dc970(*sender, target->value == address.value);
		if (entry != 0)
		{
			entry->state = k_neighbour_known;
			entry->time = function_3cff61(&neighbour_timer, parameters.neighbour_minutes * 300);
			entry->mac = *sender_mac;
			if (entry->waiting.head != 0)
			{
				output.function_3d057e(&entry->waiting);
				function_3dc73f();
			}
		}
	}
	if (message->operation == k_arp_question && target->value == address.value)
		function_3dc8b9(k_arp_answer, address, sender->value, sender_mac);
	}
}

void c_stack::function_3dccd9(s_packet *packet, const s_mac *to)
{
	s_ethernet_header *ethernet = (s_ethernet_header *)packet->function_3d03ea();
	ethernet->destination = *to;
	ethernet->source = mac;
	ethernet->type = 8;
	function_3dc757(packet, 1);
	function_3d62a0(packet);
}

void c_stack::function_3dcd20(s_ip_address source, s_ip_address target, long flag)
{
	if (target.value == 0xffffffff)
		function_3dc8b9(k_arp_answer, address, address.value, 0);
	else
	{
		asked_flag = flag;
		asked_address = target.value;
		if (target.value != 0)
			function_3dc8b9(k_arp_question, source, target.value, 0);
	}
}

struct s_processor_block { byte unknown_00[0x1c]; dword idle_ticks; };

// the block of the processor that runs this
inline s_processor_block *processor_block()
{
	__asm mov eax, fs:[0x20]
}

void c_stack::function_3dcd64(s_packet *packet, dword type)
{
	processor_block()->idle_ticks = 0;
	function_3dc757(packet, 0);
	if (type == 8)
	{
		packet->flags = (packet->flags & ~7) | 1;
		function_3d5991(packet);
	}
	else if (type == 0x6488 || type == 0x133c || type == 0x6388 || type == 0x123c)
	{
		dword size = packet->size;
		if (size >= 6)
		{
			byte *ppp = packet->data;
			dword length = _byteswap_ushort(*(word *)(ppp + 4)) + 6;
			if (ppp[0] == 0x11 && length <= size)
			{
				if (length < size)
					packet->size = (word)length;
				function_3dbf00(packet, (word)type);
			}
		}
	}
	else if (type == 0x608)
		function_3dcb0b(packet);
	else if (other_packets != 0)
		other_packets(packet->function_3d03ea(), raw_size(packet));
}

void c_stack::function_3dce32()
{
	while (output.head != 0)
	{
		if (!function_3d5fdb())
			break;
		s_packet *packet = output.function_3cfeae();
		dword packet_flags;
		s_ip_address hop;
		s_stack_entry *neighbour;
		if (flags & 0x40000)
			goto release;
		packet_flags = packet->flags;
		if (packet_flags & 0x4080000)
		{
			function_3dc757(packet, 1);
			function_3d62a0(packet);
			continue;
		}
		hop = ((s_ip_address *)packet->data)[-1];
		if (hop.value == 0 || ((byte)hop.value == 127 && hop.value != 0x100007f))
			goto release;
		if (hop.value == 0x100007f || hop.value == address.value)
		{
			packet->flags = (packet_flags & 0xfffc0009) | 0x2000001;
			function_3d5991(packet);
			packet->flags = (packet->flags & 0xfdfc0008) | (packet_flags & 0x3fff7);
release:
			(this->*packet->release)(packet);
		}
		else if (hop.value == 0xffffffff)
		{
			s_mac to;
			*(dword *)&to.bytes[0] = 0xffffffff;
			*(word *)&to.bytes[4] = 0xffff;
			function_3dccd9(packet, &to);
		}
		else if (hop.multicast())
		{
			s_mac to;
			to.bytes[3] = HIBYTE(LOWORD(hop.value)) & 0x7f;
			word last = ((word *)&hop)[1];
			to.bytes[4] = LOBYTE(last);
			to.bytes[5] = HIBYTE(last);
			to.bytes[0] = 1;
			to.bytes[1] = 0;
			to.bytes[2] = 0x5e;
			function_3dccd9(packet, &to);
		}
		else
		{
			neighbour = function_3dc970(hop, 2);
			if (neighbour == 0)
				(this->*packet->release)(packet);
			else
			if (neighbour->state == k_neighbour_known)
				function_3dccd9(packet, &neighbour->mac);
			else if (neighbour->state == k_neighbour_silent)
				goto release;
			else
				neighbour->waiting.function_3cfe92(packet);
		}
	}
}

void __stdcall function_3dcf81(KDPC *, void *stack, void *, void *)
{
	((c_stack *)stack)->function_3dce32();
}

long c_stack::function_3dcf8d(void *start)
{
	long result = function_3d6726(start);
	if (FAILED(result))
		return result;
	function_3dd052(0x8000);
	KeInitializeDpc(&output_dpc, function_3dcf81, this);
	last_neighbour = field_2a0;
	reset_timer(&neighbour_timer, &c_stack::function_3dca58);
	return 0;
}

void __stdcall function_3dcfe2(LARGE_INTEGER *counter)
{
	counter->QuadPart = KeQueryPerformanceCounter();
}

dword __stdcall function_3dcff4(const int64 *difference)
{
	int64 frequency = KeQueryPerformanceFrequency();
	return (dword)(*difference * 1000000 / frequency);
}

void s_noise::function_3dd023(const void *from, dword size)
{
	if (left >= size)
	{
		memcpy(data, from, size);
		data += size;
		left -= size;
	}
}

void c_stack::function_3dd052(dword bits)
{
	dword old;
	do
	{
		old = flags;
	}
	while (compare_exchange(&flags, old | bits, old) != old);
}

dword __stdcall function_3dd082(void *buffer, dword size)
{
	LARGE_INTEGER counter;
	counter.QuadPart = 0;
	s_noise noise;
	noise.data = (byte *)buffer;
	noise.left = size;
	dword value = KeTickCount;
	noise.function_3dd023(&value, sizeof(value));
	LARGE_INTEGER system_time;
	KeQuerySystemTime(&system_time);
	noise.function_3dd023(&system_time, sizeof(system_time));
	function_3dcfe2(&counter);
	value = counter.LowPart ^ counter.HighPart;
	noise.function_3dd023(&value, sizeof(value));
	MM_STATISTICS statistics;
	MmQueryStatistics(&statistics);
	value = statistics.AvailablePages;
	noise.function_3dd023(&value, 2);
	value = statistics.PoolPagesCommitted;
	noise.function_3dd023(&value, 2);
	byte part = HIBYTE(LOWORD(statistics.VirtualMemoryBytesReserved));
	noise.function_3dd023(&part, 1);
	ULARGE_INTEGER available, total, free;
	if (GetDiskFreeSpaceExA("T:", &available, &total, &free))
	{
		noise.function_3dd023(&available, sizeof(available));
		noise.function_3dd023(&free, sizeof(free));
	}
	dword type, settings_size;
	byte settings[256];
	if (ExQueryNonVolatileSetting_2d6f9c(0xffff, &type, settings, sizeof(settings), &settings_size) >= 0)
		noise.function_3dd023(settings, settings_size);
	noise.function_3dd023(HalDiskModelNumber.Buffer, HalDiskModelNumber.Length);
	noise.function_3dd023(HalDiskSerialNumber.Buffer, HalDiskSerialNumber.Length);
	return size - noise.left;
}
