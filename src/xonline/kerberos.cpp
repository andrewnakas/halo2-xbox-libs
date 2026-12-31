// Online library: tickets, the helpers of kerberos_requests.cpp, which is the place to begin: times, names, checksums, encryption, coding
// of the messages, and the items of a request that prove who asks. Unless a sentence says otherwise a function that returns a status returns
// 0 if all went well, and k_not_built, k_out_of_space or KRB_ERR_GENERIC if there is no memory in the arena or a message cannot be coded. The
// last one is above 0, so any status but 0 is an error.
// The functions that add an item put it in front of the list, only kerberos_add_wish at its end; they leave the list alone if they fail.
// @flags /O1 /Oi
#include "xonline_asn1.h"
#include <xboxkrnl/xboxkrnl.h>
#include "layout_checks.h"

extern "C"
{
	int __cdecl toupper(int);
}

#define k_message_incomplete 0x80000001      // result of kerberos_decode
#define k_md5_block 64                       // bytes; a longer key is cut
#define k_inner_pad 0x36363636               // HMAC (RFC 2104) mixes the key with these two for its two digests
#define k_outer_pad 0x5c5c5c5c
#define k_last_year 2037                     // for times in messages
#define k_microsecond 10                     // in the units of the kernel's times, 100 ns
#define k_microseconds_in_second 1000000
#define k_proof_prefix_size 8                // bytes of a digest that are hashed in front of the time for s_key_proof.time_digest

struct s_key_proof { int64 time; byte name_digest[k_digest_size]; byte time_digest[k_digest_size]; };   // data of the item k_item_key_proof
CHECK_SIZE(s_key_proof, 0x30);

extern int64 g_online_last_time;              // the last time of the clock
extern dword g_online_time_step;              // what is added while the clock stands still, in 100 ns

// Returns true for the two values that stand for no time, both in UTC: all else 0, or the start of 1970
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

// Looks for the item of a type. Returns 0 if there is none.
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

// Makes a time of the kernel, in 100 ns since 1601, of a time from a message and its microseconds, or 0 if that stands for no time (is_unset). A
// time that does not exist, such as one in a month 13, is not noticed.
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
		*out += microseconds * k_microsecond;
	}
}

// Makes a time for a message, in UTC and whole seconds, of a time of the kernel; what is less than a second goes to `microseconds`, if that is
// not 0. The time 0 becomes the start of 1970, and years after 2037 become 2037.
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
		if (fields.Year > k_last_year)
			out->year = k_last_year;
		else
			out->year = fields.Year;
		out->month = (byte)fields.Month;
		out->day = (byte)fields.Day;
		out->hour = (byte)fields.Hour;
		out->minute = (byte)fields.Minute;
		out->second = (byte)fields.Second;
		out->milliseconds = 0;
		if (microseconds != 0)
			*microseconds = (long)(*time / k_microsecond % k_microseconds_in_second);
		out->offset = 0;
	}
	out->utc = 1;
}

// Closes an encoder or a decoder; the other one is 0.
// @retail 0x3c26dd
void __stdcall kerberos_end_coding(s_encoder *encoder, s_decoder *decoder)
{
	if (encoder != 0)
		asn1_encoder_detach(encoder);
	else if (decoder != 0)
		asn1_decoder_detach(decoder);
}

// Turns the four bytes of a number round, into the order of the network.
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

// Gives the time of now. As long as the clock shows the same as at the last call, one microsecond more is added at each call, so that requests
// in quick succession differ in their time.
// @retail 0x3c2722
void __stdcall kerberos_get_new_time(int64 *out)
{
	GetSystemTimeAsFileTime(out);
	int64 time = *out;
	if (time == g_online_last_time)
	{
		g_online_time_step += k_microsecond;
		*out += g_online_time_step;
	}
	else
	{
		g_online_time_step = 0;
		g_online_last_time = time;
	}
}

// Sets the clock of the console, to a time that a server has told.
// @retail 0x3c276c
void __stdcall kerberos_set_clock(int64 time)
{
	NtSetSystemTime((LARGE_INTEGER *)&time, 0);
}

