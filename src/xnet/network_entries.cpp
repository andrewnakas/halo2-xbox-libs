// The public entries of the network, and those for the online library. Begin with the first group, the calls of the program; the
// second one, `call_...`, only checks that there is a stack; the third one, from network_set_client on, belongs to the online
// library. Those that the game calls have their public names, XNet..., the others names of ours, network_... Nearly all of them
// only hand their parameters on: the function that each one calls does the work, and is explained in full in the file of its
// subject. More is done here by probe_online_service and network_poll_logon. The sockets have their entries in socket_calls.cpp.
// @flags /O1 /Oi /Ob1
#include "xnet.h"

enum { k_online_probe_answers = 24 };

// ---- entries for the program. If nothing else is said, each of them returns 0 or an error code of Windows Sockets. Without a stack that is
// WSANOTINITIALISED; most leave that test to a method `call_...`, further down. A made-up address is that of a channel, see xnet.h

// Gives the network new settings and starts to look for an address. With 0 for `settings` it only stops answering echo requests.
// @retail 0x3cd0aa
long __stdcall network_configure(const s_settings *settings, dword start_flags)
{
	return g_network_stack->call_configure(settings, start_flags);
}

// Gets what is known about the connection: address, routers, name servers, errors.
// @retail 0x3cd0b5
long __stdcall network_get_state(s_network_state *state)
{
	return g_network_stack->call_get_state(state);
}

// Fills a buffer with random bytes, see random_bytes.
// @retail 0x3cd0c0
long __stdcall XNetRandom(void *data, dword size)
{
	return g_network_stack->call_random_bytes(data, size);
}

// Makes a new random key with its id, for consoles on the same network.
// @retail 0x3cd0cb
long __stdcall XNetCreateKey(s_block8 *id, void *key)
{
	return g_network_stack->call_make_key(id, key);
}

// Adds a key. Two consoles that have the same key can open a channel.
// @retail 0x3cd0d6
long __stdcall XNetRegisterKey(const s_block8 *id, const void *key)
{
	return g_network_stack->call_add_key(id, key);
}

// Removes a key and closes the channels to consoles that use it, see remove_key for those to servers.
// @retail 0x3cd0e1
long __stdcall XNetUnregisterKey(const s_block8 *id)
{
	return g_network_stack->call_remove_key(id);
}

// Gives the made-up address for another console, with a key that both have.
// @retail 0x3cd0ec
long __stdcall XNetXnAddrToInAddr(const s_console_address *console, const s_block8 *key_id, dword *out)
{
	c_stack *stack = g_network_stack;
	if (stack == 0)
		return WSANOTINITIALISED;
	return stack->address_for_console(console, key_id, out);
}

// Gives the made-up address for a server whose key and port the program knows.
// @retail 0x3cd103
long __stdcall XNetTsAddrToInAddr(const s_console_address *server, dword service_id, const s_block8 *key_id, dword *out)
{
	c_stack *stack = g_network_stack;
	if (stack == 0)
		return WSANOTINITIALISED;
	return stack->address_for_direct_server(server, service_id, key_id, out);
}

// Takes the id of the machine out of a console's address; an error if the address has no online part.
// @retail 0x3cd11a
long __stdcall network_get_machine_id(const s_console_address *console, void *out)
{
	return g_network_stack->call_get_machine_id(console, (s_block8 *)out);
}

// Starts to ask the name servers for the addresses of a name. The result in `out` fills itself; `event`, which may be 0, is set
// at the end.
// @retail 0x3cd125
long __stdcall network_start_lookup(const char *name, HANDLE event, s_lookup_result **out)
{
	c_stack *stack = g_network_stack;
	if (stack == 0)
		return WSANOTINITIALISED;
	return stack->start_lookup(name, event, out);
}

// Frees the result of network_start_lookup, also while it still waits.
// @retail 0x3cd13c
long __stdcall network_free_lookup(const s_lookup_result *result)
{
	return g_network_stack->call_free_lookup(result);
}

// Lets this console answer the probes for a key, changes how it does so and with what data, or stops that: `flags` (k_listen_...)
// say which.
// @retail 0x3cd147
long __stdcall XNetQosListen(const s_block8 *key_id, const void *data, dword data_size, dword bits_per_second, dword flags)
{
	return g_network_stack->call_listen(key_id, data, data_size, bits_per_second, flags);
}

