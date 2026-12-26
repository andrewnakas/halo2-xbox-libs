// Network library: giving up a key, connecting and closing by address, end of the security layer, the way of a packet
// through a channel, logon to the online service, probes of the router, the messages that build a channel.
// @flags /O1 /Oi
#include "xnet.h"
#pragma warning(disable: 4716)

enum { k_port = 0x20c };         // 3074 in network order
enum { k_low_address = 0x1000000 };   // 0.0.0.1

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

struct s_server_answer            // 0x40 bytes, attributes follow: 0x5803
{
	s_attribute header;
	word field_4;
	word flags;                   // 0x6: 1 = short cipher keys, 2 = long ones
	dword index;                  // 0x8: address of our channel
	dword remote_index;           // 0xc
	s_block8 nonce;               // 0x10
	s_block8 remote_nonce;        // 0x18
	byte online_id[20];           // 0x20: from here on encrypted
	dword address;                // 0x34
	word port;                    // 0x38
	word lost_delay;              // 0x3a: in seconds
	word keep_alive_delay;        // 0x3c
	word zero;                    // 0x3e
};

#define CHANNEL_OF_TIMER(entry) ((s_channel *)((byte *)(entry) - 0x34))

// the event of a handle; 0 if there is none
__forceinline void *reference_event(long &handle)
{
	if (handle != 0 && ObReferenceObjectByHandle((HANDLE)handle, &ExEventObjectType, (void **)&handle) == 0)
		return (void *)handle;
	return 0;
}

__forceinline void free_memory(void *memory)
{
	if (memory != 0)
		ExFreePool(memory);
}

__forceinline byte tries_of(c_stack *stack, const s_channel *channel)
{
	return channel->flags & _channel_server ? stack->parameters.server_tries : stack->parameters.connect_tries;
}

__forceinline byte seconds_of(c_stack *stack, const s_channel *channel)
{
	return channel->flags & _channel_server ? stack->parameters.server_seconds : stack->parameters.connect_seconds;
}

__forceinline void start_timer(c_stack *stack, s_channel *channel)
{
	dword now = stack->time;
	stack->function_3cfefc(&channel->timer, now + seconds_of(stack, channel) * 5);
}

// an address that a side made up: three bytes of number and place, then 0
__forceinline bool is_index(dword index) { return (index & 0xffffff00) != 0 && (byte)index == 0; }

long c_stack::function_3d35d5(const void *id)
{
	long result;
	s_irql irql;
	irql.raise();
	s_security_key *key = (s_security_key *)function_3d0abc(id);
	if (key == 0)
		result = k_error_invalid;
	else
	{
		function_3d8269(key->field_f0);
		key->field_f0 = 0;
		dword count = parameters.max_channels;
		security_key_count--;
		s_security_key *last = &((s_security_key *)security_keys)[security_key_count];
		s_channel *channel = channels;
		*key = *last;
		for (; count > 0; count--)
		{
			if (channel->state != _channel_free)
			{
				if (channel->key == key)
					function_3d2b81(channel, 1);
				else if (channel->key == last)
					channel->key = key;
			}
			channel++;
		}
		result = 0;
	}
	irql.lower();
	return result;
}

long c_stack::function_3d3699(void *address)
{
	long result;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_channel *channel = function_3d14be((dword)address);
	if (channel == 0)
		{
			result = k_error_invalid;
			goto done;
		}
	if (channel == server)
		{
			result = k_error_invalid;
			goto done;
		}
	if (!(channel->flags & (_channel_local | _channel_online)))
	{
		function_3d2b81(channel, 1);
		result = 0;
	}
	else if (channel->state == _channel_closed)
	{
		result = k_error_invalid;
	}
	else
	{
		function_3d2a9b(channel, 1);
		result = 0;
	}
done:
	KfLowerIrql(irql);
	return result;
}

long c_stack::function_3d36f5(long client)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (client == 0)
		function_3d30ee();
	this->client = (c_client *)client;
	KfLowerIrql(irql);
}

