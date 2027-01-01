// The programs that talk through a protected channel: two consoles agree on a key first. programs.h says what such a program is.
#include "console.h"
#include "win32_values.h"
#include "programs.h"

// What the first console tells everybody, so that others can connect: its address, and a key with its id.
struct s_announcement
{
	s_console_address console;
	s_block8 key_id;
	byte key[k_key_size];
};

// Makes a key and announces it, or waits for the announcement and takes the key. Returns, on the second console, the made-up address of the first.
static dword agree_on_key(s_block8 *key_id)
{
	s_announcement announcement;
	dword handle = open_socket(SOCK_DGRAM, 1001, _protected), address = 0;
	set_option(handle, SO_BROADCAST, 1);
	if (first())
	{
		XNetCreateKey(&announcement.key_id, announcement.key);
		note("XNetRegisterKey: %d", XNetRegisterKey(&announcement.key_id, announcement.key));
		XNetGetTitleXnAddr(&announcement.console);
		Sleep(500);
		s_socket_address to = place(k_address_everybody, 1001);
		sendto(handle, (char *)&announcement, sizeof(announcement), 0, &to, sizeof(to));
	}
	else
	{
		s_socket_address from;
		long size = sizeof(from);
		result_of("an announcement", recvfrom(handle, (char *)&announcement, sizeof(announcement), 0, &from, &size));
		note("XNetRegisterKey: %d", XNetRegisterKey(&announcement.key_id, announcement.key));
		note("XNetXnAddrToInAddr: %d", XNetXnAddrToInAddr(&announcement.console, &announcement.key_id, &address));
	}
	closesocket(handle);
	*key_id = announcement.key_id;
	return address;
}

// secure: two consoles agree on a key and open a channel with the first datagram. Then datagrams go both ways through it.
void secure()
{
	s_block8 key_id;
	s_socket_address from;
	start_here();
	dword address = agree_on_key(&key_id);
	dword handle = open_socket(SOCK_DGRAM, 1000, _protected);
	set_option(handle, SO_RCVTIMEO, 15000);
	if (first())
	{
		if (receive_text(handle, &from) != SOCKET_ERROR)
		{
			s_console_address console;
			s_block8 id;
			note("XNetInAddrToXnAddr: %d", XNetInAddrToXnAddr(from.address, &console, &id));
			note("it is %a, the same key: %d, state %d", console.address, memcmp(&id, &key_id, sizeof(id)) == 0, XNetGetConnectStatus(from.address));
			send_text(handle, "welcome", from.address, 1000);
			receive_text(handle, &from);
			send_text(handle, "a longer text, of which each block looks different after encryption", from.address, 1000);
		}
	}
	else
	{
		note("state before: %d", XNetGetConnectStatus(address));
		send_text(handle, "hello", address, 1000);
		note("state now: %d", XNetGetConnectStatus(address));
		receive_text(handle, &from);
		note("from the same: %d, state %d", from.address == address, XNetGetConnectStatus(address));
		send_text(handle, "here I am", address, 1000);
		receive_text(handle, &from);
	}
	Sleep(50000);                 // long enough for messages that only say that the console is still there
	if (!first())
	{
		note("XNetUnregisterInAddr: %d", XNetUnregisterInAddr(address));
		note("state: %d", XNetGetConnectStatus(address));
		Sleep(1000);
	}
	else
	{
		Sleep(500);
		note("state at the end: %d", XNetGetConnectStatus(from.address));
	}
	closesocket(handle);
	note("XNetUnregisterKey: %d", XNetUnregisterKey(&key_id));
	stop_network();
}

// A key that both consoles know from the start, and its id, whose first byte says that it is for a local network (KEY_KIND in xnet.h).
static const s_block8 k_known_key_id = { 0x04030201, 0x08070605 };
static const byte k_known_key[k_key_size] = { 'm', 'a', 'd', 'e', ' ', 'u', 'p' };

// Registers that key. Returns the other console as that one would tell it: all but the addresses is the same here.
static s_console_address know_each_other()
{
	s_console_address other;
	XNetGetTitleXnAddr(&other);
	other.address = other_place();
	other.mac.bytes[5] = first() ? 2 : 1;
	XNetRegisterKey(&k_known_key_id, k_known_key);
	return other;
}

