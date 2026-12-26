// Network library: the answers to the quality probes and the start of a set of probes; the start of the network settings:
// comparison of names, what the program sees of the settings, the settings kept on the disk, requests for an address (DHCP).
// @flags /O1 /Oi
#include "xnet.h"

extern "C"
{
	unsigned int __cdecl strlen(const char *);
	int __cdecl _wcsnicmp(const wchar_t *, const wchar_t *, unsigned int);
	int __stdcall MultiByteToWideChar(unsigned int page, dword flags, const char *from, int from_size, wchar_t *to, int to_size);
}
#pragma intrinsic(strlen)

struct s_attribute { word type; word size; };   // size with this header

#pragma pack(push, 1)
struct s_reply_message            // 0x27 bytes, data follows
{
	s_attribute header;
	word field_4;
	s_block8 set_id;              // 0x6
	word target;                  // 0xe
	byte probe;                   // 0x10
	byte flags;                   // 0x11: 1 = second of a pair, 4 = data only, 8 = no data, 16 = not enabled
	dword delay;                  // 0x12
	dword gap;                    // 0x16
	byte padding;                 // 0x1a
	byte digest[12];              // 0x1b
	byte data[1];                 // 0x27
};

struct s_lease_message            // 0xf0 bytes and the options
{
	byte operation;
	byte hardware_type;           // 0x1
	byte hardware_size;           // 0x2
	byte hops;                    // 0x3
	dword transaction;            // 0x4
	word seconds;                 // 0x8
	word flags;                   // 0xa
	dword client_address;         // 0xc
	dword your_address;           // 0x10
	dword server_address;         // 0x14
	dword relay_address;          // 0x18
	s_mac mac;                    // 0x1c
	byte unknown_22[10];
	byte server_name[0x40];       // 0x2c
	byte file[0x80];              // 0x6c
	dword magic;                  // 0xec
	byte options[1];              // 0xf0
};
struct s_lease_packet { s_udp_header udp; s_lease_message message; };
#pragma pack(pop)

#pragma pack(push, 2)
struct s_target_message           // 0x2e bytes: a target that has got an invitation
{
	s_attribute header;
	word field_4;
	word flags;                   // 0x6
	s_block8 key_id;              // 0x8
	s_block8 set_id;              // 0x10
	dword target;                 // 0x18
	dword address;                // 0x1c
	word port;                    // 0x20
	byte digest[12];              // 0x22
};

struct s_network_state            // 0x3a bytes: what the program sees
{
	dword link_state;
	s_ip_address address;         // 0x4
	dword mask;                   // 0x8
	dword routers[4];             // 0xc
	dword name_servers[4];        // 0x1c
	dword offer_count;            // 0x2c
	s_ppp_offer *offers;          // 0x30
	long has_router;              // 0x34
	word port;                    // 0x38
};
#pragma pack(pop)

struct s_channel_reply            // 0x18 bytes, data follows: an answer through a channel
{
	s_attribute header;
	s_block8 set_id;              // 0x4
	word target;                  // 0xc
	byte probe;                   // 0xe
	byte flags;                   // 0xf
	dword delay;                  // 0x10
	dword gap;                    // 0x14
	byte data[1];                 // 0x18
};

struct s_owned_packet             // a packet that is used again and again
{
	byte packet[0x14];
	long busy;                    // 0x14
	void *owner;                  // 0x18
};
#define BUSY(packet) (((s_owned_packet *)(packet))->busy)
#define OWNER(packet) (((s_owned_packet *)(packet))->owner)

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

// 0 = on the same network, 0x80 = through the online service
__forceinline byte kind_of(const s_block8 *id)
{
	return *(const byte *)id & 0xe0;
}

__forceinline void stop_timer(s_timer *timer, timer_callback callback)
{
	timer->next = 0;
	timer->time = 0xffffffff;
	timer->callback = callback;
}

__forceinline bool is_empty(const s_mac *mac)
{
	return *(dword *)mac == 0 && *(word *)(mac->bytes + 4) == 0;
}

