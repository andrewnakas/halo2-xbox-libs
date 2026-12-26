// Network library: start of the security layer, input check of TCP packets, IP headers, routes, keys of other consoles,
// search in the channels, their session keys, own address, sessions watched by the online service, output of packets.
// @flags /O1 /Oi
#include "xnet.h"
#pragma warning(disable: 4716)

enum { k_port = 0x20c };         // 3074 in network order

#define MAXIMUM(a, b) ((a) > (b) ? (a) : (b))
#define MINIMUM(a, b) ((a) < (b) ? (a) : (b))

struct s_certificate { byte unknown_00[0xb0]; byte lan_key[16]; };

struct s_event_timer : s_timer
{
	void *event;                  // 0x10
};

extern const byte data_3e0130[96];    // the prime of the key exchange
extern const byte data_3e0190[96];    // the generator: 2

__forceinline void *allocate_zero(dword size, dword tag)
{
	void *result = ExAllocatePoolWithTag(size, tag);
	if (result != 0)
		memset(result, 0, size);
	return result;
}

// the event of a handle; 0 if there is none
__forceinline void *reference_event(long &handle)
{
	if (handle != 0 && ObReferenceObjectByHandle((HANDLE)handle, &ExEventObjectType, (void **)&handle) == 0)
		return (void *)handle;
	return 0;
}

void c_stack::function_3d0cba(s_timer *timer)
{
	s_event_timer *event_timer = (s_event_timer *)timer;
	if (event_timer->event != 0)
	{
		KeSetEvent((KEVENT *)event_timer->event, 1, 0);
		ObfDereferenceObject(event_timer->event);
		event_timer->event = 0;
	}
}

void c_stack::function_3d0ce2(const s_block8 *vector, dword sequence, s_block8 *out)
{
	s_block8 first;
	qword factor = sequence;
	*(qword *)&first = vector->low * factor;
	qword second = vector->high * factor;
	out->low = (dword)(second >> 32) ^ first.low;
	out->high = (dword)second ^ first.high;
}

void c_stack::function_3d0d22(long raise)
{
	if (raise)
		KeRaiseIrqlToDpcLevel();
	else
		KfLowerIrql(0);
}

long c_stack::function_3d0d3c(void *start)
{
	long result = function_3dcf8d(start);
	if (FAILED(result))
		return result;
	function_3dd052(0x100000);
	result = function_3dc606();
	if (FAILED(result))
		return result;
	LINK_INITIALIZE(&routes);
	security_keys = (byte *)allocate_zero(parameters.max_security_keys * sizeof(s_security_key), 'oTEN');
	if (security_keys == 0)
		return k_error_no_buffers;
	channels = (s_channel *)allocate_zero(parameters.max_channels * sizeof(s_channel), 'pTEN');
	if (channels == 0)
		return k_error_no_buffers;
	field_d1c = (s_challenge *)LocalAlloc(0x40, sizeof(s_challenge));
	if (field_d1c == 0)
		return k_error_no_buffers;

	// everything that consoles with the same program share on a local network
	struct { byte number; byte lan_key[16]; } seed;
	byte digest[40];
	memcpy(seed.lan_key, (*(s_certificate **)0x10118)->lan_key, sizeof(seed.lan_key));
	seed.number = 0;
	XcHMAC_2d6f96(&XboxLANKey, 16, &seed, sizeof(seed), 0, 0, digest);
	seed.number = 1;
	XcHMAC_2d6f96(&XboxLANKey, 16, &seed, sizeof(seed), 0, 0, digest + 20);
	memcpy(key, digest, sizeof(key));
	memcpy(cipher_key, digest + sizeof(key), sizeof(cipher_key));
	XcDESKeyParity_36d200(cipher_key, sizeof(cipher_key));
	seed.number = 2;
	XcHMAC_2d6f96(&XboxLANKey, 16, &seed, sizeof(seed), 0, 0, digest);
	vector = *(s_block8 *)digest;
	function_3d038e(&channel_number, sizeof(channel_number));
	scan_delay = parameters.scan_seconds * 5;
	KeQuerySystemTime(&system_time);
	port = k_port;
	function_3d038e(&packet_id, sizeof(packet_id));
	return 0;
}

