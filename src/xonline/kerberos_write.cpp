// Online library: the Kerberos messages of the logon as ASN.1 (DER): one function for each structure that is written. kerberos_encode
// (kerberos_requests.cpp) begins: it calls asn1_encode, which finds the function of a type k_type_.. in a table that kerberos_init_module
// (kerberos_read.cpp) enters; that one calls the functions of the members. The structures are in xonline_asn1.h.
// Each function returns 1, or 0 at the first failure, with the error in the encoder (ASN1_ERR_..). Tag 0 as an argument means the tag of
// the type itself. A function for a list or a member with a tag of its own is written out for each use, as in the original.
// @flags /O1 /Oi
#include "xonline_asn1.h"

// one member of a structure with its own tag around it; leaves the function with 0 if something is wrong
#define WRITE_FIELD(tag, call) \
	if (!asn1_begin_structure(to, tag, &item)) \
		return 0; \
	if (!(call)) \
		return 0; \
	if (!asn1_end_structure(to, item)) \
		return 0;

#define WRITE_STRING(tag, string) \
	length = lstrlenA(string); \
	WRITE_FIELD(tag, asn1_write_bytes(to, k_tag_general_string, length, string));

// the body of a writer that puts a tag of its own around a request
#define WRITE_WHOLE(own_tag) \
	dword mark; \
	if (!asn1_begin_structure(to, tag ? tag : own_tag, &mark)) \
		return 0; \
	if (!kerberos_write_request(to, 0, value)) \
		return 0; \
	if (!asn1_end_structure(to, mark)) \
		return 0; \
	return 1;

extern "C" int __stdcall lstrlenA(const char *);

// Writes bytes as an octet string of ASN.1. Returns what asn1_write_bytes does.
__forceinline long write_data(s_encoder *to, dword length, const void *data)
{
	return asn1_write_bytes(to, k_tag_octet_string, length, data);
}

// Writes bits as a bit string; `length` counts the bits.
__forceinline long write_flags(s_encoder *to, dword length, const void *data)
{
	return asn1_write_bits(to, k_tag_bit_string, length, data);
}

