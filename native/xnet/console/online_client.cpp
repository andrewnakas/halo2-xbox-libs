// Stands for the online library (src/xonline), as far as the network library calls it. That one gets its tickets from the online service; the tickets
// here are made up, and only the made-up servers of native/xnet/tests/online_service.py take them. The object is needed in any case, because its
// address is the proof with which a socket may talk without protection (k_option_plain in network_values.h).
//
// There is one key for each service, which the servers know, too. A ticket has the number of the console, the time at which it was made, and a signature
// over that time and the digest of the request that it goes with. The answer of a server has that time again, and the digest that its message must have.
#include "console.h"
#include "key_exchange.h"

// The class has no fields here, but call_setsockopt reads four bytes from the address of the object, so there must be so many.
static dword g_client_room;
c_client *g_client_object = (c_client *)&g_client_room;

struct s_ticket { dword console; s_block8 time; byte signature[k_digest_size]; };
struct s_ticket_answer { s_block8 time; byte digest[k_digest_size]; };

static s_service_session g_sessions[k_service_count];

// Returns the session with a service, which is made when it is asked for the first time.
s_service_session *c_client::network_get_session(dword service_id)
{
	if (service_id == 0 || service_id >= k_service_count)
		return 0;
	s_service_session *session = &g_sessions[service_id];
	if (session->ticket_size == 0)
	{
		for (long i = 0; i < k_key_size; i++)
			session->key[i] = (byte)(service_id * 16 + i);
		for (long i = 0; i < k_exchange_size; i++)
			session->private_number[i] = (byte)(service_id + i * 5 + g_setup.role * 77);
		XcModExp_36d206(session->public_number, g_exchange_base, session->private_number, g_exchange_prime, k_exchange_size / sizeof(dword));
		session->ticket_index = service_id;
		session->ticket_size = sizeof(s_ticket);
		session->user_bits = 1;
	}
	return session;
}

long c_client::network_make_request(dword service_id, void *time, void *digest, dword digest_size, void *out, dword *ticket_size)
{
	s_service_session *session = network_get_session(service_id);
	s_ticket *ticket = (s_ticket *)out;
	if (session == 0 || *ticket_size < sizeof(*ticket))
		return 0;
	KeQuerySystemTime((LARGE_INTEGER *)time);
	ticket->console = g_setup.role;
	memcpy(&ticket->time, time, sizeof(ticket->time));
	XcHMAC_2d6f96(session->key, k_key_size, time, sizeof(ticket->time), digest, digest_size, ticket->signature);
	*ticket_size = sizeof(*ticket);
	return 1;
}

long c_client::network_check_reply(dword, const void *times, dword count, void *digest, dword digest_size, const void *data, dword answer_size)
{
	const s_ticket_answer *answer = (const s_ticket_answer *)data;
	if (answer_size != sizeof(*answer) || digest_size != sizeof(answer->digest))
		return 0;
	for (dword i = 0; i < count; i++)
		if (memcmp((const s_block8 *)times + i, &answer->time, sizeof(answer->time)) == 0)
		{
			memcpy(digest, answer->digest, digest_size);
			return 1;
		}
	return 0;
}

// The made-up servers. The addresses are of a range that is reserved for examples (RFC 5737).
dword c_client::network_get_service_address(dword service_id)
{
	return service_id == k_service_presence ? k_first_server : service_id == k_service_probe ? k_second_server : 0;
}
