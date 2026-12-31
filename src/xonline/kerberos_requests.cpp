// Online library: tickets: the requests to the ticket servers, and reading the answers. There are three exchanges with a server, and for each
// a function that writes the request and one that reads the answer. Begin with these six:
//   ticket_encode_request             asks for the ticket of a user or of the console: ticket_request.cpp and console_account.cpp
//   ticket_decode_reply               reads the answer
//   services_ticket_encode_request    asks for the ticket of the services with the one before: services_ticket.cpp
//   services_ticket_decode_reply      reads the answer
//   service_encode_request            shows that ticket to a service: logon.cpp
//   service_decode_reply              reads the answer
// The memory for the parts of a message is an arena on the stack, a block from which pieces are taken one after the other; what is in it is gone
// at the end. What stays goes into the buffer and the ticket of the caller; only the account that ticket_decode_reply may bring is a block of
// the heap. The helpers are in kerberos.cpp, those that are here had to be seen by the compiler for the original's code of the requests.
// Encoding returns 0, k_not_built or k_out_of_space. Decoding returns 0, k_not_accepted (not for us, damaged, or the wrong key), k_not_built, or
// k_server_error with the error of the server. An item of the answer that cannot be decoded gives the error of kerberos_decode, which can be
// above 0; for what follows from that see ticket_decode_reply.
// @flags /O1 /Oi
#include "xonline_asn1.h"
#include "layout_checks.h"

// Sizes in bytes. Most of what an arena holds are addresses and numbers as long as one, so its size is counted in these
#define k_arena_size (500 * sizeof(void *))
#define k_large_arena_size (750 * sizeof(void *))
#define k_versions_digest_size 0x14          // SHA-1 in front of the text with the versions
#define k_versions_text_size 0x80
#define k_size_account sizeof(s_machine_account)          // of what an answer brings, and encrypted
#define k_size_account_sealed (k_size_account + sizeof(s_sealed))
#define k_size_granted_services sizeof(s_granted_services)
#define k_size_granted_services_sealed (k_size_granted_services + sizeof(s_sealed))

struct s_granted { dword id; dword result; dword port; };       // a service
CHECK_SIZE(s_granted, 0xc);

struct s_granted_services         // 0xe0 bytes: what the answer says about the services
{
	long status;
	dword user_results[k_most_users]; // 0x4
	dword user_flags[k_most_users];   // 0x14
	dword send_limits;            // 0x24
	byte unknown_28[0x20];        // nothing here looks at it
	dword address;                // 0x48: of all services
	byte unknown_4c[4];           // nothing here looks at it
	union
	{
		s_granted entries[k_short_list_count]; // 0x50: with up to 12 services
		struct                    // with more
		{
			struct { byte id; byte pad_1; word port; dword result; } short_entries[k_short_list_count]; // 0x50
			s_granted long_entries[k_long_list_count]; // 0xb0
		};
	};
};
CHECK_SIZE(s_granted_services, 0xe0);

#define k_service_request_version 1

struct s_service_request          // 0x6c bytes: the wanted services, and for whom
{
	word version;                 // k_service_request_version
	word size;                    // 0x2
	dword library[2];             // 0x4: its version
	dword title_id;               // 0xc
	dword title_version;          // 0x10
	dword title_region;           // 0x14
	s_large user_ids[k_most_users];   // 0x18
	dword count;                  // 0x38
	dword ids[k_short_list_count]; // 0x3c: or, with more than 12, the short and the long numbers as in s_services_ticket
};
CHECK_SIZE(s_service_request, 0x6c);

// Writes the text with the versions. Returns its length, or -1 if it does not fit.
__forceinline int write_versions(char *out, dword title_id, dword title_version)
{
	return online_print(out, k_versions_text_size, "Xbox Version=%s Title=0x%08X TitleVersion=%d", "1.00.5849.12", title_id, title_version);
}

struct s_kept { dword unknown_0; byte *data; byte **to; dword size; }; // what KEEP has kept, and where it goes; nothing uses unknown_0
CHECK_SIZE(s_kept, 0x10);

// Puts what was kept back into the arena, after its section was closed, and enters its new place; as RESTORE does for FINISH_ITEM.
__forceinline void restore(s_ticket_memory *arena, s_kept *kept)
{
	if (kept->data != 0)
	{
		byte *memory = take(arena, ALIGNED(kept->size));
		*kept->to = memory;
		memcpy(memory, kept->data, kept->size);
	}
}

extern const s_int_list g_online_known_encryptions;   // the kinds of encryption that the console knows: only k_rc4_hmac
// The latest time, for tickets are asked for as long as possible. In the messages its year is 2037, see kerberos_time_from_system.
extern const int64 g_online_end_of_time;
extern const dword g_online_library_version[2];       // of this library, as the ticket servers get it

// Makes an arena of a cleared block. `spare` is a second block for small copies, the buffer that gets the message in the end; or 0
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

// Takes room for `size` bytes and the 24 that encryption adds. Returns KRB_ERR_GENERIC if the arena has not enough.
__forceinline long reserve(s_ticket_memory *arena, s_encrypted *out, dword size)
{
	long result = 0;
	out->data.length = size + sizeof(s_sealed);
	out->data.data = take(arena, ALIGNED(out->data.length));
	if (out->data.data == 0)
		result = KRB_ERR_GENERIC;
	return result;
}