void c_stack::function_3d3725()
{
	function_3d3236();
	if (flags & 0x100000)
	{
		function_3d9513();
		function_3d1fe7();
		function_3d1042();
		if (security_keys != 0)
		{
			dword count = security_key_count;
			s_security_key *key = &((s_security_key *)security_keys)[count - 1];
			for (; count > 0; count--)
			{
				function_3d35d5(key);
				key--;
			}
			free_memory(security_keys);
		}
		if (channels != 0)
		{
			s_channel *channel = channels;
			for (dword count = parameters.max_channels; count > 0; count--)
			{
				function_3d2b81(channel, 0);
				channel++;
			}
			free_memory(channels);
		}
	}
	function_3dd052(0x1000000);
	function_3dc841();
}

void c_stack::function_3d37e6(s_packet *packet, s_ip_address address, word port, void *data, dword size)
{
	s_invite_message *invite = (s_invite_message *)data;
	word invite_size = invite->size;
	if (invite_size < sizeof(*invite))
		return;
	if (invite->type == 0x5805 && (invite->flags & 2))
	{
		function_3d8af1(packet, address, port, data, size);
		return;
	}
	s_security_key *key = (s_security_key *)function_3d0abc(&invite->key_id);
	if (key == 0)
		return;
	const byte *hash_key = key->key;
	if (!function_3d0043(hash_key, 16, invite, 0x22, invite + 1, invite_size - sizeof(*invite), invite->digest, sizeof(invite->digest)))
		return;
	word type = invite->type;
	if (type == 0x5804)
	{
		// a console wants to come in: a packet to it opens the way through the router
		s_packet *answer = function_3d0732('qTEN', 0x40003, invite->size + 4, 0, 0, 0);
		if (answer == 0)
			return;
		answer->function_3d03ea();
		s_ip_header *ip = (s_ip_header *)answer->data;
		struct s_udp { word source, destination, size, checksum; dword index; } *udp = (s_udp *)(ip + 1);
		s_invite_message *message = (s_invite_message *)(udp + 1);
		function_3d0fec(answer, *(s_ip_address *)&invite->address, 17);
		ip->source = this->address;
		udp->index = 0;
		s_port own = this->port;
		answer->function_3d040e(own, *(s_port *)&invite->port);
		memcpy(message, invite, invite->size);
		message->field_4 = 0;
		message->type = 0x5805;
		function_3d0003(hash_key, 16, message, 0x22, message + 1, message->size - sizeof(*message), message->digest, sizeof(message->digest));
		function_3d1db3(answer, 0);
	}
	else if (type == 0x5805 && (invite->flags & 1))
	{
		s_channel *channel = function_3d14be(invite->index);
		if (channel != 0 && channel->state == _channel_connecting && (channel->flags & _channel_online)
			&& memcmp(&channel->nonce, &invite->nonce, sizeof(channel->nonce)) == 0)
		{
			channel->remote_address = address;
			channel->remote_port = port;
			function_3d3286(channel, 1);
		}
	}
}

void c_stack::function_3d398b(s_channel *channel)
{
	if (channel->state == _channel_new)
	{
		channel->state = _channel_connecting;
		channel->tries = tries_of(this, channel);
		function_3d14fb(channel);
		function_3d038e(&channel->nonce, sizeof(channel->nonce));
		start_timer(this, channel);
	}
	if (channel->flags & _channel_server)
		function_3d25bb(channel);
	else if (channel->flags & _channel_direct)
		function_3d23ec(channel);
	else
		function_3d3286(channel, 0);
}

long c_stack::function_3d3a13(void *address)
{
	long result;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_channel *channel = function_3d14be((dword)address);
	if (channel == 0)
		goto invalid;
	if (channel != server)
	{
		if (channel->state == _channel_closed)
		{
			if (!(channel->flags & _channel_server))
			{
invalid:
				result = k_error_invalid;
				goto done;
			}
			channel->state = _channel_new;
		}
		if (channel->state == _channel_new)
			function_3d398b(channel);
	}
	result = 0;
done:
	KfLowerIrql(irql);
	return result;
}

