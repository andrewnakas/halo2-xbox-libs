// Probes: they measure the way to other consoles and to servers: the time there and back, and the rate in both directions. A set
// of probes can have several targets; this file makes the sets and sends. Begin with start_probe, then probe_send_next, which decides
// who is next. The answers come to probe_results.cpp; the other side is in probe_listener.cpp.
// @flags /O1 /Oi /Ob1
#include "xnet.h"
#include "layout_checks.h"

struct s_server_message           // 0x18 bytes: the server passes on what follows
{
	s_attribute header;           // k_message_pass_on
	byte online_id[k_online_id_size];    // 0x4: to this console
};
CHECK_SIZE(s_server_message, 0x18);

struct s_channel_message          // 0x10 bytes: a probe through a channel; a large one has k_large_probe_extra zeros after it
{
	s_attribute header;
	s_block8 set_id;              // 0x4
	word target;                  // 0xc
	byte probe;                   // 0xe
	byte flags;                   // 0xf
};
CHECK_SIZE(s_channel_message, 0x10);

#define LIST_EMPTY(head) ((head)->Flink == (head))

// Returns true if a second message follows at once: the distance of the two when they arrive tells the rate.
__forceinline long is_pair(const s_probe_set *set, const s_probe_target *target)
{
	return set->probe_count > 0 && target->state != k_target_data;
}

// Fills in the result of a target that is this console itself, if it has a listener for the key: what that would answer, and the
// highest rates. The times stay 0.
__forceinline void answer_for_ourselves(c_stack *stack, s_probe_set *set, s_probe_target *target, dword index)
{
	s_security_key *key = stack->key_find(&target->key_id);
	if (key == 0)
		return;
	s_listener *listener = key->listener;
	if (listener == 0)
		return;
	s_quality *result = &set->results.targets[index];
	if (!listener->enabled)
		result->flags |= k_quality_refused;
	if (listener->data_size > 0)
	{
		memcpy(target->data, listener->data, listener->data_size);
		result->data = target->data;
		result->data_size = (word)listener->data_size;
		result->flags |= k_quality_has_data;
	}
	result->sent = (word)set->wanted_count;
	result->received = (word)set->wanted_count;
	result->flags |= k_quality_final | k_quality_answered;
	result->up_rate = k_highest_rate;
	result->down_rate = k_highest_rate;
	stack->probe_set_event(set);
}

// Notes the console number `index` in its target, and makes what is the same in every probe for it: the keys for the digest and the cipher,
// and the encrypted part of the message.
__forceinline void prepare_console(c_stack *stack, const s_probe_set *set, s_probe_target *target, const s_console_address **consoles,
	const s_block8 **ids, const void **keys, dword index)
{
	target->key_id = *ids[index];
	target->console = *consoles[index];
	memcpy(target->secret_address, consoles[index], sizeof(target->secret_address));
	stack->key_derive(&target->key_id, keys[index], target->key, sizeof(target->key), target->cipher_key, sizeof(target->cipher_key));
	stack->cipher_run(1, target->cipher_key, sizeof(target->cipher_key), &set->id, target->secret_address, k_probe_secret_size);
}

// Decides how the probes get to a console, and gives its target the first state. A console on the local network or behind the same router is
// measured at once; one on the internet is tried first (k_target_trying); one that cannot be reached is done. So is this console itself,
// which gets its result without a packet. `index`: its place in the results.
__forceinline void begin_console(c_stack *stack, s_probe_set *set, s_probe_target *target, dword index, long data_only)
{
	if (KEY_KIND(&target->key_id) != k_key_local && KEY_KIND(&target->key_id) != k_key_online)
		stack->probe_set_state(set, target, k_target_done);
	else if (memcmp(&stack->mac, &target->console.mac, sizeof(stack->mac)) == 0)
	{
		answer_for_ourselves(stack, set, target, index);
		stack->probe_set_state(set, target, k_target_done);
	}
	else if (KEY_KIND(&target->key_id) == k_key_online)
	{
		if (stack->logon_state == k_logon_done && target->console.address != 0 && target->console.online_address != 0 && target->console.online_port != 0)
		{
			// where the probes go
			dword *to = &target->address;
			word *port = &target->port;
			if (target->console.online_address == stack->server->outside.address)
			{
				// behind the same router
				*to = target->console.address;
				*port = k_channel_port;
				stack->probe_set_state(set, target, data_only ? k_target_data : k_target_measuring);
			}
			else
			{
				*to = target->console.online_address;
				*port = target->console.online_port;
				stack->probe_set_state(set, target, k_target_trying);
			}
		}
		else
			stack->probe_set_state(set, target, k_target_done);
	}
	else
		stack->probe_set_state(set, target, data_only ? k_target_data : k_target_measuring);
}

