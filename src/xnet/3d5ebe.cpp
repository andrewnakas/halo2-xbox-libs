// Network library: the network chip (reset, cable, sending, receiving, interrupt, start and stop), the table for other
// code that drives the network, questions to the name servers and their answers, helpers of the quality probes.
// @flags /O1 /Oi
#include "xnet.h"

#define CHIP(offset) (*(volatile dword *)(0xfef00000 + (offset)))
#define NETWORK_ORDER(value) ((word)((value) << 8 | (value) >> 8))
#define STACK_OF_ADAPTER(adapter) ((c_stack *)((byte *)(adapter) - 0x264))

enum
{
	k_chip_owned = 0x80000000,         // s_chip_block::control: the block belongs to the chip
	k_receive_control = 0x800007fd,
	k_driver_magic = 0x58424436,
	k_driver_more_magic = 0x58424456,
};

struct s_short_packet             // the part of a packet that the receiver fills
{
	void *data;
	word size;
	word field_6;
	dword flags;
	void *next;
	void *release;
};

struct s_label                    // a part of a name
{
	byte size;
	char text[1];

	const s_label *next() const { return (const s_label *)(text + size); }
	bool last() const { return size == 0; }
};

extern "C" int __cdecl _strnicmp(const char *, const char *, unsigned int);

void __stdcall function_3d660b(HAL_SHUTDOWN_REGISTRATION *registration);
BOOLEAN __stdcall function_3d606e(KINTERRUPT *, void *stack);
void __stdcall function_3d671a(KDPC *, void *stack, void *, void *);

__forceinline dword raw_size(const s_packet *packet)
{
	return packet->size + ((packet->flags >> 19) & 1) * 8 + 14;
}

__forceinline s_packet *first_packet(const s_packet_list *list)
{
	return list->head;
}

void c_stack::function_3d5ebe()
{
	function_3d5e4b();
	volatile dword *chip = &CHIP(0);
	chip[0x144 / 4] = 0x10;
	KeStallExecutionProcessor(10);
	chip[0x144 / 4] = 0;
	KeStallExecutionProcessor(10);
	chip[0x184 / 4] = 0;
	chip[0x4 / 4] = 0;
	chip[0x200 / 4] = 0;
	chip[0x8 / 4] = 0;
	chip[0x100 / 4] = 0;
	chip[0x104 / 4] = 0;
	chip[0x10c / 4] = 0;
	chip[0x110 / 4] = 0;
	chip[0x88 / 4] = chip[0x88 / 4];
	chip[0x98 / 4] = chip[0x98 / 4];
	chip[0x180 / 4] = chip[0x180 / 4];
	chip[0] = chip[0];
}

byte c_stack::function_3d5f3c()
{
	CHIP(0x4) = 0;
	KeInsertQueueDpc(&chip_dpc, 0, 0);
	return 1;
}

void c_stack::function_3d5f55(long, long first)
{
	CHIP(0x188);
	dword link = ((dword (__stdcall *)(long))PhyGetLinkState)(first == 0);
	if (first == 0)
	{
		if (link == chip_link)
			return;
		function_3d5e4b();
	}
	chip_speed = (link & 4) ? 1000 : 100;
	if (link & 8)
		CHIP(0x80) &= ~2;
	else
		CHIP(0x80) |= 2;
	if (first == 0)
		function_3d5e23();
	else if (link & 1)
		function_3dd052(0x80000000);
	chip_link = link;
}

long c_stack::function_3d5fdb()
{
	if (driver != 0)
		return driver->send_ready();
	long ready = send_count < max_send_count;
	if (!ready)
		send_wanted = 1;
	return ready;
}

void c_stack::function_3d600e()
{
	function_3d06a3();
	if (driver != 0)
		driver->run(&adapter);
	else
		function_3dd052(0x1000);
}

struct s_adapter_address { word unknown_00; s_mac mac; dword address; };