extern const int64 data_3e02e8;   // the oldest date that the clock can have

void c_stack::function_3d87e6(s_packet *packet, s_ip_address address, word port, void *data, dword size)
{
	int64 now;
	function_3d7203(&now);
	s_reply_message *message = (s_reply_message *)data;
	if (message->header.size < 0x27)
		return;
	s_probe_set *set;
	for (set = probe_sets; set != 0; set = set->next)
		if (memcmp(&set->id, &message->set_id, 8) == 0)
			break;
	if (set == 0)
		return;
	if (message->target >= set->target_count)
		return;
	s_probe_target *target = &set->targets[message->target];
	if (target->state == 0 || target->state == 6 || target->through != 0)
		return;
	dword with_data = message->flags & 4;
	if (set->probe_count == 0 && !with_data)
		return;
	if (message->padding > (with_data ? 7 : 0))
		return;
	dword coded_size = message->header.size - 0x27;
	dword data_size = coded_size - message->padding;
	if (!with_data)
	{
		if (coded_size > 0)
			return;
	}
	else if (message->padding > coded_size || (coded_size & 7) || data_size > (dword)parameters.probe_data_size * 4)
		return;
	if (!function_3d0043(target->key, sizeof(target->key), message, 0x1b, message->data, coded_size, message->digest, sizeof(message->digest)))
		return;
	if (coded_size > 0)
		function_3d0b83(0, target->cipher_key, sizeof(target->cipher_key), &message->set_id, message->data, coded_size);
	s_quality *result = &set->results[message->target];
	if (with_data)
	{
		result->flags |= 2;
		if (message->flags & 0x10)
			result->flags |= 4;
		if (data_size > 0)
		{
			memcpy(target->data, message->data, data_size);
			result->flags |= 8;
		}
		function_3d71b1(set);
		result->data = target->data;
		result->data_size = (word)data_size;
		function_3d832c(set, target, 6);
	}
	else
	{
		dword count = MIN(set->probe_count, target->sent);
		if (message->probe >= count)
			return;
		s_probe *probe = &target->probes[message->probe];
		if (message->flags & 1)
		{
			if (probe->second_time != 0)
				return;
			probe->second_time = now;
			probe->times[1] = function_3d7223(&now, &probe->sent_time);
			probe->times[1] -= MIN(probe->times[1], message->delay);
			probe->down_gap = message->gap;
			probe->times[1] -= MIN(probe->times[1], probe->down_gap);
			if (probe->first_time == 0)
				return;
			probe->up_gap = function_3d7223(&now, &probe->first_time);
			probe->times[1] -= MIN(probe->times[1], probe->up_gap);
			target->address = address.value;
			target->port = port;
			target->received++;
			result->flags |= 2;
			function_3d71b1(set);
			result->received = (byte)target->received;
			if (target->received < set->field_50 && target->sent < set->probe_count)
				function_3d832c(set, target, 4);
			else
				function_3d832c(set, target, message->flags & 8 ? 6 : 5);
			function_3d85b8(set);
		}
		else
		{
			if (probe->first_time != 0 || probe->second_time != 0)
				return;
			probe->first_time = now;
			probe->times[0] = function_3d7223(&now, &probe->sent_time);
			probe->times[0] -= MIN(probe->times[0], message->delay);
		}
	}
}

void c_stack::function_3d8af1(s_packet *packet, s_ip_address address, word port, void *data, dword size)
{
	s_target_message *message = (s_target_message *)data;
	s_probe_set *set;
	for (set = probe_sets; set != 0; set = set->next)
		if (memcmp(&set->id, &message->set_id, 8) == 0)
			break;
	if (set == 0)
		return;
	if (message->target >= set->target_count)
		return;
	s_probe_target *target = &set->targets[message->target];
	if (target->state != 2 || target->through != 0 || memcmp(&target->key_id, &message->key_id, 8) != 0)
		return;
	if (!function_3d0043(target->key, sizeof(target->key), message, 0x22, message + 1, message->header.size - sizeof(*message), message->digest, sizeof(message->digest)))
		return;
	target->address = address.value;
	target->port = port;
	if (target->sent < set->probe_count)
		function_3d832c(set, target, 4);
	else
		function_3d832c(set, target, 5);
	function_3d85b8(set);
}