// Finds or makes the channel through which the server number `index` is measured, and gives its target the first state: it waits if the
// channel has to be opened first, and is done if there can be none.
__forceinline void begin_server(c_stack *stack, s_probe_set *set, s_probe_target *target, const s_ip_address *addresses, const dword *services,
	dword index, long data_only)
{
	target->in_channel = 1;
	s_ip_address to = addresses[index];
	if (to.is_made_up())
	{
		s_channel *channel = stack->channel_find(to.value);
		if (channel != 0 && channel->is_server)
			to = channel->remote_address;
	}
	if (!to.is_host() || to.value == stack->address.value)
	{
		stack->probe_set_state(set, target, k_target_done);
		return;
	}
	dword service = services[index];
	s_service_session *session = stack->service_session(service);
	if (session == 0)
	{
		stack->probe_set_state(set, target, k_target_done);
		return;
	}
	s_channel *channel = stack->channel_find_server(to, service, session);
	if (channel == 0)
		channel = stack->channel_new_server(to.value, service);
	if (channel == 0 || channel->state == k_channel_closed)
	{
		stack->probe_set_state(set, target, k_target_done);
		return;
	}
	channel->probe_count++;
	target->channel = channel;
	if (channel->state == k_channel_new)
		stack->channel_connect(channel);
	if (is_connecting(channel))
		stack->probe_set_state(set, target, k_target_connecting);
	else
		stack->probe_set_state(set, target, data_only ? k_target_data : k_target_measuring);
}

// Makes a set of probes for several consoles and servers and begins to send, if one of them can be reached already. Returns 0, or
// WSAENOBUFS. `out` gets the place of the results, which fill themselves until the caller frees them with free_probe. `answers`:
// how many pairs should come back from each target, at most k_most_answers, 0 for the data only; a target that does not answer
// any longer is finished with fewer. `bits_per_second`: the rate for sending, 0 for the usual one. `event`, which may be 0, is set
// each time a target is finished; before that for each complete pair of a console and for the first one of a server, and with
// k_probe_large_packets when half of the pairs of a server are there. A target that cannot be asked at all is finished at once:
// its result is final, but has no times and no rates.
// @retail 0x3d915c
long c_stack::start_probe(dword console_count, const s_console_address **consoles, const s_block8 **ids, const void **keys,
	dword address_count, const s_ip_address *addresses, const dword *services, dword answers, dword bits_per_second, dword flags,
	HANDLE event, s_probe_results **out)
{
	s_probe_set *set = probe_set_allocate(console_count + address_count, answers, bits_per_second, flags, event);
	if (set == 0)
		return WSAENOBUFS;
	long data_only = set->probe_count == 0;
	s_probe_target *target = set->targets;

	// the keys of the consoles, before the set can be seen by the ticks and the interrupt
	for (dword i = 0; i < console_count; i++, target++)
		prepare_console(this, set, target, consoles, ids, keys, i);

	s_irql irql;
	irql.raise();
	set->next = probe_sets;
	probe_sets = set;

	// the first state of each target: the consoles, then the servers
	target = set->targets;
	dword i;
	for (i = 0; i < console_count; i++, target++)
		begin_console(this, set, target, i, data_only);

	dword target_count = set->target_count;
	for (; i < target_count; i++, target++)
		begin_server(this, set, target, addresses, services, i - console_count, data_only);

	*out = &set->results;
	probe_send_next(set);
	irql.lower();
	return 0;
}

