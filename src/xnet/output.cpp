// Between IP and the chip: incoming packets, the output queue and an optional ring of recent packets in both directions.
// Begin with receive_packet for the way in, and with output_add and output_run for the way out.
// @flags /O1 /Oi /Ob1
#include "xnet.h"
#include "layout_checks.h"

struct s_capture_entry { dword size; dword time; };    // in front of each packet: the size with this header, and milliseconds since the start
CHECK_SIZE(s_capture_entry, 0x8);

struct s_processor_block { byte before_idle_ticks[0x1c]; dword idle_ticks; };  // the block starts with the running thread, see s_processor in console_records.h
CHECK_SIZE(s_processor_block, 0x20);

// Returns the block of the processor that runs this.
inline s_processor_block *processor_block()
{
	__asm mov eax, fs:[0x20]
}

// Takes every packet that comes in, from the chip or the driver, and hands it on by its type in the Ethernet header. A PPP packet
// that is damaged is dropped. What is for no part of the stack goes to `other_packets`, if there is such a function.
// @retail 0x3dcd64
void c_stack::receive_packet(s_packet *packet, dword type)
{
	processor_block()->idle_ticks = 0;    // the console is in use
	capture_packet(packet, 0);
	if (type == k_ethernet_ip)
	{
		packet->flags = (packet->flags & ~k_packet_type) | k_packet_ip;
		ip_receive_packet(packet);
	}
	else if (type == k_ethernet_pppoe_session || type == k_ethernet_pppoe_session_2 || type == k_ethernet_pppoe_discovery
		|| type == k_ethernet_pppoe_discovery_2)
	{
		dword size = packet->size;
		if (size >= k_pppoe_head_size)
		{
			s_pppoe_message *message = (s_pppoe_message *)packet->data;
			dword length = _byteswap_ushort(message->size) + k_pppoe_head_size;
			if (message->version == k_pppoe_version && length <= size)
			{
				if (length < size)
					packet->size = (word)length;
				pppoe_receive(packet, type);
			}
		}
	}
	else if (type == k_ethernet_arp)
		arp_receive(packet);
	else if (other_packets != 0)
		other_packets(packet->ethernet_header(), raw_size(packet));
}

// Queues a packet for the chip. `next_hop` is the address of the machine on the local network that gets it, and is in front
// of the packet's data until then; 0 lets output_run drop the packet. It does not count for a packet that has its Ethernet header
// already (k_packet_has_ethernet, k_packet_ppp).
// @retail 0x3dc87d
void c_stack::output_add(s_packet *packet, s_ip_address next_hop)
{
	if (!(packet->flags & (k_packet_has_ethernet | k_packet_ppp)))
		((s_ip_address *)packet->data)[-1] = next_hop;
	if (packet->flags & k_packet_first)
		output.add_first(packet);
	else
		output.add_last(packet);
	output_request();
}

// Asks the kernel to call output_run soon unless output has been halted.
// @retail 0x3dc73f
void c_stack::output_request()
{
	if (!(flags & k_stack_output_halted))
		KeInsertQueueDpc(&output_dpc, 0, 0);
}

// Hands a finished packet to the chip. Before that it is copied into the ring of the last packets, if there is one (s_capture).
__forceinline void send_to_chip(c_stack *stack, s_packet *packet)
{
	stack->capture_packet(packet, 1);
	stack->chip_send(packet);
}

// Sends the queued packets while the chip has room. Those that have their Ethernet header already go straight to the chip. Of the
// others, those for this console go back to ip_receive_packet; those for a neighbor whose hardware address is not known wait for
// it; those without a next hop, or for a neighbor who does not answer, are dropped.
// @retail 0x3dce32
void c_stack::output_run()
{
	while (output.head != 0)
	{
		if (!chip_has_room())
			break;
		s_packet *packet = output.remove_first();
		dword packet_flags;
		s_ip_address hop;
		s_neighbor *neighbor;
		if (flags & k_stack_output_halted)
			goto release;
		packet_flags = packet->flags;
		if (packet_flags & (k_packet_has_ethernet | k_packet_ppp))
		{
			send_to_chip(this, packet);
			continue;
		}
		hop = ((s_ip_address *)packet->data)[-1];
		if (hop.value == 0 || ((byte)hop.value == k_loopback_network && hop.value != k_address_loopback))
			goto release;
		if (hop.value == k_address_loopback || hop.value == address.value)
		{
			// the packet itself comes in here. Afterward k_packet_loopback goes, and the old k_packet_layout comes back, which the next
			// try of a stream needs
			packet->flags = (packet_flags & ~k_packet_layout) | k_packet_loopback | k_packet_ip;
			ip_receive_packet(packet);
			packet->flags = (packet->flags & ~(k_packet_loopback | k_packet_layout)) | (packet_flags & k_packet_layout);
release:
			(this->*packet->release)(packet);
		}
		else if (hop.value == k_address_everybody)
		{
			s_mac to;
			MAC_SET_EVERYBODY(to);
			output_send(packet, &to);
		}
		else if (hop.multicast())
		{
			// a group has the hardware address 01:00:5e and the lowest 23 bits of its number
			s_mac to;
			to.bytes[3] = (byte)((word)hop.value >> 8) & 0x7f;
			word last = ((word *)&hop)[1];
			to.bytes[4] = (byte)last;
			to.bytes[5] = (byte)(last >> 8);
			to.bytes[0] = 1;
			to.bytes[1] = 0;
			to.bytes[2] = 0x5e;
			output_send(packet, &to);
		}
		else
		{
			neighbor = arp_find(hop, k_neighbor_create_and_ask);
			if (neighbor == 0)
				(this->*packet->release)(packet);
			else if (neighbor->state == k_neighbor_known)
				output_send(packet, &neighbor->mac);
			else if (neighbor->state == k_neighbor_silent)
				goto release;
			else
				neighbor->waiting.add_last(packet);
		}
	}
}

