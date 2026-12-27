// Online library: tickets: the requests to the ticket services, and reading the answers. The first functions stand here because the
// compiler has to have seen their bodies for the requests.
// @flags /O1 /Oi
#include "xonline_asn1.h"

// Results; 0 = good
#define SERVER_ERROR 0xafff0000            // with the error code of the answer in the lower half

// Kerberos (RFC 1510 and 4757)
#define KERBEROS_VERSION 5
#define KRB_AS_REQ 10                      // types of messages
#define KRB_TGS_REQ 12
#define KRB_AP_REQ 14
#define KRB_AP_REP 15
#define NAME_SERVICE 2                     // kinds of names
#define NAME_ENTERPRISE 10
#define RC4_HMAC 23                        // the only kind of encryption that is used here
#define DATA_FOR_SERVICE -131              // stands in for the kind of a checksum or key: the data are for service or console
#define OPTION_CANONICALIZE 0x10000
#define OPTION_MUTUAL 0x20000000           // the service has to prove itself, too

// What a piece of encrypted data is for; goes into its key
#define USE_FIRST_REPLY 3
#define USE_TICKET_REQUEST 7               // an authenticator for the ticket service
#define USE_REPLY 8
#define USE_SERVICE_REQUEST 11             // an authenticator for any other service
#define USE_SERVICE_REPLY 12
#define USE_WANTED_SERVICES 0x4b1          // the rest is not part of Kerberos
#define USE_GRANTED_SERVICES 0x4b2
#define USE_ACCOUNT 0x4b3

// Items that go with a request or an answer (PA-DATA)
#define ITEM_TICKET_REQUEST 1              // the ticket that the request is built on, with an authenticator
#define ITEM_WANTED_SERVICES 0xc9
#define ITEM_GRANTED_SERVICES 0xca
#define ITEM_ACCOUNT 0xcb
#define ITEM_VERSIONS 0xce

// Which optional parts a record has (flags)
#define REQUEST_HAS_ITEMS 0x80
#define BODY_HAS_NAME 0x80
#define BODY_HAS_SERVICE 0x40
#define REPLY_HAS_ITEMS 0x80
#define ERROR_HAS_NONCE 8
#define ERROR_HAS_DATA 4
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
			struct { byte id; byte unknown_1; word port; dword result; } short_entries[12]; // 0x50
			s_granted long_entries[4]; // 0xb0
		};
	};
};

struct s_service_request          // 0x6c bytes: the wanted services, and for whom
{
	word version;
	word size;                    // 0x2
	dword library[2];             // 0x4: its version
	dword title_id;               // 0xc
	dword title_version;          // 0x10
	dword title_region;           // 0x14
	s_bytes user_ids[4];          // 0x18: numbers of 64 bits
	dword count;                  // 0x38
	dword ids[12];                // 0x3c
};

__forceinline int write_versions(char *out, dword title_id, dword title_version)
{
	return online_print(out, 0x80, "Xbox Version=%s Title=0x%08X TitleVersion=%d", "1.00.5849.12", title_id, title_version);
}

struct s_kept { dword unknown_0; byte *data; byte **to; dword size; }; // see KEEP and RESTORE

__forceinline void restore(s_ticket_memory *arena, s_kept *kept)
{
	if (kept->data != 0)
	{
		byte *memory = take(arena, ALIGNED(kept->size));
		*kept->to = memory;
		memcpy(memory, kept->data, kept->size);
	}
}

void __stdcall save_connection(long, long);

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

// Makes the key for the items of a single request, out of a key and the nonce of the request.
// @retail 0x3c2a0f
void __stdcall kerberos_make_nonce_key(s_ticket_memory *arena, const s_typed_bytes *key, dword nonce, void *digest)
{
	s_md5 context;
	byte signature_key[16];
	dword prefix = 0x402;
	kerberos_hmac_md5(key->data.data, key->data.length, "signaturekey", 13, 0, 0, signature_key);
	md5_start(&context);
	md5_add(&context, &prefix, 4);
	md5_add(&context, &nonce, 4);
	md5_finish(&context);
	kerberos_hmac_md5(signature_key, 16, context.digest, 16, 0, 0, digest);
}

