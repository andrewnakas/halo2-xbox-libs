// Online library: the Kerberos messages of the logon as ASN.1 (BER), the writing half: one function for each structure.
// Continues 3bbd36.cpp (one source file in retail). Tag 0 as an argument means the tag of the type itself.
// Kerberos (RFC 4120) names the structures; the first bytes of one, present, say which of its optional members are there.
// @flags /O1 /Oi
#include "xl.h"

extern "C" int __stdcall lstrlenA(const char *);

// tags as this coder keeps them: the class in the top bits, the number in the low ones
#define APPLICATION(number) (0x40000000 | (number))
#define CONTEXT(number) (0x80000000 | (number))
#define TAG_INTEGER              2
#define TAG_BIT_STRING           3
#define TAG_OCTET_STRING         4
#define TAG_SEQUENCE             0x10
#define TAG_GENERALIZED_TIME     0x18
#define TAG_GENERAL_STRING       0x1b

struct s_encoder;

struct s_bytes { dword length; byte *data; };
struct s_bits { dword length; byte *data; };                     // length in bits
struct s_time { word year; byte month, day, hour, minute, second; word milliseconds; byte utc; short offset; };   // 14 bytes; offset in minutes

struct s_int_list { s_int_list *next; long value; };
struct s_string_list { s_string_list *next; char *value; };
struct s_typed_bytes { long type; s_bytes data; };               // an address, a key, or data for the preauthentication
struct s_typed_bytes_list { s_typed_bytes_list *next; s_typed_bytes value; };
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

struct s_ticket_list { s_ticket_list *next; s_ticket value; };

struct s_time_stamp               // PA-ENC-TS-ENC, 0x14 bytes: the preauthentication with an encrypted time
{
	byte present[1];              // 0x80: microseconds
	s_time time;                  // 0x2
	long microseconds;            // 0x10
};

struct s_authenticator            // Authenticator, 0x48 bytes: proves that the sender of a ticket knows its key
{
	byte present[1];              // from 0x80: checksum, key, sequence number, authorization
	long version;                 // 0x4
	char *realm;                  // 0x8
	s_principal client;           // 0xc
	s_typed_bytes checksum;       // 0x14
	long client_microseconds;     // 0x20
	s_time client_time;           // 0x24
	s_typed_bytes key;            // 0x34
	dword sequence;               // 0x40
	s_typed_bytes_list *authorization;   // 0x44
};

struct s_application_request      // AP-REQ, 0x50 bytes: shows a ticket to a service
{
	long version;                 // 0x0
	long type;                    // 0x4
	s_bits options;               // 0x8
	s_ticket ticket;              // 0x10
	s_encrypted authenticator;    // 0x3c
};

struct s_ticket_info              // KrbCredInfo, 0x6c bytes: what goes with a forwarded ticket
{
	byte present[2];              // from 0x80: realm, client, flags, authenticated, start, end, renewal, server realm; server, addresses
	s_typed_bytes key;            // 0x4
	char *realm;                  // 0x10
	s_principal client;           // 0x14
	s_bits flags;                 // 0x1c
	s_time authenticated;         // 0x24
	s_time start;                 // 0x32
	s_time end;                   // 0x40
	s_time renewal;               // 0x4e
	char *server_realm;           // 0x5c
	s_principal server;           // 0x60
	s_typed_bytes_list *addresses;   // 0x68
};

struct s_ticket_info_list { s_ticket_info_list *next; s_ticket_info value; };

struct s_credentials_part         // EncKrbCredPart, 0x38 bytes: the encrypted part of s_credentials
{
	byte present[1];              // from 0x80: nonce, time, microseconds, sender, receiver
	s_ticket_info_list *tickets;  // 0x4
	long nonce;                   // 0x8
	s_time time;                  // 0xc
	long microseconds;            // 0x1c
	s_typed_bytes sender;         // 0x20
	s_typed_bytes receiver;       // 0x2c
};

