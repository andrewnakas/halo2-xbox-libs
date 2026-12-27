// Network library: state of a channel, sending of protected packets, requests to servers and consoles for a channel,
// messages inside a channel, closing, the regular look at all channels, the question of the online service, presence.
// @flags /O1 /Oi
#include "xnet.h"
#pragma warning(disable: 4716)

enum { k_port = 0x20c };         // 3074 in network order
enum { k_low_address = 0x1000000 };   // 0.0.0.1
enum { k_status_waiting = 0x103 };

struct s_attribute { word type; word size; };   // size with this header

// a packet of the protocol for channels: an index of 0 stands for "no channel"
struct s_open_packet
{
	s_ip_header ip;
	word source;                  // 0x14
	word destination;             // 0x16
	word size;                    // 0x18
	word checksum;                // 0x1a
	dword index;                  // 0x1c
};

struct s_secure_header            // UDP, then the index of the channel
{
	word source, destination, size, checksum;
	dword index;                  // 0x8
};

struct s_server_request           // 0x7c bytes: 0x5802
{
	s_attribute header;
	word field_4;
	word to_gateway;              // 0x6
	dword index;                  // 0x8
	s_block8 nonce;               // 0xc
	dword field_14;
	s_attribute number_header;    // 0x18
	byte number[0x60];            // 0x1c
};

struct s_direct_request           // 0x20 bytes: 0x5808
{
	s_attribute header;
	word field_4;
	word field_6;
	s_block8 ticket_id;           // 0x8
	dword index;                  // 0x10
	s_block8 nonce;               // 0x14
	dword field_1c;
};

struct s_renewal { s_attribute header; dword field_4; s_block8 time; };

// the code of the online service; it is given the version of the kernel
struct s_foreign_code;
void __fastcall function_3d0c9f(void *code, const void *version);

// tells the other side, once
__forceinline void c_stack_tell(c_stack *stack, s_channel *channel, dword reason)
{
	if (channel->state >= _channel_open && !(channel->flags & _channel_closing))
	{
		channel->flags |= _channel_closing;
		stack->function_3d284d(channel, reason);
	}
}

// tries and time until the next one
__forceinline void c_stack_start_tries(c_stack *stack, s_channel *channel)
{
	channel->tries = channel->flags & _channel_server ? stack->parameters.server_tries : stack->parameters.connect_tries;
}

__forceinline void c_stack_start_timer(c_stack *stack, s_channel *channel)
{
	dword now = stack->time;
	stack->function_3cfefc(&channel->timer,
		now + (channel->flags & _channel_server ? stack->parameters.server_seconds : stack->parameters.connect_seconds) * 5);
}

long c_stack::function_3d20b3(void *address)
{
	long result;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_channel *channel = function_3d14be((dword)address);
	if (channel != 0)
	{
		if (channel->state == _channel_new)
		{
			result = 0;
			goto done;
		}
		if (channel->state >= _channel_connecting && channel->state <= _channel_challenged)
		{
			result = 1;
			goto done;
		}
		if (channel->state >= _channel_open)
		{
			result = 2;
			goto done;
		}
	}
	result = 3;
done:
	KfLowerIrql(irql);
	return result;
}

