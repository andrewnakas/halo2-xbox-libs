// What the online library needs: the logon with the challenge of the server, the users and their notices, timers, the test of the
// router. Begin with log_on, poll_logon and log_off. test_router at the end is not a step of poll_logon: the online library calls
// it as the last step of the logon. It uses the server of the logon, or another one if there is none.
// @flags /O1 /Oi /Ob1
#include "xnet.h"

#define NAKED __declspec(naked)

enum
{
	k_log_off_seconds = 5,        // how long log_off waits for the disc
	k_log_off_wait_milliseconds = 10,     // and after this time it looks again whether the read has ended
	k_event_timer_extra = 25,     // milliseconds that set_event_timer adds; the code does not show why
};

// Releases the disc drive after the read for a challenge, if that was not done yet.
__forceinline void release_disc_drive(s_challenge *const &challenge)
{
	if (challenge->device != 0)
	{
		ObfDereferenceObject(challenge->device);
		challenge->device = 0;
	}
}

void __fastcall run_server_code(void *code, const void *version);

extern OBJECT_STRING g_network_cdrom_device;

// Closes the channel for the test of the router, if that is wanted, and forgets it.
__forceinline void end_router_test(c_stack *stack, long close)
{
	if (stack->router_channel != 0 && close)
		stack->channel_close(stack->router_channel, k_close_by_stack);
	stack->router_channel = 0;
}

// Sets the object of the online library, which the stack asks for tickets. 0 says that it is gone: then the logon ends.
// @retail 0x3d36f5
void c_stack::set_client(c_client *client)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (client == 0)
		log_off();
	this->client = client;
	KfLowerIrql(irql);
}

// Begins the logon: connects the server at `address`, for the users in `ids` (0 to keep those that we have). The event is set at
// each step, and poll_logon has to be called then; without a good event nothing happens. With 0 for the address the logon counts
// as done at once; without a channel to a server at this address it has failed.
// @retail 0x3d3b16
void c_stack::log_on(dword address, const s_block8 *ids, HANDLE event_handle)
{
	s_irql irql;
	irql.raise();
	send_done_milliseconds = KeTickCount;
	void *event = reference_event(event_handle);
	logon_event = event;
	if (event != 0)
	{
		if (address != 0)
		{
			server = channel_find(address);
			if (server != 0 && server->is_server)
			{
				if (ids != 0)
				{
					s_user *user = users;
					for (s_user *end = user + k_user_count; user < end; user++, ids++)
						user->id = *ids;
				}
				logon_state = k_logon_connecting;
				channel_connect(server);
			}
			else
			{
				server = 0;
				logon_state = k_logon_failed;
				KeSetEvent((KEVENT *)event, 1, 0);
			}
		}
		else
		{
			logon_state = k_logon_done;
			KeSetEvent((KEVENT *)event, 1, 0);
		}
	}
	irql.lower();
}

// Ends the logon, and forgets the users and all online channels. If a read from the disc is still running, it waits for that at
// most five seconds.
// @retail 0x3d30ee
void c_stack::log_off()
{
	if (logon_state == k_logon_reading)
	{
		dword end = time + SECONDS(k_log_off_seconds);
		while (challenge->status.Status == STATUS_PENDING && time <= end)
		{
			LARGE_INTEGER delay;
			delay.QuadPart = MILLISECONDS_FROM_NOW(k_log_off_wait_milliseconds);
			KeWaitForSingleObject(logon_event, UserRequest, UserMode, 0, &delay);
		}
		release_disc_drive(challenge);
	}
	s_irql irql;
	irql.raise();
	logon_state = k_logon_none;
	server = 0;
	if (router_state == k_router_unknown)
		router_state = k_router_none;
	router_channel = 0;
	if (logon_event != 0)
	{
		ObfDereferenceObject(logon_event);
		logon_event = 0;
	}
	for (long i = 0; i < k_user_count; i++)
		for (long j = 0; j < k_notice_event_count; j++)
			if (users[i].events[j] != 0)
				ObfDereferenceObject(users[i].events[j]);
	memset(users, 0, sizeof(users));
	any_change = 0;
	changes_number = 0;
	notices_number = 0;
	close_reason = 0;
	if (challenge != 0)
		memset(challenge, 0, sizeof(*challenge));
	channels_close(1);
	irql.lower();
}

