// Online library: signing in at the ticket services. Conversions of times and names, encrypted data with a checksum, the
// items that prove who asks, coding and decoding of the messages, the two requests (console and services) and their answers.
// The two halves (to 3c36e6 and behind it) are one source: the second needs the bodies of the first.
// @flags /O1 /Oi
#include "xonline_asn1.h"
#include <xboxkrnl/xboxkrnl.h>
// @symbol _memmove 0x320890
// @symbol __alloca_probe 0x320560

extern "C"
{
	int __cdecl toupper(int);
	void *__cdecl _alloca(unsigned int);
}

// Results; 0 = good
#define KRB_ERR_GENERIC 60                 // no memory, or a message that cannot be coded or decoded
#define KRB_AP_ERR_SKEW 37                 // in an answer: our clock is wrong
#define STATUS_INSUFFICIENT_RESOURCES ((long)0xc000009a)       // STATUS_INSUFFICIENT_RESOURCES: also when the coding of a message fails
#define STATUS_LOGON_FAILURE ((long)0xc000006d)    // STATUS_LOGON_FAILURE: the answer is not to be trusted
#define OUT_OF_SPACE ((long)0xafff003c)    // KRB_ERR_GENERIC in the form of an error from a server
#define SERVER_ERROR 0xafff0000            // with the error code of the answer in the lower half
#define MESSAGE_INCOMPLETE 0x80000001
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

struct s_ticket_memory : s_arena  // memory for one message: taken from the front, given back in sections
{
	byte *spare;                  // 0xc: for a copy that has to outlive a section, when it is small
	dword spare_size;             // 0x10
	dword depth;                  // 0x14
	byte *marks[8];               // 0x18
	c_client *client;             // 0x38
};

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

struct s_console_part { byte unknown_00[8]; qword users[4]; };

struct s_stamp { word flags; s_asn1_time time; long microseconds; };   // s_time_stamp; the code writes its first member as a word

struct s_service_request          // 0x6c bytes: the wanted services, and for whom
{
	word version;
	word size;                    // 0x2
	dword library[2];             // 0x4: its version
	dword title_id;               // 0xc
	dword title_version;          // 0x10
	dword title_region;           // 0x14
	s_bytes user_ids[4];           // 0x18: numbers of 64 bits
	dword count;                  // 0x38
	dword ids[12];                // 0x3c
};

struct s_md5                      // 0x70 bytes
{
	qword unknown_00[11];
	dword unknown_58;
	byte digest[16];              // 0x5c
};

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

void __stdcall function_3dfc5e(s_md5 *context);
void __stdcall function_3dfc9c(s_md5 *context, const void *data, dword size);
void __stdcall function_3dfdca(s_md5 *context);
extern int64 g_online_last_time;              // the last time that was handed out
extern dword g_online_time_step;              // and what is added while the clock stands still

__forceinline long is_unset(const s_asn1_time *time)
{
	s_asn1_time zero;
	memset(&zero, 0, sizeof(zero));
	zero.utc = 1;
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
s_typed_bytes *__stdcall kerberos_find_item(dword type, s_typed_bytes_list *list)
{
	while (list != 0)
	{
		if (list->value.type == type)
			break;
		list = list->next;
	}
	return list != 0 ? &list->value : 0;
}

// A time from a message as system time; 0 for an empty one or the start of 1970.
// @retail 0x3c257a
void __stdcall kerberos_time_to_system(int64 *out, const s_asn1_time *time, long microseconds)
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
void __stdcall kerberos_time_from_system(s_asn1_time *out, long *microseconds, const int64 *time)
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
		out->offset = 0;
	}
	out->utc = 1;
}

