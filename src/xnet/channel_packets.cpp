// What goes through a channel: protected packets, and the messages of the stack itself. Begin with send_protected_packet and
// receive_protected_packet, for which the picture of a packet above s_packet in xnet.h helps, then receive_channel_message.
// @flags /O1 /Oi /Ob1
#include "xnet.h"
#include "layout_checks.h"

__forceinline bool is_open(const s_channel *channel) { return channel != 0 && channel->state >= k_channel_open; }

struct s_renewal { s_attribute header; dword user_bits; s_block8 time; };    // k_message_renew; the ticket follows
CHECK_SIZE(s_renewal, 0x10);
struct s_renewed { s_attribute header; s_block8 time; };    // k_message_renewed: the time of the renewal that it answers
CHECK_SIZE(s_renewed, 0xc);
struct s_dword_message { s_attribute header; dword value; };    // k_message_close; also the start of k_message_notices
CHECK_SIZE(s_dword_message, 0x8);
enum { k_renew_ticket_size = 0x514 };    // room for the longest ticket that can go through a channel

// How much of a packet, after its secret part, goes into the digest as it is: what is readable of the fields, the clear part and the size
// byte if there is one, then the number of the packet and the index (4 bytes each, see s_trailer), and zeros up to a multiple of 4.
__forceinline dword signed_size(dword readable_size) { return (readable_size + 2 * sizeof(dword) + 3) & ~3; }

// Changes the type of a packet and leaves its other flags alone. Returns all flags as they are then.
__forceinline dword set_type(s_packet *packet, dword type)
{
	dword flags = (packet->flags & ~k_packet_type) | type;
	packet->flags = flags;
	return flags;
}

__forceinline word network_order(word value) { return _byteswap_ushort(value); }

// Notes in the channel that the packet has come whose number lies `distance` after s_channel::received_number. If that is beyond the bits,
// these move on until it is the last of them.
__forceinline void note_received(s_channel *channel, dword distance)
{
	if (distance < k_received_count)
		channel->received_bits |= 1 << distance;
	else
	{
		if (distance >= 2 * k_received_count - 1)
			channel->received_bits = 1 << (k_received_count - 1);
		else
			channel->received_bits = (channel->received_bits >> (distance - (k_received_count - 1))) | 1 << (k_received_count - 1);
		channel->received_number += distance - (k_received_count - 1);
	}
}

// Takes a channel into use when its first good packet comes. That shows that the other side has the keys, too, so the packets that have
// waited are sent. If the server of the logon had sent a challenge, its first packet also says that the logon is done.
__forceinline void begin_use(c_stack *stack, s_channel *channel, const s_ip_header *ip, const s_udp_header *udp)
{
	if (channel->state == k_channel_challenged)
	{
		stack->channel_opened(channel, 0);
		stack->logon_state = k_logon_done;
		KeSetEvent((KEVENT *)stack->logon_event, 1, 0);
	}
	if (channel->is_online)
	{
		channel->remote_address = ip->source;
		channel->remote_port = udp->source;
	}
	channel->state = k_channel_in_use;
	stack->timer_set(&channel->timer, k_never);
	stack->channel_send_kept(channel);
}

// Copies the digest out of a trailer before it is checked, and puts the fields in its place that it covers, too (begin_digest). The index
// comes by reference only for the compiler (docs/STEERED.md).
__forceinline void take_digest(s_trailer *trailer, byte *digest, dword sequence, const dword &index)
{
	memcpy(digest, trailer->digest, k_packet_digest_size);
	trailer->begin_digest(sequence, index);
}

// Reads the ports of a protected packet after its secret part is decrypted. Each takes `port_bytes` bytes, 0 to 2 (see k_short_port). They
// are the first of the fields, of which `fields_inside` bytes lie at the end of the secret part and the rest right after it.
__forceinline void read_ports(const byte *payload, dword secret_size, dword fields_inside, dword port_bytes, s_port *source, s_port *destination)
{
	if (port_bytes == 0)
		source->value = destination->value = network_order(k_short_port);
	else
	{
		const byte *p = payload + secret_size - fields_inside;
		if (port_bytes == 1)
		{
			source->value = network_order(p[0] + k_short_port);
			destination->value = network_order(p[1] + k_short_port);
		}
		else
		{
			source->value = ((const word *)p)[0];
			destination->value = ((const word *)p)[1];
		}
	}
}

