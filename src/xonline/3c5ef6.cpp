// Online library: the steps of the search for a home gateway, the frame of the simple service tasks, requests by datagram, and
// reading files from the storage server (as an installation, or into memory).
// @flags /O1 /Oi
#include "xonline_lib.h"
// @symbol _memmove 0x320890

#pragma pack(push, 4)


struct s_names                    // behind the installation
{
	char name[0x100];             // on the server
	char path[0x200];             // 0x100: of the folder on the disk
	s_file_request file_request;  // 0x300
};

struct s_storage_install : s_install   // 0x2a2fc bytes: with the two tasks behind it
{
	s_limit_task limit_task;
	s_names names;
};

#pragma pack(pop)

#pragma pack(push, 1)
struct s_file_head                // 0x94 bytes: in front of a file
{
	byte unknown_00[8];
	s_time created;               // 0x8
	byte unknown_10[9];
	byte field_19;                // 0x19
	long packing;                 // 0x1a: PACKING_..
	byte unknown_1e[0x86 - 0x1e];
	s_time written;               // 0x86
	byte unknown_8e[6];
};
#pragma pack(pop)

extern const char *g_online_gateway_ip_headers, *g_online_gateway_ppp_headers;

#define LAST_ERROR() HRESULT_FROM_WIN32(GetLastError())
#define ONLINE_DONE 0x1500f0             // the task is finished
#define ONLINE_NOT_STARTED 0x80150005    // the library is not started
#define ONLINE_BAD_REPLY 0x8015000a      // an answer that is cut off
#define GATEWAY_NOT_FOUND 0x80151917     // no gateway answered
#define GATEWAY_BAD_ANSWER 0x80151918
#define GATEWAY_NO_NETWORK 0x80151919    // sending or receiving failed
#define GATEWAY_PORT_TAKEN 0x8015191a    // another device has the port
#define STORAGE_BAD_TEXT 0x8015c008      // the name cannot be converted
#define STORAGE_WRONG_PACKING 0x8015c00e // the file is a cabinet but one block was expected, or the other way round
#define E_FAIL 0x80004005
#define E_OUTOFMEMORY 0x8007000e
#define E_BUFFER_TOO_SMALL 0x8007007a
#define E_CONNECTION_TIMED_OUT 0x8007274c           // the socket error WSAETIMEDOUT
#define HTTP_OK 200

#define AF_INET 2
#define SOCK_DGRAM 2
#define IPPROTO_UDP 17
#define SOL_SOCKET 0xffff
#define SOCKET_OPTION_4001 0x4001        // the network takes it only from this library, which shows the client as the value
#define INVALID_SOCKET -1
#define NEVER 0xffffffff                 // for a timer: stops it

// s_request.flags
#define REQUEST_FILLS_REPLY_BIT 8            // in the third byte: the first bytes of the content go to a buffer of their own
#define REQUEST_SHUT_DOWN_SENDING 0x100000
#define REQUEST_SIZE_UNKNOWN 0x800000    // until the answer tells it
#define GET_WITHOUT_HOST 0x1000000       // the caller gives these lines
#define GET_WITHOUT_TYPE 0x2000000
#define POST_HTTP_1_1 0x8000000
#define POST_WITHOUT_TYPE 0x10000000
#define REQUEST_SOCKET_OPTION 0x40000000
#define HEAD_READING 1                   // s_request.head

#define NO_SERVICE 0xffffffff
#define SERVICE_SIGNATURES 12
#define SERVICE_STORAGE 15

// s_gateway.state, and s_logon_task.router_state behind them
#define GATEWAY_OPEN_SOCKET 0
#define GATEWAY_SEARCH 1                 // waits for an answer to the search
#define GATEWAY_DESCRIPTION 2            // waits for the description of the gateway
#define GATEWAY_MAP_PORT 3               // waits for the reply to the request for a port
#define GATEWAY_OVER 99
#define ROUTER_SEARCHING 1
#define ROUTER_PORT_OPEN 2
#define ROUTER_FAILED 3
// s_service_task.state
#define SERVICE_TASK_SEND 0
#define SERVICE_TASK_WAIT 1
#define SERVICE_TASK_ANSWERED 2
#define SERVICE_TASK_DONE 3
// s_datagram.state
#define DATAGRAM_CLOSED 0
#define DATAGRAM_DELAY 1                 // waits as long as the limits of the method demand
#define DATAGRAM_SENDING 2
#define DATAGRAM_WAIT 3                  // for the answer
#define DATAGRAM_DONE 4

