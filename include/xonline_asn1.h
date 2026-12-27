// Common to the files that write and read the ASN.1 messages of the logon: the coder (asn1_*.cpp), the Kerberos messages
// (kerberos_read.cpp, kerberos_write.cpp) and the requests for tickets (kerberos.cpp, kerberos_requests.cpp).
// Kerberos (RFC 4120) names the structures; the first bytes of one, present, say which of its optional members are there.
#pragma once
#include "xonline_lib.h"

#pragma pack(push, 4)

// ---- the coder

// tags as the coder keeps them: the class in the top bits, the number in the low ones
#define APPLICATION(number) (0x40000000 | (number))
#define CONTEXT(number)     (0x80000000 | (number))
#define TAG_BOOLEAN              1
#define TAG_INTEGER              2
#define TAG_BIT_STRING           3
#define TAG_OCTET_STRING         4
#define TAG_SEQUENCE             0x10
#define TAG_GENERALIZED_TIME     0x18
#define TAG_GENERAL_STRING       0x1b

// results, with the names of the public msasn1.h: 0 is good, above 0 a warning, below 0 an error
#define ASN1_WRN_NOEOD           0x3ea        // 1002: the message ends before the data do
#define ASN1_ERR_EOD             0xfffffc16   // -1002: the data end too early
#define ASN1_ERR_CORRUPT         0xfffffc15   // -1003
#define ASN1_ERR_LARGE           0xfffffc14   // -1004: a value, the message or its depth is too large
#define ASN1_ERR_MEMORY          0xfffffc12   // -1006
#define ASN1_ERR_OVERFLOW        0xfffffc11   // -1007: the buffer of the caller is full
#define ASN1_ERR_BADPDU          0xfffffc10   // -1008: no such type, or it cannot be coded this way
#define ASN1_ERR_BADARGS         0xfffffc0f   // -1009
#define ASN1_ERR_BADTAG          0xfffffc0d   // -1011
#define ASN1_ERR_RULE            0xfffffc0b   // -1013: rules that are not supported

// what to do with the buffer
#define CODER_APPEND             1
#define CODER_FROM_START         4
#define CODER_SET_BUFFER         8            // the buffer is the caller's
#define CODER_OWN_BUFFER         0x10         // the coder makes it

struct s_bytes { dword length; byte *data; };
struct s_bits { dword length; byte *data; }; // length in bits
struct s_asn1_time                // 14 bytes: as it stands in a message
{
	word year;
	byte month, day, hour, minute, second;
	word milliseconds;            // 0x8
	byte utc;                     // 0xa
	short offset;                 // 0xc: in minutes
};

struct s_arena                    // memory for one message
{
	byte *start;
	byte *end;                    // 0x4
	byte *next;                   // 0x8
};

struct s_encoder;
struct s_decoder;

struct s_encoder                  // 0x3c bytes
{
	s_arena *arena;
	dword magic;                  // 0x4: "ENCD"
	dword unknown_8;
	s_asn_module *module;         // 0xc
	byte *buffer;                 // 0x10
	dword size;                   // 0x14
	dword length;                 // 0x18: used of the buffer, set at the end
	long error;                   // 0x1c: ASN1_..
	dword bit;                    // 0x20: used of the current byte, for the packed rules
	byte *at;                     // 0x24
	dword reserved;               // 0x28: bytes left free at the start of the buffer
	dword rules;                  // 0x2c
	dword flags;                  // 0x30: CODER_..
	s_encoder *parent;            // 0x34: itself if there is none
	s_encoder *child;             // 0x38
};