// Notes in version_flags if a packet to everybody comes from a console with this title, but another version of it. `title` leads to the
// two dwords of its s_title: the title id, then the version.
__forceinline void note_other_version(c_stack *stack, const dword *title)
{
	if (*title++ == EXECUTABLE->certificate->title_id)
	{
		dword version = EXECUTABLE->certificate->version;
		if (*title < version)
			stack->version_flags |= k_version_older;
		else if (*title > version)
			stack->version_flags |= k_version_newer;
	}
}

// Encrypts and signs a packet and sends it through a channel; without a channel it goes to everybody on the local network with
// the key of the program. What the send rate does not allow is marked, so that ip_send lets it be dropped.
// @retail 0x3d2100
void c_stack::send_protected_packet(s_packet *packet, s_channel *channel, s_route **route)
{
	s_ip_header *ip = (s_ip_header *)packet->data;
	s_secure_header *header = (s_secure_header *)packet->transport_header();
	s_trailer *trailer = (s_trailer *)(packet->data + packet->size - sizeof(s_trailer));
	s_ethernet_header *ethernet = (s_ethernet_header *)packet->ethernet_header();
	const void *hash_key;
	const void *cipher_key;
	dword cipher_size;
	const s_block8 *vector;
	dword sequence;
	dword *index;
	if (channel == 0)
	{
		// to everybody: with the key of the program. A random number stands in for the running one; its two halves are equal, because only
		// the lower one goes with the packet
		packet->flags |= k_packet_has_ethernet;
		ethernet->source = mac;
		MAC_SET_EVERYBODY(ethernet->destination);
		ethernet->type = k_ethernet_ip;
		ip->source.value = k_address_no_ip;
		header->source = k_channel_port;
		header->destination = k_channel_port;
		index = &header->index;
		*index = 0;
		random_bytes(&sequence, sizeof(sequence));
		sequence = (sequence << 16) | (sequence & 0xffff);
		hash_key = this->key;
		cipher_key = this->cipher_key;
		cipher_size = sizeof(this->cipher_key);
		vector = &this->vector;
	}
	else
	{
		if (channel->flags & (k_channel_online | k_channel_server | k_channel_direct | 0x40))    // nothing here sets 0x40
		{
			ip->source = address;
			header->source = port;
			// the send rate: each packet of a stream and each unsplit datagram moves the time at which the line is free again; what would have to
			// wait too long is dropped
			if (send_rate > 0 && channel != server)
			{
				dword flags = packet->flags;
				if (packet->has_unsplit_datagram() || packet->has_stream())
				{
					dword now = KeTickCount;
					dword next = send_done_milliseconds;
					if ((long)(next - now) < 0)
						next = now;
					next = next + WIRE_BITS(packet->size) * 1000 / send_rate + 1;
					if ((long)(next - send_ahead - now) < 0)
						send_done_milliseconds = next;
					else
						packet->flags = flags | k_packet_too_much;
				}
			}
		}
		else
		{
			ip->source.value = k_address_no_ip;
			header->source = k_channel_port;
			packet->flags |= k_packet_has_ethernet;
			ethernet->destination = channel->console.mac;
			ethernet->source = mac;
			ethernet->type = k_ethernet_ip;
		}
		channel->send_time = time;
		sequence = ++channel->sent_count;
		ip->destination = channel->remote_address;
		header->destination = channel->remote_port;
		index = &header->index;
		*index = channel->remote_index;
		hash_key = channel->send.hash_key;
		cipher_key = channel->send.cipher_key;
		cipher_size = channel->send_key_size;
		vector = &channel->send.vector;
	}
	// the number, the code and the size byte; then the secret part is encrypted, and the digest is made over all of it
	trailer->sequence = (word)sequence;
	packet->sequence_high = (word)(sequence >> 16);
	dword secret_size, padding, fields_inside, fields_size, clear_size;
	packet->get_parts(&secret_size, &padding, &fields_inside, &fields_size, &clear_size, (byte *)index, (byte *)trailer - 1);
	ip->protocol = k_protocol_udp;
	byte *data = (byte *)(header + 1);
	if (padding > fields_inside)
		memset(data + secret_size - padding, 0, padding - fields_inside);
	if (secret_size > 0)
	{
		s_block8 feedback;
		packet_vector(vector, sequence, &feedback);
		cipher_run(1, cipher_key, cipher_size, &feedback, data, secret_size);
	}
	trailer->begin_digest(sequence, *index);
	hmac_digest(hash_key, k_key_size, data + secret_size, signed_size(fields_size - fields_inside + clear_size), data, secret_size,
		trailer->digest, sizeof(trailer->digest));
	ip_send(packet, route);
}