// shut_down: two consoles have a channel, and the second one is switched off. Its last packet says so, and the first one need not wait until nothing has come
// for a long time.
void shut_down()
{
	dword address;
	start_here();
	s_console_address other = know_each_other();
	note("XNetXnAddrToInAddr: %d", XNetXnAddrToInAddr(&other, &k_known_key_id, &address));
	note("XNetConnect: %d", XNetConnect(address));
	Sleep(1000);
	note("state: %d", XNetGetConnectStatus(address));
	if (first())
	{
		Sleep(1000);
		note("a second later: %d", XNetGetConnectStatus(address));
	}
	else
		kernel_shut_down();
	stop_network();
}

// voices: two consoles open a channel, and then each sends what the test gives it, a datagram for each piece, and notes what comes. An empty piece ends it.
void voices()
{
	s_block8 key_id;
	s_socket_address from;
	char data[k_most_from_test];
	start_here();
	dword address = agree_on_key(&key_id);
	dword handle = open_socket(SOCK_DGRAM, 1000, _protected);
	set_option(handle, SO_RCVTIMEO, 15000);
	if (first())
	{
		receive_text(handle, &from);
		address = from.address;
	}
	else
		send_text(handle, "hello", address, 1000);
	dword on = 1;
	ioctlsocket(handle, FIONBIO, &on);
	for (;; Sleep(5))
	{
		s_socket_address to = place(address, 1000);
		long size, from_size = sizeof(from);
		while ((size = take_from_test(data)) > 0)
			if (sendto(handle, data, size, 0, &to, sizeof(to)) != size)
				note("sendto fails, error %u", WSAGetLastError());
		if (size == 0)
			break;
		while ((size = recvfrom(handle, data, sizeof(data), 0, &from, &from_size)) > 0)
			note_bytes("a voice", data, size);
	}
	closesocket(handle);
	note("XNetUnregisterKey: %d", XNetUnregisterKey(&key_id));
	stop_network();
}

// secure_stream: a stream through a channel, ten thousand bytes each way.
void secure_stream()
{
	s_block8 key_id;
	start_here();
	dword address = agree_on_key(&key_id);
	dword handle = make_stream(_protected, address);
	if (handle != 0 && exchange(handle, k_short_stream))
		end_stream(handle, !first());
	Sleep(90000);
	stop_network();
}

// split: datagrams of which the program wants a part to be readable: the first two bytes say how many are encrypted.
void split()
{
	s_block8 key_id;
	s_socket_address from;
	start_here();
	dword address = agree_on_key(&key_id);
	dword handle = socket(AF_INET, SOCK_DGRAM, k_protocol_split);
	s_socket_address own = place(0, 1200);
	bind(handle, &own, sizeof(own));
	set_option(handle, SO_RCVTIMEO, 5000);
	static const word k_secret_sizes[] = { 11, 0, 30, 8 };    // of 30 bytes after the size: a part, nothing, all, one block
	for (dword i = 0; i < sizeof(k_secret_sizes) / sizeof(k_secret_sizes[0]); i++)
	{
		struct { word secret; char text[30]; } data;
		if (!first())
		{
			data.secret = k_secret_sizes[i];
			memcpy(data.text, "secret and clear, side by side", sizeof(data.text));
			s_socket_address to = place(address, 1200);
			result_of("sendto", sendto(handle, (char *)&data, sizeof(data), 0, &to, sizeof(to)));
			continue;
		}
		long size = sizeof(from);
		long received = recvfrom(handle, (char *)&data, sizeof(data), 0, &from, &size);
		note("%d bytes, %u of them secret, equal: %d", received, data.secret, received > 2 && memcmp(data.text, "secret and clear, side by side", received - 2) == 0);
	}
	Sleep(1000);
	closesocket(handle);
	stop_network();
}

// As if so many packets had gone through each open channel already that the next ones pass the number 0x10000, of which only the lower half goes along.
static void count_up_channels()
{
	const dword k_last_number = 0xffe0;
	s_channel *channel = g_network_stack->channels;
	for (dword count = g_network_stack->parameters.max_channels; count > 0; count--, channel++)
		if (channel->state >= k_channel_open)
		{
			channel->sent_count = k_last_number;
			channel->received_number = k_last_number - (k_received_count - 1);
			channel->received_bits = 0xffffffff;
		}
}

