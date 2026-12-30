// The messages outside of a channel. Most of them open one: to another console, to a server of the online service, or to a server
// whose key the program knows. An invitation prepares the way to a console for a channel or for probes; probes and their answers
// are only handed on from here. Begin with receive_open_message for what comes in, and with the three channel_ask_... functions
// for our own requests.
// @flags /O1 /Oi /Ob1
#include "xnet.h"
#include "layout_checks.h"

struct s_server_request           // k_message_ask_server, 0x7c bytes; the ticket and the filler follow
{
	s_attribute header;
	word unused_4;                // 0
	word for_logon;               // 0x6: 1 to the server of the logon
	dword index;                  // 0x8
	s_block8 nonce;               // 0xc
	dword user_bits;              // 0x14: from the session
	s_attribute public_number_header;    // 0x18
	byte public_number[k_exchange_size];    // 0x1c
};
CHECK_SIZE(s_server_request, 0x7c);

struct s_direct_request           // k_message_ask_direct, 0x20 bytes; the ticket and the filler follow
{
	s_attribute header;
	word unused_4;                // 0
	word unused_6;                // 0
	s_block8 key_id;              // 0x8
	dword index;                  // 0x10
	s_block8 nonce;               // 0x14
	dword user_bits;              // 0x1c
};
CHECK_SIZE(s_direct_request, 0x20);

enum { k_cipher_des = 1, k_cipher_triple_des = 2 };    // flags of the next two: which cipher the server wants

struct s_server_answer            // k_message_answer_server, 0x40 bytes; the number, maybe a challenge, and last the ticket answer follow
{
	s_attribute header;
	word unused_4;
	word flags;                   // 0x6: k_cipher_...
	dword index;                  // 0x8: address of our channel
	dword remote_index;           // 0xc
	s_block8 nonce;               // 0x10: that of our request
	s_block8 answer_nonce;        // 0x18: that of the server
	byte online_id[k_online_id_size];    // 0x20: from here to the end of this record encrypted. This is how the server knows this console
	dword address;                // 0x34: and how it sees us
	word port;                    // 0x38
	word lost_delay;              // 0x3a: in seconds
	word keep_alive_delay;        // 0x3c
	word zero;                    // 0x3e
};
CHECK_SIZE(s_server_answer, 0x40);

// Returns true for an address that a side can have made up, 0.n.n.i: the first number is 0, the three others are not all 0. The same
// as s_ip_address::is_made_up, which gives other code.
__forceinline bool is_index(dword index) { return (index & 0xffffff00) != 0 && (byte)index == 0; }

// Takes over which cipher the server wants, for both directions. False if it is none that we know.
__forceinline bool set_cipher(s_channel *channel, word flags)
{
	if (flags & k_cipher_des)
	{
		channel->send_key_size = k_des_key_size;
		channel->receive_key_size = k_des_key_size;
	}
	else if (flags & k_cipher_triple_des)
	{
		channel->send_key_size = k_triple_des_key_size;
		channel->receive_key_size = k_triple_des_key_size;
	}
	else
		return false;
	return true;
}

// Returns the size in bytes of the filler that makes a request to a server k_request_size bytes long. `total`: the size of the
// request with its ticket. The result is 0 if the filler would have no room for more than its header.
__forceinline dword filler_size(dword total)
{
	return total + sizeof(s_attribute) < k_request_size ? k_request_size - total : 0;
}

// Fills in the headers of the packet for a request to a server.
__forceinline void fill_headers(c_stack *stack, const s_channel *channel, s_packet *packet, s_open_packet *open)
{
	stack->ip_begin_header(packet, channel->remote_address, k_protocol_udp);
	open->ip.source = stack->address;
	open->udp.source = stack->port;
	open->udp.destination = k_channel_port;
	open->udp.index = 0;
}

