// Network library: quality probes. A set measures the time and the speed of the way to several consoles, a listener
// answers such probes; statistics of the measured times, building of the messages, the timers that send them.
// @flags /O1 /Oi
#include "xnet.h"

struct s_attribute { word type; word size; };   // size with this header

#pragma pack(push, 1)
struct s_probe_message            // 0x4e bytes
{
	s_attribute header;
	word field_4;
	s_block8 set_id;              // 0x6: also the start of the coding of the address
	word target;                  // 0xe
	byte probe;                   // 0x10
	byte flags;                   // 0x11: 1 = second of a pair, 2 = no second one follows
	s_block8 key_id;              // 0x12
	s_console_address address;    // 0x1a: coded
	dword zero;                   // 0x3e: coded
	byte digest[12];              // 0x42
};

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

struct s_server_message           // 0x18 bytes: the server passes on what follows
{
	s_attribute header;
	byte online_id[20];           // 0x4: the target
};

#pragma pack(push, 2)
struct s_target_message           // 0x2e bytes: tells the target about us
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

struct s_channel_message          // 0x10 bytes, data follows: a probe through a channel
{
	s_attribute header;
	s_block8 set_id;              // 0x4
	word target;                  // 0xc
	byte probe;                   // 0xe
	byte flags;                   // 0xf
};

struct s_owned_packet             // a packet that is used again and again
{
	byte packet[0x14];
	long busy;                    // 0x14
	void *owner;                  // 0x18
};
#define BUSY(packet) (((s_owned_packet *)(packet))->busy)
#define OWNER(packet) (((s_owned_packet *)(packet))->owner)

#define NETWORK_ORDER(value) ((word)((value) << 8 | (value) >> 8))
#define LIST_EMPTY(head) ((head)->Flink == (head))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

struct s_udp_packet { s_ip_header ip; s_udp_header udp; dword channel; };

__forceinline void stop_timer(s_timer *timer, timer_callback callback)
{
	timer->next = 0;
	timer->time = 0xffffffff;
	timer->callback = callback;
}

extern "C" long __stdcall MulDiv(long number, long numerator, long denominator);

// the value in the middle of sorted ones
dword c_stack::function_3d724b(const dword *times, dword count)
{
	const dword *middle = times + count / 2;
	if (count & 1)
		return *middle;
	return (middle[-1] + middle[0]) / 2;
}

void c_stack::function_3d726d(dword *times, long count)
{
	long gap;
	for (gap = 1; gap <= count / 9; gap = gap * 3 + 1)
		;
	for (; gap > 0; gap /= 3)
		for (long i = gap; i < count; i += gap)
		{
			dword value = times[i];
			long j = i;
			while (j >= gap && times[j - gap] > value)
			{
				times[j] = times[j - gap];
				j -= gap;
			}
			times[j] = value;
		}
}

// bits per second: the speed around which most of the measured ones lie
dword c_stack::function_3d72ec(s_probe_set *set, s_probe_target *target, long up)
{
	dword bits;
	s_probe *probes = target->probes;
	dword probe_count = set->probe_count;
	dword *out = set->times;
	if (target->through != 0)
		bits = up ? 0x2f0 : 0x2b0;
	else
		bits = up ? 0x308 : 0x440;
	for (dword i = 0; i < probe_count; i++)
	{
		dword gap = up ? probes[i].up_gap : probes[i].down_gap;
		if (gap > 0)
		{
			dword sent_bits = bits;
			if (!up && (set->flags & 0x80000000) && target->through != 0 && (i & 1))
				sent_bits += 0x2000;
			dword rate = MulDiv(sent_bits, 1000000, gap);
			*out++ = MIN(rate, 10000000);
		}
	}
	dword count = out - set->times;
	dword *times = set->times;
	function_3d726d(times, count);
	if (count <= 2)
		return function_3d724b(times, count);
	s_probe_group *group = set->groups - 1;
	dword group_count = 0;
	dword limit = 0;
	for (dword i = 0; i < count; i++, times++)
	{
		dword value = *times;
		if (value >= limit)
		{
			if (group_count > 0)
				group->value /= group->count;
			group++;
			group_count++;
			group->distance = 0;
			group->value = value;
			group->count = 1;
			limit = value + 5000;
		}
		else
		{
			group->value += value;
			group->count++;
		}
	}
	group->value /= group->count;
	s_probe_group *groups = set->groups;
	if (group_count == 1)
		return groups->value;
	qword best = (qword)-1;
	for (dword i = 0; i < group_count; i++)
	{
		dword value = groups[i].value;
		for (dword j = 0; j < group_count; j++)
		{
			dword difference = value > groups[j].value ? value - groups[j].value : groups[j].value - value;
			groups[i].distance += (qword)difference * groups[j].count;
		}
		if (best > groups[i].distance)
			best = groups[i].distance;
	}
	dword *to = set->times;
	group = groups;
	for (dword i = 0; i < group_count; i++, group++)
		if (group->distance == best)
			*to++ = group->value;
	return function_3d724b(set->times, to - set->times);
}

