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

// secure_at_once: both consoles know the key and each other already, and ask for the channel at the same moment.
void secure_at_once()
{
	s_socket_address from;
	dword address;
	start_here();
	s_console_address other = know_each_other();
	note("XNetXnAddrToInAddr: %d", XNetXnAddrToInAddr(&other, &k_known_key_id, &address));
	dword handle = open_socket(SOCK_DGRAM, 1000, _protected);
	set_option(handle, SO_RCVTIMEO, 5000);
	send_text(handle, first() ? "from the first" : "from the second", address, 1000);
	receive_text(handle, &from);
	note("from the same: %d, state %d", from.address == address, XNetGetConnectStatus(address));
	send_text(handle, "once more", address, 1000);
	receive_text(handle, &from);
	Sleep(1000);
	closesocket(handle);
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