// Puts a ticket for `digest`, the digest of the request, after a request to a server and sends the packet. Without a ticket
// nothing is sent. `expected` is the room for the ticket with its header, `padding` the size of the filler after it, a header and
// random bytes. If the ticket is shorter than expected, the filler grows by the difference; a packet without one gets shorter.
__forceinline void send_with_ticket(c_stack *stack, s_packet *packet, s_channel *channel, s_attribute *attribute, void *digest, dword expected, dword &padding)
{
	dword ticket_size = expected - sizeof(s_attribute);
	s_block8 now;
	if (!stack->client->network_make_request(channel->service_id, &now, digest, k_digest_size, attribute + 1, &ticket_size))
		return;
	channel->server.times[channel->server.count % k_last_tickets] = now;
	channel->server.count++;
	attribute->type = k_attribute_ticket;
	attribute->size = (word)(ticket_size + sizeof(*attribute));
	if (padding > 0)
	{
		padding += expected - attribute->size;
		s_attribute *filler = (s_attribute *)((byte *)attribute + attribute->size);
		filler->size = (word)padding;
		filler->type = k_attribute_filler;
		stack->random_bytes(filler + 1, padding - sizeof(*filler));
	}
	else
		packet->size += (word)(attribute->size - expected);
	stack->ip_send(packet, 0);
}

#pragma pack(push, 2)             // the messages have no gaps, and a dword may be at a multiple of 2
struct s_direct_answer            // k_message_answer_direct, 0x24 bytes; the ticket answer follows
{
	s_attribute header;
	word unused_4;
	word flags;                   // 0x6: k_cipher_...
	dword index;                  // 0x8: address of our channel
	dword remote_index;           // 0xc
	s_block8 nonce;               // 0x10: that of our request
	s_block8 answer_nonce;        // 0x18: that of the server
	word lost_delay;              // 0x20: in seconds
	word keep_alive_delay;        // 0x22
};
CHECK_SIZE(s_direct_answer, 0x24);
#pragma pack(pop)

// Returns true if the answer of a server is good: its ticket answer fits one of our last tickets, and the digest of the
// message, which the online library finds in that, is right.
__forceinline bool is_good_answer(c_stack *stack, s_channel *channel, const s_service_session *session, const void *message, const s_attribute *ticket)
{
	byte expected_digest[k_digest_size];
	return stack->client->network_check_reply(channel->service_id, channel->server.times, channel->server.count < k_last_tickets
		? channel->server.count : k_last_tickets,
		expected_digest, sizeof(expected_digest), ticket + 1, ticket->size - sizeof(*ticket))
		&& hmac_is_right(session->key, k_key_size, message, (const byte *)ticket - (const byte *)message, 0, 0, expected_digest, sizeof(expected_digest));
}

// Takes a message outside of a channel and hands it on by its type. Address and port are those of the sender, or 0 if the server
// has passed the message on; most types are good in only one of these cases. Anything else is ignored.
// @retail 0x3d4f6e
void c_stack::receive_open_message(s_packet *packet, s_ip_address address, s_port port, void *data, dword size)
{
	if (size < sizeof(s_attribute))
		return;
	const s_attribute *message = (const s_attribute *)data;
	if (!attributes_are_whole(message, size))
		return;
	word type = message->type;
	if (type == k_message_ask_console || type == k_message_answer_console)
		receive_console_message(packet, address, port.value, data, size);
	else if (type == k_message_answer_server && address.value != 0 && port.value != 0)
		receive_server_answer(packet, address, port.value, data, size);
	else if ((type == k_message_invitation && address.value == 0 && port.value == 0) || (type == k_message_invited && address.value != 0 && port.value != 0))
		receive_invitation(packet, address, port.value, data, size);
	else if (type == k_message_answer_direct && address.value != 0 && port.value != 0)
		receive_direct_answer(packet, address, port.value, data, size);
	else if (address.value != 0 && port.value != 0)
	{
		if (type == k_message_probe)
			listener_receive_probe(packet, address, port.value, data, size);
		else if (type == k_message_probe_answer)
			probe_receive_answer(packet, address, port.value, data, size);
	}
}