// Closes an encoder or a decoder.
// @retail 0x3c26dd
void __stdcall kerberos_end_coding(s_encoder *encoder, s_decoder *decoder)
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
long __stdcall kerberos_name_to_text(const s_principal *name, dword size, char *out)
{
	long result = 0;
	if (online_print(out, size, "%d", name->type) < 0)
		result = STATUS_INSUFFICIENT_RESOURCES;
	else
	{
		char *text = out + strlen(out) + 1;
		out += size;
		for (s_string_list *part = name->names; part != 0; part = part->next)
		{
			dword length = strlen(part->value) + 1;
			if (text + length + 1 > out)
			{
				result = KRB_ERR_GENERIC;
				goto done;
			}
			memcpy(text, part->value, length);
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
		return STATUS_LOGON_FAILURE;
	kerberos_hmac_md5(key, key_size, &usage, 4, 0, 0, usage_key);
	memcpy(&head, data, sizeof(head));
	*out_size = size - sizeof(head);
	memmove(out, data + sizeof(head), size - sizeof(head));
	kerberos_hmac_md5(usage_key, 16, head.checksum, 16, 0, 0, data_key);
	function_36d1ee(state, 16, data_key);
	function_36d1e8(state, 8, head.random);
	function_36d1e8(state, *out_size, out);
	kerberos_hmac_md5(usage_key, 16, head.random, 8, out, *out_size, digest);
	return memcmp(head.checksum, digest, 16) == 0 ? 0 : STATUS_LOGON_FAILURE;
}

// Makes the key for the items of a single request, out of a key and the nonce of the request.
// @retail 0x3c2a0f
void __stdcall kerberos_make_nonce_key(s_ticket_memory *arena, const s_typed_bytes *key, dword nonce, void *digest)
{
	s_md5 context;
	byte signature_key[16];
	dword prefix = 0x402;
	kerberos_hmac_md5(key->data.data, key->data.length, "signaturekey", 13, 0, 0, signature_key);
	function_3dfc5e(&context);
	function_3dfc9c(&context, &prefix, 4);
	function_3dfc9c(&context, &nonce, 4);
	function_3dfdca(&context);
	kerberos_hmac_md5(signature_key, 16, context.digest, 16, 0, 0, digest);
}

// Adds an item that proves who asks: the time, a checksum of the name, and one of the time, both with the key of the account.
// @retail 0x3c2a94
long __stdcall kerberos_add_key_proof(s_ticket_memory *arena, const char *name, const s_typed_bytes *key, s_typed_bytes_list **list)
{
	long result = 0;
	s_typed_bytes_list *entry = (s_typed_bytes_list *)take(arena, sizeof(s_typed_bytes_list));
	if (entry == 0)
		result = STATUS_INSUFFICIENT_RESOURCES;
	else
	{
		byte *data = take(arena, 0x30);
		if (data == 0)
			result = STATUS_INSUFFICIENT_RESOURCES;
		else
		{
			byte context[0x74];
			byte digest[20];
			char text[16];
			memset(text, 0, sizeof(text));
			for (dword i = 0; i < 16 && name[i] != 0; i++)
				text[i] = (char)toupper(name[i]);
			function_2d6f96(key->data.data, key->data.length, text, 16, 0, 0, data + 8);
			function_2d6f96(key->data.data, key->data.length, text, 16, text, 16, digest);
			kerberos_get_new_time((int64 *)data);
			function_2d6f90(context);
			function_2d6f8a(context, digest, 8);
			function_2d6f8a(context, data, 8);
			function_2d6f84(context, data + 0x1c);
			entry->value.type = ITEM_KEY_PROOF;
			entry->value.data.length = 0x30;
			entry->value.data.data = data;
			entry->next = *list;
			*list = entry;
		}
	}
	return result;
}

// Adds the data that came with an error of the server as an item.
// @retail 0x3c2bba
long __stdcall kerberos_add_error_data(s_ticket_memory *arena, dword size, const void *from, s_typed_bytes_list **list)
{
	long result = 0;
	s_typed_bytes_list *entry = (s_typed_bytes_list *)take(arena, sizeof(s_typed_bytes_list));
	if (entry == 0)
		result = STATUS_INSUFFICIENT_RESOURCES;
	else
	{
		byte *data = take(arena, ALIGNED(size));
		if (data == 0)
			result = STATUS_INSUFFICIENT_RESOURCES;
		else
		{
			memcpy(data, from, size);
			entry->value.data.length = size;
			entry->value.type = ITEM_ERROR_DATA;
			entry->value.data.data = data;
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
long __stdcall kerberos_add_versions(s_ticket_memory *arena, const s_typed_bytes *key, dword nonce, s_typed_bytes_list **list)
{
	long result = 0;
	s_typed_bytes_list *entry = (s_typed_bytes_list *)take(arena, sizeof(s_typed_bytes_list));
	if (entry == 0)
		result = STATUS_INSUFFICIENT_RESOURCES;
	else
	{
		byte *data = take(arena, 0x94);
		if (data == 0)
			result = STATUS_INSUFFICIENT_RESOURCES;
		else
		{
			byte digest[16];
			open_section(arena);
			kerberos_make_nonce_key(arena, key, nonce, digest);
			long length = write_versions((char *)data + 0x14, arena->client->title_id, arena->client->title_version) + 1;
			if (length < 0)
			{
				result = STATUS_INSUFFICIENT_RESOURCES;
				close_section(arena);
			}
			else
			{
				function_2d6f96(digest, 16, data + 0x14, length, 0, 0, data);
				entry->value.data.data = data;
				entry->value.data.length = length + 0x14;
				close_section(arena);
				entry->value.type = ITEM_VERSIONS;
				entry->next = *list;
				*list = entry;
			}
		}
	}
	return result;
}

// Makes the key of a request that builds on an earlier ticket, out of the key of the account and that of the ticket.
// @retail 0x3c2d74
void __stdcall kerberos_make_request_key(const s_typed_bytes *key, const s_ticket *previous, void *digest)
{
	s_md5 context;
	byte signature_key[16];
	dword prefix = 0x400;
	kerberos_hmac_md5(key->data.data, key->data.length, "signaturekey", 13, 0, 0, signature_key);
	function_3dfc5e(&context);
	function_3dfc9c(&context, &prefix, 4);
	function_3dfc9c(&context, previous->key, 16);
	function_3dfdca(&context);
	kerberos_hmac_md5(signature_key, 16, context.digest, 16, 0, 0, digest);
}

// Makes an encoder or a decoder for the messages.
// @retail 0x3c2dfe
long __stdcall kerberos_begin_coding(s_ticket_memory *arena, s_encoder **encoder, s_decoder **decoder)
{
	long result = KRB_ERR_GENERIC;
	s_asn_module *module = &arena->client->asn_module;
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

__forceinline void restore(s_ticket_memory *arena, s_kept *kept)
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
long __stdcall kerberos_encode(s_ticket_memory *arena, const void *value, dword type, dword *size, byte **data)
{
	s_encoder *encoder = 0;
	long result = kerberos_begin_coding(arena, &encoder, 0);
	if (result == 0)
	{
		s_kept kept;
		long error;
		open_section(arena);
		kept.data = 0;
		if (*data != 0)
			error = asn1_encode(encoder, value, type, CODER_SET_BUFFER, *data, *size);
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
				result = STATUS_INSUFFICIENT_RESOURCES;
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
long __stdcall kerberos_decode(s_ticket_memory *arena, const void *data, dword size, dword type, void **value)
{
	s_decoder *decoder = 0;
	long result = kerberos_begin_coding(arena, 0, &decoder);
	if (result == 0)
	{
		*value = 0;
		long error = asn1_decode(decoder, value, type, CODER_SET_BUFFER, (byte *)data, size);
		if (error < 0)
		{
			if (error != ASN1_ERR_BADARGS && error != ASN1_ERR_EOD)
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
long __stdcall kerberos_decrypt(s_ticket_memory *arena, const s_encrypted *from, const s_typed_bytes *key, dword usage, dword *size, byte *out)
{
	long result = 0;
	if (kerberos_decrypt_bytes(key->data.data, key->data.length, usage, from->data.data, from->data.length, out, size) < 0)
		result = STATUS_LOGON_FAILURE;
	return result;
}

// Makes a name of one or two parts.
// @retail 0x3c3057
long __stdcall kerberos_make_name(s_ticket_memory *arena, s_principal *name, long kind, const char *first, const char *second)
{
	long result = 0;
	name->type = kind;
	s_string_list *part = (s_string_list *)take(arena, sizeof(s_string_list));
	if (part == 0)
		result = KRB_ERR_GENERIC;
	else
	{
		part->value = (char *)first;
		part->next = 0;
		name->names = part;
		if (second != 0)
		{
			s_string_list *more = (s_string_list *)take(arena, sizeof(s_string_list));
			if (more == 0)
				result = KRB_ERR_GENERIC;
			else
			{
				more->next = 0;
				more->value = (char *)second;
				part->next = more;
			}
		}
	}
	return result;
}

// The way back from kerberos_name_to_text.
// @retail 0x3c30c3
long __stdcall kerberos_name_from_text(s_ticket_memory *arena, const char *from, s_principal *name)
{
	long result = 0;
	memset(name, 0, sizeof(*name));
	name->type = function_32173b(from);
	const char *text = from + strlen(from) + 1;
	s_string_list *last = 0;
	while (*text != 0)
	{
		s_string_list *part = (s_string_list *)take(arena, sizeof(s_string_list));
		if (part == 0)
		{
			result = KRB_ERR_GENERIC;
			break;
		}
		part->next = 0;
		part->value = (char *)text;
		if (last != 0)
			last->next = part;
		else
			name->names = part;
		last = part;
		text += strlen(text) + 1;
	}
	return result;
}

// Puts checksum and random bytes in front of the data and encrypts with RC4. The number of the use goes into the key.
// @retail 0x3c3154
long __stdcall kerberos_encrypt_bytes(s_ticket_memory *arena, const void *key, dword key_size, dword usage, const void *data, dword size, byte *out, dword *out_size)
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
long __stdcall kerberos_sum_request_body(s_ticket_memory *arena, const void *value, s_typed_bytes *out)
{
	s_bytes coded = { 0, 0 };
	long result = 0;
	memset(out, 0, sizeof(*out));
	out->data.data = take(arena, 16);
	if (out->data.data == 0)
		result = STATUS_INSUFFICIENT_RESOURCES;
	else
	{
		out->data.length = 16;
		out->type = CHECKSUM_MD5;
		open_section(arena);
		if (kerberos_encode(arena, value, TYPE_REQUEST_BODY, &coded.length, &coded.data) != 0)
			result = STATUS_INSUFFICIENT_RESOURCES;
		else
		{
			s_md5 context;
			function_3dfc5e(&context);
			function_3dfc9c(&context, coded.data, coded.length);
			function_3dfdca(&context);
			memcpy(out->data.data, context.digest, 16);
		}
		close_section(arena);
	}
	return result;
}

// Decrypts the account of the console that came with an answer. The nonces of all requests so far are tried.
// @retail 0x3c32e0
long __stdcall kerberos_decrypt_account(s_ticket_memory *arena, const s_typed_bytes *item, const s_typed_bytes *key, s_ticket *ticket)
{
	s_encrypted *message = 0;
	open_section(arena);
	long result = kerberos_decode(arena, item->data.data, item->data.length, TYPE_ENCRYPTED, (void **)&message);
	if (result == 0)
	{
		dword i;
		dword size;
		if (message->data.length != SIZE_ACCOUNT_SEALED)
			goto bad;
		for (i = 0; i < ticket->request_count; i++)
		{
			byte digest[16];
			s_typed_bytes answer_key;
			answer_key.type = RC4_HMAC;
			answer_key.data.length = 16;
			answer_key.data.data = digest;
			kerberos_make_nonce_key(arena, key, ticket->nonces[i], digest);
			if (kerberos_decrypt(arena, message, &answer_key, USE_ACCOUNT, &size, (byte *)ticket->account) == 0)
			{
				if (size != SIZE_ACCOUNT)
					goto bad;
				break;
			}
		}
		if (i == ticket->request_count)
		{
bad:
			result = STATUS_LOGON_FAILURE;
		}
		else
			result = 0;
	}
	close_section(arena);
	return result;
}

// The same for what the answer says about the services.
// @retail 0x3c33c9
long __stdcall kerberos_decrypt_services(s_ticket_memory *arena, const s_typed_bytes *item, const s_typed_bytes *key, s_services_ticket *ticket, byte *out)
{
	s_encrypted *message = 0;
	open_section(arena);
	long result = kerberos_decode(arena, item->data.data, item->data.length, TYPE_ENCRYPTED, (void **)&message);
	if (result == 0)
	{
		dword i;
		dword size;
		if (message->data.length != SIZE_GRANTED_SERVICES_SEALED)
			goto bad;
		for (i = 0; i < ticket->request_count; i++)
		{
			byte digest[16];
			s_typed_bytes answer_key;
			answer_key.type = RC4_HMAC;
			answer_key.data.length = 16;
			answer_key.data.data = digest;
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
			result = STATUS_LOGON_FAILURE;
		}
		else
			result = 0;
	}
	close_section(arena);
	return result;
}

struct s_number { s_number *next; long value; };
struct s_number_list { s_number *first; long count; };

struct s_wish                     // a yes or no, with a yes a list of numbers
{
	word flags;
	byte yes;                     // 0x2
	void *list;                   // 0x4: of numbers
};

struct s_wish_list { void *first; long kind; dword unknown_08; long value; };

// Puts item 0x83 at the end of the list: yes or no, and with a yes the numbers 13 and 14. What they stand for is open.
// @retail 0x3c34b5
long __stdcall kerberos_add_wish(s_ticket_memory *arena, long yes, s_typed_bytes_list **list)
{
	long result = 0;
	s_wish wish;
	dword numbers[4];
	s_typed_bytes_list *entry = (s_typed_bytes_list *)take(arena, sizeof(s_typed_bytes_list));
	if (entry == 0)
	{
		result = STATUS_INSUFFICIENT_RESOURCES;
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
	if (kerberos_encode(arena, &wish, TYPE_WISH, &entry->value.data.length, &entry->value.data.data) != 0)
	{
		result = STATUS_INSUFFICIENT_RESOURCES;
		goto done;
	}
	entry->value.type = ITEM_WISH;
	if (*list != 0)
	{
		s_typed_bytes_list *last = *list;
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

// Adds the ticket that the users before this one have.
// @retail 0x3c3558
long __stdcall kerberos_add_previous_ticket(s_ticket_memory *arena, const s_ticket *previous, s_typed_bytes_list **list)
{
	long result = 0;
	s_typed_bytes_list *entry = (s_typed_bytes_list *)take(arena, sizeof(s_typed_bytes_list));
	if (entry == 0)
		result = STATUS_INSUFFICIENT_RESOURCES;
	else
	{
		open_section(arena);
		s_kerberos_ticket *decoded = 0;
		if (kerberos_decode(arena, previous->ticket, previous->ticket_size, TYPE_TICKET, (void **)&decoded) != 0)
			goto failed;
		s_kerberos_ticket_list *tickets = (s_kerberos_ticket_list *)take(arena, sizeof(s_kerberos_ticket_list));
		if (tickets == 0)
			goto failed;
		tickets->value = *decoded;
		tickets->next = 0;
		if (kerberos_encode(arena, &tickets, TYPE_TICKET_LIST, &entry->value.data.length, &entry->value.data.data) != 0)
		{
failed:
			result = STATUS_INSUFFICIENT_RESOURCES;
			drop_section(arena);
			goto done;
		}
		dword size = entry->value.data.length;
		byte *copy;
		KEEP(arena, copy, entry->value.data.data, size);
		close_section(arena);
		RESTORE(arena, &entry->value.data.data, copy, size);
		entry->value.type = ITEM_PREVIOUS_TICKET;
		entry->next = *list;
		*list = entry;
	}
done:
	return result;
}

void __stdcall function_3cfc76(long, long);
extern const byte g_online_known_encryptions[];       // the kinds of encryption the console knows
extern const int64 g_online_end_of_time;        // the end of time
extern const dword g_online_library_version[2];     // version of the library

// takes over a block; results go to the caller's buffer if there is one
__forceinline void open_arena(s_ticket_memory *arena, void *memory, dword size, byte *spare, dword spare_size)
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
	s_ticket_memory arena;
	long result;
	s_application_reply *message = 0;
	s_application_reply_part *receipt = 0;
	open_arena(&arena, _alloca(2000), 2000, 0, 0);
	arena.client = this;
	if (kerberos_decode(&arena, data, size, TYPE_AP_REP, (void **)&message) != 0)
	{
		result = STATUS_INSUFFICIENT_RESOURCES;
		goto done;
	}
	if (message->version != KERBEROS_VERSION || message->type != KRB_AP_REP)
		return STATUS_LOGON_FAILURE;
	{
		s_typed_bytes key;
		key.type = RC4_HMAC;
		key.data.length = 16;
		key.data.data = ticket->key;
		long error = kerberos_decrypt(&arena, &message->data, &key, USE_SERVICE_REPLY, &message->data.data.length, message->data.data.data);
		if (error != 0)
		{
			result = error == KRB_ERR_GENERIC ? STATUS_INSUFFICIENT_RESOURCES : STATUS_LOGON_FAILURE;
			goto done;
		}
	}
	if (kerberos_decode(&arena, message->data.data.data, message->data.data.length, TYPE_AP_REP_PART, (void **)&receipt) != 0)
	{
		result = STATUS_INSUFFICIENT_RESOURCES;
		goto done;
	}
	dword i;
	for (i = 0; i < count; i++)
	{
		s_asn1_time time;
		long microseconds;
		kerberos_time_from_system(&time, &microseconds, times);
		times++;
		if (microseconds == receipt->client_microseconds && memcmp(&time, &receipt->client_time, sizeof(time)) == 0)
			break;
	}
	if (i == count || !(receipt->present[0] & RECEIPT_HAS_KEY) || receipt->key.type != DATA_FOR_SERVICE || receipt->key.data.length != out_size)
	{
		result = STATUS_LOGON_FAILURE;
		goto done;
	}
	memcpy(out, receipt->key.data.data, out_size);
	result = 0;
done:
	return result;
}

// Decrypts the encrypted part of an answer and decodes it.
// @retail 0x3c3852
long __stdcall kerberos_decrypt_and_decode(s_ticket_memory *arena, const s_encrypted *from, const s_typed_bytes *key, dword type, void **value)
{
	*value = 0;
	byte *data = take(arena, ALIGNED(from->data.length));
	if (data == 0)
		return KRB_ERR_GENERIC;
	dword size = from->data.length;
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
long __stdcall kerberos_encrypt(s_ticket_memory *arena, s_encrypted *out, dword size, const void *data, dword kind, dword usage, const s_typed_bytes *key)
{
	long result = 0;
	out->type = RC4_HMAC;
	if (kerberos_encrypt_bytes(arena, key->data.data, key->data.length, usage, data, size, out->data.data, &out->data.length) < 0)
		result = KRB_ERR_GENERIC;
	return result;
}

// Adds the time, encrypted with the key.
// @retail 0x3c3929
long __stdcall kerberos_add_time(s_ticket_memory *arena, const s_typed_bytes *key, const int64 *time, s_typed_bytes_list **list)
{
	s_stamp stamp = { 0 };
	s_encrypted sealed;
	memset(&sealed, 0, sizeof(sealed));
	long result = 0;
	byte *data = 0;
	dword bytes = 0;
	s_typed_bytes_list *entry = (s_typed_bytes_list *)take(arena, sizeof(s_typed_bytes_list));
	if (entry == 0)
		result = STATUS_INSUFFICIENT_RESOURCES;
	else
	{
		open_section(arena);
		kerberos_time_from_system(&stamp.time, &stamp.microseconds, time);
		stamp.flags = STAMP_HAS_MICROSECONDS;
		if (kerberos_encode(arena, &stamp, TYPE_TIME_STAMP, &bytes, &data) != 0)
			goto failed;
		sealed.data.length = bytes + sizeof(s_sealed);
		sealed.data.data = take(arena, ALIGNED(sealed.data.length));
		if (sealed.data.data == 0)
		{
			result = OUT_OF_SPACE;
			goto drop;
		}
		if (kerberos_encrypt(arena, &sealed, bytes, data, key->type, USE_TIME, key) != 0)
			goto failed;
		if (kerberos_encode(arena, &sealed, TYPE_ENCRYPTED, &entry->value.data.length, &entry->value.data.data) != 0)
		{
failed:
			result = STATUS_INSUFFICIENT_RESOURCES;
drop:
			drop_section(arena);
			goto done;
		}
		dword size = entry->value.data.length;
		byte *copy;
		KEEP(arena, copy, entry->value.data.data, size);
		close_section(arena);
		RESTORE(arena, &entry->value.data.data, copy, size);
		entry->value.type = ITEM_TIME;
		entry->next = *list;
		*list = entry;
	}
done:
	return result;
}

// Adds the numbers of the wanted services with title and users, encrypted with a key for this request.
// @retail 0x3c3aff
long __stdcall kerberos_add_wanted_services(s_ticket_memory *arena, const s_typed_bytes *key, const s_ticket *console_ticket, dword nonce, const s_services_ticket *ticket, s_typed_bytes_list **list)
{
	long result = 0;
	s_encrypted sealed;
	memset(&sealed, 0, sizeof(sealed));
	s_service_request *request = (s_service_request *)_alloca(sizeof(s_service_request));
	memset(request, 0, sizeof(s_service_request));
	s_typed_bytes_list *entry = (s_typed_bytes_list *)take(arena, sizeof(s_typed_bytes_list));
	if (entry == 0)
		result = STATUS_INSUFFICIENT_RESOURCES;
	else
	{
		byte digest[16];
		s_typed_bytes request_key;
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
			request->user_ids[i] = ((s_bytes *)console_ticket->user_ids)[i];
		memcpy(request->ids, ticket->ids, sizeof(request->ids));
		request->count = ticket->count;
		kerberos_make_nonce_key(arena, key, nonce, digest);
		request_key.data.data = digest;
		request_key.type = RC4_HMAC;
		request_key.data.length = 16;
		sealed.data.length = sizeof(s_service_request) + sizeof(s_sealed);
		sealed.data.data = take(arena, sizeof(s_service_request) + sizeof(s_sealed));
		if (sealed.data.data == 0)
		{
			result = OUT_OF_SPACE;
			goto drop;
		}
		if (kerberos_encrypt(arena, &sealed, sizeof(s_service_request), request, request_key.type, USE_WANTED_SERVICES, &request_key) != 0)
			goto failed;
		if (kerberos_encode(arena, &sealed, TYPE_ENCRYPTED, &entry->value.data.length, &entry->value.data.data) != 0)
		{
failed:
			result = STATUS_INSUFFICIENT_RESOURCES;
drop:
			drop_section(arena);
			goto done;
		}
		dword size = entry->value.data.length;
		byte *copy;
		KEEP(arena, copy, entry->value.data.data, size);
		close_section(arena);
		RESTORE(arena, &entry->value.data.data, copy, size);
		entry->value.type = ITEM_WANTED_SERVICES;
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
	s_ticket_memory arena;
	s_kerberos_request request;
	s_typed_bytes account_key;
	s_typed_bytes request_key;
	int64 time;
	dword options;
	char name[64];
	s_bytes coded;
	open_arena(&arena, _alloca(2000), 2000, out, *out_size);
	memset(&request, 0, sizeof(request));
	arena.client = this;
	account_key.type = RC4_HMAC;
	account_key.data.length = 16;
	account_key.data.data = (byte *)account->key;
	request.preauthentication = 0;
	if (ticket->previous != 0)
	{
		kerberos_make_request_key(&account_key, ticket->previous, ticket->request_key);
		if (kerberos_add_previous_ticket(&arena, ticket->previous, &request.preauthentication) < 0)
			return STATUS_INSUFFICIENT_RESOURCES;
	}
	else
		memcpy(ticket->request_key, account_key.data.data, 16);
	request_key.type = RC4_HMAC;
	request_key.data.length = 16;
	request_key.data.data = ticket->request_key;
	long result = kerberos_add_wish(&arena, 1, &request.preauthentication);
	if (result < 0)
		return result;
	kerberos_get_new_time(&time);
	result = kerberos_add_time(&arena, &request_key, &time, &request.preauthentication);
	if (result < 0)
		return result;
	result = kerberos_add_versions(&arena, &account_key, request.body.nonce, &request.preauthentication);
	if (result < 0)
		return result;
	result = kerberos_add_key_proof(&arena, account->name, &account_key, &request.preauthentication);
	if (result < 0)
		return result;
	if (ticket->error_data_size != 0)
	{
		result = kerberos_add_error_data(&arena, ticket->error_data_size, ticket->error_data, &request.preauthentication);
		if (result < 0)
			return result;
	}
	if (request.preauthentication != 0)
		request.present[0] |= REQUEST_HAS_ITEMS;
	options = kerberos_swap_bytes(OPTION_CANONICALIZE);
	request.body.options.length = 32;
	request.body.options.data = (byte *)&options;
	function_3cd0c0(&request.body.nonce, 4);
	kerberos_time_from_system(&request.body.end, 0, &g_online_end_of_time);
	if (account->domain[0] != 0)
	{
		if (online_print(name, sizeof(name), "%s@%s", account->name, account->domain) < 0)
			return STATUS_INSUFFICIENT_RESOURCES;
	}
	else
		lstrcpynA(name, account->name, sizeof(name));
	char *blank;
	while ((blank = strchr(name, ' ')) != 0)
		*blank = '_';
	if (kerberos_make_name(&arena, &request.body.client, NAME_ENTERPRISE, name, 0) != 0)
		return STATUS_INSUFFICIENT_RESOURCES;
	request.body.present[0] |= BODY_HAS_NAME;
	const char *realm = for_console != 0 ? "XBOX.COM" : account->realm;
	lstrcpynA(ticket->server_realm, realm, sizeof(ticket->server_realm));
	if (kerberos_make_name(&arena, &request.body.server, NAME_SERVICE, "krbtgt", realm) != 0)
		return STATUS_INSUFFICIENT_RESOURCES;
	request.body.present[0] |= BODY_HAS_SERVICE;
	request.body.realm = (char *)account->realm;
	coded.length = *out_size;
	coded.data = out;
	request.version = KERBEROS_VERSION;
	request.type = KRB_AS_REQ;
	request.body.encryptions = (s_int_list *)g_online_known_encryptions;
	if (kerberos_encode(&arena, &request, TYPE_AS_REQ, &coded.length, &coded.data) != 0)
		return STATUS_INSUFFICIENT_RESOURCES;
	*out_size = coded.length;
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
	s_ticket_memory arena;
	long result = 0;
	s_kerberos_reply *reply = 0;
	s_kerberos_reply_part *part = 0;
	byte *coded;
	s_kerberos_error *error = 0;
	open_arena(&arena, _alloca(2000), 2000, 0, 0);
	arena.client = this;
	if (kerberos_decode(&arena, data, size, TYPE_AS_REP, (void **)&reply) != 0)
	{
		if (kerberos_decode(&arena, data, size, TYPE_ERROR, (void **)&error) != 0)
		{
			result = STATUS_LOGON_FAILURE;
			goto done;
		}
		dword code = error->error;
		result = code | SERVER_ERROR;
		dword i = ticket->request_count;
		if ((error->present[0] & ERROR_HAS_NONCE) && error->text.length == 4 && error->text.data != 0)
		{
			for (i = 0; i < ticket->request_count; i++)
				if (memcmp(&ticket->nonces[i], error->text.data, 4) == 0)
					break;
		}
		if (i == ticket->request_count)
		{
			result = STATUS_LOGON_FAILURE;
			goto done;
		}
		if ((error->present[0] & ERROR_HAS_DATA) && error->data.length != 0 && error->data.data != 0 && error->data.length <= sizeof(ticket->error_data))
		{
			ticket->error_data_size = error->data.length;
			memcpy(ticket->error_data, error->data.data, error->data.length);
		}
		if (code == KRB_AP_ERR_SKEW)
		{
			int64 time;
			kerberos_time_to_system(&time, &error->server_time, error->server_microseconds);
			kerberos_set_clock(time);
			function_3cf97a();
			function_3cfc76(1, 0);
		}
	}
	else
	{
		s_typed_bytes key;
		key.type = RC4_HMAC;
		key.data.length = 16;
		key.data.data = ticket->request_key;
		if (reply->present[0] & REPLY_HAS_ITEMS)
		{
			open_section(&arena);
			s_typed_bytes *item = kerberos_find_item(ITEM_ACCOUNT, reply->preauthentication);
			if (item != 0)
			{
				ticket->account = (s_machine_account *)heap_allocate(SIZE_ACCOUNT, TAG_ACCOUNT);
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
		if (kerberos_encode(&arena, &reply->ticket, TYPE_TICKET, &ticket->ticket_size, &coded) != 0)
		{
not_built:
			result = STATUS_INSUFFICIENT_RESOURCES;
failed:
			close_section(&arena);
			goto done;
		}
		if (ticket->ticket_size > sizeof(ticket->ticket))
		{
			close_section(&arena);
			result = STATUS_LOGON_FAILURE;
			goto done;
		}
		memcpy(ticket->ticket, coded, ticket->ticket_size);
		close_section(&arena);
		if (kerberos_decrypt_and_decode(&arena, &reply->data, &key, TYPE_AS_REP_PART, (void **)&part) != 0)
		{
			result = STATUS_LOGON_FAILURE;
			goto done;
		}
		dword i;
		for (i = 0; i < ticket->request_count; i++)
			if (ticket->nonces[i] == part->nonce)
				break;
		if (i == ticket->request_count || part->key.type != RC4_HMAC || part->key.data.length != 16)
		{
			result = STATUS_LOGON_FAILURE;
			goto done;
		}
		memcpy(ticket->key, part->key.data.data, 16);
		if (kerberos_name_to_text(&reply->client, sizeof(ticket->client_name), ticket->client_name) != 0 || strlen(reply->realm) > 23)
		{
			result = STATUS_LOGON_FAILURE;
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
	s_ticket_memory arena;
	long result = 0;
	s_kerberos_reply *reply = 0;
	s_kerberos_reply_part *part = 0;
	byte *coded;
	open_arena(&arena, _alloca(3000), 3000, 0, 0);
	arena.client = this;
	if (kerberos_decode(&arena, data, size, TYPE_TGS_REP, (void **)&reply) != 0)
	{
		s_kerberos_error *error = 0;
		if (kerberos_decode(&arena, data, size, TYPE_ERROR, (void **)&error) != 0)
		{
			result = STATUS_LOGON_FAILURE;
			goto done;
		}
		result = error->error | SERVER_ERROR;
		dword i = ticket->request_count;
		if ((error->present[0] & ERROR_HAS_NONCE) && error->text.length == 4 && error->text.data != 0)
		{
			for (i = 0; i < ticket->request_count; i++)
				if (memcmp(&ticket->nonces[i], error->text.data, 4) == 0)
					break;
		}
		if (i == ticket->request_count)
		{
			result = STATUS_LOGON_FAILURE;
			goto done;
		}
		if (error->error == KRB_AP_ERR_SKEW)
		{
			int64 time;
			kerberos_time_to_system(&time, &error->server_time, error->server_microseconds);
			kerberos_set_clock(time);
			function_3cf97a();
			function_3cfc76(1, 0);
		}
	}
	else
	{
		s_typed_bytes key;
		key.type = RC4_HMAC;
		key.data.length = 16;
		key.data.data = (byte *)console_ticket->key;
		s_typed_bytes *item = kerberos_find_item(ITEM_GRANTED_SERVICES, reply->preauthentication);
		if (item == 0)
		{
			result = STATUS_LOGON_FAILURE;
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
		if (kerberos_encode(&arena, &reply->ticket, TYPE_TICKET, &ticket->ticket_size, &coded) != 0)
		{
			result = STATUS_INSUFFICIENT_RESOURCES;
			close_section(&arena);
			goto done;
		}
		if (ticket->ticket_size > sizeof(ticket->ticket))
		{
			close_section(&arena);
			result = STATUS_LOGON_FAILURE;
			goto done;
		}
		memcpy(ticket->ticket, coded, ticket->ticket_size);
		close_section(&arena);
		if (kerberos_decrypt_and_decode(&arena, &reply->data, &key, TYPE_TGS_REP_PART, (void **)&part) != 0)
		{
			result = STATUS_LOGON_FAILURE;
			goto done;
		}
		dword k;
		for (k = 0; k < ticket->request_count; k++)
			if (ticket->nonces[k] == part->nonce)
				break;
		if (k == ticket->request_count || part->key.type != RC4_HMAC || part->key.data.length != 16)
		{
			result = STATUS_LOGON_FAILURE;
			goto done;
		}
		memcpy(ticket->key, part->key.data.data, 16);
		if (kerberos_name_to_text(&reply->client, sizeof(ticket->client_name), ticket->client_name) != 0 || strlen(reply->realm) > 23)
		{
			result = STATUS_LOGON_FAILURE;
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
__forceinline long reserve(s_ticket_memory *arena, s_encrypted *out, dword size)
{
	long result = 0;
	out->data.length = size + sizeof(s_sealed);
	out->data.data = take(arena, ALIGNED(out->data.length));
	if (out->data.data == 0)
		result = KRB_ERR_GENERIC;
	return result;
}

// Makes the encrypted proof that the sender knows the key of a ticket: who, when, and a checksum.
// @retail 0x3c486f
long __stdcall kerberos_make_authenticator(s_ticket_memory *arena, const s_typed_bytes *key, dword kind, dword number, const int64 *time, const char *name, const char *realm, const s_typed_bytes *checksum, byte for_ticket_service, s_encrypted *out)
{
	s_authenticator authenticator;
	out->data.data = 0;
	memset(&authenticator, 0, sizeof(authenticator));
	authenticator.version = KERBEROS_VERSION;
	authenticator.realm = (char *)realm;
	long result = kerberos_name_from_text(arena, name, &authenticator.client);
	if (result == 0)
	{
		kerberos_time_from_system(&authenticator.client_time, &authenticator.client_microseconds, time);
		authenticator.present[0] |= AUTHENTICATOR_HAS_NUMBER;
		authenticator.sequence = number;
		if (checksum != 0)
		{
			authenticator.checksum = *checksum;
			authenticator.present[0] |= AUTHENTICATOR_HAS_CHECKSUM;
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
long __stdcall kerberos_encode_ticket_use(s_ticket_memory *arena, const char *name, const char *realm, const s_typed_bytes *key, dword number, const int64 *time, const s_kerberos_ticket *ticket, dword option_bits, const s_typed_bytes *checksum, long for_ticket_service, dword *size, byte **data)
{
	s_application_request message;
	s_kept kept;
	long result;
	long no_data = *data == 0;
	dword options;
	memset(&message, 0, sizeof(message));
	message.version = KERBEROS_VERSION;
	message.type = KRB_AP_REQ;
	options = kerberos_swap_bytes(option_bits);
	message.options.length = 32;
	message.options.data = (byte *)&options;
	message.ticket = *ticket;
	kept.data = 0;
	open_section(arena);
	result = kerberos_make_authenticator(arena, key, key->type, number, time, name, realm, checksum, (byte)for_ticket_service, &message.authenticator);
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
	s_ticket_memory arena;
	s_typed_bytes checksum;
	s_kerberos_request message;
	s_typed_bytes key;
	struct { dword options; s_typed_bytes_list item; dword size; byte *data; s_kerberos_ticket *decoded; } local;
	local.decoded = 0;
	open_arena(&arena, _alloca(3000), 3000, out, *size);
	memset(&local.item, 0, sizeof(local.item));
	memset(&checksum, 0, sizeof(checksum));
	arena.client = this;
	memset(&message, 0, sizeof(message));
	memcpy(ticket->server_realm, console_ticket->server_realm, sizeof(ticket->server_realm));
	kerberos_time_from_system(&message.body.end, 0, &g_online_end_of_time);
	kerberos_time_from_system(&message.body.renewal, 0, &g_online_end_of_time);
	function_3cd0c0(&message.body.nonce, 4);
	message.body.encryptions = (s_int_list *)g_online_known_encryptions;
	if (online_print(name, sizeof(name), "S%u", ticket->count <= COUNT_OF_SIMPLE_LIST ? ticket->ids[0] : ticket->short_ids[0] ? ticket->short_ids[0] : ticket->long_ids[0]) < 0)
		goto failed;
	if (kerberos_make_name(&arena, &message.body.server, NAME_SERVICE, "sg", name) != 0)
		goto failed;
	message.body.present[0] |= BODY_HAS_SERVICE;
	local.options = kerberos_swap_bytes(OPTION_CANONICALIZE);
	message.body.options.length = 32;
	message.body.options.data = (byte *)&local.options;
	message.body.realm = (char *)ticket->server_realm;
	key.type = RC4_HMAC;
	key.data.length = 16;
	key.data.data = console_ticket->key;
	open_section(&arena);
	result = kerberos_sum_request_body(&arena, &message.body, &checksum);
	if (FAILED(result))
		goto close;
	if (kerberos_decode(&arena, console_ticket->ticket, console_ticket->ticket_size, TYPE_TICKET, (void **)&local.decoded) != 0)
		goto not_built;
	kerberos_get_new_time(&((int64 *)ticket->request_times)[ticket->request_count]);
	if (kerberos_encode_ticket_use(&arena, console_ticket->client_name, console_ticket->client_realm, &key, message.body.nonce, &((int64 *)ticket->request_times)[ticket->request_count], local.decoded, 0, &checksum, 1, &local.item.value.data.length, &local.item.value.data.data) != 0)
	{
not_built:
		result = STATUS_INSUFFICIENT_RESOURCES;
close:
		close_section(&arena);
		goto done;
	}
	byte *copy;
	dword item_size;
	{
		dword block = arena.spare_size >= local.item.value.data.length ? 0 : (dword)_alloca(local.item.value.data.length);
		copy = (byte *)block;
	}
	item_size = local.item.value.data.length;
	if (copy == 0)
		copy = arena.spare;
	memcpy(copy, local.item.value.data.data, item_size);
	close_section(&arena);
	RESTORE(&arena, &local.item.value.data.data, copy, item_size);
	local.item.next = 0;
	local.item.value.type = ITEM_TICKET_REQUEST;
	message.present[0] |= REQUEST_HAS_ITEMS;
	message.preauthentication = &local.item;
	result = kerberos_add_wish(&arena, 0, &message.preauthentication);
	if (FAILED(result))
		goto done;
	result = kerberos_add_versions(&arena, &key, message.body.nonce, &message.preauthentication);
	if (FAILED(result))
		goto done;
	if (FAILED(kerberos_add_wanted_services(&arena, &key, console_ticket, message.body.nonce, ticket, &message.preauthentication)))
		goto failed;
	local.size = *size;
	local.data = out;
	message.version = KERBEROS_VERSION;
	message.type = KRB_TGS_REQ;
	if (kerberos_encode(&arena, &message, TYPE_TGS_REQ, &local.size, &local.data) != 0)
	{
failed:
		result = STATUS_INSUFFICIENT_RESOURCES;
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
	s_ticket_memory arena;
	s_typed_bytes key;
	s_typed_bytes checksum;
	byte *place;
	open_arena(&arena, _alloca(2000), 2000, out, *size);
	arena.client = this;
	kerberos_get_new_time(time);
	key.type = RC4_HMAC;
	key.data.length = 16;
	key.data.data = ticket->key;
	if (kerberos_decode(&arena, ticket->ticket, ticket->ticket_size, TYPE_TICKET, (void **)&decoded) != 0)
	{
		result = STATUS_INSUFFICIENT_RESOURCES;
		goto done;
	}
	memset(&checksum, 0, sizeof(checksum));
	checksum.type = DATA_FOR_SERVICE;
	checksum.data.data = data;
	checksum.data.length = data_size;
	place = out;
	{
		dword left = *size;
		if (kerberos_encode_ticket_use(&arena, ticket->client_name, ticket->client_realm, &key, 0, time, decoded, OPTION_MUTUAL, &checksum, 0, &left, &place) != 0)
			result = STATUS_INSUFFICIENT_RESOURCES;
		else
			*size = left;
	}
done:
	return result;
}
