// Online library: signing in at the ticket services. Conversions of times and names, encrypted data with a checksum, the
// items that prove who asks, coding and decoding of the messages, the two requests (console and services) and their answers.
// The two halves (to 3c36e6 and behind it) are one source: the second needs the bodies of the first.
// @flags /O1 /Oi
#include "xl.h"
#include <xboxkrnl/xboxkrnl.h>
// @symbol _memmove 0x320890
// @symbol _strchr 0x3219f0
// @symbol __alloca_probe 0x320560

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memmove(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	unsigned int strlen(const char *);
	int __cdecl toupper(int);
	void *__cdecl _alloca(unsigned int);
	char *__stdcall lstrcpynA(char *, const char *, int);
}

// Results; 0 = good
#define KRB_ERR_GENERIC 60                 // no memory, or a message that cannot be coded or decoded
#define KRB_AP_ERR_SKEW 37                 // in an answer: our clock is wrong
#define NOT_BUILT ((long)0xc000009a)       // STATUS_INSUFFICIENT_RESOURCES: also when the coding of a message fails
#define NOT_ACCEPTED ((long)0xc000006d)    // STATUS_LOGON_FAILURE: the answer is not to be trusted
#define OUT_OF_SPACE ((long)0xafff003c)    // KRB_ERR_GENERIC in the form of an error from a server
#define SERVER_ERROR 0xafff0000            // with the error code of the answer in the lower half
#define MESSAGE_INCOMPLETE 0x80000001
#define ASN1_END_OF_DATA -1002             // of the message coder
#define ASN1_BAD_ARGUMENT -1009
#define CODER_USES_BUFFER 8                // the memory of the caller
#define CODER_OWN_BUFFER 16
// Kerberos (RFC 1510 and 4757)
#define KERBEROS_VERSION 5
#define KRB_AS_REQ 10                      // types of messages
#define KRB_TGS_REQ 12
#define KRB_AP_REQ 14
#define KRB_AP_REP 15
#define NAME_SERVICE 2                     // kinds of names
#define NAME_ENTERPRISE 10
#define RC4_HMAC 23                        // the only kind of encryption that is used here
#define CHECKSUM_MD5 7
#define DATA_FOR_SERVICE -131              // stands in for the kind of a checksum or key: the data are for service or console
#define OPTION_CANONICALIZE 0x10000
#define OPTION_MUTUAL 0x20000000           // the service has to prove itself, too
// What a piece of encrypted data is for; goes into its key
#define USE_TIME 1
#define USE_FIRST_REPLY 3
#define USE_TICKET_REQUEST 7               // an authenticator for the ticket service
#define USE_REPLY 8
#define USE_SERVICE_REQUEST 11             // an authenticator for any other service
#define USE_SERVICE_REPLY 12
#define USE_WANTED_SERVICES 0x4b1          // the rest is not part of Kerberos
#define USE_GRANTED_SERVICES 0x4b2
#define USE_ACCOUNT 0x4b3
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
// Items that go with a request or an answer (PA-DATA)
#define ITEM_TICKET_REQUEST 1              // the ticket that the request is built on, with an authenticator
#define ITEM_TIME 2
#define ITEM_PREVIOUS_TICKET 0x82
#define ITEM_WISH 0x83
#define ITEM_WANTED_SERVICES 0xc9
#define ITEM_GRANTED_SERVICES 0xca
#define ITEM_ACCOUNT 0xcb
#define ITEM_KEY_PROOF 0xcc
#define ITEM_ERROR_DATA 0xcd
#define ITEM_VERSIONS 0xce
// Which optional parts a record has (flags)
#define REQUEST_HAS_ITEMS 0x80
#define BODY_HAS_NAME 0x80
#define BODY_HAS_SERVICE 0x40
#define REPLY_HAS_ITEMS 0x80
#define ERROR_HAS_NONCE 8
#define ERROR_HAS_DATA 4
#define STAMP_HAS_MICROSECONDS 0x80
#define WISH_HAS_LIST 0x80
#define RECEIPT_HAS_KEY 0x80
#define AUTHENTICATOR_HAS_CHECKSUM 0x80
#define AUTHENTICATOR_HAS_NUMBER 0x20
// Sizes
#define COUNT_OF_SIMPLE_LIST 12            // up to so many services stand in ids, more in short_ids and long_ids
#define SIZE_ACCOUNT 0x54                  // of what an answer brings, and encrypted
#define SIZE_ACCOUNT_SEALED 0x6c
#define SIZE_GRANTED_SERVICES 0xe0
#define SIZE_GRANTED_SERVICES_SEALED 0xf8
#define TAG_ACCOUNT 0x2010                 // tag of memory

struct c_client;
struct s_coder;                   // of the message coder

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

struct s_key
{
	dword kind;                   // RC4_HMAC
	dword size;                   // 0x4
	byte *data;                   // 0x8
};

struct s_name_part { s_name_part *next; const char *text; };
struct s_name { long kind; s_name_part *parts; };

struct s_item { dword type; dword size; byte *data; };   // ITEM_...

struct s_item_list                    // one element of the list that goes with a request
{
	s_item_list *next;
	s_item item;                  // 0x4
};

struct s_time                     // 14 bytes: as it stands in a message
{
	word year;
	byte month;                   // 0x2
	byte day;                     // 0x3
	byte hour;                    // 0x4
	byte minute;                  // 0x5
	byte second;                  // 0x6
	word milliseconds;            // 0x8
	byte universal;               // 0xa
	word difference;              // 0xc
};

struct s_encrypted                // encrypted data, as it stands in a message
{
	byte flags;
	long kind;                    // 0x4
	long version;                 // 0x8
	dword size;                   // 0xc
	byte *data;                   // 0x10
};

struct s_checksum { dword kind; dword size; byte *data; };

struct s_kerberos_ticket { dword body[11]; };

struct s_account                  // of a user or of the console
{
	qword id;
	dword flags;                  // 0x8
	char name[24];                // 0xc
	char domain[20];              // 0x24
	char realm[24];               // 0x38
	byte key[16];                 // 0x50
};

struct s_ticket                   // 0x568 bytes: for the console and its users
{
	qword machine_id;
	qword user_ids[4];            // 0x8
	int64 start;                  // 0x28
	int64 end;                    // 0x30
	dword request_count;          // 0x38
	dword nonces[8];              // 0x3c: of the requests so far; the answer names one of them
	byte account_key[16];         // 0x5c: of the user or console that asked last
	byte request_key[16];         // 0x6c: the request and its answer are encrypted with it
	dword error_data_size;        // 0x7c
	byte error_data[40];          // 0x80: came with an error, goes along with the next request
	s_ticket *previous;           // 0xa8: the ticket for the users before this one
	byte *account;                // 0xac: of the console, if the answer brings one
	char client_name[64];         // 0xb0: to whom the ticket was given: number of the kind and the parts of the name as texts
	char client_realm[24];        // 0xf0
	char server_realm[24];        // 0x108: whose ticket service was asked for
	byte unknown_120[0x20];
	byte key[16];                 // 0x140: goes with the ticket
	byte digest[20];              // 0x150
	dword ticket_size;            // 0x164
	byte ticket[1024];            // 0x168: coded
};

struct s_address { dword address; word port; word unknown_6; dword id; };

#pragma pack(push, 4)
struct s_services_ticket          // 0x6e0 bytes: for the services of a logon
{
	byte unknown_000[0x30];
	dword count;                  // 0x30
	union
	{
		dword ids[12];            // 0x34
		struct { byte short_ids[32]; dword long_ids[4]; };
	};
	int64 start;                  // 0x64
	int64 end;                    // 0x6c
	dword request_count;          // 0x74
	dword nonces[8];              // 0x78: of the requests so far
	byte request_times[0xd8 - 0x98];   // 0x98: eight times of 64 bits
	long status;                  // 0xd8: for all services together
	byte unknown_0dc[0x1b8 - 0xdc];
	dword address;                // 0x1b8: of all services
	dword send_limits;            // 0x1bc
	word short_ports[12];         // 0x1c0
	word long_ports[4];           // 0x1d8
	dword user_results[4];        // 0x1e0
	dword user_flags[4];          // 0x1f0
	dword results[12];            // 0x200: for each service
	dword long_results[4];        // 0x230: with up to 12 services the 12 ports instead
	byte unknown_240[8];
	char client_name[64];         // 0x248: to whom the ticket was given
	char client_realm[24];        // 0x288
	byte server_realm[24];        // 0x2a0
	byte key[16];                 // 0x2b8: goes with the ticket
	byte digest[20];              // 0x2c8
	dword ticket_size;            // 0x2dc
	byte ticket[1024];            // 0x2e0: coded
};
#pragma pack(pop)