// Sends a console the request for a channel, or the answer, by the state of the channel. If a first request through the internet
// stayed without answer, the server also passes on an invitation, unless `without_invitation` is set or the other console is
// behind the same router. Nothing is sent without memory, nor through the internet before the logon is done; channel_timed_out
// tries again.
// @retail 0x3d3286
void c_stack::channel_ask_console(s_channel *channel, long without_invitation)
{
	if (channel->is_online && logon_state < k_logon_done)
		return;
	dword size = sizeof(s_key_message) + k_digest_attribute_size;
	if (!channel->is_online)
		size += k_number_attribute_size;
	s_packet *packet = packet_allocate(k_open_message_tag, k_packet_from_heap | k_packet_udp, size + k_index_size, 0, 0, 0);
	if (packet == 0)
		return;
	s_open_packet *open = (s_open_packet *)packet->data;
	ip_begin_header(packet, 0, k_protocol_udp);
	if (channel->is_online)
	{
		open->ip.source = address;
		open->udp.source = port;
		// where to: the address that a message has come from before, or the console behind the same router as we, or its public address
		if (channel->remote_address.value != 0)
		{
			open->ip.destination = channel->remote_address;
			open->udp.destination = channel->remote_port;
		}
		else if (channel->console.online_address == server->outside.address)
		{
			open->ip.destination.value = channel->console.address;
			open->udp.destination = k_channel_port;
		}
		else
		{
			open->ip.destination.value = channel->console.online_address;
			open->udp.destination = channel->console.online_port;
		}
		if (channel->state == k_channel_connecting && channel->tries < parameters.connect_tries
			&& channel->console.online_address != server->outside.address && !without_invitation)
		{
			// the first try had no answer: asks through the server for a packet from the other side
			s_invite_message invite;
			s_security_key *key = channel->key;
			invite.type = k_message_invitation;
			invite.size = sizeof(invite);
			invite.unused_4 = 0;
			invite.key_id = key->id;
			invite.index = channel->address;
			invite.nonce = channel->nonce;
			invite.address = server->outside.address;
			invite.port = *online_port(server);
			invite.flags = k_invite_channel;
			hmac_digest(key->key, k_key_size, &invite, k_invite_signed_size, &invite + 1, 0, invite.digest, sizeof(invite.digest));
			channel_send_message(server, k_message_pass_on, channel->console.online_id, sizeof(channel->console.online_id), &invite, invite.size);
		}
	}
	else
	{
		packet->flags |= k_packet_has_ethernet;
		s_ethernet_header *ethernet = (s_ethernet_header *)packet->ethernet_header();
		ethernet->destination = channel->console.mac;
		ethernet->source = mac;
		ethernet->type = k_ethernet_ip;
		open->ip.source.value = k_address_no_ip;
		open->ip.destination.value = k_address_no_ip;
		open->udp.source = k_channel_port;
		open->udp.destination = k_channel_port;
	}
	// the message: both addresses are encrypted, everything is signed. On the local network our public number of the key exchange goes with it.
	// The console that has asked is first in `consoles`
	open->udp.index = 0;
	s_key_message *message = (s_key_message *)(open + 1);
	s_security_key *key = channel->key;
	memset(message, 0, sizeof(*message));
	message->unused_4 = 0;
	message->size = sizeof(*message);
	message->key_id = key->id;
	message->time = system_time.QuadPart;
	system_time.QuadPart++;
	if (channel->state == k_channel_connecting)
	{
		message->type = k_message_ask_console;
		message->index = channel->address;
		message->nonce = channel->nonce;
		get_own_address(&message->consoles[0]);
		message->consoles[1] = channel->console;
	}
	else
	{
		message->type = k_message_answer_console;
		message->index = channel->remote_index;
		message->remote_index = channel->address;
		message->nonce = channel->nonce;
		message->answer_nonce = channel->answer_nonce;
		message->consoles[0] = channel->console;
		get_own_address(&message->consoles[1]);
	}
	random_bytes(&message->vector, sizeof(message->vector));
	cipher_run(1, key->cipher_key, sizeof(key->cipher_key), &message->vector, message->consoles, sizeof(message->consoles));
	// the digest stands after this part: the public number or, through the internet, the message itself
	s_attribute *last_part = (s_attribute *)((byte *)message + message->size);
	if (channel->is_online)
		last_part = (s_attribute *)message;
	else
	{
		last_part->type = k_attribute_number;
		last_part->size = k_number_attribute_size;
		memcpy(last_part + 1, key->public_number, sizeof(key->public_number));
	}
	s_attribute *digest = (s_attribute *)((byte *)last_part + last_part->size);
	digest->type = k_attribute_digest;
	digest->size = k_digest_attribute_size;
	hmac_digest(key->key, k_key_size, message, (byte *)digest - (byte *)message, 0, 0, digest + 1, k_digest_size);
	ip_send(packet, 0);
}

