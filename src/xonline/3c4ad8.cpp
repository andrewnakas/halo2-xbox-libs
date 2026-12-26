// Online library: the last two requests to the ticket service, then the search for a home gateway: answers to the multicast search,
// reading its description and its replies (a small XML reader), and the text that asks it to forward a port.
// @flags /O1 /Oi
#include "xl.h"
// @symbol __alloca_probe 0x320560

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	unsigned int strlen(const char *);
	int strcmp(const char *, const char *);
	char *__cdecl strchr(const char *, int);   // @symbol _strchr 0x3219f0
	char *__cdecl strtok(char *, const char *);
	char *__cdecl strncpy(char *, const char *, unsigned int);
	int __cdecl _stricmp(const char *, const char *);
	int __cdecl _strnicmp(const char *, const char *, unsigned int);
	void *__cdecl _alloca(unsigned int);
	unsigned short __cdecl _byteswap_ushort(unsigned short);
	char *__stdcall lstrcpynA(char *, const char *, int);
}
#pragma intrinsic(_byteswap_ushort)

struct c_client;

#pragma pack(push, 4)
struct s_arena                    // memory for one message: taken from the front, given back in sections
{
	byte *start;
	byte *end;                    // 0x4
	byte *next;                   // 0x8
	byte *spare;                  // 0xc: for a copy that has to outlive a section, when it is small
	dword spare_size;             // 0x10
	dword depth;                  // 0x14
	byte *marks[8];               // 0x18
	c_client *client;             // 0x38
};

struct s_data { dword size; byte *data; };
struct s_key { long type; dword size; const void *data; };
struct s_checksum { long type; dword size; const void *data; };
struct s_data_item { s_data_item *next; long type; dword size; byte *data; };
struct s_ticket_part;

struct s_request_body             // 0x70 bytes
{
	byte flags;
	dword option_bits;            // 0x4
	dword *options;               // 0x8
	byte unknown_0c[8];
	void *realm;                  // 0x14
	byte service[0x16];           // 0x18
	byte from[0xe];               // 0x2e
	byte till[0x10];              // 0x3c
	dword nonce;                  // 0x4c
	const dword *encryptions;     // 0x50
	byte unknown_54[0x70 - 0x54];
};

struct s_request_message          // 0x80 bytes
{
	byte flags;
	long version;                 // 0x4
	long type;                    // 0x8
	s_data_item *items;           // 0xc
	s_request_body body;          // 0x10
};

struct s_ticket
{
	byte unknown_000[0xb0];
	byte realm[0x40];             // 0xb0
	byte name[0x18];              // 0xf0
	byte service[0x18];           // 0x108
	byte unknown_120[0x20];
	byte key[0x24];               // 0x140
	dword size;                   // 0x164
	byte data[1];                 // 0x168
};

struct s_services_ticket
{
	byte unknown_000[0x30];
	dword count;                  // 0x30: up to 12 in ids, more in short_ids and long_ids
	union
	{
		dword ids[12];            // 0x34
		struct { byte short_ids[0x20]; dword long_ids[4]; };
	};
	byte unknown_64[0x74 - 0x64];
	long tries;                   // 0x74
	dword nonces[8];              // 0x78
	qword times[8];               // 0x98
	byte unknown_d8[0x248 - 0xd8];
	byte realm[0x40];             // 0x248
	byte name[0x18];              // 0x288
	byte service[0x18];           // 0x2a0
	byte key[0x24];               // 0x2b8
	dword size;                   // 0x2dc
	byte data[0x400];             // 0x2e0
};

struct s_socket_address { word family; word port; dword address; byte unknown_08[8]; };
struct s_network_address { byte unknown_00[10]; byte id[6]; byte unknown_10[0x14]; };
struct s_network_status { dword unknown_00; byte address[4]; byte unknown_08[0x34]; };
struct s_sha { dword state[0x74 / 4]; };
struct s_buffer { dword length; const char *data; };
struct s_overlapped { dword unknown_00[4]; void *event; };
struct s_timer { dword unknown_00[5]; };

struct s_headers                  // the fields of an answer, in the order of the table of their names
{
	char *values[22];
	char *rest;                   // 0x58
};
#define FIELD_LOCATION 3
#define FIELD_SERVICE 5

struct s_element                  // 0x34 bytes: an element of the document
{
	char *name;
	char *names[5];               // 0x4: of its attributes
	char *values[5];              // 0x18
	dword attribute_count;        // 0x2c
	char *text;                   // 0x30
};