void c_stack::function_3d0f09(s_packet *packet, s_ip_header *ip, s_tcp_header *tcp, dword size)
{
	dword flags = packet->flags;
	if (flags & 0x1000000)
		return;
	dword destination = ip->destination.value;
	if (destination == 0xffffffff)
		return;
	if (size < sizeof(s_tcp_header))
		return;
	dword offset = (tcp->fields.offset >> 2) & 0x3c;
	if (offset < sizeof(s_tcp_header) || offset > size || tcp->destination.value == 0 || tcp->source.value == 0)
		return;
	if (!(flags & 0x2000000))
	{
		s_pseudo_header pseudo;
		pseudo.source = ip->source.value;
		pseudo.destination = destination;
		pseudo.zero = 0;
		pseudo.protocol = 6;
		pseudo.size = _byteswap_ushort((word)size);
		if (function_3dfe90(function_3dfe90(0, &pseudo, sizeof(pseudo)), tcp, size) != 0xffff)
			return;
	}
	if (ip->source.value == 0)
		return;
	s_port destination_port = tcp->destination;
	s_port source = tcp->source;
	function_3def9e(packet, ip, source, destination_port, &tcp->fields, (byte *)tcp + offset, size - offset);
}

void c_stack::function_3d0fec(s_packet *packet, s_ip_address destination, byte protocol)
{
	s_ip_header *ip = (s_ip_header *)packet->data;
	ip->version = 0x45;
	ip->service_type = parameters.service_type;
	ip->size = 0;
	ip->id = _byteswap_ushort((word)increment(&packet_id));
	ip->fragment = 0;
	ip->time_to_live = parameters.time_to_live;
	ip->source.value = 0;
	ip->protocol = protocol;
	ip->destination = destination;
}

void c_stack::function_3d1042()
{
	while (reassembly_count > 0)
		function_3d0a25(reassemblies.head);
}

void c_stack::function_3d1063(s_route *route)
{
	cached_destination = 0;
	cached_route = 0;
	LINK_REMOVE((LIST_ENTRY *)route);
	route->flags |= 1;
	function_3d0a69(route);
}

s_route *c_stack::function_3d108e(s_ip_address destination)
{
	if (destination.value == 0)
		return 0;
	if (destination.value == cached_destination)
	{
		if (cached_route != 0)
			increment(&cached_route->references);
		return cached_route;
	}
	s_route *result = 0;
	for (s_route *route = (s_route *)routes.Flink; route != (s_route *)&routes; route = route->next)
		if ((route->mask & destination.value) == route->destination)
		{
			result = route;
			increment(&route->references);
			break;
		}
	cached_route = result;
	cached_destination = destination.value;
	return result;
}

void c_stack::function_3d1114(s_ip_address destination, s_ip_address mask, s_ip_address gateway, word flags, word metric)
{
	destination.value &= mask.value;
	if (!destination.function_3d0846() && !(flags & 4))
		return;
	if (!gateway.function_3d0846())
		return;
	dword hosts = ~_byteswap_ulong(mask.value);
	if (hosts & (hosts + 1))
		return;
	s_route *route;
	s_route *next;
	for (route = (s_route *)routes.Flink; route != (s_route *)&routes; route = next)
	{
		next = route->next;
		if (route->destination == destination.value && route->mask == mask.value && (mask.value != 0 || route->gateway == gateway.value))
		{
			LINK_REMOVE((LIST_ENTRY *)route);
			goto found;
		}
	}
	route = (s_route *)function_3d0233(sizeof(s_route), '7TEN');
	if (route == 0)
		return;
	route->references = 1;
found:
	cached_destination = 0;
	cached_route = 0;
	route->flags = flags;
	route->metric = metric;
	route->destination = destination.value;
	route->mask = mask.value;
	route->gateway = gateway.value;
	s_route *place;
	for (place = (s_route *)routes.Flink; place != (s_route *)&routes; place = next)
	{
		next = place->next;
		if (mask.value > place->mask || (mask.value == place->mask && metric < place->metric))
			break;
	}
	route->next = place;
	route->previous = place->previous;
	place->previous->next = route;
	place->previous = route;
}

void c_stack::function_3d120e(s_ip_address destination, s_ip_address source, s_ip_address gateway)
{
	if (!destination.function_3d0846())
		return;
	if (!gateway.function_3d0846())
		return;
	dword own = address.value;
	if ((mask & own) != (mask & gateway.value))
		return;
	s_route *route = function_3d108e(destination);
	if (route == 0)
		return;
	if (route->gateway != source.value)
	{
		function_3d0a69(route);
		return;
	}
	function_3d1114(destination, 0xffffffff, gateway, 2, 1);
}

