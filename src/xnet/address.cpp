// The search for the console's own address: the states on the way to it (k_search_...), and what is noted in the settings and
// reported to the program. Begin with configure, whose steps are the take_... functions in front of it, then address_set_state,
// which does the work of each state, and address_timed_out, which goes on when no answer comes.
// @flags /O1 /Oi /Ob1
#include "xnet.h"

extern "C"
{
	int __cdecl _wcsnicmp(const wchar_t *, const wchar_t *, size_t);
	int __stdcall MultiByteToWideChar(unsigned int code_page, dword flags, const char *text, int size, wchar_t *result, int result_size);
}

enum { k_link_local_first = 169, k_link_local_second = 254 };    // 169.254.x.x: a machine may choose one of these for itself (RFC 3927)

// Returns true if we have a lease and know the hardware address that it came from, which stands for the router.
__forceinline bool knows_router(const c_stack *stack)
{
	return stack->search_state >= k_search_lease_ready && stack->search_state <= k_search_rebind && !is_empty(&stack->lease_mac);
}

// Sets up the search for an address; it does not begin yet. Returns 0.
// @retail 0x3dc606
long c_stack::address_start()
{
	initialize_timer(&state_timer, &c_stack::address_timed_out);
	transaction = random_dword();
	return 0;
}

// Takes over the settings that hold for every way to an address: our own hardware address and fixed name servers.
__forceinline void take_common_settings(c_stack *stack, const s_settings *settings)
{
	if (settings->ways & k_ways_own_mac)
	{
		if (!is_empty(&settings->mac) && !(settings->mac.bytes[0] & k_mac_group))
		{
			stack->link_state |= k_link_own_mac;
			stack->chip_set_mac(&settings->mac);
		}
		else
			stack->link_state |= k_link_failed | k_link_bad_mac;
	}
	if (settings->ways & k_ways_fixed_name_servers)
	{
		stack->link_state |= k_link_fixed_name_servers;
		stack->state_flags |= k_search_own_name_servers;
		s_ip_address *out = stack->new_name_servers;
		for (long i = 0; i < k_fixed_name_servers; i++)
		{
			s_ip_address server(settings->name_servers[i]);
			if (server.value != 0)
			{
				if (!server.is_host())
					stack->link_state |= k_link_failed | k_link_bad_name_server;
				else
					*out++ = server;
			}
		}
	}
}

// Takes over the names and the password for PPP. A search that only collects PPP servers does not need them.
__forceinline void take_ppp_names(c_stack *stack, const s_settings *settings)
{
	if (!(stack->state_flags & k_search_collects_servers))
	{
		if (!stack->copy_text(stack->ppp_user, sizeof(stack->ppp_user), settings->ppp_user, sizeof(settings->ppp_user)))
			stack->link_state |= k_link_failed | k_ppp_long_user;
		if (!stack->copy_text(stack->ppp_password, sizeof(stack->ppp_password), settings->ppp_password, sizeof(settings->ppp_password)))
			stack->link_state |= k_link_failed | k_ppp_long_password;
		if (!stack->copy_text(stack->ppp_server_name, sizeof(stack->ppp_server_name), settings->ppp_server_name, sizeof(settings->ppp_server_name)))
			stack->link_state |= k_link_failed | k_ppp_long_server_name;
		if (!stack->copy_text(stack->ppp_service, sizeof(stack->ppp_service), settings->ppp_service, sizeof(settings->ppp_service)))
			stack->link_state |= k_link_failed | k_ppp_long_service;
	}
}

// Takes over the fixed address, its mask and the router. A wrong part is replaced: the address and the router by 0, the mask by the
// usual one for the address.
__forceinline void take_fixed_address(c_stack *stack, const s_settings *settings)
{
	stack->new_address.value = settings->address;
	stack->new_mask.value = settings->mask;
	stack->new_routers[0].value = settings->router;
	if (!stack->new_address.is_host())
	{
		stack->new_address.value = 0;
		stack->link_state |= k_link_failed | k_fixed_bad_address;
	}
	if (stack->new_mask.value == 0 || !is_mask(stack->new_mask.value))
	{
		stack->new_mask = stack->new_address.class_mask();
		stack->link_state |= k_link_failed | k_fixed_bad_mask;
	}
	if (!stack->new_routers[0].is_host() || (stack->new_address.value != 0
		&& (stack->new_address.value & stack->new_mask.value) != (stack->new_routers[0].value & stack->new_mask.value)))
	{
		stack->new_routers[0].value = 0;
		stack->link_state |= k_link_failed | k_fixed_bad_router;
	}
}

