// Online library: the home gateway (UPnP): the texts of the search, the description and the request for a port, with a small XML
// reader. gateway_task.cpp calls them in this order:
//   gateway_send_search         asks all devices of the home network for one that connects to the internet
//   gateway_read_search_answer  finds in the answer where the description of the gateway is
//   gateway_read_description    finds in the description where the gateway takes requests
//   gateway_write_request       the text that asks for a port; gateway_choose_port gives another one if it is taken
//   gateway_read_reply          whether the port is open now
// Those that read an answer change the text in the buffer of the task. A text that does not fit there with a zero behind it is
// k_gateway_bad_answer.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"
#pragma intrinsic(_byteswap_ushort)

extern "C"
{
	int strcmp(const char *, const char *);
	char *__cdecl strtok(char *, const char *);
}

#define k_header_count 22              // s_headers.values: places in g_online_gateway_header_names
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

// Other ports to ask for: k_first_other_port and the next k_other_ports - 1
#define k_first_other_port 5000
#define k_other_ports 43391

#pragma pack(push, 4)
struct s_headers                  // the fields of an answer, in the order of the table of their names
{
	char *values[k_header_count];
	char *rest;                   // 0x58: the text behind the last line that was read
};
CHECK_SIZE(s_headers, 0x5c);

struct s_element                  // 0x34 bytes: an element of the document
{
	char *name;
	char *names[k_most_attributes]; // 0x4: of its attributes
	char *values[k_most_attributes]; // 0x18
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
	long is_description;          // 0x4: the description of the gateway is read, not the reply to our request
	char url[0x200];              // 0x8: where the service takes requests
	HRESULT result;               // 0x208
};
CHECK_SIZE(s_answer, 0x20c);
#pragma pack(pop)

dword __stdcall inet_addr(const char *);

extern const char *const g_online_gateway_header_names[k_header_count];
extern const char *const g_online_gateway_service_path[8];
extern const char *const g_online_gateway_reply_path[3];
extern const char *const g_online_gateway_error_path[5];

// Takes blanks and tabs from both ends of a text.
// @retail 0x3c4f59
void __stdcall online_gateway_trim(char **text)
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
// begins with a blank goes on with the line before. Ends at the empty line, if that has a carriage return, or at the end of the text. The
// caller has cleared `headers`.
// @retail 0x3c4fa1
void __stdcall online_gateway_read_headers(char *text, s_headers *headers)
{
	char *at = text;
	char *start = at;
	char *line;
	for (;;)
	{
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
		if ((*line == ' ' || *line == '\t') && line >= text + 2 && line[-2] == 0 && line[-1] == '\n')
		{
			line[-2] = ' ';
			line[-1] = ' ';
		}
		char *colon = strchr(line, ':');
		if (colon != 0)
		{
			*colon = 0;
			online_gateway_trim(&line);
			for (long i = 0; i < k_header_count; i++)
			{
				if (_stricmp(g_online_gateway_header_names[i], line) == 0)
				{
					if (headers->values[i] == 0)
					{
						line = colon + 1;
						online_gateway_trim(&line);
						headers->values[i] = line;
					}
					break;
				}
			}
		}
		start = ++at;
	}
}

// The result of the task (0 while it runs), and the port that the gateway has opened, or 0.
// @retail 0x3c5081
HRESULT c_client::gateway_get_port(s_gateway *task, word *port)
{
	*port = task->result == k_online_done ? task->outer_port : 0;
	return task->result;
}

// Keeps the address for requests of a service in the description, if it is a connection to the internet over IP or PPP; it must have a type, an
// id and that address. gateway_read_xml calls this at the end of each service. For the right one search->found becomes 1 and *inside 0, which
// ends the reading.
// @retail 0x3c50a3
void c_client::gateway_take_service(s_search *search, s_answer *answer, s_element *unused_elements, long *inside)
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
			current->gateway->is_ppp = 1;
		}
		search->found = 1;
		*inside = 0;
		strncpy(answer->url, url, sizeof(answer->url) - 1);
	}
}