struct s_decoder                  // 0x54 bytes
{
	s_arena *arena;
	dword magic;                  // 0x4: "DECD"
	dword unknown_8;
	s_asn_module *module;         // 0xc
	byte *buffer;                 // 0x10
	dword size;                   // 0x14
	dword length;                 // 0x18: used of the buffer, set at the end
	long error;                   // 0x1c: ASN1_..
	dword bit;                    // 0x20: used of the current byte, for the packed rules
	byte *at;                     // 0x24
	dword rules;                  // 0x28
	dword flags;                  // 0x2c
	s_decoder *parent;            // 0x30: itself if there is none
	s_decoder *child;             // 0x34
	dword depth;                  // 0x38
	long fixed;                   // 0x3c: values go to memory of the caller
	void *fixed_memory;           // 0x40
	dword fixed_size;             // 0x44
	byte *fixed_next;             // 0x48
	dword fixed_left;             // 0x4c
	dword total;                  // 0x50: memory that the message has taken
};

void __stdcall asn1_decoder_align(s_decoder *decoder);
void __stdcall asn1_encoder_align(s_encoder *encoder);
void __stdcall asn1_encoder_detach(s_encoder *encoder);
void __stdcall asn1_encoder_close(s_encoder *encoder);
void __stdcall asn1_decoder_detach(s_decoder *decoder);
void __stdcall asn1_release_value(s_decoder *decoder, void *value, dword type);
void __stdcall asn1_init_module(s_asn_module *module, dword, dword rules, dword flags, dword count, const void *const *write, const void *const *read, const release_type *release, const dword *sizes, dword name);
dword __stdcall asn1_count_bytes(dword value, const dword *limits, dword count);
void __stdcall asn1_put_length(s_encoder *encoder, dword length, dword bytes);
void __stdcall asn1_copy_bits(byte *to, dword to_bit, const byte *from, dword from_bit, dword count);
long __stdcall asn1_string_length(const char *text);
long __stdcall asn1_encoder_set_error(s_encoder *encoder, long error);
long __stdcall asn1_decoder_set_error(s_decoder *decoder, long error);
long __stdcall asn1_is_digit(char c);
long __stdcall asn1_parse_digits(const char *text, dword count);
long __stdcall asn1_time_to_text(char *text, const s_asn1_time *time);
long __stdcall asn1_text_to_time(s_asn1_time *time, const char *text);
long __stdcall asn1_has_bits(s_decoder *decoder, dword bits);
long __stdcall asn1_finish_packed_decoding(s_decoder *decoder);
long __stdcall asn1_encoder_reserve(s_encoder *encoder, dword bytes);
long __stdcall asn1_decoder_create(s_arena *arena, s_asn_module *module, s_decoder **out, byte *data, dword size, s_decoder *parent);
long __stdcall asn1_finish_decoding(s_decoder *decoder);
long __stdcall asn1_has_bytes(s_decoder *decoder, dword bytes);
long __stdcall asn1_open_contents(s_decoder *decoder, dword length, long open, s_decoder **inner, byte **end);
long __stdcall asn1_read_tag(s_decoder *decoder, dword tag, long *constructed);
long __stdcall asn1_read_length(s_decoder *decoder, dword *length, long *open);
long __stdcall asn1_open_structure(s_decoder *decoder, dword tag, s_decoder **inner, byte **end);
long __stdcall asn1_peek_tag(s_decoder *decoder, dword *tag);
long __stdcall asn1_read_unsigned(s_decoder *decoder, dword tag, dword *value);
long __stdcall asn1_close_structure(s_decoder *decoder, s_decoder *inner, byte *end);
long __stdcall asn1_has_more(s_decoder *decoder, byte *end);
void *__stdcall asn1_decoder_allocate(s_decoder *decoder, dword size);
void *__stdcall asn1_decoder_reallocate(s_decoder *decoder, void *old, dword size);
long __stdcall asn1_finish_packed_encoding(s_encoder *encoder);
long __stdcall asn1_encoder_create(s_arena *arena, s_asn_module *module, s_encoder **out, byte *data, dword size, s_encoder *parent);
long __stdcall asn1_decode(s_decoder *decoder, void **value, dword type, dword flags, byte *data, dword size);
long __stdcall asn1_read_bit_string(s_decoder *decoder, dword tag, s_bits *value, long in_place);
long __stdcall asn1_read_bits(s_decoder *decoder, dword tag, s_bits *value);
long __stdcall asn1_read_text(s_decoder *decoder, dword tag, s_bytes *value);
long __stdcall asn1_read_int(s_decoder *decoder, dword tag, long *value);
long __stdcall asn1_read_string(s_decoder *decoder, dword tag, char **value);
long __stdcall asn1_finish_encoding(s_encoder *encoder);
long __stdcall asn1_write_tag(s_encoder *encoder, dword tag);
long __stdcall asn1_write_length(s_encoder *encoder, dword length);
long __stdcall asn1_write_bool(s_encoder *encoder, dword tag, byte value);
long __stdcall asn1_write_unsigned(s_encoder *encoder, dword tag, dword value);
long __stdcall asn1_read_bytes_at_depth(s_decoder *decoder, dword tag, s_bytes *value, long in_place, dword depth);
long __stdcall asn1_read_byte_string(s_decoder *decoder, dword tag, s_bytes *value, long in_place);
long __stdcall asn1_read_bytes(s_decoder *decoder, dword tag, s_bytes *value);
long __stdcall asn1_begin_structure(s_encoder *encoder, dword tag, dword *mark);
long __stdcall asn1_end_structure(s_encoder *encoder, dword mark);
void *__stdcall asn1_allocate(s_decoder *decoder, dword size);
long __stdcall asn1_encode(s_encoder *encoder, const void *value, dword type, dword flags, byte *data, dword size);
long __stdcall asn1_read_time(s_decoder *decoder, dword tag, s_asn1_time *value);
long __stdcall asn1_write_bytes(s_encoder *encoder, dword tag, dword length, const void *data);
long __stdcall asn1_write_long_bytes(s_encoder *encoder, dword tag, dword length, const byte *data);
long __stdcall asn1_write_bits(s_encoder *encoder, dword tag, dword length, const void *data);
long __stdcall asn1_write_time(s_encoder *encoder, dword tag, const s_asn1_time *value);
long __stdcall asn1_write_int(s_encoder *encoder, dword tag, long value);

