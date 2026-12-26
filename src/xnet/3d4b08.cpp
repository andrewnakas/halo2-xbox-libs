// Network library: finding or making the association for an address, the messages that arrive inside and outside of
// an channel, decoding of protected packets, receiving of UDP and IP packets, reassembly; start and stop of the
// network chip.
// @flags /O1 /Oi
#include "xnet.h"

struct s_attribute { word type; word size; };   // size with this header

#pragma pack(push, 2)
struct s_ticket_message           // 0x24 bytes, attributes follow; the answer of a server
{
	s_attribute header;
	word field_4;
	word flags;                   // 0x6: 1 = short cipher keys, 2 = long ones
	dword index;                  // 0x8: our association
	dword remote_index;           // 0xc
	s_block8 nonce;               // 0x10
	s_block8 remote_nonce;        // 0x18
	word lost_delay;              // 0x20: in seconds
	word keep_alive_delay;        // 0x22
};
#pragma pack(pop)

struct s_logon_event { s_attribute header; dword value; };
struct s_nonce_message { s_attribute header; s_block8 nonce; };
struct s_wrapped_message { s_attribute header; byte unknown_04[0x14]; };
struct s_presence { s_block8 id; dword data[1]; };

// 32 bits of zeros and a type: outside of an association
struct s_secure_header
{
	word source;
	word destination;
	word size;                    // 0x4
	word checksum;                // 0x6
	dword index;                  // 0x8: the low byte says how the rest looks like
};

// returns the new flags
__forceinline dword set_type(s_packet *packet, dword type)
{
	dword flags = (packet->flags & ~7) | type;
	packet->flags = flags;
	return flags;
}

#define NETWORK_ORDER(value) ((word)((value) << 8 | (value) >> 8))

__forceinline word network_order(word value) { return _byteswap_ushort(value); }

void c_stack::function_3d4b08(s_packet *packet, s_ip_address address, word port, void *data, dword size)
{
	s_ticket_message *message = (s_ticket_message *)data;
	if (message->header.size < sizeof(*message))
		return;
	s_channel *channel = function_3d14be(message->index);
	if (channel == 0 || !(channel->flags & _channel_direct) || channel->state != _channel_connecting)
		return;
	if (memcmp(&channel->nonce, &message->nonce, 8) != 0)
		return;
	dword remote_index = message->remote_index;
	if ((remote_index & 0xffffff00) == 0 || (byte)remote_index != 0)
		return;
	const s_attribute *ticket = function_3d00b4(&message->header, size, 0x5883);
	if (ticket == 0)
		return;
	if ((const byte *)ticket - (const byte *)message + ticket->size != size)
		return;
	s_client_session *user = client != 0 ? client->function_3a3a09(channel->client_id) : 0;
	if (ticket->type != 0x5883 || user == 0)
		return;
	byte digest_key[20];
	if (!client->function_3a3a35(channel->client_id, channel->server.times, channel->server.count < 8 ? channel->server.count : 8,
		digest_key, sizeof(digest_key), ticket + 1, ticket->size - 4))
		return;
	const byte *key = user->key;
	if (!function_3d0043(key, 16, message, (const byte *)ticket - (const byte *)message, 0, 0, digest_key, sizeof(digest_key)))
		return;
	if (message->flags & 1)
	{
		channel->send_key_size = 8;
		channel->receive_key_size = 8;
	}
	else if (message->flags & 2)
	{
		channel->send_key_size = 24;
		channel->receive_key_size = 24;
	}
	else
		return;
	channel->remote_nonce = message->remote_nonce;
	function_3d0bd8(channel, channel->ticket_id + 1, 16, key, 16, 1);
	channel->remote_index = message->remote_index;
	channel->keep_alive_delay = message->keep_alive_delay * 5;
	channel->lost_delay = message->lost_delay * 5;
	memset(channel->outside.online_id, 0, sizeof(channel->outside.online_id));
	channel->outside.address = 0;
	channel->outside.port = 0;
	function_3cfefc(&channel->timer, 0xffffffff);
	function_3d42b5(channel, 1);
}

