// Online library: the Kerberos messages of the logon as ASN.1: the module with its tables, and one function for each structure that is
// read. kerberos_decode (kerberos.cpp) begins: it calls asn1_decode, which finds the function of a type k_type_.. in the table
// g_kerberos_readers; that one calls the functions of the members. The structures are in xonline_asn1.h, and RFC 4120 has their
// description. Each function reads the value at the place where `from` stands and returns 1, or 0 at the first thing that is wrong; the
// error stands in the decoder then (ASN1_ERR_..). Tag 0 as an argument means the tag of the type itself. Values may come in all ways that
// BER allows. A function for a list or a member with a tag of its own is written out for each use, as in the original.
// @flags /O1 /Oi
#include "xonline_asn1.h"

#define k_module_version 0x10000                // not used by the coder
#define k_module_flags 0x1000                   // ASN1FLAGS_NOASSERT; nothing here looks at it
#define k_module_name 0x3562726b                // the bytes "krb5"
#define k_kerberos_type_count 51

// one member of a structure with its own tag around it; leaves the function with 0 if something is wrong
#define READ_FIELD(tag, call) \
	if (!asn1_open_structure(body, tag, &item, &item_end)) \
		return 0; \
	if (!(call)) \
		return 0; \
	if (!asn1_close_structure(body, item, item_end)) \
		return 0;

// the body of a reader that puts a tag of its own around another type
#define READ_WHOLE(own_tag, function) \
	s_decoder *body; \
	byte *body_end; \
	if (!asn1_open_structure(from, tag ? tag : own_tag, &body, &body_end)) \
		return 0; \
	if (!function(body, 0, value)) \
		return 0; \
	if (!asn1_close_structure(from, body, body_end)) \
		return 0; \
	return 1;

extern const void *const g_kerberos_writers[], *const g_kerberos_readers[];   // one entry for each type
extern const release_type g_kerberos_releasers[];                             // none is used
extern const dword g_kerberos_type_sizes[];

// Describes the Kerberos messages to the ASN.1 coder: DER rules and the tables with the functions of the 51 types.
// @retail 0x3bbd36
void __stdcall kerberos_init_module(s_asn_module *module)
{
	asn1_init_module(module, k_module_version, k_rules_der, k_module_flags, k_kerberos_type_count, g_kerberos_writers, g_kerberos_readers, g_kerberos_releasers, g_kerberos_type_sizes, k_module_name);
}

// Reads the parts of a principal's name into a list.
// @retail 0x3bbe52
static long __stdcall kerberos_read_names(s_decoder *from, dword tag, s_string_list **value)
{
	s_decoder *outer, *body;
	byte *outer_end, *body_end;
	dword next;
	if (!asn1_open_structure(from, tag ? tag : CONTEXT(1), &outer, &outer_end))
		return 0;
	if (!asn1_open_structure(outer, k_tag_sequence, &body, &body_end))
		return 0;
	s_string_list **entry = value;
	while (asn1_has_more(body, body_end))
	{
		if (!asn1_peek_tag(body, &next))
			return 0;
		*entry = (s_string_list *)asn1_allocate(body, sizeof(s_string_list));
		if (*entry == 0)
			return 0;
		if (!asn1_read_string(body, k_tag_general_string, &(*entry)->value))
			return 0;
		entry = &(*entry)->next;
	}
	*entry = 0;
	if (!asn1_close_structure(outer, body, body_end))
		return 0;
	if (!asn1_close_structure(from, outer, outer_end))
		return 0;
	return 1;
}

// Reads a number and a time: an entry of the list of last requests.
// @retail 0x3bbf0d
static long __stdcall kerberos_read_typed_time(s_decoder *from, dword tag, s_typed_time *value)
{
	s_decoder *body, *item;
	byte *body_end, *item_end;
	if (!asn1_open_structure(from, tag ? tag : k_tag_sequence, &body, &body_end))
		return 0;
	READ_FIELD(CONTEXT(0), asn1_read_int(item, k_tag_integer, &value->type));
	READ_FIELD(CONTEXT(1), asn1_read_time(item, k_tag_generalized_time, &value->time));
	if (!asn1_close_structure(from, body, body_end))
		return 0;
	return 1;
}