// Frees a set of probes that belongs to these results, whether it is finished or not. Returns 0, or WSAEINVAL if there is none.
// @retail 0x3d8567
long c_stack::free_probe(const s_probe_results *results)
{
	long error;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_probe_set **link = &probe_sets;
	s_probe_set *set;
	while ((set = *link) != 0)
	{
		if (results == &set->results)
			break;
		link = &set->next;
	}
	if (set == 0)
		error = WSAEINVAL;
	else
	{
		*link = set->next;
		probe_set_free(set);
		error = 0;
	}
	KfLowerIrql(irql);
	return error;
}

// Makes a set with room for all targets, their results and their data, and its three packets. Nothing is known of the targets
// yet. Returns 0 if there is no memory.
// @retail 0x3d8f61
s_probe_set *c_stack::probe_set_allocate(dword target_count, dword answers, dword bits_per_second, dword flags, void *event)
{
	dword wanted;
	dword probe_count = 0;
	if (answers == 0)
		wanted = 0;
	else
	{
		wanted = MIN(answers, k_most_answers);
		// a pair also goes out with the direct try (k_target_trying) and with each invitation, the first one and invite_tries more
		probe_count = parameters.invite_tries + wanted + 2;
	}
	dword probe_size = probe_count * sizeof(s_probe);
	dword data_size = parameters.probe_data_size * k_probe_data_unit;
	dword sort_size = probe_count != 0 ? probe_count * (2 * sizeof(dword) + sizeof(s_probe_group)) : 0;
	// one block for all: the set, for each target its record, its result, its data and its pairs, and the room to sort
	dword size = target_count * (sizeof(s_probe_target) + sizeof(s_quality) + data_size + probe_size) + sort_size + sizeof(s_probe_set) - sizeof(s_quality);
	s_probe_set *set = (s_probe_set *)ExAllocatePoolWithTag(size, k_probe_set_tag);
	if (set == 0)
		return 0;
	memset(set, 0, size);
	random_bytes(&set->id, sizeof(set->id));
	initialize_timer(&set->timer, &c_stack::probe_timer_due);
	LINK_INITIALIZE(&set->ready);
	LINK_INITIALIZE(&set->waiting);
	set->event = reference_event((HANDLE)event);
	set->flags = flags;
	set->bits_per_second = bits_per_second != 0 ? MIN(MAX(bits_per_second, k_lowest_rate), k_highest_rate) : parameters.probe_kilobits * 1000;
	set->next_send_milliseconds = KeTickCount;
	set->probe_count = probe_count;
	set->wanted_count = wanted;
	dword packet_size = k_index_size + sizeof(s_probe_message);
	if (flags & k_probe_large_packets)
		packet_size = k_index_size + sizeof(s_probe_message) + k_large_probe_extra;
	if (!probe_allocate_packet(k_invite_packet_size - sizeof(s_ip_header) - sizeof(s_udp_header), &c_stack::probe_packet_sent, set, &set->server_packet)
		|| !probe_allocate_packet(packet_size, &c_stack::probe_packet_sent, set, &set->packet)
		|| !probe_allocate_packet(packet_size, &c_stack::probe_packet_sent, set, &set->second_packet))
	{
		probe_set_free(set);
		return 0;
	}

	// after the set: the results, the targets, the room to sort, and the data and the pairs of each target
	byte *end = (byte *)&set->results.targets[target_count];
	set->targets = (s_probe_target *)end;
	s_probe_target *targets = (s_probe_target *)end;
	end += target_count * sizeof(s_probe_target);
	set->target_count = target_count;
	if (sort_size > 0)
	{
		set->sort_room = (dword *)end;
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
	set->results.count = target_count;
	set->results.pending = target_count;
	return set;
}

// Frees a set of probes with its packets. A channel that only the probes have kept goes, too.
// @retail 0x3d82a0
void c_stack::probe_set_free(s_probe_set *set)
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
		if (channel != 0 && --channel->probe_count == 0 && !(channel->flags & k_channel_held))
			channel_free(channel, k_close_probes_done);
	}
	probe_free_packet(set->server_packet);
	probe_free_packet(set->packet);
	probe_free_packet(set->second_packet);
	timer_set(&set->timer, k_never);
	ExFreePool(set);
}