// Splits the attributes of an XML element into names and values, at most `most` of them. A name without a value gets an empty text.
// @retail 0x3c51a6
void c_client::gateway_split_attributes(char *text, char **names, char **values, dword most, dword *count)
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
	for (; at <= end; at++)
	{
		switch (*at)
		{
		case '=':
			if (!in_quotes && !in_value)
			{
				*at = 0;
				names[*count] = start;
				start = at + 1;
				in_value = 1;
			}
			break;
		case '"':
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
			else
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

// Compares `name` with the prefixes that one element declares ("xmlns:" and the prefix). Behind the one that fits, `rest` is what remains of
// the name, and the search ends at `done`.
#define LOOK_FOR_PREFIX(element) \
	for (i = 0; i < (element).attribute_count; i++) \
	{ \
		dword length = strlen((element).names[i]); \
		if (length >= 7 && _strnicmp((element).names[i], "xmlns:", 6) == 0) \
		{ \
			length -= 6; \
			if ((value_length = strlen((element).values[i])) != 0 && _strnicmp(name, (element).names[i] + 6, length) == 0) \
			{ \
				rest = name + length; \
				if (*rest == ':') \
					rest++; \
				goto done; \
			} \
		} \
	}

// The part of an XML name behind its namespace prefix, if the element or one around it declares that prefix; else the whole
// name. `elements` are the `count` elements around it, the outermost first; `element` may be 0. As in the original the colon is not needed:
// a name that only begins with the letters of a prefix loses them, too.
// @retail 0x3c52c1
char *c_client::gateway_skip_prefix(char *name, s_element *elements, s_element *element, dword count)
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

// 1 if an XML name is the wanted one, with or without a namespace prefix, else 0. Upper and lower case are the same.
// @retail 0x3c542e
long c_client::gateway_name_is(char *name, const char *wanted, s_element *elements, s_element *element, dword count)
{
	if (_stricmp(name, wanted) == 0)
		return 1;
	char *rest = gateway_skip_prefix(name, elements, element, count);
	if (rest > name)
		return _stricmp(rest, wanted) == 0;
	return 0;
}

// Takes a link apart: address, port and path. The port is 80 if there is none. A link without a host means the server that it came from:
// `address` and `port` (in network order). *path points into the link; with a port it begins behind its digits. k_gateway_bad_answer if it
// is no link of HTTP. A host with a name is not looked up: its address is then k_no_address.
// @retail 0x3c5479
HRESULT c_client::gateway_split_url(char *url, const dword *address, word port, s_socket_address *out, char **path)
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
		result = k_gateway_bad_answer;
		goto done;
	}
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
			result = k_gateway_bad_answer;
			goto done;
		}
	}
	result = 0;
done:
	if (host_ended)
		*at = saved;
	return result;
}

// The text of a search for one service: a request of HTTP that goes to all devices at once.
#define SEARCH_FOR(service) "M-SEARCH * HTTP/1.1\r\nHost:239.255.255.250:1900\r\nST:" service "\r\nMan:\"ssdp:discover\"\r\nMX:2\r\n\r\n"

// Sends one of the texts to all devices. The result of the socket.
__forceinline long send_text(s_gateway *task, const char *text, s_buffer *buffer, dword *sent, s_socket_address *address)
{
	task->body_size = strlen(text);
	buffer->size = task->body_size;
	buffer->data = (byte *)text;
	return send_to(task->socket, buffer, 1, sent, 0, address, sizeof(*address), &task->overlapped, 0);
}

// Sends the two multicast searches, for an IP and for a PPP connection, and sets the time for the next search: one second later for each
// try. Returns 0, or k_gateway_no_network if they cannot be sent.
// @retail 0x3c558b
HRESULT c_client::gateway_send_search(s_gateway *task)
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
		result = k_gateway_no_network;
		goto done;
	}
	text = SEARCH_FOR(k_ppp_service);
	if (send_text(task, text, &buffer, &sent, &address) == SOCKET_ERROR)
	{
		result = k_gateway_no_network;
		goto done;
	}
	task->deadline = (task->tries + 1) * 1000 + task->started;
	{
		dword now = GetTickCount();
		network_set_timer(&task->timer, task->event, now < task->deadline ? task->deadline - now : 1);
	}
done:
	return result;
}