long c_stack::function_3d4cf3(long address_, long id_, long out_)
{
	const s_console_address *address = (const s_console_address *)address_;
	const byte *id = (const byte *)id_;
	dword *out = (dword *)out_;
	if (memcmp(mac.bytes, address->mac.bytes, 6) == 0)
	{
		*out = 0x100007f;
		return 0;
	}
	if ((*id & 0xe0) == 0x80 && address->online_address == 0)
		return k_error_invalid;
	long error;
	s_irql irql;
	irql.raise();
	s_security_key *key = (s_security_key *)function_3d0abc(id);
	if (key == 0)
		error = k_error_invalid;
	else
	{
		s_channel *channel = function_3d137b(address, id);
		s_block8 time = { 0 };
		if (channel != 0)
		{
			time = *(s_block8 *)&channel->peer.time;
			if ((channel->flags & _channel_online) && memcmp(&channel->console, address, sizeof(*address)) != 0)
				function_3d2a9b(channel, 0);
			if (channel->state == _channel_closed)
			{
				function_3d2b81(channel, 0);
				channel = 0;
			}
		}
		if (channel == 0)
		{
			channel = function_3d4191(address, key);
			if (channel == 0)
			{
				error = 0x2776;
				goto done;
			}
			*(s_block8 *)&channel->peer.time = time;
		}
		*out = channel->address;
		error = 0;
	}
done:
	irql.lower();
	return error;
}

long c_stack::function_3d4e14(long address, long user_id, long out)
{
	if (!((s_ip_address *)&address)->function_3d0846() || address == this->address.value)
		return k_error_invalid;
	long error;
	s_irql irql;
	irql.raise();
	s_client_session *user = client != 0 ? client->function_3a3a09(user_id) : 0;
	if (user != 0)
	{
		s_channel *channel = function_3d13d1(*(s_ip_address *)&address, user_id, user);
		if (channel == 0)
			channel = function_3d41fe(address, user_id);
		if (channel == 0)
			error = 0x2776;
		else
		{
			channel->flags |= _channel_bit_10;
			*(dword *)out = channel->address;
			error = 0;
		}
	irql.lower();
	return error;
	}
	else
	{
	error = k_error_invalid;
	irql.lower();
	return error;
	}
}

long c_stack::function_3d4ea9(long console_, long user_id, long id_, long out)
{
	const s_console_address *console = (const s_console_address *)console_;
	const byte *id = (const byte *)id_;
	s_ip_address address = console->online_address;
	if (!address.function_3d0846() || address.value == this->address.value || (*id & 0xe0) != 0xe0 || console->address != 0)
		return k_error_invalid;
	long error;
	s_irql irql;
	irql.raise();
	s_security_key *key = (s_security_key *)function_3d0abc(id);
	if (key == 0)
		error = k_error_invalid;
	else
	{
		s_client_session *user = client != 0 ? client->function_3a3a09(user_id) : 0;
		if (user == 0)
			error = k_error_invalid;
		else
		{
			s_channel *channel = function_3d1446((const s_server_address *)console, user_id, user);
			if (channel == 0)
				channel = function_3d423e((const s_server_address *)console, user_id, &key->id);
			if (channel == 0)
				error = 0x2776;
			else
			{
				channel->flags |= _channel_bit_10;
				*(dword *)out = channel->address;
				error = 0;
			}
		}
	}
	irql.lower();
	return error;
}

void c_stack::function_3d4f6e(s_packet *packet, s_ip_address address, s_port port, void *data, dword size)
{
	if (size < 4)
		return;
	const s_attribute *message = (const s_attribute *)data;
	if (!function_3d007c(message, size))
		return;
	word type = message->type;
	if (type == 0x5800 || type == 0x5801)
		function_3d430a(packet, address, port.value, data, size);
	else if (type == 0x5803 && address.value != 0 && port.value != 0)
		function_3d480f(packet, address, port.value, data, size);
	else if ((type == 0x5804 && address.value == 0 && port.value == 0) || (type == 0x5805 && address.value != 0 && port.value != 0))
		function_3d37e6(packet, address, port.value, data, size);
	else if (type == 0x5809 && address.value != 0 && port.value != 0)
		function_3d4b08(packet, address, port.value, data, size);
	else if (address.value != 0 && port.value != 0)
	{
		if (type == 0x5806)
			function_3d7f2e(packet, address, port.value, data, size);
		else if (type == 0x5807)
			function_3d87e6(packet, address, port.value, data, size);
	}
}

