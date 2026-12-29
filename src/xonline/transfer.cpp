// Online library: asynchronous transfers: tasks for one read or write of a file (file_transfer_...), for sending or receiving on a socket
// (socket_transfer_...), and for connecting a socket (socket_connect_...). Each has an _init, which fills in the task, a _start and a _run;
// the first two also have a _get_result. The record belongs to the caller and is mostly a part of a larger one. In front of them stand the
// two functions for memory from the title.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

extern "C"
{
	int __stdcall GetOverlappedResult(void *, s_overlapped *, dword *, int);
}

// Sockets
#define FIONBIO 0x8004667e              // command of ioctlsocket: with a value that is not 0 the calls do not wait any more
#define WSAEWOULDBLOCK 10035

// Tags of memory
#define k_tag_online 0x21880000          // is added to each of the tags
#define k_tag_unknown 0x2000             // stands in for a tag that the caller does not know
#define k_tag_transfer 0x8002
#define k_tag_socket_transfer 0x8003

#pragma pack(push, 4)
struct s_socket_set { dword count; long sockets[64]; };
CHECK_SIZE(s_socket_set, 0x104);
struct s_wait { long seconds; long microseconds; };
CHECK_SIZE(s_wait, 0x8);
#pragma pack(pop)

// @symbol ?XMemAlloc@@YGPAXKK@Z 0x12280
void *__stdcall XMemAlloc(dword size, dword tag);        // of the title: these two give and take back all memory of the library
// @symbol ?XMemFree@@YGXPAXK@Z 0x122c0
void __stdcall XMemFree(void *memory, dword tag);
long __stdcall ioctlsocket(long socket, long command, dword *argument);
long __stdcall select(long, s_socket_set *read, s_socket_set *write, s_socket_set *failed, const s_wait *wait);
long __stdcall WSAGetOverlappedResult(long socket, s_overlapped *, dword *done, long wait, dword *flags);
long __stdcall WSARecv(long socket, s_buffer *, dword count, dword *done, dword *flags, s_overlapped *, void *);
long __stdcall WSASend(long socket, s_buffer *, dword count, dword *done, dword flags, s_overlapped *, void *);

// This function and the next four only hand over to a function of the sockets; without them the compiler makes other code. Gives a command to
// a socket (ioctlsocket): SOCKET_ERROR if it fails.
__forceinline long control_socket(long socket, long command, dword *argument)
{
	return ioctlsocket(socket, command, argument);
}

// Connects a socket (connect): SOCKET_ERROR if it fails or, on a socket that does not wait, has only begun.
__forceinline long connect_to(long socket, const s_socket_address *address, long size)
{
	return connect(socket, address, size);
}

// Looks whether a transfer is done (WSAGetOverlappedResult): 0 if not, or after an error; WSAGetLastError says which.
__forceinline long get_result(long socket, s_overlapped *overlapped, dword *done, long wait, dword *flags)
{
	return WSAGetOverlappedResult(socket, overlapped, done, wait, flags);
}

// Starts to send the buffers (WSASend): SOCKET_ERROR if it fails or goes on beside the program.
__forceinline long send_buffers(long socket, s_buffer *buffers, dword count, dword *done, dword flags, s_overlapped *overlapped, void *routine)
{
	return WSASend(socket, buffers, count, done, flags, overlapped, routine);
}

// Starts to receive (WSARecv), with the same results; the sockets of the console use only the first buffer.
__forceinline long receive_buffers(long socket, s_buffer *buffers, dword count, dword *done, dword *flags, s_overlapped *overlapped, void *routine)
{
	return WSARecv(socket, buffers, count, done, flags, overlapped, routine);
}

// Memory from the title, with a tag that shows it belongs to this library; 0 if there is none.
// @retail 0x3c205d
void *__stdcall online_allocate(dword size, dword tag)
{
	return XMemAlloc(size, tag | k_tag_online);
}

// Gives such memory back. Tag 0 = the caller does not know it. Nothing happens for address 0.
// @retail 0x3c2073
void __stdcall online_free(void *memory, dword tag)
{
	if (memory != 0)
		XMemFree(memory, tag != 0 ? tag | k_tag_online : k_tag_online | k_tag_unknown);
}

// Looks whether the transfer is done: 0 while it runs, k_online_done, or the error of the system.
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
		transfer->result = k_online_done;
	return transfer->result;
}

// Clean-up of a transfer that has memory of its own. It does not wait for the end.
// @retail 0x3c2184
void c_client::file_transfer_free(s_transfer *transfer)
{
	memory_free(transfer, k_tag_transfer);
}

// Starts to read (`read` not 0) or write. Returns 0 or the error of the system. It also sets the event, so that the task is looked at
// soon.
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
		SetEvent(transfer->event);
	if (done == 0)
	{
		dword error = GetLastError();
		if (error != ERROR_IO_PENDING)
			result = HRESULT_FROM_WIN32(error);
	}
	return result;
}

// Fills in a transfer of `size` bytes from or to a place in the file. `event` is set when it ends.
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

