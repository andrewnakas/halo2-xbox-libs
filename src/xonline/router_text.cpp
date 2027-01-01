// Online library: the home router (UPnP): the texts of the search, the description and the request for a port, with a small XML
// reader. router_task.cpp calls them in this order:
//   router_send_search         asks all devices of the home network for one that connects to the internet
//   router_read_search_answer  finds in the answer where the description of the router is
//   router_read_description    finds in the description where the router takes requests
//   router_write_request       the text that asks for a port; router_choose_port gives another one if it is taken
//   router_read_reply          whether the port is open now
// Those that read an answer change the text in the buffer of the task. A text that does not fit there with a zero after it is
// k_router_error_bad_answer.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"
#pragma intrinsic(_byteswap_ushort)

extern "C"
{
	int strcmp(const char *, const char *);
	char *__cdecl strtok(char *, const char *);
}

#define k_header_count 22              // s_headers.values: places in g_online_router_header_names
#define k_header_cache_control 0
#define k_header_ext 2
#define k_header_location 3
#define k_header_server 4
#define k_header_search_target 5       // ST
#define k_header_service_name 6        // USN
#define k_upnp_conflict_in_mapping_entry 718
#define k_net_port_80 0x5000               // ports in the byte order of the network
#define k_net_port_1900 0x6c07
#define k_ip_service "urn:schemas-upnp-org:service:WANIPConnection:1"
#define k_ppp_service "urn:schemas-upnp-org:service:WANPPPConnection:1"
#define k_no_address 0xffffffff            // inet_addr: the text is no address, but a name perhaps

#define k_most_attributes 5                // of an XML element
#define k_most_depth 15                    // of elements inside each other
#define k_most_children 10                 // that are kept of the element with the wanted path

#define k_search_interval 1000             // ms, between two searches for a router

// Other ports to ask for: k_first_other_port and the next k_other_ports - 1
#define k_first_other_port 5000
#define k_other_ports 43391

#pragma pack(push, 4)
struct s_headers                  // the fields of an answer, in the order of the table of their names
{
	char *values[k_header_count];
	char *rest;                   // 0x58: the text after the last line that was read
};
CHECK_SIZE(s_headers, 0x5c);

struct s_element                  // 0x34 bytes: an element of the document
{
	char *name;
	char *attribute_names[k_most_attributes];  // 0x4
	char *attribute_values[k_most_attributes]; // 0x18
	dword attribute_count;        // 0x2c
	char *text;                   // 0x30
};
CHECK_SIZE(s_element, 0x34);

struct s_search                   // what is looked for: a path of names, and room for the elements below it
{
	const char *const *path;
	dword depth;                  // 0x4: of the path
	s_element *elements;          // 0x8
	dword size;                   // 0xc: room in elements
	dword count;                  // 0x10
	long found;                   // 0x14
};
CHECK_SIZE(s_search, 0x18);

struct s_answer                   // 0x20c bytes: what the text says
{
	dword status;                 // of HTTP
	long is_description;          // 0x4: the description of the router is read, not the reply to our request
	char url[0x200];              // 0x8: where the service takes requests
	HRESULT result;               // 0x208
};
CHECK_SIZE(s_answer, 0x20c);
#pragma pack(pop)

extern const char *const g_online_router_header_names[k_header_count];
// The elements that lead to a service in the description of a router, to the reply to a request, and to its error.
extern const char *const g_online_router_service_path[8];
extern const char *const g_online_router_reply_path[3];
extern const char *const g_online_router_error_path[5];

// Takes blanks and tabs from both ends of a text. An empty one stays as it is. As in the original it is not tested here whether a text is
// all blanks.
// @retail 0x3c4f59
void __stdcall online_router_trim(char **text)
{
	if (**text != 0)
	{
		char *start = *text;
		char *end = start + strlen(*text) - 1;
		while (*start == ' ' || *start == '\t')
			start++;
		*text = start;
		while (*end == ' ' || *end == '\t')
			end--;
		end[1] = 0;
	}
}