// Returns true if everything in the saved lease is possible: its date, its time and its addresses.
__forceinline bool is_possible_lease(const c_stack *stack, const s_settings *settings)
{
	if (settings->lease_date < g_oldest_time)
		return false;
	if (settings->lease_time < (dword)stack->parameters.min_saved_hours * k_hour
		|| settings->lease_time > (dword)stack->parameters.max_saved_days * k_day)
		return false;
	if (!((s_ip_address *)&settings->lease_address)->is_host())
		return false;
	if (!is_mask(settings->lease_mask))
		return false;
	if (!((s_ip_address *)&settings->lease_server)->is_host())
		return false;
	s_ip_address *part = (s_ip_address *)settings->lease_routers;
	s_ip_address *end = part + k_most_routers;
	for (dword i = 0; i < 2; i++)    // the routers, then the name servers
	{
		for (; part < end && part->value != 0; part++)
			if (!part->is_host())
				return false;
		part = (s_ip_address *)settings->lease_name_servers;
		end = part + k_most_name_servers;
	}
	return true;
}

// Takes over the lease of the last time if everything in it is possible and enough of its time is left. If not, link_state tells which
// it was, and only the address is taken over, if it is a possible one. Without a saved lease (lease_date is 0) the address is taken over in the
// same way, and nothing is noted unless it is an impossible one.
__forceinline void take_saved_lease(c_stack *stack, const s_settings *settings)
{
	int64 now;
	stack->new_address.value = settings->lease_address;
	if (stack->new_address.value != 0 && !stack->new_address.is_host())
		stack->new_address.value = 0;
	else if (settings->lease_date == 0)
		return;
	else if (is_possible_lease(stack, settings))
	{
		KeQuerySystemTime((LARGE_INTEGER *)&now);
		if (now >= settings->lease_date && now < settings->lease_date + (int64)((qword)settings->lease_time * k_system_time_second))
		{
			dword left = settings->lease_time - (dword)((now - settings->lease_date) / k_system_time_second);
			if (left >= (dword)stack->parameters.min_saved_hours * k_hour)
			{
				stack->lease_start = stack->time;
				stack->renew_time = LEASE_RENEW_TIME(left);
				stack->rebind_time = LEASE_REBIND_TIME(left);
				stack->lease_time = left;
				stack->new_address.value = settings->lease_address;
				stack->new_mask.value = settings->lease_mask;
				stack->lease_server.value = settings->lease_server;
				memcpy(stack->new_routers, settings->lease_routers, sizeof(stack->new_routers));
				if (!(stack->state_flags & k_search_own_name_servers))
					memcpy(stack->new_name_servers, settings->lease_name_servers, sizeof(stack->new_name_servers));
				stack->state_flags |= k_search_has_lease;
				return;
			}
		}
		stack->link_state |= k_dhcp_lease_is_over;
		return;
	}
	stack->link_state |= k_dhcp_bad_lease;
}