// ---- the messages

struct s_int_list { s_int_list *next; long value; };
struct s_string_list { s_string_list *next; char *value; };
struct s_typed_bytes { long type; s_bytes data; }; // an address, a key, or data for the preauthentication
struct s_typed_bytes_list { s_typed_bytes_list *next; s_typed_bytes value; };
struct s_typed_time { long type; s_asn1_time time; };
struct s_typed_time_list { s_typed_time_list *next; s_typed_time value; };
struct s_principal { long type; s_string_list *names; }; // the name of a user or a service

struct s_encrypted                // EncryptedData, 0x14 bytes
{
	byte present[1];              // 0x80: version
	long type;                    // 0x4: of the encryption
	long version;                 // 0x8: of the key
	s_bytes data;                 // 0xc
};

struct s_kerberos_ticket          // Ticket, 0x2c bytes
{
	byte present[1];              // 0x80: extensions
	long version;                 // 0x4
	char *realm;                  // 0x8
	s_principal server;           // 0xc
	s_encrypted data;             // 0x14
	s_typed_bytes_list *extensions; // 0x28
};

struct s_kerberos_ticket_list { s_kerberos_ticket_list *next; s_kerberos_ticket value; };
struct s_kerberos_request_body    // KDC-REQ-BODY, 0x70 bytes
{
	byte present[1];              // from 0x80: client, server, start, renewal, addresses, authorization, tickets
	s_bits options;               // 0x4
	s_principal client;           // 0xc
	char *realm;                  // 0x14
	s_principal server;           // 0x18
	s_asn1_time start;            // 0x20
	s_asn1_time end;              // 0x2e
	s_asn1_time renewal;          // 0x3c
	long nonce;                   // 0x4c
	s_int_list *encryptions;      // 0x50: the types the client knows
	s_typed_bytes_list *addresses; // 0x54
	s_encrypted authorization;    // 0x58
	s_kerberos_ticket_list *tickets; // 0x6c
};