// Splits the head of an answer into its lines and keeps the values of the 22 known fields; the first of each name counts. A line that
// begins with a blank or a tab goes on with the line before, if that has a carriage return at its end. Ends at the empty line, if that has one,
// or at the end of the text. The caller has cleared `headers`.
// @retail 0x3c4fa1
void __stdcall online_router_read_headers(char *text, s_headers *headers)
{
	char *at = text;
	char *start = at;
	char *line;
	for (;;)
	{
		// a line, without its end
		line = start;
		for (; *at != '\n'; at++)
			if (*at == 0)
				return;
		headers->rest = at + 1;
		if (at > text + 1 && at[-1] == '\r')
		{
			at[-1] = 0;
			if (strlen(line) == 0)
				return;
		}
		else
			*at = 0;
		// one that goes on with the line before: blanks take the place of the end between them, so that both are one text again
		if ((*line == ' ' || *line == '\t') && line >= text + 2 && line[-2] == 0 && line[-1] == '\n')
		{
			line[-2] = ' ';
			line[-1] = ' ';
		}
		// the name in front of the colon, the value behind it
		char *colon = strchr(line, ':');
		if (colon != 0)
		{
			*colon = 0;
			online_router_trim(&line);
			for (long i = 0; i < k_header_count; i++)
			{
				if (_stricmp(g_online_router_header_names[i], line) == 0)
				{
					if (headers->values[i] == 0)
					{
						line = colon + 1;
						online_router_trim(&line);
						headers->values[i] = line;
					}
					break;
				}
			}
		}
		start = ++at;
	}
}

// Gives the result of the task (0 while it runs), and the port that the router has opened, or 0.
// @retail 0x3c5081
HRESULT c_client::router_get_port(s_router_task *task, word *port)
{
	*port = task->result == k_online_done ? task->outer_port : 0;
	return task->result;
}

// Keeps the address for requests of a service in the description, if it is a connection to the internet over IP or PPP; it must have a type, an
// id and that address. router_read_xml calls this at the end of each service. For the right one search->found becomes 1 and *inside 0, which
// ends the reading.
// @retail 0x3c50a3
void c_client::router_take_service(s_search *search, s_answer *answer, s_element *unused_elements, long *inside)
{
	char *type = 0;
	char *id = 0;
	char *url = 0;
	for (dword i = 0; i < search->count; i++)
	{
		s_element *element = &search->elements[i];
		if (_stricmp(element->name, "serviceType") == 0)
		{
			if (type == 0)
				type = element->text;
		}
		else if (_stricmp(element->name, "serviceId") == 0)
		{
			if (id == 0)
				id = element->text;
		}
		else if (_stricmp(element->name, "controlURL") == 0)
		{
			if (url == 0)
				url = element->text;
		}
	}
	if (type != 0 && id != 0 && url != 0)
	{
		if (_stricmp(type, k_ip_service) != 0)
		{
			if (_stricmp(type, k_ppp_service) != 0)
				return;
			current->router_task_memory->is_ppp = 1;
		}
		search->found = 1;
		*inside = 0;
		strncpy(answer->url, url, sizeof(answer->url) - 1);
	}
}

// Splits the attributes of an XML element into names and values, at most `most` of them. A name without a value gets an empty text. It goes
// through the text once: `start` is where the name or the value begins that is being read, and each one gets a zero at its end.
// @retail 0x3c51a6
void c_client::router_split_attributes(char *text, char **names, char **values, dword most, dword *count)
{
	long in_value = 0;
	long in_quotes = 0;
	long empty = 0;
	*count = 0;
	char *start = text;
	char *at = text;
	char *end = text + strlen(text);
	if (text == end)
		return;
	for (; at <= end; at++)   // Split the text in place through its final zero or until the last slot fills.
	{
		switch (*at)
		{
		case '=':                          // the name ends, the value begins
			if (!in_quotes && !in_value)
			{
				*at = 0;
				names[*count] = start;
				start = at + 1;
				in_value = 1;
			}
			break;
		case '"':                          // around a value, unless there is a backslash in front of it
			if (at != text && at[-1] == '\\')
				break;
			if (in_quotes)
			{
				in_quotes = 0;
				*at = 0;
			}
			else
			{
				in_quotes = 1;
				if (at == start)
					start++;
			}
			break;
		case 0:
		case '\t':
		case '\n':
		case '\r':
		case ' ':
			// a blank outside of quotes, or the end of the text: the attribute ends. Of several blanks only the first one ends something
			if (in_quotes && *at != 0)
				break;
			*at = 0;
			if (in_value)
			{
				values[*count] = start;
				in_value = 0;
			}
			else if (at == start)
				empty = 1;
			else    // A name without an equals sign gets the empty string at the separator as its value.
			{
				names[*count] = start;
				values[*count] = at;
			}
			start = at + 1;
			if (empty)
				empty = 0;
			else
			{
				(*count)++;
				if (*count >= most)
					at = end;
			}
			break;
		}
	}
}