struct s_search                   // what is looked for: a path of names, and room for the elements below it
{
	const char *const *path;
	dword depth;                  // 0x4
	s_element *elements;          // 0x8
	dword size;                   // 0xc
	dword count;                  // 0x10
	long found;                   // 0x14
};

struct s_answer                   // 0x20c bytes
{
	dword status;
	long description;             // 0x4
	char url[0x200];              // 0x8
	HRESULT result;               // 0x208
};

struct s_gateway                  // 0x38f4 bytes: the task that opens a port of the gateway
{
	void *run;
	void *cleanup;
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword state;                  // 0x10
	long tries;                   // 0x14
	dword started;                // 0x18
	dword deadline;               // 0x1c
	s_timer timer;                // 0x20
	long socket;                  // 0x34
	dword address;                // 0x38
	word port;                    // 0x3c
	word outer_port;              // 0x3e
	word location_port;           // 0x40
	word control_port;            // 0x42
	s_overlapped overlapped;      // 0x44
	s_buffer data;                // 0x58
	byte receive[0x38];           // 0x60
	byte request[0x150];          // 0x98
	long dialup;                  // 0x1e8
	char location[0x80];          // 0x1ec
	char control[0x80];           // 0x26c
	dword body_size;              // 0x2ec
	char body[0x600];             // 0x2f0
	long received;                // 0x8f0
	char buffer[0x3000];          // 0x8f4
};

struct s_logon { byte unknown_00[0x50]; s_gateway *gateway; };

struct c_client
{
	byte unknown_00[0xc4];
	s_logon *current;             // 0xc4

	HRESULT function_3c4ad8(s_ticket *console, byte *out, dword *size, s_services_ticket *ticket);
	HRESULT function_3c4e48(s_services_ticket *ticket, qword *time, const void *data, dword data_size, byte *out, dword *size);
	HRESULT function_3c5081(s_gateway *task, word *port);
	void function_3c50a3(s_search *search, s_answer *answer, s_element *elements, long *going);
	void function_3c51a6(char *text, char **names, char **values, dword size, dword *count);
	char *function_3c52c1(char *name, s_element *elements, s_element *element, dword count);
	long function_3c542e(char *name, const char *wanted, s_element *elements, s_element *element, dword count);
	HRESULT function_3c5479(char *url, const dword *address, word port, s_socket_address *out, char **path);
	HRESULT function_3c558b(s_gateway *task);
	HRESULT function_3c568b(s_gateway *task);
	void function_3c583a(s_gateway *task, word port);
	void function_3c58af(s_gateway *task);
	void function_3c58e5(s_search *search, s_answer *answer, s_element *elements, long *going);
	void function_3c59c7(char *text, s_search *search, s_answer *answer);
	void function_3c5c99(s_gateway *task);
	HRESULT function_3c5d34(s_gateway *task);
	HRESULT function_3c5e55(s_gateway *task, dword status);

	void function_3c1f83(void *request);
	void function_3cf990(s_timer *timer, void *event, dword milliseconds);
};
#pragma pack(pop)

void __stdcall function_2d6f84(s_sha *sha, void *hash);
void __stdcall function_2d6f8a(s_sha *sha, const void *data, dword size);
void __stdcall function_2d6f90(s_sha *sha);
dword __stdcall function_3314b0();
long __cdecl function_32173b(const char *);
int __cdecl function_3c1133(char *out, dword size, const char *format, ...);
void __stdcall function_3c262e(void *out, long, const void *time);
dword __stdcall function_3c2702(dword bits);
void __stdcall function_3c2722(void *time);
HRESULT __stdcall function_3c2c49(s_arena *arena, s_key *key, dword nonce, s_data_item **items);
HRESULT __stdcall function_3c2e3f(s_arena *arena, const void *message, long type, dword *size, byte **out);
HRESULT __stdcall function_3c2fb9(s_arena *arena, const void *data, dword size, long type, void **out);
HRESULT __stdcall function_3c3057(s_arena *arena, void *out, long type, const char *, const char *);
HRESULT __stdcall function_3c3205(s_arena *arena, s_request_body *body, s_checksum *checksum);
HRESULT __stdcall function_3c34b5(s_arena *arena, long, s_data_item **items);
HRESULT __stdcall function_3c3aff(s_arena *arena, s_key *key, s_ticket *console, dword nonce, s_services_ticket *ticket, s_data_item **items);
HRESULT __stdcall function_3c4956(s_arena *arena, const void *realm, const void *name, s_key *key, dword nonce, qword *time, void *ticket, dword flags, s_checksum *checksum, long, dword *size, byte **data);
void __stdcall function_3cd0b5(s_network_status *);
void __stdcall function_3cd0c0(void *, dword size);
dword __stdcall function_3cd17d(s_network_address *);
long __stdcall function_3cd193(long socket);
long __stdcall function_3cd263(long socket, s_buffer *, long count, dword *sent, long, const s_socket_address *, long, s_overlapped *, long);
dword __stdcall function_3ce01e(const char *);