// many_packets: one datagram after the other through a channel. The test loses so many in a row that the console has to move the bits on by which it knows what
// has come.
void many_packets()
{
	s_block8 key_id;
	s_socket_address from;
	const dword k_count = 400, k_pause = 10;
	start_here();
	dword address = agree_on_key(&key_id);
	dword handle = open_socket(SOCK_DGRAM, 1000, _protected);
	set_option(handle, SO_RCVTIMEO, 5000);
	if (!first())
		send_text(handle, "hello", address, 1000);
	else if (receive_text(handle, &from) != SOCKET_ERROR)
		send_text(handle, "welcome", from.address, 1000);
	if (!first())
		receive_text(handle, &from);
	count_up_channels();
	Sleep(1000);
	if (first())
	{
		dword number, count = 0, before = 0;
		long size = sizeof(from);
		while (recvfrom(handle, (char *)&number, sizeof(number), 0, &from, &size) == sizeof(number))
		{
			if (number != before + 1)
				note("after %u comes %u", before, number);
			before = number;
			count++;
		}
		note("%u have come", count);
	}
	else
	{
		s_socket_address to = place(address, 1000);
		for (dword number = 1; number <= k_count; number++)
		{
			sendto(handle, (char *)&number, sizeof(number), 0, &to, sizeof(to));
			Sleep(k_pause);
		}
		Sleep(5000);
	}
	closesocket(handle);
	stop_network();
}

// How often a game looks at the network: once for each picture that it draws.
const dword k_pictures_per_second = 30, k_picture_time = 1000 / k_pictures_per_second;      // the time in milliseconds

// match: two consoles in a match. In each picture both ask for the state of the channel, send a datagram of which half is secret, and take all that has come.
// After three seconds they send only once a second. The test pulls the cable of the second console out: then nothing comes through anymore, and both go on
// until the library gives the channel up.
void match()
{
	const dword k_busy_pictures = 3 * k_pictures_per_second;       // with a datagram in each
	struct { word secret; byte bytes[30]; } data = { sizeof(data.bytes) / 2 };
	s_socket_address own = place(0, 1200), from;
	dword address = 0, on = 1, received = 0, pictures = 0;
	long state = -1, size;
	start_here();
	s_console_address other = know_each_other();
	note("XNetXnAddrToInAddr: %d", XNetXnAddrToInAddr(&other, &k_known_key_id, &address));
	dword handle = socket(AF_INET, SOCK_DGRAM, k_protocol_split);
	bind(handle, &own, sizeof(own));
	ioctlsocket(handle, FIONBIO, &on);
	note("XNetConnect: %d", XNetConnect(address));
	for (;; pictures++, Sleep(k_picture_time))
	{
		long now = XNetGetConnectStatus(address);
		if (now != state)
			note("state: %d in picture %u, %u datagrams have come", now, pictures, received);
		state = now;
		if (state == k_connect_state_none)
			break;
		if (pictures < k_busy_pictures || pictures % k_pictures_per_second == 0)
		{
			s_socket_address to = place(address, 1200);
			data.bytes[0] = (byte)pictures;
			sendto(handle, (char *)&data, sizeof(data), 0, &to, sizeof(to));
		}
		while (size = sizeof(from), recvfrom(handle, (char *)&data, sizeof(data), 0, &from, &size) == sizeof(data))
			received++;
		if (WSAGetLastError() != WSAEWOULDBLOCK)
			note("recvfrom: error %u", WSAGetLastError());
	}
	closesocket(handle);
	stop_network();
}

// back_again: a console that was in a match, lost its power without a word, and is on again after a while. It knows nothing of the channel that the other
// console still has, and begins from the start.
void back_again()
{
	Sleep(14000);
	match();
}

// probes: the second console measures the way to the first one, which also tells something about itself; then once more, with fewer bits a second.
void probes()
{
	start_here();
	s_console_address other = know_each_other();
	if (first())
	{
		note("XNetQosListen: %d", XNetQosListen(&k_known_key_id, "a game for four", 15, 0, k_listen_enable | k_listen_set_data));
		Sleep(20000);
		note("XNetQosListen: %d", XNetQosListen(&k_known_key_id, 0, 0, 0, k_listen_stop));
	}
	else
	{
		static const struct { dword answers, bits_per_second; } k_measurements[] = { { 8, 0 /* the usual rate */ }, { 3, 2000 } };
		const s_console_address *consoles[1] = { &other };
		const s_block8 *ids[1] = { &k_known_key_id };
		const void *keys[1] = { k_known_key };
		s_probe_results *results;
		HANDLE event = kernel_make_event(SynchronizationEvent);
		Sleep(500);
		for (long i = 0; i < 2; i++)
		{
			note("XNetQosLookup: %d", XNetQosLookup(1, consoles, ids, keys, 0, 0, 0, k_measurements[i].answers, k_measurements[i].bits_per_second, 0, event,
				&results));
			while (results->pending != 0)
				WaitForSingleObject(event, 0xffffffff);
			const s_quality *quality = &results->targets[0];
			note("flags %x, %u sent, %u received, %u bytes of data, %u and %u ms", quality->flags, quality->sent, quality->received, quality->data_size,
				quality->best_time, quality->middle_time);
			note("bits per second: %u there, %u back", quality->up_rate, quality->down_rate);
			XNetQosRelease(results);
		}
		NtClose(event);
	}
	stop_network();
}