void c_stack::function_3d3a6b(s_channel *channel, s_packet *packet)
{
	if (channel->state == _channel_new)
		function_3d398b(channel);
	channel->waiting.function_3cfe92(packet);
}

void c_stack::function_3d3a8c(s_timer *timer)
{
	s_channel *channel = CHANNEL_OF_TIMER(timer);
	if (channel->tries == 0)
	{
		function_3d2a9b(channel, 0);
		return;
	}
	channel->tries--;
	start_timer(this, channel);
	if (channel->state == _channel_renewing)
		function_3d298f(channel);
	else if (channel->state == _channel_challenged)
		function_3d27a0(channel, 0x530a, field_d1c->digest, 0x128, 0, 0);
	else
		function_3d398b(channel);
}

long c_stack::function_3d3b16(long address, long ids_in, long handle)
{
	s_irql irql;
	irql.raise();
	send_tick = KeTickCount;
	void *event = reference_event(handle);
	logon_event = event;
	if (event != 0)
	{
		if (address != 0)
		{
			server = function_3d14be(address);
			if (server != 0 && (server->flags & _channel_server))
			{
				const s_block8 *ids = (const s_block8 *)ids_in;
				if (ids != 0)
				{
					s_service *service = services;
					for (s_service *end = service + 4; service < end; service++, ids++)
						service->id = *ids;
				}
				logon_state = 2;
				function_3d398b(server);
			}
			else
			{
				server = 0;
				logon_state = 1;
				KeSetEvent((KEVENT *)event, 1, 0);
			}
		}
		else
		{
			logon_state = 6;
			KeSetEvent((KEVENT *)event, 1, 0);
		}
	}
	irql.lower();
}

struct s_changes { byte bits[4]; };

long c_stack::function_3d3c01(const qword *ids)
{
	long result;
	s_irql irql;
	irql.raise();
	if (ids == 0)
	{
		result = 0;
		goto done;
	}
	if (logon_state != 6)
	{
		result = 0;
		goto done;
	}
	{
		logon_state = 7;
		struct s_watch { s_service services[4]; union { byte changes[4]; dword any_change; }; } *watch = (s_watch *)services;
		s_service new_services[4];
		byte new_changes[4];
		memset(new_services, 0, sizeof(new_services));
		memset(new_changes, 0, sizeof(new_changes));
		for (dword i = 0; i < 4; i++)
		{
			dword j = 0;
			for (s_service *service = services; service < &services[4]; service++, j++)
				if (*(qword *)&service->id != 0 && *(qword *)&service->id == ids[i])
				{
					new_changes[i] = watch->changes[j];
					new_services[i] = *service;
					memset(service, 0, sizeof(*service));
					break;
				}
			*(qword *)&new_services[i].id = ids[i];
		}
		memcpy(services, new_services, sizeof(services));
		any_change = *(dword *)new_changes;
		s_channel *channel = channels;
		for (dword count = parameters.max_channels; count > 0; count--)
		{
			if ((channel->flags & _channel_server) && channel->state > _channel_new)
			{
				if (channel->state == _channel_connecting)
				{
					function_3d2a9b(channel, 0);
					channel->state = _channel_new;
					function_3d398b(channel);
				}
				else
					function_3d298f(channel);
			}
			channel++;
		}
		function_3d192c();
		result = 1;
	}
done:
	irql.lower();
	return result;
}

