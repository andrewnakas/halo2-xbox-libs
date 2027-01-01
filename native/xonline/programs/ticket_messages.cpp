// The program about the messages of Kerberos that no logon has, though the library can code them (src/xonline/asn1_*.cpp and kerberos_*.cpp): tickets that
// are forwarded, a request with everything in it that may be there, and answers in forms that a server may choose, but the ones here do not: values in
// parts, lengths that are not told, fractions of a second. The last part has the packed rules, which put values one after the other without a whole byte
// for each; this library has no messages of that kind, so there the types are ours. Begin with ticket_messages.
#include "made_up_service.h"
#include "xonline_asn1.h"

static const dword k_services[] = { k_service_content };
static const dword k_timeout = 30000;
// Types of the coder that have no name in the library, because nothing there writes them.
static const dword k_type_forwarded_part = 4, k_type_forwarded = 37;
#define MANY(array) (sizeof(array) / sizeof((array)[0]))

// An arena for one message: a cleared block of memory, of which the coder takes what it needs.
struct s_memory : s_ticket_memory
{
	byte block[0x2000];
	s_memory()
	{
		memset(this, 0, sizeof(*this));
		start = next = block;
		end = block + sizeof(block);
		client = &g_online;
	}
};

static void note_long(const char *what, const void *data, dword size)
{
	for (dword at = 0; at < size; at += 200)
		note_bytes(what, (const byte *)data + at, MIN(size - at, 200));
}

// ---- messages that are written

static char g_realm[] = "TICKETS.EXAMPLE", g_other_realm[] = "OTHER.EXAMPLE", g_player[] = "player one", g_service[] = "service", g_host[] = "host.example";
static byte g_key[16] = "a made-up key..", g_address[4] = { 192, 0, 2, 1 }, g_other_address[4] = { 192, 0, 2, 2 }, g_secret[40] = "this would be encrypted",
	g_flags[4] = { 0x50, 0x80, 0, 0 };
static s_string_list g_host_name = { 0, g_host }, g_service_name = { &g_host_name, g_service }, g_player_name = { 0, g_player };
static s_typed_bytes_list g_second_address = { 0, { 2, { sizeof(g_other_address), g_other_address } } },
	g_addresses = { &g_second_address, { 2, { sizeof(g_address), g_address } } };
static const s_principal k_player = { 1, &g_player_name }, k_service = { 2, &g_service_name };
static const s_typed_bytes k_key = { 23, { sizeof(g_key), g_key } };
static const s_encrypted k_encrypted = { { k_encrypted_has_version }, 23, 3, { sizeof(g_secret), g_secret } };

static s_asn1_time time_of(byte hour, word milliseconds, byte utc, short offset)
{
	s_asn1_time made = { 2004, 11, 9, hour, 30, 15, milliseconds, utc, offset };
	return made;
}

static void write_message(const char *what, dword type, const void *value)
{
	s_memory memory;
	dword size = 0;
	byte *data = 0;
	long result = kerberos_encode(&memory, value, type, &size, &data);
	note("%s: %x, %u bytes", what, result, size);
	note_long("they are", data, size);
}

// Two tickets, the second one with an extension: a further number with bytes.
static s_kerberos_ticket_list *two_tickets()
{
	static s_kerberos_ticket_list list[2];
	for (long i = 0; i < 2; i++)
	{
		s_kerberos_ticket made = { { (byte)(i == 1 ? k_ticket_has_extensions : 0) }, 5, g_realm, k_service, k_encrypted, &g_second_address };
		list[i].next = i == 0 ? &list[1] : 0;
		list[i].value = made;
	}
	return list;
}