dword s_adapter::function_3d603f(void *out_)
{
	s_adapter_address *out = (s_adapter_address *)out_;
	s_console_address console;
	dword result = STACK_OF_ADAPTER(this)->function_3d17c7(&console);
	out->mac = console.mac;
	out->address = console.address;
	return result;
}

BOOLEAN __stdcall function_3d606e(KINTERRUPT *, void *stack)
{
	return ((c_stack *)stack)->function_3d5f3c();
}

__forceinline byte *place_of(const s_chip_block *block, dword offset)
{
	return (byte *)(block->address - offset);
}

// true for the size of a packet in the place of its type
__forceinline bool is_size(word type)
{
	return _byteswap_ushort(type) <= 1500;
}

void c_stack::function_3d607a()
{
	s_chip_block *block = next_receive;
	dword control;
	while (!((control = block->control) & k_chip_owned))
	{
		if ((control & 0x10000) && (!(control & 0x40000000) || (control & 0x3f800000) == 0x20000000) && (flags & 0x1000))
		{
			byte *data = place_of(block, physical_offset);
			dword packet_flags = 0;
			dword size = control & 0xffff;
			s_ethernet_header *header = (s_ethernet_header *)data;
			dword type = ((s_ethernet_header *)data)->type;
			if ((control & 0x60040000) == 0x60040000 && size > 0)
				size--;
			if (size >= 42)
			{
				if (is_size((word)type))
				{
					// a size instead of a type: the type stands behind another header of 8 bytes
					byte *old = data;
					if (*(dword *)(data + 14) != 0x3aaaa || *(word *)(data + 18) != 0)
						goto next;
					type = *(word *)(data + 20);
					data += 8;
					memcpy(data, old, 12);
					size -= 8;
					header = (s_ethernet_header *)data;
					header->type = (word)type;
				}
				data = (byte *)(header + 1);
				size -= sizeof(*header);
				if (*(dword *)&header->destination.bytes[0] == 0xffffffff && *(word *)&header->destination.bytes[4] == 0xffff)
					packet_flags = 0x1000000;
				else if (memcmp(&header->destination, &mac, 6) != 0)
					goto next;
				s_short_packet packet;
				packet.data = data;
				packet.size = (word)size;
				packet.field_6 = 0;
				packet.flags = packet_flags;
				packet.next = 0;
				packet.release = 0;
				function_3dcd64((s_packet *)&packet, type);
			}
		}
next:
		block->control = k_receive_control;
		block = block == last_receive ? first_receive : block + 1;
	}
	next_receive = block;
}

void c_stack::function_3d61d3()
{
	s_packet *packet;
	while ((packet = first_packet(&chip_packets)) != 0)
	{
		s_chip_block *block = done_send;
		if (packet->flags & 0x20000000)
			block = block == last_send ? first_send : block + 1;
		if (block->control & k_chip_owned)
			break;
		chip_packets.function_3cfeae();
		done_send = block == last_send ? first_send : block + 1;
		send_count -= 1 + ((packet->flags >> 29) & 1);
		MmLockUnlockBufferPages(packet->function_3d03ea(), raw_size(packet), 1);
		packet->flags &= ~0x20000000;
		(this->*packet->release)(packet);
	}
	if (send_wanted && send_count < max_send_count)
	{
		send_wanted = 0;
		function_3dce32();
	}
}

void c_stack::function_3d62a0(s_packet *packet)
{
	if (driver != 0)
	{
		driver->send(packet, packet->function_3d03ea(), raw_size(packet));
		return;
	}
	byte *data = packet->function_3d03ea();
	dword size = raw_size(packet);
	s_chip_block *block = next_send;
	chip_packets.function_3cfe92(packet);
	MmLockUnlockBufferPages(data, size, 0);
	block->address = MmGetPhysicalAddress(data);
	dword first_size = 0x1000 - (block->address & 0xfff);
	if (size <= first_size)
	{
		packet->flags &= ~0x20000000;
		block->control = (size - 1) | 0x80010000;
	}
	else
	{
		// the data crosses into another page: two blocks
		packet->flags |= 0x20000000;
		s_chip_block *first = block;
		block = block == last_send ? first_send : block + 1;
		send_count++;
		block->address = MmGetPhysicalAddress(data + first_size);
		block->control = (size - first_size - 1) | 0x80010000;
		first->control = (first_size - 1) | 0x80000000;
	}
	next_send = block == last_send ? first_send : block + 1;
	send_count++;
	if (!(flags & 0x2000))
		CHIP(0x144) = 1;
}