#define FACILITY_LIMITED 1               // whose storage; of this kind only 20 folders stay on the disk
#define FACILITY_TEAM 3                  // 4 is the title's, 5 a user's
#define LIMITED_FOLDERS 20
#define ACTION_READ 2                    // what the name of a file is made for
#define PACKING_CABINET 0
#define PACKING_BLOCK 1                  // one block of memory
#define PLACE_GIVEN 12                   // the installer gets the path of the folder
#define PACKAGE_PLAIN 0x1000000          // not encrypted; a server checks the signature
#define TEAMS_SIZE 0x54                  // of a user's teams, behind the name of a team's file

__forceinline HRESULT socket_error()
{
	dword error = function_3cd718();
	return HRESULT_FROM_WIN32(error);
}

// sends the text that asks for the port
__forceinline HRESULT ask_for_port(c_client *client, s_gateway *task)
{
	char text[0x100];
	s_request_options options;
	memset(&options, 0, sizeof(options));
	options.flags = REQUEST_SOCKET_OPTION | POST_WITHOUT_TYPE | POST_HTTP_1_1 | REQUEST_SIZE_UNKNOWN | REQUEST_SHUT_DOWN_SENDING;
	options.address.service = NO_SERVICE;
	options.address.address = task->address;
	options.address.port = task->control_port;
	memset(&task->request, 0, sizeof(task->request));
	int length = online_print(text, sizeof(text), "HOST: %u.%u.%u.%u:%u\r\n%s", task->address_bytes[0], task->address_bytes[1], task->address_bytes[2], task->address_bytes[3], task->control_port, task->is_ppp != 0 ? g_online_gateway_ppp_headers : g_online_gateway_ip_headers);
	return client->web_request_init(-1, -1, task->control_path, (byte *)task->buffer, sizeof(task->buffer), text, length, (const byte *)task->body, task->body_size, 5000, task->event, &task->request, &options, 0);
}

// Starts the request of a task for one page.
__forceinline HRESULT c_client::start_request(s_service_task *task, s_service_name *service, s_task *before)
{
	return web_request_init(service->service, task->request.method, service->path, (byte *)task->reply, task->reply_size, service->headers, service->headers_size, (const byte *)task->body, task->body_size, 180000, task->event, &task->request, 0, before);
}