// Compares `name` with the prefixes that one element declares ("xmlns:" and the prefix). After the one that fits, `rest` is what remains of
// the name, and the search ends at `done`.
#define k_xmlns_length 6                       // of "xmlns:"
#define LOOK_FOR_PREFIX(element) \
	for (i = 0; i < (element).attribute_count; i++) \
	{ \
		dword length = strlen((element).attribute_names[i]); \
		if (length >= k_xmlns_length + 1 && _strnicmp((element).attribute_names[i], "xmlns:", k_xmlns_length) == 0) \
		{ \
			length -= k_xmlns_length; \
			if ((value_length = strlen((element).attribute_values[i])) != 0 \
				&& _strnicmp(name, (element).attribute_names[i] + k_xmlns_length, length) == 0) \
			{ \
				rest = name + length; \
				if (*rest == ':') \
					rest++; \
				goto done; \
			} \
		} \
	}

// Returns the part of an XML name after its namespace prefix, if the element or one around it declares that prefix; else the whole name.
// `elements` are the `count` elements around it, the outermost first; `element` may be 0. As in the original the colon is not needed: a
// name that only begins with the letters of a prefix loses them, too, so that an element may not be found if there are two prefixes like s
// and soap, of which one begins with the other.
// @retail 0x3c52c1
char *c_client::router_skip_prefix(char *name, s_element *elements, s_element *element, dword count)
{
	char *rest;
	dword i;
	dword value_length;
	if (element != 0)
	{
		LOOK_FOR_PREFIX(*element)
	}
	for (dword n = count; n > 0; )
	{
		n--;
		LOOK_FOR_PREFIX(elements[n])
	}
	rest = name;
done:
	return rest;
}

// Returns 1 if an XML name is the wanted one, with or without a namespace prefix, else 0. Upper and lower case are the same.
// @retail 0x3c542e
long c_client::router_name_is(char *name, const char *wanted, s_element *elements, s_element *element, dword count)
{
	if (_stricmp(name, wanted) == 0)
		return 1;
	char *rest = router_skip_prefix(name, elements, element, count);
	if (rest > name)
		return _stricmp(rest, wanted) == 0;
	return 0;
}

// Takes a link apart: address, port and path. The port is 80 if there is none after the host. A link that is only a path, from a '/' on, means
// the server that it came from: `address` and `port` (in network order). *path points into the link; with a port it begins after its digits.
// Returns k_router_error_bad_answer if it is neither a link of HTTP nor a path, or if the address of the host is 0. A host with a name is not
// looked up: its address is then k_no_address.
// @retail 0x3c5479
HRESULT c_client::router_split_url(char *url, const dword *address, word port, s_socket_address *out, char **path)
{
	HRESULT result;
	char *at;
	char *host;
	char saved;
	long host_ended = 0;
	long same_server = 0;
	memset(out, 0, sizeof(*out));
	out->family = AF_INET;
	out->port = k_net_port_80;
	*path = 0;
	// where does the host begin?
	if (_strnicmp(url, "http://", 7) == 0)
	{
		host = url + 7;
		at = host + 1;
	}
	else if (*url == '/')
	{
		host = url;
		at = url;
		same_server = 1;
	}
	else
	{
		result = k_router_error_bad_answer;
		goto done;
	}
	// its end, with the port if there is a colon; after it comes the path
	for (; *at != 0; at++)
	{
		if (*at == '/' || *at == '?' || *at == '=' || *at == '#')
			break;
		if (*at == ':')
		{
			char *end = at + 1;
			while (*end >= '0' && *end <= '9')
				end++;
			saved = *end;
			*end = 0;
			out->port = _byteswap_ushort((word)atoi(at + 1));
			*end = saved;
			*path = end;
			break;
		}
	}
	if (*path == 0)
		*path = at;
	// Use the server's address for a path. For a full URL, let inet_addr read the host.
	if (same_server)
	{
		out->address = *address;
		out->port = port;
	}
	else
	{
		saved = *at;
		*at = 0;
		host_ended = 1;
		out->address = inet_addr(host);
		if (out->address == 0)
		{
			result = k_router_error_bad_answer;
			goto done;
		}
	}
	result = 0;
done:               // Even a failed address conversion must put back the character after the host.
	if (host_ended)
		*at = saved;
	return result;
}