// Reads a number and bytes with the tags 0 and 1: a key, or an address.
// @retail 0x3bbfc9
static long __stdcall kerberos_read_typed_bytes(s_decoder *from, dword tag, s_typed_bytes *value)
{
	s_decoder *body, *item;
	byte *body_end, *item_end;
	if (!asn1_open_structure(from, tag ? tag : k_tag_sequence, &body, &body_end))
		return 0;
	READ_FIELD(CONTEXT(0), asn1_read_int(item, k_tag_integer, &value->type));
	READ_FIELD(CONTEXT(1), asn1_read_bytes(item, k_tag_octet_string, &value->data));
	if (!asn1_close_structure(from, body, body_end))
		return 0;
	return 1;
}

// Reads a list of numbers with bytes: addresses, or the extensions of a ticket.
// @retail 0x3bc085
static long __stdcall kerberos_read_typed_bytes_list(s_decoder *from, dword tag, s_typed_bytes_list **value)
{
	s_decoder *body;
	byte *body_end;
	dword next;
	if (!asn1_open_structure(from, tag ? tag : k_tag_sequence, &body, &body_end))
		return 0;
	s_typed_bytes_list **entry = value;
	while (asn1_has_more(body, body_end))
	{
		if (!asn1_peek_tag(body, &next))
			return 0;
		*entry = (s_typed_bytes_list *)asn1_allocate(body, sizeof(s_typed_bytes_list));
		if (*entry == 0)
			return 0;
		if (!kerberos_read_typed_bytes(body, 0, &(*entry)->value))
			return 0;
		entry = &(*entry)->next;
	}
	*entry = 0;
	if (!asn1_close_structure(from, body, body_end))
		return 0;
	return 1;
}

// Reads the list of last requests.
// @retail 0x3bc10e
static long __stdcall kerberos_read_typed_time_list(s_decoder *from, dword tag, s_typed_time_list **value)
{
	s_decoder *body;
	byte *body_end;
	dword next;
	if (!asn1_open_structure(from, tag ? tag : k_tag_sequence, &body, &body_end))
		return 0;
	s_typed_time_list **entry = value;
	while (asn1_has_more(body, body_end))
	{
		if (!asn1_peek_tag(body, &next))
			return 0;
		*entry = (s_typed_time_list *)asn1_allocate(body, sizeof(s_typed_time_list));
		if (*entry == 0)
			return 0;
		if (!kerberos_read_typed_time(body, 0, &(*entry)->value))
			return 0;
		entry = &(*entry)->next;
	}
	*entry = 0;
	if (!asn1_close_structure(from, body, body_end))
		return 0;
	return 1;
}

// Reads the name of a user or service: its type and its parts.
// @retail 0x3bc197
static long __stdcall kerberos_read_principal(s_decoder *from, dword tag, s_principal *value)
{
	s_decoder *body, *item;
	byte *body_end, *item_end;
	if (!asn1_open_structure(from, tag ? tag : k_tag_sequence, &body, &body_end))
		return 0;
	READ_FIELD(CONTEXT(0), asn1_read_int(item, k_tag_integer, &value->type));
	if (!kerberos_read_names(body, 0, &value->names))
		return 0;
	if (!asn1_close_structure(from, body, body_end))
		return 0;
	return 1;
}

// Reads an item for the preauthentication (PA-DATA): like a number with bytes, but with the tags 1 and 2.
// @retail 0x3bc225
static long __stdcall kerberos_read_item(s_decoder *from, dword tag, s_typed_bytes *value)
{
	s_decoder *body, *item;
	byte *body_end, *item_end;
	if (!asn1_open_structure(from, tag ? tag : k_tag_sequence, &body, &body_end))
		return 0;
	READ_FIELD(CONTEXT(1), asn1_read_int(item, k_tag_integer, &value->type));
	READ_FIELD(CONTEXT(2), asn1_read_bytes(item, k_tag_octet_string, &value->data));
	if (!asn1_close_structure(from, body, body_end))
		return 0;
	return 1;
}