// Tickets that are handed on to another computer, and what goes with them under a key of their own.
static void forwarded_tickets()
{
	static s_ticket_info_list known[2];
	s_ticket_info *all = &known[0].value;
	known[0].next = &known[1];
	all->present[0] = 0xff;                            // all that may be there
	all->present[1] = k_info_has_server | k_info_has_addresses;
	all->key = k_key;
	all->realm = g_other_realm;
	all->client = k_player;
	all->flags.length = 32;
	all->flags.data = g_flags;
	all->authenticated = time_of(1, 0, 1, 0);
	all->start = time_of(2, 500, 0, 210);
	all->end = time_of(3, 250, 0, 60);
	all->renewal = time_of(4, 125, 0, -210);
	all->server_realm = g_realm;
	all->server = k_service;
	all->addresses = &g_addresses;
	known[1].value.key = k_key;                        // and only what has to be
	s_credentials_part part = { { k_credentials_has_nonce | k_credentials_has_time | k_credentials_has_microseconds | k_credentials_has_sender
		| k_credentials_has_receiver }, known, 0x12345678, time_of(5, 0, 1, 0), 123456, g_addresses.value, g_second_address.value };
	write_message("what goes with forwarded tickets", k_type_forwarded_part, &part);
	s_credentials message = { 5, 22, two_tickets(), k_encrypted };
	write_message("forwarded tickets", k_type_forwarded, &message);
}

// A request for a ticket with all that may be in one, and the proof of who asks, which here has a key, a number and an authorization, too.
static void request_with_everything()
{
	static s_int_list last_kind = { 0, 23 }, kinds = { &last_kind, -133 };
	static s_kerberos_request request;
	s_kerberos_request_body *body = &request.body;
	request.present[0] = k_request_has_items;
	request.version = 5;
	request.type = KRB_TGS_REQ;
	request.preauthentication = &g_addresses;
	body->present[0] = k_body_has_client | k_body_has_server | k_body_has_start | k_body_has_renewal | k_body_has_addresses
		| k_body_has_authorization | k_body_has_tickets;
	body->options.length = 32;
	body->options.data = g_flags;
	body->client = k_player;
	body->realm = g_realm;
	body->server = k_service;
	body->start = time_of(1, 0, 1, 0);
	body->end = time_of(2, 0, 1, 0);
	body->renewal = time_of(3, 0, 1, 0);
	body->nonce = -2;
	body->encryptions = &kinds;
	body->addresses = &g_addresses;
	body->authorization = k_encrypted;
	body->tickets = two_tickets();
	write_message("a request with everything", k_type_tgs_req, &request);
	s_authenticator proof = { { k_authenticator_has_checksum | k_authenticator_has_key | k_authenticator_has_sequence | k_authenticator_has_authorization }, 5,
		g_realm, k_player, k_key, 123456, time_of(1, 0, 1, 0), k_key, 0xfedcba98, &g_addresses };
	write_message("a proof with everything", k_type_authenticator, &proof);
}

// ---- messages that are read

static void note_time(const char *what, const s_asn1_time *time)
{
	note("%s: %u-%u-%u %u:%u:%u and %u ms, UTC %u, offset %d", what, time->year, time->month, time->day, time->hour, time->minute, time->second,
		time->milliseconds, time->utc, time->offset);
}

static void note_list(const char *what, const s_typed_bytes_list *entry)
{
	for (; entry != 0; entry = entry->next)
	{
		note("%s: of the type %d", what, entry->value.type);
		note_bytes("its bytes", entry->value.data.data, entry->value.data.length);
	}
}

static void note_reply_part(const s_kerberos_reply_part *part)
{
	note("the part of an answer: %x, nonce %x, realm %s, server %s", part->present[0], part->nonce, part->realm, part->server.names->value);
	note_bytes("its key", part->key.data.data, part->key.data.length);
	note("bits: %u", part->flags.length);
	note_bytes("they are", part->flags.data, (part->flags.length + 7) >> 3);
	note_time("the last request", &part->last_request->value.time);
	note_time("the logon", &part->authenticated);
	note_time("from", &part->start);
	note_time("until", &part->end);
	note_time("at the latest", &part->renewal);
	note_time("the key is good until", &part->key_expiration);
	note_list("an address", part->addresses);
	note_list("an item", part->preauthentication);
}