// Takes new settings and starts the search for an address over, by one of four ways: PPP, a fixed address, an address that we
// choose ourselves, or DHCP, for which the lease of the last time may still be good. `start_flags` are k_configure_... Without
// settings it only ends the answers to echo requests. Returns 0, or WSAENOBUFS; what is wrong with the settings is in
// link_state afterward.
// @retail 0x3daaff
long c_stack::configure(const s_settings *settings, dword start_flags)
{
	s_irql irql;
	irql.raise();
	// Without new settings, turn off echo replies and leave the address search alone.
	if (settings == 0)
	{
		state_flags &= ~k_search_answers_echo;
		irql.lower();
		return 0;
	}
	address_reset();
	link_state = 0;
	if (start_flags & k_configure_test)
	{
		state_flags |= k_search_is_test;
		if (start_flags & k_configure_answer_echo)
			state_flags |= k_search_answers_echo;
		// A test that collects offers needs space for them before discovery starts.
		if (start_flags & k_configure_collect_servers)
		{
			ppp_offers = (s_ppp_offers *)heap_allocate_zero(parameters.max_ppp_offers * sizeof(s_ppp_offer) + k_ppp_offers_head_size, k_ppp_offers_tag);
			if (ppp_offers == 0)
			{
				address_set_state(k_search_off, 0);
				irql.lower();
				return WSAENOBUFS;
			}
			state_flags |= k_search_collects_servers;
		}
	}
	if (!(state_flags & k_search_is_test))
	{
		port_router_mac = settings->port_mac;
		forwarded_port = _byteswap_ushort(settings->port);
	}
	// A missing link ends the search here. The caller learns why from the link flags.
	if (!(PhyGetLinkState(0) & XNET_ETHERNET_LINK_ACTIVE))
	{
		link_state |= k_link_failed | k_link_no_cable;
		address_set_state(k_search_off, 0);
		irql.lower();
		return 0;
	}
	take_common_settings(this, settings);
	// the four ways to an address
	if (settings->ways & k_ways_ppp)
	{
		link_state |= k_link_ppp;
		take_ppp_names(this, settings);
		// the session of the last time: if its server makes an offer again it is ended first
		ppp_old_mac = settings->ppp_mac;
		ppp_old_session = settings->ppp_session;
		ppp_receive_time = time;
		address_set_state(link_state & k_link_failed ? k_search_off : k_search_ppp, 0);
		irql.lower();
		return 0;
	}
	else if (settings->ways & k_ways_fixed_address)
	{
		link_state |= k_link_fixed;
		take_fixed_address(this, settings);
		address_set_state(new_address.value != 0 ? k_search_fixed : k_search_off, 0);
		irql.lower();
		return 0;
	}
	else if (parameters.flags & k_parameters_choose_address)    // we choose one ourselves
	{
		address_set_state(k_search_choose, 0);
		irql.lower();
		return 0;
	}
	else                          // DHCP
	{
		if (!copy_text(host_name, sizeof(host_name), settings->host_name, sizeof(settings->host_name)))
			link_state |= k_link_failed | k_dhcp_long_host_name;
		if (!(state_flags & k_search_is_test))
			take_saved_lease(this, settings);
		address_set_state(k_search_dhcp, 0);
	}
	irql.lower();
	return 0;
}

// Ends the connection: ends the PPP session, breaks the streams to real addresses, closes all channels but those on the local
// network, and forgets the neighbors, the routes and the address. link_state stays, so that the program can still read how the
// search has ended; configure clears it before a new one.
// @retail 0x3daa3a
void c_stack::address_reset()
{
	ppp_end_session(0, 0, 0);
	timer_set(&state_timer, k_never);
	arp_reset(0);
	route_remove_all();
	s_channel *channel = channels;
	if (channel != 0)
	{
		s_channel *end = channel + parameters.max_channels;
		for (; channel < end; channel++)
			if (channel->state != k_channel_free && !channel->is_local)
				channel_close(channel, k_close_by_stack);
	}
	s_ip_address none(0);
	sockets_drop_address(none);
	chip_set_mac(0);
	heap_free(ppp_offers);
	memset(&search_state, 0, (byte *)&state_timer - (byte *)&search_state);    // all fields from search_state up to the timer
	address.value = 0;
	mask = 0;
	search_state = k_search_off;
	memset(routers, 0, sizeof(routers));
	memset(name_servers, 0, sizeof(name_servers));
	port = k_channel_port;
}

// Stops the timer of the search and frees the list of PPP servers.
// @retail 0x3d9513
void c_stack::address_stop()
{
	timer_set(&state_timer, k_never);
	heap_free(ppp_offers);
	ppp_offers = 0;
}