// The text of a search for one service: a request of HTTP that goes to all devices at once.
#define SEARCH_FOR(service) "M-SEARCH * HTTP/1.1\r\nHost:239.255.255.250:1900\r\nST:" service "\r\nMan:\"ssdp:discover\"\r\nMX:2\r\n\r\n"

// Sends one of the texts to all devices. Returns the result of the socket.
__forceinline long send_text(s_router_task *task, const char *text, s_buffer *buffer, dword *sent, s_socket_address *address)
{
	task->body_size = strlen(text);
	buffer->size = task->body_size;
	buffer->data = (byte *)text;
	return send_to(task->socket, buffer, 1, sent, 0, address, sizeof(*address), &task->overlapped, 0);
}

// Sends the two multicast searches, for an IP and for a PPP connection, and sets the time for the next search: one second later for each
// try. Returns 0, or k_router_error_no_network if they cannot be sent.
// @retail 0x3c558b
HRESULT c_client::router_send_search(s_router_task *task)
{
	HRESULT result = 0;
	s_socket_address address;
	s_buffer buffer;
	dword sent;
	const char *text;
	address.family = AF_INET;
	address.address = inet_addr("239.255.255.250");
	address.port = k_net_port_1900;
	task->overlapped.event = task->event;
	text = SEARCH_FOR(k_ip_service);
	if (send_text(task, text, &buffer, &sent, &address) == SOCKET_ERROR)
	{
		result = k_router_error_no_network;
		goto done;
	}
	text = SEARCH_FOR(k_ppp_service);
	if (send_text(task, text, &buffer, &sent, &address) == SOCKET_ERROR)
	{
		result = k_router_error_no_network;
		goto done;
	}
	task->deadline = (task->tries + 1) * k_search_interval + task->started;
	{
		dword now = GetTickCount();
		network_set_timer(&task->timer, task->event, now < task->deadline ? task->deadline - now : 1);
	}
done:
	return result;
}

// Checks an answer to the search and keeps port and path of the description. It must point to the router itself, or to a host that is given
// by a name; the name is not looked up, and the description is asked for at the router anyway. Returns 0 or k_router_error_bad_answer.
// @retail 0x3c568b
HRESULT c_client::router_read_search_answer(s_router_task *task)
{
	char *text = task->buffer;
	char *token;
	char *path;
	s_headers headers;
	s_socket_address address;
	if ((long)task->received >= (long)sizeof(task->buffer))
		return k_router_error_bad_answer;
	text[task->received] = 0;
	// the first line has to be HTTP/1.1 200 OK, or the same with 1.0
	token = strtok(text, " \t\n");
	if (token == 0)
		return k_router_error_bad_answer;
	if (_stricmp(token, "HTTP/1.1") != 0 && _stricmp(token, "HTTP/1.0") != 0)
		return k_router_error_bad_answer;
	token = strtok(0, " ");
	if (token == 0)
		return k_router_error_bad_answer;
	if (_stricmp(token, "200") != 0)
		return k_router_error_bad_answer;
	token = strtok(0, " \t\r");
	if (token == 0)
		return k_router_error_bad_answer;
	if (_stricmp(token, "OK") != 0)
		return k_router_error_bad_answer;
	// then the fields: six of them have to be there, and the service must be one of the two
	memset(&headers, 0, sizeof(headers));
	online_router_read_headers(token + strlen(token) + 2, &headers);
	if (headers.values[k_header_cache_control] == 0 || headers.values[k_header_ext] == 0 || headers.values[k_header_location] == 0
		|| headers.values[k_header_server] == 0 || headers.values[k_header_search_target] == 0 || headers.values[k_header_service_name] == 0)
		return k_router_error_bad_answer;
	if (_stricmp(headers.values[k_header_search_target], k_ip_service) != 0 && _stricmp(headers.values[k_header_search_target], k_ppp_service) != 0)
		return k_router_error_bad_answer;
	// where the description is
	HRESULT result = router_split_url(headers.values[k_header_location], &task->address, k_net_port_80, &address, &path);
	if (FAILED(result))
		return result;
	if (address.address != k_no_address && address.address != task->address)
		return k_router_error_bad_answer;
	if (address.port == 0)
		return k_router_error_bad_answer;
	if (strlen(path) >= sizeof(task->description_path))
		return k_router_error_bad_answer;
	lstrcpynA(task->description_path, path, sizeof(task->description_path));
	task->description_port = _byteswap_ushort(address.port);
	return 0;
}

