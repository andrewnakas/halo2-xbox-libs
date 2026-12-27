// Online library: the last two requests to the ticket service: for a ticket to one more service, and the proof that goes to it.
// They belong to the source of 3c2559 and match only behind it: the compiler has to see that the functions there keep no pointer
// to the key. This file therefore includes that source; when the two are moved to its end, this file goes.
// @flags /O1 /Oi
#include "3c2559.cpp"
// @symbol _memmove 0x320890
// @symbol _strchr 0x3219f0
// @symbol __alloca_probe 0x320560

struct c_ticket_client : c_client
{
	long function_3c4ad8(s_ticket *console_ticket, byte *out, dword *size, s_services_ticket *ticket);
	long function_3c4e48(s_services_ticket *ticket, int64 *time, byte *data, dword data_size, byte *out, dword *size);
};

extern const int64 data_466ca8;

long c_ticket_client::function_3c4ad8(s_ticket *console_ticket, byte *out, dword *size, s_services_ticket *ticket)
{
	long result;
	char name[16];
	s_arena arena;
	s_checksum checksum;
	s_request message;
	s_key key;
	struct { dword options; s_item_list item; dword size; byte *data; s_kerberos_ticket *decoded; } local;
	local.decoded = 0;
	open_arena(&arena, _alloca(3000), 3000, out, *size);
	memset(&local.item, 0, sizeof(local.item));
	memset(&checksum, 0, sizeof(checksum));
	arena.client = this;
	memset(&message, 0, sizeof(message));
	memcpy(ticket->server_realm, console_ticket->server_realm, sizeof(ticket->server_realm));
	function_3c262e(&message.body.till, 0, &data_466ca8);
	function_3c262e((s_time *)message.body.renew_till, 0, &data_466ca8);
	function_3cd0c0(&message.body.nonce, 4);
	message.body.encryptions = data_466ca0;
	if (function_3c1133(name, sizeof(name), "S%u", ticket->count <= COUNT_OF_SIMPLE_LIST ? ticket->ids[0] : ticket->short_ids[0] ? ticket->short_ids[0] : ticket->long_ids[0]) < 0)
		goto failed;
	if (function_3c3057(&arena, &message.body.service, NAME_SERVICE, "sg", name) != 0)
		goto failed;
	message.body.flags |= BODY_HAS_SERVICE;
	local.options = function_3c2702(OPTION_CANONICALIZE);
	message.body.option_bits = 32;
	message.body.options = &local.options;
	message.body.realm = (const char *)ticket->server_realm;
	key.kind = RC4_HMAC;
	key.size = 16;
	key.data = console_ticket->key;
	open_section(&arena);
	result = function_3c3205(&arena, &message.body, &checksum);
	if (FAILED(result))
		goto close;
	if (function_3c2fb9(&arena, console_ticket->ticket, console_ticket->ticket_size, TYPE_TICKET, (void **)&local.decoded) != 0)
		goto not_built;
	function_3c2722(&((int64 *)ticket->request_times)[ticket->request_count]);
	if (function_3c4956(&arena, console_ticket->client_name, console_ticket->client_realm, &key, message.body.nonce, &((int64 *)ticket->request_times)[ticket->request_count], local.decoded, 0, &checksum, 1, &local.item.item.size, &local.item.item.data) != 0)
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
		dword block = arena.spare_size >= local.item.item.size ? 0 : (dword)_alloca(local.item.item.size);
		copy = (byte *)block;
	}
	item_size = local.item.item.size;
	if (copy == 0)
		copy = arena.spare;
	memcpy(copy, local.item.item.data, item_size);
	close_section(&arena);
	RESTORE(&arena, &local.item.item.data, copy, item_size);
	local.item.next = 0;
	local.item.item.type = ITEM_TICKET_REQUEST;
	message.flags |= REQUEST_HAS_ITEMS;
	message.items = &local.item;
	result = function_3c34b5(&arena, 0, &message.items);
	if (FAILED(result))
		goto done;
	result = function_3c2c49(&arena, &key, message.body.nonce, &message.items);
	if (FAILED(result))
		goto done;
	if (FAILED(function_3c3aff(&arena, &key, console_ticket, message.body.nonce, ticket, &message.items)))
		goto failed;
	local.size = *size;
	local.data = out;
	message.version = KERBEROS_VERSION;
	message.type = KRB_TGS_REQ;
	if (function_3c2e3f(&arena, &message, TYPE_TGS_REQ, &local.size, &local.data) != 0)
	{
failed:
		result = NOT_BUILT;
		goto done;
	}
	*size = local.size;
	ticket->nonces[ticket->request_count] = message.body.nonce;
	ticket->request_count++;
	result = 0;
done:
	return result;
}

long c_ticket_client::function_3c4e48(s_services_ticket *ticket, int64 *time, byte *data, dword data_size, byte *out, dword *size)
{
	long result = 0;
	s_kerberos_ticket *decoded = 0;
	s_arena arena;
	s_key key;
	s_checksum checksum;
	byte *place;
	open_arena(&arena, _alloca(2000), 2000, out, *size);
	arena.client = this;
	function_3c2722(time);
	key.kind = RC4_HMAC;
	key.size = 16;
	key.data = ticket->key;
	if (function_3c2fb9(&arena, ticket->ticket, ticket->ticket_size, TYPE_TICKET, (void **)&decoded) != 0)
	{
		result = NOT_BUILT;
		goto done;
	}
	memset(&checksum, 0, sizeof(checksum));
	checksum.kind = DATA_FOR_SERVICE;
	checksum.data = data;
	checksum.size = data_size;
	place = out;
	{
		dword left = *size;
		if (function_3c4956(&arena, ticket->client_name, ticket->client_realm, &key, 0, time, decoded, OPTION_MUTUAL, &checksum, 0, &left, &place) != 0)
			result = NOT_BUILT;
		else
			*size = left;
	}
done:
	return result;
}