void c_stack::function_3d5076(s_packet *packet, s_channel *channel, dword sequence, void *data, dword size)
{
	if (size < 4)
		return;
	const s_attribute *message = (const s_attribute *)data;
	if (size != message->size)
		return;
	if (message->type == 0x5300)
	{
		if (size != 8)
			return;
		channel->flags |= _channel_closing;
		function_3d2a9b(channel, 0);
		if (channel == server)
			field_d0c = ((const s_logon_event *)message)->value;
	}
	else if (message->type == 0x5301)
		;
	else if (message->type == 0x5309)
	{
		if (size < 8 || (size & 3))
			return;
		if (channel != server)
			return;
		if (changes_sent > 0 && ((const s_logon_event *)message)->value >= changes_sent)
		{
			changes_sent = 0;
			any_change = 0;
		}
		const dword *p = (const dword *)(message + 2);
		size -= 8;
		if (size != 0)
			field_d08 = sequence;
		const dword *end = (const dword *)((const byte *)p + size);
		while (size > 0)
		{
			if (size < 8)
				return;
			s_block8 id = *(const s_block8 *)p;
			const dword *start = p + 2;
			dword count = 0;
			size -= 8;
			for (p = start; p < end;)
			{
				if (*p == 0)
				{
					p++;
					break;
				}
				dword part = (*p & 3) + 1;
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
				for (s_service *service = services; service < services + 4; service++)
					if (*(const qword *)&service->id == *(const qword *)&id)
					{
						function_3d1a9b(service - services, (long)start, count);
						break;
					}
			}
		}
	}
	else if (message->type == 0x5304)
	{
		if (size < 24 || channel != server)
			return;
		function_3d4f6e(packet, 0, 0, (byte *)data + 24, size - 24);
	}
	else if (message->type == 0x5308)
		function_3d8bc0(packet, channel, data, size);
	else if (message->type == 0x5306)
	{
		if (size != 12 || channel->state != _channel_renewing)
			return;
		const s_block8 *id = channel->server.times;
		for (dword i = 0; i < (channel->server.count < 8 ? channel->server.count : 8); i++, id++)
			if (((const s_nonce_message *)message)->nonce.low == id->low && ((const s_nonce_message *)message)->nonce.high == id->high)
			{
				channel->state = 7;
				function_3cfefc(&channel->timer, 0xffffffff);
				function_3d192c();
				return;
			}
	}
	else if (message->type == 0x530c)
	{
		if (probe_state == 4)
			probe_state = 1;
	}
}

struct s_certificate { byte unknown_00[8]; dword title; byte unknown_0c[0xac - 0xc]; dword version; };
#define CERTIFICATE (*(const s_certificate **)0x10118)