// Decrypts a packet that was sent already, so that it can be changed and sent again. Its digest is lost. False if the packet must
// not be sent again: the channel is not open anymore, the digest does not fit its keys, as when they have changed, or the secret
// part is not a whole number of blocks.
// @retail 0x3d16ad
long c_stack::packet_unprotect(s_packet *packet, dword address)
{
	s_channel *channel = channel_find(address);
	if (!is_open(channel))
		return 0;
	byte *header = packet->transport_header();
	s_trailer *trailer = (s_trailer *)(packet->data + packet->size - sizeof(s_trailer));
	dword secret_size, padding, fields_inside, fields_size, clear_size;
	packet->get_parts(&secret_size, &padding, &fields_inside, &fields_size, &clear_size, 0, 0);
	dword sequence = (packet->sequence_high << 16) | trailer->sequence;
	byte *data = header + sizeof(s_secure_header);
	byte digest[k_packet_digest_size];
	take_digest(trailer, digest, sequence, ((s_secure_header *)header)->index);
	if (!hmac_is_right(channel->send.hash_key, k_key_size, data + secret_size, signed_size(fields_size - fields_inside + clear_size), data, secret_size,
		digest, k_packet_digest_size))
		return 0;
	if (secret_size > 0)
	{
		if (secret_size % sizeof(s_block8))
			return 0;
		s_block8 vector;
		packet_vector(&channel->send.vector, sequence, &vector);
		cipher_run(0, channel->send.cipher_key, channel->send_key_size, &vector, data, secret_size);
	}
	return 1;
}