struct s_kerberos_request         // AS-REQ and TGS-REQ, 0x80 bytes: asks for a ticket
{
	byte present[1];              // 0x80: preauthentication
	long version;                 // 0x4
	long type;                    // 0x8
	s_typed_bytes_list *preauthentication; // 0xc
	s_kerberos_request_body body; // 0x10
};

struct s_kerberos_reply           // AS-REP and TGS-REP, the answer with a ticket, 0x5c bytes
{
	byte present[1];              // 0x80: preauthentication
	long version;                 // 0x4
	long type;                    // 0x8
	s_typed_bytes_list *preauthentication; // 0xc
	char *realm;                  // 0x10
	s_principal client;           // 0x14
	s_kerberos_ticket ticket;     // 0x1c
	s_encrypted data;             // 0x48
};

struct s_kerberos_reply_part      // EncKDCRepPart, its encrypted part, 0x7c bytes
{
	byte present[1];              // 0x80: key expiration, 0x40: start, 0x20: renewal, 0x10: addresses, 8: preauthentication
	s_typed_bytes key;            // 0x4
	s_typed_time_list *last_request; // 0x10
	long nonce;                   // 0x14
	s_asn1_time key_expiration;   // 0x18
	s_bits flags;                 // 0x28
	s_asn1_time authenticated;    // 0x30
	s_asn1_time start;            // 0x3e
	s_asn1_time end;              // 0x4c
	s_asn1_time renewal;          // 0x5a
	char *realm;                  // 0x68
	s_principal server;           // 0x6c
	s_typed_bytes_list *addresses; // 0x74
	s_typed_bytes_list *preauthentication; // 0x78
};

struct s_kerberos_error           // KRB-ERROR, 0x60 bytes
{
	byte present[1];              // from 0x80: client time, its microseconds, client realm, client name, text, data
	long version;                 // 0x4
	long type;                    // 0x8
	s_asn1_time client_time;      // 0xc
	long client_microseconds;     // 0x1c
	s_asn1_time server_time;      // 0x20
	long server_microseconds;     // 0x30
	long error;                   // 0x34
	char *client_realm;           // 0x38
	s_principal client;           // 0x3c
	char *realm;                  // 0x44
	s_principal server;           // 0x48
	s_bytes text;                 // 0x50
	s_bytes data;                 // 0x58
};

struct s_authenticator            // Authenticator, 0x48 bytes: proves that the sender of a ticket knows its key
{
	byte present[1];              // from 0x80: checksum, key, sequence number, authorization
	long version;                 // 0x4
	char *realm;                  // 0x8
	s_principal client;           // 0xc
	s_typed_bytes checksum;       // 0x14
	long client_microseconds;     // 0x20
	s_asn1_time client_time;      // 0x24
	s_typed_bytes key;            // 0x34
	dword sequence;               // 0x40
	s_typed_bytes_list *authorization; // 0x44
};

struct s_application_request      // AP-REQ, 0x50 bytes: shows a ticket to a service
{
	long version;                 // 0x0
	long type;                    // 0x4
	s_bits options;               // 0x8
	s_kerberos_ticket ticket;     // 0x10
	s_encrypted authenticator;    // 0x3c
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
	s_asn1_time client_time;      // 0x2
	long client_microseconds;     // 0x10
	s_typed_bytes key;            // 0x14
	dword sequence;               // 0x20
};

struct s_time_stamp               // PA-ENC-TS-ENC, 0x14 bytes: the preauthentication with an encrypted time
{
	byte present[1];              // 0x80: microseconds
	s_asn1_time time;             // 0x2
	long microseconds;            // 0x10
};

struct s_item_131                 // data of an item of type 131 for the preauthentication; what the two values ask for is not known
{
	byte present[1];              // 0x80: list
	byte unknown_1;
	byte flag;                    // 0x2
	s_int_list *list;             // 0x4
};