// Returns the state of the logon (k_logon_...), and first does its next step if the server has sent a challenge. If that has
// code, the code is run, but only with a good signature; if it names a sector, that is read from the disc. The results, or what
// has gone wrong, go back as soon as the read has ended, or at once without one. The three pointers may be 0: `own_id` gets the
// online id of this console, or zeros as long as the logon is not done; `changed` whether there is a lease or a PPP session to
// be saved; `reason` why the server has closed the channel.
// @retail 0x3d2d0f
dword c_stack::poll_logon(byte *own_id, dword *changed, dword *reason)
{
	s_challenge *challenge = this->challenge;
	// first step: runs the code, then begins to read the sector
	if (logon_state == k_logon_challenged)
	{
		if (challenge->size > k_challenge_code)
		{
			byte digest[k_digest_size];
			dword size = challenge->size - k_challenge_code;
			sha1_digest(&size, sizeof(size), challenge->code, size, 0, 0, digest, sizeof(digest));
			if (XcVerifyPKCS1Signature_36d20c(challenge->signature, XePublicKeyData, digest))
			{
				memset(challenge->signature, 0, sizeof(challenge->signature));
				run_server_code(challenge->code, &XboxKrnlVersion);
				KfLowerIrql(PASSIVE_LEVEL);    // the code may have raised it
				memcpy(challenge->result, challenge->signature, sizeof(challenge->result));
			}
			else
				challenge->result[0] = k_challenge_bad_signature;
		}
		logon_state = k_logon_reading;
		challenge->status.Status = 0;
		memset(challenge->code, 0, sizeof(challenge->code));
		if (challenge->sector != 0)
		{
			void *device;
			NTSTATUS status = ObReferenceObjectByName(&g_network_cdrom_device, OBJ_CASE_INSENSITIVE, 0, 0, &device);
			if (SUCCEEDED(status))
			{
				challenge->device = device;
				LARGE_INTEGER offset;
				offset.QuadPart = (qword)challenge->sector * k_disc_sector_size;
				IRP *request = IoBuildSynchronousFsdRequest(IRP_MJ_READ, (DEVICE_OBJECT *)device, challenge->code, k_disc_sector_size, &offset,
					(KEVENT *)logon_event, &challenge->status);
				challenge->status.Status = STATUS_PENDING;
				if (request == 0)
					status = STATUS_INSUFFICIENT_RESOURCES;
				else
					status = IofCallDriver((DEVICE_OBJECT *)device, request);
			}
			if (status != STATUS_PENDING)
				challenge->status.Status = status;
		}
	}
	// second step, when the sector is there: the digests go to the server
	if (logon_state == k_logon_reading && challenge->status.Status != STATUS_PENDING)
	{
		if (SUCCEEDED(challenge->status.Status))
		{
			if (challenge->start < k_disc_sector_size)
				sha1_digest(challenge->code + challenge->start, k_disc_sector_size - challenge->start, 0, 0, 0, 0, challenge->digest,
					sizeof(challenge->digest));
			if (challenge->digest_start <= k_disc_sector_size - k_digest_size)
				memcpy(challenge->other_digest, challenge->code + challenge->digest_start, sizeof(challenge->other_digest));
		}
		else
		{
			challenge->digest[0] = k_challenge_read_error;
			*(NTSTATUS *)&challenge->digest[1] = challenge->status.Status;
		}
		release_disc_drive(challenge);
		s_irql irql;
		irql.raise();
		logon_state = k_logon_answered;
		server->tries = tries_of(this, server);
		start_channel_timer(this, server);
		channel_send_message(server, k_message_challenge_answer, challenge->digest, k_challenge_answer_size, 0, 0);
		irql.lower();
	}
	// what the caller wants to know
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (own_id != 0)
	{
		if (server != 0 && logon_state >= k_logon_done)
			memcpy(own_id, server->outside.online_id, sizeof(server->outside.online_id));
		else
			memset(own_id, 0, sizeof(server->outside.online_id));
	}
	if (changed != 0)
		*changed = HAS_FLAG(state_flags_low, k_search_has_news);
	if (reason != 0)
		*reason = close_reason;
	dword result = logon_state;
	KfLowerIrql(irql);
	return result;
}