// Enters a state of the search, or the same one once more if `again` is set: does what the state needs and sets or stops its
// timer. The search for a DHCP or PPP server and the choice of an address have a limited number of attempts; repeats do not count
// as such. After the last attempt the search ends with an error, or, if it was for a DHCP server and the parameters allow it, we
// choose an address ourselves. What follows when the repeats within one attempt bring no answer is decided in address_timed_out: in the
// search for a DHCP server a saved lease may then do.
// A change of state adds one to `transaction`; a caller that has to keep the old number subtracts one first.
// @retail 0x3da4de
void c_stack::address_set_state(byte state, long again)
{
	transaction += state != search_state;
	search_state = state;
	if (again == 0)
		state_repeats = 0;
	else if (state_repeats < 0xff)
		state_repeats++;
	arp_check(0, 0, 0);    // ends the last question

	// what the state does
	switch (search_state)
	{
	case k_search_lease_ready:
		if (!(link_state & k_dhcp_uses_saved))
		{
			state_flags |= k_search_has_news;    // poll_logon tells that, and the lease is saved
			if (logon_event != 0)
				KeSetEvent((KEVENT *)logon_event, 1, 0);
		}
		address_settled();
		break;
	case k_search_off:
	case k_search_fixed_ready:
	case k_search_ppp_ready:
	case k_search_choose_ready:
		address_settled();
		break;
	// Check for another owner before using an address. A local choice also needs an announcement.
	case k_search_fixed_check:
	case k_search_saved_check:
	case k_search_lease_check:
		arp_check(new_address, new_address, 0);
		break;
	case k_search_choose_announce:
		arp_check(new_address, new_address, 1);
		break;
	case k_search_choose_probe:
		if (state_repeats == 0)
		{
			if (search_attempts++ >= parameters.guess_attempts)
			{
				link_state |= k_link_failed;
				address_set_state(k_search_off, 0);
				return;
			}
			// 169.254.x.x, where each x is 1 to 254. The first try comes from the hardware address, so it is always the same; the others
			// are random
			((byte *)&new_address)[0] = k_link_local_first;
			((byte *)&new_address)[1] = k_link_local_second;
			if (search_attempts == 1)
			{
				((byte *)&new_address)[2] = (byte)((mac.bytes[0] ^ mac.bytes[2] ^ mac.bytes[4]) % 254 + 1);
				((byte *)&new_address)[3] = (byte)((mac.bytes[1] ^ mac.bytes[3] ^ mac.bytes[5]) % 254 + 1);
			}
			else
			{
				((byte *)&new_address)[2] = (byte)(random_dword() % 254 + 1);
				((byte *)&new_address)[3] = (byte)(random_dword() % 254 + 1);
			}
		}
		arp_check(0, new_address, 1);
		break;
	case k_search_fixed_router:
		arp_check(new_address, new_routers[0], 0);
		break;
	// Count a new DHCP search once, however many times its first question is repeated.
	case k_search_discover:
		if (state_repeats == 0 && search_attempts++ >= parameters.lease_attempts)
		{
			if (parameters.flags & k_parameters_choose_without_dhcp)
			{
				address_set_state(k_search_choose, 0);
				return;
			}
			link_state |= k_link_failed | k_link_no_answer;
			address_set_state(k_search_off, 0);
			return;
		}
		dhcp_send();
		break;
	case k_search_inform:
	case k_search_saved:
	case k_search_request:
	case k_search_renew:
	case k_search_rebind:
	case k_search_decline:
		dhcp_send();
		break;
	// Find a PPP server before asking it for a session and negotiating the link.
	case k_search_ppp_server:
		if (state_repeats == 0 && search_attempts++ >= parameters.ppp_attempts)
		{
			address_failed(k_link_failed | k_link_no_answer);
			return;
		}
		pppoe_send_discovery();
		break;
	case k_search_ppp_session:
		pppoe_send_discovery();
		break;
	case k_search_ppp_link:
	case k_search_ppp_address:
		ppp_send_options();
		break;
	case k_search_ppp_password:
		ppp_send_password();
		break;
	}

	// how long it may take
	dword when = k_never;
	switch (search_state)
	{
	case k_search_fixed:
	case k_search_dhcp:
	case k_search_ppp:
	case k_search_choose:
		when = time;
		break;
	case k_search_fixed_check:
	case k_search_fixed_router:
	case k_search_saved_check:
	case k_search_lease_check:
	case k_search_choose_announce:
		when = time + SECONDS(parameters.ask_seconds);
		break;
	case k_search_choose_wait:
		when = time + FIFTHS_OF_SECOND(parameters.check_time);
		break;
	case k_search_choose_probe:
		when = time + FIFTHS_OF_SECOND(parameters.guess_time);
		break;
	case k_search_inform:
	case k_search_saved:
	case k_search_discover:
	case k_search_request:
		when = time + SECONDS(parameters.lease_seconds);
		break;
	case k_search_lease_ready:
		when = lease_start + SECONDS(renew_time);
		break;
	case k_search_renew:
	case k_search_rebind:
		{
			when = time;
			// wait for the longer of half the time left and renew_seconds. At the deadline change states instead of repeating
			dword end = lease_start + SECONDS(search_state == k_search_renew ? rebind_time : lease_time);
			if (when < end)
			{
				dword half = (end - when) / 2;
				dword least = SECONDS(parameters.renew_seconds);
				if (half >= least)
					when += half;
				else
					when += least;
				if (when > end)
					when = end;
			}
		}
		break;
	case k_search_decline:
		when = time + SECONDS(parameters.decline_seconds);
		break;
	case k_search_ppp_server:
	case k_search_ppp_session:
	case k_search_ppp_link:
	case k_search_ppp_password:
	case k_search_ppp_address:
		when = time + SECONDS(parameters.ppp_seconds);
		break;
	}
	if (when < time)              // the sum was too large for a dword, or the time has run out already
		when = time;
	timer_set(&state_timer, when);
}

