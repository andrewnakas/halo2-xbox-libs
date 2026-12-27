// Online library: tickets: times, names, checksums, encryption, coding of the messages, and the items of a request that prove who asks.
// @flags /O1 /Oi
#include "xonline_asn1.h"
#include <xboxkrnl/xboxkrnl.h>

extern "C"
{
	int __cdecl toupper(int);
}

// Results; 0 = good
#define MESSAGE_INCOMPLETE 0x80000001

// Kerberos (RFC 1510 and 4757)
#define CHECKSUM_MD5 7

// What a piece of encrypted data is for; goes into its key
#define USE_TIME 1

// Items that go with a request or an answer (PA-DATA)
#define ITEM_TIME 2
#define ITEM_PREVIOUS_TICKET 0x82
#define ITEM_WISH 0x83
#define ITEM_KEY_PROOF 0xcc
#define ITEM_ERROR_DATA 0xcd

// Which optional parts a record has (flags)
#define STAMP_HAS_MICROSECONDS 0x80
#define WISH_HAS_LIST 0x80

struct s_stamp { word flags; s_asn1_time time; long microseconds; }; // s_time_stamp; the code writes its first member as a word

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

struct s_wish                     // a yes or no, with a yes a list of numbers
{
	word flags;
	byte yes;                     // 0x2
	void *list;                   // 0x4: of numbers
};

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
		result = NOT_BUILT;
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

// Adds an item that proves who asks: the time, a checksum of the name, and one of the time, both with the key of the account.
// @retail 0x3c2a94
long __stdcall kerberos_add_key_proof(s_ticket_memory *arena, const char *name, const s_typed_bytes *key, s_typed_bytes_list **list)
{
	long result = 0;
	s_typed_bytes_list *entry = (s_typed_bytes_list *)take(arena, sizeof(s_typed_bytes_list));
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
		result = NOT_BUILT;
	else
	{
		byte *data = take(arena, ALIGNED(size));
		if (data == 0)
			result = NOT_BUILT;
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
		result = NOT_BUILT;
	else
	{
		out->data.length = 16;
		out->type = CHECKSUM_MD5;
		open_section(arena);
		if (kerberos_encode(arena, value, TYPE_REQUEST_BODY, &coded.length, &coded.data) != 0)
			result = NOT_BUILT;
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
	if (kerberos_encode(arena, &wish, TYPE_WISH, &entry->value.data.length, &entry->value.data.data) != 0)
	{
		result = NOT_BUILT;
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
		result = NOT_BUILT;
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
			result = NOT_BUILT;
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
		result = NOT_BUILT;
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
			result = NOT_BUILT;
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