// How many bytes a transfer has moved, and its memory; both may be left out. Returns its result.
// @retail 0x3c224d
HRESULT c_client::file_transfer_get_result(s_transfer *transfer, dword *size, void **data)
{
	if (size != 0)
		*size = transfer->done;
	if (data != 0)
		*data = transfer->data;
	return transfer->result;
}

// Clean-up of a transfer or connection that has memory of its own. The socket stays open.
// @retail 0x3c2271
void c_client::socket_transfer_free(s_socket_transfer *transfer)
{
	memory_free(transfer, k_tag_socket_transfer);
}

// How many bytes a transfer has moved, its flags and its buffers; each may be left out. Returns its result.
// @retail 0x3c2282
HRESULT c_client::socket_transfer_get_result(s_socket_transfer *transfer, dword *size, dword *flags, s_buffer **buffers)
{
	if (size != 0)
		*size = transfer->done;
	if (flags != 0)
		*flags = transfer->flags;
	if (buffers != 0)
		*buffers = transfer->buffers;
	return transfer->result;
}

// Looks whether the socket is connected: 0 while it is not, k_online_done, k_e_connect_failed, or the error of select. No event tells when
// the connection stands, so it sets the event each time: the task is called again at once.
// @retail 0x3c22b3
HRESULT c_client::socket_connect_run(s_socket_transfer *transfer)
{
	s_socket_set write, failed;
	s_wait wait = { 0, 0 };
	if (transfer->event != 0)
		SetEvent(transfer->event);
	write.count = 1;
	write.sockets[0] = transfer->socket;
	failed.count = 1;
	failed.sockets[0] = transfer->socket;
	transfer->result = 0;
	long count = select(1, 0, &write, &failed, &wait);
	if (count == SOCKET_ERROR)
		transfer->result = HRESULT_FROM_WIN32(WSAGetLastError());
	else if (count != 0)
	{
		transfer->result = k_online_done;
		if (failed.count != 0)
			transfer->result = k_e_connect_failed;
	}
	return transfer->result;
}

// Starts to connect, without waiting. Returns 0 or the error of the sockets.
// @retail 0x3c235c
HRESULT c_client::socket_connect_start(const s_socket_address *address, s_socket_transfer *transfer)
{
	HRESULT result = 0;
	dword on = 1;
	if (control_socket(transfer->socket, FIONBIO, &on) == SOCKET_ERROR)
		return HRESULT_FROM_WIN32(WSAGetLastError());
	if (connect_to(transfer->socket, address, sizeof(*address)) == SOCKET_ERROR)
	{
		dword error = WSAGetLastError();
		if (error != WSAEWOULDBLOCK)
			result = HRESULT_FROM_WIN32(error);
	}
	if (transfer->event != 0)
		SetEvent(transfer->event);
	return result;
}

// Fills in the task that connects a socket.
// @retail 0x3c23ea
void c_client::socket_connect_init(long socket, void *event, s_socket_transfer *transfer)
{
	memset(transfer, 0, sizeof(*transfer));
	transfer->result = 0;
	transfer->socket = socket;
	transfer->overlapped.event = event;
	task_init(transfer);
	transfer->event = event;
	transfer->run = &c_client::socket_connect_run;
	transfer->cleanup = &c_client::socket_transfer_free;
}

// Looks whether the transfer is done: 0 while it runs, k_online_done, or the error of the sockets.
// @retail 0x3c2429
HRESULT c_client::socket_transfer_run(s_socket_transfer *transfer)
{
	if (get_result(transfer->socket, &transfer->overlapped, &transfer->done, 0, &transfer->flags) == 0)
	{
		dword error = WSAGetLastError();
		if (error == ERROR_IO_PENDING || error == ERROR_IO_INCOMPLETE)
			transfer->result = 0;
		else
			transfer->result = HRESULT_FROM_WIN32(error);
	}
	else
		transfer->result = k_online_done;
	return transfer->result;
}

// Starts to send (`send` not 0) or receive. Returns 0 or the error of the sockets.
// @retail 0x3c248a
HRESULT c_client::socket_transfer_start(s_socket_transfer *transfer, long send)
{
	HRESULT result = 0;
	long status;
	if (send != 0)
		status = send_buffers(transfer->socket, transfer->buffers, transfer->count, &transfer->done, transfer->flags, &transfer->overlapped, 0);
	else
		status = receive_buffers(transfer->socket, transfer->buffers, transfer->count, &transfer->done, &transfer->flags, &transfer->overlapped, 0);
	if (status == SOCKET_ERROR)
	{
		dword error = WSAGetLastError();
		if (error != ERROR_IO_PENDING)
			result = HRESULT_FROM_WIN32(error);
	}
	return result;
}

// Fills in a transfer with `count` buffers. `event` is set when it ends.
// @retail 0x3c2507
void c_client::socket_transfer_init(long socket, s_buffer *buffers, dword count, dword flags, void *event, s_socket_transfer *transfer)
{
	memset(transfer, 0, sizeof(*transfer));
	transfer->result = 0;
	transfer->socket = socket;
	transfer->buffers = buffers;
	transfer->count = count;
	transfer->flags = flags;
	transfer->overlapped.event = event;
	task_init(transfer);
	transfer->event = event;
	transfer->run = &c_client::socket_transfer_run;
	transfer->cleanup = &c_client::socket_transfer_free;
}