void c_stack::function_3d63cd()
{
	if (driver != 0)
		return;
	if (send_count > 0)
		CHIP(0x144) = 1;
	if (!(next_receive->control & k_chip_owned))
		function_3d607a();
}

void c_stack::function_3d63fb(const s_mac *wanted)
{
	if (driver != 0)
	{
		if (driver->more_magic == k_driver_more_magic && driver->version >= 1)
			driver->set_mac(wanted, &mac);
	}
	else
	{
		s_mac *current = &mac;
		s_mac copy = own_mac;
		if (wanted != 0 && (*(const dword *)&wanted->bytes[0] != 0 || *(const word *)&wanted->bytes[4] != 0) && !(wanted->bytes[0] & 1))
			copy = *wanted;
		if (memcmp(current, &copy, 6) != 0)
		{
			function_3d5e4b();
			CHIP(0xa8) = *(dword *)&copy.bytes[0];
			CHIP(0xac) = *(word *)&copy.bytes[4];
			*current = copy;
			function_3d5e23();
		}
	}
}

void c_stack::function_3d64ac()
{
	if (driver != 0)
	{
		if (driver->more_magic == k_driver_more_magic && driver->version >= 2)
			driver->flush();
	}
	else if ((flags & 0x400) && !(flags & 0x2000))
	{
		function_3dce32();
		for (long i = 10000; i != 0; i--)
		{
			if (chip_packets.head == 0)
				break;
			CHIP(0x144) = 1;
			function_3d61d3();
			KeStallExecutionProcessor(50);
		}
	}
}

void c_stack::function_3d6513()
{
	if ((flags & 0x400) && !(flags & 0x2000))
	{
		if (flags & 0x800)
			HalRegisterShutdownNotification(&shutdown, 0);
		if (driver == 0)
		{
			function_3d5ebe();
			if (data_484850.Connected)
				KeDisconnectInterrupt(&data_484850);
			KeRemoveQueueDpc(&chip_dpc);
		}
		function_3dd052(0x2000);
	}
	function_3d06c9();
}

void c_stack::function_3d657d()
{
	function_3d6513();
	function_3dd052(0x4000);
	if (flags & 0x400)
	{
		if (driver != 0)
			driver->stop();
		while (chip_packets.head != 0)
		{
			s_packet *packet = chip_packets.function_3cfeae();
			MmLockUnlockBufferPages(packet->function_3d03ea(), raw_size(packet), 1);
			function_3d03cf(packet);
		}
		if (first_send != 0)
			MmFreeContiguousMemory(first_send);
	}
	function_3d0701();
}

void __stdcall function_3d660b(HAL_SHUTDOWN_REGISTRATION *registration)
{
	c_stack *stack = (c_stack *)((byte *)registration - 0x250);
	function_3cfc76(1, 1);
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	stack->function_3d2ba1(0);
	stack->function_3da37f(0, 0, 0);
	stack->function_3dce32();
	stack->function_3d64ac();
	stack->function_3dc710();
	KfLowerIrql(irql);
}

void s_adapter::function_3d6660(s_packet *packet)
{
	(STACK_OF_ADAPTER(this)->*packet->release)(packet);
}

void s_adapter::function_3d6671(dword flags, void *data, word size, dword type)
{
	s_short_packet packet;
	packet.data = data;
	packet.size = size;
	packet.field_6 = 0;
	packet.flags = (flags & 1) << 24;
	packet.next = 0;
	packet.release = 0;
	STACK_OF_ADAPTER(this)->function_3dcd64((s_packet *)&packet, type);
}