// Drains the output queue after a deferred send request until the chip runs out of space or the queue is empty.
// @retail 0x3dcf81
void __stdcall output_routine(KDPC *, void *stack, void *, void *)
{
	((c_stack *)stack)->output_run();
}

// Sends an IP packet to a hardware address.
// @retail 0x3dccd9
void c_stack::output_send(s_packet *packet, const s_mac *to)
{
	s_ethernet_header *ethernet = (s_ethernet_header *)packet->ethernet_header();
	ethernet->destination = *to;
	ethernet->source = mac;
	ethernet->type = k_ethernet_ip;
	send_to_chip(this, packet);
}

// Starts the chip, then the output and the list of neighbors. Returns 0 or a status.
// @retail 0x3dcf8d
long c_stack::output_start(s_start *start)
{
	long result = chip_start(start);
	if (FAILED(result))
		return result;
	set_flags(k_stack_output_started);
	KeInitializeDpc(&output_dpc, output_routine, this);
	last_neighbor = neighbors;
	initialize_timer(&neighbor_timer, &c_stack::arp_timer_due);
	return 0;
}

// Lets nothing more go out: the first half of the stop.
// @retail 0x3dc710
void c_stack::output_halt()
{
	if ((flags & k_stack_output_started) && !(flags & k_stack_output_halted))
	{
		set_flags(k_stack_output_halted);
		KeRemoveQueueDpc(&output_dpc);
	}
	chip_halt();
}

// Frees what still waits, then stops the chip: the second half of the stop.
// @retail 0x3dc841
void c_stack::output_stop()
{
	output_halt();
	if (flags & k_stack_output_started)
	{
		if (output.head != 0)
			output.free_all(this);
		arp_reset(1);
	}
	set_flags(k_stack_output_stopped);
	chip_stop();
}

// Keeps a copy of a packet in the ring, if there is one; the oldest ones make room. If it is too large even for the empty ring, the ring stays
// as it was. The second parameter is 1 for a packet that goes out and 0 for one that comes in, but nothing looks at it.
// @retail 0x3dc757
void c_stack::capture_packet(s_packet *packet, long)
{
	if (capture == 0)
		return;
	// works on a copy of the header, which goes back only when the packet is in the ring
	s_capture ring = *capture;
	byte *data = packet->ethernet_header();
	dword size = raw_size(packet);
	dword capacity = ring.size - sizeof(ring);
	s_capture_entry entry;
	entry.time = time;            // at first in ticks
	entry.size = size + sizeof(entry);
	entry.time = (entry.time - k_first_time) * k_tick_milliseconds;   // milliseconds since the start
	entry.time -= last_tick_milliseconds;
	entry.time += KeTickCount;
	while (ring.free < entry.size)
	{
		if (ring.free >= capacity)
			break;
		dword length;
		capture_copy(ring.first, sizeof(length), &length, 1);
		ring.free += length;
		ring.first = capture_copy(ring.first, length, 0, 1);
	}
	if (ring.free >= entry.size)
	{
		ring.free -= entry.size;
		byte *at = capture_copy(ring.end, sizeof(entry), &entry, 0);
		ring.end = capture_copy(at, size, data, 0);
		*capture = ring;
	}
}

// Copies bytes into the ring, or out of it if `out` is set, or only steps over them if `data` is 0. Returns the place after
// them; the end of the ring goes on at its start.
// @retail 0x3dc62c
byte *c_stack::capture_copy(byte *at, dword size, void *data, long out)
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