// Takes the request of another console for a channel, or its answer to ours, and checks it; a bad message is ignored. For a
// request it finds or makes the channel, makes the keys, and sends the answer; if the channel is answering this same request
// already, the keys stay. After an answer it makes the keys and opens the channel; if the channel is open already and the other
// side's nonce is still the same, the keys stay.
// @retail 0x3d430a
void c_stack::receive_console_message(s_packet *packet, s_ip_address address, word port, void *data, dword size)
{
	s_key_message *message = (s_key_message *)data;
	if (message->size < sizeof(*message))
		return;
	const byte *id = (const byte *)&message->key_id;
	byte key_kind = KEY_KIND(id);
	if (KEY_KIND(id) == k_key_online && server == 0)
		return;
	s_channel *channel = 0;
	s_security_key *key;
	// a request names the key, by its id, and an answer our channel, by its made-up address
	if (message->type == k_message_ask_console)
	{
		key = key_find(&message->key_id);
		if (key == 0)
			return;
		if (!is_index(message->index))
			return;
	}
	else
	{
		channel = channel_find(message->index);
		if (channel == 0 || address.value == 0 || port == 0 || !(channel->flags & (k_channel_local | k_channel_online)))
			return;
		if (message->time <= channel->peer.time)
			return;
		if (channel->state != k_channel_connecting && channel->state != k_channel_open)
			return;
		if (memcmp(&channel->nonce, &message->nonce, sizeof(channel->nonce)) != 0)
			return;
		key = channel->key;
		if (memcmp(key, id, sizeof(s_block8)) != 0)
			return;
		if (!is_index(message->remote_index))
			return;
	}
	// the public number of the other side, and the digest
	const s_attribute *public_number = 0;
	if (key_kind != k_key_online)
	{
		public_number = find_attribute((const s_attribute *)message, size, k_attribute_number);
		if (public_number == 0 || public_number->size != k_number_attribute_size)
			return;
		if (is_weak_number((const byte *)(public_number + 1)))
			return;
	}
	const s_attribute *digest = find_attribute((const s_attribute *)message, size, k_attribute_digest);
	if (digest == 0 || digest->size != k_digest_attribute_size)
		return;
	if ((dword)((const byte *)digest - (const byte *)message + digest->size) != size)
		return;
	const byte *hash_key = key->key;
	if (!hmac_is_right(hash_key, k_key_size, message, (const byte *)digest - (const byte *)message, 0, 0, digest + 1, k_digest_size))
		return;
	// The message must be for this console. On the local network it must also come from the hardware address that it names; through the
	// internet its sender is not compared, but the addresses that it names must be possible ones
	const s_console_address *first = &message->consoles[0];    // the one that has asked
	cipher_run(0, key->cipher_key, sizeof(key->cipher_key), &message->vector, message->consoles, sizeof(message->consoles));
	s_console_address own;
	get_own_address(&own);
	const s_console_address *mine = message->type == k_message_ask_console ? &message->consoles[1] : first;
	if (memcmp(&own, mine, sizeof(own)) != 0)
	{
		if (KEY_KIND(id))
			return;
		if (memcmp(&own.mac, &mine->mac, sizeof(own.mac)) != 0)
			return;
	}
	const s_console_address *other = message->type == k_message_ask_console ? first : &message->consoles[1];
	if (!KEY_KIND(id))
	{
		s_ethernet_header *ethernet = (s_ethernet_header *)packet->ethernet_header();
		if (memcmp(&ethernet->source, &other->mac, sizeof(other->mac)) != 0)
			return;
	}
	if (KEY_KIND(id) == k_key_online)
	{
		if (!s_ip_address(other->address).is_host() || !s_ip_address(other->online_address).is_host() || other->online_port == 0)
			return;
	}
	if (message->type == k_message_ask_console)
	{
		// a request. A channel to this console that is new, still connecting, or already answering this same request is used again;
		// any other one is closed, and a new one takes its place
		s_channel *channel = channel_find_console(first, id);
		if (channel != 0)
		{
			if (message->time <= channel->peer.time)
				return;
			if (channel->state == k_channel_connecting)
			{
				// both ask at the same time: the request of the higher hardware address counts, so ours if that is higher
				int order = memcmp(&mac, &message->consoles[0].mac, sizeof(mac));
				if (order > 0)
					return;
			}
			if (channel->state != k_channel_new && channel->state != k_channel_connecting
				&& (channel->state != k_channel_answering || memcmp(&channel->nonce, &message->nonce, sizeof(channel->nonce)) != 0))
			{
				channel->flags |= k_channel_closing;
				channel_close(channel, k_close_by_stack);
			}
			if (channel->state == k_channel_closed)
			{
				channel_free(channel, k_close_by_stack);
				channel = 0;
			}
		}
		if (channel == 0)
		{
			channel = channel_new_console(&message->consoles[0], key);
			if (channel == 0)
				return;
		}
		if (channel->state != k_channel_answering)
		{
			channel->state = k_channel_answering;
			channel->tries = tries_of(this, channel);
			channel->remote_index = message->index;
			channel_reset_times(channel);
			channel->nonce = message->nonce;
			random_bytes(&channel->answer_nonce, sizeof(channel->answer_nonce));
			channel_derive_keys(channel, &own, hash_key, k_key_size, key->private_number, key->public_number,
				public_number != 0 ? (const byte *)(public_number + 1) : 0, 0);
			start_channel_timer(this, channel);
		}
		channel->peer.time = message->time;
		if (channel->is_online && address.value != 0 && port != 0)
		{
			channel->remote_address = address;
			channel->remote_port = (word)(dword &)port;    // read as a whole dword: only this gives the code of the original (docs/STEERED.md)
		}
		channel_ask_console(channel, 0);
	}
	else
	{
		// an answer: the channel is open
		channel->peer.time = message->time;
		if (channel->is_online)
		{
			channel->remote_address = address;
			channel->remote_port = port;
		}
		if (channel->state != k_channel_open || memcmp(&channel->answer_nonce, &message->answer_nonce, sizeof(channel->answer_nonce)) != 0)
		{
			channel->answer_nonce = message->answer_nonce;
			channel->remote_index = message->remote_index;
			channel_derive_keys(channel, &own, hash_key, k_key_size, key->private_number, key->public_number,
				public_number != 0 ? (const byte *)(public_number + 1) : 0, 1);
			timer_set(&channel->timer, k_never);
		}
		channel_opened(channel, 1);
	}
}