struct s_ticket_info              // KrbCredInfo, 0x6c bytes: what goes with a forwarded ticket
{
	byte present[2];              // from 0x80: realm, client, flags, authenticated, start, end, renewal, server realm; server, addresses
	s_typed_bytes key;            // 0x4
	char *realm;                  // 0x10
	s_principal client;           // 0x14
	s_bits flags;                 // 0x1c
	s_asn1_time authenticated;    // 0x24
	s_asn1_time start;            // 0x32
	s_asn1_time end;              // 0x40
	s_asn1_time renewal;          // 0x4e
	char *server_realm;           // 0x5c
	s_principal server;           // 0x60
	s_typed_bytes_list *addresses; // 0x68
};

struct s_ticket_info_list { s_ticket_info_list *next; s_ticket_info value; };
struct s_credentials_part         // EncKrbCredPart, 0x38 bytes: the encrypted part of s_credentials
{
	byte present[1];              // from 0x80: nonce, time, microseconds, sender, receiver
	s_ticket_info_list *tickets;  // 0x4
	long nonce;                   // 0x8
	s_asn1_time time;             // 0xc
	long microseconds;            // 0x1c
	s_typed_bytes sender;         // 0x20
	s_typed_bytes receiver;       // 0x2c
};

struct s_credentials              // KRB-CRED, 0x20 bytes: forwarded tickets
{
	long version;                 // 0x0
	long type;                    // 0x4
	s_kerberos_ticket_list *tickets; // 0x8
	s_encrypted data;             // 0xc
};

#pragma pack(pop)

// ---- the requests for tickets

// @symbol __alloca_probe 0x320560
extern "C"
{
	void *__cdecl _alloca(unsigned int);
}

// Results; 0 = good
#define KRB_ERR_GENERIC 60                 // no memory, or a message that cannot be coded or decoded
#define OUT_OF_SPACE ((long)0xafff003c)    // KRB_ERR_GENERIC in the form of an error from a server

// Types of the message coder: their numbers in its tables
#define TYPE_ERROR 5
#define TYPE_ENCRYPTED 6
#define TYPE_TIME_STAMP 9
#define TYPE_WISH 28
#define TYPE_TICKET 29
#define TYPE_AUTHENTICATOR 31
#define TYPE_AP_REQ 32
#define TYPE_AP_REP 33
#define TYPE_AP_REP_PART 34
#define TYPE_TICKET_LIST 41
#define TYPE_REQUEST_BODY 42
#define TYPE_AS_REP 43
#define TYPE_TGS_REP 44
#define TYPE_AS_REP_PART 45
#define TYPE_TGS_REP_PART 46
#define TYPE_AS_REQ 48
#define TYPE_TGS_REQ 49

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

// tags: the class in the top bits, the number in the low ones
#define TAG_CONSTRUCTED      0x20000000       // the contents are values with tags of their own
#define TAG_BYTE_LONG        0x1f             // the number follows in more bytes, 7 bits each

struct s_ticket_memory : s_arena  // memory for one message: taken from the front, given back in sections
{
	byte *spare;                  // 0xc: for a copy that has to outlive a section, when it is small
	dword spare_size;             // 0x10
	dword depth;                  // 0x14
	byte *marks[8];               // 0x18
	c_client *client;             // 0x38
};

struct s_md5                      // 0x70 bytes
{
	qword unknown_00[11];
	dword unknown_58;
	byte digest[16];              // 0x5c
};

struct s_sealed { byte checksum[16]; byte random[8]; }; // in front of encrypted data

extern const byte g_asn1_first_bits[], g_asn1_first_bits_2[], g_asn1_last_bits[];   // the first n bits of a byte (twice), the last n bits

void __stdcall function_3dfc5e(s_md5 *context);
void __stdcall function_3dfc9c(s_md5 *context, const void *data, dword size);
void __stdcall function_3dfdca(s_md5 *context);

