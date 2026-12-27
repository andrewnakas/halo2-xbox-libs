// Online library: the Kerberos messages of the logon as ASN.1 (BER): the module with its tables, and one function for each
// structure that writes or reads it. Tag 0 as an argument means the tag of the type itself.
// Kerberos (RFC 4120) names the structures; the first bytes of one, present, say which of its optional members are there.
// @flags /O1 /Oi
#include "xl.h"

extern "C" void *memset(void *, int, unsigned int);

// tags as this coder keeps them: the class in the top bits, the number in the low ones
#define APPLICATION(number) (0x40000000 | (number))
#define CONTEXT(number) (0x80000000 | (number))
#define TAG_BOOLEAN              1
#define TAG_INTEGER              2
#define TAG_BIT_STRING           3
#define TAG_OCTET_STRING         4
#define TAG_SEQUENCE             0x10
#define TAG_GENERALIZED_TIME     0x18
#define TAG_GENERAL_STRING       0x1b

#define ASN1_RULES_DER 0x400                  // one way only to write each value
#define ASN1_FLAGS_NO_ASSERT 0x1000
#define KERBEROS_TYPE_COUNT 0x33

struct s_asn_module;
struct s_encoder;
struct s_decoder;

struct s_bytes { dword length; byte *data; };
struct s_bits { dword length; byte *data; };                     // length in bits
struct s_time { word year; byte month, day, hour, minute, second; word milliseconds; byte utc; short offset; };   // 14 bytes; offset in minutes

struct s_int_list { s_int_list *next; long value; };
struct s_string_list { s_string_list *next; char *value; };
struct s_typed_bytes { long type; s_bytes data; };               // an address, a key, or data for the preauthentication
struct s_typed_bytes_list { s_typed_bytes_list *next; s_typed_bytes value; };
struct s_typed_time { long type; s_time time; };
struct s_typed_time_list { s_typed_time_list *next; s_typed_time value; };
struct s_principal { long type; s_string_list *names; };         // the name of a user or a service

struct s_encrypted                // EncryptedData, 0x14 bytes
{
	byte present[1];              // 0x80: version
	long type;                    // 0x4: of the encryption
	long version;                 // 0x8: of the key
	s_bytes data;                 // 0xc
};

struct s_ticket                   // Ticket, 0x2c bytes
{
	byte present[1];              // 0x80: extensions
	long version;                 // 0x4
	char *realm;                  // 0x8
	s_principal server;           // 0xc
	s_encrypted data;             // 0x14
	s_typed_bytes_list *extensions;   // 0x28
};

struct s_reply                    // AS-REP and TGS-REP, the answer with a ticket, 0x5c bytes
{
	byte present[1];              // 0x80: preauthentication
	long version;                 // 0x4
	long type;                    // 0x8
	s_typed_bytes_list *preauthentication;   // 0xc
	char *realm;                  // 0x10
	s_principal client;           // 0x14
	s_ticket ticket;              // 0x1c
	s_encrypted data;             // 0x48
};

struct s_reply_part               // EncKDCRepPart, its encrypted part, 0x7c bytes
{
	byte present[1];              // 0x80: key expiration, 0x40: start, 0x20: renewal, 0x10: addresses, 8: preauthentication
	s_typed_bytes key;            // 0x4
	s_typed_time_list *last_request;   // 0x10
	long nonce;                   // 0x14
	s_time key_expiration;        // 0x18
	s_bits flags;                 // 0x28
	s_time authenticated;         // 0x30
	s_time start;                 // 0x3e
	s_time end;                   // 0x4c
	s_time renewal;               // 0x5a
	char *realm;                  // 0x68
	s_principal server;           // 0x6c
	s_typed_bytes_list *addresses;   // 0x74
	s_typed_bytes_list *preauthentication;   // 0x78
};

struct s_error                    // KRB-ERROR, 0x60 bytes
{
	byte present[1];              // from 0x80: client time, its microseconds, client realm, client name, text, data
	long version;                 // 0x4
	long type;                    // 0x8
	s_time client_time;           // 0xc
	long client_microseconds;     // 0x1c
	s_time server_time;           // 0x20
	long server_microseconds;     // 0x30
	long error;                   // 0x34
	char *client_realm;           // 0x38
	s_principal client;           // 0x3c
	char *realm;                  // 0x44
	s_principal server;           // 0x48
	s_bytes text;                 // 0x50
	s_bytes data;                 // 0x58
};