// Starts to measure the way to several consoles and servers: the time there and back, and the rate in both directions. `answers`
// is how many answered pairs of probes are wanted from each, k_most_answers at the most, 0 if only the data of the listeners is
// wanted; one that does not answer enough is finished with fewer. `bits_per_second` is the rate for sending, 0 for the usual one.
// The results in `out` fill themselves.
// @retail 0x3cd156
long __stdcall XNetQosLookup(dword console_count, const s_console_address **consoles, const s_block8 **key_ids, const void **keys,
	dword service_count, const s_ip_address *addresses, const dword *services, dword answers, dword bits_per_second, dword flags,
	HANDLE event, s_probe_results **out)
{
	c_stack *stack = g_network_stack;
	if (stack == 0)
		return WSANOTINITIALISED;
	return stack->start_probe(console_count, consoles, key_ids, keys, service_count, addresses, services, answers, bits_per_second, flags, event, out);
}

// Frees the results of XNetQosLookup, also while they are still being measured.
// @retail 0x3cd172
long __stdcall XNetQosRelease(const s_probe_results *results)
{
	return g_network_stack->call_free_probe(results);
}

// Gives the address of this console as others need it. Returns not an error but k_own_... bits: 0 while the address is still
// looked for, k_own_no_address without a stack.
// @retail 0x3cd17d
dword __stdcall XNetGetTitleXnAddr(s_console_address *out)
{
	return g_network_stack->call_get_own_address(out);
}

// Gives the made-up address for a server of the online service.
// @retail 0x3cd316
long __stdcall network_address_for_server(dword address, dword service_id, dword *out)
{
	c_stack *stack = g_network_stack;
	if (stack == 0)
		return WSANOTINITIALISED;
	return stack->address_for_server(*(const s_ip_address *)&address, service_id, out);
}

// Gives the console, and the id of the key, behind a made-up address.
// @retail 0x3cd32d
long __stdcall XNetInAddrToXnAddr(dword address, s_console_address *console, s_block8 *key_id)
{
	c_stack *stack = g_network_stack;
	if (stack == 0)
		return WSANOTINITIALISED;
	return stack->console_for_address(address, console, key_id);
}

// Closes the channel behind a made-up address.
// @retail 0x3cd344
long __stdcall XNetUnregisterInAddr(dword address)
{
	return g_network_stack->call_close_channel(address);
}

// Starts to connect the channel behind a made-up address; without this the first packet does it.
// @retail 0x3cd34f
long __stdcall XNetConnect(dword address)
{
	return g_network_stack->call_connect_channel(address);
}

// Returns not an error but the state of the channel behind a made-up address: k_connect_state_..., and k_connect_state_none
// without a stack.
// @retail 0x3cd35a
long __stdcall XNetGetConnectStatus(dword address)
{
	return g_network_stack->call_get_channel_state(address);
}

// Starts to measure the way to the online service, with some large packets. The first parameter is not used.
// @retail 0x3cd365
long __stdcall XNetQosServiceLookup(long unused, HANDLE event, s_probe_results **out)
{
	return g_network_stack->probe_online_service(unused, event, out);
}

// ---- what the entries call: each of these methods calls the one without `call_` in its name, or fails if there is no stack

// Makes a new random key for the local network, with its id.
// @retail 0x3ccfe0
long c_stack::call_make_key(s_block8 *id, void *key)
{
	if (this == 0)
		return WSANOTINITIALISED;
	return make_key(id, key);
}

// Adds a key to the table.
// @retail 0x3ccff1
long c_stack::call_add_key(const s_block8 *id, const void *key)
{
	if (this == 0)
		return WSANOTINITIALISED;
	return add_key(id, key);
}

// Removes a key, with its listener and its channels to consoles.
// @retail 0x3cd002
long c_stack::call_remove_key(const s_block8 *id)
{
	if (this == 0)
		return WSANOTINITIALISED;
	return remove_key(id);
}

// Fills a buffer with random bytes.
// @retail 0x3cd013
long c_stack::call_random_bytes(void *data, dword size)
{
	if (this == 0)
		return WSANOTINITIALISED;
	random_bytes(data, size);
	return 0;
}