// Writes a name as text: the number of its kind and its parts, each with a zero after it, and one more zero at the end. `size` is the room in
// `out`. Returns k_not_built if the number does not fit, KRB_ERR_GENERIC if a part does not. As in the original the last zero of a name
// without parts is written without a look at the room; that does no harm, because such a name has 13 bytes at most and both callers give 64.
// @retail 0x3c277c
long __stdcall kerberos_name_to_text(const s_principal *name, dword size, char *out)
{
	long result = 0;
	if (online_print(out, size, "%d", name->type) < 0)
		result = k_not_built;
	else
	{
		char *text = out + strlen(out) + 1;
		out += size;                       // now the end of the room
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

// Calculates a checksum with a key (HMAC with MD5) over up to two blocks of data; a size of 0 leaves one out. `digest` gets 16 bytes. Always
// returns 1.
// @retail 0x3c2813
byte __stdcall kerberos_hmac_md5(const void *key, dword key_size, const void *first, dword first_size, const void *second, dword second_size, void *digest)
{
	s_md5 context;
	byte inner[k_md5_block];
	byte outer[k_md5_block];
	byte last[k_md5_block + k_md5_size];
	// the key, filled up with zeros, mixed with each of the two numbers
	if (key_size > k_md5_block)
		key_size = k_md5_block;
	memset(inner, 0, sizeof(inner));
	memcpy(inner, key, key_size);
	memset(outer, 0, sizeof(outer));
	memcpy(outer, key, key_size);
	for (dword i = 0; i < k_md5_block; i += 4)
	{
		*(dword *)(inner + i) ^= k_inner_pad;
		*(dword *)(outer + i) ^= k_outer_pad;
	}
	// the inner digest: of the first mix and the data
	md5_start(&context);
	md5_add(&context, inner, sizeof(inner));
	if (first_size != 0)
		md5_add(&context, first, first_size);
	if (second_size != 0)
		md5_add(&context, second, second_size);
	md5_finish(&context);
	// the outer one, the result: of the second mix and the inner digest
	memcpy(last, outer, sizeof(outer));
	memcpy(last + k_md5_block, context.digest, k_md5_size);
	md5_start(&context);
	md5_add(&context, last, sizeof(last));
	md5_finish(&context);
	memcpy(digest, context.digest, k_md5_size);
	return 1;
}

// Decrypts with RC4 what kerberos_encrypt_bytes has made and compares the checksum (RFC 4757). `size` counts all of it, the s_sealed of 24 bytes
// in front as well. `usage` says what the data is for (k_use_..) and goes into the key. `out` gets what is after the s_sealed, `out_size` its
// size; `out` may be `data` itself. Returns k_not_accepted if the data is shorter than an s_sealed, or if the checksum is wrong; in the second
// case `out` is written anyway.
// @retail 0x3c2930
long __stdcall kerberos_decrypt_bytes(const void *key, dword key_size, dword usage, const byte *data, dword size, byte *out, dword *out_size)
{
	byte state[k_rc4_state_size];
	byte data_key[k_md5_size];
	byte digest[k_md5_size];
	byte usage_key[k_md5_size];
	s_sealed head;
	if (size < sizeof(head))
		return k_not_accepted;
	kerberos_hmac_md5(key, key_size, &usage, sizeof(usage), 0, 0, usage_key);
	memcpy(&head, data, sizeof(head));
	*out_size = size - sizeof(head);
	memmove(out, data + sizeof(head), size - sizeof(head));
	// the key for this data comes from its checksum
	kerberos_hmac_md5(usage_key, sizeof(usage_key), head.checksum, sizeof(head.checksum), 0, 0, data_key);
	XcRC4Key_36d1ee(state, sizeof(data_key), data_key);
	XcRC4Crypt_36d1e8(state, sizeof(head.random), head.random);
	XcRC4Crypt_36d1e8(state, *out_size, out);
	kerberos_hmac_md5(usage_key, sizeof(usage_key), head.random, sizeof(head.random), out, *out_size, digest);
	return memcmp(head.checksum, digest, sizeof(digest)) == 0 ? 0 : k_not_accepted;
}

// Adds an item that proves who asks (s_key_proof): the time of now, a digest of the name with the key of the account (HMAC with
// SHA-1), and a SHA-1 of the time after 8 bytes that only this key gives. The name goes in as 16 bytes, in capitals: cut, or filled up
// with zeros.
// @retail 0x3c2a94
long __stdcall kerberos_add_key_proof(s_ticket_memory *arena, const char *name, const s_typed_bytes *key, s_typed_bytes_list **list)
{
	long result = 0;
	s_typed_bytes_list *entry = (s_typed_bytes_list *)take(arena, sizeof(s_typed_bytes_list));
	if (entry == 0)
		result = k_not_built;
	else
	{
		s_key_proof *proof = (s_key_proof *)take(arena, sizeof(s_key_proof));
		if (proof == 0)
			result = k_not_built;
		else
		{
			byte context[sizeof(s_sha)];
			byte digest[k_digest_size];
			char text[k_name_size];
			memset(text, 0, sizeof(text));
			for (dword i = 0; i < k_name_size && name[i] != 0; i++)
				text[i] = (char)toupper(name[i]);
			XcHMAC_2d6f96(key->data.data, key->data.length, text, sizeof(text), 0, 0, proof->name_digest);
			XcHMAC_2d6f96(key->data.data, key->data.length, text, sizeof(text), text, sizeof(text), digest);     // of the name twice
			kerberos_get_new_time(&proof->time);
			XcSHAInit_2d6f90(context);
			XcSHAUpdate_2d6f8a(context, digest, k_proof_prefix_size);
			XcSHAUpdate_2d6f8a(context, &proof->time, sizeof(proof->time));
			XcSHAFinal_2d6f84(context, proof->time_digest);
			entry->value.type = k_item_key_proof;
			entry->value.data.length = sizeof(s_key_proof);
			entry->value.data.data = (byte *)proof;
			entry->next = *list;
			*list = entry;
		}
	}
	return result;
}

// Adds the data that came with an error of the server as an item: `size` bytes.
// @retail 0x3c2bba
long __stdcall kerberos_add_error_data(s_ticket_memory *arena, dword size, const void *from, s_typed_bytes_list **list)
{
	long result = 0;
	s_typed_bytes_list *entry = (s_typed_bytes_list *)take(arena, sizeof(s_typed_bytes_list));
	if (entry == 0)
		result = k_not_built;
	else
	{
		byte *data = take(arena, ALIGNED(size));
		if (data == 0)
			result = k_not_built;
		else
		{
			memcpy(data, from, size);
			entry->value.data.length = size;
			entry->value.type = k_item_error_data;
			entry->value.data.data = data;
			entry->next = *list;
			*list = entry;
		}
	}
	return result;
}

// Makes the key of a request that builds on an earlier ticket, out of the key of the account and that of the ticket: 16 bytes. It is
// computed like the checksum of RFC 4757, with the key of the ticket as the data.
// @retail 0x3c2d74
void __stdcall kerberos_make_request_key(const s_typed_bytes *key, const s_ticket *previous, void *digest)
{
	s_md5 context;
	byte signature_key[k_md5_size];
	dword prefix = k_use_request_key;
	kerberos_hmac_md5(key->data.data, key->data.length, "signaturekey", sizeof("signaturekey"), 0, 0, signature_key);
	md5_start(&context);
	md5_add(&context, &prefix, sizeof(prefix));
	md5_add(&context, previous->key, sizeof(previous->key));
	md5_finish(&context);
	kerberos_hmac_md5(signature_key, sizeof(signature_key), context.digest, sizeof(context.digest), 0, 0, digest);
}

// Makes an encoder or, if `encoder` is 0, a decoder for the messages; its memory comes from the arena.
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

// Decodes a message of the kind k_type_..; `value` gets the record, which is in the arena and may point into the message. Returns 0 also if bytes
// follow after the message, k_message_incomplete if it is cut short or empty, KRB_ERR_GENERIC (above 0!) for all other errors. After an error
// `*value` is 0, or stays as it was if there was no memory for a decoder.
// @retail 0x3c2fb9
long __stdcall kerberos_decode(s_ticket_memory *arena, const void *data, dword size, dword type, void **value)
{
	s_decoder *decoder = 0;
	long result = kerberos_begin_coding(arena, 0, &decoder);
	if (result == 0)
	{
		*value = 0;
		long error = asn1_decode(decoder, value, type, k_coder_set_buffer, (byte *)data, size);
		if (error < 0)
		{
			if (error != ASN1_ERR_BADARGS && error != ASN1_ERR_EOD)
				result = KRB_ERR_GENERIC;
			else
				result = k_message_incomplete;
			*value = 0;
		}
		kerberos_end_coding(0, decoder);
	}
	return result;
}

// Makes a name of one or two parts; `second` may be 0. The texts are not copied.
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

// Makes a name of a text that kerberos_name_to_text has made. The parts of the name point into the text. Returns KRB_ERR_GENERIC if the memory
// is not enough.
// @retail 0x3c30c3
long __stdcall kerberos_name_from_text(s_ticket_memory *arena, const char *from, s_principal *name)
{
	long result = 0;
	memset(name, 0, sizeof(*name));
	name->type = atoi(from);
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

// Puts checksum and random bytes in front of the data and encrypts data and random bytes with RC4 (RFC 4757). `usage` as in
// kerberos_decrypt_bytes. `out` needs 24 bytes more than `size`; `out_size` gets how many were written. Always returns 0.
// @retail 0x3c3154
long __stdcall kerberos_encrypt_bytes(s_ticket_memory *unused_arena, const void *key, dword key_size, dword usage, const void *data, dword size,
	byte *out, dword *out_size)
{
	byte state[k_rc4_state_size];
	byte data_key[k_md5_size];
	byte usage_key[k_md5_size];
	kerberos_hmac_md5(key, key_size, &usage, sizeof(usage), 0, 0, usage_key);
	memmove(out + sizeof(s_sealed), data, size);
	*out_size = size + sizeof(s_sealed);
	s_sealed *head = (s_sealed *)out;
	memset(head->checksum, 0, sizeof(head->checksum));
	XNetRandom(head->random, sizeof(head->random));
	kerberos_hmac_md5(usage_key, sizeof(usage_key), head->random, *out_size - sizeof(head->checksum), 0, 0, head->checksum);
	kerberos_hmac_md5(usage_key, sizeof(usage_key), head->checksum, sizeof(head->checksum), 0, 0, data_key);
	XcRC4Key_36d1ee(state, sizeof(data_key), data_key);
	XcRC4Crypt_36d1e8(state, *out_size - sizeof(head->checksum), head->random);
	return 0;
}

// Calculates the MD5 checksum of the body of a request, which goes into the authenticator.
// @retail 0x3c3205
long __stdcall kerberos_sum_request_body(s_ticket_memory *arena, const void *value, s_typed_bytes *out)
{
	s_bytes coded = { 0, 0 };
	long result = 0;
	memset(out, 0, sizeof(*out));
	out->data.data = take(arena, k_md5_size);
	if (out->data.data == 0)
		result = k_not_built;
	else
	{
		out->data.length = k_md5_size;
		out->type = k_checksum_md5;
		open_section(arena);
		if (kerberos_encode(arena, value, k_type_request_body, &coded.length, &coded.data) != 0)
			result = k_not_built;
		else
		{
			s_md5 context;
			md5_start(&context);
			md5_add(&context, coded.data, coded.length);
			md5_finish(&context);
			memcpy(out->data.data, context.digest, sizeof(context.digest));
		}
		close_section(arena);
	}
	return result;
}

// Puts a wish (s_wish) at the end of the list: yes or no, and with a yes the numbers 13 and 14. The request for the ticket of a user or of the
// console says yes, the one for the services no; what is wished is not visible here.
// @retail 0x3c34b5
long __stdcall kerberos_add_wish(s_ticket_memory *arena, long yes, s_typed_bytes_list **list)
{
	long result = 0;
	s_wish wish;
	s_int_list numbers[2];
	s_typed_bytes_list *entry = (s_typed_bytes_list *)take(arena, sizeof(s_typed_bytes_list));
	if (entry == 0)
	{
		result = k_not_built;
		goto done;
	}
	memset(&wish, 0, sizeof(wish));
	if (yes != 0)
	{
		wish.list = numbers;
		wish.yes = 1;
		wish.all_present = k_wish_has_list;
		numbers[0].next = &numbers[1];
		numbers[0].value = 13;
		numbers[1].next = 0;
		numbers[1].value = 14;
	}
	else
		wish.yes = 0;
	if (kerberos_encode(arena, &wish, k_type_wish, &entry->value.data.length, &entry->value.data.data) != 0)
	{
		result = k_not_built;
		goto done;
	}
	entry->value.type = k_item_wish;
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

// Adds the ticket of the users before this one. It is decoded and coded again as a list with one ticket.
// @retail 0x3c3558
long __stdcall kerberos_add_previous_ticket(s_ticket_memory *arena, const s_ticket *previous, s_typed_bytes_list **list)
{
	long result = 0;
	s_typed_bytes_list *entry = (s_typed_bytes_list *)take(arena, sizeof(s_typed_bytes_list));
	if (entry == 0)
		result = k_not_built;
	else
	{
		open_section(arena);
		s_kerberos_ticket *decoded = 0;
		s_kerberos_ticket_list *tickets;
		if (kerberos_decode(arena, previous->ticket, previous->ticket_size, k_type_ticket, (void **)&decoded) != 0)
			goto failed;
		tickets = (s_kerberos_ticket_list *)take(arena, sizeof(s_kerberos_ticket_list));
		if (tickets == 0)
			goto failed;
		tickets->value = *decoded;
		tickets->next = 0;
		if (kerberos_encode(arena, &tickets, k_type_ticket_list, &entry->value.data.length, &entry->value.data.data) != 0)
			goto failed;
		FINISH_ITEM(arena, entry, k_item_previous_ticket, list);
	}
	goto done;
failed:
	result = k_not_built;
	drop_section(arena);
done:
	return result;
}

// Adds the time, encrypted with the key (PA-ENC-TIMESTAMP). The error is k_out_of_space if there is no room for the encrypted bytes, and
// k_not_built for anything else.
// @retail 0x3c3929
long __stdcall kerberos_add_time(s_ticket_memory *arena, const s_typed_bytes *key, const int64 *time, s_typed_bytes_list **list)
{
	s_time_stamp stamp = { { 0 } };
	s_encrypted sealed;
	memset(&sealed, 0, sizeof(sealed));
	long result = 0;
	byte *data = 0;
	dword bytes = 0;
	s_typed_bytes_list *entry = (s_typed_bytes_list *)take(arena, sizeof(s_typed_bytes_list));
	if (entry == 0)
		result = k_not_built;
	else
	{
		open_section(arena);
		kerberos_time_from_system(&stamp.time, &stamp.microseconds, time);
		stamp.all_present = k_stamp_has_microseconds;
		if (kerberos_encode(arena, &stamp, k_type_time_stamp, &bytes, &data) != 0)
			goto failed;
		sealed.data.length = bytes + sizeof(s_sealed);
		sealed.data.data = take(arena, ALIGNED(sealed.data.length));
		if (sealed.data.data == 0)
		{
			result = k_out_of_space;
			goto drop;
		}
		if (kerberos_encrypt(arena, &sealed, bytes, data, key->type, k_use_time, key) != 0)
			goto failed;
		if (kerberos_encode(arena, &sealed, k_type_encrypted, &entry->value.data.length, &entry->value.data.data) != 0)
			goto failed;
		FINISH_ITEM(arena, entry, k_item_time, list);
	}
	goto done;
failed:
	result = k_not_built;
drop:
	drop_section(arena);
done:
	return result;
}