// Takes an invitation that the server has passed on, or the answer of a console to ours; a bad one is ignored. An invitation is
// sent back directly, if there is memory: that packet lets those of the other console through our router. After an answer for a
// channel, the request goes out again, now to the address that the answer comes from; an answer for a probe goes to
// probe_receive_invitation.
// @retail 0x3d37e6
void c_stack::receive_invitation(s_packet *packet, s_ip_address address, word port, void *data, dword size)
{
	s_invite_message *invite = (s_invite_message *)data;
	word invite_size = invite->size;
	if (invite_size < sizeof(*invite))
		return;
	if (invite->type == k_message_invited && (invite->flags & k_invite_probe))
	{
		probe_receive_invitation(packet, address, port, data, size);
		return;
	}
	// only from somebody who has the same key
	s_security_key *key = key_find(&invite->key_id);
	if (key == 0)
		return;
	const byte *hash_key = key->key;
	if (!hmac_is_right(hash_key, k_key_size, invite, k_invite_signed_size, invite + 1, invite_size - sizeof(*invite), invite->digest, sizeof(invite->digest)))
		return;
	word type = invite->type;
	if (type == k_message_invitation)
	{
		// a console wants a channel, or to measure us: with this packet to it our router lets its packets in
		s_packet *answer = packet_allocate(k_open_message_tag, k_packet_from_heap | k_packet_udp, invite->size + k_index_size, 0, 0, 0);
		if (answer == 0)
			return;
		answer->ethernet_header();    // the result is not used
		s_ip_header *ip = (s_ip_header *)answer->data;
		s_secure_header *udp = (s_secure_header *)(ip + 1);
		s_invite_message *message = (s_invite_message *)(udp + 1);
		ip_begin_header(answer, *(s_ip_address *)&invite->address, k_protocol_udp);
		ip->source = this->address;
		udp->index = 0;
		s_port own = this->port;
		answer->set_ports(own, *(s_port *)&invite->port);
		memcpy(message, invite, invite->size);
		message->unused_4 = 0;
		message->type = k_message_invited;
		hmac_digest(hash_key, k_key_size, message, k_invite_signed_size, message + 1, message->size - sizeof(*message), message->digest,
			sizeof(message->digest));
		ip_send(answer, 0);
	}
	else if (type == k_message_invited && (invite->flags & k_invite_channel))
	{
		// the answer to our invitation
		s_channel *channel = channel_find(invite->index);
		if (channel != 0 && channel->state == k_channel_connecting && channel->is_online
			&& memcmp(&channel->nonce, &invite->nonce, sizeof(channel->nonce)) == 0)
		{
			channel->remote_address = address;
			channel->remote_port = port;
			channel_ask_console(channel, 1);
		}
	}
}