// Checks an answer to the search and keeps port and path of the description. It must point to the gateway itself, or to a host that is given
// by a name; the name is not looked up, and the description is asked for at the gateway all the same. Returns 0 or k_gateway_bad_answer.
// @retail 0x3c568b
HRESULT c_client::gateway_read_search_answer(s_gateway *task)
{
	char *text = task->buffer;
	char *token;
	char *path;
	s_headers headers;
	s_socket_address address;
	if ((long)task->received >= (long)sizeof(task->buffer))
		return k_gateway_bad_answer;
	text[task->received] = 0;
	token = strtok(text, " \t\n");
	if (token == 0)
		return k_gateway_bad_answer;
	if (_stricmp(token, "HTTP/1.1") != 0 && _stricmp(token, "HTTP/1.0") != 0)
		return k_gateway_bad_answer;
	token = strtok(0, " ");
	if (token == 0)
		return k_gateway_bad_answer;
	if (_stricmp(token, "200") != 0)
		return k_gateway_bad_answer;
	token = strtok(0, " \t\r");
	if (token == 0)
		return k_gateway_bad_answer;
	if (_stricmp(token, "OK") != 0)
		return k_gateway_bad_answer;
	memset(&headers, 0, sizeof(headers));
	online_gateway_read_headers(token + strlen(token) + 2, &headers);
	if (headers.values[k_header_cache_control] == 0 || headers.values[k_header_ext] == 0 || headers.values[k_header_location] == 0 || headers.values[k_header_server] == 0 || headers.values[k_header_search_target] == 0 || headers.values[k_header_service_name] == 0)
		return k_gateway_bad_answer;
	if (_stricmp(headers.values[k_header_search_target], k_ip_service) != 0 && _stricmp(headers.values[k_header_search_target], k_ppp_service) != 0)
		return k_gateway_bad_answer;
	HRESULT result = gateway_split_url(headers.values[k_header_location], &task->address, k_net_port_80, &address, &path);
	if (FAILED(result))
		return result;
	if (address.address != k_no_address && address.address != task->address)
		return k_gateway_bad_answer;
	if (address.port == 0)
		return k_gateway_bad_answer;
	if (strlen(path) >= sizeof(task->description_path))
		return k_gateway_bad_answer;
	lstrcpynA(task->description_path, path, sizeof(task->description_path));
	task->description_port = _byteswap_ushort(address.port);
	return 0;
}

// Writes the SOAP text that asks the gateway to forward a UDP port to the same port of this console, without an end in time.
// @retail 0x3c583a
void c_client::gateway_write_request(s_gateway *task, word port)
{
	s_network_status status;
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
		service, port, port, status.address[0], status.address[1], status.address[2], status.address[3],
		status.address[0], status.address[1], status.address[2], status.address[3], port, port);
}

// Clean-up: stops the timer and closes the socket and the web request. The memory belongs to the logon.
// @retail 0x3c58af
void c_client::gateway_close(s_gateway *task)
{
	network_set_timer(&task->timer, 0, k_never);
	if (task->socket != INVALID_SOCKET)
		closesocket(task->socket);
	web_request_shut_down(&task->request);
}

// Judges the reply to the request for a port: answer->result becomes 0 if the status was 200, else k_gateway_port_taken (UPnP error 718, with a
// text) or k_gateway_bad_answer. gateway_read_xml calls this at the end of the reply, and the reading ends with it.
// @retail 0x3c58e5
void c_client::gateway_take_reply(s_search *search, s_answer *answer, s_element *elements, long *inside)
{
	char *error_code = 0;
	char *error_text = 0;
	for (dword i = 0; i < search->count; i++)
	{
		s_element *element = &search->elements[i];
		if (gateway_name_is(element->name, "errorCode", elements, element, search->depth))
		{
			if (error_code == 0)
				error_code = element->text;
		}
		else if (gateway_name_is(element->name, "errorDescription", elements, element, search->depth))
		{
			if (error_text == 0)
				error_text = element->text;
		}
	}
	if (answer->status == k_http_ok)
		answer->result = 0;
	else if (error_code != 0 && error_text != 0)
		answer->result = atoi(error_code) == k_upnp_conflict_in_mapping_entry ? k_gateway_port_taken : k_gateway_bad_answer;
	else
		answer->result = k_gateway_bad_answer;
	search->found = 1;
	*inside = 0;
}