void c_stack::function_3d52d8(s_packet *packet, s_ip_header *ip, s_udp_header *udp, dword size)
{
	s_secure_header *header = (s_secure_header *)udp;
	if (ip->source.value == 0 || size < 12)
		return;
	size -= 12;
	if (header->index == 0)
	{
		if (!(packet->flags & 0x3000000))
			function_3d4f6e(packet, ip->source, *(const s_port *)&header->source, header + 1, size);
		return;
	}
	dword packet_flags = set_type(packet, 4);
	dword index = header->index & 0xffffff00;
	if (size < 12)
		return;
	s_channel *channel = 0;
	long broadcast = ip->destination.value == 0xffffffff;
	dword distance = 0;
	s_trailer *trailer = (s_trailer *)(packet->data + packet->size - 12);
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
		cipher_key_size = 24;
		sequence |= sequence << 16;
	}
	else
	{
		channel = function_3d14be(index);
		if (channel == 0 || channel->state < _channel_answering)
			return;
		if (sequence < (word)channel->field_c)
			sequence += 0x10000;
		sequence += channel->field_c & 0xffff0000;
		distance = sequence - channel->field_c;
		if (distance > 0x1000)
			return;
		if (distance < 32 && (channel->field_10 & (1 << distance)))
			return;
		hash_key = channel->receive.hash_key;
		cipher_key = channel->receive.cipher_key;
		cipher_key_size = channel->receive_key_size;
		vector = &channel->receive.vector;
	}
	dword sequence_high = sequence >> 16;
	packet->field_6 = (word)sequence_high;
	byte code = (byte)header->index;
	byte type = code & 0x1f;
	if (type > 15)
		return;
	dword padding = code >> 5;
	dword length = size;
	dword common = 0;
	dword ports = 0;
	dword extra = 0;
	dword rest = 0;
	dword flags = padding << 4;
	if (type == 0)
	{
		flags |= 4;
		length -= 12;
	}
	else
	{
		ports = (type - 1) % 3;
		type -= (byte)ports;
		flags |= ports << 16;
		extra = ports * 2;
		if (type == 1)
		{
			flags |= 5;
			extra += 12;
		}
		common = padding < extra ? padding : extra;
		if (length < extra - common + padding + 12)
			return;
		length = common - extra + length - 12;
		if (type == 4)
			flags |= 6;
		else if (type >= 7)
		{
			flags |= 7;
			if (type == 7)
			{
				dword units = ((byte *)trailer)[-1];
				flags |= (units << 8) | 0x80;
				length = units * 8;
				if (size < extra - common + length + 13)
					return;
				rest = common - extra - length + size - 12;
			}
			else if (type == 10)
			{
				rest = length;
				length = 0;
			}
		}
	}
	if ((length & 7) || length < padding)
		return;
	dword more = extra - common + rest;
	if (size != more + length + 12)
		return;
	packet->flags = packet_flags | flags;
	if (broadcast && rest - ((flags >> 7) & 1) != 8)
		return;
	byte digest[10];
	memcpy(digest, trailer->digest, sizeof(digest));
	trailer->signed_part.sequence_high = (word)(sequence >> 16);
	trailer->signed_part.index = header->index;
	trailer->signed_part.zero = 0;
	if (!function_3d0043(hash_key, 16, payload + length, (extra - common + rest + 11) & ~3, payload, length, digest, sizeof(digest)))
	{
		if (broadcast)
		{
			const dword *title = (const dword *)(payload + length + (extra - common));
			if (*title++ == CERTIFICATE->title)
			{
				dword version = CERTIFICATE->version;
				if (*title < version)
					version_flags |= 1;
				else if (*title > version)
					version_flags |= 2;
			}
		}
		return;
	}
	if (length > 0)
	{
		s_block8 feedback;
		function_3d0ce2(vector, sequence, &feedback);
		function_3d0b83(0, cipher_key, cipher_key_size, &feedback, payload, length);
		if (padding > common)
		{
			const byte *p = payload + length - common;
			dword zeros = padding - common;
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
		if (distance < 32)
			channel->field_10 |= 1 << distance;
		else
		{
			if (distance >= 63)
				channel->field_10 = 0x80000000;
			else
				channel->field_10 = (channel->field_10 >> (distance - 31)) | 0x80000000;
			channel->field_c += distance - 31;
		}
		if (channel->state < 7)
		{
			if (channel->state == _channel_challenged)
			{
				function_3d42b5(channel, 0);
				logon_state = 6;
				KeSetEvent((KEVENT *)logon_event, 1, 0);
			}
			if (channel->flags & _channel_online)
			{
				channel->remote_address = ip->source;
				channel->remote_port = udp->source;
			}
			channel->state = 7;
			function_3cfefc(&channel->timer, 0xffffffff);
			function_3d428d(channel);
		}
		ip->source.value = channel->address;
		channel->receive_time = time;
	}
	if (type == 0)
	{
		function_3d5076(packet, channel, sequence, payload, length - padding);
		return;
	}
	s_port source, destination;
	if (ports == 0)
		source.value = destination.value = network_order(1000);
	else
	{
		const byte *p = payload + length - common;
		if (ports == 1)
		{
			source.value = network_order(p[0] + 1000);
			destination.value = network_order(p[1] + 1000);
		}
		else
		{
			source.value = ((const word *)p)[0];
			destination.value = ((const word *)p)[1];
		}
	}
	if (source.value == 0 || destination.value == 0)
		return;
	if (packet->has_stream())
	{
		// the part of the header behind the ports
		s_tcp_fields *tcp = (s_tcp_fields *)((byte *)trailer - 12);
		dword header_size = (tcp->offset >> 2) & 0x3c;
		if (header_size < sizeof(s_tcp_header) || header_size > length - padding + sizeof(s_tcp_header))
			return;
		header_size -= sizeof(s_tcp_header);
		function_3def9e(packet, ip, source, destination, tcp, payload + header_size, length - header_size - padding);
	}
	else
		function_3df8d3(packet, ip, source, destination, payload, length - padding, payload + length + extra - common, rest - ((flags >> 7) & 1));
}