extern const dword data_466ca0[2];
extern const qword data_466ca8;
extern const char *const data_466cb0[22];
extern const char *const data_466d08[8];
extern const char *const data_466d28[3];
extern const char *const data_466d34[5];

#define NOT_BUILT 0xc000009a
#define BAD_ANSWER 0x80151918
#define IP_SERVICE "urn:schemas-upnp-org:service:WANIPConnection:1"
#define DIALUP_SERVICE "urn:schemas-upnp-org:service:WANPPPConnection:1"

// memory of an arena, 0 when there is not enough
__forceinline byte *take(s_arena *arena, dword size)
{
	byte *memory = arena->next;
	arena->next = memory + size;
	if (arena->next > arena->end)
	{
		arena->next = memory;
		memory = 0;
	}
	return memory;
}

__forceinline void open_section(s_arena *arena)
{
	arena->marks[arena->depth] = arena->next;
	arena->depth++;
}

// gives back and clears everything taken since the section was opened
__forceinline void close_section(s_arena *arena)
{
	arena->depth--;
	byte *start = arena->marks[arena->depth];
	dword size = arena->next - start;
	arena->next = start;
	memset(start, 0, size);
}

__forceinline void set_up(s_arena *arena, void *memory, dword size, byte *spare, dword spare_size)
{
	arena->start = (byte *)memory;
	arena->end = arena->start + size;
	arena->spare_size = 0;
	arena->next = arena->start;
	arena->depth = 0;
	memset(memory, 0, size);
	arena->spare = spare;
	if (spare != 0)
		arena->spare_size = spare_size;
}

#define ALIGNED(size) (((size) + 3) & ~3)

// a result that has to outlive the section it was made in: keep a copy on the stack (or in the spare block), then restore it
#define KEEP(arena, copy, from, size) \
	{ \
		dword block_ = (arena)->spare_size >= (size) ? 0 : (dword)_alloca(size); \
		copy = (byte *)block_; \
	} \
	if (copy == 0) \
		copy = (arena)->spare; \
	memcpy(copy, from, size)
#define RESTORE(arena, to, copy, size) \
	if (copy != 0) \
	{ \
		byte *memory_ = take(arena, ALIGNED(size)); \
		*(to) = memory_; \
		memcpy(memory_, copy, size); \
	}