void c_stack::function_3d8bc0(s_packet *packet, s_channel *channel, void *data, dword size)
{
	int64 now;
	function_3d7203(&now);
	s_channel_reply *message = (s_channel_reply *)data;
	if (message->header.size != size || size < 0x18)
		return;
	s_probe_set *set;
	for (set = probe_sets; set != 0; set = set->next)
		if (memcmp(&set->id, &message->set_id, 8) == 0)
			break;
	if (set == 0)
		return;
	if (message->target >= set->target_count)
		return;
	s_probe_target *target = &set->targets[message->target];
	if (target->through == 0 || target->channel != channel || (target->state != 4 && target->state != 5))
		return;
	byte flags = message->flags;
	dword with_data = flags & 4;
	dword probe_count = set->probe_count;
	if (probe_count == 0 && !with_data)
		return;
	dword data_size = size - 0x18;
	if (!with_data)
	{
		if (data_size > 0)
			return;
	}
	else if (data_size > (dword)parameters.probe_data_size * 4)
		return;
	s_quality *result = &set->results[message->target];
	if (with_data)
	{
		if (!(result->flags & 2))
		{
			result->flags |= 2;
			function_3d71b1(set);
		}
		if (data_size > 0)
		{
			memcpy(target->data, message->data, data_size);
			result->flags |= 8;
		}
		if (message->flags & 0x10)
			result->flags |= 4;
		result->data = target->data;
		result->data_size = (word)data_size;
		function_3d832c(set, target, 6);
	}
	else
	{
		dword count = MIN(probe_count, target->sent);
		if (message->probe >= count)
			return;
		s_probe *probe = &target->probes[message->probe];
		if (flags & 1)
		{
			if (probe->second_time != 0)
				return;
			probe->second_time = now;
			probe->times[1] = function_3d7223(&now, &probe->sent_time);
			probe->times[1] -= MIN(probe->times[1], message->delay);
			probe->down_gap = message->gap;
			probe->times[1] -= MIN(probe->times[1], probe->down_gap);
			if (probe->first_time == 0)
				return;
			probe->up_gap = function_3d7223(&now, &probe->first_time);
			probe->times[1] -= MIN(probe->times[1], probe->up_gap);
			target->received++;
			if (!(result->flags & 2))
			{
				result->flags |= 2;
				function_3d71b1(set);
			}
			result->received = (byte)target->received;
			if ((set->flags & 0x80000000) && target->received == set->field_50 / 2)
			{
				function_3d7dae(set, target);
				result->flags |= 0x10;
				function_3d71b1(set);
			}
			if (target->received < set->field_50 && target->sent < set->probe_count)
				function_3d832c(set, target, 4);
			else
				function_3d832c(set, target, message->flags & 8 ? 6 : 5);
			function_3d85b8(set);
		}
		else
		{
			if (probe->first_time != 0 || probe->second_time != 0)
				return;
			probe->first_time = now;
			probe->times[0] = function_3d7223(&now, &probe->sent_time);
			probe->times[0] -= MIN(probe->times[0], message->delay);
		}
	}
}

void c_stack::function_3d8e9f(s_channel *channel)
{
	for (s_probe_set *set = probe_sets; set != 0; set = set->next)
	{
		dword target_count = set->target_count;
		s_probe_target *target = set->targets;
		long changed = 0;
		for (dword i = 0; i < target_count; i++, target++)
			if (target->channel == channel)
			{
				if (channel->state == _channel_closed)
				{
					if (target->state != 6)
					{
						function_3d832c(set, target, 6);
						changed = 1;
					}
					channel->field_128--;
					target->channel = 0;
				}
				else if (target->state == 3)
				{
					function_3d832c(set, target, set->probe_count > 0 ? 4 : 5);
					changed = 1;
				}
			}
		if (changed)
			function_3d85b8(set);
	}
}