__forceinline bool answers_with_data(const s_listener *listener, const s_reply *reply)
{
	return !listener->enabled || reply->state == 3;
}

void c_stack::function_3d74e0(s_listener *listener, s_reply *reply)
{
	s_packet *packet = listener->packet;
	s_packet *second = listener->second_packet;
	packet->flags &= 0xfbf7ffff;
	s_security_key *key = listener->key;
	s_udp_packet *udp = (s_udp_packet *)packet->data;
	long with_data = !listener->enabled || reply->state == 3;
	dword data_size = with_data ? listener->data_size : 0;
	dword padded = (data_size + 7) & ~7;
	dword message_size = padded + 0x27;
	dword size = message_size + 0x20;
	packet->size = (word)size;
	if (!(*(byte *)&key->id & 0xe0))
	{
		packet->flags |= 0x4000000;
		s_ethernet_header *ethernet = (s_ethernet_header *)packet->function_3d03ea();
		ethernet->destination = reply->mac;
		ethernet->source = mac;
		ethernet->type = 8;
		udp->udp.source = NETWORK_ORDER(3074);
	}
	else
		udp->udp.source = port;
	function_3d0fec(packet, reply->address, 17);
	udp->ip.source.value = reply->address.value == 0x1000000 ? 0x1000000 : address.value;
	udp->udp.destination = reply->port;
	udp->channel = 0;
	s_reply_message *message = (s_reply_message *)(udp + 1);
	message->field_4 = 0;
	message->header.size = (word)message_size;
	message->header.type = 0x5807;
	message->set_id = reply->set_id;
	message->target = reply->target;
	message->probe = reply->probe;
	message->flags = (listener->enabled ? 0 : 16) | (with_data ? 4 : 0);
	message->padding = (byte)(padded - data_size);
	if (padded > 0)
	{
		memcpy(message->data, listener->data, data_size);
		function_3d0b83(1, key->cipher_key, sizeof(key->cipher_key), &message->set_id, message->data, padded);
	}
	int64 now;
	function_3d7203(&now);
	message->delay = function_3d7223(&now, &reply->first_time);
	message->gap = 0;
	function_3d0003(key->key, sizeof(key->key), message, 0x1b, message->data, padded, message->digest, sizeof(message->digest));
	if (!with_data)
	{
		second->flags &= 0xfbf7ffff;
		second->size = (word)size;
		if (packet->flags & 0x4000000)
		{
			second->flags |= 0x4000000;
			memcpy(second->function_3d03ea(), packet->function_3d03ea(), 14);
		}
		memcpy(second->data, udp, size);
		message = (s_reply_message *)(second->data + 0x20);
		message->flags |= (listener->data_size ? 0 : 8) | 1;
		message->delay = function_3d7223(&now, &reply->second_time);
		message->gap = function_3d7223(&reply->second_time, &reply->first_time);
		function_3d0003(key->key, sizeof(key->key), message, 0x1b, 0, 0, message->digest, sizeof(message->digest));
	}
	BUSY(packet) = 1;
	function_3d1db3(packet, 0);
	if (!with_data)
	{
		BUSY(second) = 1;
		function_3d1db3(second, 0);
	}
}

