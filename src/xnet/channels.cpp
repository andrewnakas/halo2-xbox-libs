// Channels: the table of them, how they are made, found, connected, watched and closed. xnet.h says what a channel is. Begin with
// address_for_console, which makes one, then channel_connect, channel_opened and channel_close; channels_scan watches them.
// security_start and security_stop begin and end this level of the stack: the output, the search for an address, the routes, the keys and the
// channels.
// @flags /O1 /Oi /Ob1
#include "xnet.h"

// Tells the other side that the channel ends, unless that was tried already or the other side has told us (k_channel_closing), or the
// channel was never open.
__forceinline void tell_close(c_stack *stack, s_channel *channel, dword reason)
{
	if (channel->state >= k_channel_open && !channel->is_closing)
	{
		channel->flags |= k_channel_closing;
		stack->channel_send_close(channel, reason);
	}
}

// Returns true if the channel to a server is good for this service: it was made for it, or for another one with the same ticket.
__forceinline bool serves(c_stack *stack, const s_channel *channel, dword service_id, const s_service_session *session)
{
	if (channel->service_id == service_id)
		return true;
	s_service_session *other = stack->service_session(channel->service_id);
	return other != 0 && session->ticket_index == other->ticket_index;
}

// Finds the channel to the server at `address` that is good for this service, see serves. `flag`: k_channel_server or
// k_channel_direct. Returns 0 if there is none.
__forceinline s_channel *find_server(c_stack *stack, dword flag, const dword &address, dword service_id, const s_service_session *session)
{
	s_channel *channel = stack->channels;
	for (dword count = stack->parameters.max_channels; count > 0; count--)
	{
		if (channel->state != k_channel_free && (channel->flags & flag) && channel->remote_address.value == address)
		{
			if (serves(stack, channel, service_id, session))
				return channel;
		}
		channel++;
	}
	return 0;
}

// Frees memory of the kernel's pool; a null pointer is allowed.
__forceinline void free_memory(void *memory)
{
	if (memory != 0)
		ExFreePool(memory);
}

// Starts the output, prepares the search for an address and the list of routes; makes room for keys, channels and a challenge, and
// the key for packets to everybody. Returns 0 or a status. As in the original, if there is no memory for the keys, the channels or the
// challenge, the bare error code WSAENOBUFS comes back, a number above 0 that start() takes for a good status: the network then starts
// without what is missing, and its first tick divides by scan_delay, which is still 0 (channels_scan).
// @retail 0x3d0d3c
long c_stack::security_start(s_start *start)
{
	long result = output_start(start);
	if (FAILED(result))
		return result;
	set_flags(k_stack_security_started);
	result = address_start();
	if (FAILED(result))
		return result;
	LINK_INITIALIZE(&routes);
	security_keys = (s_security_key *)allocate_zero(parameters.max_security_keys * sizeof(s_security_key), k_security_keys_tag);
	if (security_keys == 0)
		return WSAENOBUFS;
	channels = (s_channel *)allocate_zero(parameters.max_channels * sizeof(s_channel), k_channels_tag);
	if (channels == 0)
		return WSAENOBUFS;
	challenge = (s_challenge *)LocalAlloc(LMEM_ZEROINIT, sizeof(s_challenge));
	if (challenge == 0)
		return WSAENOBUFS;

	// the key for packets to everybody: the same in all consoles with this program
	struct { byte number; byte lan_key[k_key_size]; } seed;
	byte digest[2 * k_digest_size];
	memcpy(seed.lan_key, EXECUTABLE->certificate->lan_key, sizeof(seed.lan_key));
	seed.number = 0;
	XcHMAC_2d6f96(&XboxLANKey, k_key_size, &seed, sizeof(seed), 0, 0, digest);
	seed.number = 1;
	XcHMAC_2d6f96(&XboxLANKey, k_key_size, &seed, sizeof(seed), 0, 0, digest + k_digest_size);
	memcpy(key, digest, sizeof(key));
	memcpy(cipher_key, digest + sizeof(key), sizeof(cipher_key));
	XcDESKeyParity_36d200(cipher_key, sizeof(cipher_key));
	seed.number = 2;
	XcHMAC_2d6f96(&XboxLANKey, k_key_size, &seed, sizeof(seed), 0, 0, digest);
	vector = *(s_block8 *)digest;
	random_bytes(&channel_number, sizeof(channel_number));
	scan_delay = SECONDS(parameters.scan_seconds);
	// the first values of what counts on
	KeQuerySystemTime(&system_time);
	port = k_channel_port;
	random_bytes(&packet_id, sizeof(packet_id));
	return 0;
}

