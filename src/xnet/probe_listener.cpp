// The other side of probes.cpp: a listener answers the probes of other consoles. Begin with listen, which makes it, then
// listener_receive_probe and listener_answer_next.
// @flags /O1 /Oi /Ob1
#include "xnet.h"

// Returns true for one packet with the data in place of two with the times: the console has asked for that, or the listener does
// not want to be measured; that answer then says so (k_probe_refused).
__forceinline long answers_with_data(const s_listener *listener, const s_reply *reply)
{
	return !listener->enabled || reply->state == k_reply_data;
}

// Makes the listener of a key, changes it, or stops it: `flags` (k_listen_...) say what, and which of the other parameters count.
// Data that is too long is cut off. Returns 0, WSAEINVAL if the key is unknown, or WSAENOBUFS.
// @retail 0x3d83a7
long c_stack::listen(const s_block8 *key_id, const void *data, dword data_size, dword bits_per_second, dword flags)
{
	long error;
	s_irql irql;
	irql.raise();
	s_security_key *key = key_find(key_id);
	if (key == 0)
	{
		error = WSAEINVAL;
		goto done;
	}
	{
		s_listener *listener = key->listener;
		if (flags & k_listen_stop)
		{
			listener_free(listener);
			key->listener = 0;
		}
		else
		{
			// a new listener: one block for it, the entries for the consoles that ask and the data; the two packets are apart
			if (listener == 0)
			{
				dword size = parameters.max_replies * sizeof(s_reply) + parameters.probe_data_size * k_probe_data_unit + sizeof(s_listener) - sizeof(s_reply);
				listener = (s_listener *)allocate_zero(size, k_listener_tag);
				if (listener == 0)
				{
					error = WSAENOBUFS;
					goto done;
				}
				LINK_INITIALIZE(&listener->waiting);
				initialize_timer(&listener->timer, &c_stack::listener_timer_due);
				listener->bits_per_second = parameters.listen_kilobits * 1000;
				listener->next_send_milliseconds = KeTickCount;
				listener->data = (byte *)&listener->replies[parameters.max_replies];
				listener->reply_count = parameters.max_replies;
				dword packet_size = padded_size(parameters.probe_data_size * k_probe_data_unit) + k_index_size + k_reply_head_size;
				if (!probe_allocate_packet(packet_size, &c_stack::listener_packet_sent, listener, &listener->packet)
					|| !probe_allocate_packet(packet_size, &c_stack::listener_packet_sent, listener, &listener->second_packet))
				{
					listener_free(listener);
					error = WSAENOBUFS;
					goto done;
				}
				key->listener = listener;
				listener->key = key;
			}
			// what the flags ask for
			if (flags & k_listen_set_rate)
				listener->bits_per_second = MIN(MAX(bits_per_second, k_lowest_rate), k_highest_rate);
			if (flags & k_listen_set_data)
			{
				dword most = parameters.probe_data_size * k_probe_data_unit;
				dword size = MIN(data_size, most);
				listener->data_size = size;
				memcpy(listener->data, data, size);
			}
			if (flags & (k_listen_enable | k_listen_disable))
				listener->enabled = flags & k_listen_enable;
		}
		error = 0;
	}
done:
	irql.lower();
	return error;
}

// Frees a listener and its packets; does nothing for 0.
// @retail 0x3d8269
void c_stack::listener_free(s_listener *listener)
{
	if (listener != 0)
	{
		probe_free_packet(listener->packet);
		probe_free_packet(listener->second_packet);
		timer_set(&listener->timer, k_never);
		ExFreePool(listener);
	}
}

// Returns true if an entry is for the same target of the same set as a probe.
__forceinline bool is_for_target(const s_reply *reply, const s_probe_message *message)
{
	return reply->target == message->target && memcmp(&reply->set_id, &message->set_id, sizeof(reply->set_id)) == 0;
}

