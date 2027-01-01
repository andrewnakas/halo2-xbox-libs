// The network chip: start and stop, the interrupt, sending and receiving. Other code may put a driver of its own in its place
// (s_driver). Begin with chip_start, then chip_run, which does the work after an interrupt, and chip_send.
// @flags /O1 /Oi /Ob1
#include "xnet.h"
#include "layout_checks.h"

enum
{
	k_chip_buffer_size = 0x800,       // room for each received packet
	k_chip_buffer_start = 2,          // bytes in front of the packet in its buffer: so the IP header is at a multiple of 4
	k_most_blocks = PAGE_SIZE / 2 / sizeof(s_chip_block),    // for each direction: the blocks of both have one page together
	k_receive_control = k_block_chip | k_chip_buffer_size - k_chip_buffer_start - 1,    // of an empty block: the chip may fill it
	k_least_packet = 42,              // Ethernet header and ARP message: anything smaller is dropped
	k_ethernet_most_data = 1500,      // after the Ethernet header; also the limit up to which its last word is a size and not a type
	k_ethernet_most_size = 1518,      // with the header of 14 bytes and the checksum of 4
	k_wrapped_type_start = 0x3aaaa,   // the bytes aa aa 03 00, see s_wrapped_type
	k_chip_interrupt_line = 4,
	k_stop_tries = 500,               // how often chip_disable checks whether the chip has stopped,
	k_stop_microseconds = 10,         // and after what time it looks again
	k_flush_tries = 10000,            // how often chip_flush can check for packets still waiting
	k_flush_microseconds = 50,
	k_driver_magic = 0x58424436,      // "6DBX"
	k_driver_more_magic = 0x58424456, // "VDBX"
	k_driver_set_mac_version = 1,     // s_driver::version from which a driver has set_mac
	k_driver_flush_version = 2,       // and from which it has flush
	k_driver_broadcast = 1,           // flag of s_adapter::packet_received: a packet to everybody
};

struct s_short_packet             // the first part of s_packet: enough for a packet that comes in, which is neither kept nor released
{
	void *data;
	word size;
	word sequence_high;
	dword flags;
	void *next;
	void *release;

	__forceinline void set(void *new_data, word new_size, dword new_flags)
	{
		data = new_data;
		size = new_size;
		sequence_high = 0;
		flags = new_flags;
		next = 0;
		release = 0;
	}
};
CHECK_SIZE(s_short_packet, 0x14);

void __stdcall system_shuts_down(HAL_SHUTDOWN_REGISTRATION *registration);
BOOLEAN __stdcall chip_interrupt_routine(KINTERRUPT *, void *stack);
void __stdcall chip_routine(KDPC *, void *stack, void *, void *);

// Returns the first packet of a list, 0 if the list is empty.
__forceinline s_packet *first_packet(const s_packet_list *list)
{
	return list->head;
}

struct s_adapter_address { word unused_00; s_mac mac; dword address; };        // get_address leaves the first word alone
CHECK_SIZE(s_adapter_address, 0xc);

// The header of 8 bytes that is after an Ethernet header with a size in the place of the type (RFC 1042).
struct s_wrapped_type { dword start; word organization; word type; };
CHECK_SIZE(s_wrapped_type, 0x8);

// Returns the memory that a block stands for; `physical_offset` turns our addresses into those of the chip.
__forceinline byte *buffer_of(const s_chip_block *block, dword physical_offset)
{
	return FROM_SHORT_ADDRESS(byte, block->address - physical_offset);
}

// Returns the block after this one; after the last one comes the first.
__forceinline s_chip_block *next_send_block(const c_stack *stack, s_chip_block *block)
{
	return block == stack->last_send ? stack->first_send : block + 1;
}

// Returns true if what is in the place of the type is the size of the packet: no type is that small.
__forceinline bool is_size(word type)
{
	return _byteswap_ushort(type) <= k_ethernet_most_data;
}

// Returns the driver that other code has installed, or 0: the member `network_driver` of s_processor. Read by assembly of its own only for the
// compiler: with current_processor() it loads two values of chip_start in another order (docs/STEERED.md).
inline s_driver *installed_driver()
{
	__asm
	{
		mov eax, fs:[0x20]
		mov eax, [eax + 0x24c]
	}
}