// Reads the messages that a page of the service gives: for each one its type, its size and its bytes, up to whole dwords.
static void read_messages()
{
	dword room = 0x1000, size = 0;
	s_request *request = 0;
	byte *data = 0;
	note("web_request_send: %x", g_online.web_request_send(k_service_content, 0, "/made-up/messages", 0, &room, 0, 0, 0, 0, k_timeout, g_logon_event, 0,
		&request));
	if (request == 0)
		return;
	note("it ends: %x", play_until_end(request));
	g_online.web_request_get_results(request, &data, &size, 0, 0, 0, 0);
	for (dword at = 0; at < size; )
	{
		s_memory memory;
		dword type = *(dword *)(data + at), bytes = *(dword *)(data + at + 4);
		void *value = 0;
		note("a message of the type %u: %x", type, kerberos_decode(&memory, data + at + 8, bytes, type, &value));
		if (value != 0 && type == k_type_tgs_rep_part)
			note_reply_part((s_kerberos_reply_part *)value);
		else if (value != 0 && type == k_type_ap_rep_part)
		{
			const s_application_reply_part *part = (const s_application_reply_part *)value;
			note("the receipt of a service: %x, microseconds %d, number %x", part->present[0], part->client_microseconds, part->sequence);
			note_time("its time", &part->client_time);
		}
		else if (value != 0 && type == k_type_ticket)
		{
			const s_kerberos_ticket *ticket = (const s_kerberos_ticket *)value;
			note("a ticket: %x, version %d, realm %s", ticket->present[0], ticket->version, ticket->realm);
			note_bytes("its data", ticket->data.data.data, ticket->data.data.length);
			note_list("an extension", ticket->extensions);
		}
		at += 8 + ALIGNED(bytes);
	}
	close_task(request);
}

// ---- the packed rules

// A date in 21 bits: five for the day, four for the month, twelve for the year.
struct s_packed_date { dword day, month, year; };
static const dword k_date_bits[3] = { 5, 4, 12 };

// Writes a number in so many bits. Returns 0 if it needs more.
static long write_bits(s_encoder *to, dword value, dword bits)
{
	if (value >> bits != 0)
	{
		asn1_encoder_set_error(to, ASN1_ERR_LARGE);
		return 0;
	}
	byte bytes[4];
	for (long i = 0; i < 4; i++)
		bytes[i] = (byte)(value << (32 - bits) >> (24 - 8 * i));
	if (!asn1_encoder_reserve(to, 4))
		return 0;
	asn1_copy_bits(to->at, to->bit, bytes, 0, bits);
	bits += to->bit;
	to->at += bits >> 3;
	to->bit = bits & 7;
	return 1;
}

static long read_bits(s_decoder *from, dword *value, dword bits)
{
	byte bytes[4] = { 0, 0, 0, 0 };
	if (!asn1_has_bits(from, bits))
		return 0;
	asn1_copy_bits(bytes, 0, from->at, from->bit, bits);
	*value = (dword)(bytes[0] << 24 | bytes[1] << 16 | bytes[2] << 8 | bytes[3]) >> (32 - bits);
	bits += from->bit;
	from->at += bits >> 3;
	from->bit = bits & 7;
	return 1;
}

static long __stdcall write_date(s_encoder *to, const s_packed_date *date)
{
	const dword *values = &date->day;
	for (dword i = 0; i < MANY(k_date_bits); i++)
		if (!write_bits(to, values[i], k_date_bits[i]))
			return 0;
	return 1;
}

static long __stdcall read_date(s_decoder *from, s_packed_date *date)
{
	dword *values = &date->day;
	for (dword i = 0; i < MANY(k_date_bits); i++)
		if (!read_bits(from, &values[i], k_date_bits[i]))
			return 0;
	return 1;
}

