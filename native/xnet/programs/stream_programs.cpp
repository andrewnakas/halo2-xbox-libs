// The programs that make a stream: both sides send, or only one, nobody listens, or somebody pulls the cable out. programs.h says what such a program is.
#include "console.h"
#include "win32_values.h"
#include "programs.h"

const dword k_long_stream = 150000;    // bytes each way: more than fits into the window at once
static byte stream_byte(dword role, dword i) { return (byte)(i * 7 + (i >> 8) + role * 100); }

// Sends `bytes` bytes and receives as many, both at the same time, with a socket whose calls do not wait. Returns true if the stream did not end
// before that.
bool exchange(dword handle, dword bytes)
{
	dword on = 1, sent = 0, received = 0, wrong = 0;
	ioctlsocket(handle, FIONBIO, &on);
	while (sent < bytes || received < bytes)
	{
		s_fd_set read = { 1, { handle } }, write = { sent < bytes, { handle } };
		s_wait limit = { 60, 0 };
		if (select(0, &read, &write, 0, &limit) <= 0)
		{
			note("nothing goes on: %u sent, %u received", sent, received);
			return false;
		}
		if (read.count)
		{
			byte data[700];
			long count = recv(handle, (char *)data, sizeof(data), 0);
			if (count <= 0)
			{
				note("the stream ends after %u bytes, with %d, error %u", received, count, count < 0 ? WSAGetLastError() : 0);
				return false;
			}
			for (long i = 0; i < count; i++, received++)
				wrong += data[i] != stream_byte(1 - g_setup.role, received);
		}
		if (write.count)
		{
			byte data[1100];
			dword count = MIN(sizeof(data), bytes - sent);
			for (dword i = 0; i < count; i++)
				data[i] = stream_byte(g_setup.role, sent + i);
			long taken = send(handle, (const char *)data, count, 0);
			if (taken > 0)
				sent += taken;
			else
				note("send: %d, error %u", taken, WSAGetLastError());
		}
	}
	on = 0;
	ioctlsocket(handle, FIONBIO, &on);
	note("%u bytes sent and %u received, %u of them wrong", sent, received, wrong);
	return true;
}

// Notes how a stream ends that the other side closes, or closes it first.
void end_stream(dword handle, bool close_first)
{
	char data[16];
	if (close_first)
	{
		result_of("closes", shutdown(handle, SD_SEND));
		result_of("the other side has closed, too", recv(handle, data, sizeof(data), 0));
	}
	else
	{
		result_of("the other side has closed", recv(handle, data, sizeof(data), 0));
		result_of("closes, too", shutdown(handle, SD_SEND));
	}
	closesocket(handle);
}

// Makes a stream: the first console waits for the other one, which connects. Returns the socket, 0 after an error. `address`: of the first one.
dword make_stream(e_protection protection, dword address)
{
	dword handle = open_socket(SOCK_STREAM, first() ? 6000 : 0, protection);
	s_socket_address other;
	if (!first())
	{
		other = place(address, 6000);
		if (connect(handle, &other, sizeof(other)) == 0)
		{
			note("connected");
			return handle;
		}
		note("connect: error %u", WSAGetLastError());
		closesocket(handle);
		return 0;
	}
	stream_listen(handle, 4);
	set_option(handle, SO_RCVTIMEO, 60000);
	dword child = stream_accept(handle, &other);
	if (child == INVALID_SOCKET)
	{
		note("nobody connects: error %u", WSAGetLastError());
		closesocket(handle);
		return 0;
	}
	note("a connection from %a", other.address);
	closesocket(handle);
	return child;
}

static void stream_between(dword bytes, bool first_closes)
{
	start_here();
	Sleep(first() ? 0 : 500);
	dword handle = make_stream(_plain, k_first_console);
	if (handle != 0 && exchange(handle, bytes))
		end_stream(handle, first() == first_closes);
	Sleep(90000);                 // the side that has closed first waits a minute for late packets
	stop_network();
}

// stream: ten thousand bytes each way at the same time; the console that has connected closes first.
void stream() { stream_between(k_short_stream, false); }

// stream_ended_by_first: the same, but the console that has taken the connection closes first.
void stream_ended_by_first() { stream_between(k_short_stream, true); }

// long_stream: so many bytes that both sides have to wait for each other.
void long_stream() { stream_between(k_long_stream, false); }

// one_way_stream: the second console only sends, in large pieces, and closes. The first one only receives, and begins with that late.
void one_way_stream()
{
	static char data[4000];
	start_here();
	Sleep(first() ? 0 : 500);
	dword handle = make_stream(_plain, k_first_console), bytes = 0;
	if (handle != 0 && !first())
	{
		for (long taken = 1; bytes < 40000 && taken > 0; bytes += MAX(taken, 0))
			taken = send(handle, data, MIN(sizeof(data), 40000 - bytes), 0);
		note("%u bytes sent", bytes);
		result_of("closes", shutdown(handle, SD_SEND));
		Sleep(5000);              // most of it still has to go out
	}
	else if (handle != 0)
	{
		Sleep(3000);
		for (;;)
		{
			s_fd_set read = { 1, { handle } };
			s_wait limit = { 20, 0 };
			if (result_of("select", select(0, &read, 0, 0, &limit)) != 1)
				break;
			long count = recv(handle, data, sizeof(data), 0);
			if (count <= 0)
				break;
			bytes += count;
		}
		note("%u bytes received", bytes);
	}
	if (handle != 0)
		closesocket(handle);
	Sleep(1000);
	stop_network();
}

// refused: nobody listens at the port. The first console answers with a reset only through a socket that may talk without protection.
void refused()
{
	start_here();
	dword handle = open_socket(SOCK_STREAM, first() ? 6000 : 0, _plain);
	if (!first())
	{
		s_socket_address other = place(k_first_console, 6000);
		result_of("connect", connect(handle, &other, sizeof(other)));
	}
	Sleep(30000);
	closesocket(handle);
	stop_network();
}

// cable: a stream while the test pulls the cable out and puts it in again.
void cable()
{
	start_here();
	Sleep(first() ? 0 : 500);
	dword handle = make_stream(_plain, k_first_console);
	for (long i = 0; handle != 0 && i < 40 + first(); i++)    // the first one also sees the end
	{
		char text[32];
		if (first())
		{
			long count = recv(handle, text, sizeof(text), 0);
			if (count <= 0)
			{
				note("recv: %d, error %u", count, count < 0 ? WSAGetLastError() : 0);
				break;
			}
			note("%d bytes, the first is %u", count, text[0]);
		}
		else
		{
			memset(text, i, sizeof(text));
			long count = send(handle, text, sizeof(text), 0);
			if (count <= 0)
			{
				note("send: %d, error %u", count, WSAGetLastError());
				break;
			}
			Sleep(1000);
		}
	}
	if (handle != 0)
		closesocket(handle);
	stop_network();
}