struct s_granted { dword id; dword result; dword port; };

struct s_granted_services         // 0xe0 bytes: what the answer says about the services
{
	long status;
	dword user_results[4];        // 0x4
	dword user_flags[4];          // 0x14
	dword send_limits;            // 0x24
	byte unknown_28[0x20];
	dword address;                // 0x48
	byte unknown_4c[4];
	union
	{
		s_granted entries[12];    // 0x50
		struct
		{
			struct { byte id; byte unknown_1; word port; dword result; } short_entries[12];   // 0x50
			s_granted long_entries[4];   // 0xb0
		};
	};
};

struct s_request_body             // 0x70 bytes: what is asked for (KDC-REQ-BODY)
{
	byte flags;                   // BODY_HAS_...
	dword option_bits;            // 0x4: how many bits the options have
	dword *options;               // 0x8
	s_name name;                  // 0xc
	const char *realm;            // 0x14
	s_name service;               // 0x18
	byte unknown_20[0x2e - 0x20]; // the time from which on it shall be valid
	s_time till;                  // 0x2e
	byte renew_till[0x4c - 0x3c]; // 0x3c: a time, too
	dword nonce;                  // 0x4c
	const void *encryptions;      // 0x50: list of the kinds that the console knows
	byte unknown_54[0x70 - 0x54];
};

struct s_request                  // 0x80 bytes: for a ticket (KDC-REQ)
{
	byte flags;
	long version;                 // 0x4
	long type;                    // 0x8
	s_item_list *items;               // 0xc
	s_request_body body;          // 0x10
};

struct s_reply                    // the answer: a ticket (KDC-REP)
{
	byte flags;
	long version;                 // 0x4
	long type;                    // 0x8
	s_item_list *items;               // 0xc
	const char *realm;            // 0x10: with the name: for whom
	s_name name;                  // 0x14
	byte ticket[44];              // 0x1c
	s_encrypted part;             // 0x48
};

struct s_reply_part               // the encrypted part of it
{
	byte flags;
	long key_kind;                // 0x4
	dword key_size;               // 0x8
	byte *key;                    // 0xc
	byte unknown_10[4];
	dword nonce;                  // 0x14
	byte unknown_18[0x3e - 0x18];
	s_time start;                 // 0x3e
	s_time end;                   // 0x4c
};

struct s_error                    // the answer: an error (KRB-ERROR)
{
	byte flags;
	byte unknown_01[0x20 - 1];
	s_time time;                  // 0x20: of the server
	long microseconds;            // 0x30
	dword code;                   // 0x34
	byte unknown_38[0x50 - 0x38];
	dword nonce_size;             // 0x50: in the place of a text
	dword *nonce;                 // 0x54
	dword data_size;              // 0x58
	byte *data;                   // 0x5c
};

struct s_wrapped { long version; long type; s_encrypted data; };   // the answer of a service (AP-REP)

struct s_receipt                  // the encrypted part of it: the time of the request, and data in the place of a key
{
	byte flags;
	s_time time;                  // 0x2
	long microseconds;            // 0x10
	long kind;                    // 0x14: DATA_FOR_SERVICE
	dword size;                   // 0x18
	byte *data;                   // 0x1c
};

struct s_stamp { word flags; s_time time; long microseconds; };

struct s_console_part { byte unknown_00[8]; qword users[4]; };

struct s_service_request          // 0x6c bytes: the wanted services, and for whom
{
	word version;
	word size;                    // 0x2
	dword library[2];             // 0x4: its version
	dword title_id;               // 0xc
	dword title_version;          // 0x10
	dword title_region;           // 0x14
	s_data user_ids[4];           // 0x18: numbers of 64 bits
	dword count;                  // 0x38
	dword ids[12];                // 0x3c
};

struct s_authenticator            // 0x48 bytes: proves that the sender knows the key of the ticket
{
	byte flags;
	long version;                 // 0x4
	const char *realm;            // 0x8
	s_name name;                  // 0xc
	s_checksum checksum;          // 0x14
	long microseconds;            // 0x20
	s_time time;                  // 0x24
	byte unknown_32[0x40 - 0x32];
	dword number;                 // 0x40: the nonce of the request
	byte unknown_44[4];
};

struct s_ticket_use               // 0x50 bytes: shows a ticket (AP-REQ)
{
	long version;
	long type;                    // 0x4
	dword option_bits;            // 0x8
	dword *options;               // 0xc
	s_kerberos_ticket ticket;              // 0x10
	s_encrypted authenticator;    // 0x3c
};

struct s_md5                      // 0x70 bytes
{
	qword unknown_00[11];
	dword unknown_58;
	byte digest[16];              // 0x5c
};

struct s_coder                    // state of the message coder
{
	byte unknown_00[0x10];
	byte *buffer;                 // 0x10
	dword size;                   // 0x14
	dword length;                 // 0x18: of the coded message
};

struct c_client
{
	long references;
	dword title_id;               // 0x4
	dword title_version;          // 0x8
	dword title_region;           // 0xc
	byte unknown_10[0xa0 - 0x10];
	byte asn_module[4];           // 0xa0: description of all messages for the coder

	long service_decode_reply(s_services_ticket *ticket, const int64 *times, dword count, byte *out, dword out_size, const byte *data, dword size);
	long ticket_encode_request(long for_console, const s_account *account, byte *out, dword *out_size, s_ticket *ticket);
	long ticket_decode_reply(const byte *data, dword size, s_ticket *ticket);
	long services_ticket_decode_reply(const s_ticket *console_ticket, const byte *data, dword size, s_services_ticket *ticket);
	long services_ticket_encode_request(s_ticket *console_ticket, byte *out, dword *size, s_services_ticket *ticket);
	long service_encode_request(s_services_ticket *ticket, int64 *time, byte *data, dword data_size, byte *out, dword *size);
	void function_3cf97a();
	void *heap_allocate(dword size, dword tag);
};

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

// a member of an arena by its offset
__forceinline dword member(const s_arena *arena, dword offset)
{
	return *(const dword *)((const byte *)arena + offset);
}