// Goes on with the search when the time of a state has run out: repeats the state, or goes to the next one after enough tries. The
// states are in four groups: a fixed address, DHCP, PPP, an address that we choose ourselves. `again`, in the middle of the
// second group, is where all of them repeat the state.
// @retail 0x3dbbe6
void c_stack::address_timed_out(s_timer *timer)
{
	switch (search_state)
	{
	// a fixed address: a test (k_configure_test) checks whether the address is free and the router there; then a DHCP server is
	// asked for name servers, unless the settings say that they are fixed too (k_ways_fixed_name_servers)
	case k_search_fixed:
		if (state_flags & k_search_is_test)
			address_set_state(k_search_fixed_check, 0);
		else if (state_flags & k_search_own_name_servers)
			address_set_state(k_search_fixed_ready, 0);
		else
			address_set_state(k_search_inform, 0);
		break;
	case k_search_fixed_check:
		if (state_repeats >= parameters.ask_tries)
		{
			if (new_routers[0].value != 0)
				address_set_state(k_search_fixed_router, 0);
			else if (state_flags & k_search_own_name_servers)
				address_set_state(k_search_fixed_ready, 0);
			else
				address_set_state(k_search_inform, 0);
		}
		else
			goto again;
		break;
	case k_search_fixed_router:
		if (state_repeats >= parameters.ask_tries)
		{
			link_state |= k_link_failed | k_fixed_router_silent;
			address_set_state(state_flags & k_search_own_name_servers ? k_search_fixed_ready : k_search_inform, 0);
		}
		else
			goto again;
		break;
	case k_search_inform:
		if (state_repeats >= parameters.inform_tries)
			address_set_state(k_search_fixed_ready, 0);
		else
			goto again;
		break;

	// DHCP: the saved lease, or a new one, which is renewed in time
	case k_search_dhcp:
		address_set_state(state_flags & k_search_has_lease ? k_search_saved_check : k_search_discover, 0);
		break;
	case k_search_saved:
		if (state_repeats >= parameters.reboot_tries)
			address_set_state(k_search_discover, 0);
		else
			goto again;
		break;
	// With no offer after all tries, use a saved lease, choose a local address if allowed, or give up.
	case k_search_discover:
		if (state_repeats >= parameters.offer_tries)
		{
			if (state_flags & k_search_has_lease)
			{
				link_state |= k_dhcp_uses_saved;
				address_set_state(k_search_lease_ready, 0);
			}
			else if (parameters.flags & k_parameters_choose_without_dhcp)
				address_set_state(k_search_choose, 0);
			else
			{
				link_state |= k_link_failed | k_link_no_answer;
				address_set_state(k_search_off, 0);
			}
		}
		else
			goto again;
		break;
	case k_search_request:
		if (state_repeats >= parameters.request_tries)
			discover_anew(this);
		else
			goto again;
		break;
	case k_search_saved_check:
		if (!(state_flags & k_search_is_test) || state_repeats >= parameters.ask_tries)
			address_set_state(k_search_saved, 0);
		else
			goto again;
		break;
	case k_search_lease_check:
		if (!(state_flags & k_search_is_test) || state_repeats >= parameters.ask_tries)
			address_set_state(k_search_lease_ready, 0);
		else
			goto again;
		break;
	case k_search_lease_ready:
		address_set_state(k_search_renew, 0);
		break;
	// Renewal gives way to rebinding when time runs out. Rebinding lasts only until the lease expires.
	case k_search_renew:
		if (time >= lease_start + SECONDS(rebind_time))
			address_set_state(k_search_rebind, 0);
		else
			goto again;
		break;
	case k_search_rebind:
		if (time >= lease_start + SECONDS(lease_time))
			address_failed(0);
		else
			goto again;
		break;
	case k_search_decline:
		state_flags &= ~k_search_has_lease;
		discover_anew(this);
		break;

	// PPP: a server, a session, then the options of the link, the password and the addresses
	case k_search_ppp:
		ppp_next_state(k_search_ppp_server);
		break;
	case k_search_ppp_server:
		if (state_repeats >= parameters.ppp_find_tries)
		{
			if (!(state_flags & k_search_collects_servers) || ppp_offers->count == 0)
				address_failed(k_link_failed | k_link_no_answer);
			else
				address_set_state(k_search_off, 0);
		}
		else
			goto again;
		break;
	case k_search_ppp_session:
		if (state_repeats >= parameters.ppp_session_tries)
			address_set_state(k_search_ppp_server, 0);
		else
			goto again;
		break;
	case k_search_ppp_link:
	case k_search_ppp_password:
	case k_search_ppp_address:
		if (state_repeats >= parameters.ppp_option_tries)
			address_failed(k_link_failed | k_link_no_answer);
		else
		{
			if (search_state == k_search_ppp_link)
			{
				if (ppp_link == k_ppp_ours_stand)
					ppp_link = k_ppp_asked;
			}
			else if (search_state == k_search_ppp_address)
			{
				if (ppp_ip == k_ppp_ours_stand)
					ppp_ip = k_ppp_asked;
			}
			goto again;
		}
		break;

	// an address that we choose ourselves: asks whether somebody has it, then says that it is ours
	case k_search_choose:
		new_routers[0].value = 0;
		lease_server.value = 0;
		search_attempts = 0;
		new_mask.value = 0xffff;  // 255.255.0.0
		address_set_state(k_search_choose_probe, 0);
		break;
	case k_search_choose_probe:
		if (state_repeats >= parameters.guess_tries)
			address_set_state(k_search_choose_announce, 0);
		else
			goto again;
		break;
	case k_search_choose_announce:
		if (state_repeats >= parameters.guess_tries)
			address_set_state(k_search_choose_ready, 0);
		else
			goto again;
		break;
	case k_search_choose_wait:
		address_set_state(k_search_choose_probe, 0);
		break;
	}
	return;
again:              // A search step with time or tries left repeats in the same state.
	address_set_state(search_state, 1);
}