// Writes the list of numbers of an item of type 131 (k_item_wish).
// @retail 0x3bbd6c
static long __stdcall kerberos_write_item_131_list(s_encoder *to, dword tag, s_int_list **value)
{
	dword mark, list;
	if (!asn1_begin_structure(to, tag ? tag : CONTEXT(1), &mark))
		return 0;
	if (!asn1_begin_structure(to, k_tag_sequence, &list))
		return 0;
	for (s_int_list *entry = *value; entry != 0; entry = entry->next)
		if (!asn1_write_int(to, k_tag_integer, entry->value))
			return 0;
	if (!asn1_end_structure(to, list))
		return 0;
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes the list of the encryption types that a request allows (etype).
// @retail 0x3bbddf
static long __stdcall kerberos_write_encryption_types(s_encoder *to, dword tag, s_int_list **value)
{
	dword mark, list;
	if (!asn1_begin_structure(to, tag ? tag : CONTEXT(8), &mark))
		return 0;
	if (!asn1_begin_structure(to, k_tag_sequence, &list))
		return 0;
	for (s_int_list *entry = *value; entry != 0; entry = entry->next)
		if (!asn1_write_int(to, k_tag_integer, entry->value))
			return 0;
	if (!asn1_end_structure(to, list))
		return 0;
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes the contents of an item of type 131: a flag and, if it is there, a list of numbers.
// @retail 0x3bc8a6
long __stdcall kerberos_write_item_131(s_encoder *to, dword tag, s_item_131 *value)
{
	dword mark, item;
	if (!asn1_begin_structure(to, tag ? tag : k_tag_sequence, &mark))
		return 0;
	if (!asn1_begin_structure(to, CONTEXT(0), &item))
		return 0;
	if (!asn1_write_bool(to, k_tag_boolean, value->flag))
		return 0;
	if (!asn1_end_structure(to, item))
		return 0;
	if (value->present[0] & k_wish_has_list)
	{
		if (!kerberos_write_item_131_list(to, 0, &value->list))
			return 0;
	}
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes a number and bytes with the tags 0 and 1: a key, an address, a checksum or an authorization.
// @retail 0x3bd704
static long __stdcall kerberos_write_typed_bytes(s_encoder *to, dword tag, s_typed_bytes *value)
{
	dword mark, item;
	if (!asn1_begin_structure(to, tag ? tag : k_tag_sequence, &mark))
		return 0;
	WRITE_FIELD(CONTEXT(0), asn1_write_int(to, k_tag_integer, value->type));
	WRITE_FIELD(CONTEXT(1), write_data(to, value->data.length, value->data.data));
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes the parts of a principal's name.
// @retail 0x3bd79a
static long __stdcall kerberos_write_names(s_encoder *to, dword tag, s_string_list **value)
{
	dword mark, list;
	if (!asn1_begin_structure(to, tag ? tag : CONTEXT(1), &mark))
		return 0;
	if (!asn1_begin_structure(to, k_tag_sequence, &list))
		return 0;
	for (s_string_list *entry = *value; entry != 0; entry = entry->next)
	{
		dword length = lstrlenA(entry->value);
		if (!asn1_write_bytes(to, k_tag_general_string, length, entry->value))
			return 0;
	}
	if (!asn1_end_structure(to, list))
		return 0;
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes a list of numbers with bytes: addresses, authorizations, or the extensions of a ticket.
// @retail 0x3bd816
static long __stdcall kerberos_write_typed_bytes_list(s_encoder *to, dword tag, s_typed_bytes_list **value)
{
	dword mark;
	if (!asn1_begin_structure(to, tag ? tag : k_tag_sequence, &mark))
		return 0;
	for (s_typed_bytes_list *entry = *value; entry != 0; entry = entry->next)
		if (!kerberos_write_typed_bytes(to, 0, &entry->value))
			return 0;
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes the name of a user or service: its type and its parts.
// @retail 0x3bd868
static long __stdcall kerberos_write_principal(s_encoder *to, dword tag, s_principal *value)
{
	dword mark, item;
	if (!asn1_begin_structure(to, tag ? tag : k_tag_sequence, &mark))
		return 0;
	WRITE_FIELD(CONTEXT(0), asn1_write_int(to, k_tag_integer, value->type));
	if (!kerberos_write_names(to, 0, &value->names))
		return 0;
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes an item for the preauthentication (PA-DATA), with the tags 1 and 2.
// @retail 0x3bd8dd
static long __stdcall kerberos_write_item(s_encoder *to, dword tag, s_typed_bytes *value)
{
	dword mark, item;
	if (!asn1_begin_structure(to, tag ? tag : k_tag_sequence, &mark))
		return 0;
	WRITE_FIELD(CONTEXT(1), asn1_write_int(to, k_tag_integer, value->type));
	WRITE_FIELD(CONTEXT(2), write_data(to, value->data.length, value->data.data));
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes encrypted data (EncryptedData).
// @retail 0x3bd973
long __stdcall kerberos_write_encrypted(s_encoder *to, dword tag, s_encrypted *value)
{
	dword mark, item;
	if (!asn1_begin_structure(to, tag ? tag : k_tag_sequence, &mark))
		return 0;
	WRITE_FIELD(CONTEXT(0), asn1_write_int(to, k_tag_integer, value->type));
	if (value->present[0] & k_encrypted_has_version)
	{
		WRITE_FIELD(CONTEXT(1), asn1_write_int(to, k_tag_integer, value->version));
	}
	WRITE_FIELD(CONTEXT(2), write_data(to, value->data.length, value->data.data));
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes the time that is then enciphered and proves that the sender knows his key (PA-ENC-TS-ENC).
// @retail 0x3bda51
long __stdcall kerberos_write_time_stamp(s_encoder *to, dword tag, s_time_stamp *value)
{
	dword mark, item;
	if (!asn1_begin_structure(to, tag ? tag : k_tag_sequence, &mark))
		return 0;
	WRITE_FIELD(CONTEXT(0), asn1_write_time(to, k_tag_generalized_time, &value->time));
	if (value->present[0] & k_stamp_has_microseconds)
	{
		WRITE_FIELD(CONTEXT(1), asn1_write_int(to, k_tag_integer, value->microseconds));
	}
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes the list of items of a request.
// @retail 0x3bdaf6
static long __stdcall kerberos_write_items(s_encoder *to, dword tag, s_typed_bytes_list **value)
{
	dword mark, list;
	if (!asn1_begin_structure(to, tag ? tag : CONTEXT(3), &mark))
		return 0;
	if (!asn1_begin_structure(to, k_tag_sequence, &list))
		return 0;
	for (s_typed_bytes_list *entry = *value; entry != 0; entry = entry->next)
		if (!kerberos_write_item(to, 0, &entry->value))
			return 0;
	if (!asn1_end_structure(to, list))
		return 0;
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes a ticket (Ticket).
// @retail 0x3bdb6c
long __stdcall kerberos_write_ticket(s_encoder *to, dword tag, s_kerberos_ticket *value)
{
	dword mark, list, item, length;
	if (!asn1_begin_structure(to, tag ? tag : APPLICATION(1), &mark))
		return 0;
	if (!asn1_begin_structure(to, k_tag_sequence, &list))
		return 0;
	WRITE_FIELD(CONTEXT(0), asn1_write_int(to, k_tag_integer, value->version));
	WRITE_STRING(CONTEXT(1), value->realm);
	WRITE_FIELD(CONTEXT(2), kerberos_write_principal(to, 0, &value->server));
	WRITE_FIELD(CONTEXT(3), kerberos_write_encrypted(to, 0, &value->data));
	if (value->present[0] & k_ticket_has_extensions)
	{
		WRITE_FIELD(CONTEXT(4), kerberos_write_typed_bytes_list(to, 0, &value->extensions));
	}
	if (!asn1_end_structure(to, list))
		return 0;
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes an authenticator (Authenticator), before it is enciphered: who shows the ticket, and when.
// @retail 0x3bdcef
long __stdcall kerberos_write_authenticator(s_encoder *to, dword tag, s_authenticator *value)
{
	dword mark, list, item, length;
	if (!asn1_begin_structure(to, tag ? tag : APPLICATION(2), &mark))
		return 0;
	if (!asn1_begin_structure(to, k_tag_sequence, &list))
		return 0;
	WRITE_FIELD(CONTEXT(0), asn1_write_int(to, k_tag_integer, value->version));
	WRITE_STRING(CONTEXT(1), value->realm);
	WRITE_FIELD(CONTEXT(2), kerberos_write_principal(to, 0, &value->client));
	if (value->present[0] & k_authenticator_has_checksum)
	{
		WRITE_FIELD(CONTEXT(3), kerberos_write_typed_bytes(to, 0, &value->checksum));
	}
	WRITE_FIELD(CONTEXT(4), asn1_write_int(to, k_tag_integer, value->client_microseconds));
	WRITE_FIELD(CONTEXT(5), asn1_write_time(to, k_tag_generalized_time, &value->client_time));
	if (value->present[0] & k_authenticator_has_key)
	{
		WRITE_FIELD(CONTEXT(6), kerberos_write_typed_bytes(to, 0, &value->key));
	}
	if (value->present[0] & k_authenticator_has_sequence)
	{
		WRITE_FIELD(CONTEXT(7), asn1_write_unsigned(to, k_tag_integer, value->sequence));
	}
	if (value->present[0] & k_authenticator_has_authorization)
	{
		WRITE_FIELD(CONTEXT(8), kerberos_write_typed_bytes_list(to, 0, &value->authorization));
	}
	if (!asn1_end_structure(to, list))
		return 0;
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes the message that shows a ticket to a service (AP-REQ).
// @retail 0x3bdf6b
long __stdcall kerberos_write_application_request(s_encoder *to, dword tag, s_application_request *value)
{
	dword mark, list, item;
	if (!asn1_begin_structure(to, tag ? tag : APPLICATION(14), &mark))
		return 0;
	if (!asn1_begin_structure(to, k_tag_sequence, &list))
		return 0;
	WRITE_FIELD(CONTEXT(0), asn1_write_int(to, k_tag_integer, value->version));
	WRITE_FIELD(CONTEXT(1), asn1_write_int(to, k_tag_integer, value->type));
	WRITE_FIELD(CONTEXT(2), write_flags(to, value->options.length, value->options.data));
	WRITE_FIELD(CONTEXT(3), kerberos_write_ticket(to, 0, &value->ticket));
	WRITE_FIELD(CONTEXT(4), kerberos_write_encrypted(to, 0, &value->authenticator));
	if (!asn1_end_structure(to, list))
		return 0;
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes what the receiver of a forwarded ticket has to know about it (KrbCredInfo).
// @retail 0x3be0df
static long __stdcall kerberos_write_ticket_info(s_encoder *to, dword tag, s_ticket_info *value)
{
	dword mark, item, length;
	if (!asn1_begin_structure(to, tag ? tag : k_tag_sequence, &mark))
		return 0;
	WRITE_FIELD(CONTEXT(0), kerberos_write_typed_bytes(to, 0, &value->key));
	if (value->present[0] & k_info_has_realm)
	{
		WRITE_STRING(CONTEXT(1), value->realm);
	}
	if (value->present[0] & k_info_has_client)
	{
		WRITE_FIELD(CONTEXT(2), kerberos_write_principal(to, 0, &value->client));
	}
	if (value->present[0] & k_info_has_flags)
	{
		WRITE_FIELD(CONTEXT(3), write_flags(to, value->flags.length, value->flags.data));
	}
	if (value->present[0] & k_info_has_authenticated)
	{
		WRITE_FIELD(CONTEXT(4), asn1_write_time(to, k_tag_generalized_time, &value->authenticated));
	}
	if (value->present[0] & k_info_has_start)
	{
		WRITE_FIELD(CONTEXT(5), asn1_write_time(to, k_tag_generalized_time, &value->start));
	}
	if (value->present[0] & k_info_has_end)
	{
		WRITE_FIELD(CONTEXT(6), asn1_write_time(to, k_tag_generalized_time, &value->end));
	}
	if (value->present[0] & k_info_has_renewal)
	{
		WRITE_FIELD(CONTEXT(7), asn1_write_time(to, k_tag_generalized_time, &value->renewal));
	}
	if (value->present[0] & k_info_has_server_realm)
	{
		WRITE_STRING(CONTEXT(8), value->server_realm);
	}
	if (value->present[1] & k_info_has_server)
	{
		WRITE_FIELD(CONTEXT(9), kerberos_write_principal(to, 0, &value->server));
	}
	if (value->present[1] & k_info_has_addresses)
	{
		WRITE_FIELD(CONTEXT(10), kerberos_write_typed_bytes_list(to, 0, &value->addresses));
	}
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes a list of tickets that stands alone: the contents of an item with an earlier ticket.
// @retail 0x3be3d9
long __stdcall kerberos_write_ticket_list(s_encoder *to, dword tag, s_kerberos_ticket_list **value)
{
	dword mark;
	if (!asn1_begin_structure(to, tag ? tag : k_tag_sequence, &mark))
		return 0;
	for (s_kerberos_ticket_list *entry = *value; entry != 0; entry = entry->next)
		if (!kerberos_write_ticket(to, 0, &entry->value))
			return 0;
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes the list of what is said about forwarded tickets.
// @retail 0x3be431
static long __stdcall kerberos_write_ticket_infos(s_encoder *to, dword tag, s_ticket_info_list **value)
{
	dword mark, list;
	if (!asn1_begin_structure(to, tag ? tag : CONTEXT(0), &mark))
		return 0;
	if (!asn1_begin_structure(to, k_tag_sequence, &list))
		return 0;
	for (s_ticket_info_list *entry = *value; entry != 0; entry = entry->next)
		if (!kerberos_write_ticket_info(to, 0, &entry->value))
			return 0;
	if (!asn1_end_structure(to, list))
		return 0;
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes the tickets of a message that forwards them (tag 2).
// @retail 0x3be4a5
static long __stdcall kerberos_write_forwarded_tickets(s_encoder *to, dword tag, s_kerberos_ticket_list **value)
{
	dword mark, list;
	if (!asn1_begin_structure(to, tag ? tag : CONTEXT(2), &mark))
		return 0;
	if (!asn1_begin_structure(to, k_tag_sequence, &list))
		return 0;
	for (s_kerberos_ticket_list *entry = *value; entry != 0; entry = entry->next)
		if (!kerberos_write_ticket(to, 0, &entry->value))
			return 0;
	if (!asn1_end_structure(to, list))
		return 0;
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes the additional tickets of a request (tag 11).
// @retail 0x3be519
static long __stdcall kerberos_write_additional_tickets(s_encoder *to, dword tag, s_kerberos_ticket_list **value)
{
	dword mark, list;
	if (!asn1_begin_structure(to, tag ? tag : CONTEXT(11), &mark))
		return 0;
	if (!asn1_begin_structure(to, k_tag_sequence, &list))
		return 0;
	for (s_kerberos_ticket_list *entry = *value; entry != 0; entry = entry->next)
		if (!kerberos_write_ticket(to, 0, &entry->value))
			return 0;
	if (!asn1_end_structure(to, list))
		return 0;
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes the encrypted part of a message that forwards tickets, before it is enciphered (EncKrbCredPart).
// @retail 0x3be58d
long __stdcall kerberos_write_credentials_part(s_encoder *to, dword tag, s_credentials_part *value)
{
	dword mark, list, item;
	if (!asn1_begin_structure(to, tag ? tag : APPLICATION(29), &mark))
		return 0;
	if (!asn1_begin_structure(to, k_tag_sequence, &list))
		return 0;
	if (!kerberos_write_ticket_infos(to, 0, &value->tickets))
		return 0;
	if (value->present[0] & k_credentials_has_nonce)
	{
		WRITE_FIELD(CONTEXT(1), asn1_write_int(to, k_tag_integer, value->nonce));
	}
	if (value->present[0] & k_credentials_has_time)
	{
		WRITE_FIELD(CONTEXT(2), asn1_write_time(to, k_tag_generalized_time, &value->time));
	}
	if (value->present[0] & k_credentials_has_microseconds)
	{
		WRITE_FIELD(CONTEXT(3), asn1_write_int(to, k_tag_integer, value->microseconds));
	}
	if (value->present[0] & k_credentials_has_sender)
	{
		WRITE_FIELD(CONTEXT(4), kerberos_write_typed_bytes(to, 0, &value->sender));
	}
	if (value->present[0] & k_credentials_has_receiver)
	{
		WRITE_FIELD(CONTEXT(5), kerberos_write_typed_bytes(to, 0, &value->receiver));
	}
	if (!asn1_end_structure(to, list))
		return 0;
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes the body of a request (KDC-REQ-BODY): options, names, times, nonce, encryption types.
// @retail 0x3be72e
static long __stdcall kerberos_write_request_body_members(s_encoder *to, dword tag, s_kerberos_request_body *value)
{
	dword mark, item, length;
	if (!asn1_begin_structure(to, tag ? tag : k_tag_sequence, &mark))
		return 0;
	WRITE_FIELD(CONTEXT(0), write_flags(to, value->options.length, value->options.data));
	if (value->present[0] & k_body_has_client)
	{
		WRITE_FIELD(CONTEXT(1), kerberos_write_principal(to, 0, &value->client));
	}
	WRITE_STRING(CONTEXT(2), value->realm);
	if (value->present[0] & k_body_has_server)
	{
		WRITE_FIELD(CONTEXT(3), kerberos_write_principal(to, 0, &value->server));
	}
	if (value->present[0] & k_body_has_start)
	{
		WRITE_FIELD(CONTEXT(4), asn1_write_time(to, k_tag_generalized_time, &value->start));
	}
	WRITE_FIELD(CONTEXT(5), asn1_write_time(to, k_tag_generalized_time, &value->end));
	if (value->present[0] & k_body_has_renewal)
	{
		WRITE_FIELD(CONTEXT(6), asn1_write_time(to, k_tag_generalized_time, &value->renewal));
	}
	WRITE_FIELD(CONTEXT(7), asn1_write_int(to, k_tag_integer, value->nonce));
	if (!kerberos_write_encryption_types(to, 0, &value->encryptions))
		return 0;
	if (value->present[0] & k_body_has_addresses)
	{
		WRITE_FIELD(CONTEXT(9), kerberos_write_typed_bytes_list(to, 0, &value->addresses));
	}
	if (value->present[0] & k_body_has_authorization)
	{
		WRITE_FIELD(CONTEXT(10), kerberos_write_encrypted(to, 0, &value->authorization));
	}
	if (value->present[0] & k_body_has_tickets)
	{
		if (!kerberos_write_additional_tickets(to, 0, &value->tickets))
			return 0;
	}
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes a message that forwards tickets (KRB-CRED).
// @retail 0x3be9ed
long __stdcall kerberos_write_credentials(s_encoder *to, dword tag, s_credentials *value)
{
	dword mark, list, item;
	if (!asn1_begin_structure(to, tag ? tag : APPLICATION(22), &mark))
		return 0;
	if (!asn1_begin_structure(to, k_tag_sequence, &list))
		return 0;
	WRITE_FIELD(CONTEXT(0), asn1_write_int(to, k_tag_integer, value->version));
	WRITE_FIELD(CONTEXT(1), asn1_write_int(to, k_tag_integer, value->type));
	if (!kerberos_write_forwarded_tickets(to, 0, &value->tickets))
		return 0;
	WRITE_FIELD(CONTEXT(3), kerberos_write_encrypted(to, 0, &value->data));
	if (!asn1_end_structure(to, list))
		return 0;
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// Writes what the requests AS-REQ and TGS-REQ have in common, which is all but the outer tag (KDC-REQ).
// @retail 0x3beaf8
static long __stdcall kerberos_write_request(s_encoder *to, dword tag, s_kerberos_request *value)
{
	dword mark, item;
	if (!asn1_begin_structure(to, tag ? tag : k_tag_sequence, &mark))
		return 0;
	WRITE_FIELD(CONTEXT(1), asn1_write_int(to, k_tag_integer, value->version));
	WRITE_FIELD(CONTEXT(2), asn1_write_int(to, k_tag_integer, value->type));
	if (value->present[0] & k_request_has_items)
	{
		if (!kerberos_write_items(to, 0, &value->preauthentication))
			return 0;
	}
	WRITE_FIELD(CONTEXT(4), kerberos_write_request_body_members(to, 0, &value->body));
	if (!asn1_end_structure(to, mark))
		return 0;
	return 1;
}

// The body of a request as a message of its own; the caller makes the checksum of it.
// @retail 0x3bebd8
long __stdcall kerberos_write_request_body(s_encoder *to, dword tag, s_kerberos_request_body *value)
{
	if (!kerberos_write_request_body_members(to, tag, value))
		return 0;
	return 1;
}

// Writes the request for a logon (AS-REQ).
// @retail 0x3bebf2
long __stdcall kerberos_write_as_request(s_encoder *to, dword tag, s_kerberos_request *value)
{
	WRITE_WHOLE(APPLICATION(10))
}

// Writes the request for a ticket (TGS-REQ).
// @retail 0x3bec3c
long __stdcall kerberos_write_tgs_request(s_encoder *to, dword tag, s_kerberos_request *value)
{
	WRITE_WHOLE(APPLICATION(12))
}
