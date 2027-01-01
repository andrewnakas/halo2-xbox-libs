// Online library: the home router, which connects the player's own network to the internet: the task that searches for it and has it forward
// a port to this console, with the public protocol UPnP. Begin with router_start; from then on router_run does the work, and
// router_get_port has the result. The logon starts the task and waits for its end, but goes on whatever the result is.
// The texts are written and read in router_text.cpp. This file must not see the functions of that one: the compiler would make other code.
// @flags /O1 /Oi
#include "xonline_lib.h"

// s_router_task.state
#define k_router_task_open_socket 0
#define k_router_task_search 1             // waits for an answer to the search
#define k_router_task_description 2        // waits for the description of the router
#define k_router_task_map_port 3           // waits for the reply to the request for a port
#define k_router_task_over 99

#define k_search_tries 6                   // at most, with deadlines a second apart
#define k_port_tries 5                     // other ports, when the first is taken
#define k_router_timeout 5000              // ms, for each state of a request to the router

// s_logon_task.router_state: whether the home router forwards our port
#define k_port_searching 1
#define k_port_forwarded 2
#define k_port_not_forwarded 3             // the router refuses, or none has answered

// The rest of the head of the request that asks a home router for a port, by the kind of its connection.
extern const char *g_online_router_ip_headers, *g_online_router_ppp_headers;

// Writes the text that asks for the port, task->outer_port, and sends it. Results as web_request_init.
__forceinline HRESULT ask_for_port(c_client *client, s_router_task *task)
{
	char headers[0x100];
	s_request_options options;
	client->router_write_request(task, task->outer_port);
	memset(&options, 0, sizeof(options));
	options.flags = k_request_plain_socket | k_post_without_type | k_post_http_1_1 | k_request_size_unknown | k_request_shut_down_sending;
	options.address.service = k_no_service;
	options.address.address = task->address;
	options.address.port = task->control_port;
	memset(&task->request, 0, sizeof(task->request));
	int length = online_print(headers, sizeof(headers), "HOST: %u.%u.%u.%u:%u\r\n%s", task->address_bytes[0], task->address_bytes[1],
		task->address_bytes[2], task->address_bytes[3], task->control_port, task->is_ppp != 0 ? g_online_router_ppp_headers
		: g_online_router_ip_headers);
	return client->web_request_init(k_no_service, k_no_method, task->control_path, (byte *)task->buffer, sizeof(task->buffer), headers, length,
		(const byte *)task->body, task->body_size, k_router_timeout, task->event, &task->request, &options, 0);
}

// Starts to get the description of the router. Results as web_download_get.
__forceinline HRESULT ask_for_description(c_client *client, s_router_task *task)
{
	char headers[0x80];
	s_request *request = &task->request;
	memset(request, 0, sizeof(*request));
	int length = online_print(headers, sizeof(headers), "HOST: %u.%u.%u.%u:%u\r\nACCEPT-LANGUAGE: en\r\n", task->address_bytes[0],
		task->address_bytes[1], task->address_bytes[2], task->address_bytes[3], task->description_port);
	request->buffer = (byte *)task->buffer;
	request->buffer_size = sizeof(task->buffer);
	client->task_init(request);
	request->event = task->event;
	request->address.service = k_no_service;
	request->result = 0;
	request->server_result = 0;
	request->address.address = task->address;
	request->address.port = task->description_port;
	request->method = k_no_method;
	request->delay = 0;
	request->flags = k_request_plain_socket | k_get_without_host | k_get_without_type | k_request_size_unknown | k_request_shut_down_sending;
	request->timeout = k_router_timeout;
	s_download_calls *calls = &request->download;
	calls->close = 0;
	calls->notify = 0;
	calls->before = 0;
	calls->block = 0;
	calls->after = 0;
	calls->answered = &c_client::web_download_check_answer;
	calls->full = (download_step)&c_client::web_request_no_callback;    // always no: the whole description has to fit into the buffer
	calls->more = &c_client::web_download_wants_more;
	s_large position;
	position.low = 0;
	position.high = 0;
	return client->web_download_get(task->description_path, headers, length, 0, position.value, request);
}