// Puts the address, mask, routers and name servers to use unless the search ended in k_search_off. With an address it adds
// the routes and tells the address to everybody, except in k_search_ppp_ready. Later calls do nothing while k_link_settled is set.
// A renewal or a refusal in k_search_renew leaves the address in use.
// A refusal during k_search_rebind clears the address in address_reset.
// @retail 0x3d97a0
void c_stack::address_settled()
{
	if (link_state & k_link_settled)
		return;
	link_state |= k_link_settled;
	if (search_state != k_search_off)
	{
		address = new_address;
		mask = new_mask.value;
		memcpy(routers, new_routers, sizeof(routers));
		memcpy(name_servers, new_name_servers, sizeof(name_servers));
	}
	dword own = address.value;
	if (own != 0 && search_state != k_search_ppp_ready)
	{
		dword bits = mask;
		route_add(own & bits, *(s_ip_address *)&mask, address, k_route_direct, 1);
		for (dword i = 0; i < k_most_routers; i++)
		{
			if (routers[i].value == 0)
				break;
			route_add(0, 0, routers[i], k_route_default, (word)(i + 1));
		}
		arp_check(k_address_everybody, k_address_everybody, 0);    // tells it to everybody
	}
}

// Goes on with the search when arp_receive has found the address that arp_check listens for. If it is that of the router, the
// router is there, as it should be. If it is one that we want for ourselves, we cannot have it; an address that we have chosen
// ourselves is also lost if another machine names it as the target of its question or answer. The hardware address, which the
// callers pass, is not used: the state says all.
// @retail 0x3da9b5
void c_stack::address_taken(const s_mac *)
{
	switch (search_state)
	{
	case k_search_fixed_check:
		link_state |= k_link_failed | k_fixed_address_taken;
		address_set_state(k_search_off, 0);
		break;
	case k_search_fixed_router:
		address_set_state(state_flags & k_search_own_name_servers ? k_search_fixed_ready : k_search_inform, 0);
		break;
	case k_search_saved_check:
		state_flags &= ~k_search_has_lease;
		discover_anew(this);
		break;
	case k_search_lease_check:
		transaction--;            // the server has to see the number of the lease
		link_state |= k_dhcp_address_taken;
		address_set_state(k_search_decline, 0);
		break;
	case k_search_choose_probe:
	case k_search_choose_announce:
		new_address.value = 0;
		address_set_state(k_search_choose_wait, 0);
		break;
	}
}