// Reads an error message (KRB-ERROR). Optional members, here and below: the next tag tells whether one is there, and a bit in `present`
// notes it.
// @retail 0x3bc2e1
long __stdcall kerberos_read_error(s_decoder *from, dword tag, s_kerberos_error *value)
{
	s_decoder *outer, *body, *item;
	byte *outer_end, *body_end, *item_end;
	dword next;
	if (!asn1_open_structure(from, tag ? tag : APPLICATION(30), &outer, &outer_end))
		return 0;
	if (!asn1_open_structure(outer, k_tag_sequence, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), asn1_read_int(item, k_tag_integer, &value->version));
	READ_FIELD(CONTEXT(1), asn1_read_int(item, k_tag_integer, &value->type));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(2))
	{
		value->present[0] |= k_error_has_client_time;
		READ_FIELD(CONTEXT(2), asn1_read_time(item, k_tag_generalized_time, &value->client_time));
	}
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(3))
	{
		value->present[0] |= k_error_has_client_microseconds;
		READ_FIELD(CONTEXT(3), asn1_read_int(item, k_tag_integer, &value->client_microseconds));
	}
	READ_FIELD(CONTEXT(4), asn1_read_time(item, k_tag_generalized_time, &value->server_time));
	READ_FIELD(CONTEXT(5), asn1_read_int(item, k_tag_integer, &value->server_microseconds));
	READ_FIELD(CONTEXT(6), asn1_read_int(item, k_tag_integer, &value->error));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(7))
	{
		value->present[0] |= k_error_has_client_realm;
		READ_FIELD(CONTEXT(7), asn1_read_string(item, k_tag_general_string, &value->client_realm));
	}
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(8))
	{
		value->present[0] |= k_error_has_client;
		READ_FIELD(CONTEXT(8), kerberos_read_principal(item, 0, &value->client));
	}
	READ_FIELD(CONTEXT(9), asn1_read_string(item, k_tag_general_string, &value->realm));
	READ_FIELD(CONTEXT(10), kerberos_read_principal(item, 0, &value->server));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(11))
	{
		value->present[0] |= k_error_has_text;
		READ_FIELD(CONTEXT(11), asn1_read_text(item, k_tag_general_string, &value->text));
	}
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(12))
	{
		value->present[0] |= k_error_has_data;
		READ_FIELD(CONTEXT(12), asn1_read_bytes(item, k_tag_octet_string, &value->data));
	}
	if (!asn1_close_structure(outer, body, body_end))
		return 0;
	if (!asn1_close_structure(from, outer, outer_end))
		return 0;
	return 1;
}

// Reads encrypted data (EncryptedData): type of the encryption, version of the key if there is one, and the bytes.
// @retail 0x3bc77a
long __stdcall kerberos_read_encrypted(s_decoder *from, dword tag, s_encrypted *value)
{
	s_decoder *body, *item;
	byte *body_end, *item_end;
	dword next;
	if (!asn1_open_structure(from, tag ? tag : k_tag_sequence, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), asn1_read_int(item, k_tag_integer, &value->type));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(1))
	{
		value->present[0] |= k_encrypted_has_version;
		READ_FIELD(CONTEXT(1), asn1_read_int(item, k_tag_integer, &value->version));
	}
	READ_FIELD(CONTEXT(2), asn1_read_bytes(item, k_tag_octet_string, &value->data));
	if (!asn1_close_structure(from, body, body_end))
		return 0;
	return 1;
}

// Reads the list of items in the encrypted part of an answer (tag 12).
// @retail 0x3bc92d
static long __stdcall kerberos_read_reply_part_items(s_decoder *from, dword tag, s_typed_bytes_list **value)
{
	s_decoder *outer, *body;
	byte *outer_end, *body_end;
	dword next;
	if (!asn1_open_structure(from, tag ? tag : CONTEXT(12), &outer, &outer_end))
		return 0;
	if (!asn1_open_structure(outer, k_tag_sequence, &body, &body_end))
		return 0;
	s_typed_bytes_list **entry = value;
	while (asn1_has_more(body, body_end))
	{
		if (!asn1_peek_tag(body, &next))
			return 0;
		*entry = (s_typed_bytes_list *)asn1_allocate(body, sizeof(s_typed_bytes_list));
		if (*entry == 0)
			return 0;
		if (!kerberos_read_item(body, 0, &(*entry)->value))
			return 0;
		entry = &(*entry)->next;
	}
	*entry = 0;
	if (!asn1_close_structure(outer, body, body_end))
		return 0;
	if (!asn1_close_structure(from, outer, outer_end))
		return 0;
	return 1;
}