HRESULT c_client::function_3c4ad8(s_ticket *console, byte *out, dword *size, s_services_ticket *ticket)
{
	HRESULT result;
	char name[16];
	s_arena arena;
	s_checksum checksum;
	s_request_message message;
	struct { s_key key; dword options; s_data_item item; dword size; byte *data; void *part; } local;
	local.part = 0;
	set_up(&arena, _alloca(3000), 3000, out, *size);
	memset(&local.item, 0, sizeof(local.item));
	memset(&checksum, 0, sizeof(checksum));
	arena.client = this;
	memset(&message, 0, sizeof(message));
	memcpy(ticket->service, console->service, sizeof(ticket->service));
	function_3c262e(message.body.from, 0, &data_466ca8);
	function_3c262e(message.body.till, 0, &data_466ca8);
	function_3cd0c0(&message.body.nonce, 4);
	message.body.encryptions = data_466ca0;
	if (function_3c1133(name, sizeof(name), "S%u", ticket->count <= 12 ? ticket->ids[0] : ticket->short_ids[0] ? ticket->short_ids[0] : ticket->long_ids[0]) < 0)
		goto failed;
	if (function_3c3057(&arena, message.body.service, 2, "gs", name) != 0)
		goto failed;
	message.body.flags |= 0x40;
	local.options = function_3c2702(0x10000);
	message.body.option_bits = 32;
	message.body.options = &local.options;
	message.body.realm = ticket->service;
	local.key.type = 0x17;
	local.key.size = 16;
	local.key.data = console->key;
	open_section(&arena);
	result = function_3c3205(&arena, &message.body, &checksum);
	if (FAILED(result))
		goto close;
	if (function_3c2fb9(&arena, console->data, console->size, 0x1d, &local.part) != 0)
		goto not_built;
	function_3c2722(&ticket->times[ticket->tries]);
	if (function_3c4956(&arena, console->realm, console->name, &local.key, message.body.nonce, &ticket->times[ticket->tries], local.part, 0, &checksum, 1, &local.item.size, &local.item.data) != 0)
	{
not_built:
		result = NOT_BUILT;
close:
		close_section(&arena);
		goto done;
	}
	byte *copy;
	dword item_size;
	{
		dword block = arena.spare_size >= local.item.size ? 0 : (dword)_alloca(local.item.size);
		copy = (byte *)block;
	}
	item_size = local.item.size;
	if (copy == 0)
		copy = arena.spare;
	memcpy(copy, local.item.data, item_size);
	close_section(&arena);
	RESTORE(&arena, &local.item.data, copy, item_size);
	local.item.next = 0;
	local.item.type = 1;
	message.flags |= 0x80;
	message.items = &local.item;
	result = function_3c34b5(&arena, 0, &message.items);
	if (FAILED(result))
		goto done;
	result = function_3c2c49(&arena, &local.key, message.body.nonce, &message.items);
	if (FAILED(result))
		goto done;
	if (FAILED(function_3c3aff(&arena, &local.key, console, message.body.nonce, ticket, &message.items)))
		goto failed;
	local.size = *size;
	local.data = out;
	message.version = 5;
	message.type = 12;
	if (function_3c2e3f(&arena, &message, 0x31, &local.size, &local.data) != 0)
	{
failed:
		result = NOT_BUILT;
		goto done;
	}
	*size = local.size;
	ticket->nonces[ticket->tries] = message.body.nonce;
	ticket->tries++;
	result = 0;
done:
	return result;
}

HRESULT c_client::function_3c4e48(s_services_ticket *ticket, qword *time, const void *data, dword data_size, byte *out, dword *size)
{
	HRESULT result = 0;
	void *part = 0;
	s_arena arena;
	s_key key;
	s_checksum checksum;
	byte *place;
	set_up(&arena, _alloca(2000), 2000, out, *size);
	arena.client = this;
	function_3c2722(time);
	key.type = 0x17;
	key.size = 16;
	key.data = ticket->key;
	if (function_3c2fb9(&arena, ticket->data, ticket->size, 0x1d, &part) != 0)
	{
		result = NOT_BUILT;
		goto done;
	}
	memset(&checksum, 0, sizeof(checksum));
	checksum.type = -131;
	checksum.data = data;
	checksum.size = data_size;
	place = out;
	{
		dword left = *size;
		if (function_3c4956(&arena, ticket->realm, ticket->name, &key, 0, time, part, 0x20000000, &checksum, 0, &left, &place) != 0)
			result = NOT_BUILT;
		else
			*size = left;
	}
done:
	return result;
}

void __stdcall function_3c4f59(char **text)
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

void __stdcall function_3c4fa1(char *text, s_headers *headers)
{
	char *at = text;
	char *line;
	char *next;
	for (;;)
	{
		line = at;
		for (; *at != '\n'; at++)
			if (*at == 0)
				return;
		headers->rest = next = at + 1;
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
			function_3c4f59(&line);
			for (long i = 0; i < 22; i++)
			{
				if (_stricmp(data_466cb0[i], line) == 0)
				{
					if (headers->values[i] == 0)
					{
						line = colon + 1;
						function_3c4f59(&line);
						headers->values[i] = line;
					}
					break;
				}
			}
		}
		at = next;
	}
}

HRESULT c_client::function_3c5081(s_gateway *task, word *port)
{
	*port = task->result == 0x1500f0 ? task->outer_port : 0;
	return task->result;
}

void c_client::function_3c50a3(s_search *search, s_answer *answer, s_element *elements, long *going)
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
		if (_stricmp(type, IP_SERVICE) != 0)
		{
			if (_stricmp(type, DIALUP_SERVICE) != 0)
				return;
			current->gateway->dialup = 1;
		}
		search->found = 1;
		*going = 0;
		strncpy(answer->url, url, sizeof(answer->url) - 1);
	}
}