// asks a second server how it sees this console: tells whether the router gives the same port to all targets.
// 0: no router, 1: open, 2: no answer, 3: a new port for each target, 4: not known yet
long c_stack::function_3d3d5c(long other_address, long close)
{
	long result;
	s_irql irql;
	irql.raise();
	if (probe_state > 0)
	{
		if (probe_state == 4)
		{
			s_channel *channel = probe;
			if (channel->state >= _channel_open)
			{
				byte seconds = seconds_of(this, channel);
				dword now = time;
				if (now - probe_time > (dword)(seconds * 5))
				{
					if (probe_tries == 0)
					{
						probe_state = 2;
						if (close)
							function_3d2a9b(channel, 0);
						probe = 0;
					}
					else
					{
						probe_tries--;
						probe_time = now;
						function_3d2a84(channel);
					}
				}
			}
			else
			{
				probe_state = 1;
				if (close)
					function_3d2a9b(channel, 0);
				probe = 0;
			}
		}
		else
		{
			if (probe != 0 && close)
				function_3d2a9b(probe, 0);
			probe = 0;
		}
		result = probe_state;
	}
	else
	{
		s_channel *first = server;
		if (first == 0)
		{
			s_channel *pending = 0;
			s_channel *fresh = 0;
			first = channels;
			for (dword count = parameters.max_channels; count > 0; count--)
			{
				if (first->state != _channel_free && (first->flags & _channel_server) && first->client_id != 0x11 && first->client_id != 0x14)
				{
					if (first->state >= _channel_open)
						goto found;
					if (pending == 0 && first->state >= _channel_connecting && first->state <= _channel_challenged)
						pending = first;
					else if (fresh == 0 && first->state == _channel_new)
						fresh = first;
				}
				first++;
			}
			if (pending != 0)
			{
				result = 4;
				goto done;
			}
			if (fresh != 0)
			{
				function_3d398b(fresh);
				result = 4;
				goto done;
			}
			result = 3;
			goto done;
		}
		else
found:
		if (first->outside.address == address.value)
			result = 0;
		else if (field_91e != 0 && (field_8cd & 1))
		{
			probe_state = 1;
			result = 1;
		}
		else
		{
			s_channel *channel = probe;
			if (channel == 0)
			{
				channel = function_3d14be(other_address);
				if (channel == 0 || !(channel->flags & _channel_server) || channel->remote_address.value == first->remote_address.value)
				{
					result = 1;
					goto done;
				}
			}
			if (channel->state >= _channel_open)
			{
				if (channel->outside.port != first->outside.port)
				{
					probe_state = 3;
					if (probe != 0 && close)
						function_3d2a9b(probe, 0);
					probe = 0;
				}
				else
				{
					probe_state = 4;
					probe_tries = tries_of(this, channel) - 1;
					probe_time = time;
					probe = channel;
					function_3d2a84(channel);
				}
				result = probe_state;
			}
			else if (channel->state >= _channel_connecting && channel->state <= _channel_challenged)
			{
				result = 4;
				goto done;
			}
			else if (channel->state == _channel_new)
			{
				function_3d398b(channel);
				probe = channel;
				result = 4;
				goto done;
			}
			else
			{
				if (probe != 0 && close)
					function_3d2a9b(probe, 0);
				probe = 0;
				result = 1;
			}
		}
	}
done:
	irql.lower();
	return result;
}

void c_stack::function_3d3ff7(s_packet *packet, s_route **route)
{
	s_ip_header *ip = (s_ip_header *)packet->data;
	dword destination = ip->destination.value;
	if ((byte)destination == 0x7f || destination == address.value)
	{
		ip->source.value = destination;
		function_3d1db3(packet, route);
		return;
	}
	if ((packet->flags & 7) >= 4)
	{
		if (destination == 0xffffffff)
		{
			function_3d2100(packet, 0, 0);
			return;
		}
		s_channel *channel = function_3d14be(destination);
		if (channel != 0 && channel->state != _channel_closed)
		{
			if (channel->state >= _channel_open)
			{
				function_3d2100(packet, channel, route);
				return;
			}
			if (!(channel->flags & _channel_server) || logon_state >= 6)
			{
				function_3d3a6b(channel, packet);
				return;
			}
		}
	}
	else if (packet->flags & 0x10000000)
	{
		ip->source = address;
		function_3d1db3(packet, route);
		return;
	}
	function_3dc87d(packet, 0);
}

void c_stack::function_3d409b(s_packet *packet, s_ip_address destination, byte protocol, s_route **route)
{
	function_3d0fec(packet, destination, protocol);
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	function_3d3ff7(packet, route);
	KfLowerIrql(irql);
}

