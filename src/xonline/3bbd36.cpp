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

void __stdcall function_3ca078(s_asn_module *, dword version, dword rules, dword flags, dword count, const void *write, const void *read, const void *release, const void *sizes, dword name);
extern const byte data_56b770[], data_56b840[], data_56b910[], data_56b9e0[];   // one entry for each type: writer, reader, release (none), size

// writing: a structure is opened with its tag and closed with the mark of the start
long __stdcall open_3cbb3d(s_encoder *to, dword tag, dword *mark);
long __stdcall close_3cbb94(s_encoder *to, dword mark);
long __stdcall write_int_3cbf70(s_encoder *to, dword tag, long value);
long __stdcall write_bool_3cb903(s_encoder *to, dword tag, byte value);

// reading: an inner reader for the contents and the address of their end
long __stdcall open_3cac38(s_decoder *from, dword tag, s_decoder **inner, byte **end);
long __stdcall close_3cae33(s_decoder *from, s_decoder *inner, byte *end);
long __stdcall next_tag_3caca7(s_decoder *from, dword *tag);
long __stdcall more_3caeae(s_decoder *from, byte *end);
void *__stdcall allocate_3cbc2d(s_decoder *from, dword size);
long __stdcall read_int_3cb5c4(s_decoder *from, dword tag, long *value);
long __stdcall read_unsigned_3cad32(s_decoder *from, dword tag, dword *value);
long __stdcall read_string_3cb698(s_decoder *from, dword tag, char **value);
long __stdcall read_text_3cb495(s_decoder *from, dword tag, s_bytes *value);
long __stdcall read_bytes_3cbb27(s_decoder *from, dword tag, s_bytes *value);
long __stdcall read_bits_3cb47f(s_decoder *from, dword tag, s_bits *value);
long __stdcall read_time_3cbd6c(s_decoder *from, dword tag, s_time *value);

void __stdcall function_3bbd36(s_asn_module *module)
{
	function_3ca078(module, 0x10000, ASN1_RULES_DER, ASN1_FLAGS_NO_ASSERT, KERBEROS_TYPE_COUNT, data_56b770, data_56b840, data_56b910, data_56b9e0, 0x3562726b);   // "krb5"
}