struct s_application_reply        // AP-REP, the answer of a service to a ticket, 0x1c bytes
{
	long version;                 // 0x0
	long type;                    // 0x4
	s_encrypted data;             // 0x8
};

struct s_application_reply_part   // EncAPRepPart, its encrypted part, 0x28 bytes
{
	byte present[1];              // 0x80: key, 0x40: sequence number
	s_time client_time;           // 0x2
	long client_microseconds;     // 0x10
	s_typed_bytes key;            // 0x14
	dword sequence;               // 0x20
};

struct s_item_131                 // data of an item of type 131 for the preauthentication; what the two values ask for is not known
{
	byte present[1];              // 0x80: list
	byte unknown_1;
	byte flag;                    // 0x2
	s_int_list *list;             // 0x4
};

void __stdcall asn1_init_module(s_asn_module *, dword version, dword rules, dword flags, dword count, const void *write, const void *read, const void *release, const void *sizes, dword name);
extern const byte g_kerberos_writers[], g_kerberos_readers[], g_kerberos_releasers[], g_kerberos_type_sizes[];   // one entry for each type: writer, reader, release (none), size

// writing: a structure is opened with its tag and closed with the mark of the start
long __stdcall asn1_begin_structure(s_encoder *to, dword tag, dword *mark);
long __stdcall asn1_end_structure(s_encoder *to, dword mark);
long __stdcall asn1_write_int(s_encoder *to, dword tag, long value);
long __stdcall asn1_write_bool(s_encoder *to, dword tag, byte value);

// reading: an inner reader for the contents and the address of their end
long __stdcall asn1_open_structure(s_decoder *from, dword tag, s_decoder **inner, byte **end);
long __stdcall asn1_close_structure(s_decoder *from, s_decoder *inner, byte *end);
long __stdcall asn1_peek_tag(s_decoder *from, dword *tag);
long __stdcall asn1_has_more(s_decoder *from, byte *end);
void *__stdcall asn1_allocate(s_decoder *from, dword size);
long __stdcall asn1_read_int(s_decoder *from, dword tag, long *value);
long __stdcall asn1_read_unsigned(s_decoder *from, dword tag, dword *value);
long __stdcall asn1_read_string(s_decoder *from, dword tag, char **value);
long __stdcall asn1_read_text(s_decoder *from, dword tag, s_bytes *value);
long __stdcall asn1_read_bytes(s_decoder *from, dword tag, s_bytes *value);
long __stdcall asn1_read_bits(s_decoder *from, dword tag, s_bits *value);
long __stdcall asn1_read_time(s_decoder *from, dword tag, s_time *value);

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
long __stdcall kerberos_read_error(s_decoder *from, dword tag, s_error *value)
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
long __stdcall kerberos_read_ticket(s_decoder *from, dword tag, s_ticket *value)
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
static long __stdcall kerberos_read_reply(s_decoder *from, dword tag, s_reply *value)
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
static long __stdcall kerberos_read_reply_part(s_decoder *from, dword tag, s_reply_part *value)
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
long __stdcall kerberos_read_as_reply(s_decoder *from, dword tag, s_reply *value)
{
	READ_WHOLE(APPLICATION(11), kerberos_read_reply)
}

// Reads the answer to a request for a ticket (TGS-REP).
// @retail 0x3bd60e
long __stdcall kerberos_read_tgs_reply(s_decoder *from, dword tag, s_reply *value)
{
	READ_WHOLE(APPLICATION(13), kerberos_read_reply)
}

// Reads the encrypted part of an AS-REP.
// @retail 0x3bd660
long __stdcall kerberos_read_as_reply_part(s_decoder *from, dword tag, s_reply_part *value)
{
	READ_WHOLE(APPLICATION(25), kerberos_read_reply_part)
}

// Reads the encrypted part of a TGS-REP. The caller tries it for the answer to a logon, too.
// @retail 0x3bd6b2
long __stdcall kerberos_read_tgs_reply_part(s_decoder *from, dword tag, s_reply_part *value)
{
	READ_WHOLE(APPLICATION(26), kerberos_read_reply_part)
}

// stands in for the writer of a request (3be72e), so that the compiler keeps 3bbddf
long __stdcall write_request_types(s_encoder *to, s_int_list **types)
{
	return kerberos_write_encryption_types(to, 0, types);
}