void c_stack::function_3d7788(s_listener *listener)
{
	dword when = 0xffffffff;
	s_reply *reply = (s_reply *)listener->waiting.Flink;
	if (reply != (s_reply *)&listener->waiting && !BUSY(listener->packet) && !BUSY(listener->second_packet))
	{
		dword bits;
		if (answers_with_data(listener, reply))
			bits = ((listener->data_size + 7) & ~7) * 8 + 0x308;
		else
			bits = 0x610;
		dword now = KeTickCount;
		dword next = listener->next_tick;
		dword limit = last_tick_count + 200;
		if ((long)(next - now) < 0)
			next = now;
		if ((long)(limit - next) < 0)
			when = time + 1;
		else
		{
			listener->next_tick = next + bits * 1000 / listener->bits_per_second;
			LINK_REMOVE(&reply->link);
			reply->link.Flink = 0;
			function_3d74e0(listener, reply);
			reply->state = 0;
		}
	}
	function_3cfefc(&listener->timer, when);
}

void c_stack::function_3d7863(s_probe_set *set, s_probe_target *target)
{
	s_packet *packet = set->packet;
	s_packet *second = set->second_packet;
	s_udp_packet *udp = (s_udp_packet *)packet->data;
	packet->flags = (packet->flags & 0xfbf40008) | 3;
	long pair = set->probe_count > 0 && target->state != 5;
	packet->size = 0x6e;
	function_3d0fec(packet, 0, 17);
	if ((*(byte *)&target->key_id & 0xe0) == 0x80)
	{
		udp->ip.source = address;
		udp->ip.destination.value = target->address;
		udp->udp.source = port;
		udp->udp.destination = target->port;
	}
	else
	{
		packet->flags |= 0x4000000;
		s_ethernet_header *ethernet = (s_ethernet_header *)packet->function_3d03ea();
		ethernet->destination = target->mac;
		ethernet->source = mac;
		ethernet->type = 8;
		udp->ip.source.value = 0x1000000;
		udp->ip.destination.value = 0x1000000;
		udp->udp.source = NETWORK_ORDER(3074);
		udp->udp.destination = NETWORK_ORDER(3074);
	}
	udp->channel = 0;
	s_probe_message *message = (s_probe_message *)(udp + 1);
	message->field_4 = 0;
	message->header.size = sizeof(*message);
	message->header.type = 0x5806;
	message->set_id = set->id;
	message->target = (word)(target - set->targets);
	message->probe = (byte)target->sent;
	target->sent++;
	message->flags = pair ? 0 : 2;
	message->key_id = target->key_id;
	memcpy(&message->address, target->coded_address, sizeof(target->coded_address));
	message->zero = target->coded_zero;
	set->results[message->target].sent = (word)target->sent;
	function_3d0003(target->key, sizeof(target->key), message, 0x42, message + 1, message->header.size - 0x4e, message->digest, sizeof(message->digest));
	if (pair)
	{
		second->flags = (second->flags & 0xfbf40008) | 3;
		second->size = 0x6e;
		if (packet->flags & 0x4000000)
		{
			second->flags |= 0x4000000;
			memcpy(second->function_3d03ea(), packet->function_3d03ea(), 14);
		}
		memcpy(second->data, udp, 0x6e);
		s_probe_message *second_message = (s_probe_message *)(second->data + 0x20);
		second_message->flags = 1;
		function_3d0003(target->key, sizeof(target->key), second_message, 0x42, second_message + 1, second_message->header.size - 0x4e, second_message->digest, sizeof(message->digest));
		function_3d7203(&target->probes[message->probe].sent_time);
	}
	BUSY(packet) = 1;
	function_3d1db3(packet, 0);
	if (pair)
	{
		BUSY(second) = 1;
		function_3d1db3(second, 0);
	}
}