// memory of an arena, 0 when there is not enough
__forceinline byte *take(s_ticket_memory *arena, dword size)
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

// a member of an arena by its offset
__forceinline dword member(const s_ticket_memory *arena, dword offset)
{
	return *(const dword *)((const byte *)arena + offset);
}

__forceinline void open_section(s_ticket_memory *arena)
{
	s_ticket_memory *a = arena;
	a->marks[member(a, 0x14)] = (byte *)member(a, 8);
	a->depth++;
}

// gives back and clears everything taken since the section was opened
__forceinline void close_section(s_ticket_memory *arena)
{
	arena->depth--;
	byte *start = arena->marks[arena->depth];
	dword size = arena->next - start;
	arena->next = start;
	memset(start, 0, size);
}

// the same after a failure
__forceinline void drop_section(s_ticket_memory *arena)
{
	byte **next = &arena->next;
	byte *end = *next;
	arena->depth--;
	byte *start = arena->marks[arena->depth];
	*next = start;
	memset(start, 0, end - start);
}

s_typed_bytes *__stdcall kerberos_find_item(dword type, s_typed_bytes_list *list);
void __stdcall kerberos_time_to_system(int64 *out, const s_asn1_time *time, long microseconds);
void __stdcall kerberos_time_from_system(s_asn1_time *out, long *microseconds, const int64 *time);
void __stdcall kerberos_end_coding(s_encoder *encoder, s_decoder *decoder);
dword __stdcall kerberos_swap_bytes(dword value);
void __stdcall kerberos_get_new_time(int64 *out);
void __stdcall kerberos_set_clock(int64 time);
long __stdcall kerberos_name_to_text(const s_principal *name, dword size, char *out);
byte __stdcall kerberos_hmac_md5(const void *key, dword key_size, const void *first, dword first_size, const void *second, dword second_size, void *digest);
long __stdcall kerberos_decrypt_bytes(const void *key, dword key_size, dword usage, const byte *data, dword size, byte *out, dword *out_size);
long __stdcall kerberos_add_key_proof(s_ticket_memory *arena, const char *name, const s_typed_bytes *key, s_typed_bytes_list **list);
long __stdcall kerberos_add_error_data(s_ticket_memory *arena, dword size, const void *from, s_typed_bytes_list **list);
void __stdcall kerberos_make_request_key(const s_typed_bytes *key, const s_ticket *previous, void *digest);
long __stdcall kerberos_begin_coding(s_ticket_memory *arena, s_encoder **encoder, s_decoder **decoder);
long __stdcall kerberos_decode(s_ticket_memory *arena, const void *data, dword size, dword type, void **value);
long __stdcall kerberos_make_name(s_ticket_memory *arena, s_principal *name, long kind, const char *first, const char *second);
long __stdcall kerberos_name_from_text(s_ticket_memory *arena, const char *from, s_principal *name);
long __stdcall kerberos_encrypt_bytes(s_ticket_memory *arena, const void *key, dword key_size, dword usage, const void *data, dword size, byte *out, dword *out_size);
long __stdcall kerberos_sum_request_body(s_ticket_memory *arena, const void *value, s_typed_bytes *out);
long __stdcall kerberos_add_wish(s_ticket_memory *arena, long yes, s_typed_bytes_list **list);
long __stdcall kerberos_add_previous_ticket(s_ticket_memory *arena, const s_ticket *previous, s_typed_bytes_list **list);
long __stdcall kerberos_add_time(s_ticket_memory *arena, const s_typed_bytes *key, const int64 *time, s_typed_bytes_list **list);
long __stdcall kerberos_encode(s_ticket_memory *arena, const void *value, dword type, dword *size, byte **data);
long __stdcall kerberos_encrypt(s_ticket_memory *arena, s_encrypted *out, dword size, const void *data, dword kind, dword usage, const s_typed_bytes *key);