void s_adapter::function_3d66b3()
{
	STACK_OF_ADAPTER(this)->function_3dce32();
}

void c_stack::function_3d66be()
{
	volatile dword *chip = &CHIP(0);
	for (;;)
	{
		dword link = CHIP(0x180);
		dword events = chip[0];
		if (events == 0)
			break;
		if (events & 0x40)
			function_3d5f55(link, 0);
		CHIP(0x180) = link;
		chip[0] = events;
		function_3d607a();
		function_3d61d3();
		if (events & 4)
			CHIP(0x144) = 2;
	}
	CHIP(0x4) = 0x5f;
}

void __stdcall function_3d671a(KDPC *, void *stack, void *, void *)
{
	((c_stack *)stack)->function_3d66be();
}

// a field of the processor block in which other code leaves its driver
inline s_driver *installed_driver()
{
	__asm
	{
		mov eax, fs:[0x20]
		mov eax, [eax + 0x24c]
	}
}

long c_stack::function_3d6726(void *parameters_)
{
	volatile dword *chip = &CHIP(0);
	dword size, type;
	byte random, seed;
	long result = function_3d087b(parameters_);
	if (result < 0)
		return result;
	shutdown.NotificationRoutine = function_3d660b;
	driver = installed_driver();
	if (driver != 0)
	{
		if (driver->magic != k_driver_magic)
			return NET_ERROR(0x277b);
		HalRegisterShutdownNotification(&shutdown, 1);
		dword connected = 0;
		result = driver->start(parameters.field_7, parameters.max_sends, &own_mac, &connected);
		if (result < 0)
		{
			HalRegisterShutdownNotification(&shutdown, 0);
			return result;
		}
		mac = own_mac;
		function_3dd052(0xc00);
		if (connected != 0)
			function_3dd052(0x80000000);
	}
	else
	{
		function_3dd052(0x400);
		chip_vector = HalGetInterruptVector(4, &chip_irql);
		KeInitializeDpc(&chip_dpc, function_3d671a, this);
		KeInitializeInterrupt(&data_484850, (PKSERVICE_ROUTINE)function_3d606e, this, chip_vector, chip_irql, LevelSensitive, 1);
		function_3d5ebe();
		dword count = parameters.field_7;
		receive_count = count;
		if (count > 0x800 / sizeof(s_chip_block))
			receive_count = 0x800 / sizeof(s_chip_block);
		count = parameters.max_sends + 1;
		max_send_count = count;
		if (count > 0x800 / sizeof(s_chip_block))
			max_send_count = 0x800 / sizeof(s_chip_block);
		// one page for the blocks, then 2048 bytes for each packet
		dword total = (receive_count + 2) * 0x800;
		s_chip_block *blocks = (s_chip_block *)MmAllocateContiguousMemoryEx(total, 0, 0xffffffff, 0, 4);
		if (blocks == 0)
			return NET_ERROR(k_error_no_buffers);
		memset(blocks, 0, 0x1000);
		physical_offset = MmGetPhysicalAddress(blocks) - (dword)blocks;
		next_send = done_send = first_send = blocks;
		last_send = blocks + max_send_count - 1;
		max_send_count--;
		next_receive = first_receive = blocks + 0x800 / sizeof(s_chip_block);
		last_receive = first_receive + receive_count - 1;
		dword address = (dword)blocks + physical_offset + 0x1002;
		for (s_chip_block *block = first_receive; block <= last_receive; block++)
		{
			block->address = address;
			block->control = k_receive_control;
			address += 0x800;
		}
		if (FAILED(ExQueryNonVolatileSetting_2d6f9c(0x101, &type, &own_mac, 6, &size)) || size != 6)
		{
			function_3d038e(&random, 1);
			own_mac.bytes[1] = 0x50;
			own_mac.bytes[2] = 0xf2;
			own_mac.bytes[5] = random & 0x3e;
		}
		chip_speed = 100;
		chip[0xa8 / 4] = *(dword *)&own_mac.bytes[0];
		chip[0xac / 4] = *(word *)&own_mac.bytes[4];
		chip[0xb8 / 4] = 0xffffffff;
		chip[0xbc / 4] = 0xffff;
		chip[0xb0 / 4] = 0xffffffff;
		chip[0xb4 / 4] = 0xffff;
		mac = own_mac;
		chip[0x90 / 4] = 0x5ee;
		chip[0x8c / 4] = 0x7f0020;
		chip[0x80 / 4] = 0x3b0f3e;
		function_3d038e(&seed, 1);
		seed += seed == 0;
		chip[0x9c / 4] = seed | 0x7f00;
		chip[0xa0 / 4] = 0x16070f;
		chip[0xa4 / 4] = 0x16;
		chip[0x100 / 4] = (dword)first_send + physical_offset;
		chip[0x104 / 4] = *(volatile dword *)&physical_offset + (dword)first_receive;
		chip[0x108 / 4] = ((receive_count << 16) - 0x10000) | max_send_count;
		chip[0x140 / 4] = 0x300010;
		chip[0x13c / 4] = 0x300010;
		chip[0x188 / 4] = 0x1040000;
		chip[0x18c / 4] = 0x105;
		KeStallExecutionProcessor(50);
		result = PhyInitialize(0, 0);
		if (result < 0)
			return result;
		chip[0x188 / 4] |= 0x100000;
		KeStallExecutionProcessor(50);
		function_3d5f55(0, 1);
		function_3d5e23();
		chip[0x180 / 4] = chip[0x180 / 4];
		chip[0x0 / 4] = chip[0x0 / 4];
		chip[0x184 / 4] = 8;
		chip[0x4 / 4] = 0x5f;
		if (!KeConnectInterrupt(&data_484850))
			return 0xc000016e;
		HalRegisterShutdownNotification(&shutdown, 1);
		function_3dd052(0x800);
	}
	return 0;
}