// Makes a packet that can be sent again and again. `release` is called each time it has left the console: it has to mark it as
// free (BUSY) and may send the next one. True if the packet is in `out`, and also for a size of 0, which makes none and leaves `out` as it is;
// false if there is no memory.
// @retail 0x3d71ca
long c_stack::probe_allocate_packet(dword size, packet_callback release, void *owner, s_packet **out)
{
	if (size > 0)
	{
		s_owned_packet *packet = (s_owned_packet *)packet_allocate(k_probe_packet_tag, k_packet_udp, size, 0, sizeof(s_owned_packet), release);
		if (packet == 0)
			return 0;
		packet->busy = 0;
		packet->owner = owner;
		*out = (s_packet *)packet;
	}
	return 1;
}

// Frees a packet of probe_allocate_packet, if there is one. If it is on its way out, that happens as soon as it has left.
// @retail 0x3d7f0a
void c_stack::probe_free_packet(s_packet *packet)
{
	if (packet != 0)
	{
		if (BUSY(packet))
		{
			OWNER(packet) = 0;
			packet->release = &c_stack::packet_free;
		}
		else
			packet_free(packet);
	}
}

// Sets the event of the program, if it has given one: there is something new in the results.
// @retail 0x3d71b1
void c_stack::probe_set_event(s_probe_set *set)
{
	if (set->event != 0)
		KeSetEvent(set->event, 1, 0);
}

// Reads the performance counter; never 0, which stands for "no time".
// @retail 0x3d7203
void c_stack::read_time(int64 *time)
{
	read_performance_counter((LARGE_INTEGER *)time);
	if (*time == 0)
		*time = 1;
}

// Gives the microseconds from `before` to `time`.
// @retail 0x3d7223
dword c_stack::microseconds_between(const int64 *time, const int64 *before)
{
	int64 difference = *time - *before;
	return counter_to_microseconds(&difference);
}

// Lets targets that have waited long enough go to their next state, sends what the first target that is ready wants to send, if
// the rate allows it, and sets the timer for the next time that there is something to do.
// @retail 0x3d85b8
void c_stack::probe_send_next(s_probe_set *set)
{
	dword when = k_never;
	dword now = time;

	// those whose time has run out
	while (!LIST_EMPTY(&set->waiting))
	{
		s_probe_target *target = (s_probe_target *)set->waiting.Flink;
		if (now < target->time)
			break;
		LINK_TAKE_OUT(&target->link);
		switch (target->state)
		{
		case k_target_trying:
			probe_set_state(set, target, k_target_inviting);
			break;
		case k_target_inviting:
			if (target->tries < parameters.invite_tries)
				probe_set_state(set, target, k_target_inviting);
			else
				probe_set_state(set, target, k_target_done);
			break;
		case k_target_measuring:
			if (target->sent < set->probe_count && (target->received > 0 || target->tries < parameters.probe_tries))
				probe_set_state(set, target, k_target_measuring);
			else
				probe_set_state(set, target, k_target_done);
			break;
		case k_target_data:
			if (target->tries < parameters.data_tries)
				probe_set_state(set, target, k_target_data);
			else
				probe_set_state(set, target, k_target_done);
			break;
		}
	}

	// the first one that wants to send
	while (!LIST_EMPTY(&set->ready))
	{
		s_probe_target *target = (s_probe_target *)set->ready.Flink;
		if (KEY_KIND(&target->key_id) == k_key_online && logon_state != k_logon_done)
		{
			probe_set_state(set, target, k_target_done);
			continue;
		}
		if ((set->server_packet != 0 && BUSY(set->server_packet)) || BUSY(set->packet) || BUSY(set->second_packet))
			break;                // probe_packet_sent comes back here
		// What it will send counts for the rate. As in the original the extra bytes of k_probe_large_packets are left out of
		// that, so that with them more is sent in a second than the title has allowed. `seconds`: how long it then waits for the
		// answer
		long pair = is_pair(set, target);
		dword bits;
		dword seconds;
		if (target->state == k_target_inviting)
		{
			bits = WIRE_BITS(k_invite_packet_size) + WIRE_BITS(k_probe_packet_size) + (pair ? WIRE_BITS(k_probe_packet_size) : 0);
			seconds = parameters.invite_seconds;
		}
		else if (target->in_channel != 0)
		{
			bits = WIRE_BITS(k_channel_probe_size) + (pair ? WIRE_BITS(k_channel_probe_size) : 0);
			seconds = parameters.probe_seconds;
		}
		else
		{
			bits = WIRE_BITS(k_probe_packet_size) + (pair ? WIRE_BITS(k_probe_packet_size) : 0);
			seconds = parameters.probe_seconds;
		}

		dword next;
		if (!is_turn(this, set->next_send_milliseconds, next))
		{
			when = now + 1;
			break;
		}
		set->next_send_milliseconds = next + bits * 1000 / set->bits_per_second;
		if (target->state == k_target_inviting)
			probe_send_invitation(set, target);
		else if (target->in_channel != 0)
			probe_send_in_channel(set, target);
		else
			probe_send(set, target);

		// now it waits; the list is sorted by time
		LINK_TAKE_OUT(&target->link);
		target->time = now + SECONDS(seconds);
		s_probe_target *first = (s_probe_target *)set->waiting.Flink;
		if (first != (s_probe_target *)&set->waiting && target->time > first->time)
		{
			s_probe_target *before = (s_probe_target *)set->waiting.Blink;
			while (target->time < before->time)
				before = (s_probe_target *)before->link.Blink;
			LINK_INSERT_AFTER(&before->link, &target->link);
		}
		else
			LINK_INSERT_FIRST(&set->waiting, &target->link);
		break;
	}

	if (!LIST_EMPTY(&set->waiting) && when > ((s_probe_target *)set->waiting.Flink)->time)
		when = ((s_probe_target *)set->waiting.Flink)->time;
	timer_set(&set->timer, when);
}