// The steps: search (six times), read the description, ask for the port. A port that is taken is replaced by another one, five
// times.
// @retail 0x3c5ef6
HRESULT c_client::gateway_run(s_gateway *task)
{
	HRESULT result;
	dword size;
	s_large done;
	qword total;
	dword status;
	switch (task->state)
	{
	case GATEWAY_OPEN_SOCKET:
		task->socket = function_3cd188(AF_INET, SOCK_DGRAM, 0);
		if (task->socket == INVALID_SOCKET)
		{
			task->result = GATEWAY_NO_NETWORK;
			break;
		}
		function_3cd1b4(task->socket, SOL_SOCKET, SOCKET_OPTION_4001, this, 4);
		task->data.size = sizeof(task->buffer);
		task->data.data = (byte *)task->buffer;
		socket_transfer_init(task->socket, &task->data, 1, 0, task->event, &task->receive);
		result = gateway_send_search(task);
		if (FAILED(result))
		{
			task->result = result;
			break;
		}
		if (FAILED(socket_transfer_start(&task->receive, 0)))
		{
			task->result = GATEWAY_NO_NETWORK;
			goto done;
		}
		task->state = GATEWAY_SEARCH;
	case GATEWAY_SEARCH:
		result = task_continue(&task->receive);
		if (result == ONLINE_DONE)
		{
			task->received = 0;
			socket_transfer_get_result(&task->receive, &task->received, 0, 0);
			size = task->received;
			result = GATEWAY_BAD_ANSWER;
			if (size < sizeof(task->buffer))
			{
				task->buffer[size] = 0;
				result = gateway_read_search_answer(task);
			}
			if (result == GATEWAY_BAD_ANSWER)
			{
				if (SUCCEEDED(socket_transfer_start(&task->receive, 0)))
					break;
				task->result = GATEWAY_NO_NETWORK;
				goto done;
			}
			if (FAILED(result))
			{
				task->result = result;
				break;
			}
			{
				char text[0x80];
				s_request *request = &task->request;
				memset(request, 0, sizeof(*request));
				int length = online_print(text, sizeof(text), "HOST: %u.%u.%u.%u:%u\r\nACCEPT-LANGUAGE: en\r\n", task->address_bytes[0], task->address_bytes[1], task->address_bytes[2], task->address_bytes[3], task->description_port);
				request->buffer = (byte *)task->buffer;
				request->buffer_size = sizeof(task->buffer);
				task_init(request);
				request->event = task->event;
				request->address.service = NO_SERVICE;
				request->result = 0;
				request->server_result = 0;
				request->address.address = task->address;
				request->address.port = task->description_port;
				request->method = -1;
				request->delay = 0;
				request->flags = REQUEST_SOCKET_OPTION | GET_WITHOUT_HOST | GET_WITHOUT_TYPE | REQUEST_SIZE_UNKNOWN | REQUEST_SHUT_DOWN_SENDING;
				request->timeout = 5000;
				s_download_calls *stream = (s_download_calls *)&request->stream;
				stream->close = 0;
				stream->notify = 0;
				stream->before = 0;
				stream->block = 0;
				stream->after = 0;
				stream->answered = &c_client::web_download_check_answer;
				stream->full = (download_step)&c_client::web_request_no_callback;
				stream->more = &c_client::web_download_wants_more;
				s_large position;
				position.low = 0;
				position.high = 0;
				if (FAILED(web_download_get(task->description_path, text, length, 0, position.value, request)))
				{
bad:
					task->result = GATEWAY_BAD_ANSWER;
					break;
				}
			}
			task->state = GATEWAY_DESCRIPTION;
		}
		else if (FAILED(result))
			task->result = GATEWAY_NO_NETWORK;
		else if (function_3314b0() >= task->deadline)
		{
			task->tries++;
			if (task->tries >= 6)
			{
				task->result = GATEWAY_NOT_FOUND;
				break;
			}
			result = gateway_send_search(task);
			if (FAILED(result))
				task->result = result;
		}
		break;
	case GATEWAY_DESCRIPTION:
		result = task_continue(&task->request);
		if (result == ONLINE_DONE)
		{
			result = web_request_get_results(&task->request, 0, 0, (qword *)&done, &total, &status, 0);
			web_request_shut_down(&task->request);
			if (FAILED(result))
			goto bad;
			size = done.low;
			task->received = size;
			if (size >= sizeof(task->buffer))
			goto bad;
			task->buffer[size] = 0;
			if (status != HTTP_OK)
			goto bad;
			if (FAILED(gateway_read_description(task)))
			goto bad;
			task->tries = 0;
			gateway_write_request(task, task->outer_port);
			if (FAILED(ask_for_port(this, task)))
			goto bad;
			task->state = GATEWAY_MAP_PORT;
		}
		else if (FAILED(result))
		{
			web_request_shut_down(&task->request);
			task->result = GATEWAY_NO_NETWORK;
			goto done;
		}
		break;
	case GATEWAY_MAP_PORT:
		result = task_continue(&task->request);
		if (result == ONLINE_DONE || FAILED(result))
		{
			done.low = 0;
			web_request_get_results(&task->request, 0, 0, (qword *)&done, &total, &status, 0);
			web_request_shut_down(&task->request);
			size = done.low;
			task->received = size;
			if (size == 0 || size >= sizeof(task->buffer))
			goto bad;
			task->buffer[size] = 0;
			result = gateway_read_reply(task, status);
			if (result == GATEWAY_PORT_TAKEN)
			{
				task->tries++;
				if (task->tries > 5)
				goto bad;
				gateway_choose_port(task);
				gateway_write_request(task, task->outer_port);
				if (SUCCEEDED(ask_for_port(this, task)))
					break;
				goto bad;
			}
			else if (FAILED(result))
				goto bad;
			else
			{
				task->result = ONLINE_DONE;
				task->state = GATEWAY_OVER;
			}
		}
		break;
	}
done:
	if (task->result != 0)
	{
		if (task->result == ONLINE_DONE)
			current->router_state = ROUTER_PORT_OPEN;
		else
			current->router_state = ROUTER_FAILED;
		task->state = GATEWAY_OVER;
	}
	return task->result;
}