// Writes the text that asks the router to forward a UDP port to the same port of this console, without an end in time: XML in the form of the
// protocol SOAP, a call of the function AddPortMapping.
// @retail 0x3c583a
void c_client::router_write_request(s_router_task *task, word port)
{
	s_network_state status;
	network_get_state(&status);
	const char *service = task->is_ppp != 0 ? k_ppp_service : k_ip_service;
	task->body_size = online_print(task->body, sizeof(task->body),
		"<s:Envelope\r\n"
		"    xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"\r\n"
		"    s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\r\n"
		"  <s:Body>\r\n"
		"    <u:AddPortMapping xmlns:u=\"%s\">\r\n"
		"      <NewRemoteHost></NewRemoteHost>\r\n"
		"      <NewExternalPort>%u</NewExternalPort>\r\n"
		"      <NewProtocol>UDP</NewProtocol>\r\n"
		"      <NewInternalPort>%u</NewInternalPort>\r\n"
		"      <NewInternalClient>%u.%u.%u.%u</NewInternalClient>\r\n"
		"      <NewEnabled>1</NewEnabled>\r\n"
		"      <NewPortMappingDescription>Xbox (%u.%u.%u.%u:%u) %u UDP</NewPortMappingDescription>\r\n"
		"      <NewLeaseDuration>0</NewLeaseDuration>\r\n"
		"    </u:AddPortMapping>\r\n"
		"  </s:Body>\r\n"
		"</s:Envelope>\r\n\r\n",
		service, port, port, status.address_bytes[0], status.address_bytes[1], status.address_bytes[2], status.address_bytes[3],
		status.address_bytes[0], status.address_bytes[1], status.address_bytes[2], status.address_bytes[3], port, port);
}

// Stops the timer and closes the socket and the web request (cleanup function of the task). The memory belongs to the logon.
// @retail 0x3c58af
void c_client::router_close(s_router_task *task)
{
	network_set_timer(&task->timer, 0, k_never);
	if (task->socket != INVALID_SOCKET)
		closesocket(task->socket);
	web_request_shut_down(&task->request);
}

// Judges the reply to the request for a port: answer->result becomes 0 if the status was 200, else k_router_error_port_taken (UPnP error 718, with a
// text) or k_router_error_bad_answer. router_read_xml calls this at the end of the reply, and the reading ends with it.
// @retail 0x3c58e5
void c_client::router_take_reply(s_search *search, s_answer *answer, s_element *elements, long *inside)
{
	char *error_code = 0;
	char *error_text = 0;
	for (dword i = 0; i < search->count; i++)
	{
		s_element *element = &search->elements[i];
		if (router_name_is(element->name, "errorCode", elements, element, search->depth))
		{
			if (error_code == 0)
				error_code = element->text;
		}
		else if (router_name_is(element->name, "errorDescription", elements, element, search->depth))
		{
			if (error_text == 0)
				error_text = element->text;
		}
	}
	if (answer->status == k_http_ok)
		answer->result = 0;
	else if (error_code != 0 && error_text != 0)
		answer->result = atoi(error_code) == k_upnp_conflict_in_mapping_entry ? k_router_error_port_taken : k_router_error_bad_answer;
	else
		answer->result = k_router_error_bad_answer;
	search->found = 1;
	*inside = 0;
}