void c_stack::function_3d7ab8(s_probe_set *set, s_probe_target *target)
{
	s_packet *packet = set->server_packet;
	s_udp_packet *udp = (s_udp_packet *)packet->data;
	packet->flags = (packet->flags & 0xfbf40008) | 0x924;
	function_3d0fec(packet, server->address, 0);
	s_server_message *envelope = (s_server_message *)(udp + 1);
	envelope->header.type = 0x5304;
	envelope->header.size = sizeof(s_server_message) + sizeof(s_target_message);
	memcpy(envelope->online_id, target->online_id, sizeof(envelope->online_id));
	s_target_message *message = (s_target_message *)(envelope + 1);
	message->field_4 = 0;
	message->header.type = 0x5804;
	message->header.size = sizeof(*message);
	message->key_id = target->key_id;
	message->set_id = set->id;
	message->target = target - set->targets;
	message->address = server->outside.address;
	message->port = *online_port(server);
	message->flags = 2;
	function_3d0003(target->key, sizeof(target->key), message, 0x22, message + 1, 0, message->digest, sizeof(message->digest));
	BUSY(packet) = 1;
	function_3d2100(packet, server, 0);
	function_3d7863(set, target);
}

void c_stack::function_3d7bd6(s_probe_set *set, s_probe_target *target)
{
	s_packet *packet = set->packet;
	s_packet *second = set->second_packet;
	s_channel *channel = target->channel;
	dword extra = (set->flags & 0x80000000) && (target->sent & 1) ? 0x400 : 0;
	packet->flags = (packet->flags & 0xfbf40008) | (((extra + 16) & ~7) << 5) | 4;
	packet->size = (word)(extra + 0x3c);
	byte *ip = packet->data;
	long pair = set->probe_count > 0 && target->state != 5;
	function_3d0fec(packet, channel->address, 0);
	s_channel_message *message = (s_channel_message *)(ip + 0x20);
	message->header.size = (word)(extra + 16);
	message->header.type = 0x5307;
	message->set_id = set->id;
	message->target = (word)(target - set->targets);
	message->probe = (byte)target->sent;
	target->sent++;
	message->flags = pair ? 0 : 2;
	if (extra != 0)
		memset(message + 1, 0, extra);
	set->results[message->target].sent = (word)target->sent;
	if (pair)
	{
		second->flags = (second->flags & 0xfbf40008) | (((extra + 16) & ~7) << 5) | 4;
		second->size = (word)(extra + 0x3c);
		memcpy(second->function_3d03ea(), packet->function_3d03ea(), 14);
		memcpy(second->data, packet->data, extra + 0x3c);
		((s_channel_message *)(second->function_3d03fe() + 12))->flags = 1;
		function_3d7203(&target->probes[message->probe].sent_time);
	}
	BUSY(packet) = 1;
	function_3d2100(packet, channel, 0);
	if (pair)
	{
		BUSY(second) = 1;
		function_3d2100(second, channel, 0);
	}
}

void c_stack::function_3d7dae(s_probe_set *set, s_probe_target *target)
{
	s_quality *result = &set->results[target - set->targets];
	result->best_time = 0xffff;
	result->middle_time = 0xffff;
	if (target->received > 0)
	{
		dword *out = set->times;
		s_probe *probe = target->probes;
		dword probe_count = set->probe_count;
		for (dword i = 0; i < probe_count; i++, probe++)
		{
			if (probe->times[0] > 0)
				*out++ = probe->times[0];
			if (probe->times[1] > 0)
				*out++ = probe->times[1];
		}
		dword count = out - set->times;
		if (count != 0)
		{
			if (count > 1)
				function_3d726d(set->times, count);
			dword time = (function_3d724b(set->times, count) + 500) / 1000;
			result->middle_time = (word)MIN(time, 0xffff);
			time = (set->times[0] + 500) / 1000;
			result->best_time = (word)MIN(time, 0xffff);
		}
		result->up_rate = function_3d72ec(set, target, 0);
		result->down_rate = function_3d72ec(set, target, 1);
		if (result->up_rate > send_rate && send_rate > 0)
			result->up_rate = send_rate;
	}
}

void c_stack::function_3d7ec6(s_probe_set *set, s_probe_target *target)
{
	s_quality *result = &set->results[target - set->targets];
	if (!(result->flags & 1))
	{
		function_3d7dae(set, target);
		result->flags |= 1;
	}
	set->pending--;
	function_3d71b1(set);
}