// Calls the code of a challenge. edi gives it the 256 bytes in front of it, s_challenge::signature, where it leaves its result,
// and edx `version`. Afterward the registers that belong to the caller are as before, and so are the control flags, such as that
// for the direction. eax, ecx and edx are 0, so that nothing of what the code has left there stays.
// @asm 0x3d0c9f
// @retail 0x3d0c9f
NAKED void __fastcall run_server_code(void *code, const void *version)
{
	__asm
	{
		push ebp
		pushfd
		push esi
		push edi
		push ebx
		mov ebp, ecx
		lea edi, [ebp - k_challenge_signature_size]
		call ebp
		pop ebx
		pop edi
		pop esi
		popfd
		pop ebp
		xor eax, eax
		xor ecx, ecx
		xor edx, edx
		ret
	}
}

// Takes over which users are signed in now: keeps what is known of those that stay, and renews the channels to all servers, or
// asks again where a channel is not open yet. True if that has begun; when it is done, check_users_changed sets the event of the
// logon. False if `ids` is 0 or the logon is not done.
// @retail 0x3d3c01
long c_stack::change_users(const qword *ids)
{
	long result;
	s_irql irql;
	irql.raise();
	if (ids == 0)
	{
		result = 0;
		goto done;
	}
	if (logon_state != k_logon_done)
	{
		result = 0;
		goto done;
	}
	{
		logon_state = k_logon_changing;

		// the users, each with the news that the server has not confirmed. `s_watch` has the users and what is after them in c_stack:
		// worded for the compiler, only for the registers (docs/STEERED.md)
		struct s_watch { s_user users[k_user_count]; union { byte changes[k_user_count]; dword any_change; }; };
		s_user new_users[k_user_count];
		byte new_changes[k_user_count];
		memset(new_users, 0, sizeof(new_users));
		memset(new_changes, 0, sizeof(new_changes));
		for (dword i = 0; i < k_user_count; i++)
		{
			dword j = 0;
			s_watch *watch = (s_watch *)users;
			for (s_user *user = users; user < &users[k_user_count]; user++, j++)
				if (*(qword *)&user->id != 0 && *(qword *)&user->id == ids[i])
				{
					new_changes[i] = watch->changes[j];
					new_users[i] = *user;
					memset(user, 0, sizeof(*user));
					break;
				}
			*(qword *)&new_users[i].id = ids[i];
		}
		memcpy(users, new_users, sizeof(users));
		any_change = *(dword *)new_changes;

		// the channels
		s_channel *channel = channels;
		for (dword count = parameters.max_channels; count > 0; count--)
		{
			if (channel->is_server && channel->state > k_channel_new)
			{
				if (channel->state == k_channel_connecting)
				{
					channel_close(channel, k_close_by_stack);
					channel->state = k_channel_new;
					channel_connect(channel);
				}
				else
					channel_renew(channel);
			}
			channel++;
		}
		check_users_changed();
		result = 1;
	}
done:
	irql.lower();
	return result;
}

// Ends the change of users as soon as no channel to a server is being connected or renewed anymore: the logon is done again, and
// its event is set. As in the original channel_close does not call this for a channel that was still being connected, so that
// the change does not end if that was the last one.
// @retail 0x3d192c
void c_stack::check_users_changed()
{
	if (logon_state != k_logon_changing)
		return;
	s_channel *channel = channels;
	for (dword count = parameters.max_channels; count > 0; count--)
	{
		if (channel->is_server
			&& (channel->state == k_channel_renewing || (channel->state >= k_channel_connecting && channel->state <= k_channel_challenged)))
			return;
		channel++;
	}
	logon_state = k_logon_done;
	KeSetEvent((KEVENT *)logon_event, 1, 0);
}