// Starts the chip, or the driver that other code has installed in its place. For the chip: prepares the interrupt, makes the
// blocks for both directions, finds the hardware address, sets the registers, and switches chip and interrupt on. Returns 0 or a
// status.
// @retail 0x3d6726
long c_stack::chip_start(s_start *start)
{
	volatile dword *chip = &CHIP(0);    // the registers as dwords: each is at its offset / 4
	dword size, type;
	byte random, seed;
	long result = base_start(start);
	if (result < 0)
		return result;
	shutdown.NotificationRoutine = system_shuts_down;
	driver = installed_driver();
	if (driver != 0)
	{
		// the driver does everything itself, and says what the hardware address is
		if (driver->magic != k_driver_magic)
			return NET_ERROR(WSASYSCALLFAILURE);
		HalRegisterShutdownNotification(&shutdown, 1);
		dword connected = 0;
		result = driver->start(parameters.max_receives, parameters.max_sends, &own_mac, &connected);
		if (result < 0)
		{
			HalRegisterShutdownNotification(&shutdown, 0);
			return result;
		}
		mac = own_mac;
		set_flags(k_stack_chip_started | k_stack_chip_running);
		if (connected != 0)
			set_flags(k_stack_cable_at_start);
	}
	else
	{
		// the interrupt; it is connected at the end
		set_flags(k_stack_chip_started);
		chip_vector = HalGetInterruptVector(k_chip_interrupt_line, &chip_irql);
		KeInitializeDpc(&chip_dpc, chip_routine, this);
		KeInitializeInterrupt(&g_chip_interrupt, (PKSERVICE_ROUTINE)chip_interrupt_routine, this, chip_vector, chip_irql, LevelSensitive, 1);
		chip_reset();
		// the blocks: one page, half of it for each direction, then a buffer for each packet that comes in
		dword count = parameters.max_receives;
		receive_count = count;
		if (count > k_most_blocks)
			receive_count = k_most_blocks;
		count = parameters.max_sends + 1;
		max_send_count = count;
		if (count > k_most_blocks)
			max_send_count = k_most_blocks;
		dword total = (receive_count + PAGE_SIZE / k_chip_buffer_size) * k_chip_buffer_size;
		s_chip_block *blocks = (s_chip_block *)MmAllocateContiguousMemoryEx(total, 0, 0xffffffff, 0, PAGE_READWRITE);
		if (blocks == 0)
			return NET_ERROR(WSAENOBUFS);
		memset(blocks, 0, PAGE_SIZE);
		physical_offset = MmGetPhysicalAddress(blocks) - SHORT_ADDRESS(blocks);
		next_send = done_send = first_send = blocks;
		last_send = blocks + max_send_count - 1;
		max_send_count--;             // one block is kept back, for a packet that needs two, see chip_send
		next_receive = first_receive = blocks + k_most_blocks;
		last_receive = first_receive + receive_count - 1;
		dword address = SHORT_ADDRESS(blocks) + physical_offset + PAGE_SIZE + k_chip_buffer_start;
		for (s_chip_block *block = first_receive; block <= last_receive; block++)
		{
			block->address = address;
			block->control = k_receive_control;
			address += k_chip_buffer_size;
		}
		// the hardware address of this console; if it cannot be read, a made-up one
		if (FAILED(ExQueryNonVolatileSetting_2d6f9c(XC_FACTORY_ETHERNET_ADDR, &type, &own_mac, sizeof(own_mac), &size)) || size != sizeof(own_mac))
		{
			random_bytes(&random, 1);
			own_mac.bytes[1] = 0x50;    // 00:50:f2, one of the prefixes of Microsoft
			own_mac.bytes[2] = 0xf2;
			own_mac.bytes[5] = random & 0x3e;
		}
		// the registers: addresses, the longest packet, where the blocks lie. The bare numbers are fixed values; nothing here shows what
		// their bits mean. k_chip_block_counts has two counts, each less one: receive_count in the upper half, that of the blocks to send in
		// the lower one. max_send_count is one less already
		chip_speed = k_chip_speed_100;
		chip[k_chip_mac_low / 4] = *(dword *)&own_mac.bytes[0];
		chip[k_chip_mac_high / 4] = *(word *)&own_mac.bytes[4];
		chip[k_chip_group_mask_low / 4] = 0xffffffff;
		chip[k_chip_group_mask_high / 4] = 0xffff;
		chip[k_chip_group_low / 4] = 0xffffffff;
		chip[k_chip_group_high / 4] = 0xffff;
		mac = own_mac;
		chip[k_chip_largest_packet / 4] = k_ethernet_most_size;
		chip[k_chip_filter / 4] = 0x7f0020;
		chip[k_chip_duplex / 4] = 0x3b0f3e;
		random_bytes(&seed, 1);
		seed += seed == 0;
		chip[k_chip_random_seed / 4] = seed | 0x7f00;
		chip[k_chip_setup_a0 / 4] = 0x16070f;
		chip[k_chip_setup_a4 / 4] = 0x16;
		chip[k_chip_send_blocks / 4] = SHORT_ADDRESS(first_send) + physical_offset;
		chip[k_chip_receive_blocks / 4] = *(volatile dword *)&physical_offset + /* volatile only for the order: docs/STEERED.md */ SHORT_ADDRESS(first_receive);
		chip[k_chip_block_counts / 4] = ((receive_count << 16) - 0x10000) | max_send_count;
		chip[k_chip_setup_140 / 4] = 0x300010;
		chip[k_chip_setup_13c / 4] = 0x300010;
		chip[k_chip_adapter / 4] = 0x1040000;
		chip[k_chip_cable_clock / 4] = 0x105;
		KeStallExecutionProcessor(50);    // microseconds
		// the cable, then sender and receiver, then the interrupt
		result = PhyInitialize(0, 0);
		if (result < 0)
			return result;
		chip[k_chip_adapter / 4] |= 0x100000;
		KeStallExecutionProcessor(50);
		chip_check_cable(0, 1);
		chip_enable();
		chip[k_chip_cable_change / 4] = chip[k_chip_cable_change / 4];
		chip[k_chip_interrupts / 4] = chip[k_chip_interrupts / 4];
		chip[k_chip_cable_mask / 4] = 8;
		chip[k_chip_interrupt_mask / 4] = k_interrupts_wanted;
		if (!KeConnectInterrupt(&g_chip_interrupt))
			return STATUS_BIOS_FAILED_TO_CONNECT_INTERRUPT;
		HalRegisterShutdownNotification(&shutdown, 1);
		set_flags(k_stack_chip_running);
	}
	return 0;
}