// Starts to open a port at the gateway with this address.
// @retail 0x3c6472
HRESULT c_client::gateway_start(dword address, word port, void *event, s_gateway *task)
{
	task_init(task);
	task->event = event;
	task->address = address;
	task->run = &c_client::gateway_run;
	task->cleanup = &c_client::gateway_close;
	task->port = port;
	task->outer_port = port;
	task->started = function_3314b0();
	task->result = 0;
	current->router_state = ROUTER_SEARCHING;
	gateway_run(task);
	return 0;
}

// Sets which method of the service the request counts as.
// @retail 0x3c64d5
void c_client::service_task_set_method(s_service_task *task, HRESULT method)
{
	task->request.method = method;
}

// Sends the request and waits for its answer. A task may have its own method for each step.
// @retail 0x3c64e3
HRESULT c_client::service_task_run(s_service_task *task)
{
	HRESULT result = 0;
	service_step step = task->steps[task->state];
	if (step != 0)
		result = (this->*step)(task);
	else
	{
		switch (task->state)
		{
		case SERVICE_TASK_SEND:
			result = start_request(task, task->service, task->before);
			if (result == 0)
				result = 0;
			task->state = SERVICE_TASK_WAIT;
			break;
		case SERVICE_TASK_WAIT:
			result = task_continue(&task->request);
			if (result == 0)
				break;
			task->state = SERVICE_TASK_ANSWERED;
			if (FAILED(result))
				break;
			result = 0;
			break;
		case SERVICE_TASK_ANSWERED:
			task->state = SERVICE_TASK_DONE;
		case SERVICE_TASK_DONE:
			result = task->result;
			if (SUCCEEDED(result))
				result = ONLINE_DONE;
			break;
		}
	}
	task->result = result;
	return result;
}

// Ends the request and frees the task.
// @retail 0x3c65ae
void c_client::service_task_close(s_service_task *task)
{
	if (task != 0)
	{
		dword tag = task->tag;
		web_request_shut_down(&task->request);
		if (task->close != 0)
			(this->*task->close)(task);
		if (tag != 0)
			memory_free(task, tag);
		else
			memory_free_untagged(task);
	}
}

// The answer and its size.
// @retail 0x3c65f4
HRESULT c_client::datagram_get_result(s_datagram *task, const void **data, dword *size)
{
	if (data != 0)
		*data = task->reply.data;
	if (size != 0)
		*size = task->size;
	return task->result;
}

// Fills in the head of a task. The caller adds body, reply and the tag of the memory.
// @retail 0x3c661e
void c_client::service_task_init(s_service_task *task, s_service_name *service, void *event)
{
	task_init(task);
	task->state = SERVICE_TASK_SEND;
	task->before = 0;
	task->run = &c_client::service_task_run;
	task->cleanup = (void (c_client::*)(s_service_task *))&c_client::service_task_close;
	task->event = event;
	task->service = service;
	task->request.method = service->method;
	if (event != 0)
		function_2d61cb(event);
}