// Notes what the service is to tell others about the user at place `index` of `users`: state, session and some data. What
// has changed goes to the server of the logon with the next keep-alive message. With `now` that message is sent at once, if there
// is a server, the logon is done, and there is something to tell: a change, or notices to confirm. False if there is no such place
// or too much data; it is not checked whether there is a user at this place.
// @retail 0x3d2fea
long c_stack::set_presence(dword index, dword state, const s_block8 *session_id, dword size, const void *data, long now)
{
	long result;
	s_irql irql;
	irql.raise();
	if (index < k_user_count && size <= sizeof(users[0].data))
	{
		s_user *user = &users[index];
		byte *change = &changes[index];
		if (user->state != state)
		{
			user->state = state;
			*change |= k_user_state_changed;
			changes_number = 0;
		}
		if (memcmp(&user->session_id, session_id, sizeof(*session_id)) != 0)
		{
			user->session_id = *session_id;
			*change |= k_user_session_changed;
			changes_number = 0;
		}
		if (size != user->size || memcmp(user->data, data, size) != 0)
		{
			user->size = size;
			if (size > 0)
				memcpy(user->data, data, size);
			*change |= k_user_data_changed;
			changes_number = 0;
		}
		if (now && server != 0 && logon_state >= k_logon_done && (notices_number != 0 || any_change != 0))
			channel_send_presence(server);
		result = 1;
	}
	else
		result = 0;
	irql.lower();
	return result;
}

// Returns the first dword after the header of the notice at place 0: its bits tell which lists of the online service have changed
// for the user. 0 if `index` is not below k_user_count.
// @retail 0x3d197f
dword c_stack::get_first_notice(dword index)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	long result = index < k_user_count ? users[index].notices[1] : 0;
	KfLowerIrql(irql);
	return result;
}