// Looks in each picture how far the targets of a measurement are, three at most, and notes each change of their flags, until none is pending or `seconds` are
// over.
static void watch(const s_probe_results *results, dword seconds)
{
	byte seen[3];
	memset(seen, 0xff, sizeof(seen));                // no target begins with these flags
	for (dword picture = 0; picture < seconds * k_pictures_per_second; picture++, Sleep(k_picture_time))
	{
		for (dword i = 0; i < results->count; i++)
		{
			const s_quality *quality = &results->targets[i];
			if (quality->flags == seen[i])
				continue;
			seen[i] = quality->flags;
			note("picture %u, target %u: flags %x, %u sent, %u received, %u bytes of data", picture, i, quality->flags, quality->sent, quality->received,
				quality->data_size);
			note("%u and %u ms, %u bits per second there, %u back", quality->best_time, quality->middle_time, quality->up_rate, quality->down_rate);
		}
		if (results->pending == 0)
			break;
	}
}

// search: the first console lets itself be found, as a game does that waits for players: it listens, at first with nothing to tell, then with its data and
// with the rate that it can spare. The second one asks three targets at once: that console, an address where nobody is, and that console once more, by a key
// that it does not know. It asks for the data only, once before and once after there are any, then for eight pairs of probes. At last it asks the first
// console alone, more slowly, and gives up before the end.
void search()
{
	const s_block8 k_other_key_id = { 0x14131211, 0x18171615 };
	start_here();
	s_console_address other = know_each_other();
	if (first())
	{
		byte data[100];
		for (dword i = 0; i < sizeof(data); i++)
			data[i] = (byte)(3 * i);
		note("XNetQosListen: %d", XNetQosListen(&k_known_key_id, 0, 0, 0, k_listen_enable));
		note("without data: %d", XNetQosListen(&k_known_key_id, 0, 0, 0, k_listen_enable | k_listen_set_data));
		Sleep(3000);
		note("with data: %d", XNetQosListen(&k_known_key_id, data, sizeof(data), 0, k_listen_enable | k_listen_set_data));
		note("with a rate: %d", XNetQosListen(&k_known_key_id, 0, 0, 20000, k_listen_enable | k_listen_set_rate));
		Sleep(20000);
		note("XNetQosListen: %d", XNetQosListen(&k_known_key_id, 0, 0, 0, k_listen_stop));
	}
	else
	{
		static const struct { dword targets, answers, bits_per_second, seconds; } k_questions[] =
			{ { 3, 0, 60000, 10 }, { 3, 0, 60000, 10 }, { 3, 8, 60000, 10 }, { 1, 8, 5000, 1 } };
		s_console_address nobody = other;
		nobody.address = ADDRESS(192, 0, 2, 3);
		nobody.mac.bytes[5] = 3;
		XNetRegisterKey(&k_other_key_id, k_known_key);
		const s_console_address *consoles[] = { &other, &nobody, &other };
		const s_block8 *ids[] = { &k_known_key_id, &k_known_key_id, &k_other_key_id };
		const void *keys[] = { k_known_key, k_known_key, k_known_key };
		Sleep(500);
		for (dword i = 0; i < sizeof(k_questions) / sizeof(k_questions[0]); i++)
		{
			s_probe_results *results;
			note("XNetQosLookup: %d", XNetQosLookup(k_questions[i].targets, consoles, ids, keys, 0, 0, 0, k_questions[i].answers,
				k_questions[i].bits_per_second, 0, 0, &results));
			watch(results, k_questions[i].seconds);
			note("still pending: %u", results->pending);
			XNetQosRelease(results);
		}
	}
	stop_network();
}