s_channel *c_stack::function_3d40d3()
{
	s_channel *channel = channels;
	dword count = parameters.max_channels;
	while (count > 0 && channel->state != _channel_free)
	{
		channel++;
		count--;
	}
	if (count == 0)
	{
		s_channel *oldest = 0;
		channel = channels;
		for (count = parameters.max_channels; count > 0; count--, channel++)
			if (channel->state == _channel_closed && (channel->flags & (_channel_local | _channel_online))
				&& (oldest == 0 || channel->receive_time < oldest->receive_time))
				oldest = channel;
		channel = oldest;
		if (channel == 0)
			return 0;
		function_3d2b81(channel, 0);
	}
	channel->timer.next = 0;
	channel->timer.time = 0xffffffff;
	channel->timer.callback = &c_stack::function_3d3a8c;
	channel_number++;
	if (channel_number == 0)
		channel_number = 1;
	byte place = (byte)(channel - channels);
	word number = channel_number;
	channel->state = _channel_new;
	channel->address = _byteswap_ulong((number << 8) | place);
	function_3d14fb(channel);
	return channel;
}

s_channel *c_stack::function_3d4191(const s_console_address *console, s_security_key *key)
{
	s_channel *channel = function_3d40d3();
	if (channel != 0)
	{
		channel->flags = _channel_local;
		channel->console = *console;
		channel->key = key;
		channel->receive_key_size = 8;
		channel->send_key_size = 8;
		channel->remote_address.value = k_low_address;
		channel->remote_port = k_port;
		if ((*(byte *)&key->id & 0xe0) == 0x80)
		{
			channel->remote_address.value = 0;
			channel->remote_port = 0;
			channel->flags = _channel_online;
		}
	}
	return channel;
}

s_channel *c_stack::function_3d41fe(dword address, dword client_id)
{
	s_channel *channel = function_3d40d3();
	if (channel != 0)
	{
		channel->flags = _channel_server;
		channel->client_id = client_id;
		channel->receive_key_size = 24;
		channel->send_key_size = 24;
		channel->remote_address.value = address;
		channel->remote_port = k_port;
	}
	return channel;
}

s_channel *c_stack::function_3d423e(const s_server_address *server, dword client_id, const s_block8 *ticket_id)
{
	s_channel *channel = function_3d40d3();
	if (channel != 0)
	{
		channel->flags = _channel_direct;
		channel->client_id = client_id;
		channel->receive_key_size = 24;
		channel->send_key_size = 24;
		channel->remote_address.value = server->address;
		channel->remote_port = server->port;
		channel->ticket_id = ticket_id;
	}
	return channel;
}

void c_stack::function_3d428d(s_channel *channel)
{
	while (channel->waiting.head != 0)
	{
		s_packet *packet = channel->waiting.function_3cfeae();
		function_3d3ff7(packet, 0);
	}
}

void c_stack::function_3d42b5(s_channel *channel, long tell)
{
	channel->state = _channel_open;
	if (channel->flags & _channel_server)
	{
		function_3d192c();
		if (channel->field_128 > 0)
			function_3d8e9f(channel);
	}
	if (channel->waiting.head != 0)
		function_3d428d(channel);
	else if (tell)
		function_3d27a0(channel, 0x5301, 0, 0, 0, 0);
}