extern "C" unsigned int __cdecl strlen(const char *);
#pragma intrinsic(strlen)

// "www.name.com" becomes 3 "www" 4 "name" 3 "com" 0
long s_wire_name::function_3d6b06(const char *name)
{
	long good = 0;
	byte *label = labels;
	dword size = strlen(name);
	if (size + 2 <= 255)
	{
	labels[0] = '.';
	memcpy(labels + 1, name, size + 1);
	while (*label != 0)
	{
		byte *end = label + 1;
		while (*end != 0 && *end != '.')
			end++;
		dword count = end - label - 1;
		if (count > 63)
		{
			*end = 0;
			goto failed;
		}
		if (count == 0 && *end != 0)
			goto failed;
		*label = (byte)count;
		label = end;
	}
	if (labels[0] != 0)
		good = 1;
	}
failed:
	if (good == 0)
	{
		labels[0] = 0;
		return 0;
	}
	return 1;
}

// a part that starts with two set bits points back to an earlier place; returns the end of the name in the message
const byte *s_wire_name::function_3d6b8c(const void *message, const byte *end, const byte *from)
{
	const byte *behind = 0;
	const byte *start = from;
	byte *out = labels;
	const byte *last = labels + 255;
	while (start >= (const byte *)message && start < end)
	{
		const byte *in = start;
		byte count = *in++;
		while ((count & 0xc0) != 0xc0)
		{
			if ((count & 0xc0) != 0)
				goto failed;
			if (last - out <= count)
				goto failed;
			*out++ = count;
			if (count <= 0)
				return behind != 0 ? behind : in;
			memcpy(out, in, count);
			out += count;
			in += count;
			count = *in++;
		}
		if (end - in == 0)
			goto failed;
		word offset = ((count & 0x3f) << 8) | *in;
		if (behind == 0)
			behind = in + 1;
		end = start;
		start = (const byte *)message + offset;
	}
failed:
	labels[0] = 0;
	return 0;
}