// Finds what a server answers to our ticket, which must be the last part of the message. Returns 0 if it is missing or not the last.
__forceinline const s_attribute *find_ticket_answer(const s_attribute *message, dword size)
{
	const s_attribute *ticket = find_attribute(message, size, k_attribute_ticket_answer);
	if (ticket == 0)
		return 0;
	if ((const byte *)ticket - (const byte *)message + ticket->size != size)
		return 0;
	return ticket;
}

// Sends a server of the online service the request for a channel, with a ticket from the online library. Without a ticket or
// memory nothing is sent; channel_timed_out tries again.
// @retail 0x3d25bb
void c_stack::channel_ask_server(s_channel *channel)
{
	s_service_session *session = service_session(channel->service_id);
	if (session == 0)
		return;
	const byte *session_key = session->key;
	const byte *public_number = session->public_number;
	dword expected = session->ticket_size + sizeof(s_attribute);
	dword user_bits = session->user_bits;
	dword total = expected + sizeof(s_server_request);
	dword padding = filler_size(total);
	s_packet *packet = packet_allocate(k_open_message_tag, k_packet_from_heap | k_packet_udp, padding + total + k_index_size, 0, 0, 0);
	if (packet == 0)
		return;
	s_open_packet *open = (s_open_packet *)packet->data;
	s_server_request *request = (s_server_request *)(open + 1);
	fill_headers(this, channel, packet, open);
	// the request: who asks, our public number, and the ticket with a digest over all in front of it
	request->header.type = k_message_ask_server;
	request->header.size = sizeof(*request) - sizeof(request->public_number_header) - sizeof(request->public_number);
	request->unused_4 = 0;
	request->for_logon = 0;
	if (server == channel)
		request->for_logon = 1;
	request->index = channel->address;
	request->user_bits = user_bits;
	request->nonce = channel->nonce;
	s_attribute *public_number_header = &request->public_number_header;
	public_number_header->type = k_attribute_number;
	public_number_header->size = k_number_attribute_size;
	memcpy(request->public_number, public_number, sizeof(request->public_number));
	s_attribute *attribute = (s_attribute *)(request + 1);
	byte digest[k_digest_size];
	XcHMAC_2d6f96(session_key, k_key_size, request, (byte *)attribute - (byte *)request, 0, 0, digest);
	send_with_ticket(this, packet, channel, attribute, digest, expected, padding);
}