// Takes the probe of another console: checks it and queues an answer; the answer to a pair waits for the second probe. If there
// is no room for one more console, or the probe is a bad or an old one, there is no answer.
// @retail 0x3d7f2e
void c_stack::listener_receive_probe(s_packet *packet, s_ip_address address, word port, void *data, dword size)
{
	s_probe_message *message = (s_probe_message *)data;
	int64 now;
	read_time(&now);
	if (message->header.size < sizeof(*message) || size < sizeof(*message))
		return;
	s_security_key *key = key_find(&message->key_id);
	if (key == 0)
		return;
	s_listener *listener = key->listener;
	if (listener == 0)
		return;
	if (!hmac_is_right(key->key, sizeof(key->key), message, k_probe_signed_size, message + 1, message->header.size - sizeof(*message),
		message->digest, sizeof(message->digest)))
		return;
	cipher_run(0, key->cipher_key, sizeof(key->cipher_key), &message->set_id, &message->address, k_probe_secret_size);
	if (message->zero != 0)
		return;

	// is the probe for this console? With a key for the local network the hardware address is enough
	s_console_address own;
	get_own_address(&own);
	if (memcmp(&own, &message->address, sizeof(own)) != 0)
	{
		if (KEY_KIND(&message->key_id))
			return;
		if (memcmp(&own.mac, &message->address.mac, sizeof(own.mac)) != 0)
			return;
	}

	s_reply *fallback = 0;
	s_reply *match = 0;
	dword count = listener->reply_count;
	s_reply *reply = listener->replies;
	dword oldest_first = time - SECONDS(parameters.reply_seconds);    // a first probe from before this time does not wait anymore
	dword oldest_answer;                                              // a first or single probe frees older answers as it goes

	if (message->flags & k_probe_second)
	{
		// finds the first one, which must not have come too long ago
		for (;; count--, reply++)
		{
			if (count <= 0)
				return;
			if (reply->probe >= message->probe && is_for_target(reply, message))
				break;
		}
		if (reply->probe != message->probe || reply->state != k_reply_first || reply->time < oldest_first)
			return;
		reply->second_time = now;
		reply->state = k_reply_pair;
		goto ready;
	}

	// a first or a single probe: finds an entry for it. Entries whose time has run out become free: a first probe whose second
	// one did not come, and an answer for which whoever asked has given up. If an entry for this set and target has the same
	// number or a higher one, the probe is an old one and is dropped. Best is an entry for this set and target that has the data
	// in the queue, is free, or still waited for its second probe (`match`). Without one it is the oldest free entry, or one for
	// this set and target whose times are in the queue and are then not sent (`fallback`). A free entry takes the place of such a
	// one if it is older, but never the other way round
	oldest_answer = time - SECONDS(parameters.probe_seconds * parameters.probe_tries);
	for (; count > 0; count--, reply++)
	{
		if (reply->state == k_reply_first && reply->time < oldest_first)
			reply->state = k_reply_free;
		if (reply->state > k_reply_first && reply->time < oldest_answer)
		{
			LINK_TAKE_OUT(&reply->link);
			reply->state = k_reply_free;
		}
		if (reply->state == k_reply_free && (fallback == 0 || fallback->time > reply->time))
			fallback = reply;
		if (is_for_target(reply, message))
		{
			if (reply->probe >= message->probe)
				return;
			if (reply->state == k_reply_first)
				reply->state = k_reply_free;
			if (reply->state == k_reply_free)
			{
				if (match == 0)
					match = reply;
			}
			else if (reply->state == k_reply_data)
				match = reply;
			else if (fallback == 0 || (fallback->state == k_reply_pair && fallback->time > reply->time))
				fallback = reply;
		}
	}
	if (match != 0)
		reply = match;
	else
	{
		reply = fallback;
		if (reply == 0)
			return;
	}
	reply->set_id = message->set_id;
	reply->time = time;
	reply->target = message->target;
	reply->probe = message->probe;
	if (message->flags & k_probe_single)
	{
		if (reply->state == k_reply_data)
			return;
		if (reply->state == k_reply_pair)
			LINK_TAKE_OUT(&reply->link);
		reply->state = k_reply_data;
		goto ready;
	}
	if (reply->state > k_reply_first)
		LINK_TAKE_OUT(&reply->link);
	reply->state = k_reply_first;
	reply->first_time = now;
	return;
ready:
	reply->address = address;
	reply->port = port;
	reply->mac = ((s_ethernet_header *)packet->ethernet_header())->source;
	LINK_INSERT_LAST(&listener->waiting, &reply->link);
	listener_answer_next(listener);
}

// Sends the first answer of the queue, if the two packets are free and the rate allows it; else the timer or listener_packet_sent
// comes back here.
// @retail 0x3d7788
void c_stack::listener_answer_next(s_listener *listener)
{
	dword when = k_never;
	s_reply *reply = (s_reply *)listener->waiting.Flink;
	if (reply != (s_reply *)&listener->waiting && !BUSY(listener->packet) && !BUSY(listener->second_packet))
	{
		dword bits;
		if (answers_with_data(listener, reply))
			bits = padded_size(listener->data_size) * 8 + WIRE_BITS(k_answer_packet_size);
		else
			bits = 2 * WIRE_BITS(k_answer_packet_size);

		dword next;
		if (!is_turn(this, listener->next_send_milliseconds, next))
			when = time + 1;
		else
		{
			listener->next_send_milliseconds = next + bits * 1000 / listener->bits_per_second;
			LINK_TAKE_OUT(&reply->link);
			listener_send_answer(listener, reply);
			reply->state = k_reply_free;
		}
	}
	timer_set(&listener->timer, when);
}