// Takes a packet on the port of the channels. A message outside of a channel goes to receive_open_message. Any other packet
// belongs to a channel, or went to everybody on the local network. The steps: find the keys, and in a channel the whole number of
// the packet, which must not be too old, too far ahead or there already; find the parts of the packet; check the digest; decrypt
// the secret part and check its padding; note the packet in the channel, where the first one lets the packets go that have
// waited; hand the content to receive_channel_message, TCP or UDP. A packet that fails a check is dropped.
// @retail 0x3d52d8
void c_stack::receive_protected_packet(s_packet *packet, s_ip_header *ip, s_udp_header *udp, dword size)
{
	s_secure_header *header = (s_secure_header *)udp;
	if (ip->source.value == 0 || size < sizeof(s_secure_header))
		return;
	size -= sizeof(s_secure_header);
	if (header->index == 0)
	{
		if (!(packet->flags & (k_packet_broadcast | k_packet_loopback)))
			receive_open_message(packet, ip->source, *(const s_port *)&header->source, header + 1, size);
		return;
	}
	// whose keys? The low byte of the index is the code, the rest the address of the channel
	dword packet_flags = set_type(packet, k_packet_message);
	dword index = header->index & 0xffffff00;
	if (size < sizeof(s_trailer))
		return;
	s_channel *channel = 0;
	long broadcast = ip->destination.value == k_address_everybody;
	dword distance = 0;
	s_trailer *trailer = (s_trailer *)(packet->data + packet->size - sizeof(s_trailer));
	dword sequence = trailer->sequence;
	byte *payload = (byte *)(header + 1);
	const byte *hash_key;
	const byte *cipher_key;
	const s_block8 *vector;
	dword cipher_key_size;
	if (broadcast)
	{
		if (index != 0)
			return;
		hash_key = this->key;
		cipher_key = this->cipher_key;
		vector = &this->vector;
		cipher_key_size = k_triple_des_key_size;
		sequence |= sequence << 16;
	}
	else
	{
		channel = channel_find(index);
		if (channel == 0 || channel->state < k_channel_answering)
			return;
		// only the lower half of the number comes with the packet; the upper one follows from the last packets. Too far ahead, or there
		// before: not taken
		if (sequence < (word)channel->received_number)
			sequence += 0x10000;
		sequence += channel->received_number & 0xffff0000;
		distance = sequence - channel->received_number;
		if (distance > k_furthest_number)
			return;
		if (distance < k_received_count && (channel->received_bits & (1 << distance)))
			return;
		hash_key = channel->receive.hash_key;
		cipher_key = channel->receive.cipher_key;
		cipher_key_size = channel->receive_key_size;
		vector = &channel->receive.vector;
	}
	dword sequence_high = sequence >> 16;
	packet->sequence_high = (word)sequence_high;
	// where are the parts? The code has the type with the bytes for each port, and the padding; the inverse of s_packet::get_parts
	byte code = (byte)header->index;
	byte type = code & k_code_type_bits;
	if (type > k_code_last)
		return;
	dword padding = code >> k_code_padding_shift;
	dword secret_size = size;
	dword fields_inside = 0;
	dword port_bytes = 0;
	dword fields_size = 0;
	dword clear_size = 0;            // with the byte behind it that has the size of the secret part, if there is one
	dword flags = PACKET_SET_PADDING(padding);
	if (type == k_code_message)
	{
		flags |= k_packet_message;
		secret_size -= sizeof(s_trailer);
	}
	else
	{
		port_bytes = (type - 1) % 3;    // 0 to 2, added to each type from k_code_tcp on
		type -= (byte)port_bytes;
		flags |= PACKET_SET_PORT_SIZE(port_bytes);
		fields_size = port_bytes * 2;
		if (type == k_code_tcp)
		{
			flags |= k_packet_secure_tcp;
			fields_size += k_tcp_fields_sent;
		}
		fields_inside = fields_in_padding(padding, fields_size);
		if (secret_size < fields_size - fields_inside + padding + sizeof(s_trailer))
			return;
		secret_size = fields_inside - fields_size + secret_size - sizeof(s_trailer);
		if (type == k_code_udp)
			flags |= k_packet_secure_udp;
		else if (type >= k_code_split)
		{
			flags |= k_packet_secure_split;
			if (type == k_code_split)
			{
				dword blocks = ((byte *)trailer)[-1];
				flags |= PACKET_SET_SECRET_BLOCKS(blocks) | k_packet_has_size;
				secret_size = blocks * sizeof(s_block8);
				if (size < fields_size - fields_inside + secret_size + sizeof(s_trailer) + 1)
					return;
				clear_size = fields_inside - fields_size - secret_size + size - sizeof(s_trailer);
			}
			else if (type == k_code_split_clear)
			{
				clear_size = secret_size;
				secret_size = 0;
			}
		}
	}
	if (secret_size % sizeof(s_block8) || secret_size < padding)
		return;
	dword readable_size = fields_size - fields_inside + clear_size;
	if (size != readable_size + secret_size + sizeof(s_trailer))
		return;
	packet->flags = packet_flags | flags;
	// the clear part of a packet to everybody is always an s_title (udp_send)
	if (broadcast && clear_size - HAS_FLAG(flags, k_packet_has_size) != sizeof(s_title))
		return;
	// the digest
	byte digest[k_packet_digest_size];
	take_digest(trailer, digest, sequence, header->index);
	if (!hmac_is_right(hash_key, k_key_size, payload + secret_size, signed_size(fields_size - fields_inside + clear_size), payload, secret_size,
		digest, k_packet_digest_size))
	{
		// the digest does not fit. A packet to everybody can come from another version of this title, which has another key
		if (broadcast)
			note_other_version(this, (const dword *)(payload + secret_size + (fields_size - fields_inside)));
		return;
	}
	// the secret part
	if (secret_size > 0)
	{
		s_block8 feedback;
		packet_vector(vector, sequence, &feedback);
		cipher_run(0, cipher_key, cipher_key_size, &feedback, payload, secret_size);
		if (padding > fields_inside)
		{
			// what is left of the padding must be zero
			const byte *p = payload + secret_size - fields_inside;
			dword zeros = padding - fields_inside;
			while (zeros > 0)
			{
				if (*--p != 0)
					break;
				zeros--;
			}
			if (zeros > 0)
				return;
		}
	}
	if (!broadcast)
	{
		note_received(channel, distance);
		if (channel->state < k_channel_in_use)
			begin_use(this, channel, ip, udp);
		ip->source.value = channel->address;
		channel->receive_time = time;
	}
	if (type == k_code_message)
	{
		receive_channel_message(packet, channel, sequence, payload, secret_size - padding);
		return;
	}
	s_port source, destination;
	read_ports(payload, secret_size, fields_inside, port_bytes, &source, &destination);
	if (source.value == 0 || destination.value == 0)
		return;
	if (packet->has_stream())
	{
		// the part of the TCP header after the ports; its options are in front of the data
		s_tcp_fields *tcp = (s_tcp_fields *)((byte *)trailer - k_tcp_fields_sent);
		dword header_size = tcp_header_size(tcp);
		if (header_size < sizeof(s_tcp_header) || header_size > secret_size - padding + sizeof(s_tcp_header))
			return;
		header_size -= sizeof(s_tcp_header);
		tcp_receive_packet(packet, ip, source, destination, tcp, payload + header_size, secret_size - header_size - padding);
	}
	else
		udp_receive_packet(packet, ip, source, destination, payload, secret_size - padding, payload + secret_size + fields_size - fields_inside,
			clear_size - HAS_FLAG(flags, k_packet_has_size));
}