// Reads an XML text in place. When an element with the wanted path ends, its direct children stand in search->elements, as many as there is
// room for, and go to gateway_take_service or gateway_take_reply, which say whether to go on. If the end of an element does not match its
// beginning, or if they are too deep, answer->result is k_gateway_bad_answer. If the path is not there search->found stays 0; elements
// that are still open at the end of the text are no error.
// @retail 0x3c59c7
void c_client::gateway_read_xml(char *text, s_search *search, s_answer *answer)
{
	char *start = 0;              // behind the '<' of the tag that is being read
	dword depth = 0;
	long inside = 0;              // we are inside an element with the wanted path
	long single = 0;              // the tag ends its element itself: <name/>
	char *at;
	s_element elements[k_most_depth];   // those that are open now
	for (at = text; *at != 0; at++)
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
				gateway_split_attributes(start, elements[depth].names, elements[depth].values, k_most_attributes, &elements[depth].attribute_count);

				// one level deeper; is that the wanted path?
				if (_stricmp(elements[depth].name, "?xml") != 0)
				{
					depth++;
					if (depth == search->depth)
					{
						dword i;
						for (i = 0; i < depth; i++)
							if (!gateway_name_is(elements[i].name, search->path[i], elements, 0, i + 1))
								break;
						if (i == depth)
							inside = 1;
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
						gateway_take_service(search, answer, elements, &inside);
					else
						gateway_take_reply(search, answer, elements, &inside);
					if (!inside)
						return;
					inside = 0;
					search->count = 0;
					break;
				case 1:                      // one of its children ends
					if (search->count < search->size)
					{
						s_element *element = &search->elements[search->count];
						element->name = start;
						dword count = elements[depth - 1].attribute_count;
						element->attribute_count = count;
						if (count > 0)
						{
							for (dword i = 0; i < count; i++)
								element->names[i] = elements[depth - 1].names[i];
							memcpy(element->values, elements[depth - 1].values, element->attribute_count * sizeof(char *));
						}
						element->text = elements[depth - 1].text;
						search->count++;
					}
					break;
				}
			}
			depth--;
next:
			start = 0;
			break;
		}
	}
	return;
bad:
	answer->result = k_gateway_bad_answer;
}

// The next port to ask for, by the number of tries: 3074, then a row whose step comes from the console's Ethernet address. The
// console's own port is left out.
// @retail 0x3c5c99
void c_client::gateway_choose_port(s_gateway *task)
{
	s_network_address address;
	s_sha sha;
	dword hash[5];
	network_get_own_address(&address);
	XcSHAInit_2d6f90(&sha);
	XcSHAUpdate_2d6f8a(&sha, address.ethernet, sizeof(address.ethernet));
	XcSHAFinal_2d6f84(&sha, hash);
	dword port = k_port_online;
	dword step = (hash[0] & 0x7fff) + 1;      // so consoles behind one gateway ask for different ports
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

// Finds in the description of the gateway where requests go, and keeps port and path. What gateway_split_url cannot take apart counts as a path
// at the port of the description. Returns 0, or k_gateway_bad_answer if there is no address, if it is one at another server than the gateway
// or without a good port, or if the path is empty or too long.
// @retail 0x3c5d34
HRESULT c_client::gateway_read_description(s_gateway *task)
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
		search.path = g_online_gateway_service_path;
		search.depth = sizeof(g_online_gateway_service_path) / sizeof(g_online_gateway_service_path[0]);
		search.size = k_most_children;
		gateway_read_xml(task->buffer, &search, &answer);
	}
	if (answer.result == 0)
	{
		s_socket_address address;
		if (gateway_split_url(answer.url, &task->address, (word)((task->description_port & 0xff) << 8 | (task->description_port >> 8 & 0xff)), &address, &path) == 0)
		{
			if (address.port != 0)
			{
				task->control_port = _byteswap_ushort(address.port);
				if (answer.result == 0 && address.address != task->address)
					answer.result = k_gateway_bad_answer;
			}
			else
				answer.result = k_gateway_bad_answer;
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
	return k_gateway_bad_answer;
}

// The result in the reply to the request for a port, which had this HTTP status: 0, k_gateway_port_taken or k_gateway_bad_answer.
// @retail 0x3c5e55
HRESULT c_client::gateway_read_reply(s_gateway *task, dword status)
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
		search.path = g_online_gateway_reply_path;
		search.depth = sizeof(g_online_gateway_reply_path) / sizeof(g_online_gateway_reply_path[0]);
	}
	else
	{
		search.path = g_online_gateway_error_path;
		search.depth = sizeof(g_online_gateway_error_path) / sizeof(g_online_gateway_error_path[0]);
	}
	search.elements = elements;
	search.size = k_most_children;
	gateway_read_xml(task->buffer, &search, &answer);
	if (search.found == 0)
		answer.result = k_gateway_bad_answer;
	return answer.result;
}
