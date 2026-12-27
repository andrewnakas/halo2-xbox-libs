// Online library: asynchronous transfers of files and sockets.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	int __stdcall GetOverlappedResult(void *, s_overlapped *, dword *, int);
}

// Sockets
#define FIONBIO 0x8004667e
#define WSAEWOULDBLOCK 10035

// Tags of memory
#define TAG_ONLINE 0x21880000          // is added to each of the tags
#define TAG_TRANSFER 0x8002
#define TAG_SOCKET_TRANSFER 0x8003

#pragma pack(push, 4)
struct s_socket_set { dword count; long sockets[64]; };
struct s_wait { long seconds; long microseconds; };
#pragma pack(pop)

void *__stdcall function_012280(dword size, dword tag);
void __stdcall function_0122c0(void *memory, dword tag);
long __stdcall function_3cd1a9(long socket, long command, dword *argument);
long __stdcall function_3cd1e8(long, s_socket_set *read, s_socket_set *write, s_socket_set *failed, const s_wait *wait);
long __stdcall function_3cd1f7(long socket, s_overlapped *, dword *done, long wait, dword *flags);
long __stdcall function_3cd21c(long socket, s_buffer *, dword count, dword *done, dword *flags, s_overlapped *, void *);
long __stdcall function_3cd245(long socket, s_buffer *, dword count, dword *done, dword flags, s_overlapped *, void *);

__forceinline long set_blocking(long socket, long command, dword *argument)
{
	return function_3cd1a9(socket, command, argument);
}

__forceinline long connect_to(long socket, const s_socket_address *address, long size)
{
	return function_3cd1dd(socket, address, size);
}

__forceinline long get_result(long socket, s_overlapped *overlapped, dword *done, long wait, dword *flags)
{
	return function_3cd1f7(socket, overlapped, done, wait, flags);
}

__forceinline long send_buffers(long socket, s_buffer *buffers, dword count, dword *done, dword flags, s_overlapped *overlapped, void *routine)
{
	return function_3cd245(socket, buffers, count, done, flags, overlapped, routine);
}

__forceinline long receive_buffers(long socket, s_buffer *buffers, dword count, dword *done, dword *flags, s_overlapped *overlapped, void *routine)
{
	return function_3cd21c(socket, buffers, count, done, flags, overlapped, routine);
}

// Memory from the title, with a tag that shows it belongs to this library.
// @retail 0x3c205d
void *__stdcall online_allocate(dword size, dword tag)
{
	return function_012280(size, tag | TAG_ONLINE);
}

// Gives such memory back.
// @retail 0x3c2073
void __stdcall online_free(void *memory, dword tag)
{
	if (memory != 0)
		function_0122c0(memory, tag != 0 ? tag | TAG_ONLINE : 0x21882000);
}

// Looks whether the transfer is done.
// @retail 0x3c2128
HRESULT c_client::file_transfer_run(s_transfer *transfer)
{
	if (GetOverlappedResult(transfer->file, &transfer->overlapped, &transfer->done, 0) == 0)
	{
		dword error = GetLastError();
		if (error == ERROR_IO_PENDING || error == ERROR_IO_INCOMPLETE)
			transfer->result = 0;
		else
			transfer->result = HRESULT_FROM_WIN32(error);
	}
	else
		transfer->result = ONLINE_DONE;
	return transfer->result;
}

// @retail 0x3c2184
void c_client::file_transfer_free(s_transfer *transfer)
{
	memory_free(transfer, TAG_TRANSFER);
}

// Starts to read or write.
// @retail 0x3c2195
HRESULT c_client::file_transfer_start(s_transfer *transfer, long read)
{
	HRESULT result = 0;
	int done;
	if (read != 0)
		done = ReadFile(transfer->file, transfer->data, transfer->size, 0, &transfer->overlapped);
	else
		done = WriteFile(transfer->file, transfer->data, transfer->size, 0, &transfer->overlapped);
	if (transfer->event != 0)
		function_2d61cb(transfer->event);
	if (done == 0)
	{
		dword error = GetLastError();
		if (error != ERROR_IO_PENDING)
			result = HRESULT_FROM_WIN32(error);
	}
	return result;
}

// Fills in a transfer.
// @retail 0x3c21f5
void c_client::file_transfer_init(void *file, void *data, dword size, s_large position, void *event, s_transfer *transfer)
{
	memset(transfer, 0, sizeof(*transfer));
	transfer->result = 0;
	transfer->file = file;
	transfer->data = data;
	transfer->size = size;
	transfer->overlapped.offset = position.low;
	transfer->overlapped.offset_high = position.high;
	transfer->overlapped.event = event;
	task_init(transfer);
	transfer->event = event;
	transfer->run = &c_client::file_transfer_run;
	transfer->cleanup = &c_client::file_transfer_free;
}