long c_stack::function_3d127f(const void *id, const void *session_key)
{
	byte private_number[0x60];
	byte public_number[0x60];
	byte type = *(const byte *)id & 0xe0;
	if (type != 0 && type != 0x80 && type != 0xe0)
		return k_error_invalid;
	if (type != 0x80 && type != 0xe0)
	{
		function_3d038e(private_number, sizeof(private_number));
		XcModExp_36d206(public_number, data_3e0190, private_number, data_3e0130, sizeof(private_number) / 4);
	}
	long result;
	s_irql irql;
	irql.raise();
	if (function_3d0abc(id) != 0)
		result = 0x2735;
	else if (security_key_count == parameters.max_security_keys)
		result = 0x2776;
	else
	{
		s_security_key *entry = &((s_security_key *)security_keys)[security_key_count];
		security_key_count++;
		entry->id = *(const s_block8 *)id;
		function_3d0aef(id, session_key, entry->key, sizeof(entry->key), entry->cipher_key, sizeof(entry->cipher_key));
		memcpy(entry->private_number, private_number, sizeof(private_number));
		memcpy(entry->public_number, public_number, sizeof(public_number));
		entry->field_f0 = 0;
		result = 0;
	}
	irql.lower();
	return result;
}

s_channel *c_stack::function_3d137b(const s_console_address *console, const void *key_id)
{
	s_channel *channel = channels;
	for (dword count = parameters.max_channels; count > 0; count--)
	{
		if (channel->state != 0 && !(channel->flags & _channel_server) && memcmp(&channel->console.mac, &console->mac, sizeof(s_mac)) == 0
			&& memcmp(&channel->key->id, key_id, sizeof(s_block8)) == 0)
			return channel;
		channel++;
	}
	return 0;
}

s_channel *c_stack::function_3d13d1(s_ip_address address, dword client_id, const s_client_session *session)
{
	s_channel *channel = channels;
	for (dword count = parameters.max_channels; count > 0; count--)
	{
		if (channel->state != 0 && (channel->flags & _channel_server) && channel->remote_address.value == address.value)
		{
			if (channel->client_id == client_id)
				return channel;
			s_client_session *other = client_session(channel->client_id);
			if (other != 0 && session->field_d0 == other->field_d0)
				return channel;
		}
		channel++;
	}
	return 0;
}

s_channel *c_stack::function_3d1446(const s_server_address *server, dword client_id, const s_client_session *session)
{
	s_channel *channel = channels;
	for (dword count = parameters.max_channels; count > 0; count--)
	{
		if (channel->state != 0 && (channel->flags & _channel_direct) && channel->remote_address.value == server->address)
		{
			if (channel->client_id == client_id)
				return channel;
			s_client_session *other = client_session(channel->client_id);
			if (other != 0 && session->field_d0 == other->field_d0)
				return channel;
		}
		channel++;
	}
	return 0;
}

s_channel *c_stack::function_3d14be(dword address)
{
	s_channel *result = 0;
	if (channels != 0 && address != 0 && (byte)address == 0)
	{
		dword index = address >> 24;
		if (index < parameters.max_channels)
		{
			result = &channels[index];
			if (result->address != address)
				result = 0;
		}
	}
	return result;
}

void c_stack::function_3d14fb(s_channel *channel)
{
	channel->receive_time = time;
	channel->send_time = time;
	channel->keep_alive_time = time;
	channel->keep_alive_delay = parameters.keep_alive_seconds * 5;
	channel->lost_delay = parameters.lost_time * 50;
}

void c_stack::function_3d152d(s_channel *channel, const s_console_address *own, const void *key, dword key_size,
	const byte *private_number, const byte *public_number, const byte *other_number, long initiator)
{
	byte vectors[20];
	struct { byte number[0x60]; } seed;
	dword seed_size;
	if (channel->flags & _channel_online)
	{
		*(s_console_address *)&seed.number[initiator ? 0 : sizeof(*own)] = *own;
		*(s_console_address *)&seed.number[initiator ? sizeof(*own) : 0] = channel->console;
		seed_size = 2 * sizeof(*own);
	}
	else
	{
		if (memcmp(other_number, data_3e0190, 0x60) == 0)
			memcpy(seed.number, public_number, sizeof(seed.number));
		else
			XcModExp_36d206(seed.number, other_number, private_number, data_3e0130, sizeof(seed.number) / 4);
		seed_size = sizeof(seed.number);
	}
	byte *out = initiator ? channel->send.hash_key : channel->receive.hash_key;
	for (long i = 0; i < 5; i++)
	{
		XcHMAC_2d6f96(key, key_size, &seed, seed_size, &channel->nonce, 16, out);
		out += 20;
		++seed.number[0];
		if (i == 3)
			out = vectors;
		else if (i & 1)
			out = initiator ? channel->receive.hash_key : channel->send.hash_key;
	}
	XcDESKeyParity_36d200(channel->send.cipher_key, sizeof(channel->send.cipher_key));
	XcDESKeyParity_36d200(channel->receive.cipher_key, sizeof(channel->receive.cipher_key));
	channel->send.vector = *(s_block8 *)(initiator ? vectors : vectors + 8);
	channel->receive.vector = *(s_block8 *)(initiator ? vectors + 8 : vectors);
}