void c_stack::function_3d8f3e(s_timer *timer)
{
	function_3d85b8((s_probe_set *)((byte *)timer - 0x24));
}

void c_stack::function_3d8f4e(s_packet *packet)
{
	BUSY(packet) = 0;
	function_3d85b8((s_probe_set *)OWNER(packet));
}

s_probe_set *c_stack::function_3d8f61(dword target_count, dword answers, dword bits, dword flags, void *event)
{
	dword wanted;
	dword probe_count = 0;
	if (answers == 0)
		wanted = 0;
	else
	{
		wanted = MIN(answers, 64);
		probe_count = parameters.probe_tries + wanted + 2;
	}
	dword data_size = parameters.probe_data_size * 4;
	dword probe_size = probe_count * sizeof(s_probe);
	dword sort_size = probe_count != 0 ? probe_count * (2 * sizeof(dword) + sizeof(s_probe_group)) : 0;
	dword size = target_count * (sizeof(s_probe_target) + sizeof(s_quality) + data_size + probe_size) + sort_size + 0x68;
	s_probe_set *set = (s_probe_set *)ExAllocatePoolWithTag(size, 'HTEN');
	if (set == 0)
		return 0;
	memset(set, 0, size);
	function_3d038e(&set->id, sizeof(set->id));
	stop_timer(&set->timer, &c_stack::function_3d8f3e);
	LINK_INITIALIZE(&set->ready);
	LINK_INITIALIZE(&set->waiting);
	set->event = event != 0 && ObReferenceObjectByHandle((HANDLE)event, &ExEventObjectType, &event) == 0 ? (KEVENT *)event : 0;
	set->flags = flags;
	set->bits_per_second = bits != 0 ? MIN(MAX(bits, 4000), 100000000) : parameters.unknown_49 * 1000;
	set->next_tick = KeTickCount;
	set->probe_count = probe_count;
	set->field_50 = wanted;
	dword packet_size = 0x52;
	if (flags & 0x80000000)
		packet_size = 0x452;
	if (!function_3d71ca(0x58, &c_stack::function_3d8f4e, set, &set->server_packet)
		|| !function_3d71ca(packet_size, &c_stack::function_3d8f4e, set, &set->packet)
		|| !function_3d71ca(packet_size, &c_stack::function_3d8f4e, set, &set->second_packet))
	{
		function_3d82a0(set);
		return 0;
	}
	byte *end = (byte *)&set->results[target_count];
	set->targets = (s_probe_target *)end;
	s_probe_target *targets = (s_probe_target *)end;
	end += target_count * sizeof(s_probe_target);
	set->target_count = target_count;
	if (sort_size > 0)
	{
		set->times = (dword *)end;
		end += probe_count * 2 * sizeof(dword);
		set->groups = (s_probe_group *)end;
		end += probe_count * sizeof(s_probe_group);
	}
	for (dword i = 0; i < target_count; i++)
	{
		targets[i].data = end;
		end += data_size;
		targets[i].probes = (s_probe *)end;
		end += probe_size;
	}
	set->result_count = target_count;
	set->pending = target_count;
	return set;
}