// Size, memory and result of a transfer.
// @retail 0x3c224d
HRESULT c_client::file_transfer_get_result(s_transfer *transfer, dword *size, void **data)
{
	if (size != 0)
		*size = transfer->done;
	if (data != 0)
		*data = transfer->data;
	return transfer->result;
}

// @retail 0x3c2271
void c_client::socket_transfer_free(s_socket_transfer *receive)
{
	memory_free(receive, TAG_SOCKET_TRANSFER);
}

// Size, flags, memory and result of a transfer.
// @retail 0x3c2282
HRESULT c_client::socket_transfer_get_result(s_socket_transfer *receive, dword *size, dword *flags, s_buffer **buffers)
{
	if (size != 0)
		*size = receive->done;
	if (flags != 0)
		*flags = receive->flags;
	if (buffers != 0)
		*buffers = receive->buffers;
	return receive->result;
}

// Looks whether the socket is connected.
// @retail 0x3c22b3
HRESULT c_client::socket_connect_run(s_socket_transfer *receive)
{
	s_socket_set write, failed;
	s_wait wait = { 0, 0 };
	if (receive->event != 0)
		function_2d61cb(receive->event);
	write.count = 1;
	write.sockets[0] = receive->socket;
	failed.count = 1;
	failed.sockets[0] = receive->socket;
	receive->result = 0;
	long count = function_3cd1e8(1, 0, &write, &failed, &wait);
	if (count == SOCKET_ERROR)
		receive->result = HRESULT_FROM_WIN32(function_3cd718());
	else if (count != 0)
	{
		receive->result = ONLINE_DONE;
		if (failed.count != 0)
			receive->result = E_CONNECT_FAILED;
	}
	return receive->result;
}

// Starts to connect, without waiting.
// @retail 0x3c235c
HRESULT c_client::socket_connect_start(const s_socket_address *address, s_socket_transfer *receive)
{
	HRESULT result = 0;
	dword on = 1;
	if (set_blocking(receive->socket, FIONBIO, &on) == SOCKET_ERROR)
		return HRESULT_FROM_WIN32(function_3cd718());
	if (connect_to(receive->socket, address, sizeof(*address)) == SOCKET_ERROR)
	{
		dword error = function_3cd718();
		if (error != WSAEWOULDBLOCK)
			result = HRESULT_FROM_WIN32(error);
	}
	if (receive->event != 0)
		function_2d61cb(receive->event);
	return result;
}

// Fills in the task that connects.
// @retail 0x3c23ea
void c_client::socket_connect_init(long socket, void *event, s_socket_transfer *receive)
{
	memset(receive, 0, sizeof(*receive));
	receive->result = 0;
	receive->socket = socket;
	receive->overlapped.event = event;
	task_init(receive);
	receive->event = event;
	receive->run = &c_client::socket_connect_run;
	receive->cleanup = &c_client::socket_transfer_free;
}

// Looks whether the transfer is done.
// @retail 0x3c2429
HRESULT c_client::socket_transfer_run(s_socket_transfer *receive)
{
	if (get_result(receive->socket, &receive->overlapped, &receive->done, 0, &receive->flags) == 0)
	{
		dword error = function_3cd718();
		if (error == ERROR_IO_PENDING || error == ERROR_IO_INCOMPLETE)
			receive->result = 0;
		else
			receive->result = HRESULT_FROM_WIN32(error);
	}
	else
		receive->result = ONLINE_DONE;
	return receive->result;
}

// Starts to send or receive.
// @retail 0x3c248a
HRESULT c_client::socket_transfer_start(s_socket_transfer *receive, long send)
{
	HRESULT result = 0;
	long status;
	if (send != 0)
		status = send_buffers(receive->socket, receive->buffers, receive->count, &receive->done, receive->flags, &receive->overlapped, 0);
	else
		status = receive_buffers(receive->socket, receive->buffers, receive->count, &receive->done, &receive->flags, &receive->overlapped, 0);
	if (status == SOCKET_ERROR)
	{
		dword error = function_3cd718();
		if (error != ERROR_IO_PENDING)
			result = HRESULT_FROM_WIN32(error);
	}
	return result;
}

// Fills in a transfer.
// @retail 0x3c2507
void c_client::socket_transfer_init(long socket, s_buffer *buffers, dword count, dword flags, void *event, s_socket_transfer *receive)
{
	memset(receive, 0, sizeof(*receive));
	receive->result = 0;
	receive->socket = socket;
	receive->buffers = buffers;
	receive->count = count;
	receive->flags = flags;
	receive->overlapped.event = event;
	task_init(receive);
	receive->event = event;
	receive->run = &c_client::socket_transfer_run;
	receive->cleanup = &c_client::socket_transfer_free;
}