void c_client::function_3c51a6(char *text, char **names, char **values, dword size, dword *count)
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
				if (*count >= size)
					at = end;
			}
			break;
		}
	}
}

char *c_client::function_3c52c1(char *name, s_element *elements, s_element *element, dword count)
{
	char *rest;
	dword i;
	dword size;
	if (element != 0)
	{
		for (i = 0; i < element->attribute_count; i++)
		{
			dword length = strlen(element->names[i]);
			if (length >= 7 && _strnicmp(element->names[i], "xmlns:", 6) == 0)
			{
				length -= 6;
				if ((size = strlen(element->values[i])) != 0 && _strnicmp(name, element->names[i] + 6, length) == 0)
				{
					rest = name + length;
					if (*rest == ':')
						rest++;
					goto done;
				}
			}
		}
	}
	for (dword n = count; n > 0; )
	{
		n--;
		for (i = 0; i < elements[n].attribute_count; i++)
		{
			dword length = strlen(elements[n].names[i]);
			if (length >= 7 && _strnicmp(elements[n].names[i], "xmlns:", 6) == 0)
			{
				length -= 6;
				if ((size = strlen(elements[n].values[i])) != 0 && _strnicmp(name, elements[n].names[i] + 6, length) == 0)
				{
					rest = name + length;
					if (*rest == ':')
						rest++;
					goto done;
				}
			}
		}
	}
	rest = name;
done:
	return rest;
}

long c_client::function_3c542e(char *name, const char *wanted, s_element *elements, s_element *element, dword count)
{
	if (_stricmp(name, wanted) == 0)
		return 1;
	char *rest = function_3c52c1(name, elements, element, count);
	if (rest > name)
		return _stricmp(rest, wanted) == 0;
	return 0;
}

HRESULT c_client::function_3c5479(char *url, const dword *address, word port, s_socket_address *out, char **path)
{
	HRESULT result;
	char *at;
	char saved;
	long cut = 0;
	long local = 0;
	memset(out, 0, sizeof(*out));
	out->family = 2;
	out->port = 0x5000;
	*path = 0;
	if (_strnicmp(url, "http://", 7) == 0)
	{
		url += 7;
		at = url + 1;
	}
	else if (*url == '/')
	{
		at = url;
		local = 1;
	}
	else
	{
		result = BAD_ANSWER;
		goto done;
	}
	for (; *at != 0; at++)
	{
		if (*at == '/' || *at == '?' || *at == '=' || *at == '#')
			break;
		if (*at == ':')
		{
			char *digits = at + 1;
			char *end = digits;
			while (*end >= '0' && *end <= '9')
				end++;
			saved = *end;
			*end = 0;
			out->port = _byteswap_ushort((word)function_32173b(digits));
			*end = saved;
			*path = end;
			break;
		}
	}
	if (*path == 0)
		*path = at;
	if (local)
	{
		out->address = *address;
		out->port = port;
	}
	else
	{
		saved = *at;
		*at = 0;
		cut = 1;
		out->address = function_3ce01e(url);
		if (out->address == 0)
		{
			result = BAD_ANSWER;
			goto done;
		}
	}
	result = 0;
done:
	if (cut)
		*at = saved;
	return result;
}

__forceinline long send_to(long socket, s_buffer *buffers, long count, dword *sent, long flags, const s_socket_address *address, long address_size, s_overlapped *overlapped, long done)
{
	return function_3cd263(socket, buffers, count, sent, flags, address, address_size, overlapped, done);
}