long c_stack::function_3d1664(dword address)
{
	if (address == 0 || (byte)address != 0)
		return 0;
	s_irql irql;
	irql.raise();
	s_channel *channel = function_3d14be(address);
	long result = channel != 0 && channel->state != _channel_closed ? 0 : 1;
	irql.lower();
	return result;
}

__forceinline bool is_open(const s_channel *channel) { return channel != 0 && channel->state >= _channel_open; }

long c_stack::function_3d16ad(s_packet *packet, dword address)
{
	s_channel *channel = function_3d14be(address);
	if (!is_open(channel))
		return 0;
	byte *header = packet->function_3d03fe();
	s_trailer *trailer = (s_trailer *)(packet->data + packet->size - sizeof(s_trailer));
	dword size, padding, common, extra, rest;
	packet->function_3cfd9b(&size, &padding, &common, &extra, &rest, 0, 0);
	dword sequence = (packet->field_6 << 16) | trailer->sequence;
	byte *data = header + 12;
	struct { byte bytes[10]; } digest;
	memcpy(&digest, trailer->digest, sizeof(digest));
	trailer->signed_part.sequence_high = (word)(sequence >> 16);
	trailer->signed_part.index = ((s_block8 *)header)[1].low;
	trailer->signed_part.zero = 0;
	if (!function_3d0043(channel->send.hash_key, 16, data + size, (extra - common + rest + 11) & ~3, data, size, &digest, sizeof(digest)))
		return 0;
	if (size > 0)
	{
		if (size & 7)
			return 0;
		s_block8 vector;
		function_3d0ce2(&channel->send.vector, sequence, &vector);
		function_3d0b83(0, channel->send.cipher_key, channel->send_key_size, &vector, data, size);
	}
	return 1;
}

dword c_stack::function_3d17c7(void *out)
{
	s_console_address *console = (s_console_address *)out;
	s_irql irql;
	irql.raise();
	memset(console, 0, sizeof(*console));
	console->address = address.value;
	console->mac = mac;
	dword result = 0;
	if (link_state & 1)
	{
		if (online_state == 5)
			result = 4;
		else if (online_state == 12 || online_state == 13 || online_state == 14)
			result = 8;
		else
			result = online_state == 0x16 ? 0x30 : 2;
		if (field_8d0[0].value != 0)
			result |= 0x20;
		if (field_8e0[0].value != 0)
			result |= 0x40;
		if (logon_state >= 6 && server != 0)
		{
			console->online_address = server->outside.address;
			console->online_port = *online_port(server);
			memcpy(console->online_id, server->outside.online_id, sizeof(console->online_id));
			result |= 0x80;
		}
		if (link_state & 0x80000000)
			result |= 0x8000;
	}
	irql.lower();
	return result;
}

long c_stack::function_3d18d5(const char *name, void *out)
{
	const s_console_address *console = (const s_console_address *)name;
	if (s_ip_address(console->address).function_3d0846() && s_ip_address(console->online_address).function_3d0846() && console->online_port != 0)
	{
		*(s_block8 *)out = *(const s_block8 *)&console->online_id[8];
		return 0;
	}
	((s_block8 *)out)->low = 0;
	((s_block8 *)out)->high = 0;
	return k_error_invalid;
}

void c_stack::function_3d192c()
{
	if (logon_state != 7)
		return;
	s_channel *channel = channels;
	for (dword count = parameters.max_channels; count > 0; count--)
	{
		if ((channel->flags & _channel_server)
			&& (channel->state == _channel_renewing || (channel->state >= _channel_connecting && channel->state <= _channel_challenged)))
			return;
		channel++;
	}
	logon_state = 6;
	KeSetEvent((KEVENT *)logon_event, 1, 0);
}