// Reads the list of items in an answer (tag 2).
// @retail 0x3bc9e7
static long __stdcall kerberos_read_reply_items(s_decoder *from, dword tag, s_typed_bytes_list **value)
{
	s_decoder *outer, *body;
	byte *outer_end, *body_end;
	dword next;
	if (!asn1_open_structure(from, tag ? tag : CONTEXT(2), &outer, &outer_end))
		return 0;
	if (!asn1_open_structure(outer, k_tag_sequence, &body, &body_end))
		return 0;
	s_typed_bytes_list **entry = value;
	while (asn1_has_more(body, body_end))
	{
		if (!asn1_peek_tag(body, &next))
			return 0;
		*entry = (s_typed_bytes_list *)asn1_allocate(body, sizeof(s_typed_bytes_list));
		if (*entry == 0)
			return 0;
		if (!kerberos_read_item(body, 0, &(*entry)->value))
			return 0;
		entry = &(*entry)->next;
	}
	*entry = 0;
	if (!asn1_close_structure(outer, body, body_end))
		return 0;
	if (!asn1_close_structure(from, outer, outer_end))
		return 0;
	return 1;
}

// Reads a ticket (Ticket).
// @retail 0x3bcaa1
long __stdcall kerberos_read_ticket(s_decoder *from, dword tag, s_kerberos_ticket *value)
{
	s_decoder *outer, *body, *item;
	byte *outer_end, *body_end, *item_end;
	dword next;
	if (!asn1_open_structure(from, tag ? tag : APPLICATION(1), &outer, &outer_end))
		return 0;
	if (!asn1_open_structure(outer, k_tag_sequence, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), asn1_read_int(item, k_tag_integer, &value->version));
	READ_FIELD(CONTEXT(1), asn1_read_string(item, k_tag_general_string, &value->realm));
	READ_FIELD(CONTEXT(2), kerberos_read_principal(item, 0, &value->server));
	READ_FIELD(CONTEXT(3), kerberos_read_encrypted(item, 0, &value->data));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(4))
	{
		value->present[0] |= k_ticket_has_extensions;
		READ_FIELD(CONTEXT(4), kerberos_read_typed_bytes_list(item, 0, &value->extensions));
	}
	if (!asn1_close_structure(outer, body, body_end))
		return 0;
	if (!asn1_close_structure(from, outer, outer_end))
		return 0;
	return 1;
}

// Reads what the answers AS-REP and TGS-REP have in common, which is all but the outer tag (KDC-REP).
// @retail 0x3bcc8f
static long __stdcall kerberos_read_reply(s_decoder *from, dword tag, s_kerberos_reply *value)
{
	s_decoder *body, *item;
	byte *body_end, *item_end;
	dword next;
	if (!asn1_open_structure(from, tag ? tag : k_tag_sequence, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), asn1_read_int(item, k_tag_integer, &value->version));
	READ_FIELD(CONTEXT(1), asn1_read_int(item, k_tag_integer, &value->type));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(2))
	{
		value->present[0] |= k_reply_has_items;
		if (!kerberos_read_reply_items(body, 0, &value->preauthentication))
			return 0;
	}
	READ_FIELD(CONTEXT(3), asn1_read_string(item, k_tag_general_string, &value->realm));
	READ_FIELD(CONTEXT(4), kerberos_read_principal(item, 0, &value->client));
	READ_FIELD(CONTEXT(5), kerberos_read_ticket(item, 0, &value->ticket));
	READ_FIELD(CONTEXT(6), kerberos_read_encrypted(item, 0, &value->data));
	if (!asn1_close_structure(from, body, body_end))
		return 0;
	return 1;
}

// Reads the encrypted part of an answer, after it was deciphered (EncKDCRepPart): key, times and service of the new ticket.
// @retail 0x3bceaa
static long __stdcall kerberos_read_reply_part(s_decoder *from, dword tag, s_kerberos_reply_part *value)
{
	s_decoder *body, *item;
	byte *body_end, *item_end;
	dword next;
	if (!asn1_open_structure(from, tag ? tag : k_tag_sequence, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), kerberos_read_typed_bytes(item, 0, &value->key));
	READ_FIELD(CONTEXT(1), kerberos_read_typed_time_list(item, 0, &value->last_request));
	READ_FIELD(CONTEXT(2), asn1_read_int(item, k_tag_integer, &value->nonce));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(3))
	{
		value->present[0] |= k_part_has_key_expiration;
		READ_FIELD(CONTEXT(3), asn1_read_time(item, k_tag_generalized_time, &value->key_expiration));
	}
	READ_FIELD(CONTEXT(4), asn1_read_bits(item, k_tag_bit_string, &value->flags));
	READ_FIELD(CONTEXT(5), asn1_read_time(item, k_tag_generalized_time, &value->authenticated));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(6))
	{
		value->present[0] |= k_part_has_start;
		READ_FIELD(CONTEXT(6), asn1_read_time(item, k_tag_generalized_time, &value->start));
	}
	READ_FIELD(CONTEXT(7), asn1_read_time(item, k_tag_generalized_time, &value->end));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(8))
	{
		value->present[0] |= k_part_has_renewal;
		READ_FIELD(CONTEXT(8), asn1_read_time(item, k_tag_generalized_time, &value->renewal));
	}
	READ_FIELD(CONTEXT(9), asn1_read_string(item, k_tag_general_string, &value->realm));
	READ_FIELD(CONTEXT(10), kerberos_read_principal(item, 0, &value->server));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(11))
	{
		value->present[0] |= k_part_has_addresses;
		READ_FIELD(CONTEXT(11), kerberos_read_typed_bytes_list(item, 0, &value->addresses));
	}
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(12))
	{
		value->present[0] |= k_part_has_items;
		if (!kerberos_read_reply_part_items(body, 0, &value->preauthentication))
			return 0;
	}
	if (!asn1_close_structure(from, body, body_end))
		return 0;
	return 1;
}