// Checks the answer of a server of the online service, makes the keys and opens the channel; a bad answer does not open it. The last check
// needs the keys: they are in the channel then, and stay there if it fails. If it is the server of the logon, the logon is done, too, unless
// the answer has a challenge: then poll_logon has to answer that, and the channel opens with the first packet that the server sends through
// it. A challenge with an impossible size counts as none.
// @retail 0x3d480f
void c_stack::receive_server_answer(s_packet *packet, s_ip_address address, word port, void *data, dword size)
{
	s_server_answer *message = (s_server_answer *)data;
	if (message->header.size < sizeof(*message))
		return;
	// does it belong to what we have sent?
	s_channel *channel = channel_find(message->index);
	if (channel == 0 || !channel->is_server || channel->state != k_channel_connecting)
		return;
	if (memcmp(&channel->nonce, &message->nonce, sizeof(channel->nonce)) != 0)
		return;
	if (!is_index(message->remote_index))
		return;
	// the public number of the server, and what answers our ticket, which must be the last part
	const s_attribute *attribute = find_attribute(&message->header, size, k_attribute_number);
	if (attribute == 0 || attribute->size != k_number_attribute_size)
		return;
	const byte *public_number = (const byte *)(attribute + 1);
	if (is_weak_number(public_number))
		return;
	const s_attribute *ticket = find_ticket_answer(&message->header, size);
	if (ticket == 0)
		return;
	s_service_session *session = service_session(channel->service_id);
	if (session == 0)
		return;
	if (!is_good_answer(this, channel, session, message, ticket))
		return;
	const byte *session_key = session->key;
	// the message is good: makes the keys, with which the rest of it can be read
	if (!set_cipher(channel, message->flags))
		return;
	channel->answer_nonce = message->answer_nonce;
	// `volatile` for the compiler: the original loads `session` twice (docs/STEERED.md)
	channel_derive_keys(channel, 0, session_key, k_key_size,
		((s_service_session *volatile &)session)->private_number, session->public_number, public_number, 1);
	cipher_run(0, channel->receive.cipher_key, k_triple_des_key_size, &channel->answer_nonce, message->online_id,
		sizeof(*message) - OFFSET_OF(s_server_answer, online_id));
	if (message->zero != 0)
		return;
	channel->remote_index = message->remote_index;
	// through a pointer of its own only for the compiler (docs/STEERED.md)
	struct s_times { dword receive, send, keep_alive, keep_alive_delay, lost_delay; } *times = (s_times *)&channel->receive_time;
	times->keep_alive_delay = SECONDS(message->keep_alive_delay);
	times->lost_delay = SECONDS(message->lost_delay);
	memcpy(channel->outside.online_id, message->online_id, sizeof(channel->outside.online_id));
	channel->outside.address = message->address;
	channel->outside.port = message->port;
	timer_set(&channel->timer, k_never);
	if (channel == server)
	{
		// the server of the logon: it wants an answer to a challenge, whose size must be whole blocks of the cipher; or all is done
		const s_attribute *sent_challenge = find_attribute(&message->header, size, k_attribute_challenge);
		if (sent_challenge != 0 && sent_challenge->size >= k_challenge_code && sent_challenge->size <= k_challenge_code_end
			&& (sent_challenge->size - sizeof(*sent_challenge)) % sizeof(s_block8) == 0)
		{
			cipher_run(0, channel->receive.cipher_key, k_triple_des_key_size, &channel->answer_nonce,
				(void *)(sent_challenge + 1), sent_challenge->size - sizeof(*sent_challenge));
			memcpy(challenge, sent_challenge, sent_challenge->size);
			memset((byte *)challenge + k_challenge_code_end, 0, OFFSET_OF(s_challenge, status) - k_challenge_code_end);
			logon_state = k_logon_challenged;
			channel->state = k_channel_challenged;
		}
		else
			logon_state = k_logon_done;
		KeSetEvent((KEVENT *)logon_event, 1, 0);
	}
	if (channel->state != k_channel_challenged)
		channel_opened(channel, 1);
}