HRESULT c_client::function_3c558b(s_gateway *task)
{
	HRESULT result = 0;
	s_socket_address address;
	s_buffer buffer;
	dword sent;
	const char *text;
	address.family = 2;
	address.address = function_3ce01e("239.255.255.250");
	address.port = 0x6c07;
	task->overlapped.event = task->event;
	text = "M-SEARCH * HTTP/1.1\r\nHost:239.255.255.250:1900\r\nST:urn:schemas-upnp-org:service:WANIPConnection:1\r\nMan:\"ssdp:discover\"\r\nMX:2\r\n\r\n";
	task->body_size = strlen(text);
	buffer.length = task->body_size;
	buffer.data = text;
	if (send_to(task->socket, &buffer, 1, &sent, 0, &address, sizeof(address), &task->overlapped, 0) == -1)
	{
		result = 0x80151919;
		goto done;
	}
	text = "M-SEARCH * HTTP/1.1\r\nHost:239.255.255.250:1900\r\nST:urn:schemas-upnp-org:service:WANPPPConnection:1\r\nMan:\"ssdp:discover\"\r\nMX:2\r\n\r\n";
	task->body_size = strlen(text);
	buffer.length = task->body_size;
	buffer.data = text;
	if (send_to(task->socket, &buffer, 1, &sent, 0, &address, sizeof(address), &task->overlapped, 0) == -1)
	{
		result = 0x80151919;
		goto done;
	}
	task->deadline = (task->tries + 1) * 1000 + task->started;
	{
		dword now = function_3314b0();
		function_3cf990(&task->timer, task->event, now < task->deadline ? task->deadline - now : 1);
	}
done:
	return result;
}

HRESULT c_client::function_3c568b(s_gateway *task)
{
	char *text = task->buffer;
	char *word_;
	char *path;
	s_headers headers;
	s_socket_address address;
	if (task->received >= (long)sizeof(task->buffer))
		return BAD_ANSWER;
	text[task->received] = 0;
	word_ = strtok(text, " \t\n");
	if (word_ == 0)
		return BAD_ANSWER;
	if (_stricmp(word_, "HTTP/1.1") != 0 && _stricmp(word_, "HTTP/1.0") != 0)
		return BAD_ANSWER;
	word_ = strtok(0, " ");
	if (word_ == 0)
		return BAD_ANSWER;
	if (_stricmp(word_, "200") != 0)
		return BAD_ANSWER;
	word_ = strtok(0, " \t\r");
	if (word_ == 0)
		return BAD_ANSWER;
	if (_stricmp(word_, "OK") != 0)
		return BAD_ANSWER;
	memset(&headers, 0, sizeof(headers));
	function_3c4fa1(word_ + strlen(word_) + 2, &headers);
	if (headers.values[0] == 0 || headers.values[2] == 0 || headers.values[FIELD_LOCATION] == 0 || headers.values[4] == 0 || headers.values[FIELD_SERVICE] == 0 || headers.values[6] == 0)
		return BAD_ANSWER;
	if (_stricmp(headers.values[FIELD_SERVICE], IP_SERVICE) != 0 && _stricmp(headers.values[FIELD_SERVICE], DIALUP_SERVICE) != 0)
		return BAD_ANSWER;
	HRESULT result = function_3c5479(headers.values[FIELD_LOCATION], &task->address, 0x5000, &address, &path);
	if (FAILED(result))
		return result;
	if (address.address != 0xffffffff && address.address != task->address)
		return BAD_ANSWER;
	if (address.port == 0)
		return BAD_ANSWER;
	if (strlen(path) >= sizeof(task->location))
		return BAD_ANSWER;
	lstrcpynA(task->location, path, sizeof(task->location));
	task->location_port = _byteswap_ushort(address.port);
	return 0;
}

