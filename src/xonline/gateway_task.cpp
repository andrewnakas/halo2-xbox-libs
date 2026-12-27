// Online library: the home gateway, that is the router in the house of the player: the task that searches for it and has it forward a port
// to this console, with the public protocol UPnP. Begin with gateway_start; from then on gateway_run does the work, and
// gateway_get_port has the result. The logon starts the task and waits for its end, but goes on whatever the result is.
// The texts are written and read in gateway_text.cpp. This file must not see the functions of that one: the compiler would make other code.
// @flags /O1 /Oi
#include "xonline_lib.h"

// s_gateway.state
#define GATEWAY_OPEN_SOCKET 0
#define GATEWAY_SEARCH 1                 // waits for an answer to the search
#define GATEWAY_DESCRIPTION 2            // waits for the description of the gateway
#define GATEWAY_MAP_PORT 3               // waits for the reply to the request for a port
#define GATEWAY_OVER 99

#define SEARCH_TRIES 6                   // a second each
#define PORT_TRIES 5                     // other ports, when the first is taken
#define GATEWAY_TIMEOUT 5000             // ms, for each state of a request to the gateway

// s_logon_task.router_state
#define ROUTER_SEARCHING 1
#define ROUTER_PORT_OPEN 2
#define ROUTER_FAILED 3

extern const char *g_online_gateway_ip_headers, *g_online_gateway_ppp_headers;

// Sends the text that asks for the port. Results as web_request_init.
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
	return client->web_request_init(NO_SERVICE, -1, task->control_path, (byte *)task->buffer, sizeof(task->buffer), text, length, (const byte *)task->body, task->body_size, GATEWAY_TIMEOUT, task->event, &task->request, &options, 0);
}

// Run: searches (six times, once a second), reads the description of the gateway, asks for the port. A port that is taken is replaced by
// another one, five times. Returns 0 while it goes on, then ONLINE_DONE, GATEWAY_NOT_FOUND if nobody answered, GATEWAY_NO_NETWORK if a
// socket failed, or GATEWAY_BAD_ANSWER for everything else. The result also goes into the state of the router in the logon task.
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
		task->socket = ::socket(AF_INET, SOCK_DGRAM, 0);
		if (task->socket == INVALID_SOCKET)
		{
			task->result = GATEWAY_NO_NETWORK;
			break;
		}
		setsockopt(task->socket, SOL_SOCKET, SOCKET_OPTION_4001, this, 4);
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
		// goes on with the next state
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
				// from another device, perhaps: waits for the next answer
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
				request->timeout = GATEWAY_TIMEOUT;
				s_download_calls *calls = &request->download;
				calls->close = 0;
				calls->notify = 0;
				calls->before = 0;
				calls->block = 0;
				calls->after = 0;
				calls->answered = &c_client::web_download_check_answer;
				calls->full = (download_step)&c_client::web_request_no_callback;    // never: the description has to fit into the buffer
				calls->more = &c_client::web_download_wants_more;
				s_large position;
				position.low = 0;
				position.high = 0;
				if (FAILED(web_download_get(task->description_path, text, length, 0, position.value, request)))
				{
bad:                                   // the later states jump here, too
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
			if (task->tries >= SEARCH_TRIES)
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
				if (task->tries > PORT_TRIES)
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

// Starts to search for the gateway with this address (in network order) and to have it forward `port` to the same port of this console. The
// caller has cleared the task. Always returns 0; what goes wrong comes back from the run.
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