__forceinline bool is_secure_port(word port, word own)
{
	return port == NETWORK_ORDER(3074) || port == own;
}

void c_stack::function_3d586b(s_packet *packet, s_ip_header *ip, s_udp_header *udp, dword size)
{
	if (size < 8)
		return;
	if (_byteswap_ushort(udp->size) != size || udp->destination == 0 || udp->source == 0)
		return;
	if (is_secure_port(udp->destination, this->port))
		function_3d52d8(packet, ip, udp, size);
	else if (ip->destination.value != 0x1000000)
	{
		if (!(packet->flags & 0x2000000))
		{
			if (udp->checksum != 0)
			{
				s_pseudo_header pseudo;
				pseudo.source = ip->source.value;
				pseudo.destination = ip->destination.value;
				pseudo.zero = 0;
				pseudo.protocol = 17;
				pseudo.size = udp->size;
				if (function_3dfe90(function_3dfe90(0, &pseudo, sizeof(pseudo)), udp, size) != 0xffff)
					return;
			}
			if (udp->destination == NETWORK_ORDER(68))
			{
				function_3db0f1(packet, udp, size - 8);
				return;
			}
			if (udp->destination == NETWORK_ORDER(1256))
			{
				function_3d6e80(packet, udp, size - 8);
				return;
			}
		}
		if (ip->source.value != 0)
		{
			s_port destination = udp->destination;
			s_port source = udp->source;
			function_3df8d3(packet, ip, source, destination, udp + 1, size - 8, 0, 0);
		}
	}
}

void c_stack::function_3d5991(s_packet *packet)
{
	if (packet->size < sizeof(s_ip_header))
		return;
	s_ip_header *ip = (s_ip_header *)packet->data;
	dword version = ip->version;
	dword size = _byteswap_ushort(ip->size);
	dword source = ip->source.value;
	dword destination = ip->destination.value;
	if ((version & 0xf0) != 0x40)
		return;
	dword header_size = (version & 0xf) * 4;
	if (header_size < sizeof(*ip) || header_size > size || size > packet->size)
		return;
	if ((packet->flags & 0x80000) && destination != address.value)
		return;
	packet->size = (word)size;
	if (header_size > sizeof(*ip))
		packet->flags = (packet->flags & 0xff0fffff) | (((header_size - sizeof(*ip)) & ~3) << 18);
	if (function_3dfe90(0, ip, header_size) != 0xffff)
		return;
	if (destination == 0)
		return;
	dword broadcast = (packet->flags >> 24) & 1;
	if (broadcast && destination != 0xffffffff)
		return;
	if (source == 0xffffffff)
		return;
	if (!(packet->flags & 0x2000000))
	{
		if ((byte)destination == 127 || (byte)source == 127)
			return;
		if (source == address.value && source != 0)
			return;
		if (!broadcast && destination != 0xffffffff && address.value != destination
			&& (ip->protocol != 17 || size < header_size + 8 || ((s_udp_header *)((byte *)ip + header_size))->destination != NETWORK_ORDER(68))
			&& (destination != 0x1000000 || ip->protocol != 17))
			return;
	}
	if (ip->fragment & _byteswap_ushort(0x3fff))
	{
		if (!(packet->flags & 0x3000000))
			function_3d5b66(packet, ip, header_size, size);
		return;
	}
	byte *data = (byte *)ip + header_size;
	size -= header_size;
	if (ip->protocol == 17)
	{
		packet->flags = (packet->flags & ~7) | 3;
		function_3d586b(packet, ip, (s_udp_header *)data, size);
	}
	else if (ip->protocol == 6)
	{
		packet->flags = (packet->flags & ~7) | 2;
		function_3d0f09(packet, ip, (s_tcp_header *)data, size);
	}
	else if (ip->protocol == 1)
		function_3dffcc(packet, ip, data, size);
}

struct s_reassembly               // 0x44 bytes in front of the packet's data
{
	byte packet[0x14];
	s_timer timer;                // 0x14
	dword source;                 // 0x24
	dword destination;            // 0x28
	dword id;                     // 0x2c: and the protocol
	dword header_size;            // 0x30
	dword size;                   // 0x34: known when the last part is there
	dword units;                  // 0x38: how many parts of 8 bytes are there
	dword unit_count;             // 0x3c
	dword highest;                // 0x40
	byte bits[1];                 // 0x44: one for each part
};