// Sends a message of the stack itself through a channel: a header with the type and the size, then up to two pieces of data.
// Without memory nothing is sent.
// @retail 0x3d27a0
void c_stack::channel_send_message(s_channel *channel, word type, const void *data, dword size, const void *more, dword more_size)
{
	s_packet *packet = packet_allocate(k_channel_message_tag, k_packet_from_heap | k_packet_message, size + more_size + sizeof(s_attribute), 0, 0, 0);
	if (packet == 0)
		return;
	ip_begin_header(packet, channel->address, 0);
	s_attribute *attribute = (s_attribute *)packet->payload();
	attribute->type = type;
	attribute->size = (word)(size + more_size + sizeof(*attribute));
	if (size > 0)
		memcpy(attribute + 1, data, size);
	if (more_size > 0)
		memcpy((byte *)attribute + size + sizeof(*attribute), more, more_size);
	send_protected_packet(packet, channel, 0);
}

// Tells the other side that the channel is closed; `reason` is k_close_...
// @retail 0x3d284d
void c_stack::channel_send_close(s_channel *channel, dword reason)
{
	channel_send_message(channel, k_message_close, &reason, sizeof(reason), 0, 0);
}

// Asks a server for an answer; see test_router.
// @retail 0x3d2a84
void c_stack::channel_send_echo(s_channel *channel)
{
	channel_send_message(channel, k_message_echo, 0, 0, 0, 0);
}

// Sends a server a keep-alive message. The one of the logon also gets the number of the packet that brought the last notices, and
// what has changed for the users (set_presence); the number of our packet is kept, so that its answer can confirm these changes.
// @retail 0x3d2869
void c_stack::channel_send_presence(s_channel *channel)
{
	// the number of the last notices, then for each user with news: k_user_..._changed, the id, and what these bits say
	struct { s_attribute header; dword sequence;
		byte data[k_user_count * (2 * sizeof(byte) + 2 * sizeof(s_block8) + sizeof(dword) + sizeof(users[0].data))]; } message;
	dword sent = channel->sent_count;
	byte *out = message.data;
	if (channel == server)
	{
		message.sequence = notices_number;
		if (any_change != 0)
		{
			s_user *user = users;
			byte *change = changes;
			for (; user < &users[k_user_count]; user++, change++)
			{
				byte bits = *change;
				if (bits == 0)
					continue;
				*out++ = bits;
				*(s_block8 *)out = user->id;
				out += sizeof(s_block8);
				if (bits & k_user_state_changed)
				{
					*(dword *)out = user->state;
					out += sizeof(dword);
				}
				if (bits & k_user_session_changed)
				{
					*(s_block8 *)out = user->session_id;
					out += sizeof(s_block8);
				}
				if (bits & k_user_data_changed)
				{
					*out++ = (byte)user->size;
					if (user->size > 0)
					{
						memcpy(out, user->data, user->size);
						out += user->size;
					}
				}
			}
		}
	}
	else
		message.sequence = 0;
	channel_send_message(channel, k_message_presence, &message.sequence, out - (byte *)&message - sizeof(s_attribute), 0, 0);
	if (channel->sent_count > sent)
	{
		channel->keep_alive_time = time;
		if (channel == server)
		{
			notices_number = 0;
			if (any_change != 0)
				changes_number = channel->sent_count;
		}
	}
}