// Takes the id of the machine out of a console's address.
// @retail 0x3cd030
long c_stack::call_get_machine_id(const s_console_address *console, s_block8 *out)
{
	if (this == 0)
		return WSANOTINITIALISED;
	return get_machine_id(console, out);
}

// Gives the address of this console. Returns k_own_no_address without a stack.
// @retail 0x3cd041
dword c_stack::call_get_own_address(s_console_address *out)
{
	if (this == 0)
		return k_own_no_address;
	return get_own_address(out);
}

// Frees a lookup by its result, also while it still waits.
// @retail 0x3cd050
long c_stack::call_free_lookup(const s_lookup_result *result)
{
	if (this == 0)
		return WSANOTINITIALISED;
	return free_lookup(result);
}

// Makes, changes or stops the listener of a key, as `flags` (k_listen_...) say.
// @retail 0x3cd061
long c_stack::call_listen(const s_block8 *key_id, const void *data, dword data_size, dword bits_per_second, dword flags)
{
	if (this == 0)
		return WSANOTINITIALISED;
	return listen(key_id, data, data_size, bits_per_second, flags);
}

// Frees even an unfinished probe set by its results pointer or returns WSAEINVAL if the pointer matches no set.
// @retail 0x3cd077
long c_stack::call_free_probe(const s_probe_results *results)
{
	if (this == 0)
		return WSANOTINITIALISED;
	return free_probe(results);
}

// Applies network settings and restarts address selection, or just disables echo replies if the settings pointer is null.
// @retail 0x3cd088
long c_stack::call_configure(const s_settings *settings, dword start_flags)
{
	if (this == 0)
		return WSANOTINITIALISED;
	return configure(settings, start_flags);
}

// Reports the current address search results and whether the router needs a port forwarding request.
// @retail 0x3cd099
long c_stack::call_get_state(s_network_state *state)
{
	if (this == 0)
		return WSANOTINITIALISED;
	return get_state(state);
}

// Closes the channel behind a made-up address.
// @retail 0x3cd275
long c_stack::call_close_channel(dword address)
{
	if (this == 0)
		return WSANOTINITIALISED;
	return close_channel(address);
}

// Begins to connect the channel behind a made-up address.
// @retail 0x3cd286
long c_stack::call_connect_channel(dword address)
{
	if (this == 0)
		return WSANOTINITIALISED;
	return connect_channel(address);
}

// Returns the state of the channel behind a made-up address, k_connect_state_none without a stack.
// @retail 0x3cd297
long c_stack::call_get_channel_state(dword address)
{
	if (this == 0)
		return k_connect_state_none;
	return get_channel_state(address);
}

// Starts the probes for k_service_presence. It asks for 24 pairs of answers. Both packets of every other probe pair gain 1 KB.
// Returns WSAEACCES if the online library does not have the address of the service.
// @retail 0x3cd2a6
long c_stack::probe_online_service(long, HANDLE event, s_probe_results **out)
{
	if (this == 0)
		return WSANOTINITIALISED;
	long error = WSAEACCES;
	dword service = k_service_presence;
	dword address = client != 0 ? client->network_get_service_address(k_service_presence) : 0;
	dword addresses[1];
	addresses[0] = address;
	if (address != 0)
		error = start_probe(0, 0, 0, 0,                                     // no consoles, so no ids and keys either
			1, (const s_ip_address *)addresses, &service,                   // one server
			k_online_probe_answers, 0, k_probe_large_packets, event, out);  // 0: the usual rate
	return error;
}

// ---- entries for the online library: methods of its object, which call the stack of the same name

// Tells the stack that `client` is the online library, or with 0 that it goes away.
// @retail 0x3cf913
void c_client::network_set_client(c_client *client)
{
	g_network_stack->set_client(client);
}

// Takes over which users are signed in now, and renews or connects again the channels to the servers that are in use. True if that has begun;
// the event of the logon is set when it is done. False if `ids` is 0 or the logon is not done.
// @retail 0x3cf91e
long c_client::network_change_users(const qword *ids)
{
	return g_network_stack->change_users(ids);
}

// Returns the first dword after the header of the notice at place 0; its bits tell which lists of the online service have
// changed for the user. Returns 0 if `user` is not below k_user_count.
// @retail 0x3cf929
dword c_client::network_get_first_notice(dword user)
{
	return g_network_stack->get_first_notice(user);
}

