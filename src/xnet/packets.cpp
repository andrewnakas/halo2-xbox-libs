// Packets: making and freeing them, where their parts lie, lists of packets, and the attributes that messages are made of. Begin
// with packet_allocate; the comment above s_packet in xnet.h shows how a protected packet is built.
// @flags /O1 /Oi /Ob1
#include "xnet.h"

enum { k_front_size = 24 };       // room in front of the IP header: for Ethernet and PPP, or for the next hop while the packet is queued

// Returns the place after the IP header and its options.
__forceinline byte *after_ip_header(const s_packet *packet)
{
	return packet->data + PACKET_OPTIONS_SIZE(packet->flags) + sizeof(s_ip_header);
}

// Makes a packet with room for `size` bytes of data and for the headers that its type (k_packet_...) and the link need.
// k_packet_secure_split has room for `clear_size` more bytes, which are not encrypted; the other types ignore that number.
// `header`: size of the structure in front of all this, 0 for the usual one. `release`: 0 for packet_free. `tag`: a name for the
// memory, see allocate_zero in xnet.h. Returns 0 if there is no memory.
// @retail 0x3d0732
s_packet *c_stack::packet_allocate(dword tag, dword flags, dword size, dword clear_size, dword header, packet_callback release)
{
	// what lies in front of the packet
	dword type = flags & k_packet_type;
	dword total = header;
	if (total == 0)
		total = k_packet_header_size;
	total += k_front_size;
	dword offset = total;
	if (type >= k_packet_ip)
	{
		total += sizeof(s_ip_header);
		// a protected packet: the padding, the fields that do not fit into it, the clear part
		if (type >= k_packet_message)
		{
			dword padding = padded_size(size) - size;
			total += sizeof(s_secure_header) + sizeof(s_trailer);
			flags |= PACKET_SET_PADDING(padding);
			size += padding;
			if (type > k_packet_message)
			{
				dword fields_size = PACKET_PORT_SIZE(flags) * 2;    // the ports, and what is sent of a TCP header
				if (type == k_packet_secure_tcp)
					fields_size += k_tcp_fields_sent;
				if (fields_size > padding)
					total += fields_size - padding;
				if (type == k_packet_secure_split && clear_size > 0)
				{
					total += clear_size;
					if (size > 0)
					{
						flags |= k_packet_has_size;
						total++;  // the size byte
					}
				}
			}
			flags |= PACKET_SET_SECRET_SIZE(size);
		}
		else if (type == k_packet_udp)
			total += sizeof(s_udp_header);
		else if (type == k_packet_tcp)
			total += sizeof(s_tcp_header);
	}
	total += size;
	// the memory and the head
	s_packet *packet = (s_packet *)((flags & k_packet_from_heap) ? heap_allocate(total, tag) : ExAllocatePoolWithTag(total, tag));
	if (packet != 0)
	{
		if (release == 0)
			release = &c_stack::packet_free;
		packet->data = (byte *)packet + offset;
		packet->size = (word)(total - offset);
		packet->sequence_high = 0;
		packet->flags = flags | k_packet_allocated;
		packet->next = 0;
		packet->release = release;
	}
	return packet;
}

// Gives the memory of a packet back; most packets have this as their `release`.
// @retail 0x3d03cf
void c_stack::packet_free(s_packet *packet)
{
	if (packet->flags & k_packet_from_heap)
		heap_free(packet);
	else
		ExFreePool(packet);
}

// Lets go of a packet that a socket does not need anymore: frees it at once, or, if it is still on its way out, as soon as it is
// released there.
// @retail 0x3cd848
void c_stack::packet_drop(s_packet *packet)
{
	if (--packet->references == 0)
		packet_free(packet);
	else
		packet->release = &c_stack::packet_free;
}

// Returns the place of the Ethernet header, in front of the IP header or that of PPP.
// @retail 0x3d03ea
byte *s_packet::ethernet_header()
{
	return data - (HAS_FLAG(flags, k_packet_ppp) << 3) - sizeof(s_ethernet_header);    // worded for the compiler: `<< 3` for `* k_ppp_head_size`
}

