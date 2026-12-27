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

#define NO_MEMORY 60
#define NOT_BUILT ((long)0xc000009a)
#define NOT_ACCEPTED ((long)0xc000006d)
#define OUT_OF_SPACE ((long)0xafff003c)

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
	dword kind;                   // 23 is the only one
	dword size;                   // 0x4
	byte *data;                   // 0x8
};

struct s_name_part { s_name_part *next; const char *text; };
struct s_name { long kind; s_name_part *parts; };

struct s_item { dword type; dword size; byte *data; };

struct s_proof                    // one element of the list that goes with a request
{
	s_proof *next;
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

struct s_ticket { dword body[11]; };

struct s_console                  // the console's (or a user's) account
{
	qword id;
	dword unknown_08;
	char name[24];                // 0xc
	char domain[20];              // 0x24
	char realm[24];               // 0x38
	byte key[16];                 // 0x50
};

struct s_console_task             // signing in: the first request
{
	qword id;
	qword users[4];               // 0x8
	int64 start;                  // 0x28
	int64 end;                    // 0x30
	dword type_count;             // 0x38
	dword types[8];               // 0x3c
	byte key[16];                 // 0x5c
	byte session_key[16];         // 0x6c
	dword extra_size;             // 0x7c
	byte extra[40];               // 0x80
	s_console_task *saved;        // 0xa8: an earlier one, its ticket is renewed
	byte *answer;                 // 0xac
	char service[64];             // 0xb0
	char name[24];                // 0xf0
	char realm[24];               // 0x108
	byte unknown_120[0x20];
	byte ticket_key[16];          // 0x140
	byte unknown_150[0x14];
	dword ticket_size;            // 0x164
	byte ticket[1024];            // 0x168
};

struct s_address { dword address; word port; word unknown_6; dword id; };

#pragma pack(push, 4)
struct s_service_task             // the second one: tickets for up to 12 services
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
	dword type_count;             // 0x74
	dword types[8];               // 0x78
	byte unknown_098[0xd8 - 0x98];
	long result;                  // 0xd8
	byte unknown_0dc[0x1b8 - 0xdc];
	dword field_1b8;
	dword field_1bc;
	word ports[12];               // 0x1c0
	word more_ports[4];           // 0x1d8
	dword field_1e0[4];
	dword field_1f0[4];
	dword addresses[12];          // 0x200
	dword more_addresses[4];      // 0x230
	byte unknown_240[8];
	char service[64];             // 0x248
	char name[24];                // 0x288
	byte unknown_2a0[24];
	byte ticket_key[16];          // 0x2b8
	byte unknown_2c8[0x14];
	dword ticket_size;            // 0x2dc
	byte ticket[1024];            // 0x2e0
};
#pragma pack(pop)

struct s_short_answer { dword id; dword address; dword port; };

struct s_service_answer           // 0xe0 bytes
{
	long result;
	dword field_4[4];
	dword field_14[4];
	dword field_24;
	byte unknown_28[0x20];
	dword field_48;
	byte unknown_4c[4];
	union
	{
		s_short_answer entries[12];   // 0x50
		struct
		{
			struct { byte id; byte unknown_1; word port; dword address; } small_entries[12];   // 0x50
			s_short_answer large_entries[4];   // 0xb0
		};
	};
};

struct s_request_body             // 0x70 bytes
{
	byte flags;
	dword option_bits;            // 0x4
	dword *options;               // 0x8
	s_name name;                  // 0xc
	const char *realm;            // 0x14
	s_name service;               // 0x18
	byte unknown_20[0x2e - 0x20];
	s_time till;                  // 0x2e
	byte unknown_3c[0x4c - 0x3c];
	dword nonce;                  // 0x4c
	const void *encryptions;      // 0x50
	byte unknown_54[0x70 - 0x54];
};

struct s_request                  // 0x80 bytes
{
	byte flags;
	long version;                 // 0x4
	long type;                    // 0x8
	s_proof *items;               // 0xc
	s_request_body body;          // 0x10
};

struct s_reply
{
	byte flags;
	long version;                 // 0x4
	long type;                    // 0x8
	s_proof *items;               // 0xc
	const char *realm;            // 0x10
	s_name name;                  // 0x14
	byte ticket[44];              // 0x1c
	s_encrypted part;             // 0x48
};

struct s_reply_part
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

struct s_error
{
	byte flags;
	byte unknown_01[0x20 - 1];
	s_time time;                  // 0x20
	long microseconds;            // 0x30
	dword code;                   // 0x34
	byte unknown_38[0x50 - 0x38];
	dword nonce_size;             // 0x50
	dword *nonce;                 // 0x54
	dword extra_size;             // 0x58
	byte *extra;                  // 0x5c
};

struct s_wrapped { long version; long type; s_encrypted data; };

struct s_receipt                  // what a service says about the time it was asked
{
	byte flags;
	s_time time;                  // 0x2
	long microseconds;            // 0x10
	long kind;                    // 0x14
	dword size;                   // 0x18
	byte *data;                   // 0x1c
};

struct s_stamp { word flags; s_time time; long microseconds; };

struct s_console_part { byte unknown_00[8]; qword users[4]; };

struct s_service_request          // 0x6c bytes
{
	word version;
	word size;                    // 0x2
	dword library[2];             // 0x4
	dword title_id;               // 0xc
	dword title_version;          // 0x10
	dword field_14;
	s_data users[4];              // 0x18
	dword count;                  // 0x38
	dword ids[12];                // 0x3c
};