// Ends the search after a failure. A connection by a fixed address, a lease or PPP ends then, too, as does one whose lease no
// server has renewed (k_search_rebind); link_state stays as it is, without `reason`. In all other states `reason` is added to
// link_state, and while we log on to a PPP server it also counts as a refusal of the password. If the server that gave the lease
// refuses to renew it (k_search_renew), only the search ends: the address stays in use.
// @retail 0x3db0a1
void c_stack::address_failed(dword reason)
{
	if (search_state == k_search_fixed_ready || search_state == k_search_lease_ready || search_state == k_search_rebind || search_state == k_search_ppp_ready)
		address_reset();
	else
	{
		link_state |= reason;
		if (search_state == k_search_ppp_password)    // a server may just end the link when it refuses us
			link_state |= k_link_failed | k_ppp_password_refused;
	}
	address_set_state(k_search_off, 0);
}

// Tells the program what the search has found so far, and whether the router should be asked to pass a port on to this console.
// The list of PPP servers stays ours: address_reset and address_stop free it. Returns 0.
// @retail 0x3d96b0
long c_stack::get_state(s_network_state *state)
{
	memset(state, 0, sizeof(*state));
	s_irql irql;
	irql.raise();
	state->link_state = link_state;
	state->address = address.value;
	state->mask = mask;
	memcpy(state->routers, routers, sizeof(state->routers));
	memcpy(state->name_servers, name_servers, sizeof(state->name_servers));
	if (state_flags & k_search_collects_servers)
	{
		state->offer_count = ppp_offers->count;
		state->offers = ppp_offers->offers;
	}
	if (knows_router(this))
	{
		long same = memcmp(&lease_mac, &port_router_mac, sizeof(lease_mac)) == 0;
		if (!same || (forwarded_port != 0 && !(state_flags & k_search_port_is_good)))
		{
			state->port_is_wanted = 1;
			if (same)
				state->port = _byteswap_ushort(forwarded_port);
			else
				state->port = _byteswap_ushort(k_channel_port);
		}
	}
	irql.lower();
	return 0;
}