// Searches (up to six times, once a second), reads the description of the router, asks for the port (run function of the task). A port that is
// taken is replaced by another one, up to five times. Whether there is a port also goes into the state of the router in the logon task.
//
// Returns 0 while it goes on, then k_online_done or one of three errors. The search gives k_router_error_not_found on reaching its last
// deadline. A search socket error or a failed description transfer gives k_router_error_no_network. Other failures, including a
// failure to start that transfer or to obtain a port, give k_router_error_bad_answer.
// @retail 0x3c5ef6
HRESULT c_client::router_run(s_router_task *task)
{
	HRESULT result;
	dword size;
	s_large done;
	qword total;
	dword status;
	switch (task->state)
	{
	case k_router_task_open_socket:
		// opens a socket for datagrams, sends the first search, and is ready to receive
		task->socket = ::socket(AF_INET, SOCK_DGRAM, 0);
		if (task->socket == INVALID_SOCKET)
		{
			task->result = k_router_error_no_network;
			break;
		}
		setsockopt(task->socket, SOL_SOCKET, k_option_plain, this, k_option_plain_size);
		task->data.size = sizeof(task->buffer);
		task->data.data = (byte *)task->buffer;
		socket_transfer_init(task->socket, &task->data, 1, 0, task->event, &task->receive);
		result = router_send_search(task);
		if (FAILED(result))
		{
			task->result = result;
			break;
		}
		if (FAILED(socket_transfer_start(&task->receive, k_socket_receive)))
		{
			task->result = k_router_error_no_network;
			goto done;
		}
		task->state = k_router_task_search;
		// falls through to the next case
	case k_router_task_search:
		// waits for an answer from a router and asks it for its description; a second without one: searches again
		result = task_continue(&task->receive);
		if (result == k_online_done)
		{
			task->received = 0;
			socket_transfer_get_result(&task->receive, &task->received, 0, 0);
			size = task->received;
			result = k_router_error_bad_answer;
			if (size < sizeof(task->buffer))
			{
				task->buffer[size] = 0;
				result = router_read_search_answer(task);
			}
			if (result == k_router_error_bad_answer)
			{
				// from another device, perhaps: waits for the next answer
				if (SUCCEEDED(socket_transfer_start(&task->receive, k_socket_receive)))
					break;
				task->result = k_router_error_no_network;
				goto done;
			}
			if (FAILED(result))                 // as in the original this is never true: router_read_search_answer has no other error
			{
				task->result = result;
				break;
			}
			if (FAILED(ask_for_description(this, task)))
			{
bad:                                   // the later states jump here, too
				task->result = k_router_error_bad_answer;
				break;
			}
			task->state = k_router_task_description;
		}
		else if (FAILED(result))
			task->result = k_router_error_no_network;
		else if (GetTickCount() >= task->deadline)
		{
			task->tries++;
			if (task->tries >= k_search_tries)
			{
				task->result = k_router_error_not_found;
				break;
			}
			result = router_send_search(task);
			if (FAILED(result))
				task->result = result;
		}
		break;
	case k_router_task_description:
		// reads in the description where requests go, and sends the one for the port
		result = task_continue(&task->request);
		if (result == k_online_done)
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
			if (status != k_http_ok)
				goto bad;
			if (FAILED(router_read_description(task)))
				goto bad;
			task->tries = 0;
			if (FAILED(ask_for_port(this, task)))
				goto bad;
			task->state = k_router_task_map_port;
		}
		else if (FAILED(result))
		{
			web_request_shut_down(&task->request);
			task->result = k_router_error_no_network;
			goto done;
		}
		break;
	case k_router_task_map_port:
		// reads the reply. If another device has the port, asks for the one that router_choose_port gives
		result = task_continue(&task->request);
		if (result == k_online_done || FAILED(result))
		{
			done.low = 0;
			web_request_get_results(&task->request, 0, 0, (qword *)&done, &total, &status, 0);
			web_request_shut_down(&task->request);
			size = done.low;
			task->received = size;
			if (size == 0 || size >= sizeof(task->buffer))
				goto bad;
			task->buffer[size] = 0;
			result = router_read_reply(task, status);
			if (result == k_router_error_port_taken)
			{
				task->tries++;
				if (task->tries > k_port_tries)
					goto bad;
				router_choose_port(task);
				if (SUCCEEDED(ask_for_port(this, task)))
					break;
				goto bad;
			}
			else if (FAILED(result))
				goto bad;
			else
			{
				task->result = k_online_done;
				task->state = k_router_task_over;
			}
		}
		break;
	}
done:               // Network errors also reach this exit. Only a nonzero result settles the port status.
	if (task->result != 0)
	{
		if (task->result == k_online_done)
			current->router_state = k_port_forwarded;
		else
			current->router_state = k_port_not_forwarded;
		task->state = k_router_task_over;
	}
	return task->result;
}

// Starts to search for the router with this address (in network order) and to have it forward `port` to the same port of this console. The
// caller has cleared the task. Always returns 0; what goes wrong comes back from the run.
// @retail 0x3c6472
HRESULT c_client::router_start(dword address, word port, void *event, s_router_task *task)
{
	task_init(task);
	task->event = event;
	task->address = address;
	task->run = &c_client::router_run;
	task->cleanup = &c_client::router_close;
	task->port = port;
	task->outer_port = port;
	task->started = GetTickCount();
	task->result = 0;
	current->router_state = k_port_searching;
	router_run(task);
	return 0;
}