void c_stack::function_3d7f0a(s_packet *packet)
{
	if (packet != 0)
	{
		if (BUSY(packet))
		{
			OWNER(packet) = 0;
			packet->release = &c_stack::function_3d03cf;
		}
		else
			function_3d03cf(packet);
	}
}

void c_stack::function_3d7f2e(s_packet *packet, s_ip_address address, word port, void *data, dword size)
{
	s_probe_message *message = (s_probe_message *)data;
	int64 now;
	function_3d7203(&now);
	if (message->header.size < sizeof(*message) || size < sizeof(*message))
		return;
	s_security_key *key = (s_security_key *)function_3d0abc(&message->key_id);
	if (key == 0)
		return;
	s_listener *listener = (s_listener *)key->field_f0;
	if (listener == 0)
		return;
	if (!function_3d0043(key->key, sizeof(key->key), message, 0x42, message + 1, message->header.size - 0x4e, message->digest, sizeof(message->digest)))
		return;
	function_3d0b83(0, key->cipher_key, sizeof(key->cipher_key), &message->set_id, &message->address, 0x28);
	if (message->zero != 0)
		return;
	s_console_address own;
	function_3d17c7(&own);
	if (memcmp(&own, &message->address, sizeof(own)) != 0)
	{
		if (*(byte *)&message->key_id & 0xe0)
			return;
		if (memcmp(&own.mac, &message->address.mac, 6) != 0)
			return;
	}
	s_reply *oldest = 0;
	s_reply *same = 0;
	dword count = listener->reply_count;
	s_reply *reply = listener->replies;
	dword recent = time - parameters.reply_seconds * 5;
	if (message->flags & 1)
	{
		for (;; count--, reply++)
		{
			if (count <= 0)
				return;
			if (reply->probe >= message->probe && reply->target == message->target && memcmp(&reply->set_id, &message->set_id, 8) == 0)
				break;
		}
		if (reply->probe != message->probe || reply->state != 1 || reply->time < recent)
			return;
		reply->second_time = now;
		reply->state = 2;
		goto ready;
	}
	{
		dword old = time - parameters.data_seconds * parameters.data_tries * 5;
		for (; count > 0; count--, reply++)
		{
			if (reply->state == 1 && reply->time < recent)
				reply->state = 0;
			if (reply->state > 1 && reply->time < old)
			{
				LINK_REMOVE(&reply->link);
				reply->link.Flink = 0;
				reply->state = 0;
			}
			if (reply->state == 0 && (oldest == 0 || oldest->time > reply->time))
				oldest = reply;
			if (reply->target == message->target && memcmp(&reply->set_id, &message->set_id, 8) == 0)
			{
				if (reply->probe >= message->probe)
					return;
				if (reply->state == 1)
					reply->state = 0;
				if (reply->state == 0)
				{
					if (same == 0)
						same = reply;
				}
				else if (reply->state == 3)
					same = reply;
				else if (oldest == 0 || (oldest->state == 2 && oldest->time > reply->time))
					oldest = reply;
			}
		}
		if (same != 0)
			reply = same;
		else
		{
			reply = oldest;
			if (reply == 0)
				return;
		}
		reply->set_id = message->set_id;
		reply->time = time;
		reply->target = message->target;
		reply->probe = message->probe;
		if (message->flags & 2)
		{
			if (reply->state == 3)
				return;
			if (reply->state == 2)
			{
				LINK_REMOVE(&reply->link);
				reply->link.Flink = 0;
			}
			reply->state = 3;
ready:
			reply->address = address;
			reply->port = port;
			reply->mac = ((s_ethernet_header *)packet->function_3d03ea())->source;
			LINK_INSERT_LAST(&listener->waiting, &reply->link);
			function_3d7788(listener);
		}
		else
		{
			if (reply->state > 1)
			{
				LINK_REMOVE(&reply->link);
				reply->link.Flink = 0;
			}
			reply->state = 1;
			reply->first_time = now;
		}
	}
}

void c_stack::function_3d8246(s_timer *timer)
{
	function_3d7788((s_listener *)((byte *)timer - 0x18));
}

void c_stack::function_3d8256(s_packet *packet)
{
	BUSY(packet) = 0;
	function_3d7788((s_listener *)OWNER(packet));
}