// Makes the key for the items of a single request, 16 bytes, out of a key and the nonce of the request. It is computed like the checksum
// of RFC 4757, with the nonce as the data.
// @retail 0x3c2a0f
void __stdcall kerberos_make_nonce_key(s_ticket_memory *unused_arena, const s_typed_bytes *key, dword nonce, void *digest)
{
	s_md5 context;
	byte signature_key[sizeof(context.digest)];
	dword prefix = k_use_nonce_key;
	kerberos_hmac_md5(key->data.data, key->data.length, "signaturekey", sizeof("signaturekey"), 0, 0, signature_key);
	md5_start(&context);
	md5_add(&context, &prefix, sizeof(prefix));
	md5_add(&context, &nonce, sizeof(nonce));
	md5_finish(&context);
	kerberos_hmac_md5(signature_key, sizeof(signature_key), context.digest, sizeof(context.digest), 0, 0, digest);
}

// Adds the versions of library and title as a text with a zero, with a digest in front (HMAC with SHA-1). As in the original the test for
// a text that did not fit never finds one, because 1 is added to the result of write_versions first and makes 0 of its -1; the text
// always fits, it has at most 67 characters.
// @retail 0x3c2c49
long __stdcall kerberos_add_versions(s_ticket_memory *arena, const s_typed_bytes *key, dword nonce, s_typed_bytes_list **list)
{
	long result = 0;
	s_typed_bytes_list *entry = (s_typed_bytes_list *)take(arena, sizeof(s_typed_bytes_list));
	if (entry == 0)
		result = k_not_built;
	else
	{
		byte *data = take(arena, k_versions_digest_size + k_versions_text_size);
		if (data == 0)
			result = k_not_built;
		else
		{
			byte digest[k_key_size];
			open_section(arena);
			kerberos_make_nonce_key(arena, key, nonce, digest);
			long length = write_versions((char *)data + k_versions_digest_size, arena->client->title_id, arena->client->title_version) + 1;
			if (length < 0)
			{
				result = k_not_built;
				close_section(arena);
			}
			else
			{
				XcHMAC_2d6f96(digest, sizeof(digest), data + k_versions_digest_size, length, 0, 0, data);
				entry->value.data.data = data;
				entry->value.data.length = length + k_versions_digest_size;
				close_section(arena);
				entry->value.type = k_item_versions;
				entry->next = *list;
				*list = entry;
			}
		}
	}
	return result;
}