// Sends a request as a datagram, after a delay if the limits of the method demand it. The caller may lend a socket for several
// requests.
// @retail 0x3c6669
HRESULT c_client::datagram_start(dword method, const void *body, dword size, void *reply, dword reply_size, long tries, dword timeout, void *event, s_datagram *task, const s_request_options *address, long *shared_socket)
{
	HRESULT result;
	void *own_event = 0;
	s_socket_address target;
	long socket;
	dword delay;
	task->body.size = size;
	task->body.data = (byte *)body;
	task->reply.size = reply_size;
	task->reply.data = (byte *)reply;
	task->tries = tries;
	task->timeout = timeout;
	web_request_get_address(&address->address, &target);
	if (event == 0)
	{
		own_event = CreateEventA(0, 0, 0, 0);
		if (own_event == 0)
		{
			result = LAST_ERROR();
			goto done;
		}
		event = own_event;
	}
	if (shared_socket != 0 && *shared_socket != INVALID_SOCKET)
		socket = *shared_socket;
	else
	{
		long made = function_3cd188(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
		socket = made;
		if (made == INVALID_SOCKET)
			{ result = socket_error(); goto failed; }
		if (address->flags & REQUEST_SOCKET_OPTION)
			function_3cd1b4(socket, SOL_SOCKET, SOCKET_OPTION_4001, this, 4);
		if (shared_socket != 0)
			*shared_socket = socket;
	}
	if (function_3cd1dd(socket, &target, sizeof(target)) != 0)
		{ result = socket_error(); goto failed; }
	socket_transfer_init(socket, &task->reply, 1, 0, event, &task->receive);
	socket_transfer_init(socket, &task->body, 1, 0, event, &task->send);
	result = socket_transfer_start(&task->receive, 0);
	if (FAILED(result))
		goto failed;
	task->service = address->address.service;
	task->method = method;
	result = web_request_begin_call(task->service, method, 0, size, &delay, &task->number);
	if (FAILED(result))
		goto failed;
	if (delay > 0)
	{
		task->time = function_3314b0() + delay;
		task->state = DATAGRAM_DELAY;
	}
	else
	{
		task->time = function_3314b0();
		result = socket_transfer_start(&task->send, 1);
		if (FAILED(result))
			goto failed;
		task->state = DATAGRAM_SENDING;
		delay = task->timeout;
	}
	task->socket = socket;
	task->own_event = own_event;
	function_3cf990(&task->timer, task->send.overlapped.event, delay);
	return 0;
failed:
	if (socket != INVALID_SOCKET && shared_socket == 0)
		function_3cd193(socket);
done:
	if (own_event != 0)
		CloseHandle(own_event);
	return result;
}

// Ends the request. On wish the socket is closed, else only its transfers are given up.
// @retail 0x3c6891
void c_client::datagram_close(s_datagram *task, long close)
{
	if (task->state != DATAGRAM_CLOSED)
	{
		web_request_end_call(task->service, task->method, task->number, 0, (long)task->state > DATAGRAM_DELAY);
		if (task->own_event != 0)
		{
			CloseHandle(task->own_event);
			task->own_event = 0;
		}
		function_3cf990(&task->timer, 0, NEVER);
		task->state = DATAGRAM_CLOSED;
	}
	if (task->socket != INVALID_SOCKET)
	{
		if (close)
		{
			function_3cd193(task->socket);
			task->socket = INVALID_SOCKET;
		}
		else
			function_3cd206(task->socket);
	}
}

// Waits for the answer and checks its head; without an answer the request is sent again after a time.
// @retail 0x3c690d
HRESULT c_client::datagram_run(s_datagram *task)
{
	HRESULT result;
	dword size = 0;
	switch (task->state)
	{
	case DATAGRAM_DELAY:
		if ((long)(function_3314b0() - task->time) <= 0)
			return 0;
		task->time = function_3314b0();
		result = socket_transfer_start(&task->send, 1);
		if (FAILED(result))
			break;
		function_3cf990(&task->timer, task->send.overlapped.event, task->timeout);
		task->state = DATAGRAM_SENDING;
		return 0;
	case DATAGRAM_SENDING:
		result = task_continue(&task->send);
		if (result != 0)
		{
			if (FAILED(result))
				break;
			task->state = DATAGRAM_WAIT;
		}
	case DATAGRAM_WAIT:
		result = task_continue(&task->receive);
		if (result != 0)
		{
			dword received;
			dword flags;
			s_buffer *buffers;
			if (FAILED(result))
				break;
			result = socket_transfer_get_result(&task->receive, &received, &flags, &buffers);
			if (FAILED(result))
				break;
			if (task->raw)
			{
				size = received;
				result = ONLINE_DONE;
			}
			else
			{
				byte space[0x140];
				long body;
				s_request *request = (s_request *)space;
				memset(space, 0, sizeof(space));
				request->buffer = buffers->data;
				request->address.service = task->service;
				request->method = task->method;
				request->head = HEAD_READING;
				result = web_request_read_head(request, received, &body);
				if (FAILED(result))
					break;
				if (body == 0)
				{
					result = ONLINE_BAD_REPLY;
					break;
				}
				size = request->used;
				result = request->server_result;
				if (FAILED(result))
					break;
				result = ONLINE_DONE;
			}
			break;
		}
		if (function_3314b0() - task->time > task->timeout)
		{
			if (task->tries == 0)
			{
				result = E_CONNECTION_TIMED_OUT;
				break;
			}
			task->tries--;
			task->time = function_3314b0();
			result = socket_transfer_start(&task->send, 1);
			if (FAILED(result))
				break;
			function_3cf990(&task->timer, task->send.overlapped.event, task->timeout);
			task->state = DATAGRAM_SENDING;
		}
		return 0;
	case DATAGRAM_DONE:
		return task->result;
	default:
		return E_FAIL;
	}
	task->state = DATAGRAM_DONE;
	task->result = result;
	task->size = size;
	return result;
}

// Runs before an installation: for storage of the first kind it removes the oldest folders until at most 20 are left.
// @retail 0x3c6ae3
HRESULT c_client::storage_limit_run(s_limit_task *task)
{
	switch (task->facility)
	{
	case FACILITY_LIMITED:
		HRESULT result = online_storage_remove_oldest(LIMITED_FOLDERS, 0);
		if (result == 1)
			return 0;
		if (FAILED(result))
			return result;
	}
	return ONLINE_DONE;
}

// Callback when the request of an installation is closed: cleans up the package.
// @retail 0x3c6b0b
void c_client::storage_download_close(s_install *task)
{
	package_close(task);
}

// Clean-up of the task that puts the request together: ends its two tasks.
// @retail 0x3c6b10
void c_client::storage_file_request_close(s_file_request *task)
{
	if (task->name_task != 0)
	{
		task_close(task->name_task);
		task->name_task = 0;
	}
	if (task->teams_task != 0)
	{
		task_close(task->teams_task);
		task->teams_task = 0;
	}
}

// Callback when the head of the answer is read: the file must be one block of memory, not a cabinet.
// @retail 0x3c6b41
HRESULT c_client::storage_check_block_head(s_request *request)
{
	if (request->reply_used == 0 || request->reply_used != request->reply_size || ((s_file_head *)request->reply)->packing != PACKING_BLOCK)
		return STORAGE_WRONG_PACKING;
	return 0;
}

// the time of a package that is on the disk already
// @retail 0x3c6b6f
void __stdcall online_storage_get_folder_time(dword facility, const char *path, s_time *out)
{
	char copy[0x100];
	s_file_attributes attributes;
	if (facility >= 3 && facility <= 5)
	{
		dword length = strlen(path);
		if (length <= sizeof(copy))
		{
			strcpy(copy, path);
			if (length != 0 && copy[length - 1] == '\\')
				copy[length - 1] = 0;
			void *signatures = XLoadContentSignaturesEx(0, copy);
			if (signatures != 0)
			{
				XCloseContentSignatures(signatures);
				if (GetFileAttributesExA(copy, 0, &attributes))
				{
					*out = attributes.written;
					return;
				}
			}
		}
	}
	out->low = 0;
	out->high = 0;
}

// Starts to bring a stored package into a folder. The server gets the time of the copy that is there already.
// @retail 0x3c6c13
HRESULT c_client::storage_download(long facility, dword user, const wchar *name, const char *folder, dword, void *event, s_install **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result;
	dword length;
	dword space;
	s_time time;
	s_storage_install *task = (s_storage_install *)memory_allocate_cleared(sizeof(s_storage_install), 0x204c);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto failed;
	}
	{
		s_limit_task *wait = &task->limit_task;
		task_init(wait);
		wait->event = event;
		wait->run = &c_client::storage_limit_run;
		wait->cleanup = 0;
		wait->facility = facility;
		result = package_init(task, 0, storage_title_id, 0, 0, PLACE_GIVEN, PACKAGE_PLAIN, 30000, (dword)wait, 0, event);
		if (FAILED(result))
			goto failed;
		task->download.close = (download_step)&c_client::storage_download_close;
		result = service_get_info(SERVICE_STORAGE, (s_service_info *)&task->address);
		if (FAILED(result))
			goto failed;
		s_names *names = (s_names *)(wait + 1);
		s_file_request *file_request = &names->file_request;
		char *path = names->path;
		length = WideCharToMultiByte(0, 0, name, wcslen(name) + 1, names->name, sizeof(names->name), 0, 0);
		if (length == 0)
			goto bad_name;
		task->package.id = (long)names->name;
		if (folder != 0)
			length = strlen(folder);
		else
			length = 0;
		if (length >= sizeof(names->path))
		{
bad_name:
			result = STORAGE_BAD_TEXT;
			goto failed;
		}
		if (folder != 0 && length != 0)
		{
			strcpy(path, folder);
			char *end = path + length;
			if (end[-1] != '\\')
				*(word *)end = '\\';
		}
		else
		{
			length = sizeof(names->path);
			result = storage_get_folder(facility, names->name, path, &length);
			if (FAILED(result))
				goto failed;
		}
		task->package.folder_path = path;
		strcpy((char *)task->package.output, path);
		strcat((char *)task->package.output, "cache.xcd");
		DeleteFileA((char *)task->package.output);
		online_storage_get_folder_time(facility, path, &time);
		result = storage_lookup_start(name, 0, 1, event, &file_request->name_task);
		if (FAILED(result))
			goto failed;
		length = sizeof(task->package.output);
		char *output = (char *)task->package.output;
		result = storage_write_name(facility, ACTION_READ, user, names->name, 0, 0, 0, 0, &time, 0, (byte *)output, &length);
		if (FAILED(result))
			goto failed;
		space = sizeof(task->package.output) - length;
		if (SUCCEEDED(storage_add_teams(facility, user, (char *)(task->package.output + length), &space, event, &file_request->teams_task)))
			length += space;
		task_init(file_request);
		space = sizeof(task->package.output) - length;
		file_request->event = event;
		file_request->user = user;
		file_request->body = output;
		file_request->run = &c_client::storage_file_request_run;
		file_request->cleanup = &c_client::storage_file_request_close;
		file_request->request = (s_request *)task;
		const char *url = "/stfd/readfile.ashx";
		file_request->url = url;
		file_request->size = length;
		file_request->space = space;
		task->file_request = file_request;
		s_large position;
		position.low = 0;
		position.high = 0;
		result = web_download_start(url, 0, 0, output, length, 0, position.value, task);
		if (FAILED(result))
			goto failed;
		task->flag_bytes[2] |= REQUEST_FILLS_REPLY_BIT;
		task->reply_used = 0;
		task->reply = (byte *)output;
		task->reply_size = sizeof(s_file_head);
		*out = task;
		goto done;
	}
failed:
	if (task->file_request != 0)
		task_close(task->file_request);
	memory_free_untagged(task);
done:
	return result;
}