struct s_request_body             // KDC-REQ-BODY, 0x70 bytes
{
	byte present[1];              // from 0x80: client, server, start, renewal, addresses, authorization, tickets
	s_bits options;               // 0x4
	s_principal client;           // 0xc
	char *realm;                  // 0x14
	s_principal server;           // 0x18
	s_time start;                 // 0x20
	s_time end;                   // 0x2e
	s_time renewal;               // 0x3c
	long nonce;                   // 0x4c
	s_int_list *encryptions;      // 0x50: the types the client knows
	s_typed_bytes_list *addresses;   // 0x54
	s_encrypted authorization;    // 0x58
	s_ticket_list *tickets;       // 0x6c
};

struct s_credentials              // KRB-CRED, 0x20 bytes: forwarded tickets
{
	long version;                 // 0x0
	long type;                    // 0x4
	s_ticket_list *tickets;       // 0x8
	s_encrypted data;             // 0xc
};

struct s_request                  // AS-REQ and TGS-REQ, 0x80 bytes: asks for a ticket
{
	byte present[1];              // 0x80: preauthentication
	long version;                 // 0x4
	long type;                    // 0x8
	s_typed_bytes_list *preauthentication;   // 0xc
	s_request_body body;          // 0x10
};

// writing: a structure is opened with its tag and closed with the mark of the start
long __stdcall open_3cbb3d(s_encoder *to, dword tag, dword *mark);
long __stdcall close_3cbb94(s_encoder *to, dword mark);
long __stdcall write_int_3cbf70(s_encoder *to, dword tag, long value);
long __stdcall write_unsigned_3cb944(s_encoder *to, dword tag, dword value);
long __stdcall write_bytes_3cbdae(s_encoder *to, dword tag, dword length, const void *data);
long __stdcall write_bits_3cbec4(s_encoder *to, dword tag, dword length, const void *data);
long __stdcall write_time_3cbf40(s_encoder *to, dword tag, const s_time *value);

__forceinline long write_data(s_encoder *to, dword length, const void *data)
{
	return write_bytes_3cbdae(to, TAG_OCTET_STRING, length, data);
}

__forceinline long write_flags(s_encoder *to, dword length, const void *data)
{
	return write_bits_3cbec4(to, TAG_BIT_STRING, length, data);
}

// one member of a structure with its own tag around it
#define WRITE_FIELD(tag, call) \
	if (!open_3cbb3d(to, tag, &item)) \
		return 0; \
	if (!(call)) \
		return 0; \
	if (!close_3cbb94(to, item)) \
		return 0;

#define WRITE_STRING(tag, string) \
	length = lstrlenA(string); \
	WRITE_FIELD(tag, write_bytes_3cbdae(to, TAG_GENERAL_STRING, length, string));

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