// Adds the versions of library and title as a signed text.
// @retail 0x3c2c49
long __stdcall kerberos_add_versions(s_ticket_memory *arena, const s_typed_bytes *key, dword nonce, s_typed_bytes_list **list)
{
	long result = 0;
	s_typed_bytes_list *entry = (s_typed_bytes_list *)take(arena, sizeof(s_typed_bytes_list));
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

// Decrypts the encrypted part of a message with a key.
// @retail 0x3c3021
long __stdcall kerberos_decrypt(s_ticket_memory *arena, const s_encrypted *from, const s_typed_bytes *key, dword usage, dword *size, byte *out)
{
	long result = 0;
	if (kerberos_decrypt_bytes(key->data.data, key->data.length, usage, from->data.data, from->data.length, out, size) < 0)
		result = NOT_ACCEPTED;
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
			result = NOT_ACCEPTED;
		}
		else
			result = 0;
	}
	close_section(arena);
	return result;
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
		result = NOT_BUILT;
		goto done;
	}
	if (message->version != KERBEROS_VERSION || message->type != KRB_AP_REP)
		return NOT_ACCEPTED;
	{
		s_typed_bytes key;
		key.type = RC4_HMAC;
		key.data.length = 16;
		key.data.data = ticket->key;
		long error = kerberos_decrypt(&arena, &message->data, &key, USE_SERVICE_REPLY, &message->data.data.length, message->data.data.data);
		if (error != 0)
		{
			result = error == KRB_ERR_GENERIC ? NOT_BUILT : NOT_ACCEPTED;
			goto done;
		}
	}
	if (kerberos_decode(&arena, message->data.data.data, message->data.data.length, TYPE_AP_REP_PART, (void **)&receipt) != 0)
	{
		result = NOT_BUILT;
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
		result = NOT_ACCEPTED;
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
		result = NOT_BUILT;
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
			return NOT_BUILT;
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
	network_random_bytes(&request.body.nonce, 4);
	kerberos_time_from_system(&request.body.end, 0, &g_online_end_of_time);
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
	if (kerberos_make_name(&arena, &request.body.client, NAME_ENTERPRISE, name, 0) != 0)
		return NOT_BUILT;
	request.body.present[0] |= BODY_HAS_NAME;
	const char *realm = for_console != 0 ? "XBOX.COM" : account->realm;
	lstrcpynA(ticket->server_realm, realm, sizeof(ticket->server_realm));
	if (kerberos_make_name(&arena, &request.body.server, NAME_SERVICE, "krbtgt", realm) != 0)
		return NOT_BUILT;
	request.body.present[0] |= BODY_HAS_SERVICE;
	request.body.realm = (char *)account->realm;
	coded.length = *out_size;
	coded.data = out;
	request.version = KERBEROS_VERSION;
	request.type = KRB_AS_REQ;
	request.body.encryptions = (s_int_list *)g_online_known_encryptions;
	if (kerberos_encode(&arena, &request, TYPE_AS_REQ, &coded.length, &coded.data) != 0)
		return NOT_BUILT;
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
			result = NOT_ACCEPTED;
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
			result = NOT_ACCEPTED;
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
			network_read_system_time();
			save_connection(1, 0);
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
		if (kerberos_decrypt_and_decode(&arena, &reply->data, &key, TYPE_AS_REP_PART, (void **)&part) != 0)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		dword i;
		for (i = 0; i < ticket->request_count; i++)
			if (ticket->nonces[i] == part->nonce)
				break;
		if (i == ticket->request_count || part->key.type != RC4_HMAC || part->key.data.length != 16)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		memcpy(ticket->key, part->key.data.data, 16);
		if (kerberos_name_to_text(&reply->client, sizeof(ticket->client_name), ticket->client_name) != 0 || strlen(reply->realm) > 23)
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
			result = NOT_ACCEPTED;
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
			result = NOT_ACCEPTED;
			goto done;
		}
		if (error->error == KRB_AP_ERR_SKEW)
		{
			int64 time;
			kerberos_time_to_system(&time, &error->server_time, error->server_microseconds);
			kerberos_set_clock(time);
			network_read_system_time();
			save_connection(1, 0);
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
		if (kerberos_encode(&arena, &reply->ticket, TYPE_TICKET, &ticket->ticket_size, &coded) != 0)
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
		if (kerberos_decrypt_and_decode(&arena, &reply->data, &key, TYPE_TGS_REP_PART, (void **)&part) != 0)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		dword k;
		for (k = 0; k < ticket->request_count; k++)
			if (ticket->nonces[k] == part->nonce)
				break;
		if (k == ticket->request_count || part->key.type != RC4_HMAC || part->key.data.length != 16)
		{
			result = NOT_ACCEPTED;
			goto done;
		}
		memcpy(ticket->key, part->key.data.data, 16);
		if (kerberos_name_to_text(&reply->client, sizeof(ticket->client_name), ticket->client_name) != 0 || strlen(reply->realm) > 23)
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
	network_random_bytes(&message.body.nonce, 4);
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
		result = NOT_BUILT;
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
		result = NOT_BUILT;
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
			result = NOT_BUILT;
		else
			*size = left;
	}
done:
	return result;
}
