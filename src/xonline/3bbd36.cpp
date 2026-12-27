// Online library: the Kerberos messages of the logon as ASN.1 (BER): the module with its tables, and one function for each
// structure that writes or reads it. Tag 0 as an argument means the tag of the type itself.
// Kerberos (RFC 4120) names the structures; the first bytes of one, present, say which of its optional members are there.
// @flags /O1 /Oi
#include "xonline_asn1.h"

#define ASN1_RULES_DER 0x400                  // one way only to write each value
#define ASN1_FLAGS_NO_ASSERT 0x1000
#define KERBEROS_TYPE_COUNT 0x33

extern const void *const g_kerberos_writers[], *const g_kerberos_readers[];   // one entry for each type
extern const release_type g_kerberos_releasers[];                             // none is used
extern const dword g_kerberos_type_sizes[];

// Describes the Kerberos messages to the ASN.1 coder: DER rules and the tables with the functions of the 51 types.
// @retail 0x3bbd36
void __stdcall kerberos_init_module(s_asn_module *module)
{
	asn1_init_module(module, 0x10000, ASN1_RULES_DER, ASN1_FLAGS_NO_ASSERT, KERBEROS_TYPE_COUNT, g_kerberos_writers, g_kerberos_readers, g_kerberos_releasers, g_kerberos_type_sizes, 0x3562726b);   // "krb5"
}