// Reads the answer of a service that was shown a ticket (AP-REP).
// @retail 0x3bd2c8
long __stdcall kerberos_read_application_reply(s_decoder *from, dword tag, s_application_reply *value)
{
	s_decoder *outer, *body, *item;
	byte *outer_end, *body_end, *item_end;
	if (!asn1_open_structure(from, tag ? tag : APPLICATION(15), &outer, &outer_end))
		return 0;
	if (!asn1_open_structure(outer, k_tag_sequence, &body, &body_end))
		return 0;
	READ_FIELD(CONTEXT(0), asn1_read_int(item, k_tag_integer, &value->version));
	READ_FIELD(CONTEXT(1), asn1_read_int(item, k_tag_integer, &value->type));
	READ_FIELD(CONTEXT(2), kerberos_read_encrypted(item, 0, &value->data));
	if (!asn1_close_structure(outer, body, body_end))
		return 0;
	if (!asn1_close_structure(from, outer, outer_end))
		return 0;
	return 1;
}

// Reads the encrypted part of that answer (EncAPRepPart).
// @retail 0x3bd402
long __stdcall kerberos_read_application_reply_part(s_decoder *from, dword tag, s_application_reply_part *value)
{
	s_decoder *outer, *body, *item;
	byte *outer_end, *body_end, *item_end;
	dword next;
	if (!asn1_open_structure(from, tag ? tag : APPLICATION(27), &outer, &outer_end))
		return 0;
	if (!asn1_open_structure(outer, k_tag_sequence, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), asn1_read_time(item, k_tag_generalized_time, &value->client_time));
	READ_FIELD(CONTEXT(1), asn1_read_int(item, k_tag_integer, &value->client_microseconds));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(2))
	{
		value->present[0] |= k_receipt_has_key;
		READ_FIELD(CONTEXT(2), kerberos_read_typed_bytes(item, 0, &value->key));
	}
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(3))
	{
		value->present[0] |= k_receipt_has_sequence;
		READ_FIELD(CONTEXT(3), asn1_read_unsigned(item, k_tag_integer, &value->sequence));
	}
	if (!asn1_close_structure(outer, body, body_end))
		return 0;
	if (!asn1_close_structure(from, outer, outer_end))
		return 0;
	return 1;
}

// Reads the answer to a logon (AS-REP).
// @retail 0x3bd5bc
long __stdcall kerberos_read_as_reply(s_decoder *from, dword tag, s_kerberos_reply *value)
{
	READ_WHOLE(APPLICATION(11), kerberos_read_reply)
}

// Reads the answer to a request for a ticket (TGS-REP).
// @retail 0x3bd60e
long __stdcall kerberos_read_tgs_reply(s_decoder *from, dword tag, s_kerberos_reply *value)
{
	READ_WHOLE(APPLICATION(13), kerberos_read_reply)
}

// Reads the encrypted part of an AS-REP.
// @retail 0x3bd660
long __stdcall kerberos_read_as_reply_part(s_decoder *from, dword tag, s_kerberos_reply_part *value)
{
	READ_WHOLE(APPLICATION(25), kerberos_read_reply_part)
}

// Reads the encrypted part of a TGS-REP. The caller tries it for the answer to a logon, too.
// @retail 0x3bd6b2
long __stdcall kerberos_read_tgs_reply_part(s_decoder *from, dword tag, s_kerberos_reply_part *value)
{
	READ_WHOLE(APPLICATION(26), kerberos_read_reply_part)
}