struct s_authenticator            // 0x48 bytes
{
	byte flags;
	long version;                 // 0x4
	const char *realm;            // 0x8
	s_name name;                  // 0xc
	s_checksum checksum;          // 0x14
	long microseconds;            // 0x20
	s_time time;                  // 0x24
	byte unknown_32[0x40 - 0x32];
	dword number;                 // 0x40
	byte unknown_44[4];
};

struct s_ticket_use               // 0x50 bytes
{
	long version;
	long type;                    // 0x4
	dword option_bits;            // 0x8
	dword *options;               // 0xc
	s_ticket ticket;              // 0x10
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
	byte unknown_14[4];
	dword size;                   // 0x18
};

struct c_client
{
	dword unknown_00;
	dword title_id;               // 0x4
	dword title_version;          // 0x8
	dword field_c;                // 0xc
	byte unknown_10[0xa0 - 0x10];
	byte messages[4];             // 0xa0: description of all messages for the coder

	long function_3c36e6(s_service_task *task, const int64 *times, dword count, byte *out, dword out_size, const byte *data, dword size);
	long function_3c3d33(long second, const s_console *console, byte *out, dword *out_size, s_console_task *task);
	long function_3c406d(const byte *data, dword size, s_console_task *task);
	long function_3c43f3(const s_console_task *console, const byte *data, dword size, s_service_task *task);
	void function_3cf97a();
	void *function_3c20e5(dword size, dword tag);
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

int __cdecl function_3c1133(char *out, dword size, const char *format, ...);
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
void __stdcall function_3ca00a(s_coder *encoder);
void __stdcall function_3ca02f(s_coder *decoder);
long __stdcall function_3ca92b(s_arena *arena, void *messages, s_coder **decoder, long, long, long);
long __stdcall function_3cb028(s_arena *arena, void *messages, s_coder **encoder, long, long, long);
long __stdcall function_3cb105(s_coder *decoder, void **value, dword type, dword flags, const void *data, dword size);
long __stdcall function_3cbc32(s_coder *encoder, const void *value, dword type, dword flags, void *data, dword size);
extern int64 data_484840;              // the last time that was handed out
extern dword data_484848;              // and what is added while the clock stands still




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

// looks for an item of a type
s_item *__stdcall function_3c2559(dword type, s_proof *list)
{
	while (list != 0)
	{
		if (list->item.type == type)
			break;
		list = list->next;
	}
	return list != 0 ? &list->item : 0;
}

void __stdcall function_3c257a(int64 *out, const s_time *time, long microseconds)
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

void __stdcall function_3c262e(s_time *out, long *microseconds, const int64 *time)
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

void __stdcall function_3c26dd(s_coder *encoder, s_coder *decoder)
{
	if (encoder != 0)
		function_3ca00a(encoder);
	else if (decoder != 0)
		function_3ca02f(decoder);
}

dword __stdcall function_3c2702(dword value)
{
	union { dword whole; byte bytes[4]; } out;
	out.bytes[0] = ((byte *)&value)[3];
	out.bytes[1] = ((byte *)&value)[2];
	out.bytes[2] = ((byte *)&value)[1];
	out.bytes[3] = ((byte *)&value)[0];
	return out.whole;
}

// the time, never the same one twice
void __stdcall function_3c2722(int64 *out)
{
	function_3303f3(out);
	int64 time = *out;
	if (time == data_484840)
	{
		data_484848 += 10;
		*out += data_484848;
	}
	else
	{
		data_484848 = 0;
		data_484840 = time;
	}
}

void __stdcall function_3c276c(int64 time)
{
	NtSetSystemTime((LARGE_INTEGER *)&time, 0);
}

// a name as text: its kind and its parts, each with a zero behind it
long __stdcall function_3c277c(const s_name *name, dword size, char *out)
{
	long result = 0;
	if (function_3c1133(out, size, "%d", name->kind) < 0)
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
				result = NO_MEMORY;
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

// MD5 checksum with a key, over up to two blocks
byte __stdcall function_3c2813(const void *key, dword key_size, const void *a, dword a_size, const void *b, dword b_size, void *digest)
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
	if (a_size != 0)
		function_3dfc9c(&context, a, a_size);
	if (b_size != 0)
		function_3dfc9c(&context, b, b_size);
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

long __stdcall function_3c2930(const void *key, dword key_size, dword usage, const byte *data, dword size, byte *out, dword *out_size)
{
	byte state[260];
	byte key_3[16];
	byte digest[16];
	byte key_1[16];
	s_sealed head;
	if (size < sizeof(head))
		return NOT_ACCEPTED;
	function_3c2813(key, key_size, &usage, 4, 0, 0, key_1);
	memcpy(&head, data, sizeof(head));
	*out_size = size - sizeof(head);
	memmove(out, data + sizeof(head), size - sizeof(head));
	function_3c2813(key_1, 16, head.checksum, 16, 0, 0, key_3);
	function_36d1ee(state, 16, key_3);
	function_36d1e8(state, 8, head.random);
	function_36d1e8(state, *out_size, out);
	function_3c2813(key_1, 16, head.random, 8, out, *out_size, digest);
	return memcmp(head.checksum, digest, 16) == 0 ? 0 : NOT_ACCEPTED;
}

void __stdcall function_3c2a0f(s_arena *arena, const s_key *key, dword type, void *digest)
{
	s_md5 context;
	byte signature[16];
	dword prefix = 0x402;
	function_3c2813(key->data, key->size, "signaturekey", 13, 0, 0, signature);
	function_3dfc5e(&context);
	function_3dfc9c(&context, &prefix, 4);
	function_3dfc9c(&context, &type, 4);
	function_3dfdca(&context);
	function_3c2813(signature, 16, context.digest, 16, 0, 0, digest);
}

// proof that the console knows its key: a checksum of the time under a key made from its name
long __stdcall function_3c2a94(s_arena *arena, const char *name, const s_key *key, s_proof **list)
{
	long result = 0;
	s_proof *proof = (s_proof *)take(arena, sizeof(s_proof));
	if (proof == 0)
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
			function_3c2722((int64 *)data);
			function_2d6f90(context);
			function_2d6f8a(context, digest, 8);
			function_2d6f8a(context, data, 8);
			function_2d6f84(context, data + 0x1c);
			proof->item.type = 0xcc;
			proof->item.size = 0x30;
			proof->item.data = data;
			proof->next = *list;
			*list = proof;
		}
	}
	return result;
}