// Returns the place of the header after the IP header: UDP, TCP or that of a channel.
// @retail 0x3d03fe
byte *s_packet::transport_header()
{
	return after_ip_header(this);
}

// Writes both ports, given in network order, to the place that the type of the packet has for them. A protected packet has two,
// one or no bytes for each, see port_size.
// @retail 0x3d040e
void s_packet::set_ports(word source, word destination)
{
	byte *ports = after_ip_header(this);
	if ((flags & k_packet_type) >= k_packet_message)
	{
		dword count = PACKET_PORT_SIZE(flags);
		if (count == 0)
			return;
		dword secret_size = PACKET_SECRET_SIZE(flags);
		dword padding = PACKET_PADDING(flags);
		dword fields_size = count * 2 + (has_stream() ? k_tcp_fields_sent : 0);
		ports += secret_size - fields_in_padding(padding, fields_size) + sizeof(s_secure_header);
		if (count == 1)
		{
			source = _byteswap_ushort(source);
			destination = _byteswap_ushort(destination);
			ports[0] = (byte)(source - k_short_port);
			ports[1] = (byte)(destination - k_short_port);
			return;
		}
	}
	((word *)ports)[0] = source;
	((word *)ports)[1] = destination;
}

// Returns how many bytes each port takes in a protected packet: 0 if both are 1000, 1 if both are 1000 to 1255, else 2. Both
// ports are given in network order.
// @retail 0x3d04b9
long __stdcall port_size(word a, word b)
{
	if (a == _byteswap_ushort(k_short_port) && b == _byteswap_ushort(k_short_port))
		return 0;
	if ((word)((_byteswap_ushort(a) - k_short_port) | (_byteswap_ushort(b) - k_short_port)) < 256)
		return 1;
	return 2;
}

// Returns the place where the data begins, behind the headers of a fixed size; in a packet of a stream TCP options may come first.
// @retail 0x3d0501
byte *s_packet::payload()
{
	byte *result = after_ip_header(this);
	if ((flags & k_packet_type) >= k_packet_message)
		return result + sizeof(s_secure_header);
	if (has_unsplit_datagram())
		return result + sizeof(s_udp_header);
	if (has_stream())
		return result + sizeof(s_tcp_header);
	return result;
}

// Returns the place where the clear part of a k_packet_secure_split begins: data that is signed but not encrypted.
// @retail 0x3d0542
byte *s_packet::clear_payload()
{
	dword secret_size = PACKET_SECRET_SIZE(flags);
	dword padding = PACKET_PADDING(flags);
	dword fields_size = PACKET_PORT_SIZE(flags) * 2;
	return after_ip_header(this) + sizeof(s_secure_header) + secret_size + fields_size - fields_in_padding(padding, fields_size);
}

// Returns the place of the TCP header after its ports (s_tcp_fields). Of a protected packet only its first 12 bytes are there, up to the
// checksum, in front of the trailer.
// @retail 0x3d0821
byte *s_packet::tcp_fields()
{
	if ((flags & k_packet_type) >= k_packet_message)
		return data + size - sizeof(s_trailer) - k_tcp_fields_sent;
	return after_ip_header(this) + 2 * sizeof(word);    // two ports
}