// Resets the chip and lets go of its interrupt: the first half of the stop.
// @retail 0x3d6513
void c_stack::chip_halt()
{
	if ((flags & k_stack_chip_started) && !(flags & k_stack_chip_halted))
	{
		if (flags & k_stack_chip_running)
			HalRegisterShutdownNotification(&shutdown, 0);
		if (driver == 0)
		{
			chip_reset();
			if (g_chip_interrupt.Connected)
				KeDisconnectInterrupt(&g_chip_interrupt);
			KeRemoveQueueDpc(&chip_dpc);
		}
		set_flags(k_stack_chip_halted);
	}
	ticks_stop();
}

// Frees the packets that are still on their way out, and the memory of the chip: the second half of the stop.
// @retail 0x3d657d
void c_stack::chip_stop()
{
	chip_halt();
	set_flags(k_stack_chip_stopped);
	if (flags & k_stack_chip_started)
	{
		if (driver != 0)
			driver->stop();
		while (chip_packets.head != 0)
		{
			s_packet *packet = chip_packets.remove_first();
			MmLockUnlockBufferPages(packet->ethernet_header(), raw_size(packet), 1);
			packet_free(packet);
		}
		if (first_send != 0)
			MmFreeContiguousMemory(first_send);
	}
	base_stop();
}

// Switches the chip off and clears its settings and interrupts.
// @retail 0x3d5ebe
void c_stack::chip_reset()
{
	chip_disable();
	volatile dword *chip = &CHIP(0);    // the registers as dwords: each is at its offset / 4
	chip[k_chip_command / 4] = k_command_reset;
	KeStallExecutionProcessor(10);    // microseconds, as below
	chip[k_chip_command / 4] = 0;
	KeStallExecutionProcessor(10);
	chip[k_chip_cable_mask / 4] = 0;
	chip[k_chip_interrupt_mask / 4] = 0;
	chip[k_chip_unknown_200 / 4] = 0;
	chip[k_chip_unknown_08 / 4] = 0;
	chip[k_chip_send_blocks / 4] = 0;
	chip[k_chip_receive_blocks / 4] = 0;
	chip[k_chip_unknown_10c / 4] = 0;
	chip[k_chip_speed / 4] = 0;
	chip[k_chip_send_status / 4] = chip[k_chip_send_status / 4];
	chip[k_chip_receive_status / 4] = chip[k_chip_receive_status / 4];
	chip[k_chip_cable_change / 4] = chip[k_chip_cable_change / 4];
	chip[k_chip_interrupts / 4] = chip[k_chip_interrupts / 4];
}