dword s_wire_name::function_3d6c63()
{
	dword size = 1;
	const byte *label = labels;
	byte count;
	while ((count = *label) != 0)
	{
		size += count + 1;
		label += count + 1;
	}
	return size;
}

long s_wire_name::function_3d6c7a(const byte *other)
{
	const s_label *a = (const s_label *)labels;
	const s_label *b = (const s_label *)other;
	while (!a->last() && !b->last())
	{
		if (a->size != b->size || _strnicmp(a->text, b->text, a->size) != 0)
			return 0;
		a = a->next();
		b = b->next();
	}
	return 1;
}

void c_stack::function_3d6cc7(s_lookup *lookup, dword status)
{
	lookup->result.status = status;
	lookup->waiting = 0;
	function_3cfefc(&lookup->timer, 0xffffffff);
	if (lookup->event != 0)
		KeSetEvent(lookup->event, 1, 0);
}

long c_stack::function_3d6cf8(void *result)
{
	long error;
	s_irql irql;
	irql.raise();
	s_lookup **link = &lookups;
	s_lookup *lookup;
	while ((lookup = *link) != 0)
	{
		if (result == &lookup->result)
			break;
		link = &lookup->next;
	}
	if (lookup == 0)
		error = k_error_invalid;
	else
	{
		function_3cfefc(&lookup->timer, 0xffffffff);
		if (lookup->event != 0)
			ObfDereferenceObject(lookup->event);
		*link = lookup->next;
		function_3d0265(lookup);
		error = 0;
	}
	irql.lower();
	return error;
}

struct s_name_message
{
	word id;
	word flags;                   // 0x2: in network order, as the others
	word question_count;          // 0x4
	word answer_count;            // 0x6
	word unknown_08[2];
};

void c_stack::function_3d6d6b(s_lookup *lookup)
{
	dword count = 0;
	while (count < 4 && field_8e0[count].value != 0)
		count++;
	if (count == 0)
	{
		function_3d6cc7(lookup, 11001);
		return;
	}
	s_ip_address server = field_8e0[lookup->tries % count];
	dword size = lookup->name->function_3d6c63();
	s_packet *packet = function_3d0732('uTEN', 0x10040003, size + 16, 0, 0, 0);
	if (packet == 0)
		return;
	s_udp_header *udp = (s_udp_header *)packet->function_3d03fe();
	s_name_message *message = (s_name_message *)(udp + 1);
	udp->source = NETWORK_ORDER(1256);
	byte *question = (byte *)(message + 1);
	udp->destination = NETWORK_ORDER(53);
	memset(udp + 1, 0, 12);
	message->id = lookup->id;
	message->flags = _byteswap_ushort(0x100);
	message->question_count = _byteswap_ushort(1);
	memcpy(question, lookup->name, size);
	question += size;
	((word *)question)[0] = _byteswap_ushort(1);
	((word *)question)[1] = _byteswap_ushort(1);
	function_3cff61(&lookup->timer, parameters.lookup_seconds * 5);
	function_3d409b(packet, server, 17, 0);
}