// Gives a target a state: one that has something to send goes to the end of the list `ready`, one that is finished gets its
// result. The same state once more counts as one more try.
// @retail 0x3d832c
void c_stack::probe_set_state(s_probe_set *set, s_probe_target *target, byte state)
{
	byte old = target->state;
	byte tries = target->tries;
	target->state = state;
	target->tries = old == state ? (byte)(tries + 1) : 0;
	if (target->link.Flink != 0)
		LINK_TAKE_OUT(&target->link);
	switch (state)
	{
	case k_target_trying:
	case k_target_inviting:
	case k_target_measuring:
	case k_target_data:
		LINK_INSERT_LAST(&set->ready, &target->link);
		break;
	case k_target_done:
		if (old != state)
			probe_target_done(set, target);
		break;
	}
}

// Writes into the message of a probe which one it is: its set, its target, its number, and whether a second one follows. The number is
// `sent`, which counts all probes to this target, a pair as one; `tries` begins again with each state.
template <class message_type> __forceinline void name_probe(message_type *message, const s_probe_set *set, s_probe_target *target, long pair)
{
	message->set_id = set->id;
	message->target = (word)(target - set->targets);
	message->probe = (byte)target->sent;
	target->sent++;
	message->flags = pair ? 0 : k_probe_single;
}