void c_client::function_3c583a(s_gateway *task, word port)
{
	s_network_status status;
	function_3cd0b5(&status);
	const char *service = task->dialup != 0 ? DIALUP_SERVICE : IP_SERVICE;
	task->body_size = function_3c1133(task->body, sizeof(task->body),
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

void c_client::function_3c58af(s_gateway *task)
{
	function_3cf990(&task->timer, 0, 0xffffffff);
	if (task->socket != -1)
		function_3cd193(task->socket);
	function_3c1f83(task->request);
}

void c_client::function_3c58e5(s_search *search, s_answer *answer, s_element *elements, long *going)
{
	char *code = 0;
	char *text = 0;
	for (dword i = 0; i < search->count; i++)
	{
		s_element *element = &search->elements[i];
		if (function_3c542e(element->name, "errorCode", elements, element, search->depth))
		{
			if (code == 0)
				code = element->text;
		}
		else if (function_3c542e(element->name, "errorDescription", elements, element, search->depth))
		{
			if (text == 0)
				text = element->text;
		}
	}
	if (answer->status == 200)
		answer->result = 0;
	else if (code != 0 && text != 0)
		answer->result = function_32173b(code) == 718 ? 0x8015191a : BAD_ANSWER;
	else
		answer->result = BAD_ANSWER;
	search->found = 1;
	*going = 0;
}

void c_client::function_3c59c7(char *text, s_search *search, s_answer *answer)
{
	char *start = 0;
	dword depth = 0;
	long complete = 0;
	long single = 0;
	char *at;
	s_element elements[15];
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
			if (*start == '/')
			{
				start++;
				if (depth == 0 || strcmp(start, elements[depth - 1].name) != 0)
					goto bad;
			}
			else
			{
				if (at[-1] == '/')
				{
					at[-1] = 0;
					single = 1;
				}
				if (depth >= 15)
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
				function_3c51a6(start, elements[depth].names, elements[depth].values, 5, &elements[depth].attribute_count);
				if (_stricmp(elements[depth].name, "?xml") != 0)
				{
					depth++;
					if (depth == search->depth)
					{
						dword i;
						for (i = 0; i < depth; i++)
							if (!function_3c542e(elements[i].name, search->path[i], elements, 0, i + 1))
								break;
						if (i == depth)
							complete = 1;
					}
				}
				if (!single)
				{
					start = 0;
					break;
				}
				single = 0;
			}
			if (complete)
			{
				switch (depth - search->depth)
				{
				case 0:
					if (answer->description)
						function_3c50a3(search, answer, elements, &complete);
					else
						function_3c58e5(search, answer, elements, &complete);
					if (!complete)
						return;
					complete = 0;
					search->count = 0;
					break;
				case 1:
					if (search->count < search->size)
					{
						s_element *element = &search->elements[search->count];
						element->name = start;
						element->attribute_count = elements[depth - 1].attribute_count;
						if (element->attribute_count > 0)
						{
							for (dword i = 0; i < element->attribute_count; i++)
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
			start = 0;
			break;
		}
	}
	return;
bad:
	answer->result = BAD_ANSWER;
}

void c_client::function_3c5c99(s_gateway *task)
{
	s_network_address address;
	s_sha sha;
	dword hash[5];
	function_3cd17d(&address);
	function_2d6f90(&sha);
	function_2d6f8a(&sha, address.id, sizeof(address.id));
	function_2d6f84(&sha, hash);
	dword port = 3074;
	dword step = (hash[0] & 0x7fff) + 1;
	long left = task->tries;
	for (;;)
	{
		left -= port != task->port;
		if (left == 0)
			break;
		if (port >= 5000)
			port -= 5000;
		port = (port + step) % 43391 + 5000;
	}
	task->outer_port = (word)port;
}

HRESULT c_client::function_3c5d34(s_gateway *task)
{
	s_answer answer;
	char *path;
	memset(&answer, 0, sizeof(answer));
	{
		s_element elements[10];
		s_search search;
		memset(elements, 0, sizeof(elements));
		memset(&search, 0, sizeof(search));
		search.elements = elements;
		answer.description = 1;
		search.path = data_466d08;
		search.depth = 8;
		search.size = 10;
		function_3c59c7(task->buffer, &search, &answer);
	}
	if (answer.result == 0)
	{
		s_socket_address address;
		if (function_3c5479(answer.url, &task->address, (word)((task->location_port & 0xff) << 8 | (task->location_port >> 8 & 0xff)), &address, &path) == 0)
		{
			if (address.port != 0)
			{
				task->control_port = _byteswap_ushort(address.port);
				if (answer.result == 0 && address.address != task->address)
					answer.result = BAD_ANSWER;
			}
			else
				answer.result = BAD_ANSWER;
		}
		else
		{
			path = answer.url;
			task->control_port = task->location_port;
		}
	}
	if (answer.result != 0)
		return answer.result;
	if (*path != 0 && strlen(path) < sizeof(task->control))
	{
		lstrcpynA(task->control, path, sizeof(task->control));
		return 0;
	}
	return BAD_ANSWER;
}

HRESULT c_client::function_3c5e55(s_gateway *task, dword status)
{
	s_answer answer;
	s_element elements[10];
	s_search search;
	memset(&answer, 0, sizeof(answer));
	memset(elements, 0, sizeof(elements));
	answer.status = status;
	memset(&search, 0, sizeof(search));
	if (status == 200)
	{
		search.path = data_466d28;
		search.depth = 3;
	}
	else
	{
		search.path = data_466d34;
		search.depth = 5;
	}
	search.elements = elements;
	search.size = 10;
	function_3c59c7(task->buffer, &search, &answer);
	if (search.found == 0)
		answer.result = BAD_ANSWER;
	return answer.result;
}