// Ends the connections and takes down what security_start has made: the search for an address, the routes, the keys, the channels
// and the output. The memory for a challenge stays; stop() frees it later, at the normal interrupt level (free_challenge).
// @retail 0x3d3725
void c_stack::security_stop()
{
	disconnect();
	if (flags & k_stack_security_started)
	{
		address_stop();
		route_remove_all();
		reassembly_free_all();
		if (security_keys != 0)
		{
			dword count = security_key_count;
			s_security_key *key = &security_keys[count - 1];
			for (; count > 0; count--)
			{
				remove_key(&key->id);
				key--;
			}
			free_memory(security_keys);
		}
		if (channels != 0)
		{
			s_channel *channel = channels;
			for (dword count = parameters.max_channels; count > 0; count--)
			{
				channel_free(channel, k_close_by_stack);
				channel++;
			}
			free_memory(channels);
		}
	}
	set_flags(k_stack_security_stopped);
	output_stop();
}

// Gives the made-up address for another console, and makes the channel if there is none; it is not connected yet. For this
// console itself the address is k_address_loopback. If a console of the online service has another address than before, its old
// channel is closed. Returns 0, WSAEINVAL if there is no such key or, with an online key, no online address, or WSAENOMORE if the
// table is full.
// @retail 0x3d4cf3
long c_stack::address_for_console(const s_console_address *console, const s_block8 *key_id, dword *out)
{
	if (memcmp(mac.bytes, console->mac.bytes, sizeof(mac)) == 0)
	{
		*out = k_address_loopback;
		return 0;
	}
	if (KEY_KIND(key_id) == k_key_online && console->online_address == 0)
		return WSAEINVAL;
	long error;
	s_irql irql;
	irql.raise();
	s_security_key *key = key_find(key_id);
	if (key == 0)
		error = WSAEINVAL;
	else
	{
		s_channel *channel = channel_find_console(console, key_id);
		// a new channel takes over the time of the old one's last key message
		s_block8 time = { 0 };
		if (channel != 0)
		{
			time = *(s_block8 *)&channel->peer.time;
			if (channel->is_online && memcmp(&channel->console, console, sizeof(*console)) != 0)
				channel_close(channel, k_close_by_stack);
			if (channel->state == k_channel_closed)
			{
				channel_free(channel, k_close_by_stack);
				channel = 0;
			}
		}
		if (channel == 0)
		{
			channel = channel_new_console(console, key);
			if (channel == 0)
			{
				error = WSAENOMORE;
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

// Gives the made-up address for a server of the online service, and makes the channel if there is none; nothing is sent yet.
// Returns 0, WSAEINVAL if there is no ticket for the service or the address is our own or not that of a machine, or WSAENOMORE if
// the table is full.
// @retail 0x3d4e14
long c_stack::address_for_server(s_ip_address address, dword service_id, dword *out)
{
	if (!address.is_host() || address.value == this->address.value)
		return WSAEINVAL;
	s_irql irql;
	irql.raise();
	s_service_session *session = service_session(service_id);
	if (session != 0)
	{
		s_channel *channel = channel_find_server(address, service_id, session);
		if (channel == 0)
			channel = channel_new_server(address.value, service_id);
		if (channel == 0)
		{
			irql.lower();
			return WSAENOMORE;
		}
		channel->flags |= k_channel_held;
		*out = channel->address;
		goto done;
	}
	irql.lower();
	return WSAEINVAL;
done:
	irql.lower();
	return 0;
}

// Gives the made-up address for a server whose key the program knows, and makes the channel if there is none; nothing is sent
// yet. The server's address and port are in `console` as the online ones. Returns 0, WSAEINVAL if the address or the key is not
// good or there is no ticket, or WSAENOMORE if the table is full.
// @retail 0x3d4ea9
long c_stack::address_for_direct_server(const s_console_address *console, dword service_id, const s_block8 *key_id, dword *out)
{
	s_ip_address address = console->online_address;
	if (!address.is_host() || address.value == this->address.value || KEY_KIND(key_id) != k_key_direct || console->address != 0)
		return WSAEINVAL;
	long error;
	s_irql irql;
	irql.raise();
	s_security_key *key = key_find(key_id);
	if (key == 0)
		error = WSAEINVAL;
	else
	{
		s_service_session *session = service_session(service_id);
		if (session == 0)
			error = WSAEINVAL;
		else
		{
			s_channel *channel = channel_find_direct((const s_server_address *)console, service_id, session);
			if (channel == 0)
				channel = channel_new_direct((const s_server_address *)console, service_id, key);
			if (channel == 0)
				error = WSAENOMORE;
			else
			{
				channel->flags |= k_channel_held;
				*out = channel->address;
				error = 0;
			}
		}
	}
	irql.lower();
	return error;
}

// Gives the console, and the id of the key, behind a made-up address; for k_address_loopback this console, without an id. Both
// pointers may be 0; what they lead to is cleared first. Returns 0, or WSAEINVAL if there is no channel with this address, if it
// is closed, or if it leads to a server of the online service. As in the original a channel to a server whose key the program
// knows (k_channel_direct) is not sorted out, though its record has no console and no key at these places: `console` gets other
// numbers, and for `id` the number of the service is taken for the address of a key.
// @retail 0x3d2010
long c_stack::console_for_address(dword address, s_console_address *console, s_block8 *id)
{
	if (console != 0)
		memset(console, 0, sizeof(*console));
	if (id != 0)
		memset(id, 0, sizeof(*id));
	if (address == k_address_loopback)
	{
		if (console != 0)
			get_own_address(console);
		return 0;
	}
	long result;
	s_irql irql;
	irql.raise();
	s_channel *channel = channel_find(address);
	if (channel != 0 && channel->state != k_channel_closed && !channel->is_server)
	{
		if (console != 0)
			*console = channel->console;
		if (id != 0)
			*id = channel->key->id;
		result = 0;
	}
	else
		result = WSAEINVAL;
	irql.lower();
	return result;
}

// Returns true for a made-up address without a channel, or with a closed one.
// @retail 0x3d1664
long c_stack::is_dead_address(dword address)
{
	if (s_ip_address(address).is_made_up())
	{
		s_irql irql;
		irql.raise();
		s_channel *channel = channel_find(address);
		long result = channel != 0 && channel->state != k_channel_closed ? 0 : 1;
		irql.lower();
		return result;
	}
	return 0;
}

// Closes the channel behind a made-up address and returns 0. One to a server is freed, too, even if it was closed already.
// Returns WSAEINVAL if there is no channel, if one to a console is closed already, or for the one of the logon, which stays open.
// @retail 0x3d3699
long c_stack::close_channel(dword address)
{
	long result;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_channel *channel = channel_find(address);
	if (channel == 0)
	{
		result = WSAEINVAL;
		goto done;
	}
	if (channel == server)
	{
		result = WSAEINVAL;
		goto done;
	}
	if (!(channel->flags & (k_channel_local | k_channel_online)))
	{
		channel_free(channel, k_close_by_program);
		result = 0;
	}
	else if (channel->state == k_channel_closed)
		result = WSAEINVAL;
	else
	{
		channel_close(channel, k_close_by_program);
		result = 0;
	}
done:
	KfLowerIrql(irql);
	return result;
}

// Begins to connect the channel behind a made-up address, if that has not begun yet, and returns 0. A closed channel to a server
// of the online service is connected again. Returns WSAEINVAL if there is no channel or any other one is closed. Nothing happens
// to the channel of the logon.
// @retail 0x3d3a13
long c_stack::connect_channel(dword address)
{
	long result;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_channel *channel = channel_find(address);
	if (channel == 0)
		goto invalid;
	if (channel != server)
	{
		if (channel->state == k_channel_closed)
		{
			if (!channel->is_server)
				goto invalid;
			channel->state = k_channel_new;
		}
		if (channel->state == k_channel_new)
			channel_connect(channel);
	}
	result = 0;
	goto done;
invalid:
	result = WSAEINVAL;
done:
	KfLowerIrql(irql);
	return result;
}

// Reports a channel as new, connecting or open, returning k_connect_state_none for a missing or closed channel.
// @retail 0x3d20b3
long c_stack::get_channel_state(dword address)
{
	long result;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_channel *channel = channel_find(address);
	if (channel != 0)
	{
		if (channel->state == k_channel_new)
		{
			result = k_connect_state_new;
			goto done;
		}
		if (is_connecting(channel))
		{
			result = k_connect_state_connecting;
			goto done;
		}
		if (channel->state >= k_channel_open)
		{
			result = k_connect_state_open;
			goto done;
		}
	}
	result = k_connect_state_none;
done:
	KfLowerIrql(irql);
	return result;
}

// Gives the address of this console as others need it. Returns k_own_..., or 0 while the address is still looked for.
// @retail 0x3d17c7
dword c_stack::get_own_address(s_console_address *console)
{
	s_irql irql;
	irql.raise();
	memset(console, 0, sizeof(*console));
	console->address = address.value;
	console->mac = mac;
	dword result = 0;
	if (link_state & k_link_settled)
	{
		if (search_state == k_search_fixed_ready)
			result = k_own_fixed;
		else if (search_state == k_search_lease_ready || search_state == k_search_renew || search_state == k_search_rebind)
			result = k_own_dhcp;
		else
			result = search_state == k_search_ppp_ready ? k_own_ppp | k_own_router : k_own_other;
		if (routers[0].value != 0)
			result |= k_own_router;
		if (name_servers[0].value != 0)
			result |= k_own_name_servers;
		if (logon_state >= k_logon_done && server != 0)
		{
			console->online_address = server->outside.address;
			console->online_port = *online_port(server);
			memcpy(console->online_id, server->outside.online_id, sizeof(console->online_id));
			result |= k_own_online;
		}
		if (link_state & k_link_failed)
			result |= k_own_failed;
	}
	irql.lower();
	return result;
}

// Copies the id of the machine from a console's address, where it is a part of the online id, and returns 0. Returns WSAEINVAL
// and an id of zeros unless both the local and the online address are those of a host and the online port is not 0.
// @retail 0x3d18d5
long c_stack::get_machine_id(const s_console_address *console, s_block8 *out)
{
	if (s_ip_address(console->address).is_host() && s_ip_address(console->online_address).is_host() && console->online_port != 0)
	{
		*out = *(const s_block8 *)&console->online_id[k_machine_id_offset];
		return 0;
	}
	out->low = 0;
	out->high = 0;
	return WSAEINVAL;
}

// Takes a free channel and gives it a new address. If there is none, it takes a closed one to another console: the one with the
// oldest receive_time, which is when its last packet came or, if none came, when its times were last started. Returns 0 if there
// is none of these either.
// @retail 0x3d40d3
s_channel *c_stack::channel_allocate()
{
	s_channel *channel = channels;
	dword count = parameters.max_channels;
	while (count > 0 && channel->state != k_channel_free)
	{
		channel++;
		count--;
	}
	if (count == 0)
	{
		s_channel *oldest = 0;
		channel = channels;
		for (count = parameters.max_channels; count > 0; count--, channel++)
			if (channel->state == k_channel_closed && (channel->flags & (k_channel_local | k_channel_online))
				&& (oldest == 0 || channel->receive_time < oldest->receive_time))
				oldest = channel;
		channel = oldest;
		if (channel == 0)
			return 0;
		channel_free(channel, k_close_by_stack);
	}
	initialize_timer(&channel->timer, &c_stack::channel_timed_out);
	channel_number++;
	if (channel_number == 0)
		channel_number = 1;
	byte place = (byte)(channel - channels);
	word number = channel_number;
	channel->state = k_channel_new;
	channel->address = _byteswap_ulong((number << 8) | place);    // 0.n.n.i
	channel_reset_times(channel);
	return channel;
}

// Makes a channel to another console, on the local network or through the online service; the id of the key says which. Returns 0
// if there is no place for it in the table (channel_allocate).
// @retail 0x3d4191
s_channel *c_stack::channel_new_console(const s_console_address *console, s_security_key *key)
{
	s_channel *channel = channel_allocate();
	if (channel != 0)
	{
		channel->flags = k_channel_local;
		channel->console = *console;
		channel->key = key;
		channel->receive_key_size = k_des_key_size;
		channel->send_key_size = k_des_key_size;
		channel->remote_address.value = k_address_no_ip;
		channel->remote_port = k_channel_port;
		if (KEY_KIND(&key->id) == k_key_online)
		{
			channel->remote_address.value = 0;
			channel->remote_port = 0;
			channel->flags = k_channel_online;
		}
	}
	return channel;
}

// Makes a channel to a server of the online service. Returns 0 if there is no place for it in the table.
// @retail 0x3d41fe
s_channel *c_stack::channel_new_server(dword address, dword service_id)
{
	s_channel *channel = channel_allocate();
	if (channel != 0)
	{
		channel->flags = k_channel_server;
		channel->service_id = service_id;
		channel->receive_key_size = k_triple_des_key_size;
		channel->send_key_size = k_triple_des_key_size;
		channel->remote_address.value = address;
		channel->remote_port = k_channel_port;
	}
	return channel;
}

// Makes a channel to a server whose key the program knows. Returns 0 if there is no place for it in the table.
// @retail 0x3d423e
s_channel *c_stack::channel_new_direct(const s_server_address *server, dword service_id, const s_security_key *key)
{
	s_channel *channel = channel_allocate();
	if (channel != 0)
	{
		channel->flags = k_channel_direct;
		channel->service_id = service_id;
		channel->receive_key_size = k_triple_des_key_size;
		channel->send_key_size = k_triple_des_key_size;
		channel->remote_address.value = server->address;
		channel->remote_port = server->port;
		channel->direct_key = key;
	}
	return channel;
}

// Closes a channel and clears its record, so that its place in the table is free again. Does nothing if it is free already.
// `reason`: k_close_...
// @retail 0x3d2b81
void c_stack::channel_free(s_channel *channel, dword reason)
{
	if (channel->state != k_channel_free)
	{
		channel_close(channel, reason);
		memset(channel, 0, sizeof(*channel));
	}
}

// Finds the channel with a made-up address. Returns 0 if there is none.
// @retail 0x3d14be
s_channel *c_stack::channel_find(dword address)
{
	s_channel *result = 0;
	if (channels != 0 && s_ip_address(address).is_made_up())
	{
		dword index = address >> 24;    // the last number is the place in the table
		if (index < parameters.max_channels)
		{
			result = &channels[index];
			if (result->address != address)
				result = 0;
		}
	}
	return result;
}

// Finds the channel to a console with a certain key, also one that is closed. Returns 0 if there is none. As in the original a channel to a
// server whose key the program knows is not sorted out, see console_for_address.
// @retail 0x3d137b
s_channel *c_stack::channel_find_console(const s_console_address *console, const void *key_id)
{
	s_channel *channel = channels;
	for (dword count = parameters.max_channels; count > 0; count--)
	{
		if (channel->state != k_channel_free && !channel->is_server && memcmp(&channel->console.mac, &console->mac, sizeof(s_mac)) == 0
			&& memcmp(&channel->key->id, key_id, sizeof(s_block8)) == 0)
			return channel;
		channel++;
	}
	return 0;
}

// Finds the channel to a server, for this service or for another one with the same ticket. Returns 0 if there is none.
// @retail 0x3d13d1
s_channel *c_stack::channel_find_server(s_ip_address address, dword service_id, const s_service_session *session)
{
	return find_server(this, k_channel_server, address.value, service_id, session);
}

// Finds the channel to a server whose key the program knows, for this service or for another one with the same ticket. The port
// is not compared. Returns 0 if there is none.
// @retail 0x3d1446
s_channel *c_stack::channel_find_direct(const s_server_address *server, dword service_id, const s_service_session *session)
{
	return find_server(this, k_channel_direct, server->address, service_id, session);
}

// Starts the times of a channel over: last packet in and out, and after which time it counts as lost.
// @retail 0x3d14fb
void c_stack::channel_reset_times(s_channel *channel)
{
	channel->receive_time = time;
	channel->send_time = time;
	channel->keep_alive_time = time;
	channel->keep_alive_delay = SECONDS(parameters.keep_alive_seconds);
	channel->lost_delay = SECONDS(parameters.lost_time * k_lost_time_unit);
}

// Begins to connect a new channel: starts its times and its timer, and sends the message that asks for it. For a channel that is
// being connected already it only sends the message again.
// @retail 0x3d398b
void c_stack::channel_connect(s_channel *channel)
{
	if (channel->state == k_channel_new)
	{
		channel->state = k_channel_connecting;
		channel->tries = tries_of(this, channel);
		channel_reset_times(channel);
		random_bytes(&channel->nonce, sizeof(channel->nonce));
		start_channel_timer(this, channel);
	}
	if (channel->is_server)
		channel_ask_server(channel);
	else if (channel->flags & k_channel_direct)
		channel_ask_direct(channel);
	else
		channel_ask_console(channel, 0);
}

// Repeats the message that fits the state when no answer came in time, or closes the channel after the last try. A renewal never
// comes to its last try, because channel_renew sets the number of tries anew each time: it is repeated until the answer comes or
// the channel closes for another reason.
// @retail 0x3d3a8c
void c_stack::channel_timed_out(s_timer *timer)
{
	s_channel *channel = AROUND(s_channel, timer, timer);
	if (channel->tries == 0)
	{
		channel_close(channel, k_close_by_stack);
		return;
	}
	channel->tries--;
	start_channel_timer(this, channel);
	if (channel->state == k_channel_renewing)
		channel_renew(channel);
	else if (channel->state == k_channel_challenged)
		channel_send_message(channel, k_message_challenge_answer, challenge->digest, k_challenge_answer_size, 0, 0);
	else
		channel_connect(channel);
}

// Opens a channel once the keys are agreed: sends the packets that have waited; if there are none and `tell` is set, an empty
// message, which shows the other side that we have the keys, too.
// @retail 0x3d42b5
void c_stack::channel_opened(s_channel *channel, long tell)
{
	channel->state = k_channel_open;
	if (channel->is_server)
	{
		check_users_changed();
		if (channel->probe_count > 0)
			probe_channel_changed(channel);
	}
	if (channel->waiting.head != 0)
		channel_send_kept(channel);
	else if (tell)
		channel_send_message(channel, k_message_alive, 0, 0, 0, 0);
}

// Keeps a packet until the channel is open, and begins to connect the channel if that has not begun yet.
// @retail 0x3d3a6b
void c_stack::channel_keep_packet(s_channel *channel, s_packet *packet)
{
	if (channel->state == k_channel_new)
		channel_connect(channel);
	channel->waiting.add_last(packet);
}

// Sends the packets that have waited for the channel.
// @retail 0x3d428d
void c_stack::channel_send_kept(s_channel *channel)
{
	while (channel->waiting.head != 0)
	{
		s_packet *packet = channel->waiting.remove_first();
		send_packet(packet, 0);
	}
}

// Closes a channel: breaks its streams and drops the packets that wait for it. An open one first tells the other side, unless
// that is done or came from there. The nonces and the numbers of the packets are cleared; the keys stay in the record until
// channel_free clears it and gives the place in the table back. If it is the channel of the logon, the logon has failed. Does
// nothing if the channel is free or closed.
// @retail 0x3d2a9b
void c_stack::channel_close(s_channel *channel, dword reason)
{
	if (channel->state == k_channel_free || channel->state == k_channel_closed)
		return;
	tell_close(this, channel, reason);
	sockets_drop_address(channel->address);
	long renewing = channel->state == k_channel_renewing;
	channel->state = k_channel_closed;
	channel->flags &= k_channel_local | k_channel_online | k_channel_server | k_channel_held;
	channel->tries = 0;
	channel->sent_count = 0;
	channel->received_number = 0;
	channel->received_bits = 0;
	memset(&channel->nonce, 0, sizeof(channel->nonce));
	memset(&channel->answer_nonce, 0, sizeof(channel->answer_nonce));
	timer_set(&channel->timer, k_never);
	channel->waiting.release_all(this);
	if (renewing)
		check_users_changed();
	if (channel->is_online)
	{
		channel->remote_address.value = 0;
		channel->remote_port = 0;
	}
	if (channel->is_server)
	{
		channel->server.count = 0;
		if (channel->probe_count > 0)
			probe_channel_changed(channel);
	}
	if (server == channel)
	{
		logon_state = k_logon_failed;
		KeSetEvent((KEVENT *)logon_event, 1, 0);
	}
}

// Tells the other sides that their channels end. With `online_only` this is done only for the channels of the online service (to
// consoles and to servers), and these are then closed and freed. Else it is done for all, and none is freed, because the whole
// stack stops. k_channel_closing is set in each open one, so that it is told only once, even if there was no memory for the message.
// @retail 0x3d2ba1
void c_stack::channels_close(long online_only)
{
	s_channel *channel = channels;
	for (dword count = parameters.max_channels; count > 0; count--)
	{
		if (channel->state != k_channel_free && (!online_only || (channel->flags & (k_channel_online | k_channel_server))))
		{
			tell_close(this, channel, k_close_by_stack);
			if (online_only)
				channel_free(channel, k_close_by_stack);
		}
		channel++;
	}
}

// Looks after the open channels: closes those from which nothing has come for too long (`lost_delay`), and sends a keep-alive
// message through those that have sent nothing for some time (`keep_alive_delay`). The channel of the logon sends one after that
// time in any case if there is news for the server: notices to confirm, or changes of the users. Each tick looks only at some of
// the channels, so that all have their turn within `scan_seconds`.
// @retail 0x3d2c05
void c_stack::channels_scan()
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
		if (channel->state != k_channel_free && channel->state >= k_channel_open)
		{
			if (channel->receive_time <= now - channel->lost_delay)
				channel_close(channel, k_close_by_stack);
			else
			{
				dword limit = now - channel->keep_alive_delay;
				if (channel->keep_alive_time <= limit)
				{
					if (channel->is_server)
					{
						if (channel->send_time <= limit || (channel == server && (notices_number != 0 || any_change != 0)))
							channel_send_presence(channel);
					}
					else if (channel->send_time <= limit)
					{
						channel_send_message(channel, k_message_alive, 0, 0, 0, 0);
						channel->keep_alive_time = now;
					}
				}
			}
		}
		channel++;
	}
	next_scanned = channel;
}