// Works out the sizes of the parts of a protected packet from its flags and its size; see s_packet for the parts. The size of the
// clear part counts the size byte, if there is one. The last two pointers may be 0: `out_code` gets the code that goes into the
// index; `out_units` gets the size byte, the size of the secret part in units of 8 bytes, and stays as it is if the packet has no such byte.
// @retail 0x3cfd9b
void s_packet::get_parts(dword *out_secret_size, dword *out_padding, dword *out_fields_inside, dword *out_fields_size, dword *out_clear_size,
	byte *out_code, byte *out_units)
{
	dword secret_size = PACKET_SECRET_SIZE(flags);
	dword padding = PACKET_PADDING(flags);
	dword fields_size, clear_size, fields_inside;
	clear_size = fields_size = fields_inside = 0;
	byte type = (byte)(flags & k_packet_type);
	byte code = (byte)(padding << k_code_padding_shift);
	if (type > k_packet_message)
	{
		fields_size = PACKET_PORT_SIZE(flags);
		code += (byte)fields_size;
		fields_size <<= 1;        // two ports
		if (type == k_packet_secure_udp)
			code += k_code_udp;
		else if (type == k_packet_secure_tcp)
		{
			code += k_code_tcp;
			fields_size += k_tcp_fields_sent;
		}
		fields_inside = fields_in_padding(padding, fields_size);
		if (type == k_packet_secure_split)
		{
			clear_size = size - fields_size - secret_size + fields_inside - sizeof(s_ip_header) - sizeof(s_secure_header) - sizeof(s_trailer);
			if (flags & k_packet_has_size)
				code += k_code_split;
			else if (secret_size > 0)
				code += k_code_split_secret;
			else
				code += k_code_split_clear;
		}
	}
	*out_secret_size = secret_size;
	*out_padding = padding;
	*out_fields_inside = fields_inside;
	*out_fields_size = fields_size;
	*out_clear_size = clear_size;
	if (out_code != 0)
		*out_code = code;
	if (out_units != 0 && (flags & k_packet_has_size))
		*out_units = (byte)(secret_size / sizeof(s_block8));
}

// Puts a packet in front of all others.
// @retail 0x3cfe7d
void s_packet_list::add_first(s_packet *packet)
{
	s_packet *old_head = head;
	packet->next = old_head;
	if (old_head == 0)
		tail = packet;
	head = packet;
}

// Appends a packet and clears its next pointer. In an empty list it becomes the head too.
// @retail 0x3cfe92
void s_packet_list::add_last(s_packet *packet)
{
	if (tail != 0)
		tail->next = packet;
	else
		head = packet;
	tail = packet;
	packet->next = 0;
}

// Takes the first packet out of the list, which must not be empty.
// @retail 0x3cfeae
s_packet *s_packet_list::remove_first()
{
	s_packet *packet = head;
	head = packet->next;
	if (head == 0)
		tail = 0;
	else
		packet->next = 0;
	return packet;
}

// Takes a packet out of the list, if it is in it.
// @retail 0x3cfec2
void s_packet_list::remove(s_packet *packet)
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

// Moves all packets of another list, which must not be empty, to the front of this one.
// @retail 0x3d057e
void s_packet_list::add_list_first(s_packet_list *other)
{
	if (tail == 0)
		tail = other->tail;
	other->tail->next = head;
	head = other->head;
	other->head = 0;
	other->tail = 0;
}

// Empties the list and calls the `release` of each packet.
// @retail 0x3d05a7
void s_packet_list::release_all(c_stack *stack)
{
	while (head != 0)
	{
		s_packet *packet = remove_first();
		(stack->*packet->release)(packet);
	}
}

// Empties the list and frees the packets, without calling their `release`.
// @retail 0x3d05c4
void s_packet_list::free_all(c_stack *stack)
{
	while (head != 0)
		stack->packet_free(remove_first());
}

// Returns true if the attributes fill the message exactly.
// @retail 0x3d007c
long __stdcall attributes_are_whole(const s_attribute *attribute, dword size)
{
	while (size > 0)
	{
		if (size < sizeof(*attribute) || attribute->size < sizeof(*attribute) || size < attribute->size)
			return 0;
		size -= attribute->size;
		attribute = (const s_attribute *)((const byte *)attribute + attribute->size);
	}
	return 1;
}

// Finds the first attribute of a type in a message that attributes_are_whole has checked. Returns 0 if there is none.
// @retail 0x3d00b4
const s_attribute *__stdcall find_attribute(const s_attribute *attribute, dword size, word type)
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