// Starts to read a stored block into memory.
// @retail 0x3c6f4d
HRESULT c_client::storage_download_to_memory(long facility, dword user, const wchar *name, void *buffer, dword size, dword flags, void *event, s_file_task **out)
{
	long team = facility == FACILITY_TEAM;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result;
	char text[0x100];
	dword length = size + 0x510;
	if (team)
		length += TEAMS_SIZE;
	s_file_task *task = (s_file_task *)memory_allocate_cleared(length, 0x20a9);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	{
		s_memory_request *file_request = (s_memory_request *)&task->file_request;
		file_request->out = buffer;
		file_request->out_size = size;
		buffer = file_request->buffer;
		size += 0x1f4;
		char *body = (char *)buffer + size;
		result = service_get_info(SERVICE_STORAGE, (s_service_info *)&task->request.address);
		if (FAILED(result))
			goto failed;
		length = WideCharToMultiByte(0, 0, name, wcslen(name) + 1, text, sizeof(text), 0, 0);
		if (length == 0)
		{
			result = STORAGE_BAD_TEXT;
			goto failed;
		}
		length = 0x198;
		result = storage_write_name(facility, ACTION_READ, user, text, 0, 0, 0, 0, 0, 0, (byte *)body, &length);
		if (FAILED(result))
			goto failed;
		dword space = 0x198;
		if (team)
			space += TEAMS_SIZE;
		result = storage_block_start(facility, user, task, name, body, length, space, sizeof(s_file_head), "/stfd/readfile.ashx", (byte *)buffer, size, 0, 0, flags, 60000, event, file_request, &c_client::storage_file_request_run, &c_client::storage_block_close, &c_client::storage_check_block_head);
		if (FAILED(result))
		{
failed:
			memory_free_untagged(task);
		}
		else
			*out = task;
	}
done:
	return result;
}