void c_stack::function_3d430a(s_packet *packet, s_ip_address address, word port, void *data, dword size)
{
	s_key_message *message = (s_key_message *)data;
	if (message->size < sizeof(*message))
		return;
	const byte *id = (const byte *)&message->key_id;
	byte type = *id & 0xe0;
	if ((*id & 0xe0) == 0x80 && server == 0)
		return;
	s_channel *channel = 0;
	s_security_key *key;
	if (message->type == 0x5800)
	{
		key = (s_security_key *)function_3d0abc(id);
		if (key == 0)
			return;
		if (!is_index(message->index))
			return;
	}
	else
	{
		channel = function_3d14be(message->index);
		if (channel == 0 || address.value == 0 || port == 0 || !(channel->flags & (_channel_local | _channel_online)))
			return;
		if (message->time <= channel->peer.time)
			return;
		if (channel->state != _channel_connecting && channel->state != _channel_open)
			return;
		if (memcmp(&channel->nonce, &message->nonce, sizeof(channel->nonce)) != 0)
			return;
		key = channel->key;
		if (memcmp(key, id, sizeof(s_block8)) != 0)
			return;
		if (!is_index(message->remote_index))
			return;
	}
	const s_attribute *number = 0;
	if (type != 0x80)
	{
		number = function_3d00b4((const s_attribute *)message, size, 0x5880);
		if (number == 0 || number->size != 0x64)
			return;
		if (function_3d00de((const byte *)(number + 1)))
			return;
	}
	const s_attribute *digest = function_3d00b4((const s_attribute *)message, size, 0x5881);
	if (digest == 0 || digest->size != 0x18)
		return;
	if ((dword)((const byte *)digest - (const byte *)message + digest->size) != size)
		return;
	const byte *hash_key = key->key;
	if (!function_3d0043(hash_key, 16, message, (const byte *)digest - (const byte *)message, 0, 0, digest + 1, 20))
		return;
	const s_console_address *sender = &message->consoles[0];
	function_3d0b83(0, key->cipher_key, sizeof(key->cipher_key), &message->vector, message->consoles, sizeof(message->consoles));
	s_console_address own;
	function_3d17c7(&own);
	const s_console_address *mine = message->type == 0x5800 ? &message->consoles[1] : sender;
	if (memcmp(&own, mine, sizeof(own)) != 0)
	{
		if (*id & 0xe0)
			return;
		if (memcmp(&own.mac, &mine->mac, sizeof(own.mac)) != 0)
			return;
	}
	const s_console_address *other = message->type == 0x5800 ? sender : &message->consoles[1];
	if (!(*id & 0xe0))
	{
		s_ethernet_header *ethernet = (s_ethernet_header *)packet->function_3d03ea();
		if (memcmp(&ethernet->source, &other->mac, sizeof(other->mac)) != 0)
			return;
	}
	if ((*id & 0xe0) == 0x80)
	{
		if (!s_ip_address(other->address).function_3d0846() || !s_ip_address(other->online_address).function_3d0846() || other->online_port == 0)
			return;
	}
	if (message->type == 0x5800)
	{
		s_channel *channel = function_3d137b(sender, id);
		if (channel != 0)
		{
			if (message->time <= channel->peer.time)
				return;
			if (channel->state == _channel_connecting)
			{
				// both ask at the same time: the lower hardware address wins
				int order = memcmp(&mac, &message->consoles[0].mac, sizeof(mac));
				if (order > 0)
					return;
			}
			if (channel->state != _channel_new && channel->state != _channel_connecting
				&& (channel->state != _channel_answering || memcmp(&channel->nonce, &message->nonce, sizeof(channel->nonce)) != 0))
			{
				channel->flags |= _channel_closing;
				function_3d2a9b(channel, 0);
			}
			if (channel->state == _channel_closed)
			{
				function_3d2b81(channel, 0);
				channel = 0;
			}
		}
		if (channel == 0)
		{
			channel = function_3d4191(&message->consoles[0], key);
			if (channel == 0)
				return;
		}
		if (channel->state != _channel_answering)
		{
			channel->state = _channel_answering;
			channel->tries = tries_of(this, channel);
			channel->remote_index = message->index;
			function_3d14fb(channel);
			channel->nonce = message->nonce;
			function_3d038e(&channel->remote_nonce, sizeof(channel->remote_nonce));
			function_3d152d(channel, &own, hash_key, 16, key->private_number, key->public_number, number != 0 ? (const byte *)(number + 1) : 0, 0);
			start_timer(this, channel);
		}
		channel->peer.time = message->time;
		if ((channel->flags & _channel_online) && address.value != 0 && (word)(dword &)port != 0)
		{
			channel->remote_address = address;
			channel->remote_port = (word)(dword &)port;
		}
		function_3d3286(channel, 0);
	}
	else
	{
		channel->peer.time = message->time;
		if (channel->flags & _channel_online)
		{
			channel->remote_address = address;
			channel->remote_port = port;
		}
		if (channel->state != _channel_open || memcmp(&channel->remote_nonce, &message->remote_nonce, sizeof(channel->remote_nonce)) != 0)
		{
			channel->remote_nonce = message->remote_nonce;
			channel->remote_index = message->remote_index;
			function_3d152d(channel, &own, hash_key, 16, key->private_number, key->public_number, number != 0 ? (const byte *)(number + 1) : 0, 1);
			function_3cfefc(&channel->timer, 0xffffffff);
		}
		function_3d42b5(channel, 1);
	}
}