long c_stack::function_3d915c(dword console_count, const s_console_address **consoles, const s_block8 **ids, const void **keys,
	dword address_count, const s_ip_address *addresses, const dword *services, dword answers, dword bits, dword flags, void *event, void **out)
{
	s_probe_set *set = function_3d8f61(console_count + address_count, answers, bits, flags, event);
	if (set == 0)
		return k_error_no_buffers;
	long data_only = set->probe_count == 0;
	s_probe_target *target = set->targets;
	for (dword i = 0; i < console_count; i++, target++)
	{
		target->key_id = *ids[i];
		target->console = *consoles[i];
		memcpy(target->coded_address, consoles[i], sizeof(target->coded_address));
		function_3d0aef(&target->key_id, keys[i], target->key, sizeof(target->key), target->cipher_key, sizeof(target->cipher_key));
		function_3d0b83(1, target->cipher_key, sizeof(target->cipher_key), &set->id, target->coded_address, 0x28);
	}
	s_irql irql;
	irql.raise();
	set->next = probe_sets;
	probe_sets = set;
	target = set->targets;
	dword i;
	for (i = 0; i < console_count; i++, target++)
	{
		byte kind = kind_of(&target->key_id);
		if (kind != 0 && kind != 0x80)
			function_3d832c(set, target, 6);
		else if (memcmp(&mac, &target->console.mac, 6) == 0)
		{
			s_security_key *key = (s_security_key *)function_3d0abc(&target->key_id);
			if (key != 0)
			{
				s_listener *listener = (s_listener *)key->field_f0;
				if (listener != 0)
				{
					s_quality *result = &set->results[i];
					if (!listener->enabled)
						result->flags |= 4;
					if (listener->data_size > 0)
					{
						memcpy(target->data, listener->data, listener->data_size);
						result->data = target->data;
						result->data_size = (word)listener->data_size;
						result->flags |= 8;
					}
					result->sent = (word)set->field_50;
					result->received = (word)set->field_50;
					result->flags |= 3;
					result->up_rate = 100000000;
					result->down_rate = 100000000;
					function_3d71b1(set);
				}
			}
			function_3d832c(set, target, 6);
		}
		else if (kind == 0x80)
		{
			if (logon_state == 6 && target->console.address != 0 && target->console.online_address != 0 && target->console.online_port != 0)
			{
				if (target->console.online_address == server->outside.address)
				{
					target->address = target->console.address;
					target->port = 0x20c;
					function_3d832c(set, target, data_only ? 5 : 4);
				}
				else
				{
					target->address = target->console.online_address;
					target->port = target->console.online_port;
					function_3d832c(set, target, 1);
				}
			}
			else
				function_3d832c(set, target, 6);
		}
		else
			function_3d832c(set, target, data_only ? 5 : 4);
	}
	for (; i < set->target_count; i++, target++)
	{
		target->through = 1;
		s_ip_address to = addresses[i - console_count];
		if (to.value != 0 && (to.value & 0xff) == 0)
		{
			s_channel *channel = function_3d14be(to.value);
			if (channel != 0 && (channel->flags & _channel_server))
				to = channel->remote_address;
		}
		if (to.function_3d0846() && to.value != address.value)
		{
			dword service = services[i - console_count];
			s_client_session *session = client_session(service);
			if (session != 0)
			{
				s_channel *channel = function_3d13d1(to, service, session);
				if (channel == 0)
					channel = function_3d41fe(to.value, service);
				if (channel != 0 && channel->state != _channel_closed)
				{
					channel->field_128++;
					target->channel = channel;
					if (channel->state == _channel_new)
						function_3d398b(channel);
					if (channel->state >= _channel_connecting && channel->state <= _channel_challenged)
						function_3d832c(set, target, 3);
					else
						function_3d832c(set, target, data_only ? 5 : 4);
					continue;
				}
			}
		}
		function_3d832c(set, target, 6);
	}
	*out = &set->result_count;
	function_3d85b8(set);
	irql.lower();
	return 0;
}

void c_stack::function_3d9513()
{
	function_3cfefc(&state_timer, 0xffffffff);
	function_3d0265(ppp_offers);
	ppp_offers = 0;
}

// 0 if the text was too long
long c_stack::function_3d953a(char *to, dword to_size, const char *from, dword from_size)
{
	char *out = to;
	dword left = to_size;
	for (; left > 1 && from_size > 0 && *from != 0; left--, from_size--)
		*out++ = *from++;
	*out = 0;
	if (from_size > 0 && *from != 0)
	{
		memset(to, 0, to_size);
		return 0;
	}
	return 1;
}