// Codes a record of the kind k_type_.. as a message. If `data` holds a pointer, the message goes there, and `size` holds the room; if it
// holds 0 the message goes into the arena. Afterward `size` is that of the message in bytes. Returns KRB_ERR_GENERIC if the coding fails. If the
// coder had not used the buffer that it was given, both would become 0 and the result k_not_built, but it always does.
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
		// code it into the caller's buffer, or into one that the coder makes
		if (*data != 0)
			error = asn1_encode(encoder, value, type, k_coder_set_buffer, *data, *size);
		else
			error = asn1_encode(encoder, value, type, k_coder_own_buffer, 0, 0);
		if (error < 0)
		{
			result = KRB_ERR_GENERIC;
			goto failed;
		}
		// the message is in the caller's buffer, and only its size is missing; or in the coder's own: keep a copy, because the section is closed
		if (*data != 0)
		{
			if (*data == encoder->buffer)
				*size = encoder->length;
			else
			{
				*size = 0;
				*data = 0;
				result = k_not_built;
				goto failed;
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
	goto done;
failed:
	drop_section(arena);
done:
	return result;
}

// Decrypts the encrypted part of a message with a key; `size` gets how many bytes come out. `out` may be the data themselves. Returns
// k_not_accepted if the key or the data is wrong; `out` may be written anyway.
// @retail 0x3c3021
long __stdcall kerberos_decrypt(s_ticket_memory *unused_arena, const s_encrypted *from, const s_typed_bytes *key, dword usage, dword *size, byte *out)
{
	long result = 0;
	if (kerberos_decrypt_bytes(key->data.data, key->data.length, usage, from->data.data, from->data.length, out, size) < 0)
		result = k_not_accepted;
	return result;
}

// Decrypts an item that came with an answer into `out`: `sealed_size` bytes, of which `opened_size` remain. The key depends on the nonce of the
// request, so those of all requests of the ticket so far are tried. Returns k_not_accepted if none fits or a size is wrong, or the error of
// kerberos_decode, which can be above 0.
template <class t_ticket> __forceinline long decrypt_item(s_ticket_memory *arena, const s_typed_bytes *item, const s_typed_bytes *key,
	t_ticket *ticket, dword sealed_size, dword usage, dword opened_size, byte *const &out)
{
	s_encrypted *message = 0;
	open_section(arena);
	long result = kerberos_decode(arena, item->data.data, item->data.length, k_type_encrypted, (void **)&message);
	if (result == 0)
	{
		dword i;
		dword size;
		if (message->data.length != sealed_size)
			goto bad;
		for (i = 0; i < ticket->request_count; i++)
		{
			byte digest[k_key_size];
			s_typed_bytes answer_key;
			answer_key.type = k_rc4_hmac;
			answer_key.data.length = k_key_size;
			answer_key.data.data = digest;
			kerberos_make_nonce_key(arena, key, ticket->nonces[i], digest);
			if (kerberos_decrypt(arena, message, &answer_key, usage, &size, out) == 0)
			{
				if (size != opened_size)
					goto bad;
				break;
			}
		}
		if (i == ticket->request_count)
			goto bad;
		result = 0;
	}
	goto close;
bad:
	result = k_not_accepted;
close:
	close_section(arena);
	return result;
}

// Decrypts the account of the console that came with an answer into ticket->account. Results as those of decrypt_item.
// @retail 0x3c32e0
long __stdcall kerberos_decrypt_account(s_ticket_memory *arena, const s_typed_bytes *item, const s_typed_bytes *key, s_ticket *ticket)
{
	return decrypt_item(arena, item, key, ticket, k_size_account_sealed, k_use_account, k_size_account, (byte *const &)ticket->account);
}

// Decrypts what an answer says about the services into `out`, an s_granted_services. Results as those of decrypt_item.
// @retail 0x3c33c9
long __stdcall kerberos_decrypt_services(s_ticket_memory *arena, const s_typed_bytes *item, const s_typed_bytes *key, s_services_ticket *ticket, byte *out)
{
	return decrypt_item(arena, item, key, ticket, k_size_granted_services_sealed, k_use_granted_services, k_size_granted_services, out);
}

// Checks the answer of a service to a shown ticket: it must name one of the `count` times of our requests. In the place of a key it brings
// data for the console: `out` gets it, and it must have just `out_size` bytes. What is encrypted in the answer is decrypted in its place,
// which mostly lies in `data`: the caller must allow that `data` changes, also if the check fails. As in the original the error of
// kerberos_decrypt is compared with KRB_ERR_GENERIC, which that function never returns, so that the result is always k_not_accepted then
// and never k_not_built.
// @retail 0x3c36e6
long c_client::service_decode_reply(s_services_ticket *ticket, const int64 *times, dword count, byte *out, dword out_size, const byte *data, dword size)
{
	s_ticket_memory arena;
	long result;
	s_application_reply *message = 0;
	s_application_reply_part *receipt = 0;
	open_arena(&arena, _alloca(k_arena_size), k_arena_size, 0, 0);
	arena.client = this;
	if (kerberos_decode(&arena, data, size, k_type_ap_rep, (void **)&message) != 0)
	{
		result = k_not_built;
		goto done;
	}
	if (message->version != k_kerberos_version || message->type != KRB_AP_REP)
		return k_not_accepted;
	// what is encrypted in it, with the key of the ticket: the time of the request, and the data in the place of a key
	{
		s_typed_bytes key;
		key.type = k_rc4_hmac;
		key.data.length = k_key_size;
		key.data.data = ticket->key;
		long error = kerberos_decrypt(&arena, &message->data, &key, k_use_service_reply, &message->data.data.length, message->data.data.data);
		if (error != 0)
		{
			result = error == KRB_ERR_GENERIC ? k_not_built : k_not_accepted;
			goto done;
		}
	}
	if (kerberos_decode(&arena, message->data.data.data, message->data.data.length, k_type_ap_rep_part, (void **)&receipt) != 0)
	{
		result = k_not_built;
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
	if (i == count || !(receipt->present[0] & k_receipt_has_key) || receipt->key.type != k_data_for_service || receipt->key.data.length != out_size)
	{
		result = k_not_accepted;
		goto done;
	}
	memcpy(out, receipt->key.data.data, out_size);
	result = 0;
done:
	return result;
}

// Decrypts the encrypted part of an answer into the arena and decodes it as `type`; if k_type_as_rep_part does not fit, also as
// k_type_tgs_rep_part. Returns 0 or an error; then *value is 0. As in the original `type` is compared with that of a whole answer, which no
// caller gives, so that k_use_first_reply is never used; that does no harm, because RFC 4757 has k_use_reply for both answers.
// @retail 0x3c3852
long __stdcall kerberos_decrypt_and_decode(s_ticket_memory *arena, const s_encrypted *from, const s_typed_bytes *key, dword type, void **value)
{
	*value = 0;
	byte *data = take(arena, ALIGNED(from->data.length));
	if (data == 0)
		return KRB_ERR_GENERIC;
	dword size = from->data.length;
	long result = kerberos_decrypt(arena, from, key, type == k_type_as_rep ? k_use_first_reply : k_use_reply, &size, data);
	if (result == 0)
	{
		result = kerberos_decode(arena, data, size, type, value);
		if (result != 0 && type == k_type_as_rep_part)
			result = kerberos_decode(arena, data, size, k_type_tgs_rep_part, value);
	}
	if (result != 0 && *value != 0)
		*value = 0;
	return result;
}

// Encrypts data as part of a message; out->data must have room for it and 24 bytes more. `kind` is not used: it is always k_rc4_hmac.
// @retail 0x3c38ea
long __stdcall kerberos_encrypt(s_ticket_memory *arena, s_encrypted *out, dword size, const void *data, dword kind, dword usage, const s_typed_bytes *key)
{
	long result = 0;
	out->type = k_rc4_hmac;
	if (kerberos_encrypt_bytes(arena, key->data.data, key->data.length, usage, data, size, out->data.data, &out->data.length) < 0)
		result = KRB_ERR_GENERIC;
	return result;
}

// Adds the numbers of the wanted services with title and users (s_service_request), encrypted with a key for this request.
// @retail 0x3c3aff
long __stdcall kerberos_add_wanted_services(s_ticket_memory *arena, const s_typed_bytes *key, const s_ticket *console_ticket, dword nonce,
	const s_services_ticket *ticket, s_typed_bytes_list **list)
{
	long result = 0;
	s_encrypted sealed;
	memset(&sealed, 0, sizeof(sealed));
	s_service_request *request = (s_service_request *)_alloca(sizeof(s_service_request));
	memset(request, 0, sizeof(s_service_request));
	s_typed_bytes_list *entry = (s_typed_bytes_list *)take(arena, sizeof(s_typed_bytes_list));
	if (entry == 0)
		result = k_not_built;
	else
	{
		byte digest[k_key_size];
		s_typed_bytes request_key;
		open_section(arena);
		c_client *client = arena->client;
		// what is asked for
		request->version = k_service_request_version;
		request->size = sizeof(s_service_request);
		request->library[0] = g_online_library_version[0];
		request->library[1] = g_online_library_version[1];
		request->title_id = client->title_id;
		request->title_version = client->title_version;
		request->title_region = client->title_region;
		for (dword i = 0; i < k_most_users; i++)
			request->user_ids[i].value = console_ticket->user_ids[i];
		memcpy(request->ids, ticket->ids, sizeof(request->ids));
		request->count = ticket->count;
		// encrypt it with a key that is good for this nonce only
		kerberos_make_nonce_key(arena, key, nonce, digest);
		request_key.data.data = digest;
		request_key.type = k_rc4_hmac;
		request_key.data.length = k_key_size;
		sealed.data.length = sizeof(s_service_request) + sizeof(s_sealed);
		sealed.data.data = take(arena, sizeof(s_service_request) + sizeof(s_sealed));
		if (sealed.data.data == 0)
		{
			result = k_out_of_space;
			goto drop;
		}
		if (kerberos_encrypt(arena, &sealed, sizeof(s_service_request), request, request_key.type, k_use_wanted_services, &request_key) != 0)
			goto failed;
		// and add it to the list as an item
		if (kerberos_encode(arena, &sealed, k_type_encrypted, &entry->value.data.length, &entry->value.data.data) != 0)
			goto failed;
		FINISH_ITEM(arena, entry, k_item_wanted_services, list);
	}
	goto done;
failed:
	result = k_not_built;
drop:
	drop_section(arena);
done:
	return result;
}

// Sets the clock of the console to the time in an error of the server.
__forceinline void take_server_time(c_client *client, const s_kerberos_error *error)
{
	int64 time;
	kerberos_time_to_system(&time, &error->server_time, error->server_microseconds);
	kerberos_set_clock(time);
	client->network_read_system_time();
	save_connection(1, 0);         // in any case, with the session: address and session of the network are kept for the next start
}

// Looks which request an error of the server answers: the nonce of the request is in the place of its text. Declares `i`, which gets the
// place of the nonce in the ticket, or request_count if it is none of ours.
#define FIND_REQUEST_OF_ERROR(i, ticket, error) \
	dword i = (ticket)->request_count; \
	if (((error)->present[0] & k_error_has_text) && (error)->text.length == sizeof((ticket)->nonces[0]) && (error)->text.data != 0) \
	{ \
		for (i = 0; i < (ticket)->request_count; i++) \
			if (memcmp(&(ticket)->nonces[i], (error)->text.data, sizeof((ticket)->nonces[0])) == 0) \
				break; \
	}

// Builds the request for the ticket of a user or of the console (AS-REQ), on top of an earlier ticket if there is one. `account` says who
// asks; `out_size` holds the room in `out`, then the size of the message, in bytes. The ticket gets what is needed to read the answer: the
// keys, the nonce and the numbers of its users. There is room for the nonces of eight requests, and no caller sends more. As in the
// original the text with the versions of library and title is signed before the nonce is chosen, so always with the nonce 0: the signature
// is the same in all requests of an account, unlike in services_ticket_encode_request.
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
	open_arena(&arena, _alloca(k_arena_size), k_arena_size, out, *out_size);
	memset(&request, 0, sizeof(request));
	arena.client = this;
	// the key for the request: that of the account, or one made of it and the earlier ticket
	account_key.type = k_rc4_hmac;
	account_key.data.length = k_key_size;
	account_key.data.data = (byte *)account->key;
	request.preauthentication = 0;
	if (ticket->previous != 0)
	{
		kerberos_make_request_key(&account_key, ticket->previous, ticket->request_key);
		if (kerberos_add_previous_ticket(&arena, ticket->previous, &request.preauthentication) < 0)
			return k_not_built;
	}
	else
		memcpy(ticket->request_key, account_key.data.data, sizeof(ticket->request_key));
	request_key.type = k_rc4_hmac;
	request_key.data.length = k_key_size;
	request_key.data.data = ticket->request_key;
	// the items that prove who asks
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
		request.present[0] |= k_request_has_items;
	// the body: who wants a ticket for which server, and until when
	options = kerberos_swap_bytes(k_option_canonicalize);
	request.body.options.length = 32;             // bits
	request.body.options.data = (byte *)&options;
	XNetRandom(&request.body.nonce, sizeof(request.body.nonce));
	kerberos_time_from_system(&request.body.end, 0, &g_online_end_of_time);
	if (account->domain[0] != 0)
	{
		if (online_print(name, sizeof(name), "%s@%s", account->name, account->domain) < 0)
			return k_not_built;
	}
	else
		lstrcpynA(name, account->name, sizeof(name));
	// blanks in a name go to the servers as underscores
	char *blank;
	while ((blank = strchr(name, ' ')) != 0)
		*blank = '_';
	if (kerberos_make_name(&arena, &request.body.client, k_name_enterprise, name, 0) != 0)
		return k_not_built;
	request.body.present[0] |= k_body_has_client;
	const char *realm = for_console != 0 ? "XBOX.COM" : account->realm;
	lstrcpynA(ticket->server_realm, realm, sizeof(ticket->server_realm));
	if (kerberos_make_name(&arena, &request.body.server, k_name_service, "krbtgt", realm) != 0)
		return k_not_built;
	request.body.present[0] |= k_body_has_server;
	request.body.realm = (char *)account->realm;
	// the whole message
	coded.length = *out_size;
	coded.data = out;
	request.version = k_kerberos_version;
	request.type = KRB_AS_REQ;
	request.body.encryptions = (s_int_list *)&g_online_known_encryptions;
	if (kerberos_encode(&arena, &request, k_type_as_req, &coded.length, &coded.data) != 0)
		return k_not_built;
	*out_size = coded.length;
	// whom the new ticket is good for
	dword count = 0;
	if (ticket->previous != 0)
	{
		ticket->machine_id = ticket->previous->machine_id;
		for (dword i = 0; i < k_most_users; i++)
		{
			if (ticket->previous->user_ids[i] != 0)
				ticket->user_ids[count++] = ticket->previous->user_ids[i];
		}
	}
	if (for_console == 0)
		ticket->user_ids[count] = account->id;
	ticket->nonces[ticket->request_count++] = request.body.nonce;
	memcpy(ticket->account_key, account->key, sizeof(ticket->account_key));
	return 0;
}

// The last step of ticket_decode_reply and services_ticket_decode_reply: decrypts the part of the reply that is for us, checks that it belongs
// to one of our requests, and copies key, name and times into the ticket. Declares `n`, the place of the request.
#define TAKE_REPLY_PART(part_type, n) \
	if (kerberos_decrypt_and_decode(&arena, &reply->data, &key, part_type, (void **)&part) != 0) \
	{ \
		result = k_not_accepted; \
		goto done; \
	} \
	dword n; \
	for (n = 0; n < ticket->request_count; n++) \
		if (ticket->nonces[n] == part->nonce) \
			break; \
	if (n == ticket->request_count || part->key.type != k_rc4_hmac || part->key.data.length != sizeof(ticket->key)) \
	{ \
		result = k_not_accepted; \
		goto done; \
	} \
	memcpy(ticket->key, part->key.data.data, sizeof(ticket->key)); \
	if (kerberos_name_to_text(&reply->client, sizeof(ticket->client_name), ticket->client_name) != 0 \
		|| strlen(reply->realm) > sizeof(ticket->client_realm) - 1) \
	{ \
		result = k_not_accepted; \
		goto done; \
	} \
	lstrcpynA(ticket->client_realm, reply->realm, sizeof(ticket->client_realm)); \
	kerberos_time_to_system(&ticket->end, &part->end, 0); \
	kerberos_time_to_system(&ticket->start, &part->start, 0);

// Reads the answer: takes ticket, key and times, and the account of the console if it comes along. An error counts only if it names the
// nonce of one of our requests, in the place of its text. Data that come with an error go along with the next request if they fit into
// ticket->error_data, and an error about a wrong clock (KRB_AP_ERR_SKEW) sets the clock. ticket->account is left to the caller, also after an
// error. As in the original an answer whose account of the console cannot be decoded gives the result KRB_ERR_GENERIC, which is above 0 and
// so a success for the callers: console_account_continue then takes over an account that nothing has filled in, and writes it to the disk.
// @retail 0x3c406d
long c_client::ticket_decode_reply(const byte *data, dword size, s_ticket *ticket)
{
	s_ticket_memory arena;
	long result = 0;
	s_kerberos_reply *reply = 0;
	s_kerberos_reply_part *part = 0;
	byte *coded;
	s_kerberos_error *error = 0;
	open_arena(&arena, _alloca(k_arena_size), k_arena_size, 0, 0);
	arena.client = this;
	if (kerberos_decode(&arena, data, size, k_type_as_rep, (void **)&reply) != 0)
	{
		// no ticket: an error, or nothing that can be read
		if (kerberos_decode(&arena, data, size, k_type_error, (void **)&error) != 0)
		{
			result = k_not_accepted;
			goto done;
		}
		dword code = error->error;
		result = code | k_server_error;
		FIND_REQUEST_OF_ERROR(i, ticket, error);
		if (i == ticket->request_count)
		{
			result = k_not_accepted;
			goto done;
		}
		if ((error->present[0] & k_error_has_data) && error->data.length != 0 && error->data.data != 0 && error->data.length <= sizeof(ticket->error_data))
		{
			// for the next request
			ticket->error_data_size = error->data.length;
			memcpy(ticket->error_data, error->data.data, error->data.length);
		}
		if (code == KRB_AP_ERR_SKEW)
		{
			take_server_time(this, error);
		}
	}
	else
	{
		s_typed_bytes key;
		key.type = k_rc4_hmac;
		key.data.length = k_key_size;
		key.data.data = ticket->request_key;
		// the account of the console
		if (reply->present[0] & k_reply_has_items)
		{
			open_section(&arena);
			s_typed_bytes *item = kerberos_find_item(k_item_account, reply->preauthentication);
			if (item != 0)
			{
				ticket->account = (s_machine_account *)heap_allocate(k_size_account, k_account_tag);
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
		// the ticket, coded again, to be shown to the servers later: only they can read what is encrypted in it
		open_section(&arena);
		ticket->ticket_size = 0;
		coded = 0;
		if (kerberos_encode(&arena, &reply->ticket, k_type_ticket, &ticket->ticket_size, &coded) != 0)
			goto not_built;
		if (ticket->ticket_size > sizeof(ticket->ticket))
		{
			close_section(&arena);
			result = k_not_accepted;
			goto done;
		}
		memcpy(ticket->ticket, coded, ticket->ticket_size);
		close_section(&arena);
		// what is for us: key, name and times
		TAKE_REPLY_PART(k_type_as_rep_part, i)
	}
	goto done;
not_built:
	result = k_not_built;
failed:
	close_section(&arena);
done:
	return result;
}

// Reads the services ticket, key, times, service results and ports, and user results from the reply.
// Handles errors as ticket_decode_reply does but ignores the data that comes with them.
// As in the original KRB_ERR_GENERIC, for an item about the services that cannot be decoded, is above 0 and so a success for
// services_ticket_continue, which then looks at the old ticket->status.
// The caller must check ticket->status. If it is negative, the service and user results stay unchanged.
// Otherwise, each requested service keeps its old result and port unless its ID appears in the reply.
// @retail 0x3c43f3
long c_client::services_ticket_decode_reply(const s_ticket *console_ticket, const byte *data, dword size, s_services_ticket *ticket)
{
	s_ticket_memory arena;
	long result = 0;
	s_kerberos_reply *reply = 0;
	s_kerberos_reply_part *part = 0;
	byte *coded;
	open_arena(&arena, _alloca(k_large_arena_size), k_large_arena_size, 0, 0);
	arena.client = this;
	if (kerberos_decode(&arena, data, size, k_type_tgs_rep, (void **)&reply) != 0)
	{
		// no ticket: an error, or nothing that can be read
		s_kerberos_error *error = 0;
		if (kerberos_decode(&arena, data, size, k_type_error, (void **)&error) != 0)
		{
			result = k_not_accepted;
			goto done;
		}
		result = error->error | k_server_error;
		FIND_REQUEST_OF_ERROR(i, ticket, error);
		if (i == ticket->request_count)
		{
			result = k_not_accepted;
			goto done;
		}
		if (error->error == KRB_AP_ERR_SKEW)
		{
			take_server_time(this, error);
		}
	}
	else
	{
		s_typed_bytes key;
		key.type = k_rc4_hmac;
		key.data.length = k_key_size;
		key.data.data = (byte *)console_ticket->key;
		// what the servers say about the services
		s_typed_bytes *item = kerberos_find_item(k_item_granted_services, reply->preauthentication);
		if (item == 0)
		{
			result = k_not_accepted;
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
			// each service of the request looks for its entry in the answer, which may have another order; with more than 12 services the
			// short and the long numbers have lists of their own, in which 0 is a free place
			dword i, j;
			ticket->address = answer->address;
			if (ticket->count <= k_short_list_count)
			{
				for (i = 0; i < ticket->count; i++)
				{
					for (j = 0; j < ticket->count; j++)
					{
						if (ticket->ids[i] == answer->entries[j].id)
						{
							ticket->results[i] = answer->entries[j].result;
							ticket->ports[i] = (word)answer->entries[j].port;
							break;
						}
					}
				}
			}
			else
			{
				// the short numbers
				for (i = 0; i < k_short_list_count; i++)
				{
					if (ticket->short_ids[i] != 0)
					{
						for (j = 0; j < k_short_list_count; j++)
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
				// the long ones
				for (i = 0; i < k_long_list_count; i++)
				{
					if (ticket->long_ids[i] != 0)
					{
						for (j = 0; j < k_long_list_count; j++)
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
			// what it says about the users
			for (i = 0; i < k_most_users; i++)
			{
				ticket->user_flags[i] = answer->user_flags[i];
				ticket->user_results[i] = answer->user_results[i];
			}
			ticket->send_limits = answer->send_limits;
		}
		// the ticket, coded again, to be shown to the services later
		open_section(&arena);
		coded = 0;
		ticket->ticket_size = 0;
		if (kerberos_encode(&arena, &reply->ticket, k_type_ticket, &ticket->ticket_size, &coded) != 0)
		{
			result = k_not_built;
			close_section(&arena);
			goto done;
		}
		if (ticket->ticket_size > sizeof(ticket->ticket))
		{
			close_section(&arena);
			result = k_not_accepted;
			goto done;
		}
		memcpy(ticket->ticket, coded, ticket->ticket_size);
		close_section(&arena);
		// what is for us: key, name and times, as in ticket_decode_reply
		TAKE_REPLY_PART(k_type_tgs_rep_part, k)
	}
done:
	return result;
}

// Makes the encrypted proof that the sender knows the key of a ticket: who (`name` as from kerberos_name_to_text, `realm`), when, the number
// `sequence`, and a checksum if there is one. `for_ticket_service` says who reads it, the ticket service or another one, and with that its use
// (k_use_..).
// @retail 0x3c486f
long __stdcall kerberos_make_authenticator(s_ticket_memory *arena, const s_typed_bytes *key, dword kind, dword sequence, const int64 *time,
	const char *name, const char *realm, const s_typed_bytes *checksum, byte for_ticket_service, s_encrypted *out)
{
	s_authenticator authenticator;
	out->data.data = 0;
	memset(&authenticator, 0, sizeof(authenticator));
	authenticator.version = k_kerberos_version;
	authenticator.realm = (char *)realm;
	long result = kerberos_name_from_text(arena, name, &authenticator.client);
	if (result == 0)
	{
		kerberos_time_from_system(&authenticator.client_time, &authenticator.client_microseconds, time);
		authenticator.present[0] |= k_authenticator_has_sequence;
		authenticator.sequence = sequence;
		if (checksum != 0)
		{
			authenticator.checksum = *checksum;
			authenticator.present[0] |= k_authenticator_has_checksum;
		}
		dword size = 0;
		byte *data = 0;
		result = kerberos_encode(arena, &authenticator, k_type_authenticator, &size, &data);
		if (result == 0)
		{
			result = reserve(arena, out, size);
			if (result == 0)
				result = kerberos_encrypt(arena, out, size, data, kind, for_ticket_service == 0 ? k_use_service_request : k_use_ticket_request, key);
		}
	}
	return result;
}

// Codes the message that shows a ticket (AP-REQ), to the ticket service or to another one. `data` and `size` as in kerberos_encode; `ticket`
// and `option_bits` go into the message, the other parameters to kerberos_make_authenticator.
// @retail 0x3c4956
long __stdcall kerberos_encode_ticket_use(s_ticket_memory *arena, const char *name, const char *realm, const s_typed_bytes *key, dword sequence,
	const int64 *time, const s_kerberos_ticket *ticket, dword option_bits, const s_typed_bytes *checksum, long for_ticket_service, dword *size,
	byte **data)
{
	s_application_request message;
	s_kept kept;
	long result;
	long no_data = *data == 0;
	dword options;
	memset(&message, 0, sizeof(message));
	message.version = k_kerberos_version;
	message.type = KRB_AP_REQ;
	options = kerberos_swap_bytes(option_bits);
	message.options.length = 32;                  // bits
	message.options.data = (byte *)&options;
	message.ticket = *ticket;
	kept.data = 0;
	open_section(arena);
	result = kerberos_make_authenticator(arena, key, key->type, sequence, time, name, realm, checksum, (byte)for_ticket_service, &message.authenticator);
	if (result != 0)
		goto failed;
	result = kerberos_encode(arena, &message, k_type_ap_req, size, data);
	if (result != 0)
		goto failed;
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
	restore(arena, &kept);
	goto done;
failed:
	drop_section(arena);
done:
	return result;
}

// Builds the request for the ticket of the services (TGS-REQ); the ticket for users and console goes with it. `size` holds the room in
// `out`, then the size of the message, in bytes. Nonce and time are noted in the ticket, which has room for eight requests; the caller
// sends no more. As in the original the time up to which the ticket could be renewed is filled in but not sent, because nothing sets
// k_body_has_renewal.
// @retail 0x3c4ad8
long c_client::services_ticket_encode_request(s_ticket *console_ticket, byte *out, dword *size, s_services_ticket *ticket)
{
	long result;
	char name[16];
	s_ticket_memory arena;
	s_typed_bytes checksum;
	s_kerberos_request message;
	s_typed_bytes key;
	// one record only for the order on the stack (docs/STEERED.md)
	struct { dword options; s_typed_bytes_list item; dword size; byte *data; s_kerberos_ticket *decoded; } local;
	local.decoded = 0;
	open_arena(&arena, _alloca(k_large_arena_size), k_large_arena_size, out, *size);
	memset(&local.item, 0, sizeof(local.item));
	memset(&checksum, 0, sizeof(checksum));
	arena.client = this;
	memset(&message, 0, sizeof(message));
	memcpy(ticket->server_realm, console_ticket->server_realm, sizeof(ticket->server_realm));
	kerberos_time_from_system(&message.body.end, 0, &g_online_end_of_time);
	kerberos_time_from_system(&message.body.renewal, 0, &g_online_end_of_time);
	XNetRandom(&message.body.nonce, sizeof(message.body.nonce));
	message.body.encryptions = (s_int_list *)&g_online_known_encryptions;
	// the body. The name of one service stands for all: the first one, or with more than 12 the first short number, or the first long one if
	// that place is free; the full list is in k_item_wanted_services
	if (online_print(name, sizeof(name), "S%u", ticket->count <= k_short_list_count ? ticket->ids[0] : ticket->short_ids[0]
		? ticket->short_ids[0] : ticket->long_ids[0]) < 0)
		goto failed;
	if (kerberos_make_name(&arena, &message.body.server, k_name_service, "sg", name) != 0)
		goto failed;
	message.body.present[0] |= k_body_has_server;
	local.options = kerberos_swap_bytes(k_option_canonicalize);
	message.body.options.length = 32;             // bits
	message.body.options.data = (byte *)&local.options;
	message.body.realm = (char *)ticket->server_realm;
	key.type = k_rc4_hmac;
	key.data.length = k_key_size;
	key.data.data = console_ticket->key;
	// the item that is made first: the ticket for users and console, with the checksum of the body in the proof that goes with it
	open_section(&arena);
	result = kerberos_sum_request_body(&arena, &message.body, &checksum);
	if (FAILED(result))
		goto close;
	if (kerberos_decode(&arena, console_ticket->ticket, console_ticket->ticket_size, k_type_ticket, (void **)&local.decoded) != 0)
		goto not_built;
	kerberos_get_new_time(&ticket->request_times[ticket->request_count]);
	if (kerberos_encode_ticket_use(&arena, console_ticket->client_name, console_ticket->client_realm, &key, message.body.nonce,
		&ticket->request_times[ticket->request_count], local.decoded, 0, &checksum, 1, &local.item.value.data.length,
		&local.item.value.data.data) != 0)
		goto not_built;
	// KEEP, written out only for the compiler (docs/STEERED.md)
	s_kept kept;
	byte *copy;
	dword item_size;
	{
		size_t block = arena.spare_size >= local.item.value.data.length ? 0 : (size_t)_alloca(local.item.value.data.length);
		copy = (byte *)block;
	}
	item_size = local.item.value.data.length;
	if (copy == 0)
		copy = arena.spare;
	memcpy(copy, local.item.value.data.data, item_size);
	kept.to = &local.item.value.data.data;
	kept.size = item_size;
	kept.data = copy;
	close_section(&arena);
	restore(&arena, &kept);
	local.item.next = 0;
	local.item.value.type = k_item_ticket_request;
	message.present[0] |= k_request_has_items;
	message.preauthentication = &local.item;
	// the other items
	result = kerberos_add_wish(&arena, 0, &message.preauthentication);
	if (FAILED(result))
		goto done;
	result = kerberos_add_versions(&arena, &key, message.body.nonce, &message.preauthentication);
	if (FAILED(result))
		goto done;
	if (FAILED(kerberos_add_wanted_services(&arena, &key, console_ticket, message.body.nonce, ticket, &message.preauthentication)))
		goto failed;
	// the whole message
	local.size = *size;
	local.data = out;
	message.version = k_kerberos_version;
	message.type = KRB_TGS_REQ;
	if (kerberos_encode(&arena, &message, k_type_tgs_req, &local.size, &local.data) != 0)
		goto failed;
	*size = local.size;
	ticket->nonces[ticket->request_count] = message.body.nonce;
	ticket->request_count++;
	result = 0;
	goto done;
failed:
	result = k_not_built;
	goto done;
not_built:
	result = k_not_built;
close:
	close_section(&arena);
done:
	return result;
}

// Builds the message that shows the ticket to a service. `time` gets the time in it, by which service_decode_reply knows the answer. The
// caller's `data` go along in the place of a checksum. `size` holds the room in `out`, then the size of the message, in bytes.
// @retail 0x3c4e48
long c_client::service_encode_request(s_services_ticket *ticket, int64 *time, byte *data, dword data_size, byte *out, dword *size)
{
	long result = 0;
	s_kerberos_ticket *decoded = 0;
	s_ticket_memory arena;
	s_typed_bytes key;
	s_typed_bytes checksum;
	byte *place;
	open_arena(&arena, _alloca(k_arena_size), k_arena_size, out, *size);
	arena.client = this;
	kerberos_get_new_time(time);
	key.type = k_rc4_hmac;
	key.data.length = k_key_size;
	key.data.data = ticket->key;
	// the ticket is kept coded, but the message is built from its record
	if (kerberos_decode(&arena, ticket->ticket, ticket->ticket_size, k_type_ticket, (void **)&decoded) != 0)
	{
		result = k_not_built;
		goto done;
	}
	memset(&checksum, 0, sizeof(checksum));
	checksum.type = k_data_for_service;
	checksum.data.data = data;
	checksum.data.length = data_size;
	place = out;
	{
		dword message_size = *size;        // the room, then what the message takes
		if (kerberos_encode_ticket_use(&arena, ticket->client_name, ticket->client_realm, &key, 0, time, decoded, k_option_mutual, &checksum, 0,
			&message_size, &place) != 0)
			result = k_not_built;
		else
			*size = message_size;
	}
done:
	return result;
}