static long __stdcall write_typed_bytes_3bd704(s_encoder *to, dword tag, s_typed_bytes *value)
{
	dword mark, item;
	if (!open_3cbb3d(to, tag ? tag : TAG_SEQUENCE, &mark))
		return 0;
	WRITE_FIELD(CONTEXT(0), write_int_3cbf70(to, TAG_INTEGER, value->type));
	WRITE_FIELD(CONTEXT(1), write_data(to, value->data.length, value->data.data));
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

static long __stdcall write_names_3bd79a(s_encoder *to, dword tag, s_string_list **value)
{
	dword mark, list;
	if (!open_3cbb3d(to, tag ? tag : CONTEXT(1), &mark))
		return 0;
	if (!open_3cbb3d(to, TAG_SEQUENCE, &list))
		return 0;
	for (s_string_list *entry = *value; entry != 0; entry = entry->next)
	{
		dword length = lstrlenA(entry->value);
		if (!write_bytes_3cbdae(to, TAG_GENERAL_STRING, length, entry->value))
			return 0;
	}
	if (!close_3cbb94(to, list))
		return 0;
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

static long __stdcall write_typed_bytes_list_3bd816(s_encoder *to, dword tag, s_typed_bytes_list **value)
{
	dword mark;
	if (!open_3cbb3d(to, tag ? tag : TAG_SEQUENCE, &mark))
		return 0;
	for (s_typed_bytes_list *entry = *value; entry != 0; entry = entry->next)
		if (!write_typed_bytes_3bd704(to, 0, &entry->value))
			return 0;
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

static long __stdcall write_principal_3bd868(s_encoder *to, dword tag, s_principal *value)
{
	dword mark, item;
	if (!open_3cbb3d(to, tag ? tag : TAG_SEQUENCE, &mark))
		return 0;
	WRITE_FIELD(CONTEXT(0), write_int_3cbf70(to, TAG_INTEGER, value->type));
	if (!write_names_3bd79a(to, 0, &value->names))
		return 0;
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

static long __stdcall write_preauthentication_3bd8dd(s_encoder *to, dword tag, s_typed_bytes *value)
{
	dword mark, item;
	if (!open_3cbb3d(to, tag ? tag : TAG_SEQUENCE, &mark))
		return 0;
	WRITE_FIELD(CONTEXT(1), write_int_3cbf70(to, TAG_INTEGER, value->type));
	WRITE_FIELD(CONTEXT(2), write_data(to, value->data.length, value->data.data));
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

long __stdcall write_encrypted_3bd973(s_encoder *to, dword tag, s_encrypted *value)
{
	dword mark, item;
	if (!open_3cbb3d(to, tag ? tag : TAG_SEQUENCE, &mark))
		return 0;
	WRITE_FIELD(CONTEXT(0), write_int_3cbf70(to, TAG_INTEGER, value->type));
	if (value->present[0] & 0x80)
	{
		WRITE_FIELD(CONTEXT(1), write_int_3cbf70(to, TAG_INTEGER, value->version));
	}
	WRITE_FIELD(CONTEXT(2), write_data(to, value->data.length, value->data.data));
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

long __stdcall write_time_stamp_3bda51(s_encoder *to, dword tag, s_time_stamp *value)
{
	dword mark, item;
	if (!open_3cbb3d(to, tag ? tag : TAG_SEQUENCE, &mark))
		return 0;
	WRITE_FIELD(CONTEXT(0), write_time_3cbf40(to, TAG_GENERALIZED_TIME, &value->time));
	if (value->present[0] & 0x80)
	{
		WRITE_FIELD(CONTEXT(1), write_int_3cbf70(to, TAG_INTEGER, value->microseconds));
	}
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

static long __stdcall write_preauthentication_list_3bdaf6(s_encoder *to, dword tag, s_typed_bytes_list **value)
{
	dword mark, list;
	if (!open_3cbb3d(to, tag ? tag : CONTEXT(3), &mark))
		return 0;
	if (!open_3cbb3d(to, TAG_SEQUENCE, &list))
		return 0;
	for (s_typed_bytes_list *entry = *value; entry != 0; entry = entry->next)
		if (!write_preauthentication_3bd8dd(to, 0, &entry->value))
			return 0;
	if (!close_3cbb94(to, list))
		return 0;
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

long __stdcall write_ticket_3bdb6c(s_encoder *to, dword tag, s_ticket *value)
{
	dword mark, list, item, length;
	if (!open_3cbb3d(to, tag ? tag : APPLICATION(1), &mark))
		return 0;
	if (!open_3cbb3d(to, TAG_SEQUENCE, &list))
		return 0;
	WRITE_FIELD(CONTEXT(0), write_int_3cbf70(to, TAG_INTEGER, value->version));
	WRITE_STRING(CONTEXT(1), value->realm);
	WRITE_FIELD(CONTEXT(2), write_principal_3bd868(to, 0, &value->server));
	WRITE_FIELD(CONTEXT(3), write_encrypted_3bd973(to, 0, &value->data));
	if (value->present[0] & 0x80)
	{
		WRITE_FIELD(CONTEXT(4), write_typed_bytes_list_3bd816(to, 0, &value->extensions));
	}
	if (!close_3cbb94(to, list))
		return 0;
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

long __stdcall write_authenticator_3bdcef(s_encoder *to, dword tag, s_authenticator *value)
{
	dword mark, list, item, length;
	if (!open_3cbb3d(to, tag ? tag : APPLICATION(2), &mark))
		return 0;
	if (!open_3cbb3d(to, TAG_SEQUENCE, &list))
		return 0;
	WRITE_FIELD(CONTEXT(0), write_int_3cbf70(to, TAG_INTEGER, value->version));
	WRITE_STRING(CONTEXT(1), value->realm);
	WRITE_FIELD(CONTEXT(2), write_principal_3bd868(to, 0, &value->client));
	if (value->present[0] & 0x80)
	{
		WRITE_FIELD(CONTEXT(3), write_typed_bytes_3bd704(to, 0, &value->checksum));
	}
	WRITE_FIELD(CONTEXT(4), write_int_3cbf70(to, TAG_INTEGER, value->client_microseconds));
	WRITE_FIELD(CONTEXT(5), write_time_3cbf40(to, TAG_GENERALIZED_TIME, &value->client_time));
	if (value->present[0] & 0x40)
	{
		WRITE_FIELD(CONTEXT(6), write_typed_bytes_3bd704(to, 0, &value->key));
	}
	if (value->present[0] & 0x20)
	{
		WRITE_FIELD(CONTEXT(7), write_unsigned_3cb944(to, TAG_INTEGER, value->sequence));
	}
	if (value->present[0] & 0x10)
	{
		WRITE_FIELD(CONTEXT(8), write_typed_bytes_list_3bd816(to, 0, &value->authorization));
	}
	if (!close_3cbb94(to, list))
		return 0;
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

long __stdcall write_application_request_3bdf6b(s_encoder *to, dword tag, s_application_request *value)
{
	dword mark, list, item;
	if (!open_3cbb3d(to, tag ? tag : APPLICATION(14), &mark))
		return 0;
	if (!open_3cbb3d(to, TAG_SEQUENCE, &list))
		return 0;
	WRITE_FIELD(CONTEXT(0), write_int_3cbf70(to, TAG_INTEGER, value->version));
	WRITE_FIELD(CONTEXT(1), write_int_3cbf70(to, TAG_INTEGER, value->type));
	WRITE_FIELD(CONTEXT(2), write_flags(to, value->options.length, value->options.data));
	WRITE_FIELD(CONTEXT(3), write_ticket_3bdb6c(to, 0, &value->ticket));
	WRITE_FIELD(CONTEXT(4), write_encrypted_3bd973(to, 0, &value->authenticator));
	if (!close_3cbb94(to, list))
		return 0;
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

static long __stdcall write_ticket_info_3be0df(s_encoder *to, dword tag, s_ticket_info *value)
{
	dword mark, item, length;
	if (!open_3cbb3d(to, tag ? tag : TAG_SEQUENCE, &mark))
		return 0;
	WRITE_FIELD(CONTEXT(0), write_typed_bytes_3bd704(to, 0, &value->key));
	if (value->present[0] & 0x80)
	{
		WRITE_STRING(CONTEXT(1), value->realm);
	}
	if (value->present[0] & 0x40)
	{
		WRITE_FIELD(CONTEXT(2), write_principal_3bd868(to, 0, &value->client));
	}
	if (value->present[0] & 0x20)
	{
		WRITE_FIELD(CONTEXT(3), write_flags(to, value->flags.length, value->flags.data));
	}
	if (value->present[0] & 0x10)
	{
		WRITE_FIELD(CONTEXT(4), write_time_3cbf40(to, TAG_GENERALIZED_TIME, &value->authenticated));
	}
	if (value->present[0] & 8)
	{
		WRITE_FIELD(CONTEXT(5), write_time_3cbf40(to, TAG_GENERALIZED_TIME, &value->start));
	}
	if (value->present[0] & 4)
	{
		WRITE_FIELD(CONTEXT(6), write_time_3cbf40(to, TAG_GENERALIZED_TIME, &value->end));
	}
	if (value->present[0] & 2)
	{
		WRITE_FIELD(CONTEXT(7), write_time_3cbf40(to, TAG_GENERALIZED_TIME, &value->renewal));
	}
	if (value->present[0] & 1)
	{
		WRITE_STRING(CONTEXT(8), value->server_realm);
	}
	if (value->present[1] & 0x80)
	{
		WRITE_FIELD(CONTEXT(9), write_principal_3bd868(to, 0, &value->server));
	}
	if (value->present[1] & 0x40)
	{
		WRITE_FIELD(CONTEXT(10), write_typed_bytes_list_3bd816(to, 0, &value->addresses));
	}
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

long __stdcall write_tickets_3be3d9(s_encoder *to, dword tag, s_ticket_list **value)
{
	dword mark;
	if (!open_3cbb3d(to, tag ? tag : TAG_SEQUENCE, &mark))
		return 0;
	for (s_ticket_list *entry = *value; entry != 0; entry = entry->next)
		if (!write_ticket_3bdb6c(to, 0, &entry->value))
			return 0;
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

static long __stdcall write_ticket_infos_3be431(s_encoder *to, dword tag, s_ticket_info_list **value)
{
	dword mark, list;
	if (!open_3cbb3d(to, tag ? tag : CONTEXT(0), &mark))
		return 0;
	if (!open_3cbb3d(to, TAG_SEQUENCE, &list))
		return 0;
	for (s_ticket_info_list *entry = *value; entry != 0; entry = entry->next)
		if (!write_ticket_info_3be0df(to, 0, &entry->value))
			return 0;
	if (!close_3cbb94(to, list))
		return 0;
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

static long __stdcall write_tickets_3be4a5(s_encoder *to, dword tag, s_ticket_list **value)
{
	dword mark, list;
	if (!open_3cbb3d(to, tag ? tag : CONTEXT(2), &mark))
		return 0;
	if (!open_3cbb3d(to, TAG_SEQUENCE, &list))
		return 0;
	for (s_ticket_list *entry = *value; entry != 0; entry = entry->next)
		if (!write_ticket_3bdb6c(to, 0, &entry->value))
			return 0;
	if (!close_3cbb94(to, list))
		return 0;
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

static long __stdcall write_tickets_3be519(s_encoder *to, dword tag, s_ticket_list **value)
{
	dword mark, list;
	if (!open_3cbb3d(to, tag ? tag : CONTEXT(11), &mark))
		return 0;
	if (!open_3cbb3d(to, TAG_SEQUENCE, &list))
		return 0;
	for (s_ticket_list *entry = *value; entry != 0; entry = entry->next)
		if (!write_ticket_3bdb6c(to, 0, &entry->value))
			return 0;
	if (!close_3cbb94(to, list))
		return 0;
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

long __stdcall write_credentials_part_3be58d(s_encoder *to, dword tag, s_credentials_part *value)
{
	dword mark, list, item;
	if (!open_3cbb3d(to, tag ? tag : APPLICATION(29), &mark))
		return 0;
	if (!open_3cbb3d(to, TAG_SEQUENCE, &list))
		return 0;
	if (!write_ticket_infos_3be431(to, 0, &value->tickets))
		return 0;
	if (value->present[0] & 0x80)
	{
		WRITE_FIELD(CONTEXT(1), write_int_3cbf70(to, TAG_INTEGER, value->nonce));
	}
	if (value->present[0] & 0x40)
	{
		WRITE_FIELD(CONTEXT(2), write_time_3cbf40(to, TAG_GENERALIZED_TIME, &value->time));
	}
	if (value->present[0] & 0x20)
	{
		WRITE_FIELD(CONTEXT(3), write_int_3cbf70(to, TAG_INTEGER, value->microseconds));
	}
	if (value->present[0] & 0x10)
	{
		WRITE_FIELD(CONTEXT(4), write_typed_bytes_3bd704(to, 0, &value->sender));
	}
	if (value->present[0] & 8)
	{
		WRITE_FIELD(CONTEXT(5), write_typed_bytes_3bd704(to, 0, &value->receiver));
	}
	if (!close_3cbb94(to, list))
		return 0;
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

static long __stdcall write_request_body_3be72e(s_encoder *to, dword tag, s_request_body *value)
{
	dword mark, item, length;
	if (!open_3cbb3d(to, tag ? tag : TAG_SEQUENCE, &mark))
		return 0;
	WRITE_FIELD(CONTEXT(0), write_flags(to, value->options.length, value->options.data));
	if (value->present[0] & 0x80)
	{
		WRITE_FIELD(CONTEXT(1), write_principal_3bd868(to, 0, &value->client));
	}
	WRITE_STRING(CONTEXT(2), value->realm);
	if (value->present[0] & 0x40)
	{
		WRITE_FIELD(CONTEXT(3), write_principal_3bd868(to, 0, &value->server));
	}
	if (value->present[0] & 0x20)
	{
		WRITE_FIELD(CONTEXT(4), write_time_3cbf40(to, TAG_GENERALIZED_TIME, &value->start));
	}
	WRITE_FIELD(CONTEXT(5), write_time_3cbf40(to, TAG_GENERALIZED_TIME, &value->end));
	if (value->present[0] & 0x10)
	{
		WRITE_FIELD(CONTEXT(6), write_time_3cbf40(to, TAG_GENERALIZED_TIME, &value->renewal));
	}
	WRITE_FIELD(CONTEXT(7), write_int_3cbf70(to, TAG_INTEGER, value->nonce));
	if (!write_types_3bbddf(to, 0, &value->encryptions))
		return 0;
	if (value->present[0] & 8)
	{
		WRITE_FIELD(CONTEXT(9), write_typed_bytes_list_3bd816(to, 0, &value->addresses));
	}
	if (value->present[0] & 4)
	{
		WRITE_FIELD(CONTEXT(10), write_encrypted_3bd973(to, 0, &value->authorization));
	}
	if (value->present[0] & 2)
	{
		if (!write_tickets_3be519(to, 0, &value->tickets))
			return 0;
	}
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

long __stdcall write_credentials_3be9ed(s_encoder *to, dword tag, s_credentials *value)
{
	dword mark, list, item;
	if (!open_3cbb3d(to, tag ? tag : APPLICATION(22), &mark))
		return 0;
	if (!open_3cbb3d(to, TAG_SEQUENCE, &list))
		return 0;
	WRITE_FIELD(CONTEXT(0), write_int_3cbf70(to, TAG_INTEGER, value->version));
	WRITE_FIELD(CONTEXT(1), write_int_3cbf70(to, TAG_INTEGER, value->type));
	if (!write_tickets_3be4a5(to, 0, &value->tickets))
		return 0;
	WRITE_FIELD(CONTEXT(3), write_encrypted_3bd973(to, 0, &value->data));
	if (!close_3cbb94(to, list))
		return 0;
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

static long __stdcall write_request_3beaf8(s_encoder *to, dword tag, s_request *value)
{
	dword mark, item;
	if (!open_3cbb3d(to, tag ? tag : TAG_SEQUENCE, &mark))
		return 0;
	WRITE_FIELD(CONTEXT(1), write_int_3cbf70(to, TAG_INTEGER, value->version));
	WRITE_FIELD(CONTEXT(2), write_int_3cbf70(to, TAG_INTEGER, value->type));
	if (value->present[0] & 0x80)
	{
		if (!write_preauthentication_list_3bdaf6(to, 0, &value->preauthentication))
			return 0;
	}
	WRITE_FIELD(CONTEXT(4), write_request_body_3be72e(to, 0, &value->body));
	if (!close_3cbb94(to, mark))
		return 0;
	return 1;
}

long __stdcall write_request_body_3bebd8(s_encoder *to, dword tag, s_request_body *value)
{
	if (!write_request_body_3be72e(to, tag, value))
		return 0;
	return 1;
}

// the body of a writer that puts a tag of its own around a request
#define WRITE_WHOLE(own_tag) \
	dword mark; \
	if (!open_3cbb3d(to, tag ? tag : own_tag, &mark)) \
		return 0; \
	if (!write_request_3beaf8(to, 0, value)) \
		return 0; \
	if (!close_3cbb94(to, mark)) \
		return 0; \
	return 1;

long __stdcall write_as_request_3bebf2(s_encoder *to, dword tag, s_request *value)
{
	WRITE_WHOLE(APPLICATION(10))
}

long __stdcall write_tgs_request_3bec3c(s_encoder *to, dword tag, s_request *value)
{
	WRITE_WHOLE(APPLICATION(12))
}
