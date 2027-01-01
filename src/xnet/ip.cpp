// IP: packets that come in, those in pieces, the way out, and kinds of addresses. Begin with ip_receive_packet for the way in and
// with send_ip_packet for the way out; ip_receive_piece keeps pieces until it has a whole packet.
// @flags /O1 /Oi /Ob1
#include "xnet.h"
#include "atomic_numbers.h"
#include "layout_checks.h"

enum                              // s_ip_header::fragment
{
	k_ip_more_pieces = 0x2000,
	k_ip_piece_offset = 0x1fff,   // the place of the piece in the whole packet, in units of k_piece_unit
};
enum
{
	k_longest_ip_header = 0x3c,
	k_piece_unit = 8,             // bytes: each piece but the last one is a multiple of this
};

struct s_reassembly               // a packet that is put together: these fields and the bits, in front of the packet's data
{
	byte packet[k_packet_header_size];    // the start of s_packet
	s_timer timer;                // 0x14
	dword source;                 // 0x24
	dword destination;            // 0x28
	dword id_and_protocol;        // 0x2c: s_ip_header::id in the upper half, the protocol in the lower one
	dword header_size;            // 0x30
	dword size;                   // 0x34: of the data; 0 until the last piece has come
	dword received_units;         // 0x38: how many units of data have come, each counted once
	dword expected_units;         // 0x3c: how many there have to be; 0 until the last piece has come
	dword highest_end;            // 0x40: the end of the farthest piece so far, in units
	byte bits[1];                 // 0x44: one for each unit that has come
};
CHECK_SIZE(s_reassembly, 0x48);
#define k_reassembly_header_size OFFSET_OF(s_reassembly, bits)

// Checks a packet's IP header and hands the packet to its protocol: UDP, TCP or ICMP. Pieces are put together first. What is
// damaged or not for us is dropped.
// @retail 0x3d5991
void c_stack::ip_receive_packet(s_packet *packet)
{
	if (packet->size < sizeof(s_ip_header))
		return;
	s_ip_header *ip = (s_ip_header *)packet->data;
	dword version = ip->version;
	dword size = _byteswap_ushort(ip->size);
	dword source = ip->source.value;
	dword destination = ip->destination.value;
	if ((version & 0xf0) != k_ip_version_4)
		return;
	dword header_size = ip_header_size(version);
	if (header_size < sizeof(*ip) || header_size > size || size > packet->size)
		return;
	if ((packet->flags & k_packet_ppp) && destination != address.value)
		return;
	packet->size = (word)size;
	if (header_size > sizeof(*ip))
		packet->flags = (packet->flags & ~k_packet_options) | PACKET_SET_OPTIONS_SIZE(header_size - sizeof(*ip));
	if (checksum_add_3dfe90(0, ip, header_size) != k_checksum_good)
		return;
	if (destination == 0)
		return;
	dword broadcast = HAS_FLAG(packet->flags, k_packet_broadcast);
	if (broadcast && destination != k_address_everybody)
		return;
	if (source == k_address_everybody)
		return;
	// Outside loopback, the destination must be ours or everybody's. PPP requires our address and a broadcast requires everybody's.
	// For other packets two UDP destinations also pass, the DHCP client port and k_address_no_ip.
	if (!(packet->flags & k_packet_loopback))
	{
		if ((byte)destination == k_loopback_network || (byte)source == k_loopback_network)
			return;
		if (source == address.value && source != 0)
			return;
		if (!broadcast && destination != k_address_everybody && address.value != destination
			&& (ip->protocol != k_protocol_udp || size < header_size + sizeof(s_udp_header)
				|| ((s_udp_header *)((byte *)ip + header_size))->destination != k_dhcp_client_port)
			&& (destination != k_address_no_ip || ip->protocol != k_protocol_udp))
			return;
	}
	if (ip->fragment & _byteswap_ushort(k_ip_more_pieces | k_ip_piece_offset))
	{
		if (!(packet->flags & (k_packet_broadcast | k_packet_loopback)))
			ip_receive_piece(packet, ip, header_size, size);
		return;
	}
	byte *data = (byte *)ip + header_size;
	size -= header_size;
	if (ip->protocol == k_protocol_udp)
	{
		packet->flags = (packet->flags & ~k_packet_type) | k_packet_udp;
		udp_check_packet(packet, ip, (s_udp_header *)data, size);
	}
	else if (ip->protocol == k_protocol_tcp)
	{
		packet->flags = (packet->flags & ~k_packet_type) | k_packet_tcp;
		tcp_check_packet(packet, ip, (s_tcp_header *)data, size);
	}
	else if (ip->protocol == k_protocol_icmp)
		icmp_receive(packet, ip, data, size);
}