void c_stack::function_3d8269(void *data)
{
	s_listener *listener = (s_listener *)data;
	if (listener != 0)
	{
		function_3d7f0a(listener->packet);
		function_3d7f0a(listener->second_packet);
		function_3cfefc(&listener->timer, 0xffffffff);
		ExFreePool(listener);
	}
}

void c_stack::function_3d82a0(s_probe_set *set)
{
	if (set == 0)
		return;
	if (set->event != 0)
		ObfDereferenceObject(set->event);
	s_probe_target *target = set->targets;
	dword target_count = set->target_count;
	for (dword i = 0; i < target_count; i++, target++)
	{
		s_channel *channel = target->channel;
		if (channel != 0 && --channel->field_128 == 0 && !(channel->flags & _channel_bit_10))
			function_3d2b81(channel, 3);
	}
	function_3d7f0a(set->server_packet);
	function_3d7f0a(set->packet);
	function_3d7f0a(set->second_packet);
	function_3cfefc(&set->timer, 0xffffffff);
	ExFreePool(set);
}

void c_stack::function_3d832c(s_probe_set *set, s_probe_target *target, byte state)
{
	byte old = target->state;
	byte tries = target->tries;
	target->state = state;
	target->tries = old == state ? (byte)(tries + 1) : 0;
	if (target->link.Flink != 0)
	{
		LINK_REMOVE(&target->link);
		target->link.Flink = 0;
	}
	switch (state)
	{
	case 1:
	case 2:
	case 4:
	case 5:
		LINK_INSERT_LAST(&set->ready, &target->link);
		break;
	case 6:
		if (old != state)
			function_3d7ec6(set, target);
		break;
	}
}

__forceinline void *allocate_zeros(dword size, dword tag)
{
	void *result = ExAllocatePoolWithTag(size, tag);
	if (result != 0)
		memset(result, 0, size);
	return result;
}

long c_stack::function_3d83a7(long id, long data, long data_size, long bits, long flags)
{
	long error;
	s_irql irql;
	irql.raise();
	s_security_key *key = (s_security_key *)function_3d0abc((const void *)id);
	if (key == 0)
	{
		error = k_error_invalid;
		goto done;
	}
	{
		s_listener *listener = (s_listener *)key->field_f0;
		if (flags & 16)
		{
			function_3d8269(listener);
			key->field_f0 = 0;
		}
		else
		{
			if (listener == 0)
			{
				dword size = parameters.max_replies * sizeof(s_reply) + parameters.probe_data_size * 4 + 0x40;
				listener = (s_listener *)allocate_zeros(size, 'GTEN');
				if (listener == 0)
				{
					error = k_error_no_buffers;
					goto done;
				}
				LINK_INITIALIZE(&listener->waiting);
				stop_timer(&listener->timer, &c_stack::function_3d8246);
				listener->bits_per_second = parameters.listen_kilobits * 1000;
				listener->next_tick = KeTickCount;
				listener->data = (byte *)&listener->replies[parameters.max_replies];
				listener->reply_count = parameters.max_replies;
				dword packet_size = ((parameters.probe_data_size * 4 + 7) & ~7) + 0x2b;
				if (!function_3d71ca(packet_size, &c_stack::function_3d8256, listener, &listener->packet)
					|| !function_3d71ca(packet_size, &c_stack::function_3d8256, listener, &listener->second_packet))
				{
					function_3d8269(listener);
					error = k_error_no_buffers;
					goto done;
				}
				key->field_f0 = listener;
				listener->key = key;
			}
			if (flags & 8)
				listener->bits_per_second = MIN(MAX((dword)bits, 4000), 100000000);
			if (flags & 4)
			{
				dword most = parameters.probe_data_size * 4;
				dword size = MIN((dword)data_size, most);
				listener->data_size = size;
				memcpy(listener->data, (const void *)data, size);
			}
			if (flags & 3)
				listener->enabled = flags & 1;
		}
		error = 0;
	}
done:
	irql.lower();
	return error;
}