void c_stack::function_3d6e80(s_packet *packet, s_udp_header *udp, dword size)
{
	if ((packet->flags & 0x1000000) || ((s_ip_header *)packet->data)->destination.value == 0xffffffff)
		return;
	s_name_message *message = (s_name_message *)(udp + 1);
	if (size < sizeof(*message))
		return;
	word flags = _byteswap_ushort(message->flags);
	if (!(flags & 0x8000) || (flags & 0x7800))
		return;
	if (message->question_count != _byteswap_ushort(1))
		return;
	s_lookup *lookup;
	for (lookup = lookups; lookup != 0; lookup = lookup->next)
		if (lookup->id == message->id)
			break;
	if (lookup == 0 || !lookup->waiting)
		return;
	if ((flags & 0xf) == 3)
	{
		function_3d6cc7(lookup, 11001);
		return;
	}
	if ((flags & 0xf) != 0)
		return;
	const byte *end = (const byte *)message + size;
	const byte *part = (const byte *)(message + 1);
	s_wire_name name;
	if (part - end == 0)
		return;
	part = name.function_3d6b8c(message, end, part);
	if (part == 0 || (dword)(end - part) < 4)
		return;
	part += 4;
	if (!name.function_3d6c7a(lookup->name->labels))
		return;
	long found = 0;
	for (word answers = _byteswap_ushort(message->answer_count); answers > 0; answers--)
	{
		part = name.function_3d6b8c(message, end, part);
		if (part == 0 || (dword)(end - part) < 10)
			return;
		word type = *(const word *)part;
		part += 2;
		word kind = *(const word *)part;
		part += 6;
		word content_size = _byteswap_ushort(*(const word *)part);
		part += 2;
		if (end - part < content_size)
			return;
		if (_byteswap_ushort(type) == 1 && _byteswap_ushort(kind) == 1 && content_size == 4)
		{
			lookup->result.addresses[found++] = *(const dword *)part;
			if (found - 8 == 0)
				break;
		}
		part += content_size;
	}
	if (found != 0)
	{
		lookup->result.count = found;
		function_3d6cc7(lookup, 0);
	}
}

void c_stack::function_3d705c(s_timer *timer)
{
	s_lookup *lookup = (s_lookup *)((byte *)timer - 4);
	if (++lookup->tries >= parameters.lookup_tries)
		function_3d6cc7(lookup, 10060);
	else
		function_3d6d6b(lookup);
}

__forceinline void stop_timer(s_timer *timer, timer_callback callback)
{
	timer->next = 0;
	timer->time = 0xffffffff;
	timer->callback = callback;
}

long c_stack::function_3d7084(long name, long event, long out)
{
	s_wire_name wire;
	if (!wire.function_3d6b06((const char *)name))
		return k_error_fault;
	dword size = wire.function_3d6c63();
	s_lookup *lookup = (s_lookup *)function_3d0233(size + sizeof(s_lookup), 'tTEN');
	if (lookup == 0)
		return k_error_no_buffers;
	if (event != 0)
	{
		void *object;
		lookup->event = ObReferenceObjectByHandle((HANDLE)event, &ExEventObjectType, &object) == 0 ? (KEVENT *)object : 0;
		if (lookup->event == 0)
		{
			function_3d0265(lookup);
			return 0x277b;
		}
	}
	memcpy(lookup + 1, &wire, size);
	lookup->id = _byteswap_ushort((word)increment(&packet_id));
	lookup->name = (s_wire_name *)(lookup + 1);
	stop_timer(&lookup->timer, &c_stack::function_3d705c);
	lookup->waiting = 1;
	lookup->result.status = 0x2734;
	*(s_lookup_result **)out = &lookup->result;
	s_irql irql;
	irql.raise();
	lookup->next = lookups;
	lookups = lookup;
	function_3d6d6b(lookup);
	irql.lower();
	return 0;
}

void c_stack::function_3d71b1(s_probe_set *set)
{
	if (set->event != 0)
		KeSetEvent(set->event, 1, 0);
}

struct s_owned_packet             // a packet that is used again and again
{
	byte packet[0x14];
	long busy;                    // 0x14
	void *owner;                  // 0x18
};

long c_stack::function_3d71ca(dword size, packet_callback release, void *owner, s_packet **out)
{
	if (size > 0)
	{
		s_owned_packet *packet = (s_owned_packet *)function_3d0732('FTEN', 3, size, 0, sizeof(s_owned_packet), release);
		if (packet == 0)
			return 0;
		packet->busy = 0;
		packet->owner = owner;
		*out = (s_packet *)packet;
	}
	return 1;
}

void c_stack::function_3d7203(int64 *time)
{
	function_3dcfe2((LARGE_INTEGER *)time);
	if (*time == 0)
		*time = 1;
}

dword c_stack::function_3d7223(const int64 *time, const int64 *before)
{
	int64 difference = *time - *before;
	return function_3dcff4(&difference);
}