long __stdcall function_3c2bba(s_arena *arena, dword size, const void *from, s_proof **list)
{
	long result = 0;
	s_proof *proof = (s_proof *)take(arena, sizeof(s_proof));
	if (proof == 0)
		result = NOT_BUILT;
	else
	{
		byte *data = take(arena, ALIGNED(size));
		if (data == 0)
			result = NOT_BUILT;
		else
		{
			memcpy(data, from, size);
			proof->item.size = size;
			proof->item.type = 0xcd;
			proof->item.data = data;
			proof->next = *list;
			*list = proof;
		}
	}
	return result;
}

__forceinline int write_versions(char *out, dword title_id, dword title_version)
{
	return function_3c1133(out, 0x80, "Xbox Version=%s Title=0x%08X TitleVersion=%d", "1.00.5849.12", title_id, title_version);
}

// the versions of console and title, signed
long __stdcall function_3c2c49(s_arena *arena, const s_key *key, dword type, s_proof **list)
{
	long result = 0;
	s_proof *proof = (s_proof *)take(arena, sizeof(s_proof));
	if (proof == 0)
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
			function_3c2a0f(arena, key, type, digest);
			long length = write_versions((char *)data + 0x14, arena->client->title_id, arena->client->title_version) + 1;
			if (length < 0)
			{
				result = NOT_BUILT;
				close_section(arena);
			}
			else
			{
				function_2d6f96(digest, 16, data + 0x14, length, 0, 0, data);
				proof->item.data = data;
				proof->item.size = length + 0x14;
				close_section(arena);
				proof->item.type = 0xce;
				proof->next = *list;
				*list = proof;
			}
		}
	}
	return result;
}

void __stdcall function_3c2d74(const s_key *key, const s_console_task *saved, void *digest)
{
	s_md5 context;
	byte signature[16];
	dword prefix = 0x400;
	function_3c2813(key->data, key->size, "signaturekey", 13, 0, 0, signature);
	function_3dfc5e(&context);
	function_3dfc9c(&context, &prefix, 4);
	function_3dfc9c(&context, saved->ticket_key, 16);
	function_3dfdca(&context);
	function_3c2813(signature, 16, context.digest, 16, 0, 0, digest);
}

long __stdcall function_3c2dfe(s_arena *arena, s_coder **encoder, s_coder **decoder)
{
	long result = NO_MEMORY;
	void *messages = arena->client->messages;
	long error;
	if (encoder != 0)
		error = function_3cb028(arena, messages, encoder, 0, 0, 0);
	else
		error = function_3ca92b(arena, messages, decoder, 0, 0, 0);
	if (error == 0)
		result = 0;
	return result;
}

struct s_kept { dword unknown_0; byte *data; byte **to; dword size; };

__forceinline void restore(s_arena *arena, s_kept *kept)
{
	if (kept->data != 0)
	{
		byte *memory = take(arena, ALIGNED(kept->size));
		*kept->to = memory;
		memcpy(memory, kept->data, kept->size);
	}
}

// codes a message
long __stdcall function_3c2e3f(s_arena *arena, const void *value, dword type, dword *size, byte **data)
{
	s_coder *encoder = 0;
	long result = function_3c2dfe(arena, &encoder, 0);
	if (result == 0)
	{
		s_kept kept;
		long error;
		open_section(arena);
		kept.data = 0;
		if (*data != 0)
			error = function_3cbc32(encoder, value, type, 8, *data, *size);
		else
			error = function_3cbc32(encoder, value, type, 16, 0, 0);
		if (error < 0)
		{
			result = NO_MEMORY;
			goto failed;
		}
		if (*data != 0)
		{
			if (*data == encoder->buffer)
				*size = encoder->size;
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
			*size = encoder->size;
			*data = encoder->buffer;
			dword bytes = *size;
			const byte *from = *data;
			byte *copy;
			KEEP(arena, copy, from, bytes);
			kept.to = data;
			kept.size = bytes;
			kept.data = copy;
		}
		function_3c26dd(encoder, 0);
		close_section(arena);
		restore(arena, &kept);
	}
done:
	return result;
}