// Stores the PPP session and the lease in the settings and returns 1. The lease is stored only if the clock is not before g_oldest_time and
// at least min_saved_hours are left, and for no longer than max_saved_days. Otherwise only lease_date becomes 0, which means that there is no
// lease, and its other fields stay as they are.
// With 0 for `settings` it stores nothing and returns 1 if there is something new to store, else 0.
// @retail 0x3d9873
long c_stack::store_connection(s_settings *settings)
{
	s_irql irql;
	irql.raise();
	long result;
	if (settings == 0)
		result = HAS_FLAG(state_flags_low, k_search_has_news);
	else
	{
		state_flags &= ~k_search_has_news;
		settings->ppp_mac = ppp_mac;
		settings->ppp_session = ppp_session;
		settings->lease_date = 0;
		if (search_state == k_search_lease_ready || search_state == k_search_renew || search_state == k_search_rebind)
		{
			int64 now;
			KeQuerySystemTime((LARGE_INTEGER *)&now);
			if (now >= g_oldest_time)
			{
				dword passed = (time - lease_start) / SECONDS(1);
				if (passed <= lease_time)
				{
					dword left = MIN(lease_time - passed, (dword)parameters.max_saved_days * k_day);
					if (left >= (dword)parameters.min_saved_hours * k_hour)
					{
						settings->lease_date = now;
						settings->lease_time = left;
						settings->lease_address = new_address.value;
						settings->lease_mask = new_mask.value;
						settings->lease_server = lease_server.value;
						memcpy(settings->lease_routers, new_routers, sizeof(settings->lease_routers));
						memcpy(settings->lease_name_servers, new_name_servers, sizeof(settings->lease_name_servers));
					}
				}
			}
		}
		result = 1;
	}
	irql.lower();
	return result;
}

// Sets the port that the stack uses for its protected packets to `number`, which the router passes on to this console; 0 stands
// for the usual port. If we have a lease and know the router, port and router go into the settings, too, and the result is 1: the
// caller has to save them. Else it is 0.
// @retail 0x3d99be
long c_stack::set_forwarded_port(s_settings *settings, word number)
{
	s_irql irql;
	irql.raise();
	long result = 0;
	port = number == 0 ? (word)k_channel_port : _byteswap_ushort(number);
	if (knows_router(this))
	{
		settings->port_mac = lease_mac;
		settings->port = number;
		state_flags |= k_search_port_is_good;
		port_router_mac = lease_mac;
		forwarded_port = _byteswap_ushort(number);
		result = 1;
	}
	irql.lower();
	return result;
}

// Copies a text of the settings, which ends with a 0 or after `from_size` bytes. False, and an empty text, if it does not fit.
// @retail 0x3d953a
long c_stack::copy_text(char *to, dword to_size, const char *from, dword from_size)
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

// Compares the first halves of two names in UTF-8 without regard to case. True if these are equally long and equal; an empty name
// equals only an empty one. As in the original this is all that is compared of the names of PPPoE servers and services, because
// the number of letters is halved once too often: "north-1" and "north-2" are the same for it.
// @retail 0x3d9596
long c_stack::same_name_first_half(const char *a, dword a_size, const char *b, dword b_size)
{
	enum { k_longest_text = 64 };
	wchar_t wide_a[k_longest_text];
	wchar_t wide_b[k_longest_text];
	if (a_size == 0 || b_size == 0)
		return a_size == b_size;
	// the library already returns the number of letters, not of bytes: these divisions are the mistake
	dword a_count = MultiByteToWideChar(CP_UTF8, 0, a, a_size, wide_a, k_longest_text);
	a_count /= 2;
	dword b_count = MultiByteToWideChar(CP_UTF8, 0, b, b_size, wide_b, k_longest_text);
	b_count /= 2;
	return a_count == b_count && a_count <= k_longest_text && _wcsnicmp(wide_a, wide_b, a_count) == 0;
}