// Sends a server whose key the program knows the request for a channel, with a ticket from the online library. Without a ticket
// or memory nothing is sent; channel_timed_out tries again.
// @retail 0x3d23ec
void c_stack::channel_ask_direct(s_channel *channel)
{
	s_service_session *session = service_session(channel->service_id);
	if (session == 0)
		return;
	dword expected = session->ticket_size + sizeof(s_attribute);
	dword user_bits = session->user_bits;
	dword total = expected + sizeof(s_direct_request);
	dword padding = filler_size(total);
	s_packet *packet = packet_allocate(k_open_message_tag, k_packet_from_heap | k_packet_udp, padding + total + k_index_size, 0, 0, 0);
	if (packet == 0)
		return;
	s_open_packet *open = (s_open_packet *)packet->data;
	s_direct_request *request = (s_direct_request *)(open + 1);
	fill_headers(this, channel, packet, open);
	request->header.type = k_message_ask_direct;
	request->header.size = sizeof(*request);
	request->unused_4 = 0;
	request->unused_6 = 0;
	request->key_id = channel->direct_key->id;
	request->index = channel->address;
	request->user_bits = user_bits;
	request->nonce = channel->nonce;
	s_attribute *attribute = (s_attribute *)(request + 1);
	byte digest[k_digest_size];
	XcHMAC_2d6f96(session->key, k_key_size, request, (byte *)attribute - (byte *)request, 0, 0, digest);
	send_with_ticket(this, packet, channel, attribute, digest, expected, padding);
}

// Checks the answer of a server whose key the program knows, makes the keys and opens the channel; a bad answer is ignored.
// @retail 0x3d4b08
void c_stack::receive_direct_answer(s_packet *packet, s_ip_address address, word port, void *data, dword size)
{
	// the checks are those of receive_server_answer, but no public number comes with this one
	s_direct_answer *message = (s_direct_answer *)data;
	if (message->header.size < sizeof(*message))
		return;
	s_channel *channel = channel_find(message->index);
	if (channel == 0 || !(channel->flags & k_channel_direct) || channel->state != k_channel_connecting)
		return;
	if (memcmp(&channel->nonce, &message->nonce, sizeof(channel->nonce)) != 0)
		return;
	if (!is_index(message->remote_index))
		return;
	const s_attribute *ticket = find_ticket_answer(&message->header, size);
	if (ticket == 0)
		return;
	s_service_session *session = service_session(channel->service_id);
	if (ticket->type != k_attribute_ticket_answer || session == 0)    // the type is always right: find_attribute looks for it
		return;
	if (!is_good_answer(this, channel, session, message, ticket))
		return;
	const byte *key = session->key;
	if (!set_cipher(channel, message->flags))
		return;
	channel->answer_nonce = message->answer_nonce;
	// the keys come from the one that the program knows and that of the ticket
	channel_derive_direct_keys(channel, channel->direct_key->key, k_key_size, (byte *)key, k_key_size, 1);
	channel->remote_index = message->remote_index;
	channel->keep_alive_delay = SECONDS(message->keep_alive_delay);
	channel->lost_delay = SECONDS(message->lost_delay);
	memset(channel->outside.online_id, 0, sizeof(channel->outside.online_id));
	channel->outside.address = 0;
	channel->outside.port = 0;
	timer_set(&channel->timer, k_never);
	channel_opened(channel, 1);
}