long c_stack::function_3d9596(const char *a, dword a_size, const char *b, dword b_size)
{
	wchar_t wide_a[64];
	wchar_t wide_b[64];
	if (a_size == 0 || b_size == 0)
		return a_size == b_size;
	dword a_count = MultiByteToWideChar(65001, 0, a, a_size, wide_a, 64);
	a_count /= 2;
	dword b_count = MultiByteToWideChar(65001, 0, b, b_size, wide_b, 64);
	b_count /= 2;
	return a_count == b_count && a_count <= 64 && _wcsnicmp(wide_a, wide_b, a_count) == 0;
}

// looks for an option of a message about an address
long __stdcall function_3d961a(const byte *options, dword size, byte code, dword wanted, long several, const byte **out, dword *out_size, byte *overload)
{
	while (size > 0)
	{
		byte type = *options++;
		size--;
		if (type == 0xff)
			break;
		if (type == 0)
			continue;
		if (size == 0)
			break;
		byte length = *options++;
		size--;
		if (length == 0)
			break;
		if (length > size)
			break;
		if (type == 0x34 && overload != 0 && *overload == 0 && length == 1)
			*overload = *options;
		if (type == code)
		{
			if (!several)
			{
				if (length != wanted)
					break;
			}
			else if (length < wanted || length % wanted != 0)
				break;
			*out = options;
			if (out_size != 0)
				*out_size = length;
			return 1;
		}
		options += length;
		size -= length;
	}
	return 0;
}

long c_stack::function_3d96b0(void *out)
{
	s_network_state *state = (s_network_state *)out;
	memset(state, 0, sizeof(*state));
	s_irql irql;
	irql.raise();
	state->link_state = link_state;
	state->address = address;
	state->mask = mask;
	memcpy(state->routers, field_8d0, sizeof(state->routers));
	memcpy(state->name_servers, field_8e0, sizeof(state->name_servers));
	if (state_flags & 4)
	{
		state->offer_count = ppp_offers->count;
		state->offers = ppp_offers->offers;
	}
	if (online_state >= 12 && online_state <= 14 && !is_empty(&lease_mac))
	{
		long same = memcmp(&lease_mac, &field_918, 6) == 0;
		if (!same || (field_91e != 0 && !(state_flags & 0x100)))
		{
			state->has_router = 1;
			state->port = _byteswap_ushort(same ? field_91e : (word)0x20c);
		}
	}
	irql.lower();
	return 0;
}

void c_stack::function_3d97a0()
{
	if (link_state & 1)
		return;
	link_state |= 1;
	if (online_state != 0)
	{
		address = field_8f0;
		mask = field_8f4.value;
		memcpy(field_8d0, field_908, sizeof(field_8d0));
		memcpy(field_8e0, field_8f8, sizeof(field_8e0));
	}
	s_ip_address *own = &address;
	if (own->value != 0 && online_state != 0x16)
	{
		s_ip_address *own_mask = (s_ip_address *)&mask;
		function_3d1114(own->value & own_mask->value, *own_mask, *own, 8, 1);
		for (dword i = 0; i < 4; i++)
		{
			if (field_8d0[i].value == 0)
				break;
			function_3d1114(0, 0, field_8d0[i], 4, (word)(i + 1));
		}
		function_3dcd20(0xffffffff, 0xffffffff, 0);
	}
}

long c_stack::function_3d9873(void *data)
{
	s_settings *settings = (s_settings *)data;
	s_irql irql;
	irql.raise();
	long result;
	if (settings == 0)
		result = (field_8cc >> 3) & 1;
	else
	{
		state_flags &= ~8;
		*(s_mac *)settings->field_194 = ppp_mac;
		settings->field_19a = ppp_session;
		settings->lease_date = 0;
		if (online_state == 12 || online_state == 13 || online_state == 14)
		{
			int64 now;
			KeQuerySystemTime((LARGE_INTEGER *)&now);
			if (now >= data_3e02e8)
			{
				dword passed = (time - lease_start) / 5;
				if (passed <= lease_time)
				{
					dword left = MIN(lease_time - passed, (dword)parameters.max_saved_days * 86400);
					if (left >= (dword)parameters.min_saved_hours * 3600)
					{
						settings->lease_date = now;
						settings->lease_time = left;
						settings->lease_address = field_8f0.value;
						settings->lease_mask = field_8f4.value;
						settings->lease_server = lease_server.value;
						memcpy(settings->lease_routers, field_908, sizeof(settings->lease_routers));
						memcpy(settings->lease_name_servers, field_8f8, sizeof(settings->lease_name_servers));
					}
				}
			}
		}
		result = 1;
	}
	irql.lower();
	return result;
}