// Takes one piece of a packet; when the last missing one has come, the whole packet goes back to ip_receive_packet. If a piece
// does not fit the others, all of them are given up. Without room for one more packet or without memory the piece is dropped.
// The first parameter is not used.
// @retail 0x3d5b66
void c_stack::ip_receive_piece(s_packet *, s_ip_header *ip, dword header_size, dword size)
{
	dword first = _byteswap_ushort(ip->fragment);
	long more = HAS_FLAG(first, k_ip_more_pieces);
	s_packet *whole = reassemblies.head;
	first &= k_ip_piece_offset;
	dword id_and_protocol = (_byteswap_ushort(ip->id) << 16) | ip->protocol;
#define PART ((s_reassembly *)whole)    // a macro: the original goes from the packet each time
	// the packet that the piece belongs to
	for (; whole != 0; whole = whole->next)
		if (PART->id_and_protocol == id_and_protocol && PART->source == ip->source.value && PART->destination == ip->destination.value)
			break;
	// the first piece that comes makes the packet
	if (whole == 0)
	{
		if (reassembly_count >= parameters.max_reassemblies)
			return;
		long most_bytes = parameters.reassembly_units * k_reassembly_unit;
		dword record_size = ((most_bytes / k_piece_unit + 7) / 8 + k_reassembly_header_size + 3) & ~3;    // with a bit for each unit, a multiple of 4
		whole = packet_allocate(k_reassembly_tag, k_packet_from_heap | k_packet_ip, most_bytes, 0, record_size, &c_stack::reassembly_free);
		if (whole == 0)
			return;
		PART->timer.initialize(&c_stack::reassembly_timed_out);
		PART->source = ip->source.value;
		PART->destination = ip->destination.value;
		PART->id_and_protocol = id_and_protocol;
		PART->header_size = 0;
		PART->size = 0;
		PART->received_units = 0;
		PART->expected_units = 0;
		PART->highest_end = 0;
		memset(PART->bits, 0, record_size - k_reassembly_header_size);
		timer_set(&PART->timer, time + SECONDS(parameters.reassembly_seconds));
		reassemblies.add_last(whole);
		reassembly_count++;
	}
	// the piece at the start brings the header
	if (first == 0)
	{
		if (PART->header_size > 0)
		{
			if (PART->header_size != header_size)
				goto free_whole;
			return;
		}
		memcpy(whole->data + k_longest_ip_header - header_size, ip, header_size);
		PART->header_size = header_size;
	}
	size -= header_size;
	if (size != 0)
	{
		// does the data fit? The last piece tells how much there has to be
		dword start = first * k_piece_unit;
		dword end = start + size;
		dword end_unit = (size + k_piece_unit - 1) / k_piece_unit + first;    // after the last one
		dword unit = first;
		if (end + k_longest_ip_header > whole->size)
			goto free_whole;
		if (more)
		{
			if (size % k_piece_unit)
				goto free_whole;
		}
		else if (PART->size == 0)
		{
			if (PART->highest_end >= end_unit)
				goto free_whole;
			PART->size = end;
			PART->expected_units = end_unit;
		}
		else if (PART->size != end)
			goto free_whole;
		memcpy(whole->data + start + k_longest_ip_header, (byte *)ip + header_size, size);
		if (PART->expected_units != 0 && end_unit > PART->expected_units)
			goto free_whole;
		if (PART->highest_end < end_unit)
			PART->highest_end = end_unit;
		// counts the units; one that has come before does not count again
		for (; unit < end_unit; unit++)
		{
			byte *bits = &PART->bits[unit / 8];
			dword bit = 1 << (unit % 8);
			PART->received_units += (*bits & bit) == 0;
			*bits |= (byte)bit;
		}
	}
	if (PART->header_size == 0 || PART->size == 0 || PART->received_units != PART->expected_units)
		return;
	{
		// uses the first piece's header, clears the fragment field and updates the size and checksum
		whole->data += k_longest_ip_header - PART->header_size;
		s_ip_header *result = (s_ip_header *)whole->data;
		dword total = PART->header_size + PART->size;
		whole->flags = (whole->flags & ~k_packet_type) | k_packet_ip;
		whole->size = (word)total;
		result->fragment = 0;
		result->checksum = 0;
		result->size = _byteswap_ushort((word)total);
		result->checksum = ~checksum_add_3dfe90(0, result, PART->header_size);
		ip_receive_packet(whole);
	}
free_whole:         // Discard the saved pieces after delivery or on the first conflict.
	reassembly_free(whole);
}