// Sends a server a new ticket through the open channel, and starts the timer for the answer (k_message_renewed). Without a ticket
// nothing is sent; the timer tries again.
// @retail 0x3d298f
void c_stack::channel_renew(s_channel *channel)
{
	channel->state = k_channel_renewing;
	channel->tries = tries_of(this, channel);
	start_channel_timer(this, channel);
	s_service_session *session = client->network_get_session(channel->service_id);
	if (session == 0)
		return;
	s_renewal renewal;
	byte ticket[k_renew_ticket_size];
	renewal.user_bits = session->user_bits;
	byte digest[k_digest_size];
	memset(digest, 0, sizeof(digest));
	dword ticket_size = sizeof(ticket);
	if (!client->network_make_request(channel->service_id, &renewal.time, digest, sizeof(digest), ticket, &ticket_size))
		return;
	channel->server.times[channel->server.count % k_last_tickets] = renewal.time;
	channel->server.count++;
	channel_send_message(channel, k_message_renew, &renewal.user_bits, sizeof(renewal) - sizeof(renewal.header), ticket, ticket_size);
}

// Takes a message for the stack itself: the other side closes the channel, shows that it is still there, sends notices for the
// users, passes on a message of another console, answers a probe or an echo, or confirms a new ticket. A message of another type
// is ignored, as is one whose header has another size than the message, or whose size does not fit its type; a keep-alive message
// and the answer to an echo may be longer than their header. If the last notice of a message is cut off, the complete ones in
// front of it count.
// @retail 0x3d5076
void c_stack::receive_channel_message(s_packet *packet, s_channel *channel, dword sequence, void *data, dword size)
{
	if (size < sizeof(s_attribute))
		return;
	const s_attribute *message = (const s_attribute *)data;
	if (size != message->size)
		return;
	if (message->type == k_message_close)
	{
		if (size != sizeof(s_dword_message))
			return;
		channel->flags |= k_channel_closing;
		channel_close(channel, k_close_by_stack);
		if (channel == server)
			close_reason = ((const s_dword_message *)message)->value;
	}
	else if (message->type == k_message_alive)
		;                         // nothing more to do: with the packet itself receive_time was set
	else if (message->type == k_message_notices)
	{
		if (size < sizeof(s_dword_message) || size % sizeof(dword))
			return;
		if (channel != server)
			return;
		// the server confirms the news about the users
		if (changes_number > 0 && ((const s_dword_message *)message)->value >= changes_number)
		{
			changes_number = 0;
			any_change = 0;
		}
		// for each user: the id, the notices, and a 0
		const dword *p = (const dword *)((const s_dword_message *)message + 1);
		size -= sizeof(s_dword_message);
		if (size != 0)
			notices_number = sequence;
		const dword *end = (const dword *)((const byte *)p + size);
		while (size > 0)
		{
			if (size < sizeof(s_block8))
				return;
			s_block8 id = *(const s_block8 *)p;
			const dword *start = p + sizeof(id) / sizeof(dword);
			dword count = 0;
			size -= sizeof(id);
			for (p = start; p < end;)
			{
				if (*p == 0)
				{
					p++;
					break;
				}
				dword part = NOTICE_SIZE(*p);
				if (part > (dword)(end - p))
				{
					p = end;
					break;
				}
				count += part;
				p += part;
			}
			size -= (const byte *)p - (const byte *)start;
			if (count > 0)
			{
				for (s_user *user = users; user < users + k_user_count; user++)
					if (*(const qword *)&user->id == *(const qword *)&id)
					{
						store_notices(user - users, start, count);
						break;
					}
			}
		}
	}
	else if (message->type == k_message_pass_on)
	{
		// what another console has sent through the server: as if it had come outside of a channel, but without an address
		if (size < k_pass_on_header_size || channel != server)
			return;
		receive_open_message(packet, 0, 0, (byte *)data + k_pass_on_header_size, size - k_pass_on_header_size);
	}
	else if (message->type == k_message_channel_probe_answer)
		probe_receive_channel_answer(packet, channel, data, size);
	else if (message->type == k_message_renewed)
	{
		if (size != sizeof(s_renewed) || channel->state != k_channel_renewing)
			return;
		// the answer must name the time of one of the last eight tickets: the channel has the times of its opening and of its renewals
		const s_block8 *id = channel->server.times;
		for (dword i = 0; i < (channel->server.count < k_last_tickets ? channel->server.count : k_last_tickets); i++, id++)
			if (((const s_renewed *)message)->time.low == id->low && ((const s_renewed *)message)->time.high == id->high)
			{
				channel->state = k_channel_in_use;
				timer_set(&channel->timer, k_never);
				check_users_changed();
				return;
			}
	}
	else if (message->type == k_message_echo_answer)
	{
		if (router_state == k_router_unknown)    // the test of the router waits for this
			router_state = k_router_open;
	}
}