// Sends an answer: the times of a pair of probes in two packets, or the data of this console in one. The second packet tells the
// time between the arrivals of the two probes here (`gap`), which gives the rate to this console. The other side takes the time
// between the arrivals of the two answers, and that gives the rate back.
// @retail 0x3d74e0
void c_stack::listener_send_answer(s_listener *listener, s_reply *reply)
{
	s_packet *packet = listener->packet;
	s_packet *second = listener->second_packet;
	packet->flags &= ~(k_packet_has_ethernet | k_packet_ppp);
	s_security_key *key = listener->key;
	s_open_packet *open = (s_open_packet *)packet->data;
	// how large the packet gets
	long with_data = answers_with_data(listener, reply);
	dword data_size = with_data ? listener->data_size : 0;
	dword padded = padded_size(data_size);
	dword message_size = padded + k_reply_head_size;
	dword size = message_size + sizeof(s_open_packet);
	packet->size = (word)size;
	// the headers; a console on the same network gets the answer at its hardware address
	if (!KEY_KIND(&key->id))
	{
		packet->flags |= k_packet_has_ethernet;
		s_ethernet_header *ethernet = (s_ethernet_header *)packet->ethernet_header();
		ethernet->destination = reply->mac;
		ethernet->source = mac;
		ethernet->type = k_ethernet_ip;
		open->udp.source = k_channel_port;
	}
	else
		open->udp.source = port;
	ip_begin_header(packet, reply->address, k_protocol_udp);
	open->ip.source.value = reply->address.value == k_address_no_ip ? k_address_no_ip : address.value;
	open->udp.destination = reply->port;
	open->udp.index = 0;
	// the message, its data encrypted, and how long the first probe of a pair has waited here; in an answer with data `delay` means
	// nothing, and the other side does not look at it
	s_reply_message *message = (s_reply_message *)(open + 1);
	message->unused_4 = 0;
	message->header.size = (word)message_size;
	message->header.type = k_message_probe_answer;
	message->set_id = reply->set_id;
	message->target = reply->target;
	message->probe = reply->probe;
	message->flags = (listener->enabled ? 0 : k_probe_refused) | (with_data ? k_probe_has_data : 0);
	message->padding = (byte)(padded - data_size);
	if (padded > 0)
	{
		memcpy(message->data, listener->data, data_size);
		cipher_run(1, key->cipher_key, sizeof(key->cipher_key), &message->set_id, message->data, padded);
	}
	int64 now;
	read_time(&now);
	message->delay = microseconds_between(&now, &reply->first_time);
	message->gap = 0;
	hmac_digest(key->key, sizeof(key->key), message, k_reply_signed_size, message->data, padded, message->digest, sizeof(message->digest));
	// the second packet is a copy with its own times
	if (!with_data)
	{
		second->flags &= ~(k_packet_has_ethernet | k_packet_ppp);
		second->size = (word)size;
		if (packet->flags & k_packet_has_ethernet)
		{
			second->flags |= k_packet_has_ethernet;
			memcpy(second->ethernet_header(), packet->ethernet_header(), sizeof(s_ethernet_header));
		}
		memcpy(second->data, open, size);
		message = (s_reply_message *)(second->data + sizeof(s_open_packet));
		message->flags |= (listener->data_size ? 0 : k_probe_no_data) | k_probe_second;
		message->delay = microseconds_between(&now, &reply->second_time);
		message->gap = microseconds_between(&reply->second_time, &reply->first_time);
		hmac_digest(key->key, sizeof(key->key), message, k_reply_signed_size, 0, 0, message->digest, sizeof(message->digest));
	}
	// off they go
	BUSY(packet) = 1;
	ip_send(packet, 0);
	if (!with_data)
	{
		BUSY(second) = 1;
		ip_send(second, 0);
	}
}

// Tries to send the next answer (listener_answer_next) when the timer of a listener is due.
// @retail 0x3d8246
void c_stack::listener_timer_due(s_timer *timer)
{
	listener_answer_next(AROUND(s_listener, timer, timer));
}

// Marks a listener's packet as free, now that it has left the console, and tries to send the next answer, which needs the other packet to
// be free as well.
// @retail 0x3d8256
void c_stack::listener_packet_sent(s_packet *packet)
{
	BUSY(packet) = 0;
	listener_answer_next((s_listener *)OWNER(packet));
}