// Switches the sender and the receiver on.
// @retail 0x3d5e23
void c_stack::chip_enable()
{
	CHIP(k_chip_speed) = chip_speed | k_chip_speed_forced;
	CHIP(k_chip_send) = 1;
	CHIP(k_chip_receive) = 1;
	CHIP(k_chip_command) = k_command_send | k_command_receive;
}

// Switches the sender and the receiver off and waits until they have stopped, at most 5 ms for them and 5 ms more for the chip to
// confirm it. It goes on in any case after that.
// @retail 0x3d5e4b
void c_stack::chip_disable()
{
	CHIP(k_chip_speed) = 0;
	CHIP(k_chip_receive) = 0;
	CHIP(k_chip_send) = 0;
	long i = k_stop_tries;
	do
	{
		i--;
		if (!(CHIP(k_chip_receive_status) & k_chip_busy) && !(CHIP(k_chip_send_status) & k_chip_busy))
			break;
		KeStallExecutionProcessor(k_stop_microseconds);
	} while (i != 0);
	CHIP(k_chip_command) = k_command_stop;
	i = k_stop_tries;
	do
	{
		i--;
		if (CHIP(k_chip_command) & k_command_stopped)
			break;
		KeStallExecutionProcessor(k_stop_microseconds);
	} while (i != 0);
	CHIP(k_chip_command) = 0;
}

// Masks the chip's interrupts and queues chip_run through chip_routine. Always claims the interrupt
// without checking its source.
// @retail 0x3d5f3c
byte c_stack::chip_interrupt()
{
	CHIP(k_chip_interrupt_mask) = 0;
	KeInsertQueueDpc(&chip_dpc, 0, 0);
	return 1;
}

// Hands the interrupt to the stack. The kernel gets true for every call, since chip_interrupt always claims the interrupt.

// @retail 0x3d606e
BOOLEAN __stdcall chip_interrupt_routine(KINTERRUPT *, void *stack)
{
	return ((c_stack *)stack)->chip_interrupt();
}

// Handles link changes, incoming packets and completed sends at dispatch level after an Ethernet interrupt. The kernel calls
// this as a deferred procedure.
// @retail 0x3d671a
void __stdcall chip_routine(KDPC *, void *stack, void *, void *)
{
	((c_stack *)stack)->chip_run();
}

// Does the work after an interrupt: changes of the cable, packets that came in and packets that are sent, until there is nothing
// new; then switches the interrupts on again.
// @retail 0x3d66be
void c_stack::chip_run()
{
	volatile dword *chip = &CHIP(0);    // the registers as dwords: each is at its offset / 4
	for (;;)
	{
		dword cable_change = CHIP(k_chip_cable_change);
		dword events = chip[k_chip_interrupts / 4];
		if (events == 0)
			break;
		if (events & k_interrupt_cable)
			chip_check_cable(cable_change, 0);
		CHIP(k_chip_cable_change) = cable_change;
		chip[k_chip_interrupts / 4] = events;
		chip_receive();
		chip_finish_sent();
		if (events & k_interrupt_no_buffers)
			CHIP(k_chip_command) = k_command_receive;
	}
	CHIP(k_chip_interrupt_mask) = k_interrupts_wanted;
}

// Sets speed and duplex by the state of the cable, if that has changed; the chip is off meanwhile. `first` is set at the start:
// then the chip is still off and stays so. The first parameter is not used.
// @retail 0x3d5f55
void c_stack::chip_check_cable(long, long first)
{
	CHIP(k_chip_adapter);         // reads the register; the value is not used
	dword link = ((dword (__stdcall *)(long))PhyGetLinkState)(first == 0);    // the header has a parameter of one byte; the original passes a long
	if (first == 0)
	{
		if (link == chip_link)
			return;
		chip_disable();
	}
	chip_speed = (link & XNET_ETHERNET_LINK_10MBPS) ? k_chip_speed_10 : k_chip_speed_100;
	if (link & XNET_ETHERNET_LINK_FULL_DUPLEX)
		CHIP(k_chip_duplex) &= ~k_chip_half_duplex;
	else
		CHIP(k_chip_duplex) |= k_chip_half_duplex;
	if (first == 0)
		chip_enable();
	else if (link & XNET_ETHERNET_LINK_ACTIVE)
		set_flags(k_stack_cable_at_start);
	chip_link = link;
}