// Copies the newest notices of a user into a list of `count` dwords. Each header in the list says which notice is wanted there;
// one that the user does not have comes back without a stamp and with zeros. The first header that does not fit, into the list or
// to the notice that is kept, ends this, and the rest of the list stays as it is. False only if `index` is not below k_user_count.
// @retail 0x3d19ad
long c_stack::read_notices(dword index, dword *notices, dword count)
{
	long result;
	s_irql irql;
	irql.raise();
	if (index < k_user_count)
	{
		s_user *user = &users[index];
		dword *list = notices;
		dword left = count;
		while (left > 0)
		{
			dword header = *list;
			dword place = NOTICE_PLACE(header);
			dword size = NOTICE_SIZE(header);
			dword *entry = &user->notices[place];
			if (size > left || size + place > k_notice_dwords)
				break;
			dword own = *entry;
			dword stamp = NOTICE_STAMP(own);
			if (NOTICE_STAMP(own) > 0 && (NOTICE_PLACE(own) != place || NOTICE_SIZE_LESS_ONE(own) != size - 1))
				break;
			if (stamp > 0)
				memcpy(list, entry, size * sizeof(dword));
			else
			{
				*list = NOTICE_WITHOUT_STAMP(header);
				if (size > 1)
					memset(list + 1, 0, size * sizeof(dword) - sizeof(dword));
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

// Takes over the notices of a user, a list of `count` dwords, that are newer than the known ones, and if there are any, sets the
// events that wait for them. False only if `index` is not below k_user_count.
// @retail 0x3d1a9b
long c_stack::store_notices(dword index, const dword *notices, dword count)
{
	long result;
	s_irql irql;
	irql.raise();
	if (index < k_user_count)
	{
		s_user *user = &users[index];
		const dword *list = notices;
		dword left = count;
		long changed = 0;
		while (left > 0)
		{
			dword header = *list;
			dword place = NOTICE_PLACE(header);
			dword size = NOTICE_SIZE(header);
			dword *entry = &user->notices[place];
			dword stamp = NOTICE_STAMP(header);
			if (size > left)
				break;
			if (stamp != 0 && size + place <= k_notice_dwords && stamp > NOTICE_STAMP(*entry))
			{
				memcpy(entry, list, size * sizeof(dword));
				changed = 1;
			}
			list += size;
			left -= size;
		}
		if (changed)
			for (long i = 0; i < k_notice_event_count; i++)
				if (user->events[i] != 0)
					KeSetEvent((KEVENT *)user->events[i], 1, 0);
		result = 1;
	}
	else
		result = 0;
	irql.lower();
	return result;
}

// Lets an event be set when a user gets a new notice. Returns its number, 1 to 3, or 0 if `index` is not below k_user_count or if
// the user has three events already. For a handle that is no event a number comes back, too, but nothing will be set.
// @retail 0x3d1b75
long c_stack::add_notice_event(dword index, HANDLE handle)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (index < k_user_count)
	{
		s_user *user = &users[index];
		long i = 0;
		void *event = reference_event(handle);
		for (; i < k_notice_event_count; i++)
			if (user->events[i] == 0)
			{
				user->events[i] = event;
				KfLowerIrql(irql);
				return i + 1;
			}
		ObfDereferenceObject(event);
	}
	KfLowerIrql(irql);
	return 0;
}

// Forgets an event of add_notice_event. True if there was one with this number.
// @retail 0x3d1bf3
long c_stack::remove_notice_event(dword index, dword number)
{
	long result;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (index < k_user_count && number > 0 && number <= k_notice_event_count)
	{
		s_user *user = &users[index];
		if (user->events[number - 1] != 0)
		{
			ObfDereferenceObject(user->events[number - 1]);
			user->events[number - 1] = 0;
			result = 1;
			goto done;
		}
	}
	result = 0;
done:
	KfLowerIrql(irql);
	return result;
}

// Sets how many bits a second may go out through online channels, all but that of the logon together (0 = no limit). No packet waits
// for that: send_protected_packet works out when each would be through at this rate, one after the other, and drops one that would
// be through only in `ahead` seconds or later (at least 1, at most an hour). Datagrams with a clear part and the messages of the stack
// itself do not count.
// @retail 0x3d1c46
void c_stack::set_send_rate(dword rate, dword ahead)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	send_rate = rate != 0 ? MIN(MAX(rate, k_lowest_rate), k_highest_rate) : 0;
	send_ahead = MIN(MAX(ahead, 1), k_hour) * 1000;    // in milliseconds
	send_done_milliseconds = KeTickCount;
	KfLowerIrql(irql);
}

// Reads the clock again; the messages that open a channel to another console carry its time.
// @retail 0x3d1ccc
void c_stack::read_system_time()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	KeQuerySystemTime(&system_time);
	KfLowerIrql(irql);
}

// Lets an event be set at the first tick of the stack that is at least `delay` + 25 milliseconds away; INFINITE stops the timer.
// For a handle that is no event the timer runs, too, but nothing will be set.
// @retail 0x3d1cef
void c_stack::set_event_timer(s_event_timer *timer, HANDLE handle, dword delay)
{
	s_irql irql;
	irql.raise();
	if (timer->callback == 0)
		timer->initialize(&c_stack::event_timer_due);
	if (timer->event != 0)
	{
		ObfDereferenceObject(timer->event);
		timer->event = 0;
	}
	if (delay != INFINITE)
	{
		// milliseconds to ticks: the first tick comes when the rest of the current one has passed
		dword passed = KeTickCount - last_tick_milliseconds;
		if (passed > k_tick_milliseconds)
			passed = k_tick_milliseconds;
		dword left = k_tick_milliseconds - passed;
		delay += k_event_timer_extra;
		delay = delay < left ? 0 : MILLISECONDS(delay - left + k_tick_milliseconds - 1);    // rounded up
		delay = delay + time + 1;
		timer->event = reference_event(handle);
	}
	timer_set(timer, delay);
	irql.lower();
}

// Sets the event of a timer of set_event_timer when its time has run out, and lets go of it.
// @retail 0x3d0cba
void c_stack::event_timer_due(s_timer *timer)
{
	s_event_timer *event_timer = (s_event_timer *)timer;
	if (event_timer->event != 0)
	{
		KeSetEvent((KEVENT *)event_timer->event, 1, 0);
		ObfDereferenceObject(event_timer->event);
		event_timer->event = 0;
	}
}

// Closes a channel that the test of the router has used, if that is wanted, and forgets it.
__forceinline void drop_router_channel(c_stack *stack, s_channel *channel, long close)
{
	if (close)
		stack->channel_close(channel, k_close_by_stack);
	stack->router_channel = 0;
}

// Goes on with the last step of the router's test. As long as no echo has come from the second server, it is asked for again; when it
// comes, receive_channel_message sets k_router_open. After the last try the router is k_router_silent. If the channel is lost in the
// meantime, the test cannot be made: k_router_open, too.
__forceinline void go_on_with_echo(c_stack *stack, long close)
{
	s_channel *channel = stack->router_channel;
	if (channel->state >= k_channel_open)
	{
		byte seconds = seconds_of(stack, channel);
		dword now = stack->time;
		if (now - stack->router_time > (dword)SECONDS(seconds))
		{
			if (stack->router_tries == 0)
			{
				stack->router_state = k_router_silent;
				drop_router_channel(stack, channel, close);
			}
			else
			{
				stack->router_tries--;
				stack->router_time = now;
				stack->channel_send_echo(channel);
			}
		}
	}
	else
	{
		stack->router_state = k_router_open;
		drop_router_channel(stack, channel, close);
	}
}

// Tests what the router does with the port of this console: compares how two servers see it, and asks the second one, at the
// made-up address `other_address`, for an echo. Returns k_router_..., and has to be called again as long as that is
// k_router_unknown; if the test cannot be made, k_router_open for lack of a second server and k_router_many_ports for lack of a
// first one. `close`: the channel to the second server is closed at the end, if the test has noted it in router_channel; it has
// not if that channel is open already and shows another port at once. The steps of the test: choose the first server; see whether
// there is a router at all; compare the port with that of the second server; wait for the echo. The last step is first in the
// code, because it is done in later calls.
// @retail 0x3d3d5c
long c_stack::test_router(dword other_address, long close)
{
	long result;
	s_irql irql;
	irql.raise();
	if (router_state > k_router_none)
	{
		// the last step, or the result that is there already
		if (router_state == k_router_unknown)
			go_on_with_echo(this, close);
		else
			end_router_test(this, close);
		result = router_state;
	}
	else
	{
		// the first server: that of the logon, or else any other one with an open channel. If there is none, a channel that is being
		// connected is waited for, or else a new one is connected
		s_channel *first = server;
		if (first == 0)
		{
			s_channel *pending = 0;
			s_channel *fresh = 0;
			first = channels;
			for (dword count = parameters.max_channels; count > 0; count--)
			{
				if (first->state != k_channel_free && first->is_server && first->service_id != k_service_not_for_router_test
					&& first->service_id != k_service_probe)
				{
					if (first->state >= k_channel_open)
						goto found;
					if (pending == 0 && first->state >= k_channel_connecting && first->state <= k_channel_challenged)
						pending = first;
					else if (fresh == 0 && first->state == k_channel_new)
						fresh = first;
				}
				first++;
			}
			if (pending != 0)
			{
				result = k_router_unknown;
				goto done;
			}
			if (fresh != 0)
			{
				channel_connect(fresh);
				result = k_router_unknown;
				goto done;
			}
			result = k_router_many_ports;
			goto done;
		}
found:
		// is there a router? Not if the server sees our own address
		if (first->outside.address == address.value)
			result = k_router_none;
		else if (forwarded_port != 0 && (state_flags_high & (k_search_port_is_good >> 8)))
		{
			router_state = k_router_open;
			result = k_router_open;
		}
		else
		{
			// there is one, and nothing says that it passes a port on. The second server, which must have another address than the first:
			// if it sees another port, the test has ended; if it sees the same one, it is asked for the echo
			s_channel *channel = router_channel;
			if (channel == 0)
			{
				channel = channel_find(other_address);
				if (channel == 0 || !channel->is_server || channel->remote_address.value == first->remote_address.value)
				{
					result = k_router_open;
					goto done;
				}
			}
			if (channel->state >= k_channel_open)
			{
				if (channel->outside.port != first->outside.port)
				{
					router_state = k_router_many_ports;
					end_router_test(this, close);
				}
				else
				{
					router_state = k_router_unknown;
					router_tries = tries_of(this, channel) - 1;
					router_time = time;
					router_channel = channel;
					channel_send_echo(channel);
				}
				result = router_state;
			}
			else if (channel->state >= k_channel_connecting && channel->state <= k_channel_challenged)
			{
				result = k_router_unknown;
				goto done;
			}
			else if (channel->state == k_channel_new)
			{
				channel_connect(channel);
				router_channel = channel;
				result = k_router_unknown;
				goto done;
			}
			else
			{
				end_router_test(this, close);
				result = k_router_open;
			}
		}
	}
done:
	irql.lower();
	return result;
}