// Copies the newest notices of a user into a list of `count` dwords; each header in it says which notice is wanted. False only if
// `user` is not below k_user_count: how far the list was filled is not told.
// @retail 0x3cf934
long c_client::network_read_notices(dword user, dword *notices, dword count)
{
	return g_network_stack->read_notices(user, notices, count);
}

// Takes over the notices of a user, `count` dwords, that are newer than the known ones, and sets the events that wait for them.
// False only if `user` is not below k_user_count, not if there was nothing new.
// @retail 0x3cf93f
long c_client::network_store_notices(dword user, const dword *notices, dword count)
{
	return g_network_stack->store_notices(user, notices, count);
}

// Lets an event be set when a user gets a new notice. Returns its number, 1 to 3, or 0 if `user` is not below k_user_count or has
// three events already. A handle that is no event gets a number, too.
// @retail 0x3cf94a
long c_client::network_add_notice_event(dword user, HANDLE event)
{
	return g_network_stack->add_notice_event(user, event);
}

// Forgets the event with this number of network_add_notice_event. True if there was one.
// @retail 0x3cf955
long c_client::network_remove_notice_event(dword user, dword number)
{
	return g_network_stack->remove_notice_event(user, number);
}

// Sets what the online service tells others about the user with this number (0 to 3): state, session and some data. What has changed
// goes to the server with the next keep-alive message, or, if `now` is set and the logon at a server is done, at once. False if the
// number or the size of the data is too large.
// @retail 0x3cf960
long c_client::network_set_presence(dword user, dword state, const qword *session_id, dword size, const void *data, long now)
{
	return g_network_stack->set_presence(user, state, (const s_block8 *)session_id, size, data, now);
}

// Limits how many bits a second go out through the online channels (0 = no limit). A packet that would be through at this rate only
// in `seconds` or later is dropped, see set_send_rate.
// @retail 0x3cf96f
void c_client::network_set_send_rate(dword rate, dword seconds)
{
	g_network_stack->set_send_rate(rate, seconds);
}

// Reads the clock again; the messages that open a channel to a console carry its time.
// @retail 0x3cf97a
void c_client::network_read_system_time()
{
	g_network_stack->read_system_time();
}

// Ends the logon and closes all channels of the online service.
// @retail 0x3cf985
void c_client::network_log_off()
{
	g_network_stack->log_off();
}

// Lets an event be set after a time in milliseconds, or up to two ticks later, see set_event_timer; INFINITE stops the timer.
// @retail 0x3cf990
void c_client::network_set_timer(s_event_timer *timer, HANDLE event, dword milliseconds)
{
	g_network_stack->set_event_timer(timer, event, milliseconds);
}

// Keeps the stack from running while the online library changes what it uses, or lets it go on if `hold` is 0.
// @retail 0x3cf99b
void c_client::network_hold(long hold)
{
	g_network_stack->hold(hold);
}

// Returns the most data that one packet of a channel can carry, in bytes.
// @retail 0x3cf9a6
dword c_client::network_most_channel_data()
{
	return k_channel_data_limit;
}

// Begins the logon at the server with this made-up address; `event` is set at each step, then network_poll_logon has to be
// called.
// @retail 0x3cfbc6
void c_client::network_log_on(dword address, const qword *user_ids, HANDLE event)
{
	g_network_stack->log_on(address, (const s_block8 *)user_ids, event);
}

// Tests what the router does with the port of this console, with the help of a second server at the made-up address `address`.
// Returns k_router_..., and has to be called again as long as that is k_router_unknown. With `close` the channel to the second server
// is closed at the end, but not always one that was open before, see test_router.
// @retail 0x3cfbd1
dword c_client::network_test_router(dword address, dword close)
{
	return g_network_stack->test_router(address, close);
}

// Does the next step of the logon, if one is due, and returns its state (k_logon_...). If there is a new lease or PPP session, it
// tries to save that on the disk; the result does not tell whether this has worked. `own_id` and `reason` as in poll_logon.
// @retail 0x3cfd65
dword c_client::network_poll_logon(byte *own_id, dword *reason)
{
	dword changed = 0;
	dword result = g_network_stack->poll_logon(own_id, &changed, reason);
	if (changed)
		save_connection(1, 0);    // in any case, with the PPP session
	return result;
}