// Sends a probe directly to a console, or a pair of them if the times are wanted (is_pair). It is signed with the key of the
// target; its encrypted part was made in start_probe.
// @retail 0x3d7863
void c_stack::probe_send(s_probe_set *set, s_probe_target *target)
{
	s_packet *packet = set->packet;
	s_packet *second = set->second_packet;
	s_open_packet *open = (s_open_packet *)packet->data;
	packet->flags = (packet->flags & ~(k_packet_has_ethernet | k_packet_ppp | k_packet_layout)) | k_packet_udp;
	long pair = is_pair(set, target);
	packet->size = k_probe_packet_size;
	// the headers: through the internet to the address of the target, or on the local network to its hardware address
	ip_begin_header(packet, 0, k_protocol_udp);
	if (KEY_KIND(&target->key_id) == k_key_online)
	{
		open->ip.source = address;
		open->ip.destination.value = target->address;
		open->udp.source = port;
		open->udp.destination = target->port;
	}
	else
	{
		packet->flags |= k_packet_has_ethernet;
		s_ethernet_header *ethernet = (s_ethernet_header *)packet->ethernet_header();
		ethernet->destination = target->mac;
		ethernet->source = mac;
		ethernet->type = k_ethernet_ip;
		open->ip.source.value = k_address_no_ip;
		open->ip.destination.value = k_address_no_ip;
		open->udp.source = k_channel_port;
		open->udp.destination = k_channel_port;
	}
	// the message: which set, which target, which probe, then the encrypted address and the digest over all of it
	open->udp.index = 0;
	s_probe_message *message = (s_probe_message *)(open + 1);
	message->unused_4 = 0;
	message->header.size = sizeof(*message);
	message->header.type = k_message_probe;
	name_probe(message, set, target, pair);
	message->key_id = target->key_id;
	memcpy(&message->address, target->secret_address, sizeof(target->secret_address));
	message->zero = target->secret_zero;
	set->results.targets[message->target].sent = (word)target->sent;
	hmac_digest(target->key, sizeof(target->key), message, k_probe_signed_size, message + 1, message->header.size - sizeof(*message),
		message->digest, sizeof(message->digest));
	// the second one of a pair is a copy with another flag, and so with another digest
	if (pair)
	{
		second->flags = (second->flags & ~(k_packet_has_ethernet | k_packet_ppp | k_packet_layout)) | k_packet_udp;
		second->size = k_probe_packet_size;
		if (packet->flags & k_packet_has_ethernet)
		{
			second->flags |= k_packet_has_ethernet;
			memcpy(second->ethernet_header(), packet->ethernet_header(), sizeof(s_ethernet_header));
		}
		memcpy(second->data, open, k_probe_packet_size);
		s_probe_message *second_message = (s_probe_message *)(second->data + sizeof(s_open_packet));
		second_message->flags = k_probe_second;
		hmac_digest(target->key, sizeof(target->key), second_message, k_probe_signed_size, second_message + 1,
			second_message->header.size - sizeof(*message), second_message->digest, sizeof(message->digest));
		read_time(&target->probes[message->probe].sent_time);
	}
	BUSY(packet) = 1;
	ip_send(packet, 0);
	if (pair)
	{
		BUSY(second) = 1;
		ip_send(second, 0);
	}
}

// Invites a console through the server to send us a packet, and sends the probe as well, which opens our router for the packets
// of that console.
// @retail 0x3d7ab8
void c_stack::probe_send_invitation(s_probe_set *set, s_probe_target *target)
{
	s_packet *packet = set->server_packet;
	s_open_packet *open = (s_open_packet *)packet->data;
	packet->flags = (packet->flags & ~(k_packet_has_ethernet | k_packet_ppp | k_packet_layout)) | k_packet_message
		| PACKET_SET_PADDING(k_invite_padding) | PACKET_SET_SECRET_SIZE(k_invite_secret_size);
	ip_begin_header(packet, server->address, 0);
	// to the server: the invitation inside of a message that it passes on
	s_server_message *envelope = (s_server_message *)(open + 1);
	envelope->header.type = k_message_pass_on;
	envelope->header.size = sizeof(s_server_message) + sizeof(s_invite_message);
	memcpy(envelope->online_id, target->online_id, sizeof(envelope->online_id));
	s_invite_message *message = (s_invite_message *)(envelope + 1);
	message->unused_4 = 0;
	message->type = k_message_invitation;
	message->size = sizeof(*message);
	message->key_id = target->key_id;
	message->set_id = set->id;
	message->target = target - set->targets;
	message->address = server->outside.address;
	message->port = *online_port(server);
	message->flags = k_invite_probe;
	hmac_digest(target->key, sizeof(target->key), message, k_invite_signed_size, message + 1, 0, message->digest, sizeof(message->digest));
	BUSY(packet) = 1;
	send_protected_packet(packet, server, 0);
	probe_send(set, target);
}