// Writes the list of numbers of an item of type 131.
// @retail 0x3bbd6c
static long __stdcall kerberos_write_item_131_list(s_encoder *to, dword tag, s_int_list **value)
{
	dword mark, list;
	if (!asn1_begin_structure(to, tag ? tag : CONTEXT(1), &mark))
		return 0;
	if (!asn1_begin_structure(to, TAG_SEQUENCE, &list))
		return 0;
	for (s_int_list *entry = *value; entry != 0; entry = entry->next)
		if (!asn1_write_int(to, TAG_INTEGER, entry->value))
			return 0;
	if (!asn1_end_structure(to, list))
		return 0;
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes the list of the encryption types that a request allows (etype).
// @retail 0x3bbddf
static long __stdcall kerberos_write_encryption_types(s_encoder *to, dword tag, s_int_list **value)
{
	dword mark, list;
	if (!asn1_begin_structure(to, tag ? tag : CONTEXT(8), &mark))
		return 0;
	if (!asn1_begin_structure(to, TAG_SEQUENCE, &list))
		return 0;
	for (s_int_list *entry = *value; entry != 0; entry = entry->next)
		if (!asn1_write_int(to, TAG_INTEGER, entry->value))
			return 0;
	if (!asn1_end_structure(to, list))
		return 0;
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// one member of a structure with its own tag around it
#define READ_FIELD(tag, call) \
	if (!asn1_open_structure(body, tag, &item, &item_end)) \
		return 0; \
	if (!(call)) \
		return 0; \
	if (!asn1_close_structure(body, item, item_end)) \
		return 0;

// Reads the parts of a principal's name into a list.
// @retail 0x3bbe52
static long __stdcall kerberos_read_names(s_decoder *from, dword tag, s_string_list **value)
{
	s_decoder *outer, *body;
	byte *outer_end, *body_end;
	dword next;
	if (!asn1_open_structure(from, tag ? tag : CONTEXT(1), &outer, &outer_end))
		return 0;
	if (!asn1_open_structure(outer, TAG_SEQUENCE, &body, &body_end))
		return 0;
	s_string_list **entry = value;
	while (asn1_has_more(body, body_end))
	{
		if (!asn1_peek_tag(body, &next))
			return 0;
		*entry = (s_string_list *)asn1_allocate(body, sizeof(s_string_list));
		if (*entry == 0)
			return 0;
		if (!asn1_read_string(body, TAG_GENERAL_STRING, &(*entry)->value))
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
	if (!asn1_open_structure(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
		return 0;
	READ_FIELD(CONTEXT(0), asn1_read_int(item, TAG_INTEGER, &value->type));
	READ_FIELD(CONTEXT(1), asn1_read_time(item, TAG_GENERALIZED_TIME, &value->time));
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
	if (!asn1_open_structure(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
		return 0;
	READ_FIELD(CONTEXT(0), asn1_read_int(item, TAG_INTEGER, &value->type));
	READ_FIELD(CONTEXT(1), asn1_read_bytes(item, TAG_OCTET_STRING, &value->data));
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
	if (!asn1_open_structure(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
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
	if (!asn1_open_structure(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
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
	if (!asn1_open_structure(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
		return 0;
	READ_FIELD(CONTEXT(0), asn1_read_int(item, TAG_INTEGER, &value->type));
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
	if (!asn1_open_structure(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
		return 0;
	READ_FIELD(CONTEXT(1), asn1_read_int(item, TAG_INTEGER, &value->type));
	READ_FIELD(CONTEXT(2), asn1_read_bytes(item, TAG_OCTET_STRING, &value->data));
	if (!asn1_close_structure(from, body, body_end))
		return 0;
	return 1;
}

// Reads an error message (KRB-ERROR).
// @retail 0x3bc2e1
long __stdcall kerberos_read_error(s_decoder *from, dword tag, s_kerberos_error *value)
{
	s_decoder *outer, *body, *item;
	byte *outer_end, *body_end, *item_end;
	dword next;
	if (!asn1_open_structure(from, tag ? tag : APPLICATION(30), &outer, &outer_end))
		return 0;
	if (!asn1_open_structure(outer, TAG_SEQUENCE, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), asn1_read_int(item, TAG_INTEGER, &value->version));
	READ_FIELD(CONTEXT(1), asn1_read_int(item, TAG_INTEGER, &value->type));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(2))
	{
		value->present[0] |= 0x80;
		READ_FIELD(CONTEXT(2), asn1_read_time(item, TAG_GENERALIZED_TIME, &value->client_time));
	}
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(3))
	{
		value->present[0] |= 0x40;
		READ_FIELD(CONTEXT(3), asn1_read_int(item, TAG_INTEGER, &value->client_microseconds));
	}
	READ_FIELD(CONTEXT(4), asn1_read_time(item, TAG_GENERALIZED_TIME, &value->server_time));
	READ_FIELD(CONTEXT(5), asn1_read_int(item, TAG_INTEGER, &value->server_microseconds));
	READ_FIELD(CONTEXT(6), asn1_read_int(item, TAG_INTEGER, &value->error));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(7))
	{
		value->present[0] |= 0x20;
		READ_FIELD(CONTEXT(7), asn1_read_string(item, TAG_GENERAL_STRING, &value->client_realm));
	}
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(8))
	{
		value->present[0] |= 0x10;
		READ_FIELD(CONTEXT(8), kerberos_read_principal(item, 0, &value->client));
	}
	READ_FIELD(CONTEXT(9), asn1_read_string(item, TAG_GENERAL_STRING, &value->realm));
	READ_FIELD(CONTEXT(10), kerberos_read_principal(item, 0, &value->server));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(11))
	{
		value->present[0] |= 8;
		READ_FIELD(CONTEXT(11), asn1_read_text(item, TAG_GENERAL_STRING, &value->text));
	}
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(12))
	{
		value->present[0] |= 4;
		READ_FIELD(CONTEXT(12), asn1_read_bytes(item, TAG_OCTET_STRING, &value->data));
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
	if (!asn1_open_structure(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), asn1_read_int(item, TAG_INTEGER, &value->type));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(1))
	{
		value->present[0] |= 0x80;
		READ_FIELD(CONTEXT(1), asn1_read_int(item, TAG_INTEGER, &value->version));
	}
	READ_FIELD(CONTEXT(2), asn1_read_bytes(item, TAG_OCTET_STRING, &value->data));
	if (!asn1_close_structure(from, body, body_end))
		return 0;
	return 1;
}

// Writes the contents of an item of type 131: a flag and, if it is there, a list of numbers.
// @retail 0x3bc8a6
long __stdcall kerberos_write_item_131(s_encoder *to, dword tag, s_item_131 *value)
{
	dword mark, item;
	if (!asn1_begin_structure(to, tag ? tag : TAG_SEQUENCE, &mark))
		return 0;
	if (!asn1_begin_structure(to, CONTEXT(0), &item))
		return 0;
	if (!asn1_write_bool(to, TAG_BOOLEAN, value->flag))
		return 0;
	if (!asn1_end_structure(to, item))
		return 0;
	if (value->present[0] & 0x80)
	{
		if (!kerberos_write_item_131_list(to, 0, &value->list))
			return 0;
	}
	if (!asn1_end_structure(to, mark))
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
	if (!asn1_open_structure(outer, TAG_SEQUENCE, &body, &body_end))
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
	if (!asn1_open_structure(outer, TAG_SEQUENCE, &body, &body_end))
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
	if (!asn1_open_structure(outer, TAG_SEQUENCE, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), asn1_read_int(item, TAG_INTEGER, &value->version));
	READ_FIELD(CONTEXT(1), asn1_read_string(item, TAG_GENERAL_STRING, &value->realm));
	READ_FIELD(CONTEXT(2), kerberos_read_principal(item, 0, &value->server));
	READ_FIELD(CONTEXT(3), kerberos_read_encrypted(item, 0, &value->data));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(4))
	{
		value->present[0] |= 0x80;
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
	if (!asn1_open_structure(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), asn1_read_int(item, TAG_INTEGER, &value->version));
	READ_FIELD(CONTEXT(1), asn1_read_int(item, TAG_INTEGER, &value->type));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(2))
	{
		value->present[0] |= 0x80;
		if (!kerberos_read_reply_items(body, 0, &value->preauthentication))
			return 0;
	}
	READ_FIELD(CONTEXT(3), asn1_read_string(item, TAG_GENERAL_STRING, &value->realm));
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
	if (!asn1_open_structure(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), kerberos_read_typed_bytes(item, 0, &value->key));
	READ_FIELD(CONTEXT(1), kerberos_read_typed_time_list(item, 0, &value->last_request));
	READ_FIELD(CONTEXT(2), asn1_read_int(item, TAG_INTEGER, &value->nonce));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(3))
	{
		value->present[0] |= 0x80;
		READ_FIELD(CONTEXT(3), asn1_read_time(item, TAG_GENERALIZED_TIME, &value->key_expiration));
	}
	READ_FIELD(CONTEXT(4), asn1_read_bits(item, TAG_BIT_STRING, &value->flags));
	READ_FIELD(CONTEXT(5), asn1_read_time(item, TAG_GENERALIZED_TIME, &value->authenticated));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(6))
	{
		value->present[0] |= 0x40;
		READ_FIELD(CONTEXT(6), asn1_read_time(item, TAG_GENERALIZED_TIME, &value->start));
	}
	READ_FIELD(CONTEXT(7), asn1_read_time(item, TAG_GENERALIZED_TIME, &value->end));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(8))
	{
		value->present[0] |= 0x20;
		READ_FIELD(CONTEXT(8), asn1_read_time(item, TAG_GENERALIZED_TIME, &value->renewal));
	}
	READ_FIELD(CONTEXT(9), asn1_read_string(item, TAG_GENERAL_STRING, &value->realm));
	READ_FIELD(CONTEXT(10), kerberos_read_principal(item, 0, &value->server));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(11))
	{
		value->present[0] |= 0x10;
		READ_FIELD(CONTEXT(11), kerberos_read_typed_bytes_list(item, 0, &value->addresses));
	}
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(12))
	{
		value->present[0] |= 8;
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
	if (!asn1_open_structure(outer, TAG_SEQUENCE, &body, &body_end))
		return 0;
	READ_FIELD(CONTEXT(0), asn1_read_int(item, TAG_INTEGER, &value->version));
	READ_FIELD(CONTEXT(1), asn1_read_int(item, TAG_INTEGER, &value->type));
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
	if (!asn1_open_structure(outer, TAG_SEQUENCE, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), asn1_read_time(item, TAG_GENERALIZED_TIME, &value->client_time));
	READ_FIELD(CONTEXT(1), asn1_read_int(item, TAG_INTEGER, &value->client_microseconds));
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(2))
	{
		value->present[0] |= 0x80;
		READ_FIELD(CONTEXT(2), kerberos_read_typed_bytes(item, 0, &value->key));
	}
	asn1_peek_tag(body, &next);
	if (next == CONTEXT(3))
	{
		value->present[0] |= 0x40;
		READ_FIELD(CONTEXT(3), asn1_read_unsigned(item, TAG_INTEGER, &value->sequence));
	}
	if (!asn1_close_structure(outer, body, body_end))
		return 0;
	if (!asn1_close_structure(from, outer, outer_end))
		return 0;
	return 1;
}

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

// stands in for the writer of a request (3be72e), so that the compiler keeps 3bbddf
long __stdcall write_request_types(s_encoder *to, s_int_list **types)
{
	return kerberos_write_encryption_types(to, 0, types);
}