// Copies what has arrived into the caller's memory; an error if the block is larger. Also gives its size and times.
// @retail 0x3c70c5
HRESULT c_client::storage_download_get_result(s_file_task *task, void **data, dword *size, dword *total, s_time *created, s_time *written)
{
	HRESULT result = 0;
	if (FAILED(task->request.result))
	{
		result = task->request.result;
		goto done;
	}
	if (task->request.reply_used >= task->request.reply_size)
	{
		s_file_head *head = (s_file_head *)task->request.reply;
		if (head->packing != PACKING_BLOCK)
		{
			result = STORAGE_WRONG_PACKING;
			goto done;
		}
		if (created != 0)
			*created = head->created;
		if (written != 0)
			*written = head->written;
	}
	else
	{
		if (created != 0)
		{
			created->low = 0;
			created->high = 0;
		}
		if (written != 0)
		{
			written->low = 0;
			written->high = 0;
		}
	}
	dword whole = (dword)task->request.total;
	dword copied = (dword)task->request.done;
	if (copied > task->file_request.out_size)
		copied = task->file_request.out_size;
	memcpy(task->file_request.out, task->request.buffer, copied);
	if (data != 0)
		*data = task->file_request.out;
	if (size != 0)
		*size = copied;
	if (total != 0)
		*total = whole;
	result = whole > copied ? E_BUFFER_TOO_SMALL : result;
done:
	return result;
}