__forceinline void open_section(s_arena *arena)
{
	s_arena *a = arena;
	a->marks[member(a, 0x14)] = (byte *)member(a, 8);
	a->depth++;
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

// the same after a failure
__forceinline void drop_section(s_arena *arena)
{
	byte **next = &arena->next;
	byte *end = *next;
	arena->depth--;
	byte *start = arena->marks[arena->depth];
	*next = start;
	memset(start, 0, end - start);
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

int __cdecl online_print(char *out, dword size, const char *format, ...);
void __stdcall function_2d6f96(const void *key, dword key_size, const void *a, dword a_size, const void *b, dword b_size, void *digest);
void __stdcall function_2d6f90(void *context);
void __stdcall function_2d6f8a(void *context, const void *data, dword size);
void __stdcall function_2d6f84(void *context, void *digest);
void __stdcall function_36d1ee(void *state, dword size, const void *key);
void __stdcall function_36d1e8(void *state, dword size, void *data);
void __stdcall function_3dfc5e(s_md5 *context);
void __stdcall function_3dfc9c(s_md5 *context, const void *data, dword size);
void __stdcall function_3dfdca(s_md5 *context);
void __stdcall function_3303f3(int64 *time);
long __cdecl function_32173b(const char *);
long __stdcall function_3cd0c0(void *out, dword size);
void __stdcall asn1_encoder_detach(s_coder *encoder);
void __stdcall asn1_decoder_detach(s_coder *decoder);
long __stdcall asn1_decoder_create(s_arena *arena, void *messages, s_coder **decoder, long, long, long);
long __stdcall asn1_encoder_create(s_arena *arena, void *messages, s_coder **encoder, long, long, long);
long __stdcall asn1_decode(s_coder *decoder, void **value, dword type, dword flags, const void *data, dword size);
long __stdcall asn1_encode(s_coder *encoder, const void *value, dword type, dword flags, void *data, dword size);
extern int64 g_online_last_time;              // the last time that was handed out
extern dword g_online_time_step;              // and what is added while the clock stands still




__forceinline long is_unset(const s_time *time)
{
	s_time zero;
	memset(&zero, 0, sizeof(zero));
	zero.universal = 1;
	if (memcmp(&zero, time, sizeof(zero)) == 0)
		return 1;
	zero.year = 1970;
	zero.month = 1;
	zero.day = 1;
	if (memcmp(&zero, time, sizeof(zero)) == 0)
		return 1;
	return 0;
}

// Looks for the item of a type; 0 if there is none.
// @retail 0x3c2559
s_item *__stdcall kerberos_find_item(dword type, s_item_list *list)
{
	while (list != 0)
	{
		if (list->item.type == type)
			break;
		list = list->next;
	}
	return list != 0 ? &list->item : 0;
}

// A time from a message as system time; 0 for an empty one or the start of 1970.
// @retail 0x3c257a
void __stdcall kerberos_time_to_system(int64 *out, const s_time *time, long microseconds)
{
	if (is_unset(time))
		*out = 0;
	else
	{
		TIME_FIELDS fields;
		fields.Year = time->year;
		fields.Month = time->month;
		fields.Day = time->day;
		fields.Hour = time->hour;
		fields.Minute = time->minute;
		fields.Second = time->second;
		fields.Milliseconds = time->milliseconds;
		fields.Weekday = 0;
		RtlTimeFieldsToTime(&fields, (LARGE_INTEGER *)out);
		*out += microseconds * 10;
	}
}

// The way back; 0 becomes the start of 1970, years behind 2037 become 2037.
// @retail 0x3c262e
void __stdcall kerberos_time_from_system(s_time *out, long *microseconds, const int64 *time)
{
	memset(out, 0, sizeof(*out));
	if (*time == 0)
	{
		out->year = 1970;
		out->month = 1;
		out->day = 1;
		if (microseconds != 0)
			*microseconds = 0;
	}
	else
	{
		TIME_FIELDS fields;
		RtlTimeToTimeFields((LARGE_INTEGER *)time, &fields);
		if (fields.Year > 2037)
			out->year = 2037;
		else
			out->year = fields.Year;
		out->month = (byte)fields.Month;
		out->day = (byte)fields.Day;
		out->hour = (byte)fields.Hour;
		out->minute = (byte)fields.Minute;
		out->second = (byte)fields.Second;
		out->milliseconds = 0;
		if (microseconds != 0)
			*microseconds = (long)(*time / 10 % 1000000);
		out->difference = 0;
	}
	out->universal = 1;
}

// Closes an encoder or a decoder.
// @retail 0x3c26dd
void __stdcall kerberos_end_coding(s_coder *encoder, s_coder *decoder)
{
	if (encoder != 0)
		asn1_encoder_detach(encoder);
	else if (decoder != 0)
		asn1_decoder_detach(decoder);
}

// A number in the order of the network.
// @retail 0x3c2702
dword __stdcall kerberos_swap_bytes(dword value)
{
	union { dword whole; byte bytes[4]; } out;
	out.bytes[0] = ((byte *)&value)[3];
	out.bytes[1] = ((byte *)&value)[2];
	out.bytes[2] = ((byte *)&value)[1];
	out.bytes[3] = ((byte *)&value)[0];
	return out.whole;
}

// The time. If the clock still stands as at the last call a few microseconds are added, so that no two calls get the same.
// @retail 0x3c2722
void __stdcall kerberos_get_new_time(int64 *out)
{
	function_3303f3(out);
	int64 time = *out;
	if (time == g_online_last_time)
	{
		g_online_time_step += 10;
		*out += g_online_time_step;
	}
	else
	{
		g_online_time_step = 0;
		g_online_last_time = time;
	}
}

// Sets the clock of the console.
// @retail 0x3c276c
void __stdcall kerberos_set_clock(int64 time)
{
	NtSetSystemTime((LARGE_INTEGER *)&time, 0);
}

// A name as text: the number of its kind and its parts, each with a zero behind it, and one more zero at the end.
// @retail 0x3c277c
long __stdcall kerberos_name_to_text(const s_name *name, dword size, char *out)
{
	long result = 0;
	if (online_print(out, size, "%d", name->kind) < 0)
		result = NOT_BUILT;
	else
	{
		char *text = out + strlen(out) + 1;
		out += size;
		for (s_name_part *part = name->parts; part != 0; part = part->next)
		{
			dword length = strlen(part->text) + 1;
			if (text + length + 1 > out)
			{
				result = KRB_ERR_GENERIC;
				goto done;
			}
			memcpy(text, part->text, length);
			text += length;
		}
		*text = 0;
	}
done:
	return result;
}

// Checksum with a key (HMAC with MD5) over up to two blocks.
// @retail 0x3c2813
byte __stdcall kerberos_hmac_md5(const void *key, dword key_size, const void *first, dword first_size, const void *second, dword second_size, void *digest)
{
	s_md5 context;
	byte inner[64];
	byte outer[64];
	byte last[80];
	if (key_size > 64)
		key_size = 64;
	memset(inner, 0, sizeof(inner));
	memcpy(inner, key, key_size);
	memset(outer, 0, sizeof(outer));
	memcpy(outer, key, key_size);
	for (dword i = 0; i < 64; i += 4)
	{
		*(dword *)(inner + i) ^= 0x36363636;
		*(dword *)(outer + i) ^= 0x5c5c5c5c;
	}
	function_3dfc5e(&context);
	function_3dfc9c(&context, inner, sizeof(inner));
	if (first_size != 0)
		function_3dfc9c(&context, first, first_size);
	if (second_size != 0)
		function_3dfc9c(&context, second, second_size);
	function_3dfdca(&context);
	memcpy(last, outer, sizeof(outer));
	memcpy(last + 64, context.digest, 16);
	function_3dfc5e(&context);
	function_3dfc9c(&context, last, sizeof(last));
	function_3dfdca(&context);
	memcpy(digest, context.digest, 16);
	return 1;
}

struct s_sealed { byte checksum[16]; byte random[8]; };       // in front of encrypted data

// Decrypts with RC4 and compares the checksum. The number of the use goes into the key.
// @retail 0x3c2930
long __stdcall kerberos_decrypt_bytes(const void *key, dword key_size, dword usage, const byte *data, dword size, byte *out, dword *out_size)
{
	byte state[260];
	byte data_key[16];
	byte digest[16];
	byte usage_key[16];
	s_sealed head;
	if (size < sizeof(head))
		return NOT_ACCEPTED;
	kerberos_hmac_md5(key, key_size, &usage, 4, 0, 0, usage_key);
	memcpy(&head, data, sizeof(head));
	*out_size = size - sizeof(head);
	memmove(out, data + sizeof(head), size - sizeof(head));
	kerberos_hmac_md5(usage_key, 16, head.checksum, 16, 0, 0, data_key);
	function_36d1ee(state, 16, data_key);
	function_36d1e8(state, 8, head.random);
	function_36d1e8(state, *out_size, out);
	kerberos_hmac_md5(usage_key, 16, head.random, 8, out, *out_size, digest);
	return memcmp(head.checksum, digest, 16) == 0 ? 0 : NOT_ACCEPTED;
}

// Makes the key for the items of a single request, out of a key and the nonce of the request.
// @retail 0x3c2a0f
void __stdcall kerberos_make_nonce_key(s_arena *arena, const s_key *key, dword nonce, void *digest)
{
	s_md5 context;
	byte signature_key[16];
	dword prefix = 0x402;
	kerberos_hmac_md5(key->data, key->size, "signaturekey", 13, 0, 0, signature_key);
	function_3dfc5e(&context);
	function_3dfc9c(&context, &prefix, 4);
	function_3dfc9c(&context, &nonce, 4);
	function_3dfdca(&context);
	kerberos_hmac_md5(signature_key, 16, context.digest, 16, 0, 0, digest);
}

// Adds an item that proves who asks: the time, a checksum of the name, and one of the time, both with the key of the account.
// @retail 0x3c2a94
long __stdcall kerberos_add_key_proof(s_arena *arena, const char *name, const s_key *key, s_item_list **list)
{
	long result = 0;
	s_item_list *entry = (s_item_list *)take(arena, sizeof(s_item_list));
	if (entry == 0)
		result = NOT_BUILT;
	else
	{
		byte *data = take(arena, 0x30);
		if (data == 0)
			result = NOT_BUILT;
		else
		{
			byte context[0x74];
			byte digest[20];
			char text[16];
			memset(text, 0, sizeof(text));
			for (dword i = 0; i < 16 && name[i] != 0; i++)
				text[i] = (char)toupper(name[i]);
			function_2d6f96(key->data, key->size, text, 16, 0, 0, data + 8);
			function_2d6f96(key->data, key->size, text, 16, text, 16, digest);
			kerberos_get_new_time((int64 *)data);
			function_2d6f90(context);
			function_2d6f8a(context, digest, 8);
			function_2d6f8a(context, data, 8);
			function_2d6f84(context, data + 0x1c);
			entry->item.type = ITEM_KEY_PROOF;
			entry->item.size = 0x30;
			entry->item.data = data;
			entry->next = *list;
			*list = entry;
		}
	}
	return result;
}

// Adds the data that came with an error of the server as an item.
// @retail 0x3c2bba
long __stdcall kerberos_add_error_data(s_arena *arena, dword size, const void *from, s_item_list **list)
{
	long result = 0;
	s_item_list *entry = (s_item_list *)take(arena, sizeof(s_item_list));
	if (entry == 0)
		result = NOT_BUILT;
	else
	{
		byte *data = take(arena, ALIGNED(size));
		if (data == 0)
			result = NOT_BUILT;
		else
		{
			memcpy(data, from, size);
			entry->item.size = size;
			entry->item.type = ITEM_ERROR_DATA;
			entry->item.data = data;
			entry->next = *list;
			*list = entry;
		}
	}
	return result;
}

__forceinline int write_versions(char *out, dword title_id, dword title_version)
{
	return online_print(out, 0x80, "Xbox Version=%s Title=0x%08X TitleVersion=%d", "1.00.5849.12", title_id, title_version);
}

// Adds the versions of library and title as a signed text.
// @retail 0x3c2c49
long __stdcall kerberos_add_versions(s_arena *arena, const s_key *key, dword nonce, s_item_list **list)
{
	long result = 0;
	s_item_list *entry = (s_item_list *)take(arena, sizeof(s_item_list));
	if (entry == 0)
		result = NOT_BUILT;
	else
	{
		byte *data = take(arena, 0x94);
		if (data == 0)
			result = NOT_BUILT;
		else
		{
			byte digest[16];
			open_section(arena);
			kerberos_make_nonce_key(arena, key, nonce, digest);
			long length = write_versions((char *)data + 0x14, arena->client->title_id, arena->client->title_version) + 1;
			if (length < 0)
			{
				result = NOT_BUILT;
				close_section(arena);
			}
			else
			{
				function_2d6f96(digest, 16, data + 0x14, length, 0, 0, data);
				entry->item.data = data;
				entry->item.size = length + 0x14;
				close_section(arena);
				entry->item.type = ITEM_VERSIONS;
				entry->next = *list;
				*list = entry;
			}
		}
	}
	return result;
}

// Makes the key of a request that builds on an earlier ticket, out of the key of the account and that of the ticket.
// @retail 0x3c2d74
void __stdcall kerberos_make_request_key(const s_key *key, const s_ticket *previous, void *digest)
{
	s_md5 context;
	byte signature_key[16];
	dword prefix = 0x400;
	kerberos_hmac_md5(key->data, key->size, "signaturekey", 13, 0, 0, signature_key);
	function_3dfc5e(&context);
	function_3dfc9c(&context, &prefix, 4);
	function_3dfc9c(&context, previous->key, 16);
	function_3dfdca(&context);
	kerberos_hmac_md5(signature_key, 16, context.digest, 16, 0, 0, digest);
}

// Makes an encoder or a decoder for the messages.
// @retail 0x3c2dfe
long __stdcall kerberos_begin_coding(s_arena *arena, s_coder **encoder, s_coder **decoder)
{
	long result = KRB_ERR_GENERIC;
	void *module = arena->client->asn_module;
	long error;
	if (encoder != 0)
		error = asn1_encoder_create(arena, module, encoder, 0, 0, 0);
	else
		error = asn1_decoder_create(arena, module, decoder, 0, 0, 0);
	if (error == 0)
		result = 0;
	return result;
}

struct s_kept { dword unknown_0; byte *data; byte **to; dword size; };   // see KEEP and RESTORE

__forceinline void restore(s_arena *arena, s_kept *kept)
{
	if (kept->data != 0)
	{
		byte *memory = take(arena, ALIGNED(kept->size));
		*kept->to = memory;
		memcpy(memory, kept->data, kept->size);
	}
}

// Codes a record as a message, into the memory of the caller or of the arena.
// @retail 0x3c2e3f
long __stdcall kerberos_encode(s_arena *arena, const void *value, dword type, dword *size, byte **data)
{
	s_coder *encoder = 0;
	long result = kerberos_begin_coding(arena, &encoder, 0);
	if (result == 0)
	{
		s_kept kept;
		long error;
		open_section(arena);
		kept.data = 0;
		if (*data != 0)
			error = asn1_encode(encoder, value, type, CODER_USES_BUFFER, *data, *size);
		else
			error = asn1_encode(encoder, value, type, CODER_OWN_BUFFER, 0, 0);
		if (error < 0)
		{
			result = KRB_ERR_GENERIC;
			goto failed;
		}
		if (*data != 0)
		{
			if (*data == encoder->buffer)
				*size = encoder->length;
			else
			{
				*size = 0;
				*data = 0;
				result = NOT_BUILT;
failed:
				drop_section(arena);
				goto done;
			}
		}
		else
		{
			*size = encoder->length;
			*data = encoder->buffer;
			dword bytes = *size;
			const byte *from = *data;
			byte *copy;
			KEEP(arena, copy, from, bytes);
			kept.to = data;
			kept.size = bytes;
			kept.data = copy;
		}
		kerberos_end_coding(encoder, 0);
		close_section(arena);
		restore(arena, &kept);
	}
done:
	return result;
}

// Decodes a message. A message that is cut short has an error code of its own.
// @retail 0x3c2fb9
long __stdcall kerberos_decode(s_arena *arena, const void *data, dword size, dword type, void **value)
{
	s_coder *decoder = 0;
	long result = kerberos_begin_coding(arena, 0, &decoder);
	if (result == 0)
	{
		*value = 0;
		long error = asn1_decode(decoder, value, type, CODER_USES_BUFFER, data, size);
		if (error < 0)
		{
			if (error != ASN1_BAD_ARGUMENT && error != ASN1_END_OF_DATA)
				result = KRB_ERR_GENERIC;
			else
				result = MESSAGE_INCOMPLETE;
			*value = 0;
		}
		kerberos_end_coding(0, decoder);
	}
	return result;
}

// Decrypts the encrypted part of a message with a key.
// @retail 0x3c3021
long __stdcall kerberos_decrypt(s_arena *arena, const s_encrypted *from, const s_key *key, dword usage, dword *size, byte *out)
{
	long result = 0;
	if (kerberos_decrypt_bytes(key->data, key->size, usage, from->data, from->size, out, size) < 0)
		result = NOT_ACCEPTED;
	return result;
}

// Makes a name of one or two parts.
// @retail 0x3c3057
long __stdcall kerberos_make_name(s_arena *arena, s_name *name, long kind, const char *first, const char *second)
{
	long result = 0;
	name->kind = kind;
	s_name_part *part = (s_name_part *)take(arena, sizeof(s_name_part));
	if (part == 0)
		result = KRB_ERR_GENERIC;
	else
	{
		part->text = first;
		part->next = 0;
		name->parts = part;
		if (second != 0)
		{
			s_name_part *more = (s_name_part *)take(arena, sizeof(s_name_part));
			if (more == 0)
				result = KRB_ERR_GENERIC;
			else
			{
				more->next = 0;
				more->text = second;
				part->next = more;
			}
		}
	}
	return result;
}

// The way back from kerberos_name_to_text.
// @retail 0x3c30c3
long __stdcall kerberos_name_from_text(s_arena *arena, const char *from, s_name *name)
{
	long result = 0;
	memset(name, 0, sizeof(*name));
	name->kind = function_32173b(from);
	const char *text = from + strlen(from) + 1;
	s_name_part *last = 0;
	while (*text != 0)
	{
		s_name_part *part = (s_name_part *)take(arena, sizeof(s_name_part));
		if (part == 0)
		{
			result = KRB_ERR_GENERIC;
			break;
		}
		part->next = 0;
		part->text = text;
		if (last != 0)
			last->next = part;
		else
			name->parts = part;
		last = part;
		text += strlen(text) + 1;
	}
	return result;
}

// Puts checksum and random bytes in front of the data and encrypts with RC4. The number of the use goes into the key.
// @retail 0x3c3154
long __stdcall kerberos_encrypt_bytes(s_arena *arena, const void *key, dword key_size, dword usage, const void *data, dword size, byte *out, dword *out_size)
{
	byte state[260];
	byte data_key[16];
	byte usage_key[16];
	kerberos_hmac_md5(key, key_size, &usage, 4, 0, 0, usage_key);
	memmove(out + sizeof(s_sealed), data, size);
	*out_size = size + sizeof(s_sealed);
	s_sealed *head = (s_sealed *)out;
	memset(head->checksum, 0, 16);
	function_3cd0c0(head->random, 8);
	kerberos_hmac_md5(usage_key, 16, head->random, *out_size - 16, 0, 0, head->checksum);
	kerberos_hmac_md5(usage_key, 16, head->checksum, 16, 0, 0, data_key);
	function_36d1ee(state, 16, data_key);
	function_36d1e8(state, *out_size - 16, head->random);
	return 0;
}

// MD5 checksum of the body of a request; it goes into the authenticator.
// @retail 0x3c3205
long __stdcall kerberos_sum_request_body(s_arena *arena, const void *value, s_checksum *out)
{
	s_data coded = { 0, 0 };
	long result = 0;
	memset(out, 0, sizeof(*out));
	out->data = take(arena, 16);
	if (out->data == 0)
		result = NOT_BUILT;
	else
	{
		out->size = 16;
		out->kind = CHECKSUM_MD5;
		open_section(arena);
		if (kerberos_encode(arena, value, TYPE_REQUEST_BODY, &coded.size, &coded.data) != 0)
			result = NOT_BUILT;
		else
		{
			s_md5 context;
			function_3dfc5e(&context);
			function_3dfc9c(&context, coded.data, coded.size);
			function_3dfdca(&context);
			memcpy(out->data, context.digest, 16);
		}
		close_section(arena);
	}
	return result;
}

// Decrypts the account of the console that came with an answer. The nonces of all requests so far are tried.
// @retail 0x3c32e0
long __stdcall kerberos_decrypt_account(s_arena *arena, const s_item *item, const s_key *key, s_ticket *ticket)
{
	s_encrypted *message = 0;
	open_section(arena);
	long result = kerberos_decode(arena, item->data, item->size, TYPE_ENCRYPTED, (void **)&message);
	if (result == 0)
	{
		dword i;
		dword size;
		if (message->size != SIZE_ACCOUNT_SEALED)
			goto bad;
		for (i = 0; i < ticket->request_count; i++)
		{
			byte digest[16];
			s_key answer_key;
			answer_key.kind = RC4_HMAC;
			answer_key.size = 16;
			answer_key.data = digest;
			kerberos_make_nonce_key(arena, key, ticket->nonces[i], digest);
			if (kerberos_decrypt(arena, message, &answer_key, USE_ACCOUNT, &size, ticket->account) == 0)
			{
				if (size != SIZE_ACCOUNT)
					goto bad;
				break;
			}
		}
		if (i == ticket->request_count)
		{
bad:
			result = NOT_ACCEPTED;
		}
		else
			result = 0;
	}
	close_section(arena);
	return result;
}

// The same for what the answer says about the services.
// @retail 0x3c33c9
long __stdcall kerberos_decrypt_services(s_arena *arena, const s_item *item, const s_key *key, s_services_ticket *ticket, byte *out)
{
	s_encrypted *message = 0;
	open_section(arena);
	long result = kerberos_decode(arena, item->data, item->size, TYPE_ENCRYPTED, (void **)&message);
	if (result == 0)
	{
		dword i;
		dword size;
		if (message->size != SIZE_GRANTED_SERVICES_SEALED)
			goto bad;
		for (i = 0; i < ticket->request_count; i++)
		{
			byte digest[16];
			s_key answer_key;
			answer_key.kind = RC4_HMAC;
			answer_key.size = 16;
			answer_key.data = digest;
			kerberos_make_nonce_key(arena, key, ticket->nonces[i], digest);
			if (kerberos_decrypt(arena, message, &answer_key, USE_GRANTED_SERVICES, &size, out) == 0)
			{
				if (size != SIZE_GRANTED_SERVICES)
					goto bad;
				break;
			}
		}
		if (i == ticket->request_count)
		{
bad:
			result = NOT_ACCEPTED;
		}
		else
			result = 0;
	}
	close_section(arena);
	return result;
}

struct s_number { s_number *next; long value; };
struct s_numbers { s_number *first; long count; };

struct s_wish                     // a yes or no, with a yes a list of numbers
{
	word flags;
	byte yes;                     // 0x2
	void *list;                   // 0x4: of numbers
};

struct s_wish_list { void *first; long kind; dword unknown_08; long value; };

// Puts item 0x83 at the end of the list: yes or no, and with a yes the numbers 13 and 14. What they stand for is open.
// @retail 0x3c34b5
long __stdcall kerberos_add_wish(s_arena *arena, long yes, s_item_list **list)
{
	long result = 0;
	s_wish wish;
	dword numbers[4];
	s_item_list *entry = (s_item_list *)take(arena, sizeof(s_item_list));
	if (entry == 0)
	{
		result = NOT_BUILT;
		goto done;
	}
	memset(&wish, 0, sizeof(wish));
	if (yes != 0)
	{
		wish.list = numbers;
		wish.yes = 1;
		wish.flags = WISH_HAS_LIST;
		numbers[0] = (dword)&numbers[2];
		numbers[1] = 13;
		numbers[2] = 0;
		numbers[3] = 14;
	}
	else
		wish.yes = 0;
	if (kerberos_encode(arena, &wish, TYPE_WISH, &entry->item.size, &entry->item.data) != 0)
	{
		result = NOT_BUILT;
		goto done;
	}
	entry->item.type = ITEM_WISH;
	if (*list != 0)
	{
		s_item_list *last = *list;
		while (last->next != 0)
			last = last->next;
		last->next = entry;
	}
	else
		*list = entry;
	entry->next = 0;
done:
	return result;
}

struct s_ticket_list { s_ticket_list *next; s_kerberos_ticket ticket; };

// Adds the ticket that the users before this one have.
// @retail 0x3c3558
long __stdcall kerberos_add_previous_ticket(s_arena *arena, const s_ticket *previous, s_item_list **list)
{
	long result = 0;
	s_item_list *entry = (s_item_list *)take(arena, sizeof(s_item_list));
	if (entry == 0)
		result = NOT_BUILT;
	else
	{
		open_section(arena);
		s_kerberos_ticket *decoded = 0;
		if (kerberos_decode(arena, previous->ticket, previous->ticket_size, TYPE_TICKET, (void **)&decoded) != 0)
			goto failed;
		s_ticket_list *tickets = (s_ticket_list *)take(arena, sizeof(s_ticket_list));
		if (tickets == 0)
			goto failed;
		tickets->ticket = *decoded;
		tickets->next = 0;
		if (kerberos_encode(arena, &tickets, TYPE_TICKET_LIST, &entry->item.size, &entry->item.data) != 0)
		{
failed:
			result = NOT_BUILT;
			drop_section(arena);
			goto done;
		}
		dword size = entry->item.size;
		byte *copy;
		KEEP(arena, copy, entry->item.data, size);
		close_section(arena);
		RESTORE(arena, &entry->item.data, copy, size);
		entry->item.type = ITEM_PREVIOUS_TICKET;
		entry->next = *list;
		*list = entry;
	}
done:
	return result;
}

void __stdcall function_3cfc76(long, long);
extern "C" char *__cdecl strchr(const char *, int);
extern const byte g_online_known_encryptions[];       // the kinds of encryption the console knows
extern const int64 g_online_end_of_time;        // the end of time
extern const dword g_online_library_version[2];     // version of the library

// takes over a block; results go to the caller's buffer if there is one
__forceinline void open_arena(s_arena *arena, void *memory, dword size, byte *spare, dword spare_size)
{
	arena->start = (byte *)memory;
	arena->end = arena->start + size;
	arena->spare_size = 0;
	arena->next = arena->start;
	arena->depth = 0;
	memset(arena->start, 0, size);
	arena->spare = spare;
	if (spare != 0)
		arena->spare_size = spare_size;
}

// Checks the answer of a service: it must name one of the times of our requests. It ends with data for the console.
// @retail 0x3c36e6
long c_client::service_decode_reply(s_services_ticket *ticket, const int64 *times, dword count, byte *out, dword out_size, const byte *data, dword size)
{
	s_arena arena;
	long result;
	s_wrapped *message = 0;
	s_receipt *receipt = 0;
	open_arena(&arena, _alloca(2000), 2000, 0, 0);
	arena.client = this;
	if (kerberos_decode(&arena, data, size, TYPE_AP_REP, (void **)&message) != 0)
	{
		result = NOT_BUILT;
		goto done;
	}
	if (message->version != KERBEROS_VERSION || message->type != KRB_AP_REP)
		return NOT_ACCEPTED;
	{
		s_key key;
		key.kind = RC4_HMAC;
		key.size = 16;
		key.data = ticket->key;
		long error = kerberos_decrypt(&arena, &message->data, &key, USE_SERVICE_REPLY, &message->data.size, message->data.data);
		if (error != 0)
		{
			result = error == KRB_ERR_GENERIC ? NOT_BUILT : NOT_ACCEPTED;
			goto done;
		}
	}
	if (kerberos_decode(&arena, message->data.data, message->data.size, TYPE_AP_REP_PART, (void **)&receipt) != 0)
	{
		result = NOT_BUILT;
		goto done;
	}
	dword i;
	for (i = 0; i < count; i++)
	{
		s_time time;
		long microseconds;
		kerberos_time_from_system(&time, &microseconds, times);
		times++;
		if (microseconds == receipt->microseconds && memcmp(&time, &receipt->time, sizeof(time)) == 0)
			break;
	}
	if (i == count || !(receipt->flags & RECEIPT_HAS_KEY) || receipt->kind != DATA_FOR_SERVICE || receipt->size != out_size)
	{
		result = NOT_ACCEPTED;
		goto done;
	}
	memcpy(out, receipt->data, out_size);
	result = 0;
done:
	return result;
}

// Decrypts the encrypted part of an answer and decodes it.
// @retail 0x3c3852
long __stdcall kerberos_decrypt_and_decode(s_arena *arena, const s_encrypted *from, const s_key *key, dword type, void **value)
{
	*value = 0;
	byte *data = take(arena, ALIGNED(from->size));
	if (data == 0)
		return KRB_ERR_GENERIC;
	dword size = from->size;
	long result = kerberos_decrypt(arena, from, key, type == TYPE_AS_REP ? USE_FIRST_REPLY : USE_REPLY, &size, data);
	if (result == 0)
	{
		result = kerberos_decode(arena, data, size, type, value);
		if (result != 0 && type == TYPE_AS_REP_PART)
			result = kerberos_decode(arena, data, size, TYPE_TGS_REP_PART, value);
	}
	if (result != 0 && *value != 0)
		*value = 0;
	return result;
}

// Encrypts data as part of a message.
// @retail 0x3c38ea
long __stdcall kerberos_encrypt(s_arena *arena, s_encrypted *out, dword size, const void *data, dword kind, dword usage, const s_key *key)
{
	long result = 0;
	out->kind = RC4_HMAC;
	if (kerberos_encrypt_bytes(arena, key->data, key->size, usage, data, size, out->data, &out->size) < 0)
		result = KRB_ERR_GENERIC;
	return result;
}

// Adds the time, encrypted with the key.
// @retail 0x3c3929
long __stdcall kerberos_add_time(s_arena *arena, const s_key *key, const int64 *time, s_item_list **list)
{
	s_stamp stamp = { 0 };
	s_encrypted sealed;
	memset(&sealed, 0, sizeof(sealed));
	long result = 0;
	byte *data = 0;
	dword bytes = 0;
	s_item_list *entry = (s_item_list *)take(arena, sizeof(s_item_list));
	if (entry == 0)
		result = NOT_BUILT;
	else
	{
		open_section(arena);
		kerberos_time_from_system(&stamp.time, &stamp.microseconds, time);
		stamp.flags = STAMP_HAS_MICROSECONDS;
		if (kerberos_encode(arena, &stamp, TYPE_TIME_STAMP, &bytes, &data) != 0)
			goto failed;
		sealed.size = bytes + sizeof(s_sealed);
		sealed.data = take(arena, ALIGNED(sealed.size));
		if (sealed.data == 0)
		{
			result = OUT_OF_SPACE;
			goto drop;
		}
		if (kerberos_encrypt(arena, &sealed, bytes, data, key->kind, USE_TIME, key) != 0)
			goto failed;
		if (kerberos_encode(arena, &sealed, TYPE_ENCRYPTED, &entry->item.size, &entry->item.data) != 0)
		{
failed:
			result = NOT_BUILT;
drop:
			drop_section(arena);
			goto done;
		}
		dword size = entry->item.size;
		byte *copy;
		KEEP(arena, copy, entry->item.data, size);
		close_section(arena);
		RESTORE(arena, &entry->item.data, copy, size);
		entry->item.type = ITEM_TIME;
		entry->next = *list;
		*list = entry;
	}
done:
	return result;
}

// Adds the numbers of the wanted services with title and users, encrypted with a key for this request.
// @retail 0x3c3aff
long __stdcall kerberos_add_wanted_services(s_arena *arena, const s_key *key, const s_ticket *console_ticket, dword nonce, const s_services_ticket *ticket, s_item_list **list)
{
	long result = 0;
	s_encrypted sealed;
	memset(&sealed, 0, sizeof(sealed));
	s_service_request *request = (s_service_request *)_alloca(sizeof(s_service_request));
	memset(request, 0, sizeof(s_service_request));
	s_item_list *entry = (s_item_list *)take(arena, sizeof(s_item_list));
	if (entry == 0)
		result = NOT_BUILT;
	else
	{
		byte digest[16];
		s_key request_key;
		open_section(arena);
		c_client *client = arena->client;
		request->version = 1;
		request->size = sizeof(s_service_request);
		request->library[0] = g_online_library_version[0];
		request->library[1] = g_online_library_version[1];
		request->title_id = client->title_id;
		request->title_version = client->title_version;
		request->title_region = client->title_region;
		for (dword i = 0; i < 4; i++)
			request->user_ids[i] = ((s_data *)console_ticket->user_ids)[i];
		memcpy(request->ids, ticket->ids, sizeof(request->ids));
		request->count = ticket->count;
		kerberos_make_nonce_key(arena, key, nonce, digest);
		request_key.data = digest;
		request_key.kind = RC4_HMAC;
		request_key.size = 16;
		sealed.size = sizeof(s_service_request) + sizeof(s_sealed);
		sealed.data = take(arena, sizeof(s_service_request) + sizeof(s_sealed));
		if (sealed.data == 0)
		{
			result = OUT_OF_SPACE;
			goto drop;
		}
		if (kerberos_encrypt(arena, &sealed, sizeof(s_service_request), request, request_key.kind, USE_WANTED_SERVICES, &request_key) != 0)
			goto failed;
		if (kerberos_encode(arena, &sealed, TYPE_ENCRYPTED, &entry->item.size, &entry->item.data) != 0)
		{
failed:
			result = NOT_BUILT;
drop:
			drop_section(arena);
			goto done;
		}
		dword size = entry->item.size;
		byte *copy;
		KEEP(arena, copy, entry->item.data, size);
		close_section(arena);
		RESTORE(arena, &entry->item.data, copy, size);
		entry->item.type = ITEM_WANTED_SERVICES;
		entry->next = *list;
		*list = entry;
	}
done:
	return result;
}

// Builds the request for the ticket of a user or of the console, on top of an earlier ticket if there is one. The versions are
// signed before the nonce is chosen, so always with 0.
// @retail 0x3c3d33
long c_client::ticket_encode_request(long for_console, const s_account *account, byte *out, dword *out_size, s_ticket *ticket)
{
	s_arena arena;
	s_request request;
	s_key account_key;
	s_key request_key;
	int64 time;
	dword options;
	char name[64];
	s_data coded;
	open_arena(&arena, _alloca(2000), 2000, out, *out_size);
	memset(&request, 0, sizeof(request));
	arena.client = this;
	account_key.kind = RC4_HMAC;
	account_key.size = 16;
	account_key.data = (byte *)account->key;
	request.items = 0;
	if (ticket->previous != 0)
	{
		kerberos_make_request_key(&account_key, ticket->previous, ticket->request_key);
		if (kerberos_add_previous_ticket(&arena, ticket->previous, &request.items) < 0)
			return NOT_BUILT;
	}
	else
		memcpy(ticket->request_key, account_key.data, 16);
	request_key.kind = RC4_HMAC;
	request_key.size = 16;
	request_key.data = ticket->request_key;
	long result = kerberos_add_wish(&arena, 1, &request.items);
	if (result < 0)
		return result;
	kerberos_get_new_time(&time);
	result = kerberos_add_time(&arena, &request_key, &time, &request.items);
	if (result < 0)
		return result;
	result = kerberos_add_versions(&arena, &account_key, request.body.nonce, &request.items);
	if (result < 0)
		return result;
	result = kerberos_add_key_proof(&arena, account->name, &account_key, &request.items);
	if (result < 0)
		return result;
	if (ticket->error_data_size != 0)
	{
		result = kerberos_add_error_data(&arena, ticket->error_data_size, ticket->error_data, &request.items);
		if (result < 0)
			return result;
	}
	if (request.items != 0)
		request.flags |= REQUEST_HAS_ITEMS;
	options = kerberos_swap_bytes(OPTION_CANONICALIZE);
	request.body.option_bits = 32;
	request.body.options = &options;
	function_3cd0c0(&request.body.nonce, 4);
	kerberos_time_from_system(&request.body.till, 0, &g_online_end_of_time);
	if (account->domain[0] != 0)
	{
		if (online_print(name, sizeof(name), "%s@%s", account->name, account->domain) < 0)
			return NOT_BUILT;
	}
	else
		lstrcpynA(name, account->name, sizeof(name));
	char *blank;
	while ((blank = strchr(name, ' ')) != 0)
		*blank = '_';
	if (kerberos_make_name(&arena, &request.body.name, NAME_ENTERPRISE, name, 0) != 0)
		return NOT_BUILT;
	request.body.flags |= BODY_HAS_NAME;
	const char *realm = for_console != 0 ? "XBOX.COM" : account->realm;
	lstrcpynA(ticket->server_realm, realm, sizeof(ticket->server_realm));
	if (kerberos_make_name(&arena, &request.body.service, NAME_SERVICE, "krbtgt", realm) != 0)
		return NOT_BUILT;
	request.body.flags |= BODY_HAS_SERVICE;
	request.body.realm = account->realm;
	coded.size = *out_size;
	coded.data = out;
	request.version = KERBEROS_VERSION;
	request.type = KRB_AS_REQ;
	request.body.encryptions = g_online_known_encryptions;
	if (kerberos_encode(&arena, &request, TYPE_AS_REQ, &coded.size, &coded.data) != 0)
		return NOT_BUILT;
	*out_size = coded.size;
	dword count = 0;
	if (ticket->previous != 0)
	{
		ticket->machine_id = ticket->previous->machine_id;
		for (dword i = 0; i < 4; i++)
		{
			if (ticket->previous->user_ids[i] != 0)
				ticket->user_ids[count++] = ticket->previous->user_ids[i];
		}
	}
	if (for_console == 0)
		ticket->user_ids[count] = account->id;
	ticket->nonces[ticket->request_count++] = request.body.nonce;
	memcpy(ticket->account_key, account->key, 16);
	return 0;
}

// Reads the answer: takes ticket, key and times, and the account of the console if it comes along. An error about a wrong clock
// sets the clock.
// @retail 0x3c406d
long c_client::ticket_decode_reply(const byte *data, dword size, s_ticket *ticket)
{
	s_arena arena;
	long result = 0;
	s_reply *reply = 0;
	s_reply_part *part = 0;
	byte *coded;
	s_error *error = 0;
	open_arena(&arena, _alloca(2000), 2000, 0, 0);
	arena.client = this;
	if (kerberos_decode(&arena, data, size, TYPE_AS_REP, (void **)&reply) != 0)
	{
		if (kerberos_decode(&arena, data, size, TYPE_ERROR, (void **)&error) != 0)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		dword code = error->code;
		result = code | SERVER_ERROR;
		dword i = ticket->request_count;
		if ((error->flags & ERROR_HAS_NONCE) && error->nonce_size == 4 && error->nonce != 0)
		{
			for (i = 0; i < ticket->request_count; i++)
				if (memcmp(&ticket->nonces[i], error->nonce, 4) == 0)
					break;
		}
		if (i == ticket->request_count)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		if ((error->flags & ERROR_HAS_DATA) && error->data_size != 0 && error->data != 0 && error->data_size <= sizeof(ticket->error_data))
		{
			ticket->error_data_size = error->data_size;
			memcpy(ticket->error_data, error->data, error->data_size);
		}
		if (code == KRB_AP_ERR_SKEW)
		{
			int64 time;
			kerberos_time_to_system(&time, &error->time, error->microseconds);
			kerberos_set_clock(time);
			function_3cf97a();
			function_3cfc76(1, 0);
		}
	}
	else
	{
		s_key key;
		key.kind = RC4_HMAC;
		key.size = 16;
		key.data = ticket->request_key;
		if (reply->flags & REPLY_HAS_ITEMS)
		{
			open_section(&arena);
			s_item *item = kerberos_find_item(ITEM_ACCOUNT, reply->items);
			if (item != 0)
			{
				ticket->account = (byte *)heap_allocate(SIZE_ACCOUNT, TAG_ACCOUNT);
				if (ticket->account == 0)
					goto not_built;
				long error = kerberos_decrypt_account(&arena, item, &key, ticket);
				if (error != 0)
				{
					result = error;
					goto failed;
				}
			}
			close_section(&arena);
		}
		open_section(&arena);
		ticket->ticket_size = 0;
		coded = 0;
		if (kerberos_encode(&arena, reply->ticket, TYPE_TICKET, &ticket->ticket_size, &coded) != 0)
		{
not_built:
			result = NOT_BUILT;
failed:
			close_section(&arena);
			goto done;
		}
		if (ticket->ticket_size > sizeof(ticket->ticket))
		{
			close_section(&arena);
			result = NOT_ACCEPTED;
			goto done;
		}
		memcpy(ticket->ticket, coded, ticket->ticket_size);
		close_section(&arena);
		if (kerberos_decrypt_and_decode(&arena, &reply->part, &key, TYPE_AS_REP_PART, (void **)&part) != 0)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		dword i;
		for (i = 0; i < ticket->request_count; i++)
			if (ticket->nonces[i] == part->nonce)
				break;
		if (i == ticket->request_count || part->key_kind != RC4_HMAC || part->key_size != 16)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		memcpy(ticket->key, part->key, 16);
		if (kerberos_name_to_text(&reply->name, sizeof(ticket->client_name), ticket->client_name) != 0 || strlen(reply->realm) > 23)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		lstrcpynA(ticket->client_realm, reply->realm, sizeof(ticket->client_realm));
		kerberos_time_to_system(&ticket->end, &part->end, 0);
		kerberos_time_to_system(&ticket->start, &part->start, 0);
	}
done:
	return result;
}

// Reads the answer to the request for the services: ticket, key, times, and the result and port of each service.
// @retail 0x3c43f3
long c_client::services_ticket_decode_reply(const s_ticket *console_ticket, const byte *data, dword size, s_services_ticket *ticket)
{
	s_arena arena;
	long result = 0;
	s_reply *reply = 0;
	s_reply_part *part = 0;
	byte *coded;
	open_arena(&arena, _alloca(3000), 3000, 0, 0);
	arena.client = this;
	if (kerberos_decode(&arena, data, size, TYPE_TGS_REP, (void **)&reply) != 0)
	{
		s_error *error = 0;
		if (kerberos_decode(&arena, data, size, TYPE_ERROR, (void **)&error) != 0)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		result = error->code | SERVER_ERROR;
		dword i = ticket->request_count;
		if ((error->flags & ERROR_HAS_NONCE) && error->nonce_size == 4 && error->nonce != 0)
		{
			for (i = 0; i < ticket->request_count; i++)
				if (memcmp(&ticket->nonces[i], error->nonce, 4) == 0)
					break;
		}
		if (i == ticket->request_count)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		if (error->code == KRB_AP_ERR_SKEW)
		{
			int64 time;
			kerberos_time_to_system(&time, &error->time, error->microseconds);
			kerberos_set_clock(time);
			function_3cf97a();
			function_3cfc76(1, 0);
		}
	}
	else
	{
		s_key key;
		key.kind = RC4_HMAC;
		key.size = 16;
		key.data = (byte *)console_ticket->key;
		s_item *item = kerberos_find_item(ITEM_GRANTED_SERVICES, reply->items);
		if (item == 0)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		s_granted_services *answer = (s_granted_services *)_alloca(sizeof(s_granted_services));
		long error = kerberos_decrypt_services(&arena, item, &key, ticket, (byte *)answer);
		if (error != 0)
		{
			result = error;
			goto done;
		}
		ticket->status = answer->status;
		if (answer->status >= 0)
		{
			dword i, j;
			ticket->address = answer->address;
			if (ticket->count <= COUNT_OF_SIMPLE_LIST)
			{
				for (i = 0; i < ticket->count; i++)
				{
					for (j = 0; j < ticket->count; j++)
					{
						if (ticket->ids[i] == answer->entries[j].id)
						{
							ticket->results[i] = answer->entries[j].result;
							((word *)ticket->long_results)[i] = (word)answer->entries[j].port;   // here the ports stand behind the 12 results
							break;
						}
					}
				}
			}
			else
			{
				for (i = 0; i < 12; i++)
				{
					if (ticket->short_ids[i] != 0)
					{
						for (j = 0; j < 12; j++)
						{
							if (ticket->short_ids[i] == answer->short_entries[j].id)
							{
								ticket->results[i] = answer->short_entries[j].result;
								ticket->short_ports[i] = answer->short_entries[j].port;
								break;
							}
						}
					}
				}
				for (i = 0; i < 4; i++)
				{
					if (ticket->long_ids[i] != 0)
					{
						for (j = 0; j < 4; j++)
						{
							if (ticket->long_ids[i] == answer->long_entries[j].id)
							{
								ticket->long_results[i] = answer->long_entries[j].result;
								ticket->long_ports[i] = (word)answer->long_entries[j].port;
								break;
							}
						}
					}
				}
			}
			for (i = 0; i < 4; i++)
			{
				ticket->user_flags[i] = answer->user_flags[i];
				ticket->user_results[i] = answer->user_results[i];
			}
			ticket->send_limits = answer->send_limits;
		}
		open_section(&arena);
		coded = 0;
		ticket->ticket_size = 0;
		if (kerberos_encode(&arena, reply->ticket, TYPE_TICKET, &ticket->ticket_size, &coded) != 0)
		{
			result = NOT_BUILT;
			close_section(&arena);
			goto done;
		}
		if (ticket->ticket_size > sizeof(ticket->ticket))
		{
			close_section(&arena);
			result = NOT_ACCEPTED;
			goto done;
		}
		memcpy(ticket->ticket, coded, ticket->ticket_size);
		close_section(&arena);
		if (kerberos_decrypt_and_decode(&arena, &reply->part, &key, TYPE_TGS_REP_PART, (void **)&part) != 0)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		dword k;
		for (k = 0; k < ticket->request_count; k++)
			if (ticket->nonces[k] == part->nonce)
				break;
		if (k == ticket->request_count || part->key_kind != RC4_HMAC || part->key_size != 16)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		memcpy(ticket->key, part->key, 16);
		if (kerberos_name_to_text(&reply->name, sizeof(ticket->client_name), ticket->client_name) != 0 || strlen(reply->realm) > 23)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		lstrcpynA(ticket->client_realm, reply->realm, sizeof(ticket->client_realm));
		kerberos_time_to_system(&ticket->end, &part->end, 0);
		kerberos_time_to_system(&ticket->start, &part->start, 0);
	}
done:
	return result;
}

// room for encrypted data of a size
__forceinline long reserve(s_arena *arena, s_encrypted *out, dword size)
{
	long result = 0;
	out->size = size + sizeof(s_sealed);
	out->data = take(arena, ALIGNED(out->size));
	if (out->data == 0)
		result = KRB_ERR_GENERIC;
	return result;
}

// Makes the encrypted proof that the sender knows the key of a ticket: who, when, and a checksum.
// @retail 0x3c486f
long __stdcall kerberos_make_authenticator(s_arena *arena, const s_key *key, dword kind, dword number, const int64 *time, const char *name, const char *realm, const s_checksum *checksum, byte for_ticket_service, s_encrypted *out)
{
	s_authenticator authenticator;
	out->data = 0;
	memset(&authenticator, 0, sizeof(authenticator));
	authenticator.version = KERBEROS_VERSION;
	authenticator.realm = realm;
	long result = kerberos_name_from_text(arena, name, &authenticator.name);
	if (result == 0)
	{
		kerberos_time_from_system(&authenticator.time, &authenticator.microseconds, time);
		authenticator.flags |= AUTHENTICATOR_HAS_NUMBER;
		authenticator.number = number;
		if (checksum != 0)
		{
			authenticator.checksum = *checksum;
			authenticator.flags |= AUTHENTICATOR_HAS_CHECKSUM;
		}
		dword size = 0;
		byte *data = 0;
		result = kerberos_encode(arena, &authenticator, TYPE_AUTHENTICATOR, &size, &data);
		if (result == 0)
		{
			result = reserve(arena, out, size);
			if (result == 0)
				result = kerberos_encrypt(arena, out, size, data, kind, for_ticket_service == 0 ? USE_SERVICE_REQUEST : USE_TICKET_REQUEST, key);
		}
	}
	return result;
}

// Codes the message that shows a ticket, to the ticket service or to another one.
// @retail 0x3c4956
long __stdcall kerberos_encode_ticket_use(s_arena *arena, const char *name, const char *realm, const s_key *key, dword number, const int64 *time, const s_kerberos_ticket *ticket, dword option_bits, const s_checksum *checksum, long for_ticket_service, dword *size, byte **data)
{
	s_ticket_use message;
	s_kept kept;
	long result;
	long no_data = *data == 0;
	dword options;
	memset(&message, 0, sizeof(message));
	message.version = KERBEROS_VERSION;
	message.type = KRB_AP_REQ;
	options = kerberos_swap_bytes(option_bits);
	message.option_bits = 32;
	message.options = &options;
	message.ticket = *ticket;
	kept.data = 0;
	open_section(arena);
	result = kerberos_make_authenticator(arena, key, key->kind, number, time, name, realm, checksum, (byte)for_ticket_service, &message.authenticator);
	if (result != 0)
		goto failed;
	result = kerberos_encode(arena, &message, TYPE_AP_REQ, size, data);
	if (result != 0)
	{
failed:
		drop_section(arena);
		goto done;
	}
	if (no_data)
	{
		dword bytes = *size;
		byte *copy;
		KEEP(arena, copy, *data, bytes);
		kept.to = data;
		kept.size = bytes;
		kept.data = copy;
	}
	close_section(arena);
	RESTORE(arena, kept.to, kept.data, kept.size);
done:
	return result;
}

extern const int64 g_online_end_of_time;

// Builds the request for the ticket of the services; the ticket for users and console goes with it.
// @retail 0x3c4ad8
long c_client::services_ticket_encode_request(s_ticket *console_ticket, byte *out, dword *size, s_services_ticket *ticket)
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
	kerberos_time_from_system(&message.body.till, 0, &g_online_end_of_time);
	kerberos_time_from_system((s_time *)message.body.renew_till, 0, &g_online_end_of_time);
	function_3cd0c0(&message.body.nonce, 4);
	message.body.encryptions = g_online_known_encryptions;
	if (online_print(name, sizeof(name), "S%u", ticket->count <= COUNT_OF_SIMPLE_LIST ? ticket->ids[0] : ticket->short_ids[0] ? ticket->short_ids[0] : ticket->long_ids[0]) < 0)
		goto failed;
	if (kerberos_make_name(&arena, &message.body.service, NAME_SERVICE, "sg", name) != 0)
		goto failed;
	message.body.flags |= BODY_HAS_SERVICE;
	local.options = kerberos_swap_bytes(OPTION_CANONICALIZE);
	message.body.option_bits = 32;
	message.body.options = &local.options;
	message.body.realm = (const char *)ticket->server_realm;
	key.kind = RC4_HMAC;
	key.size = 16;
	key.data = console_ticket->key;
	open_section(&arena);
	result = kerberos_sum_request_body(&arena, &message.body, &checksum);
	if (FAILED(result))
		goto close;
	if (kerberos_decode(&arena, console_ticket->ticket, console_ticket->ticket_size, TYPE_TICKET, (void **)&local.decoded) != 0)
		goto not_built;
	kerberos_get_new_time(&((int64 *)ticket->request_times)[ticket->request_count]);
	if (kerberos_encode_ticket_use(&arena, console_ticket->client_name, console_ticket->client_realm, &key, message.body.nonce, &((int64 *)ticket->request_times)[ticket->request_count], local.decoded, 0, &checksum, 1, &local.item.item.size, &local.item.item.data) != 0)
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
	result = kerberos_add_wish(&arena, 0, &message.items);
	if (FAILED(result))
		goto done;
	result = kerberos_add_versions(&arena, &key, message.body.nonce, &message.items);
	if (FAILED(result))
		goto done;
	if (FAILED(kerberos_add_wanted_services(&arena, &key, console_ticket, message.body.nonce, ticket, &message.items)))
		goto failed;
	local.size = *size;
	local.data = out;
	message.version = KERBEROS_VERSION;
	message.type = KRB_TGS_REQ;
	if (kerberos_encode(&arena, &message, TYPE_TGS_REQ, &local.size, &local.data) != 0)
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

// Builds the message that shows the ticket to a service, with the time and a checksum of the caller.
// @retail 0x3c4e48
long c_client::service_encode_request(s_services_ticket *ticket, int64 *time, byte *data, dword data_size, byte *out, dword *size)
{
	long result = 0;
	s_kerberos_ticket *decoded = 0;
	s_arena arena;
	s_key key;
	s_checksum checksum;
	byte *place;
	open_arena(&arena, _alloca(2000), 2000, out, *size);
	arena.client = this;
	kerberos_get_new_time(time);
	key.kind = RC4_HMAC;
	key.size = 16;
	key.data = ticket->key;
	if (kerberos_decode(&arena, ticket->ticket, ticket->ticket_size, TYPE_TICKET, (void **)&decoded) != 0)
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
		if (kerberos_encode_ticket_use(&arena, ticket->client_name, ticket->client_realm, &key, 0, time, decoded, OPTION_MUTUAL, &checksum, 0, &left, &place) != 0)
			result = NOT_BUILT;
		else
			*size = left;
	}
done:
	return result;
}