// Looks through the blocks that the chip has filled: hands the packets for this console or for everybody to receive_packet, drops
// those for others and those with an error, and gives the chip all buffers back. A packet whose only error is that of its frame
// (some bits too many) is good anyway; the chip may then have counted one byte too many.
// @retail 0x3d607a
void c_stack::chip_receive()
{
	s_chip_block *block = next_receive;
	dword control;
	while (!((control = block->control) & k_block_chip))
	{
		if ((control & k_block_last) && (!(control & k_block_error) || (control & k_block_errors) == k_block_framing_error) && (flags & k_stack_receiving))
		{
			byte *data = buffer_of(block, physical_offset);
			dword packet_flags = 0;
			dword size = control & k_block_size;
			s_ethernet_header *header = (s_ethernet_header *)data;
			dword type = ((s_ethernet_header *)data)->type;
			if ((control & (k_block_error | k_block_framing_error | k_block_one_less)) == (k_block_error | k_block_framing_error | k_block_one_less) && size > 0)
				size--;
			if (size >= k_least_packet)
			{
				if (is_size((word)type))
				{
					// a size instead of a type: takes the type out of the header after it, which is cut out
					byte *old = data;
					s_wrapped_type *wrapped = (s_wrapped_type *)(data + sizeof(s_ethernet_header));
					if (wrapped->start != k_wrapped_type_start || wrapped->organization != 0)
						goto next;
					type = wrapped->type;
					data += sizeof(s_wrapped_type);
					memcpy(data, old, 2 * sizeof(s_mac));
					size -= sizeof(s_wrapped_type);
					header = (s_ethernet_header *)data;
					header->type = (word)type;
				}
				data = (byte *)(header + 1);
				size -= sizeof(*header);
				if (MAC_IS_EVERYBODY(header->destination))
					packet_flags = k_packet_broadcast;
				else if (memcmp(&header->destination, &mac, sizeof(mac)) != 0)
					goto next;
				s_short_packet packet;
				packet.set(data, (word)size, packet_flags);
				receive_packet((s_packet *)&packet, type);
			}
		}
next:
		block->control = k_receive_control;
		block = block == last_receive ? first_receive : block + 1;
	}
	next_receive = block;
}

// Returns true if one more packet can be sent. If not, output_run is called again as soon as there is room: by chip_finish_sent,
// or by the driver through s_adapter::has_room.
// @retail 0x3d5fdb
long c_stack::chip_has_room()
{
	if (driver != 0)
		return driver->send_ready();
	long ready = send_count < max_send_count;
	if (!ready)
		send_wanted = 1;
	return ready;
}

// Hands a packet to the chip. If it crosses into another page, it takes two blocks.
// @retail 0x3d62a0
void c_stack::chip_send(s_packet *packet)
{
	if (driver != 0)
	{
		driver->send(packet, packet->ethernet_header(), raw_size(packet));
		return;
	}
	// the next block gets the packet, whose memory stays where it is until chip_finish_sent
	byte *data = packet->ethernet_header();
	dword size = raw_size(packet);
	s_chip_block *block = next_send;
	chip_packets.add_last(packet);
	MmLockUnlockBufferPages(data, size, 0);
	block->address = MmGetPhysicalAddress(data);
	dword first_size = PAGE_SIZE - (block->address & (PAGE_SIZE - 1));
	if (size <= first_size)
	{
		packet->flags &= ~k_packet_two_blocks;
		block->control = (size - 1) | k_block_chip | k_block_last;
	}
	else
	{
		// the data crosses into another page: two blocks
		packet->flags |= k_packet_two_blocks;
		s_chip_block *first = block;
		block = next_send_block(this, block);
		send_count++;
		block->address = MmGetPhysicalAddress(data + first_size);
		block->control = (size - first_size - 1) | k_block_chip | k_block_last;
		first->control = (first_size - 1) | k_block_chip;
	}
	next_send = next_send_block(this, block);
	send_count++;
	if (!(flags & k_stack_chip_halted))
		CHIP(k_chip_command) = k_command_send;
}

// Releases the packets that the chip has sent, and goes on with the output if it waited for room.
// @retail 0x3d61d3
void c_stack::chip_finish_sent()
{
	s_packet *packet;
	while ((packet = first_packet(&chip_packets)) != 0)
	{
		// its last block: does the chip still have it?
		s_chip_block *block = done_send;
		if (packet->flags & k_packet_two_blocks)
			block = next_send_block(this, block);
		if (block->control & k_block_chip)
			break;
		chip_packets.remove_first();
		done_send = next_send_block(this, block);
		send_count -= 1 + HAS_FLAG(packet->flags, k_packet_two_blocks);
		MmLockUnlockBufferPages(packet->ethernet_header(), raw_size(packet), 1);
		packet->flags &= ~k_packet_two_blocks;
		(this->*packet->release)(packet);
	}
	if (send_wanted && send_count < max_send_count)
	{
		send_wanted = 0;
		output_run();
	}
}

