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
	long function_3c4ad8(s_console_task *console, byte *out, dword *size, s_service_task *ticket);
	long function_3c4e48(s_service_task *ticket, int64 *time, byte *data, dword data_size, byte *out, dword *size);
};

extern const int64 data_466ca8;

long c_ticket_client::function_3c4ad8(s_console_task *console, byte *out, dword *size, s_service_task *ticket)
{
	long result;
	char name[16];
	s_arena arena;
	s_checksum checksum;
	s_request message;
	s_key key;
	struct { dword options; s_proof item; dword size; byte *data; s_ticket *part; } local;
	local.part = 0;
	open_arena(&arena, _alloca(3000), 3000, out, *size);
	memset(&local.item, 0, sizeof(local.item));
	memset(&checksum, 0, sizeof(checksum));
	arena.client = this;
	memset(&message, 0, sizeof(message));
	memcpy(ticket->unknown_2a0, console->realm, sizeof(ticket->unknown_2a0));
	function_3c262e(&message.body.till, 0, &data_466ca8);
	function_3c262e((s_time *)message.body.unknown_3c, 0, &data_466ca8);
	function_3cd0c0(&message.body.nonce, 4);
	message.body.encryptions = data_466ca0;
	if (function_3c1133(name, sizeof(name), "S%u", ticket->count <= 12 ? ticket->ids[0] : ticket->short_ids[0] ? ticket->short_ids[0] : ticket->long_ids[0]) < 0)
		goto failed;
	if (function_3c3057(&arena, &message.body.service, 2, "sg", name) != 0)
		goto failed;
	message.body.flags |= 0x40;
	local.options = function_3c2702(0x10000);
	message.body.option_bits = 32;
	message.body.options = &local.options;
	message.body.realm = (const char *)ticket->unknown_2a0;
	key.kind = 0x17;
	key.size = 16;
	key.data = console->ticket_key;
	open_section(&arena);
	result = function_3c3205(&arena, &message.body, &checksum);
	if (FAILED(result))
		goto close;
	if (function_3c2fb9(&arena, console->ticket, console->ticket_size, 0x1d, (void **)&local.part) != 0)
		goto not_built;
	function_3c2722(&((int64 *)ticket->unknown_098)[ticket->type_count]);
	if (function_3c4956(&arena, console->service, console->name, &key, message.body.nonce, &((int64 *)ticket->unknown_098)[ticket->type_count], local.part, 0, &checksum, 1, &local.item.item.size, &local.item.item.data) != 0)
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
	local.item.item.type = 1;
	message.flags |= 0x80;
	message.items = &local.item;
	result = function_3c34b5(&arena, 0, &message.items);
	if (FAILED(result))
		goto done;
	result = function_3c2c49(&arena, &key, message.body.nonce, &message.items);
	if (FAILED(result))
		goto done;
	if (FAILED(function_3c3aff(&arena, &key, console, message.body.nonce, ticket, &message.items)))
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
	ticket->types[ticket->type_count] = message.body.nonce;
	ticket->type_count++;
	result = 0;
done:
	return result;
}

long c_ticket_client::function_3c4e48(s_service_task *ticket, int64 *time, byte *data, dword data_size, byte *out, dword *size)
{
	long result = 0;
	s_ticket *part = 0;
	s_arena arena;
	s_key key;
	s_checksum checksum;
	byte *place;
	open_arena(&arena, _alloca(2000), 2000, out, *size);
	arena.client = this;
	function_3c2722(time);
	key.kind = 0x17;
	key.size = 16;
	key.data = ticket->ticket_key;
	if (function_3c2fb9(&arena, ticket->ticket, ticket->ticket_size, 0x1d, (void **)&part) != 0)
	{
		result = NOT_BUILT;
		goto done;
	}
	memset(&checksum, 0, sizeof(checksum));
	checksum.kind = -131;
	checksum.data = data;
	checksum.size = data_size;
	place = out;
	{
		dword left = *size;
		if (function_3c4956(&arena, ticket->service, ticket->name, &key, 0, time, part, 0x20000000, &checksum, 0, &left, &place) != 0)
			result = NOT_BUILT;
		else
			*size = left;
	}
done:
	return result;
}