// decodes a message
long __stdcall function_3c2fb9(s_arena *arena, const void *data, dword size, dword type, void **value)
{
	s_coder *decoder = 0;
	long result = function_3c2dfe(arena, 0, &decoder);
	if (result == 0)
	{
		*value = 0;
		long error = function_3cb105(decoder, value, type, 8, data, size);
		if (error < 0)
		{
			if (error != -1009 && error != -1002)
				result = NO_MEMORY;
			else
				result = 0x80000001;
			*value = 0;
		}
		function_3c26dd(0, decoder);
	}
	return result;
}

long __stdcall function_3c3021(s_arena *arena, const s_encrypted *from, const s_key *key, dword usage, dword *size, byte *out)
{
	long result = 0;
	if (function_3c2930(key->data, key->size, usage, from->data, from->size, out, size) < 0)
		result = NOT_ACCEPTED;
	return result;
}

long __stdcall function_3c3057(s_arena *arena, s_name *name, long kind, const char *first, const char *second)
{
	long result = 0;
	name->kind = kind;
	s_name_part *part = (s_name_part *)take(arena, sizeof(s_name_part));
	if (part == 0)
		result = NO_MEMORY;
	else
	{
		part->text = first;
		part->next = 0;
		name->parts = part;
		if (second != 0)
		{
			s_name_part *more = (s_name_part *)take(arena, sizeof(s_name_part));
			if (more == 0)
				result = NO_MEMORY;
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

// a name from its text, see 3c277c
long __stdcall function_3c30c3(s_arena *arena, const char *from, s_name *name)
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
			result = NO_MEMORY;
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

long __stdcall function_3c3154(s_arena *arena, const void *key, dword key_size, dword usage, const void *data, dword size, byte *out, dword *out_size)
{
	byte state[260];
	byte key_3[16];
	byte key_1[16];
	function_3c2813(key, key_size, &usage, 4, 0, 0, key_1);
	memmove(out + sizeof(s_sealed), data, size);
	*out_size = size + sizeof(s_sealed);
	s_sealed *head = (s_sealed *)out;
	memset(head->checksum, 0, 16);
	function_3cd0c0(head->random, 8);
	function_3c2813(key_1, 16, head->random, *out_size - 16, 0, 0, head->checksum);
	function_3c2813(key_1, 16, head->checksum, 16, 0, 0, key_3);
	function_36d1ee(state, 16, key_3);
	function_36d1e8(state, *out_size - 16, head->random);
	return 0;
}

long __stdcall function_3c3205(s_arena *arena, const void *value, s_checksum *out)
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
		out->kind = 7;
		open_section(arena);
		if (function_3c2e3f(arena, value, 42, &coded.size, &coded.data) != 0)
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

long __stdcall function_3c32e0(s_arena *arena, const s_item *item, const s_key *key, s_console_task *task)
{
	s_encrypted *message = 0;
	open_section(arena);
	long result = function_3c2fb9(arena, item->data, item->size, 6, (void **)&message);
	if (result == 0)
	{
		dword i;
		dword size;
		if (message->size != 0x6c)
			goto bad;
		for (i = 0; i < task->type_count; i++)
		{
			byte digest[16];
			s_key answer_key;
			answer_key.kind = 23;
			answer_key.size = 16;
			answer_key.data = digest;
			function_3c2a0f(arena, key, task->types[i], digest);
			if (function_3c3021(arena, message, &answer_key, 0x4b3, &size, task->answer) == 0)
			{
				if (size != 0x54)
					goto bad;
				break;
			}
		}
		if (i == task->type_count)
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

long __stdcall function_3c33c9(s_arena *arena, const s_item *item, const s_key *key, s_service_task *task, byte *out)
{
	s_encrypted *message = 0;
	open_section(arena);
	long result = function_3c2fb9(arena, item->data, item->size, 6, (void **)&message);
	if (result == 0)
	{
		dword i;
		dword size;
		if (message->size != 0xf8)
			goto bad;
		for (i = 0; i < task->type_count; i++)
		{
			byte digest[16];
			s_key answer_key;
			answer_key.kind = 23;
			answer_key.size = 16;
			answer_key.data = digest;
			function_3c2a0f(arena, key, task->types[i], digest);
			if (function_3c3021(arena, message, &answer_key, 0x4b2, &size, out) == 0)
			{
				if (size != 0xe0)
					goto bad;
				break;
			}
		}
		if (i == task->type_count)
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

struct s_wish                     // what the console wants to be told
{
	word flags;
	byte yes;                     // 0x2
	void *list;                   // 0x4
};

struct s_wish_list { void *first; long kind; dword unknown_08; long value; };

long __stdcall function_3c34b5(s_arena *arena, long all, s_proof **list)
{
	long result = 0;
	s_wish wish;
	dword parts[4];
	s_proof *proof = (s_proof *)take(arena, sizeof(s_proof));
	if (proof == 0)
	{
		result = NOT_BUILT;
		goto done;
	}
	memset(&wish, 0, sizeof(wish));
	if (all != 0)
	{
		wish.list = parts;
		wish.yes = 1;
		wish.flags = 0x80;
		parts[0] = (dword)&parts[2];
		parts[1] = 13;
		parts[2] = 0;
		parts[3] = 14;
	}
	else
		wish.yes = 0;
	if (function_3c2e3f(arena, &wish, 28, &proof->item.size, &proof->item.data) != 0)
	{
		result = NOT_BUILT;
		goto done;
	}
	proof->item.type = 0x83;
	if (*list != 0)
	{
		s_proof *last = *list;
		while (last->next != 0)
			last = last->next;
		last->next = proof;
	}
	else
		*list = proof;
	proof->next = 0;
done:
	return result;
}

struct s_ticket_list { s_ticket_list *next; s_ticket ticket; };

long __stdcall function_3c3558(s_arena *arena, const s_console_task *saved, s_proof **list)
{
	long result = 0;
	s_proof *proof = (s_proof *)take(arena, sizeof(s_proof));
	if (proof == 0)
		result = NOT_BUILT;
	else
	{
		open_section(arena);
		s_ticket *ticket = 0;
		if (function_3c2fb9(arena, saved->ticket, saved->ticket_size, 29, (void **)&ticket) != 0)
			goto failed;
		s_ticket_list *tickets = (s_ticket_list *)take(arena, sizeof(s_ticket_list));
		if (tickets == 0)
			goto failed;
		tickets->ticket = *ticket;
		tickets->next = 0;
		if (function_3c2e3f(arena, &tickets, 41, &proof->item.size, &proof->item.data) != 0)
		{
failed:
			result = NOT_BUILT;
			drop_section(arena);
			goto done;
		}
		dword size = proof->item.size;
		byte *copy;
		KEEP(arena, copy, proof->item.data, size);
		close_section(arena);
		RESTORE(arena, &proof->item.data, copy, size);
		proof->item.type = 0x82;
		proof->next = *list;
		*list = proof;
	}
done:
	return result;
}

void __stdcall function_3cfc76(long, long);
extern "C" char *__cdecl strchr(const char *, int);
extern const byte data_466ca0[];       // the kinds of encryption the console knows
extern const int64 data_466ca8;        // the end of time
extern const dword data_56bde0[2];     // version of the library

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

// checks the receipt of a service: it must hold one of the times it was asked at, and ends with data for the console
long c_client::function_3c36e6(s_service_task *task, const int64 *times, dword count, byte *out, dword out_size, const byte *data, dword size)
{
	s_arena arena;
	long result;
	s_wrapped *message = 0;
	s_receipt *receipt = 0;
	open_arena(&arena, _alloca(2000), 2000, 0, 0);
	arena.client = this;
	if (function_3c2fb9(&arena, data, size, 33, (void **)&message) != 0)
	{
		result = NOT_BUILT;
		goto done;
	}
	if (message->version != 5 || message->type != 15)
		return NOT_ACCEPTED;
	{
		s_key key;
		key.kind = 23;
		key.size = 16;
		key.data = task->ticket_key;
		long error = function_3c3021(&arena, &message->data, &key, 12, &message->data.size, message->data.data);
		if (error != 0)
		{
			result = error == NO_MEMORY ? NOT_BUILT : NOT_ACCEPTED;
			goto done;
		}
	}
	if (function_3c2fb9(&arena, message->data.data, message->data.size, 34, (void **)&receipt) != 0)
	{
		result = NOT_BUILT;
		goto done;
	}
	dword i;
	for (i = 0; i < count; i++)
	{
		s_time time;
		long microseconds;
		function_3c262e(&time, &microseconds, times);
		times++;
		if (microseconds == receipt->microseconds && memcmp(&time, &receipt->time, sizeof(time)) == 0)
			break;
	}
	if (i == count || !(receipt->flags & 0x80) || receipt->kind != -131 || receipt->size != out_size)
	{
		result = NOT_ACCEPTED;
		goto done;
	}
	memcpy(out, receipt->data, out_size);
	result = 0;
done:
	return result;
}

// decrypts a part of a message and decodes it
long __stdcall function_3c3852(s_arena *arena, const s_encrypted *from, const s_key *key, dword type, void **value)
{
	*value = 0;
	byte *data = take(arena, ALIGNED(from->size));
	if (data == 0)
		return NO_MEMORY;
	dword size = from->size;
	long result = function_3c3021(arena, from, key, type == 43 ? 3 : 8, &size, data);
	if (result == 0)
	{
		result = function_3c2fb9(arena, data, size, type, value);
		if (result != 0 && type == 45)
			result = function_3c2fb9(arena, data, size, 46, value);
	}
	if (result != 0 && *value != 0)
		*value = 0;
	return result;
}

long __stdcall function_3c38ea(s_arena *arena, s_encrypted *out, dword size, const void *data, dword kind, dword usage, const s_key *key)
{
	long result = 0;
	out->kind = 23;
	if (function_3c3154(arena, key->data, key->size, usage, data, size, out->data, &out->size) < 0)
		result = NO_MEMORY;
	return result;
}

// proof: the time, encrypted with the key
long __stdcall function_3c3929(s_arena *arena, const s_key *key, const int64 *time, s_proof **list)
{
	s_stamp stamp = { 0 };
	s_encrypted sealed;
	memset(&sealed, 0, sizeof(sealed));
	long result = 0;
	byte *data = 0;
	dword bytes = 0;
	s_proof *proof = (s_proof *)take(arena, sizeof(s_proof));
	if (proof == 0)
		result = NOT_BUILT;
	else
	{
		open_section(arena);
		function_3c262e(&stamp.time, &stamp.microseconds, time);
		stamp.flags = 0x80;
		if (function_3c2e3f(arena, &stamp, 9, &bytes, &data) != 0)
			goto failed;
		sealed.size = bytes + sizeof(s_sealed);
		sealed.data = take(arena, ALIGNED(sealed.size));
		if (sealed.data == 0)
		{
			result = OUT_OF_SPACE;
			goto drop;
		}
		if (function_3c38ea(arena, &sealed, bytes, data, key->kind, 1, key) != 0)
			goto failed;
		if (function_3c2e3f(arena, &sealed, 6, &proof->item.size, &proof->item.data) != 0)
		{
failed:
			result = NOT_BUILT;
drop:
			drop_section(arena);
			goto done;
		}
		dword size = proof->item.size;
		byte *copy;
		KEEP(arena, copy, proof->item.data, size);
		close_section(arena);
		RESTORE(arena, &proof->item.data, copy, size);
		proof->item.type = 2;
		proof->next = *list;
		*list = proof;
	}
done:
	return result;
}

// what the console wants to know about the services, encrypted
long __stdcall function_3c3aff(s_arena *arena, const s_key *key, const s_console_task *console, dword type, const s_service_task *task, s_proof **list)
{
	long result = 0;
	s_encrypted sealed;
	memset(&sealed, 0, sizeof(sealed));
	s_service_request *request = (s_service_request *)_alloca(sizeof(s_service_request));
	memset(request, 0, sizeof(s_service_request));
	s_proof *proof = (s_proof *)take(arena, sizeof(s_proof));
	if (proof == 0)
		result = NOT_BUILT;
	else
	{
		byte digest[16];
		s_key request_key;
		open_section(arena);
		c_client *client = arena->client;
		request->version = 1;
		request->size = sizeof(s_service_request);
		request->library[0] = data_56bde0[0];
		request->library[1] = data_56bde0[1];
		request->title_id = client->title_id;
		request->title_version = client->title_version;
		request->field_14 = client->field_c;
		for (dword i = 0; i < 4; i++)
			request->users[i] = ((s_data *)console->users)[i];
		memcpy(request->ids, task->ids, sizeof(request->ids));
		request->count = task->count;
		function_3c2a0f(arena, key, type, digest);
		request_key.data = digest;
		request_key.kind = 23;
		request_key.size = 16;
		sealed.size = sizeof(s_service_request) + sizeof(s_sealed);
		sealed.data = take(arena, sizeof(s_service_request) + sizeof(s_sealed));
		if (sealed.data == 0)
		{
			result = OUT_OF_SPACE;
			goto drop;
		}
		if (function_3c38ea(arena, &sealed, sizeof(s_service_request), request, request_key.kind, 0x4b1, &request_key) != 0)
			goto failed;
		if (function_3c2e3f(arena, &sealed, 6, &proof->item.size, &proof->item.data) != 0)
		{
failed:
			result = NOT_BUILT;
drop:
			drop_section(arena);
			goto done;
		}
		dword size = proof->item.size;
		byte *copy;
		KEEP(arena, copy, proof->item.data, size);
		close_section(arena);
		RESTORE(arena, &proof->item.data, copy, size);
		proof->item.type = 0xc9;
		proof->next = *list;
		*list = proof;
	}
done:
	return result;
}

// builds the first request
long c_client::function_3c3d33(long second, const s_console *console, byte *out, dword *out_size, s_console_task *task)
{
	s_arena arena;
	s_request request;
	s_key console_key;
	s_key session_key;
	int64 time;
	dword options;
	char name[64];
	s_data coded;
	open_arena(&arena, _alloca(2000), 2000, out, *out_size);
	memset(&request, 0, sizeof(request));
	arena.client = this;
	console_key.kind = 23;
	console_key.size = 16;
	console_key.data = (byte *)console->key;
	request.items = 0;
	if (task->saved != 0)
	{
		function_3c2d74(&console_key, task->saved, task->session_key);
		if (function_3c3558(&arena, task->saved, &request.items) < 0)
			return NOT_BUILT;
	}
	else
		memcpy(task->session_key, console_key.data, 16);
	session_key.kind = 23;
	session_key.size = 16;
	session_key.data = task->session_key;
	long result = function_3c34b5(&arena, 1, &request.items);
	if (result < 0)
		return result;
	function_3c2722(&time);
	result = function_3c3929(&arena, &session_key, &time, &request.items);
	if (result < 0)
		return result;
	result = function_3c2c49(&arena, &console_key, request.body.nonce, &request.items);
	if (result < 0)
		return result;
	result = function_3c2a94(&arena, console->name, &console_key, &request.items);
	if (result < 0)
		return result;
	if (task->extra_size != 0)
	{
		result = function_3c2bba(&arena, task->extra_size, task->extra, &request.items);
		if (result < 0)
			return result;
	}
	if (request.items != 0)
		request.flags |= 0x80;
	options = function_3c2702(0x10000);
	request.body.option_bits = 32;
	request.body.options = &options;
	function_3cd0c0(&request.body.nonce, 4);
	function_3c262e(&request.body.till, 0, &data_466ca8);
	if (console->domain[0] != 0)
	{
		if (function_3c1133(name, sizeof(name), "%s@%s", console->name, console->domain) < 0)
			return NOT_BUILT;
	}
	else
		lstrcpynA(name, console->name, sizeof(name));
	char *blank;
	while ((blank = strchr(name, ' ')) != 0)
		*blank = '_';
	if (function_3c3057(&arena, &request.body.name, 10, name, 0) != 0)
		return NOT_BUILT;
	request.body.flags |= 0x80;
	const char *realm = second != 0 ? "XBOX.COM" : console->realm;
	lstrcpynA(task->realm, realm, sizeof(task->realm));
	if (function_3c3057(&arena, &request.body.service, 2, "krbtgt", realm) != 0)
		return NOT_BUILT;
	request.body.flags |= 0x40;
	request.body.realm = console->realm;
	coded.size = *out_size;
	coded.data = out;
	request.version = 5;
	request.type = 10;
	request.body.encryptions = data_466ca0;
	if (function_3c2e3f(&arena, &request, 48, &coded.size, &coded.data) != 0)
		return NOT_BUILT;
	*out_size = coded.size;
	dword count = 0;
	if (task->saved != 0)
	{
		task->id = task->saved->id;
		for (dword i = 0; i < 4; i++)
		{
			if (task->saved->users[i] != 0)
				task->users[count++] = task->saved->users[i];
		}
	}
	if (second == 0)
		task->users[count] = console->id;
	task->types[task->type_count++] = request.body.nonce;
	memcpy(task->key, console->key, 16);
	return 0;
}

// reads the answer to it
long c_client::function_3c406d(const byte *data, dword size, s_console_task *task)
{
	s_arena arena;
	long result = 0;
	s_reply *reply = 0;
	s_reply_part *part = 0;
	byte *ticket;
	s_error *error = 0;
	open_arena(&arena, _alloca(2000), 2000, 0, 0);
	arena.client = this;
	if (function_3c2fb9(&arena, data, size, 43, (void **)&reply) != 0)
	{
		if (function_3c2fb9(&arena, data, size, 5, (void **)&error) != 0)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		dword code = error->code;
		result = code | 0xafff0000;
		dword i = task->type_count;
		if ((error->flags & 8) && error->nonce_size == 4 && error->nonce != 0)
		{
			for (i = 0; i < task->type_count; i++)
				if (memcmp(&task->types[i], error->nonce, 4) == 0)
					break;
		}
		if (i == task->type_count)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		if ((error->flags & 4) && error->extra_size != 0 && error->extra != 0 && error->extra_size <= sizeof(task->extra))
		{
			task->extra_size = error->extra_size;
			memcpy(task->extra, error->extra, error->extra_size);
		}
		if (code == 37)
		{
			int64 time;
			function_3c257a(&time, &error->time, error->microseconds);
			function_3c276c(time);
			function_3cf97a();
			function_3cfc76(1, 0);
		}
	}
	else
	{
		s_key key;
		key.kind = 23;
		key.size = 16;
		key.data = task->session_key;
		if (reply->flags & 0x80)
		{
			open_section(&arena);
			s_item *item = function_3c2559(0xcb, reply->items);
			if (item != 0)
			{
				task->answer = (byte *)function_3c20e5(0x54, 0x2010);
				if (task->answer == 0)
					goto not_built;
				long error = function_3c32e0(&arena, item, &key, task);
				if (error != 0)
				{
					result = error;
					goto failed;
				}
			}
			close_section(&arena);
		}
		open_section(&arena);
		task->ticket_size = 0;
		ticket = 0;
		if (function_3c2e3f(&arena, reply->ticket, 29, &task->ticket_size, &ticket) != 0)
		{
not_built:
			result = NOT_BUILT;
failed:
			close_section(&arena);
			goto done;
		}
		if (task->ticket_size > sizeof(task->ticket))
		{
			close_section(&arena);
			result = NOT_ACCEPTED;
			goto done;
		}
		memcpy(task->ticket, ticket, task->ticket_size);
		close_section(&arena);
		if (function_3c3852(&arena, &reply->part, &key, 45, (void **)&part) != 0)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		dword i;
		for (i = 0; i < task->type_count; i++)
			if (task->types[i] == part->nonce)
				break;
		if (i == task->type_count || part->key_kind != 23 || part->key_size != 16)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		memcpy(task->ticket_key, part->key, 16);
		if (function_3c277c(&reply->name, sizeof(task->service), task->service) != 0 || strlen(reply->realm) > 23)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		lstrcpynA(task->name, reply->realm, sizeof(task->name));
		function_3c257a(&task->end, &part->end, 0);
		function_3c257a(&task->start, &part->start, 0);
	}
done:
	return result;
}

// reads the answer to the request for the services
long c_client::function_3c43f3(const s_console_task *console, const byte *data, dword size, s_service_task *task)
{
	s_arena arena;
	long result = 0;
	s_reply *reply = 0;
	s_reply_part *part = 0;
	byte *ticket;
	open_arena(&arena, _alloca(3000), 3000, 0, 0);
	arena.client = this;
	if (function_3c2fb9(&arena, data, size, 44, (void **)&reply) != 0)
	{
		s_error *error = 0;
		if (function_3c2fb9(&arena, data, size, 5, (void **)&error) != 0)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		result = error->code | 0xafff0000;
		dword i = task->type_count;
		if ((error->flags & 8) && error->nonce_size == 4 && error->nonce != 0)
		{
			for (i = 0; i < task->type_count; i++)
				if (memcmp(&task->types[i], error->nonce, 4) == 0)
					break;
		}
		if (i == task->type_count)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		if (error->code == 37)
		{
			int64 time;
			function_3c257a(&time, &error->time, error->microseconds);
			function_3c276c(time);
			function_3cf97a();
			function_3cfc76(1, 0);
		}
	}
	else
	{
		s_key key;
		key.kind = 23;
		key.size = 16;
		key.data = (byte *)console->ticket_key;
		s_item *item = function_3c2559(0xca, reply->items);
		if (item == 0)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		s_service_answer *answer = (s_service_answer *)_alloca(sizeof(s_service_answer));
		long error = function_3c33c9(&arena, item, &key, task, (byte *)answer);
		if (error != 0)
		{
			result = error;
			goto done;
		}
		task->result = answer->result;
		if (answer->result >= 0)
		{
			dword i, j;
			task->field_1b8 = answer->field_48;
			if (task->count <= 12)
			{
				for (i = 0; i < task->count; i++)
				{
					for (j = 0; j < task->count; j++)
					{
						if (task->ids[i] == answer->entries[j].id)
						{
							task->addresses[i] = answer->entries[j].address;
							((word *)task->more_addresses)[i] = (word)answer->entries[j].port;
							break;
						}
					}
				}
			}
			else
			{
				for (i = 0; i < 12; i++)
				{
					if (task->short_ids[i] != 0)
					{
						for (j = 0; j < 12; j++)
						{
							if (task->short_ids[i] == answer->small_entries[j].id)
							{
								task->addresses[i] = answer->small_entries[j].address;
								task->ports[i] = answer->small_entries[j].port;
								break;
							}
						}
					}
				}
				for (i = 0; i < 4; i++)
				{
					if (task->long_ids[i] != 0)
					{
						for (j = 0; j < 4; j++)
						{
							if (task->long_ids[i] == answer->large_entries[j].id)
							{
								task->more_addresses[i] = answer->large_entries[j].address;
								task->more_ports[i] = (word)answer->large_entries[j].port;
								break;
							}
						}
					}
				}
			}
			for (i = 0; i < 4; i++)
			{
				task->field_1f0[i] = answer->field_14[i];
				task->field_1e0[i] = answer->field_4[i];
			}
			task->field_1bc = answer->field_24;
		}
		open_section(&arena);
		ticket = 0;
		task->ticket_size = 0;
		if (function_3c2e3f(&arena, reply->ticket, 29, &task->ticket_size, &ticket) != 0)
		{
			result = NOT_BUILT;
			close_section(&arena);
			goto done;
		}
		if (task->ticket_size > sizeof(task->ticket))
		{
			close_section(&arena);
			result = NOT_ACCEPTED;
			goto done;
		}
		memcpy(task->ticket, ticket, task->ticket_size);
		close_section(&arena);
		if (function_3c3852(&arena, &reply->part, &key, 46, (void **)&part) != 0)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		dword k;
		for (k = 0; k < task->type_count; k++)
			if (task->types[k] == part->nonce)
				break;
		if (k == task->type_count || part->key_kind != 23 || part->key_size != 16)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		memcpy(task->ticket_key, part->key, 16);
		if (function_3c277c(&reply->name, sizeof(task->service), task->service) != 0 || strlen(reply->realm) > 23)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		lstrcpynA(task->name, reply->realm, sizeof(task->name));
		function_3c257a(&task->end, &part->end, 0);
		function_3c257a(&task->start, &part->start, 0);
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
		result = NO_MEMORY;
	return result;
}

// proof that the sender knows the key of a ticket: who, when, and a checksum of the message
long __stdcall function_3c486f(s_arena *arena, const s_key *key, dword kind, dword number, const int64 *time, const char *name, const char *realm, const s_checksum *checksum, byte for_service, s_encrypted *out)
{
	s_authenticator authenticator;
	out->data = 0;
	memset(&authenticator, 0, sizeof(authenticator));
	authenticator.version = 5;
	authenticator.realm = realm;
	long result = function_3c30c3(arena, name, &authenticator.name);
	if (result == 0)
	{
		function_3c262e(&authenticator.time, &authenticator.microseconds, time);
		authenticator.flags |= 0x20;
		authenticator.number = number;
		if (checksum != 0)
		{
			authenticator.checksum = *checksum;
			authenticator.flags |= 0x80;
		}
		dword size = 0;
		byte *data = 0;
		result = function_3c2e3f(arena, &authenticator, 31, &size, &data);
		if (result == 0)
		{
			result = reserve(arena, out, size);
			if (result == 0)
				result = function_3c38ea(arena, out, size, data, kind, for_service == 0 ? 11 : 7, key);
		}
	}
	return result;
}

long __stdcall function_3c4956(s_arena *arena, const char *name, const char *realm, const s_key *key, dword number, const int64 *time, const s_ticket *ticket, dword option_bits, const s_checksum *checksum, long for_service, dword *size, byte **data)
{
	s_ticket_use message;
	s_kept kept;
	long result;
	long no_data = *data == 0;
	dword options;
	memset(&message, 0, sizeof(message));
	message.version = 5;
	message.type = 14;
	options = function_3c2702(option_bits);
	message.option_bits = 32;
	message.options = &options;
	message.ticket = *ticket;
	kept.data = 0;
	open_section(arena);
	result = function_3c486f(arena, key, key->kind, number, time, name, realm, checksum, (byte)for_service, &message.authenticator);
	if (result != 0)
		goto failed;
	result = function_3c2e3f(arena, &message, 32, size, data);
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
