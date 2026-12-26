// Network library: quality probes, second part: the answers to the probes and the start of a set of probes.
// @flags /O1 /Oi
#include "xnet.h"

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

__forceinline void stop_timer(s_timer *timer, timer_callback callback)
{
	timer->next = 0;
	timer->time = 0xffffffff;
	timer->callback = callback;
}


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
	dword probe_size = probe_count * sizeof(s_probe);
	dword data_size = parameters.probe_data_size * 4;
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
	{
		void *object;
		set->event = event != 0 && ObReferenceObjectByHandle((HANDLE)event, &ExEventObjectType, &object) == 0 ? (KEVENT *)object : 0;
	}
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
		if ((*(byte *)&target->key_id & 0xe0) != 0 && (*(byte *)&target->key_id & 0xe0) != 0x80)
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
		else if ((*(byte *)&target->key_id & 0xe0) == 0x80)
		{
			if (logon_state == 6 && target->console.address != 0 && target->console.online_address != 0 && *(volatile word *)&target->console.online_port != 0)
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
	dword target_count = set->target_count;
	for (; i < target_count; i++, target++)
	{
		target->through = 1;
		s_ip_address to = addresses[i - console_count];
		if (to.value != 0 && (to.value & 0xff) == 0)
		{
			s_channel *channel = function_3d14be(to.value);
			if (channel != 0 && (channel->flags & _channel_server))
				to = channel->remote_address;
		}
		if (!to.function_3d0846() || to.value == address.value)
		{
			function_3d832c(set, target, 6);
			continue;
		}
			dword service = services[i - console_count];
			s_client_session *session = client_session(service);
			if (session == 0)
			{
				function_3d832c(set, target, 6);
				continue;
			}
				s_channel *channel = function_3d13d1(to, service, session);
				if (channel == 0)
					channel = function_3d41fe(to.value, service);
				if (channel == 0 || channel->state == _channel_closed)
				{
					function_3d832c(set, target, 6);
					continue;
				}
					channel->field_128++;
					target->channel = channel;
					if (channel->state == _channel_new)
						function_3d398b(channel);
					if (channel->state >= _channel_connecting && channel->state <= _channel_challenged)
						function_3d832c(set, target, 3);
					else
						function_3d832c(set, target, data_only ? 5 : 4);
				continue;
		function_3d832c(set, target, 6);
	}
	*out = &set->result_count;
	function_3d85b8(set);
	irql.lower();
	return 0;
}