// Sends a probe, or a pair of them, through the channel to a server. With k_probe_large_packets every second call for a target
// sends larger packets, one or both, each with k_large_probe_extra zeros more.
// @retail 0x3d7bd6
void c_stack::probe_send_in_channel(s_probe_set *set, s_probe_target *target)
{
	s_packet *packet = set->packet;
	s_packet *second = set->second_packet;
	s_channel *channel = target->channel;
	dword extra = (set->flags & k_probe_large_packets) && (target->sent & 1) ? k_large_probe_extra : 0;
	packet->flags = (packet->flags & ~(k_packet_has_ethernet | k_packet_ppp | k_packet_layout))
		| PACKET_SET_SECRET_SIZE(extra + sizeof(s_channel_message)) | k_packet_message;
	packet->size = (word)(extra + k_channel_probe_size);
	byte *ip = packet->data;
	long pair = is_pair(set, target);
	ip_begin_header(packet, channel->address, 0);
	// the message; the channel encrypts and signs it
	s_channel_message *message = (s_channel_message *)(ip + sizeof(s_open_packet));
	message->header.size = (word)(extra + sizeof(s_channel_message));
	message->header.type = k_message_channel_probe;
	name_probe(message, set, target, pair);
	if (extra != 0)
		memset(message + 1, 0, extra);
	set->results.targets[message->target].sent = (word)target->sent;
	// the second one of a pair
	if (pair)
	{
		second->flags = (second->flags & ~(k_packet_has_ethernet | k_packet_ppp | k_packet_layout))
			| PACKET_SET_SECRET_SIZE(extra + sizeof(s_channel_message)) | k_packet_message;
		second->size = (word)(extra + k_channel_probe_size);
		memcpy(second->ethernet_header(), packet->ethernet_header(), sizeof(s_ethernet_header));
		memcpy(second->data, packet->data, extra + k_channel_probe_size);
		((s_channel_message *)(second->transport_header() + sizeof(s_secure_header)))->flags = k_probe_second;
		read_time(&target->probes[message->probe].sent_time);
	}
	BUSY(packet) = 1;
	send_protected_packet(packet, channel, 0);
	if (pair)
	{
		BUSY(second) = 1;
		send_protected_packet(second, channel, 0);
	}
}

// Ends the probes for a target: works out its result, counts it as through, and sets the event.
// @retail 0x3d7ec6
void c_stack::probe_target_done(s_probe_set *set, s_probe_target *target)
{
	s_quality *result = &set->results.targets[target - set->targets];
	if (!(result->flags & k_quality_final))
	{
		probe_fill_quality(set, target);
		result->flags |= k_quality_final;
	}
	set->results.pending--;
	probe_set_event(set);
}

// Starts the targets that use a channel once it is open, or ends them if it was closed.
// @retail 0x3d8e9f
void c_stack::probe_channel_changed(s_channel *channel)
{
	for (s_probe_set *set = probe_sets; set != 0; set = set->next)
	{
		dword target_count = set->target_count;
		s_probe_target *target = set->targets;
		long changed = 0;
		for (dword i = 0; i < target_count; i++, target++)
			if (target->channel == channel)
			{
				if (channel->state == k_channel_closed)
				{
					if (target->state != k_target_done)
					{
						probe_set_state(set, target, k_target_done);
						changed = 1;
					}
					channel->probe_count--;
					target->channel = 0;
				}
				else if (target->state == k_target_connecting)
				{
					probe_set_state(set, target, set->probe_count > 0 ? k_target_measuring : k_target_data);
					changed = 1;
				}
			}
		if (changed)
			probe_send_next(set);
	}
}

// Sends what is next in a set when its timer is due.
// @retail 0x3d8f3e
void c_stack::probe_timer_due(s_timer *timer)
{
	probe_send_next(AROUND(s_probe_set, timer, timer));
}

// Marks a packet of a set as free, now that it has left the console, and sends what is next.
// @retail 0x3d8f4e
void c_stack::probe_packet_sent(s_packet *packet)
{
	BUSY(packet) = 0;
	probe_send_next((s_probe_set *)OWNER(packet));
}