// Frees a packet that was put together, or gives one up that is not finished.
// @retail 0x3d0a25
void c_stack::reassembly_free(s_packet *packet)
{
	reassemblies.remove(packet);
	reassembly_count--;
	timer_set(packet->timer(), k_never);
	packet_free(packet);
}

// Gives up a packet that has waited too long for its missing pieces.
// @retail 0x3d0a59
void c_stack::reassembly_timed_out(s_timer *timer)
{
	reassembly_free(PACKET_OF_LINK(timer));
}

// Gives up all packets that are being put together.
// @retail 0x3d1042
void c_stack::reassembly_free_all()
{
	while (reassembly_count > 0)
		reassembly_free(reassemblies.head);
}

// Sends a packet the way that its destination asks for: to this console, to everybody, through a channel, or without protection
// if it may go so (k_packet_plain). If the channel is not open yet, the packet waits for that; but not for a channel to a server
// of the online service before the logon is done. If no way is left, as with a closed channel, the packet is queued without a
// next hop: then the output drops it and calls its `release`.
// @retail 0x3d3ff7
void c_stack::send_packet(s_packet *packet, s_route **route)
{
	s_ip_header *ip = (s_ip_header *)packet->data;
	dword destination = ip->destination.value;
	// to this console itself
	if ((byte)destination == k_loopback_network || destination == address.value)
	{
		ip->source.value = destination;
		ip_send(packet, route);
		return;
	}
	// protected, to everybody or through a channel; or without protection
	if ((packet->flags & k_packet_type) >= k_packet_message)
	{
		if (destination == k_address_everybody)
		{
			send_protected_packet(packet, 0, 0);
			return;
		}
		s_channel *channel = channel_find(destination);
		if (channel != 0 && channel->state != k_channel_closed)
		{
			if (channel->state >= k_channel_open)
			{
				send_protected_packet(packet, channel, route);
				return;
			}
			if (!channel->is_server || logon_state >= k_logon_done)
			{
				channel_keep_packet(channel, packet);
				return;
			}
		}
	}
	else if (packet->flags & k_packet_plain)
	{
		ip->source = address;
		ip_send(packet, route);
		return;
	}
	output_add(packet, 0);
}

// Fills in the IP header of a packet and sends it. `route`: where a socket keeps its route for the next packet, or 0.
// @retail 0x3d409b
void c_stack::send_ip_packet(s_packet *packet, s_ip_address destination, byte protocol, s_route **route)
{
	ip_begin_header(packet, destination, protocol);
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	send_packet(packet, route);
	KfLowerIrql(irql);
}

// Fills in the IP header of a packet. The source and the size are 0 for now, and the checksum is not touched.
// @retail 0x3d0fec
void c_stack::ip_begin_header(s_packet *packet, s_ip_address destination, byte protocol)
{
	s_ip_header *ip = (s_ip_header *)packet->data;
	ip->version = k_ip_version_4 | sizeof(s_ip_header) / sizeof(dword);
	ip->service_type = parameters.service_type;
	ip->size = 0;
	ip->id = _byteswap_ushort((word)increment(&packet_id));
	ip->fragment = 0;
	ip->time_to_live = parameters.time_to_live;
	ip->source.value = 0;
	ip->protocol = protocol;
	ip->destination = destination;
}