long c_stack::function_3d99be(void *data, word number)
{
	s_settings *settings = (s_settings *)data;
	s_irql irql;
	irql.raise();
	long result = 0;
	port = number == 0 ? (word)0x20c : _byteswap_ushort(number);
	if (online_state >= 12 && online_state <= 14 && !is_empty(&lease_mac))
	{
		settings->port_mac = lease_mac;
		settings->port = number;
		state_flags |= 0x100;
		field_918 = lease_mac;
		field_91e = _byteswap_ushort(number);
		result = 1;
	}
	irql.lower();
	return result;
}

// asks for an address
void c_stack::function_3d9a57()
{
	s_packet *packet = function_3d0732('jTEN', 0x10040003, sizeof(s_lease_message) - 4 + 0xfc + 3, 0, 0, 0);
	if (packet == 0)
		return;
	s_lease_packet *lease = (s_lease_packet *)packet->function_3d03fe();
	s_lease_message *message = &lease->message;
	byte *options = message->options;
	memset(message, 0, 0x1ec);
	message->operation = 1;
	message->hardware_type = 1;
	message->hardware_size = 6;
	message->transaction = _byteswap_ulong(transaction);
	message->mac = mac;
	message->magic = 0x63538263;
	if (online_state == 4 || online_state == 13 || online_state == 14)
		message->client_address = field_8f0.value;
	byte *out = options;
	*out++ = 0x35;
	*out++ = 1;
	if (online_state == 4)
	{
		link_state |= 0x10000;
		*out++ = 8;
	}
	else
	{
		if (online_state == 9)
		{
			link_state |= 0x1000;
			*out++ = 1;
		}
		else if (online_state == 15)
		{
			link_state |= 0x40000;
			*out++ = 4;
		}
		else
		{
			link_state |= 0x4000;
			*out++ = 3;
		}
		if (host_name[0] != 0)
		{
			*out++ = 12;
			dword length = strlen(host_name);
			*out++ = (byte)length;
			memcpy(out, host_name, length);
			out += length;
		}
	}
	*out++ = 0x3d;
	*out++ = 7;
	*out++ = 1;
	*(s_mac *)out = mac;
	out += 6;
	if (online_state != 15)
	{
		*out++ = 0x3c;
		*out++ = 8;
		memcpy(out, "XBOX 1.0", 8);
		out += 8;
		*out++ = 0x37;
		if (online_state == 4)
			*out++ = 1;
		else
		{
			*out++ = 3;
			*out++ = 1;
			*out++ = 3;
		}
		*out++ = 6;
	}
	if (field_8f0.value != 0 && (online_state == 8 || online_state == 9 || online_state == 10 || online_state == 15))
	{
		*out++ = 0x32;
		*out++ = 4;
		*(dword *)out = field_8f0.value;
		out += 4;
	}
	if (lease_server.value != 0 && (online_state == 10 || online_state == 15))
	{
		*out++ = 0x36;
		*out++ = 4;
		*(dword *)out = lease_server.value;
		out += 4;
	}
	*out++ = 0xff;
	if (out < options + 0x3c)
		out = options + 0x3c;
	packet->size = (word)(out - options + 0x10c);
	lease->udp.source = 0x4400;
	lease->udp.destination = 0x4300;
	function_3d409b(packet, online_state == 13 ? lease_server.value : 0xffffffff, 17, 0);
}