// the cipher works on blocks of 8 bytes
__forceinline bool is_whole(dword size) { return (size & 7) == 0; }

void c_stack::function_3d480f(s_packet *packet, s_ip_address address, word port, void *data, dword size)
{
	s_server_answer *message = (s_server_answer *)data;
	if (message->header.size < sizeof(*message))
		return;
	s_channel *channel = function_3d14be(message->index);
	if (channel == 0 || !(channel->flags & _channel_server) || channel->state != _channel_connecting)
		return;
	if (memcmp(&channel->nonce, &message->nonce, sizeof(channel->nonce)) != 0)
		return;
	if (!is_index(message->remote_index))
		return;
	const s_attribute *attribute = function_3d00b4(&message->header, size, 0x5880);
	if (attribute == 0 || attribute->size != 0x64)
		return;
	const byte *number = (const byte *)(attribute + 1);
	if (function_3d00de(number))
		return;
	const s_attribute *ticket = function_3d00b4(&message->header, size, 0x5883);
	if (ticket == 0)
		return;
	if ((const byte *)ticket - (const byte *)message + ticket->size != size)
		return;
	s_client_session *session = client != 0 ? client->function_3a3a09(channel->client_id) : 0;
	if (session == 0)
		return;
	byte digest[20];
	if (!client->function_3a3a35(channel->client_id, channel->server.times, channel->server.count < 8 ? channel->server.count : 8,
		digest, sizeof(digest), ticket + 1, ticket->size - 4))
		return;
	const byte *session_key = session->key;
	if (!function_3d0043(session_key, 16, message, (const byte *)ticket - (const byte *)message, 0, 0, digest, sizeof(digest)))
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
	function_3d152d(channel, 0, session_key, 16, ((s_client_session *volatile &)session)->private_number, session->public_number, number, 1);
	function_3d0b83(0, channel->receive.cipher_key, 24, &channel->remote_nonce, message->online_id, 0x20);
	if (message->zero != 0)
		return;
	channel->remote_index = message->remote_index;
	struct s_times { dword receive, send, keep_alive, keep_alive_delay, lost_delay; } *times = (s_times *)&channel->receive_time;
	times->keep_alive_delay = message->keep_alive_delay * 5;
	times->lost_delay = message->lost_delay * 5;
	memcpy(channel->outside.online_id, message->online_id, sizeof(channel->outside.online_id));
	channel->outside.address = message->address;
	channel->outside.port = message->port;
	function_3cfefc(&channel->timer, 0xffffffff);
	if (channel == server)
	{
		const s_attribute *question = function_3d00b4(&message->header, size, 0x5887);
		if (question != 0 && question->size >= 0x11c && question->size <= 0x91c && is_whole(question->size - 4))
		{
			function_3d0b83(0, channel->receive.cipher_key, 24, &channel->remote_nonce, (void *)(question + 1), question->size - 4);
			memcpy(field_d1c, question, question->size);
			memset((byte *)field_d1c + 0x91c, 0, 0x12c);
			logon_state = 3;
			channel->state = _channel_challenged;
		}
		else
			logon_state = 6;
		KeSetEvent((KEVENT *)logon_event, 1, 0);
	}
	if (channel->state != _channel_challenged)
		function_3d42b5(channel, 1);
}