// With the chip running and no driver, runs the output and polls the queue for up to half a second. A driver gets a flush
// request only if more_magic is k_driver_more_magic and its version is at least k_driver_flush_version.
// @retail 0x3d64ac
void c_stack::chip_flush()
{
	if (driver != 0)
	{
		if (driver->more_magic == k_driver_more_magic && driver->version >= k_driver_flush_version)
			driver->flush();
	}
	else if ((flags & k_stack_chip_started) && !(flags & k_stack_chip_halted))
	{
		output_run();
		for (long i = k_flush_tries; i != 0; i--)
		{
			if (chip_packets.head == 0)
				break;
			CHIP(k_chip_command) = k_command_send;
			chip_finish_sent();
			KeStallExecutionProcessor(k_flush_microseconds);
		}
	}
}

// Looks for received packets in every tick, and wakes the sender if packets wait, in case an interrupt was lost. A driver does not need that.
// @retail 0x3d63cd
void c_stack::chip_tick()
{
	if (driver != 0)
		return;
	if (send_count > 0)
		CHIP(k_chip_command) = k_command_send;
	if (!(next_receive->control & k_block_chip))
		chip_receive();
}

// Sets the hardware address: the wanted one, or our own if that is 0, all zeros or the address of a group. A driver gets what is
// wanted as it is if more_magic is k_driver_more_magic and its version is at least k_driver_set_mac_version.
// @retail 0x3d63fb
void c_stack::chip_set_mac(const s_mac *wanted)
{
	if (driver != 0)
	{
		if (driver->more_magic == k_driver_more_magic && driver->version >= k_driver_set_mac_version)
			driver->set_mac(wanted, &mac);
	}
	else
	{
		s_mac *current = &mac;        // the address in use
		s_mac copy = own_mac;
		if (wanted != 0 && !is_empty(wanted) && !(wanted->bytes[0] & k_mac_group))
			copy = *wanted;
		if (memcmp(current, &copy, sizeof(copy)) != 0)
		{
			chip_disable();
			CHIP(k_chip_mac_low) = *(dword *)&copy.bytes[0];
			CHIP(k_chip_mac_high) = *(word *)&copy.bytes[4];
			*current = copy;
			chip_enable();
		}
	}
}

// Saves the connection and ends it. The kernel calls this when the console is switched off or restarted.
// @retail 0x3d660b
void __stdcall system_shuts_down(HAL_SHUTDOWN_REGISTRATION *registration)
{
	c_stack *stack = AROUND(c_stack, shutdown, registration);
	save_connection(1, 1);
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	stack->channels_close(0);
	stack->ppp_end_session(0, 0, 0);
	stack->output_run();
	stack->chip_flush();
	stack->output_halt();
	KfLowerIrql(irql);
}

// Tells the driver the hardware address and the IP address of this console. Returns the bits of XNetGetTitleXnAddr.
// @retail 0x3d603f
dword s_adapter::get_address(void *out_)
{
	s_adapter_address *out = (s_adapter_address *)out_;
	s_console_address console;
	dword result = AROUND(c_stack, adapter, this)->get_own_address(&console);
	out->mac = console.mac;
	out->address = console.address;
	return result;
}

// Releases a packet that the driver has sent (the driver calls this).
// @retail 0x3d6660
void s_adapter::packet_sent(s_packet *packet)
{
	(AROUND(c_stack, adapter, this)->*packet->release)(packet);
}

// Hands on a packet that the driver has received (the driver calls this). `flags`: k_driver_broadcast or 0. `type`: from the
// Ethernet header.
// @retail 0x3d6671
void s_adapter::packet_received(dword flags, void *data, word size, dword type)
{
	s_short_packet packet;
	packet.set(data, size, (flags & k_driver_broadcast) * k_packet_broadcast);
	AROUND(c_stack, adapter, this)->receive_packet((s_packet *)&packet, type);
}

// Goes on with the output once the driver can take packets again (the driver calls this).
// @retail 0x3d66b3
void s_adapter::has_room()
{
	AROUND(c_stack, adapter, this)->output_run();
}