// Sets `inside` if the open elements have the names of the wanted path. There are as many as the path has names.
__forceinline void look_for_path(c_client *client, const s_search *search, s_element *elements, const dword &depth, long &inside)
{
	dword i;
	for (i = 0; i < depth; i++)
		if (!client->router_name_is(elements[i].name, search->path[i], elements, 0, i + 1))
			break;
	if (i == depth)
		inside = 1;
}

// Keeps a child of the wanted element, which has just ended, in search->elements. `name` is that in its end tag.
__forceinline void keep_child(s_search *search, char *name, const s_element *elements, const dword &depth)
{
	s_element *kept = &search->elements[search->count];
	kept->name = name;
	dword count = elements[depth - 1].attribute_count;
	kept->attribute_count = count;
	if (count > 0)
	{
		for (dword i = 0; i < count; i++)
			kept->attribute_names[i] = elements[depth - 1].attribute_names[i];
		memcpy(kept->attribute_values, elements[depth - 1].attribute_values, kept->attribute_count * sizeof(char *));
	}
	kept->text = elements[depth - 1].text;
	search->count++;
}

// Reads an XML text in place. When an element with the wanted path ends, its direct children are in search->elements, as many as there is room for,
// and go to router_take_service or router_take_reply, which say whether to go on. The name of a child is that in its end tag. As in the original a
// child that ends itself, <name/>, gets what stands after its name in place of the name: nothing, or its attributes, so that nobody finds it. If
// the end of an element does not match its beginning, or if they are too deep, answer->result is k_router_error_bad_answer. If the path is not
// there search->found stays 0; elements that are still open at the end of the text are no error.
// @retail 0x3c59c7
void c_client::router_read_xml(char *text, s_search *search, s_answer *answer)
{
	char *start = 0;              // after the '<' of the tag that is being read
	dword depth = 0;
	long inside = 0;              // we are inside an element with the wanted path
	long single = 0;              // the tag ends its element itself: <name/>
	char *at;
	s_element elements[k_most_depth];   // those that are open now
	for (at = text; *at != 0; at++)   // Scan tags until a reply or service is accepted, a tag fails or the text ends.
	{
		switch (*at)
		{
		case '<':
			if (start != 0)
				goto bad;
			start = at + 1;
			*at = 0;
			if (*start == 0)
				goto bad;
			break;
		case '>':
			if (start == 0)
				goto bad;
			*at = 0;
			if (*start == '/')           // an element ends: it must be the last one that was opened
			{
				start++;
				if (depth == 0 || strcmp(start, elements[depth - 1].name) != 0)
					goto bad;
			}
			else                         // an element begins; <name/> also ends it, and goes on below with the ends
			{
				if (at[-1] == '/')
				{
					at[-1] = 0;
					single = 1;
				}
				if (depth >= k_most_depth)
					goto bad;
				// its name, its attributes, and where its text begins
				elements[depth].name = start;
				while (*start != 0)
				{
					start++;
					if (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n')
					{
						*start++ = 0;
						break;
					}
				}
				elements[depth].text = start + strlen(start) + 1;
				router_split_attributes(start, elements[depth].attribute_names, elements[depth].attribute_values, k_most_attributes,
					&elements[depth].attribute_count);

				// one level deeper; is that the wanted element?
				if (_stricmp(elements[depth].name, "?xml") != 0)
				{
					depth++;
					if (depth == search->depth)
					{
						look_for_path(this, search, elements, depth, inside);
					}
				}
				if (!single)
					goto next;
				single = 0;
			}

			// the end of an element in the wanted one, or of that one
			if (inside)
			{
				switch (depth - search->depth)
				{
				case 0:                      // the wanted element ends
					if (answer->is_description)
						router_take_service(search, answer, elements, &inside);
					else
						router_take_reply(search, answer, elements, &inside);
					if (!inside)
						return;
					inside = 0;
					search->count = 0;
					break;
				case 1:                      // one of its children ends
					if (search->count < search->size)
					{
						keep_child(search, start, elements, depth);
					}
					break;
				}
			}
			depth--;
next:               // An opening tag with a separate closing tag leaves its element on the stack.
			start = 0;
			break;
		}
	}
	return;
bad:                // Unmatched brackets, mismatched names and excessive nesting all reject the answer.
	answer->result = k_router_error_bad_answer;
}

// Chooses another port to ask for, when another device has the last one. The number of tries says which one of a row: the row begins with 3074
// and goes on from k_first_other_port, with a step that comes from the console's Ethernet address and from the start again behind the last of the
// k_other_ports. The console's own port, which was asked for first, does not count.
// @retail 0x3c5c99
void c_client::router_choose_port(s_router_task *task)
{
	s_console_address address;
	s_sha sha;
	dword hash[5];
	XNetGetTitleXnAddr(&address);
	XcSHAInit_2d6f90(&sha);
	XcSHAUpdate_2d6f8a(&sha, address.mac.bytes, sizeof(address.mac.bytes));
	XcSHAFinal_2d6f84(&sha, hash);
	dword port = k_port_online;
	dword step = (hash[0] & 0x7fff) + 1;      // consoles behind one router can have different steps
	long left = task->tries;
	for (;;)
	{
		left -= port != task->port;
		if (left == 0)
			break;
		if (port >= k_first_other_port)
			port -= k_first_other_port;
		port = (port + step) % k_other_ports + k_first_other_port;
	}
	task->outer_port = (word)port;
}

// Sets what a search looks for: one of the tables with the names of a path.
#define SET_PATH(search, names) \
	(search).path = names; \
	(search).depth = sizeof(names) / sizeof(names[0])

// Finds in the description of the router where requests go, and keeps port and path. What router_split_url cannot take apart counts as a path
// at the port of the description. Returns 0, or k_router_error_bad_answer if there is no address, if it is one at another server than the router
// or without a good port, or if the path is empty or too long.
// @retail 0x3c5d34
HRESULT c_client::router_read_description(s_router_task *task)
{
	s_answer answer;
	char *path;
	memset(&answer, 0, sizeof(answer));
	{
		s_element elements[k_most_children];
		s_search search;
		memset(elements, 0, sizeof(elements));
		memset(&search, 0, sizeof(search));
		search.elements = elements;
		answer.is_description = 1;
		SET_PATH(search, g_online_router_service_path);
		search.size = k_most_children;
		router_read_xml(task->buffer, &search, &answer);
	}
	if (answer.result == 0)
	{
		s_socket_address address;
		// the bytes are exchanged by hand: _byteswap_ushort gives other code here
		if (router_split_url(answer.url, &task->address, (word)((task->description_port & 0xff) << 8 | (task->description_port >> 8 & 0xff)),
			&address, &path) == 0)
		{
			if (address.port != 0)
			{
				task->control_port = _byteswap_ushort(address.port);
				if (answer.result == 0 && address.address != task->address)
					answer.result = k_router_error_bad_answer;
			}
			else
				answer.result = k_router_error_bad_answer;
		}
		else
		{
			path = answer.url;
			task->control_port = task->description_port;
		}
	}
	if (answer.result != 0)
		return answer.result;
	if (*path != 0 && strlen(path) < sizeof(task->control_path))
	{
		lstrcpynA(task->control_path, path, sizeof(task->control_path));
		return 0;
	}
	return k_router_error_bad_answer;
}

// Reads the reply to the port request. Returns 0 for k_http_ok with the reply element. Another status gives k_router_error_port_taken
// only with both the conflict code and a description. Otherwise returns k_router_error_bad_answer.
// @retail 0x3c5e55
HRESULT c_client::router_read_reply(s_router_task *task, dword status)
{
	s_answer answer;
	s_element elements[k_most_children];
	s_search search;
	memset(&answer, 0, sizeof(answer));
	memset(elements, 0, sizeof(elements));
	answer.status = status;
	memset(&search, 0, sizeof(search));
	if (status == k_http_ok)
	{
		SET_PATH(search, g_online_router_reply_path);
	}
	else
	{
		SET_PATH(search, g_online_router_error_path);
	}
	search.elements = elements;
	search.size = k_most_children;
	router_read_xml(task->buffer, &search, &answer);
	if (search.found == 0)
		answer.result = k_router_error_bad_answer;
	return answer.result;
}