void c_stack::function_3d5b66(s_packet *packet, s_ip_header *ip, dword header_size, dword size)
{
	dword first = _byteswap_ushort(ip->fragment);
	long more = (first >> 13) & 1;
	s_packet *whole = reassemblies.head;
	first &= 0x1fff;
	dword id = (_byteswap_ushort(ip->id) << 16) | ip->protocol;
#define PART ((s_reassembly *)whole)
	for (; whole != 0; whole = whole->next)
		if (PART->id == id && PART->source == ip->source.value && PART->destination == ip->destination.value)
			break;
	if (whole == 0)
	{
		if (reassembly_count >= parameters.field_8)
			return;
		long most = parameters.field_9 * 256;
		dword header = ((most / 8 + 7) / 8 + 0x47) & ~3;
		whole = function_3d0732('lTEN', 0x40001, most, 0, header, &c_stack::function_3d0a25);
		if (whole == 0)
			return;
		PART->timer.initialize(&c_stack::function_3d0a59);
		PART->source = ip->source.value;
		PART->destination = ip->destination.value;
		PART->id = id;
		PART->header_size = 0;
		PART->size = 0;
		PART->units = 0;
		PART->unit_count = 0;
		PART->highest = 0;
		memset(PART->bits, 0, header - 0x44);
		function_3cfefc(&PART->timer, time + parameters.reassembly_seconds * 5);
		reassemblies.function_3cfe92(whole);
		reassembly_count++;
	}
	if (first == 0)
	{
		if (PART->header_size > 0)
		{
			if (PART->header_size != header_size)
				goto failed;
			return;
		}
		memcpy(whole->data + 0x3c - header_size, ip, header_size);
		PART->header_size = header_size;
	}
	size -= header_size;
	if (size != 0)
	{
		dword start = first * 8;
		dword end = start + size;
		dword last = ((size + 7) >> 3) + first;
		dword unit = first;
		if (end + 0x3c > whole->size)
			goto failed;
		if (more)
		{
			if (size & 7)
				goto failed;
		}
		else if (PART->size == 0)
		{
			if (PART->highest >= last)
				goto failed;
			PART->size = end;
			PART->unit_count = last;
		}
		else if (PART->size != end)
			goto failed;
		memcpy(whole->data + start + 0x3c, (byte *)ip + header_size, size);
		if (PART->unit_count != 0 && last > PART->unit_count)
			goto failed;
		if (PART->highest < last)
			PART->highest = last;
		for (; unit < last; unit++)
		{
			byte *bits = &PART->bits[unit >> 3];
			dword bit = 1 << (unit & 7);
			PART->units += (*bits & bit) == 0;
			*bits |= (byte)bit;
		}
	}
	if (PART->header_size == 0 || PART->size == 0 || PART->units != PART->unit_count)
		return;
	else
	{
		whole->data += 0x3c - PART->header_size;
		s_ip_header *result = (s_ip_header *)whole->data;
		dword total = PART->header_size + PART->size;
		whole->flags = (whole->flags & ~7) | 1;
		whole->size = (word)total;
		result->fragment = 0;
		result->checksum = 0;
		result->size = _byteswap_ushort((word)total);
		result->checksum = ~function_3dfe90(0, result, PART->header_size);
		function_3d5991(whole);
	}
failed:
	function_3d0a25(whole);
}

#define CHIP(offset) (*(volatile dword *)(0xfef00000 + (offset)))

void c_stack::function_3d5e23()
{
	CHIP(0x110) = chip_speed | 0x10000;
	CHIP(0x84) = 1;
	CHIP(0x94) = 1;
	CHIP(0x144) = 3;
}

void c_stack::function_3d5e4b()
{
	CHIP(0x110) = 0;
	CHIP(0x94) = 0;
	CHIP(0x84) = 0;
	long i = 500;
	do
	{
		i--;
		if (!(CHIP(0x98) & 1) && !(CHIP(0x88) & 1))
			break;
		KeStallExecutionProcessor(10);
	} while (i != 0);
	CHIP(0x144) = 4;
	i = 500;
	do
	{
		i--;
		if (CHIP(0x144) & 8)
			break;
		KeStallExecutionProcessor(10);
	} while (i != 0);
	CHIP(0x144) = 0;
}