static long __stdcall write_types_3bbd6c(s_encoder *to, dword tag, s_int_list **value)
{
	dword mark, list;
	if (!open_3cbb3d(to, tag ? tag : CONTEXT(1), &mark))
		return 0;
	if (!open_3cbb3d(to, TAG_SEQUENCE, &list))
		return 0;
	for (s_int_list *entry = *value; entry != 0; entry = entry->next)
		if (!write_int_3cbf70(to, TAG_INTEGER, entry->value))
			return 0;
	if (!close_3cbb94(to, list))
		return 0;
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

static long __stdcall write_types_3bbddf(s_encoder *to, dword tag, s_int_list **value)
{
	dword mark, list;
	if (!open_3cbb3d(to, tag ? tag : CONTEXT(8), &mark))
		return 0;
	if (!open_3cbb3d(to, TAG_SEQUENCE, &list))
		return 0;
	for (s_int_list *entry = *value; entry != 0; entry = entry->next)
		if (!write_int_3cbf70(to, TAG_INTEGER, entry->value))
			return 0;
	if (!close_3cbb94(to, list))
		return 0;
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

// one member of a structure with its own tag around it
#define READ_FIELD(tag, call) \
	if (!open_3cac38(body, tag, &item, &item_end)) \
		return 0; \
	if (!(call)) \
		return 0; \
	if (!close_3cae33(body, item, item_end)) \
		return 0;

static long __stdcall read_names_3bbe52(s_decoder *from, dword tag, s_string_list **value)
{
	s_decoder *outer, *body;
	byte *outer_end, *body_end;
	dword next;
	if (!open_3cac38(from, tag ? tag : CONTEXT(1), &outer, &outer_end))
		return 0;
	if (!open_3cac38(outer, TAG_SEQUENCE, &body, &body_end))
		return 0;
	s_string_list **entry = value;
	while (more_3caeae(body, body_end))
	{
		if (!next_tag_3caca7(body, &next))
			return 0;
		*entry = (s_string_list *)allocate_3cbc2d(body, sizeof(s_string_list));
		if (*entry == 0)
			return 0;
		if (!read_string_3cb698(body, TAG_GENERAL_STRING, &(*entry)->value))
			return 0;
		entry = &(*entry)->next;
	}
	*entry = 0;
	if (!close_3cae33(outer, body, body_end))
		return 0;
	if (!close_3cae33(from, outer, outer_end))
		return 0;
	return 1;
}

static long __stdcall read_typed_time_3bbf0d(s_decoder *from, dword tag, s_typed_time *value)
{
	s_decoder *body, *item;
	byte *body_end, *item_end;
	if (!open_3cac38(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
		return 0;
	READ_FIELD(CONTEXT(0), read_int_3cb5c4(item, TAG_INTEGER, &value->type));
	READ_FIELD(CONTEXT(1), read_time_3cbd6c(item, TAG_GENERALIZED_TIME, &value->time));
	if (!close_3cae33(from, body, body_end))
		return 0;
	return 1;
}

static long __stdcall read_typed_bytes_3bbfc9(s_decoder *from, dword tag, s_typed_bytes *value)
{
	s_decoder *body, *item;
	byte *body_end, *item_end;
	if (!open_3cac38(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
		return 0;
	READ_FIELD(CONTEXT(0), read_int_3cb5c4(item, TAG_INTEGER, &value->type));
	READ_FIELD(CONTEXT(1), read_bytes_3cbb27(item, TAG_OCTET_STRING, &value->data));
	if (!close_3cae33(from, body, body_end))
		return 0;
	return 1;
}

static long __stdcall read_typed_bytes_list_3bc085(s_decoder *from, dword tag, s_typed_bytes_list **value)
{
	s_decoder *body;
	byte *body_end;
	dword next;
	if (!open_3cac38(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
		return 0;
	s_typed_bytes_list **entry = value;
	while (more_3caeae(body, body_end))
	{
		if (!next_tag_3caca7(body, &next))
			return 0;
		*entry = (s_typed_bytes_list *)allocate_3cbc2d(body, sizeof(s_typed_bytes_list));
		if (*entry == 0)
			return 0;
		if (!read_typed_bytes_3bbfc9(body, 0, &(*entry)->value))
			return 0;
		entry = &(*entry)->next;
	}
	*entry = 0;
	if (!close_3cae33(from, body, body_end))
		return 0;
	return 1;
}

static long __stdcall read_typed_time_list_3bc10e(s_decoder *from, dword tag, s_typed_time_list **value)
{
	s_decoder *body;
	byte *body_end;
	dword next;
	if (!open_3cac38(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
		return 0;
	s_typed_time_list **entry = value;
	while (more_3caeae(body, body_end))
	{
		if (!next_tag_3caca7(body, &next))
			return 0;
		*entry = (s_typed_time_list *)allocate_3cbc2d(body, sizeof(s_typed_time_list));
		if (*entry == 0)
			return 0;
		if (!read_typed_time_3bbf0d(body, 0, &(*entry)->value))
			return 0;
		entry = &(*entry)->next;
	}
	*entry = 0;
	if (!close_3cae33(from, body, body_end))
		return 0;
	return 1;
}

static long __stdcall read_principal_3bc197(s_decoder *from, dword tag, s_principal *value)
{
	s_decoder *body, *item;
	byte *body_end, *item_end;
	if (!open_3cac38(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
		return 0;
	READ_FIELD(CONTEXT(0), read_int_3cb5c4(item, TAG_INTEGER, &value->type));
	if (!read_names_3bbe52(body, 0, &value->names))
		return 0;
	if (!close_3cae33(from, body, body_end))
		return 0;
	return 1;
}

static long __stdcall read_preauthentication_3bc225(s_decoder *from, dword tag, s_typed_bytes *value)
{
	s_decoder *body, *item;
	byte *body_end, *item_end;
	if (!open_3cac38(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
		return 0;
	READ_FIELD(CONTEXT(1), read_int_3cb5c4(item, TAG_INTEGER, &value->type));
	READ_FIELD(CONTEXT(2), read_bytes_3cbb27(item, TAG_OCTET_STRING, &value->data));
	if (!close_3cae33(from, body, body_end))
		return 0;
	return 1;
}

long __stdcall read_error_3bc2e1(s_decoder *from, dword tag, s_error *value)
{
	s_decoder *outer, *body, *item;
	byte *outer_end, *body_end, *item_end;
	dword next;
	if (!open_3cac38(from, tag ? tag : APPLICATION(30), &outer, &outer_end))
		return 0;
	if (!open_3cac38(outer, TAG_SEQUENCE, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), read_int_3cb5c4(item, TAG_INTEGER, &value->version));
	READ_FIELD(CONTEXT(1), read_int_3cb5c4(item, TAG_INTEGER, &value->type));
	next_tag_3caca7(body, &next);
	if (next == CONTEXT(2))
	{
		value->present[0] |= 0x80;
		READ_FIELD(CONTEXT(2), read_time_3cbd6c(item, TAG_GENERALIZED_TIME, &value->client_time));
	}
	next_tag_3caca7(body, &next);
	if (next == CONTEXT(3))
	{
		value->present[0] |= 0x40;
		READ_FIELD(CONTEXT(3), read_int_3cb5c4(item, TAG_INTEGER, &value->client_microseconds));
	}
	READ_FIELD(CONTEXT(4), read_time_3cbd6c(item, TAG_GENERALIZED_TIME, &value->server_time));
	READ_FIELD(CONTEXT(5), read_int_3cb5c4(item, TAG_INTEGER, &value->server_microseconds));
	READ_FIELD(CONTEXT(6), read_int_3cb5c4(item, TAG_INTEGER, &value->error));
	next_tag_3caca7(body, &next);
	if (next == CONTEXT(7))
	{
		value->present[0] |= 0x20;
		READ_FIELD(CONTEXT(7), read_string_3cb698(item, TAG_GENERAL_STRING, &value->client_realm));
	}
	next_tag_3caca7(body, &next);
	if (next == CONTEXT(8))
	{
		value->present[0] |= 0x10;
		READ_FIELD(CONTEXT(8), read_principal_3bc197(item, 0, &value->client));
	}
	READ_FIELD(CONTEXT(9), read_string_3cb698(item, TAG_GENERAL_STRING, &value->realm));
	READ_FIELD(CONTEXT(10), read_principal_3bc197(item, 0, &value->server));
	next_tag_3caca7(body, &next);
	if (next == CONTEXT(11))
	{
		value->present[0] |= 8;
		READ_FIELD(CONTEXT(11), read_text_3cb495(item, TAG_GENERAL_STRING, &value->text));
	}
	next_tag_3caca7(body, &next);
	if (next == CONTEXT(12))
	{
		value->present[0] |= 4;
		READ_FIELD(CONTEXT(12), read_bytes_3cbb27(item, TAG_OCTET_STRING, &value->data));
	}
	if (!close_3cae33(outer, body, body_end))
		return 0;
	if (!close_3cae33(from, outer, outer_end))
		return 0;
	return 1;
}

long __stdcall read_encrypted_3bc77a(s_decoder *from, dword tag, s_encrypted *value)
{
	s_decoder *body, *item;
	byte *body_end, *item_end;
	dword next;
	if (!open_3cac38(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), read_int_3cb5c4(item, TAG_INTEGER, &value->type));
	next_tag_3caca7(body, &next);
	if (next == CONTEXT(1))
	{
		value->present[0] |= 0x80;
		READ_FIELD(CONTEXT(1), read_int_3cb5c4(item, TAG_INTEGER, &value->version));
	}
	READ_FIELD(CONTEXT(2), read_bytes_3cbb27(item, TAG_OCTET_STRING, &value->data));
	if (!close_3cae33(from, body, body_end))
		return 0;
	return 1;
}

long __stdcall write_item_131_3bc8a6(s_encoder *to, dword tag, s_item_131 *value)
{
	dword mark, item;
	if (!open_3cbb3d(to, tag ? tag : TAG_SEQUENCE, &mark))
		return 0;
	if (!open_3cbb3d(to, CONTEXT(0), &item))
		return 0;
	if (!write_bool_3cb903(to, TAG_BOOLEAN, value->flag))
		return 0;
	if (!close_3cbb94(to, item))
		return 0;
	if (value->present[0] & 0x80)
	{
		if (!write_types_3bbd6c(to, 0, &value->list))
			return 0;
	}
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

static long __stdcall read_preauthentication_list_3bc92d(s_decoder *from, dword tag, s_typed_bytes_list **value)
{
	s_decoder *outer, *body;
	byte *outer_end, *body_end;
	dword next;
	if (!open_3cac38(from, tag ? tag : CONTEXT(12), &outer, &outer_end))
		return 0;
	if (!open_3cac38(outer, TAG_SEQUENCE, &body, &body_end))
		return 0;
	s_typed_bytes_list **entry = value;
	while (more_3caeae(body, body_end))
	{
		if (!next_tag_3caca7(body, &next))
			return 0;
		*entry = (s_typed_bytes_list *)allocate_3cbc2d(body, sizeof(s_typed_bytes_list));
		if (*entry == 0)
			return 0;
		if (!read_preauthentication_3bc225(body, 0, &(*entry)->value))
			return 0;
		entry = &(*entry)->next;
	}
	*entry = 0;
	if (!close_3cae33(outer, body, body_end))
		return 0;
	if (!close_3cae33(from, outer, outer_end))
		return 0;
	return 1;
}

static long __stdcall read_preauthentication_list_3bc9e7(s_decoder *from, dword tag, s_typed_bytes_list **value)
{
	s_decoder *outer, *body;
	byte *outer_end, *body_end;
	dword next;
	if (!open_3cac38(from, tag ? tag : CONTEXT(2), &outer, &outer_end))
		return 0;
	if (!open_3cac38(outer, TAG_SEQUENCE, &body, &body_end))
		return 0;
	s_typed_bytes_list **entry = value;
	while (more_3caeae(body, body_end))
	{
		if (!next_tag_3caca7(body, &next))
			return 0;
		*entry = (s_typed_bytes_list *)allocate_3cbc2d(body, sizeof(s_typed_bytes_list));
		if (*entry == 0)
			return 0;
		if (!read_preauthentication_3bc225(body, 0, &(*entry)->value))
			return 0;
		entry = &(*entry)->next;
	}
	*entry = 0;
	if (!close_3cae33(outer, body, body_end))
		return 0;
	if (!close_3cae33(from, outer, outer_end))
		return 0;
	return 1;
}

long __stdcall read_ticket_3bcaa1(s_decoder *from, dword tag, s_ticket *value)
{
	s_decoder *outer, *body, *item;
	byte *outer_end, *body_end, *item_end;
	dword next;
	if (!open_3cac38(from, tag ? tag : APPLICATION(1), &outer, &outer_end))
		return 0;
	if (!open_3cac38(outer, TAG_SEQUENCE, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), read_int_3cb5c4(item, TAG_INTEGER, &value->version));
	READ_FIELD(CONTEXT(1), read_string_3cb698(item, TAG_GENERAL_STRING, &value->realm));
	READ_FIELD(CONTEXT(2), read_principal_3bc197(item, 0, &value->server));
	READ_FIELD(CONTEXT(3), read_encrypted_3bc77a(item, 0, &value->data));
	next_tag_3caca7(body, &next);
	if (next == CONTEXT(4))
	{
		value->present[0] |= 0x80;
		READ_FIELD(CONTEXT(4), read_typed_bytes_list_3bc085(item, 0, &value->extensions));
	}
	if (!close_3cae33(outer, body, body_end))
		return 0;
	if (!close_3cae33(from, outer, outer_end))
		return 0;
	return 1;
}

static long __stdcall read_reply_3bcc8f(s_decoder *from, dword tag, s_reply *value)
{
	s_decoder *body, *item;
	byte *body_end, *item_end;
	dword next;
	if (!open_3cac38(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), read_int_3cb5c4(item, TAG_INTEGER, &value->version));
	READ_FIELD(CONTEXT(1), read_int_3cb5c4(item, TAG_INTEGER, &value->type));
	next_tag_3caca7(body, &next);
	if (next == CONTEXT(2))
	{
		value->present[0] |= 0x80;
		if (!read_preauthentication_list_3bc9e7(body, 0, &value->preauthentication))
			return 0;
	}
	READ_FIELD(CONTEXT(3), read_string_3cb698(item, TAG_GENERAL_STRING, &value->realm));
	READ_FIELD(CONTEXT(4), read_principal_3bc197(item, 0, &value->client));
	READ_FIELD(CONTEXT(5), read_ticket_3bcaa1(item, 0, &value->ticket));
	READ_FIELD(CONTEXT(6), read_encrypted_3bc77a(item, 0, &value->data));
	if (!close_3cae33(from, body, body_end))
		return 0;
	return 1;
}

static long __stdcall read_reply_part_3bceaa(s_decoder *from, dword tag, s_reply_part *value)
{
	s_decoder *body, *item;
	byte *body_end, *item_end;
	dword next;
	if (!open_3cac38(from, tag ? tag : TAG_SEQUENCE, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), read_typed_bytes_3bbfc9(item, 0, &value->key));
	READ_FIELD(CONTEXT(1), read_typed_time_list_3bc10e(item, 0, &value->last_request));
	READ_FIELD(CONTEXT(2), read_int_3cb5c4(item, TAG_INTEGER, &value->nonce));
	next_tag_3caca7(body, &next);
	if (next == CONTEXT(3))
	{
		value->present[0] |= 0x80;
		READ_FIELD(CONTEXT(3), read_time_3cbd6c(item, TAG_GENERALIZED_TIME, &value->key_expiration));
	}
	READ_FIELD(CONTEXT(4), read_bits_3cb47f(item, TAG_BIT_STRING, &value->flags));
	READ_FIELD(CONTEXT(5), read_time_3cbd6c(item, TAG_GENERALIZED_TIME, &value->authenticated));
	next_tag_3caca7(body, &next);
	if (next == CONTEXT(6))
	{
		value->present[0] |= 0x40;
		READ_FIELD(CONTEXT(6), read_time_3cbd6c(item, TAG_GENERALIZED_TIME, &value->start));
	}
	READ_FIELD(CONTEXT(7), read_time_3cbd6c(item, TAG_GENERALIZED_TIME, &value->end));
	next_tag_3caca7(body, &next);
	if (next == CONTEXT(8))
	{
		value->present[0] |= 0x20;
		READ_FIELD(CONTEXT(8), read_time_3cbd6c(item, TAG_GENERALIZED_TIME, &value->renewal));
	}
	READ_FIELD(CONTEXT(9), read_string_3cb698(item, TAG_GENERAL_STRING, &value->realm));
	READ_FIELD(CONTEXT(10), read_principal_3bc197(item, 0, &value->server));
	next_tag_3caca7(body, &next);
	if (next == CONTEXT(11))
	{
		value->present[0] |= 0x10;
		READ_FIELD(CONTEXT(11), read_typed_bytes_list_3bc085(item, 0, &value->addresses));
	}
	next_tag_3caca7(body, &next);
	if (next == CONTEXT(12))
	{
		value->present[0] |= 8;
		if (!read_preauthentication_list_3bc92d(body, 0, &value->preauthentication))
			return 0;
	}
	if (!close_3cae33(from, body, body_end))
		return 0;
	return 1;
}

long __stdcall read_application_reply_3bd2c8(s_decoder *from, dword tag, s_application_reply *value)
{
	s_decoder *outer, *body, *item;
	byte *outer_end, *body_end, *item_end;
	if (!open_3cac38(from, tag ? tag : APPLICATION(15), &outer, &outer_end))
		return 0;
	if (!open_3cac38(outer, TAG_SEQUENCE, &body, &body_end))
		return 0;
	READ_FIELD(CONTEXT(0), read_int_3cb5c4(item, TAG_INTEGER, &value->version));
	READ_FIELD(CONTEXT(1), read_int_3cb5c4(item, TAG_INTEGER, &value->type));
	READ_FIELD(CONTEXT(2), read_encrypted_3bc77a(item, 0, &value->data));
	if (!close_3cae33(outer, body, body_end))
		return 0;
	if (!close_3cae33(from, outer, outer_end))
		return 0;
	return 1;
}

long __stdcall read_application_reply_part_3bd402(s_decoder *from, dword tag, s_application_reply_part *value)
{
	s_decoder *outer, *body, *item;
	byte *outer_end, *body_end, *item_end;
	dword next;
	if (!open_3cac38(from, tag ? tag : APPLICATION(27), &outer, &outer_end))
		return 0;
	if (!open_3cac38(outer, TAG_SEQUENCE, &body, &body_end))
		return 0;
	memset(value->present, 0, sizeof(value->present));
	READ_FIELD(CONTEXT(0), read_time_3cbd6c(item, TAG_GENERALIZED_TIME, &value->client_time));
	READ_FIELD(CONTEXT(1), read_int_3cb5c4(item, TAG_INTEGER, &value->client_microseconds));
	next_tag_3caca7(body, &next);
	if (next == CONTEXT(2))
	{
		value->present[0] |= 0x80;
		READ_FIELD(CONTEXT(2), read_typed_bytes_3bbfc9(item, 0, &value->key));
	}
	next_tag_3caca7(body, &next);
	if (next == CONTEXT(3))
	{
		value->present[0] |= 0x40;
		READ_FIELD(CONTEXT(3), read_unsigned_3cad32(item, TAG_INTEGER, &value->sequence));
	}
	if (!close_3cae33(outer, body, body_end))
		return 0;
	if (!close_3cae33(from, outer, outer_end))
		return 0;
	return 1;
}

// the body of a reader that puts a tag of its own around another type
#define READ_WHOLE(own_tag, function) \
	s_decoder *body; \
	byte *body_end; \
	if (!open_3cac38(from, tag ? tag : own_tag, &body, &body_end)) \
		return 0; \
	if (!function(body, 0, value)) \
		return 0; \
	if (!close_3cae33(from, body, body_end)) \
		return 0; \
	return 1;

long __stdcall read_as_reply_3bd5bc(s_decoder *from, dword tag, s_reply *value)
{
	READ_WHOLE(APPLICATION(11), read_reply_3bcc8f)
}

long __stdcall read_tgs_reply_3bd60e(s_decoder *from, dword tag, s_reply *value)
{
	READ_WHOLE(APPLICATION(13), read_reply_3bcc8f)
}

long __stdcall read_as_reply_part_3bd660(s_decoder *from, dword tag, s_reply_part *value)
{
	READ_WHOLE(APPLICATION(25), read_reply_part_3bceaa)
}

long __stdcall read_tgs_reply_part_3bd6b2(s_decoder *from, dword tag, s_reply_part *value)
{
	READ_WHOLE(APPLICATION(26), read_reply_part_3bceaa)
}

// stands in for the writer of a request (3be72e), so that the compiler keeps 3bbddf
long __stdcall write_request_types(s_encoder *to, s_int_list **types)
{
	return write_types_3bbddf(to, 0, types);
}