long c_stack::function_3d8567(void *result)
{
	long error;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_probe_set **link = &probe_sets;
	s_probe_set *set;
	while ((set = *link) != 0)
	{
		if (result == &set->result_count)
			break;
		link = &set->next;
	}
	if (set == 0)
		error = k_error_invalid;
	else
	{
		*link = set->next;
		function_3d82a0(set);
		error = 0;
	}
	KfLowerIrql(irql);
	return error;
}

// true if a second message follows at once: the distance of the two tells the speed
__forceinline long is_pair(const s_probe_set *set, const s_probe_target *target)
{
	return set->probe_count > 0 && target->state != 5;
}

__forceinline dword bits_of(dword size, dword second_size, long pair)
{
	return (pair ? second_size : 0) + size;
}

void c_stack::function_3d85b8(s_probe_set *set)
{
	dword when = 0xffffffff;
	dword now = time;
	while (!LIST_EMPTY(&set->waiting))
	{
		s_probe_target *target = (s_probe_target *)set->waiting.Flink;
		if (now < target->time)
			break;
		LINK_REMOVE(&target->link);
		target->link.Flink = 0;
		switch (target->state)
		{
		case 1:
			function_3d832c(set, target, 2);
			break;
		case 2:
			if (target->tries < parameters.probe_tries)
				function_3d832c(set, target, 2);
			else
				function_3d832c(set, target, 6);
			break;
		case 4:
			if (target->sent < set->probe_count && (target->received > 0 || target->tries < parameters.data_tries))
				function_3d832c(set, target, 4);
			else
				function_3d832c(set, target, 6);
			break;
		case 5:
			if (target->tries < parameters.last_tries)
				function_3d832c(set, target, 5);
			else
				function_3d832c(set, target, 6);
			break;
		}
	}
	while (!LIST_EMPTY(&set->ready))
	{
		s_probe_target *target = (s_probe_target *)set->ready.Flink;
		if ((*(byte *)&target->key_id & 0xe0) == 0x80 && logon_state != 6)
		{
			function_3d832c(set, target, 6);
			continue;
		}
		if ((set->server_packet != 0 && BUSY(set->server_packet)) || BUSY(set->packet) || BUSY(set->second_packet))
			break;
		long pair = is_pair(set, target);
		dword bits;
		dword seconds;
		if (target->state == 2)
		{
			bits = bits_of(0x8b0, 0x440, pair);
			seconds = parameters.probe_seconds;
		}
		else if (target->through != 0)
		{
			bits = bits_of(0x2b0, 0x2b0, pair);
			seconds = parameters.data_seconds;
		}
		else
		{
			bits = bits_of(0x440, 0x440, pair);
			seconds = parameters.data_seconds;
		}
		dword tick = KeTickCount;
		dword next = set->next_tick;
		dword limit = last_tick_count + 200;
		if ((long)(next - tick) < 0)
			next = tick;
		if ((long)(limit - next) < 0)
		{
			when = now + 1;
			break;
		}
		bits = bits * 1000 / set->bits_per_second;
		set->next_tick = next + bits;
		if (target->state == 2)
			function_3d7ab8(set, target);
		else if (target->through != 0)
			function_3d7bd6(set, target);
		else
			function_3d7863(set, target);
		LINK_REMOVE(&target->link);
		target->link.Flink = 0;
		target->time = now + seconds * 5;
		s_probe_target *first = (s_probe_target *)set->waiting.Flink;
		if (first != (s_probe_target *)&set->waiting && target->time > first->time)
		{
			s_probe_target *before = (s_probe_target *)set->waiting.Blink;
			while (target->time < before->time)
				before = (s_probe_target *)before->link.Blink;
			{
				target->link.Flink = before->link.Flink;
				target->link.Blink = &before->link;
				before->link.Flink->Blink = &target->link;
				before->link.Flink = &target->link;
			}
		}
		else
			LINK_INSERT_FIRST(&set->waiting, &target->link);
		break;
	}
	if (!LIST_EMPTY(&set->waiting) && when > ((s_probe_target *)set->waiting.Flink)->time)
		when = ((s_probe_target *)set->waiting.Flink)->time;
	function_3cfefc(&set->timer, when);
}