// A date as a message inside of a message: an encoder of its own writes it, and its bytes follow their number.
static long __stdcall write_wrapped_date(s_encoder *to, const s_packed_date *date)
{
	s_encoder *inner;
	if (asn1_encoder_create(to->arena, to->module, &inner, 0, 0, to) != 0 || !write_date(inner, date))
		return 0;
	asn1_finish_packed_encoding(inner);
	if (!write_bits(to, inner->length, 8))
		return 0;
	for (dword i = 0; i < inner->length; i++)
		if (!write_bits(to, inner->buffer[i], 8))
			return 0;
	asn1_encoder_close(inner);
	return 1;
}

// A message with nothing in it becomes a zero byte.
static long __stdcall write_nothing(s_encoder *to, const void *) { return asn1_encoder_reserve(to, 1); }
static long __stdcall read_nothing(s_decoder *, void *) { return 1; }

enum { k_date, k_wrapped_date, k_nothing, k_packed_type_count };
static const void *const k_packed_writers[k_packed_type_count] = { (const void *)write_date, (const void *)write_wrapped_date, (const void *)write_nothing };
static const void *const k_packed_readers[k_packed_type_count] = { (const void *)read_date, 0, (const void *)read_nothing };
static const release_type k_packed_releasers[k_packed_type_count] = { 0 };
static const dword k_packed_sizes[k_packed_type_count] = { sizeof(s_packed_date), sizeof(s_packed_date), sizeof(dword) };

static void write_and_read_packed(s_asn_module *module, dword type, s_packed_date date)
{
	s_memory memory;
	s_encoder *encoder;
	s_decoder *decoder;
	s_packed_date *found = 0;
	asn1_encoder_create(&memory, module, &encoder, 0, 0, 0);
	note("packed, type %u: %d", type, asn1_encode(encoder, &date, type, k_coder_own_buffer, 0, 0));
	if (encoder->length == 0)
		return;
	note_bytes("the message", encoder->buffer, encoder->length);
	if (module->read[type] == 0)
		return;
	asn1_decoder_create(&memory, module, &decoder, 0, 0, 0);
	note("it is read: %d", asn1_decode(decoder, (void **)&found, type, k_coder_set_buffer, encoder->buffer, encoder->length));
	if (found != 0 && type == k_date)
		note("day %u, month %u, year %u", found->day, found->month, found->year);
}

// Copies up to 40 bits between all places in a byte, and makes one digest of all results.
static void copy_bits()
{
	static byte results[8 * 8 * 41][8];
	byte from[8];
	dword n = 0;
	for (dword i = 0; i < sizeof(from); i++)
		from[i] = (byte)(i * 0x35 + 0x9b);
	memset(results, 0, sizeof(results));
	for (dword to_bit = 0; to_bit < 8; to_bit++)
		for (dword from_bit = 0; from_bit < 8; from_bit++)
			for (dword count = 0; count <= 40; count++, n++)
			{
				asn1_copy_bits(results[n], to_bit, from, from_bit, count);
				dword end = to_bit + count;            // what lies behind the last bit has no meaning
				results[n][end >> 3] &= g_asn1_first_bits_2[end & 7];
			}
	note_digest("copies of bits", results, sizeof(results));
}

static void packed_rules()
{
	s_asn_module module;
	s_packed_date good = { 9, 11, 2004 }, bad = { 32, 11, 2004 };
	memset(&module, 0, sizeof(module));
	asn1_init_module(&module, 0x10000, k_rules_packed, 0, k_packed_type_count, k_packed_writers, k_packed_readers, k_packed_releasers, k_packed_sizes, 0);
	write_and_read_packed(&module, k_date, good);
	write_and_read_packed(&module, k_wrapped_date, good);
	write_and_read_packed(&module, k_wrapped_date, bad);
	write_and_read_packed(&module, k_nothing, good);
	copy_bits();
}

void ticket_messages()
{
	if (start_signed_in(k_services, 1))
	{
		forwarded_tickets();
		request_with_everything();
		read_messages();
		packed_rules();
	}
	stop_signed_in();
}