// Finishes the headers of a packet (sizes, checksums), finds the next hop and queues it. A packet beyond the send rate, or
// without a route, is queued without a next hop, so that the output drops it. `cache` keeps the route of a socket for the next
// time; it may be 0.
// @retail 0x3d1db3
void c_stack::ip_send(s_packet *packet, s_route **cache)
{
	s_ip_header *ip = (s_ip_header *)packet->data;
	s_ip_address destination = ip->destination;
	dword header_size = ip_header_size(ip->version);
	dword size = packet->size;
	// the checksums: of the IP header, then of the UDP or TCP packet
	ip->checksum = 0;
	ip->size = _byteswap_ushort((word)size);
	ip->checksum = (word)~checksum_add_3dfe90(0, ip, header_size);
	size -= header_size;
	s_pseudo_header pseudo;
	if (packet->has_unsplit_datagram() || (packet->flags & k_packet_type) >= k_packet_message)
	{
		s_udp_header *udp = (s_udp_header *)((byte *)ip + header_size);
		pseudo.fill(ip->source.value, destination.value, k_protocol_udp, _byteswap_ushort((word)size));
		udp->size = pseudo.size;
		udp->checksum = 0;
		// a checksum of 0 means "none" in UDP
		dword sum = ~checksum_add_3dfe90(checksum_add_3dfe90(0, &pseudo, sizeof(pseudo)), udp, size);
		udp->checksum = (word)(sum - (sum == 0));
	}
	else if (packet->has_stream())
	{
		s_tcp_header *tcp = (s_tcp_header *)((byte *)ip + header_size);
		pseudo.fill(ip->source.value, destination.value, k_protocol_tcp, _byteswap_ushort((word)size));
		tcp->fields.urgent = 0;
		tcp->fields.checksum = 0;
		tcp->fields.checksum = (word)~checksum_add_3dfe90(checksum_add_3dfe90(0, &pseudo, sizeof(pseudo)), tcp, size);
	}
	// beyond the send rate: is dropped
	if (packet->flags & k_packet_too_much)
	{
		packet->flags &= ~k_packet_too_much;
		output_add(packet, 0);
		return;
	}
	// another machine: the way goes through the PPP server, a router, or straight to it
	if (!(packet->flags & k_packet_has_ethernet) && destination.value != address.value && (destination.value & 0xff) != k_loopback_network
		&& destination.value != k_address_everybody && !destination.multicast())
	{
		if (search_state == k_search_ppp_ready)
		{
			// the headers for the PPP server
			packet->flags |= k_packet_ppp;
			s_ethernet_header *ethernet = (s_ethernet_header *)packet->ethernet_header();
			s_pppoe_message *header = (s_pppoe_message *)(ethernet + 1);
			ethernet->destination = ppp_mac;
			ethernet->source = mac;
			ethernet->type = ppp_type;
			header->version = k_pppoe_version;
			header->code = k_pppoe_session_data;
			header->session = ppp_session;
			header->size = _byteswap_ushort(packet->size + sizeof(header->protocol));
			header->protocol = k_ppp_ip_packet;
		}
		else
		{
			// the route: that of the socket if it is still good, else a new one
			s_route *route = cache != 0 ? *cache : 0;
			if (route == 0 || (route->flags & k_route_removed))
			{
				if (route != 0)
					route_release(route);
				route = route_find(destination);
				if (cache != 0)
					*cache = route;
				if (route == 0)
				{
					output_add(packet, 0);
					return;
				}
			}
			if (!(route->flags & k_route_direct))
				destination.value = route->gateway;
			if (cache == 0)
				route_release(route);
		}
	}
	output_add(packet, destination);
}

// Returns true for an address that one machine can have: not 0.x.x.x, not 127.x.x.x, not a group and not everybody.
// @retail 0x3d0846
long s_ip_address::is_host()
{
	if (value == 0 || (value & 0xff) == 0 || value == k_address_everybody || multicast() || (value & 0xff) == k_loopback_network)
		return 0;
	return 1;
}

// Returns the mask that goes with the class of the address, the one in use before addresses had masks: 255.0.0.0, 255.255.0.0 and so on;
// 0 for an address from 240.0.0.0 on, for which there is none.
// @retail 0x3d05e3
s_ip_address s_ip_address::class_mask()
{
	if (class_a())
		return 0xff;
	if (class_b())
		return 0xffff;
	if (class_c())
		return 0xffffff;
	if (multicast())
		return 0xf0;
	return 0;
}