void c_stack::function_3d2100(s_packet *packet, s_channel *channel, s_route **route)
{
	s_ip_header *ip = (s_ip_header *)packet->data;
	s_secure_header *header = (s_secure_header *)packet->function_3d03fe();
	s_trailer *trailer = (s_trailer *)(packet->data + packet->size - sizeof(s_trailer));
	s_ethernet_header *ethernet = (s_ethernet_header *)packet->function_3d03ea();
	const void *hash_key;
	const void *cipher_key;
	dword cipher_size;
	const s_block8 *vector;
	dword sequence;
	dword *index;
	if (channel == 0)
	{
		packet->flags |= 0x4000000;
		ethernet->source = mac;
		*(dword *)&ethernet->destination.bytes[0] = 0xffffffff;
		*(word *)&ethernet->destination.bytes[4] = 0xffff;
		ethernet->type = 8;
		ip->source.value = k_low_address;
		header->source = k_port;
		header->destination = k_port;
		index = &header->index;
		*index = 0;
		function_3d038e(&sequence, sizeof(sequence));
		sequence = (sequence << 16) | (sequence & 0xffff);
		hash_key = this->key;
		cipher_key = this->cipher_key;
		cipher_size = sizeof(this->cipher_key);
		vector = &this->vector;
	}
	else
	{
		if (channel->flags & (_channel_online | _channel_server | _channel_direct | 0x40))
		{
			ip->source = address;
			header->source = port;
			if (send_rate > 0 && channel != server)
			{
				dword flags = packet->flags;
				if (packet->has_datagram() || packet->has_stream())
				{
					dword now = KeTickCount;
					dword next = send_tick;
					if ((long)(next - now) < 0)
						next = now;
					next = next + (packet->size + 26) * 8000 / send_rate + 1;
					if ((long)(next - send_ahead - now) < 0)
						send_tick = next;
					else
						packet->flags = flags | 0x80000000;
				}
			}
		}
		else
		{
			ip->source.value = k_low_address;
			header->source = k_port;
			packet->flags |= 0x4000000;
			ethernet->destination = channel->console.mac;
			ethernet->source = mac;
			ethernet->type = 8;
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
	trailer->sequence = (word)sequence;
	packet->field_6 = (word)(sequence >> 16);
	dword size, padding, common, extra, rest;
	packet->function_3cfd9b(&size, &padding, &common, &extra, &rest, (byte *)index, (byte *)trailer - 1);
	ip->protocol = 17;
	byte *data = (byte *)(header + 1);
	if (padding > common)
		memset(data + size - padding, 0, padding - common);
	if (size > 0)
	{
		s_block8 feedback;
		function_3d0ce2(vector, sequence, &feedback);
		function_3d0b83(1, cipher_key, cipher_size, &feedback, data, size);
	}
	trailer->signed_part.sequence_high = (word)(sequence >> 16);
	trailer->signed_part.index = *index;
	trailer->signed_part.zero = 0;
	function_3d0003(hash_key, 16, data + size, (extra - common + rest + 11) & ~3, data, size, trailer->digest, sizeof(trailer->digest));
	function_3d1db3(packet, route);
}

void c_stack::function_3d23ec(s_channel *channel)
{
	s_client_session *session = client != 0 ? client->network_get_session(channel->client_id) : 0;
	if (session == 0)
		return;
	dword expected = session->ticket_size + 4;
	dword field_d8 = session->field_d8;
	dword total = expected + sizeof(s_direct_request);
	dword padding = total + 4 < 0x534 ? 0x534 - total : 0;
	s_packet *packet = function_3d0732('qTEN', 0x40003, padding + total + 4, 0, 0, 0);
	if (packet == 0)
		return;
	s_open_packet *open = (s_open_packet *)packet->data;
	s_direct_request *request = (s_direct_request *)(open + 1);
	function_3d0fec(packet, channel->remote_address, 17);
	open->ip.source = address;
	open->source = port;
	open->destination = k_port;
	open->index = 0;
	request->header.type = 0x5808;
	request->header.size = sizeof(*request);
	request->field_4 = 0;
	request->field_6 = 0;
	request->ticket_id = *channel->ticket_id;
	request->index = channel->address;
	request->field_1c = field_d8;
	request->nonce = channel->nonce;
	s_attribute *attribute = (s_attribute *)(request + 1);
	byte digest[20];
	XcHMAC_2d6f96(session->key, 16, request, (byte *)attribute - (byte *)request, 0, 0, digest);
	{
		dword ticket_size = expected - 4;
		s_block8 now;
		if (!client->network_make_request(channel->client_id, &now, digest, sizeof(digest), attribute + 1, &ticket_size))
			return;
		channel->server.times[channel->server.count & 7] = now;
		channel->server.count++;
		attribute->type = 0x5882;
		attribute->size = (word)(ticket_size + 4);
		if (padding > 0)
		{
			padding += expected - attribute->size;
			s_attribute *filler = (s_attribute *)((byte *)attribute + attribute->size);
			filler->size = (word)padding;
			filler->type = 0x5886;
			function_3d038e(filler + 1, padding - 4);
		}
		else
			packet->size += (word)(attribute->size - expected);
		function_3d1db3(packet, 0);
	}
}

void c_stack::function_3d25bb(s_channel *channel)
{
	s_client_session *session = client != 0 ? client->network_get_session(channel->client_id) : 0;
	if (session == 0)
		return;
	const byte *session_key = session->key;
	const byte *public_number = session->public_number;
	dword expected = session->ticket_size + 4;
	dword field_d8 = session->field_d8;
	dword total = expected + sizeof(s_server_request);
	dword padding = total + 4 < 0x534 ? 0x534 - total : 0;
	s_packet *packet = function_3d0732('qTEN', 0x40003, padding + total + 4, 0, 0, 0);
	if (packet == 0)
		return;
	s_open_packet *open = (s_open_packet *)packet->data;
	s_server_request *request = (s_server_request *)(open + 1);
	function_3d0fec(packet, channel->remote_address, 17);
	open->ip.source = address;
	open->source = port;
	open->destination = k_port;
	open->index = 0;
	request->header.type = 0x5802;
	request->header.size = 0x18;
	request->field_4 = 0;
	request->to_gateway = 0;
	if (server == channel)
		request->to_gateway = 1;
	request->index = channel->address;
	request->field_14 = field_d8;
	request->nonce = channel->nonce;
	s_attribute *number = &request->number_header;
	number->type = 0x5880;
	number->size = 0x64;
	memcpy(request->number, public_number, sizeof(request->number));
	s_attribute *attribute = (s_attribute *)(request + 1);
	byte digest[20];
	XcHMAC_2d6f96(session_key, 16, request, (byte *)attribute - (byte *)request, 0, 0, digest);
	{
		dword ticket_size = expected - 4;
		s_block8 now;
		if (!client->network_make_request(channel->client_id, &now, digest, sizeof(digest), attribute + 1, &ticket_size))
			return;
		channel->server.times[channel->server.count & 7] = now;
		channel->server.count++;
		attribute->type = 0x5882;
		attribute->size = (word)(ticket_size + 4);
		if (padding > 0)
		{
			padding += expected - attribute->size;
			s_attribute *filler = (s_attribute *)((byte *)attribute + attribute->size);
			filler->size = (word)padding;
			filler->type = 0x5886;
			function_3d038e(filler + 1, padding - 4);
		}
		else
			packet->size += (word)(attribute->size - expected);
		function_3d1db3(packet, 0);
	}
}

void c_stack::function_3d27a0(s_channel *channel, word type, const void *data, dword size, const void *more, dword more_size)
{
	s_packet *packet = function_3d0732('vTEN', 0x40004, size + more_size + 4, 0, 0, 0);
	if (packet == 0)
		return;
	function_3d0fec(packet, channel->address, 0);
	s_attribute *attribute = (s_attribute *)packet->function_3d0501();
	attribute->type = type;
	attribute->size = (word)(size + more_size + 4);
	if (size > 0)
		memcpy(attribute + 1, data, size);
	if (more_size > 0)
		memcpy((byte *)attribute + size + 4, more, more_size);
	function_3d2100(packet, channel, 0);
}

void c_stack::function_3d284d(s_channel *channel, dword reason)
{
	function_3d27a0(channel, 0x5300, &reason, sizeof(reason), 0, 0);
}

void c_stack::function_3d2869(s_channel *channel)
{
	struct { s_attribute header; dword sequence; byte data[4 * (sizeof(s_block8) * 2 + 4 + 1 + 1 + 0x20)]; } message;
	dword sent = channel->sent_count;
	byte *out = message.data;
	if (channel == server)
	{
		message.sequence = field_d08;
		if (any_change != 0)
		{
			s_service *service = services;
			byte *change = changes;
			for (; service < &services[4]; service++, change++)
			{
				byte bits = *change;
				if (bits == 0)
					continue;
				*out++ = bits;
				*(s_block8 *)out = service->id;
				out += sizeof(s_block8);
				if (bits & 1)
				{
					*(dword *)out = service->field_44;
					out += sizeof(dword);
				}
				if (bits & 2)
				{
					*(s_block8 *)out = service->field_54;
					out += sizeof(s_block8);
				}
				if (bits & 4)
				{
					*out++ = (byte)service->size;
					if (service->size > 0)
					{
						memcpy(out, service->data, service->size);
						out += service->size;
					}
				}
			}
		}
	}
	else
		message.sequence = 0;
	function_3d27a0(channel, 0x5302, &message.sequence, out - (byte *)&message - sizeof(s_attribute), 0, 0);
	if (channel->sent_count > sent)
	{
		channel->keep_alive_time = time;
		if (channel == server)
		{
			field_d08 = 0;
			if (any_change != 0)
				changes_sent = channel->sent_count;
		}
	}
}

void c_stack::function_3d298f(s_channel *channel)
{
	word to_server = channel->is_server;
	channel->state = _channel_renewing;
	channel->tries = channel->is_server ? parameters.server_tries : parameters.connect_tries;
	dword now = time;
	function_3cfefc(&channel->timer, now + (to_server ? parameters.server_seconds : parameters.connect_seconds) * 5);
	s_client_session *session = client->network_get_session(channel->client_id);
	if (session == 0)
		return;
	s_renewal renewal;
	byte ticket[0x514];
	renewal.field_4 = session->field_d8;
	byte digest[20];
	memset(digest, 0, sizeof(digest));
	dword ticket_size = sizeof(ticket);
	if (!client->network_make_request(channel->client_id, &renewal.time, digest, sizeof(digest), ticket, &ticket_size))
		return;
	channel->server.times[channel->server.count & 7] = renewal.time;
	channel->server.count++;
	function_3d27a0(channel, 0x5305, &renewal.field_4, sizeof(renewal) - sizeof(renewal.header), ticket, ticket_size);
}

void c_stack::function_3d2a84(s_channel *channel)
{
	function_3d27a0(channel, 0x530b, 0, 0, 0, 0);
}

void c_stack::function_3d2a9b(s_channel *channel, dword reason)
{
	if (channel->state == _channel_free || channel->state == _channel_closed)
		return;
	c_stack_tell(this, channel, reason);
	function_3ce268(channel->address);
	long renewing = channel->state == _channel_renewing;
	channel->state = _channel_closed;
	channel->flags &= _channel_local | _channel_online | _channel_server | _channel_bit_10;
	channel->tries = 0;
	channel->sent_count = 0;
	channel->field_c = 0;
	channel->field_10 = 0;
	memset(&channel->nonce, 0, sizeof(channel->nonce));
	memset(&channel->remote_nonce, 0, sizeof(channel->remote_nonce));
	function_3cfefc(&channel->timer, 0xffffffff);
	channel->waiting.function_3d05a7(this);
	if (renewing)
		function_3d192c();
	if (channel->flags & _channel_online)
	{
		channel->remote_address.value = 0;
		channel->remote_port = 0;
	}
	if (channel->flags & _channel_server)
	{
		channel->server.count = 0;
		if (channel->field_128 > 0)
			function_3d8e9f(channel);
	}
	if (server == channel)
	{
		logon_state = 1;
		KeSetEvent((KEVENT *)logon_event, 1, 0);
	}
}

void c_stack::function_3d2b81(s_channel *channel, dword reason)
{
	if (channel->state != _channel_free)
	{
		function_3d2a9b(channel, reason);
		memset(channel, 0, sizeof(*channel));
	}
}

void c_stack::function_3d2ba1(long remove)
{
	s_channel *channel = channels;
	for (dword count = parameters.max_channels; count > 0; count--)
	{
		if (channel->state != _channel_free && (!remove || (channel->flags & (_channel_online | _channel_server))))
		{
			c_stack_tell(this, channel, 0);
			if (remove)
				function_3d2b81(channel, 0);
		}
		channel++;
	}
}

void c_stack::function_3d2c05()
{
	dword count = parameters.max_channels;
	scan_count += count;
	if (scan_count < scan_delay)
		return;
	dword now = time;
	dword steps = scan_count / scan_delay;
	scan_count -= steps * scan_delay;
	s_channel *channel = next_scanned;
	if (channel == 0)
		channel = channels;
	s_channel *end = &channels[count];
	for (; steps > 0; steps--)
	{
		if (channel == end)
			channel = channels;
		if (channel->state != _channel_free && channel->state >= _channel_open)
		{
			if (channel->receive_time <= now - channel->lost_delay)
				function_3d2a9b(channel, 0);
			else
			{
				dword limit = now - channel->keep_alive_delay;
				if (channel->keep_alive_time <= limit)
				{
					if (channel->flags & _channel_server)
					{
						if (channel->send_time <= limit || (channel == server && (field_d08 != 0 || any_change != 0)))
							function_3d2869(channel);
					}
					else if (channel->send_time <= limit)
					{
						function_3d27a0(channel, 0x5301, 0, 0, 0, 0);
						channel->keep_alive_time = now;
					}
				}
			}
		}
		channel++;
	}
	next_scanned = channel;
}

extern OBJECT_STRING data_3e02dc;        // name of the disc drive

dword c_stack::function_3d2d0f(void *own_id, dword *changed, long reason)
{
	s_challenge *challenge = field_d1c;
	if (logon_state == 3)
	{
		if (challenge->size > 0x11c)
		{
			byte digest[20];
			dword size = challenge->size - 0x11c;
			function_3cff82(&size, sizeof(size), challenge->code, size, 0, 0, digest, sizeof(digest));
			if (XcVerifyPKCS1Signature_36d20c(challenge->signature, XePublicKeyData, digest))
			{
				memset(challenge->signature, 0, sizeof(challenge->signature));
				function_3d0c9f(challenge->code, &XboxKrnlVersion);
				KfLowerIrql(0);
				memcpy(challenge->result, challenge->signature, sizeof(challenge->result));
			}
			else
				challenge->result[0] = 'S';
		}
		logon_state = 4;
		challenge->status.Status = 0;
		memset(challenge->code, 0, sizeof(challenge->code));
		if (challenge->sector != 0)
		{
			void *device;
			NTSTATUS status = ObReferenceObjectByName(&data_3e02dc, 0x40, 0, 0, &device);
			if (SUCCEEDED(status))
			{
				challenge->device = device;
				LARGE_INTEGER offset;
				offset.QuadPart = (qword)challenge->sector * 0x800;
				IRP *request = IoBuildSynchronousFsdRequest(2, (DEVICE_OBJECT *)device, challenge->code, 0x800, &offset, (KEVENT *)logon_event, &challenge->status);
				challenge->status.Status = k_status_waiting;
				if (request == 0)
					status = 0xc000009a;
				else
					status = IofCallDriver((DEVICE_OBJECT *)device, request);
			}
			if (status != k_status_waiting)
				challenge->status.Status = status;
		}
	}
	if (logon_state == 4 && challenge->status.Status != k_status_waiting)
	{
		if (SUCCEEDED(challenge->status.Status))
		{
			if (challenge->start < 0x800)
				function_3cff82(challenge->code + challenge->start, 0x800 - challenge->start, 0, 0, 0, 0, challenge->digest, sizeof(challenge->digest));
			if (challenge->digest_start <= 0x7ec)
				memcpy(challenge->other_digest, challenge->code + challenge->digest_start, sizeof(challenge->other_digest));
		}
		else
		{
			challenge->digest[0] = 'E';
			*(NTSTATUS *)&challenge->digest[1] = challenge->status.Status;
		}
		if (challenge->device != 0)
		{
			ObfDereferenceObject(challenge->device);
			challenge->device = 0;
		}
		s_irql irql;
		irql.raise();
		logon_state = 5;
		c_stack_start_tries(this, server);
		c_stack_start_timer(this, server);
		function_3d27a0(server, 0x530a, challenge->digest, 0x128, 0, 0);
		irql.lower();
	}
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (own_id != 0)
	{
		if (server != 0 && logon_state >= 6)
			memcpy(own_id, server->outside.online_id, sizeof(server->outside.online_id));
		else
			memset(own_id, 0, sizeof(server->outside.online_id));
	}
	if (changed != 0)
		*changed = (field_8cc >> 3) & 1;
	if (reason != 0)
		*(dword *)reason = field_d0c;
	dword result = logon_state;
	KfLowerIrql(irql);
	return result;
}

long c_stack::function_3d2fea(long index, long state, long id_in, long size, long data, long now)
{
	const s_block8 *id = (const s_block8 *)id_in;
	long result;
	s_irql irql;
	irql.raise();
	if ((dword)index < 4 && (dword)size <= 0x20)
	{
		s_service *service = &services[index];
		byte *change = &changes[index];
		if (service->field_44 != (dword)state)
		{
			service->field_44 = state;
			*change |= 1;
			changes_sent = 0;
		}
		if (memcmp(&service->field_54, id, sizeof(*id)) != 0)
		{
			service->field_54 = *id;
			*change |= 2;
			changes_sent = 0;
		}
		if (size != (long)service->size || memcmp(service->data, (const void *)data, size) != 0)
		{
			service->size = size;
			if ((dword)size > 0)
				memcpy(service->data, (const void *)data, size);
			*change |= 4;
			changes_sent = 0;
		}
		if (now && server != 0 && logon_state >= 6 && (field_d08 != 0 || any_change != 0))
			function_3d2869(server);
		result = 1;
	}
	else
		result = 0;
	irql.lower();
	return result;
}

long c_stack::function_3d30ee()
{
	if (logon_state == 4)
	{
		dword end = time + 25;
		while (field_d1c->status.Status == k_status_waiting && time <= end)
		{
			LARGE_INTEGER delay;
			delay.QuadPart = -100000;
			KeWaitForSingleObject(logon_event, (KWAIT_REASON)6, 1, 0, &delay);
		}
		if (field_d1c->device != 0)
		{
			ObfDereferenceObject(field_d1c->device);
			field_d1c->device = 0;
		}
	}
	s_irql irql;
	irql.raise();
	logon_state = 0;
	server = 0;
	if (probe_state == 4)
		probe_state = 0;
	probe = 0;
	if (logon_event != 0)
	{
		ObfDereferenceObject(logon_event);
		logon_event = 0;
	}
	for (long i = 0; i < 4; i++)
		for (long j = 0; j < 3; j++)
			if (services[i].events[j] != 0)
				ObfDereferenceObject(services[i].events[j]);
	memset(services, 0, sizeof(services));
	any_change = 0;
	changes_sent = 0;
	field_d08 = 0;
	field_d0c = 0;
	if (field_d1c != 0)
		memset(field_d1c, 0, sizeof(*field_d1c));
	function_3d2ba1(1);
	irql.lower();
}

void c_stack::function_3d3236()
{
	if ((flags & 0x100000) && !(flags & 0x800000))
	{
		function_3d2ba1(0);
		function_3da37f(0, 0, 0);
		function_3dce32();
		function_3d64ac();
		function_3daa3a();
		function_3dd052(0x800000);
	}
	function_3dc710();
}

void c_stack::function_3d3286(s_channel *channel, long direct)
{
	word online = channel->is_online;
	if (channel->is_online && logon_state < 6)
		return;
	dword size = sizeof(s_key_message) + 0x18;
	if (!online)
		size += 0x64;
	s_packet *packet = function_3d0732('qTEN', 0x40003, size + 4, 0, 0, 0);
	if (packet == 0)
		return;
	s_open_packet *open = (s_open_packet *)packet->data;
	function_3d0fec(packet, 0, 17);
	if (channel->flags & _channel_online)
	{
		open->ip.source = address;
		open->source = port;
		if (channel->remote_address.value != 0)
		{
			open->ip.destination = channel->remote_address;
			open->destination = channel->remote_port;
		}
		else if (channel->console.online_address == server->outside.address)
		{
			open->ip.destination.value = channel->console.address;
			open->destination = k_port;
		}
		else
		{
			open->ip.destination.value = channel->console.online_address;
			open->destination = channel->console.online_port;
		}
		if (channel->state == _channel_connecting && channel->tries < parameters.connect_tries
			&& channel->console.online_address != server->outside.address && !direct)
		{
			// asks by way of the server for a packet from the other side
			s_invite_message invite;
			s_security_key *key = channel->key;
			invite.type = 0x5804;
			invite.size = sizeof(invite);
			invite.field_4 = 0;
			invite.key_id = key->id;
			invite.index = channel->address;
			invite.nonce = channel->nonce;
			invite.address = server->outside.address;
			invite.port = *online_port(server);
			invite.flags = 1;
			function_3d0003(key->key, 16, &invite, 0x22, &invite + 1, 0, invite.digest, sizeof(invite.digest));
			function_3d27a0(server, 0x5304, channel->console.online_id, sizeof(channel->console.online_id), &invite, invite.size);
		}
	}
	else
	{
		packet->flags |= 0x4000000;
		s_ethernet_header *ethernet = (s_ethernet_header *)packet->function_3d03ea();
		ethernet->destination = channel->console.mac;
		ethernet->source = mac;
		ethernet->type = 8;
		open->ip.source.value = k_low_address;
		open->ip.destination.value = k_low_address;
		open->source = k_port;
		open->destination = k_port;
	}
	open->index = 0;
	s_key_message *message = (s_key_message *)(open + 1);
	s_security_key *key = channel->key;
	memset(message, 0, sizeof(*message));
	message->field_4 = 0;
	message->size = sizeof(*message);
	message->key_id = key->id;
	message->time = system_time.QuadPart;
	system_time.QuadPart++;
	if (channel->state == _channel_connecting)
	{
		message->type = 0x5800;
		message->index = channel->address;
		message->nonce = channel->nonce;
		function_3d17c7(&message->consoles[0]);
		message->consoles[1] = channel->console;
	}
	else
	{
		message->type = 0x5801;
		message->index = channel->remote_index;
		message->remote_index = channel->address;
		message->nonce = channel->nonce;
		message->remote_nonce = channel->remote_nonce;
		message->consoles[0] = channel->console;
		function_3d17c7(&message->consoles[1]);
	}
	function_3d038e(&message->vector, sizeof(message->vector));
	function_3d0b83(1, key->cipher_key, sizeof(key->cipher_key), &message->vector, message->consoles, sizeof(message->consoles));
	s_attribute *number = (s_attribute *)((byte *)message + message->size);
	if (channel->flags & _channel_online)
		number = (s_attribute *)message;
	else
	{
		number->type = 0x5880;
		number->size = 0x64;
		memcpy(number + 1, key->public_number, sizeof(key->public_number));
	}
	s_attribute *attribute = (s_attribute *)((byte *)number + number->size);
	attribute->type = 0x5881;
	attribute->size = 0x18;
	function_3d0003(key->key, 16, message, (byte *)attribute - (byte *)message, 0, 0, attribute + 1, 20);
	function_3d1db3(packet, 0);
}