long c_stack::function_3d197f(dword index)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	long result = index < 4 ? services[index].messages[1] : 0;
	KfLowerIrql(irql);
	return result;
}

// the first dword of a message: its size - 1 in the low 2 bits, its place in the next 5, a stamp in the high 24
long c_stack::function_3d19ad(dword index, long messages, dword count)
{
	long result;
	s_irql irql;
	irql.raise();
	if (index < 4)
	{
		s_service *service = &services[index];
		dword *list = (dword *)messages;
		dword left = count;
		while (left > 0)
		{
			dword header = *list;
			dword place = (header >> 2) & 0x1f;
			dword size = (header & 3) + 1;
			dword *entry = &service->messages[place];
			if (size > left || size + place > 15)
				break;
			dword own = *entry;
			dword stamp = own & 0xffffff00;
			if ((own & 0xffffff00) > 0 && (((own >> 2) & 0x1f) != place || (own & 3) != size - 1))
				break;
			if (stamp > 0)
				memcpy(list, entry, size * 4);
			else
			{
				*list = header & 0x7f;
				if (size > 1)
					memset(list + 1, 0, size * 4 - 4);
			}
			list += size;
			left -= size;
		}
		result = 1;
	}
	else
		result = 0;
	irql.lower();
	return result;
}

long c_stack::function_3d1a9b(dword index, long messages, dword count)
{
	long result;
	s_irql irql;
	irql.raise();
	if (index < 4)
	{
		s_service *service = &services[index];
		dword *list = (dword *)messages;
		dword left = count;
		long changed = 0;
		while (left > 0)
		{
			dword header = *list;
			dword place = (header >> 2) & 0x1f;
			dword size = (header & 3) + 1;
			dword *entry = &service->messages[place];
			dword stamp = header & 0xffffff00;
			if (size > left)
				break;
			if (stamp != 0 && size + place <= 15 && stamp > (*entry & 0xffffff00))
			{
				memcpy(entry, list, size * 4);
				changed = 1;
			}
			list += size;
			left -= size;
		}
		if (changed)
			for (long i = 0; i < 3; i++)
				if (service->events[i] != 0)
					KeSetEvent((KEVENT *)service->events[i], 1, 0);
		result = 1;
	}
	else
		result = 0;
	irql.lower();
	return result;
}

long c_stack::function_3d1b75(dword index, long handle)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (index < 4)
	{
		s_service *service = &services[index];
		long i = 0;
		void *event = reference_event(handle);
		for (; i < 3; i++)
			if (service->events[i] == 0)
			{
				service->events[i] = event;
				KfLowerIrql(irql);
				return i + 1;
			}
		ObfDereferenceObject(event);
	}
	KfLowerIrql(irql);
	return 0;
}

long c_stack::function_3d1bf3(dword index, dword number)
{
	long result;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (index < 4 && number > 0 && number <= 3)
	{
		s_service *service = &services[index];
		if (service->events[number - 1] != 0)
		{
			ObfDereferenceObject(service->events[number - 1]);
			service->events[number - 1] = 0;
			result = 1;
			goto done;
		}
	}
	result = 0;
done:
	KfLowerIrql(irql);
	return result;
}

long c_stack::function_3d1c46(dword rate, dword ahead)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	send_rate = rate != 0 ? MINIMUM(MAXIMUM(rate, 4000), 100000000) : 0;
	send_ahead = MINIMUM(MAXIMUM(ahead, 1), 3600) * 1000;
	send_tick = KeTickCount;
	KfLowerIrql(irql);
}

long c_stack::function_3d1ccc()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	KeQuerySystemTime(&system_time);
	KfLowerIrql(irql);
}

long c_stack::function_3d1cef(long timer_data, long handle, dword delay)
{
	s_irql irql;
	irql.raise();
	s_event_timer *timer = (s_event_timer *)timer_data;
	if (timer->callback == 0)
		timer->initialize(&c_stack::function_3d0cba);
	if (timer->event != 0)
	{
		ObfDereferenceObject(timer->event);
		timer->event = 0;
	}
	if (delay != 0xffffffff)
	{
		dword passed = KeTickCount - last_tick_count;
		if (passed > 200)
			passed = 200;
		dword left = 200 - passed;
		delay += 25;
		delay = delay < left ? 0 : (delay - left + 199) * 5 / 1000;
		delay = delay + time + 1;
		timer->event = reference_event(handle);
	}
	function_3cfefc(timer, delay);
	irql.lower();
}