// Head of a package that is not encrypted: keeps it and asks a server whether its signature is good.
// @retail 0x3c71b6
HRESULT c_client::package_check_plain_head(s_install *task, const byte *data)
{
	HRESULT result;
	s_sha sha;
	if (task->reply_used != 0 && task->reply != 0)
	{
		s_file_head *head = (s_file_head *)task->reply;
		if (task->reply_used != task->reply_size || head->packing != PACKING_CABINET || head->field_19 != 0)
		{
			result = STORAGE_WRONG_PACKING;
			goto done;
		}
	}
	{
		s_signature_check *check = &task->package.check;
		function_2d6f90(&sha);
		function_2d6f8a(&sha, data, 0x7c);
		function_2d6f84(&sha, check->digest);
		memcpy(check->signature, data + 0x80, sizeof(check->signature));
	}
	result = web_request_init(SERVICE_SIGNATURES, 1, "/xsig/VerifySignature.ashx", task->package.check_reply, 0x817d, 0, 0, (const byte *)&task->package.check, sizeof(task->package.check), 10000, task->event, &task->request, 0, 0);
	if (FAILED(result))
		goto done;
	result = package_check_head(&(task->package.head = *(const s_cabinet *)data));
	if (FAILED(result))
		goto done;
	return 0;
done:
	return result;
}