void c_stack::function_3d1db3(s_packet *packet, s_route **cache)
{
	s_ip_header *ip = (s_ip_header *)packet->data;
	s_ip_address destination = ip->destination;
	dword header_size = (ip->version & 0xf) << 2;
	dword size = packet->size;
	ip->checksum = 0;
	ip->size = _byteswap_ushort((word)size);
	ip->checksum = (word)~function_3dfe90(0, ip, header_size);
	size -= header_size;
	s_pseudo_header pseudo;
	if (packet->has_datagram() || (packet->flags & 7) >= 4)
	{
		s_udp_header *udp = (s_udp_header *)((byte *)ip + header_size);
		pseudo.source = ip->source.value;
		pseudo.destination = destination.value;
		pseudo.zero = 0;
		pseudo.protocol = 0x11;
		pseudo.size = _byteswap_ushort((word)size);
		udp->size = pseudo.size;
		udp->checksum = 0;
		dword sum = ~function_3dfe90(function_3dfe90(0, &pseudo, sizeof(pseudo)), udp, size);
		udp->checksum = (word)(sum - (sum == 0));
	}
	else if (packet->has_stream())
	{
		s_tcp_header *tcp = (s_tcp_header *)((byte *)ip + header_size);
		pseudo.source = ip->source.value;
		pseudo.destination = destination.value;
		pseudo.zero = 0;
		pseudo.protocol = 6;
		pseudo.size = _byteswap_ushort((word)size);
		tcp->fields.urgent = 0;
		tcp->fields.checksum = 0;
		tcp->fields.checksum = (word)~function_3dfe90(function_3dfe90(0, &pseudo, sizeof(pseudo)), tcp, size);
	}
	if (packet->flags & 0x80000000)
	{
		packet->flags &= 0x7fffffff;
		function_3dc87d(packet, 0);
		return;
	}
	if (!(packet->flags & 0x4000000) && destination.value != address.value && (destination.value & 0xff) != 0x7f
		&& destination.value != 0xffffffff && !destination.multicast())
	{
		if (online_state == 0x16)
		{
			packet->flags |= 0x80000;
			s_ethernet_header *ethernet = (s_ethernet_header *)packet->function_3d03ea();
			struct s_ppp { byte version, code; word session, size, protocol; } *header = (s_ppp *)(ethernet + 1);
			ethernet->destination = ppp_mac;
			ethernet->source = mac;
			ethernet->type = ppp_type;
			header->version = 0x11;
			header->code = 0;
			header->session = ppp_session;
			header->size = _byteswap_ushort(packet->size + 2);
			header->protocol = 0x2100;
		}
		else
		{
			s_route *route = cache != 0 ? *cache : 0;
			if (route == 0 || (route->flags & 1))
			{
				if (route != 0)
					function_3d0a69(route);
				route = function_3d108e(destination);
				if (cache != 0)
					*cache = route;
				if (route == 0)
				{
					function_3dc87d(packet, 0);
					return;
				}
			}
			if (!(route->flags & 8))
				destination.value = route->gateway;
			if (cache == 0)
				function_3d0a69(route);
		}
	}
	function_3dc87d(packet, destination);
}

void c_stack::function_3d1fe7()
{
	s_route *route = (s_route *)routes.Flink;
	if (route == 0)
		return;
	while (route != (s_route *)&routes)
	{
		s_route *next = route->next;
		function_3d1063(route);
		route = next;
	}
}

long c_stack::function_3d2010(long address, long console_out, long id_out)
{
	s_console_address *console = (s_console_address *)console_out;
	s_block8 *id = (s_block8 *)id_out;
	if (console != 0)
		memset(console, 0, sizeof(*console));
	if (id != 0)
		memset(id, 0, sizeof(*id));
	if (address == 0x100007f)
	{
		if (console != 0)
			function_3d17c7(console);
		return 0;
	}
	long result;
	s_irql irql;
	irql.raise();
	s_channel *channel = function_3d14be(address);
	if (channel != 0 && channel->state != _channel_closed && !(channel->flags & _channel_server))
	{
		if (console != 0)
			*console = channel->console;
		if (id != 0)
			*id = channel->key->id;
		result = 0;
	}
	else
		result = k_error_invalid;
	irql.lower();
	return result;
}
