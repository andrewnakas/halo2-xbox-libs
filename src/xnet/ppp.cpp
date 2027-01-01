// A connection by PPP over Ethernet (RFC 2516 and 1661): the search for a server, the options of both sides, name and password.
// Begin with ppp_next_state for the way through the states (k_search_ppp_... in xnet.h) and with pppoe_receive for packets that
// come in. address_set_state in address.cpp calls the functions that send for each state, and address_timed_out goes on when no
// answer comes.
// @flags /O1 /Oi /Ob1
#include "xnet.h"
#include "layout_checks.h"

extern "C" unsigned int __cdecl strlen(const char *);
#pragma intrinsic(strlen)

// Numbers of PPP (RFC 1661, 1332, 1334, 1994) and of PPP over Ethernet (RFC 2516). Words are in network order.
enum
{
	k_pppoe_offer = 7,            // s_pppoe_message::code: the answer of a server to a search
	k_pppoe_search = 9,
	k_pppoe_request = 0x19,       // asks for a session
	k_pppoe_session = 0x65,       // the answer: here it is
	k_pppoe_end = 0xa7,           // of a session
	k_tag_end = 0,                // s_tag::type
	k_tag_service = 0x101,
	k_tag_server_name = 0x201,
	k_tag_number = 0x301,         // comes back as we have sent it
	k_tag_cookie = 0x401,         // the server wants this and the next one back
	k_tag_relay = 0x1001,

	k_ppp_lcp = 0x21c0,           // s_pppoe_message::protocol, with k_ppp_ip_packet: options of the link
	k_ppp_ipcp = 0x2180,          // options of the addresses
	k_ppp_pap = 0x23c0,           // the password as it is
	k_ppp_chap = 0x23c2,          // a digest of the password

	k_ppp_configure_request = 1,  // s_ppp_control::code, for options: one side tells what it wants
	k_ppp_configure_ack = 2,      // the other one agrees
	k_ppp_configure_nak = 3,      // it wants other values
	k_ppp_configure_reject = 4,   // it does not know these options
	k_ppp_terminate_request = 5,
	k_ppp_code_reject = 7,
	k_ppp_protocol_reject = 8,
	k_ppp_echo_request = 9,
	k_ppp_echo_reply = 0xa,
	k_ppp_discard_request = 0xb,
	k_pap_request = 1,
	k_pap_ack = 2,
	k_pap_nak = 3,
	k_chap_challenge = 1,
	k_chap_response = 2,
	k_chap_success = 3,
	k_chap_failure = 4,

	k_lcp_size = 1,               // options of the link: the largest packet that a side takes
	k_lcp_authentication = 3,     // how the other side has to prove who it is
	k_lcp_magic = 5,              // a random number; if it comes back, the line leads to ourselves
	k_chap_md5 = 5,               // the digest
	k_ipcp_address = 3,
	k_ipcp_name_server_1 = 0x81,
	k_ipcp_name_server_2 = 0x83,

	k_ppp_packet_size = 1492,     // the largest packet: the 1500 bytes of Ethernet less k_ppp_head_size
	k_ppp_options_room = 0x1c,    // for the options that we send
	k_ppp_control_size = 4,       // of s_ppp_control without its data
	k_option_head_size = 2,       // of an option: its type and its size
};

enum                              // what ppp_handle_option returns
{
	k_option_bad = 0,
	k_option_unknown = 1,
	k_option_change = 2,          // we want another value
	k_option_good = 3,
};

// An option of a message is a row of bytes: its type, its size, and the value. The size counts all of them:
enum
{
	k_option_size_word = 4,       // the value is a word
	k_option_size_chap = 5,       // k_lcp_authentication with k_ppp_chap: a word and the kind of the digest
	k_option_size_dword = 6,      // a number or an address
};

struct s_tag { word type; word size; };   // k_tag_...: a part of a message of the search; the content follows
CHECK_SIZE(s_tag, 0x4);

struct s_discovery_packet { s_ethernet_header ethernet; s_pppoe_message message; };
CHECK_SIZE(s_discovery_packet, 0x17);

struct s_ppp_control              // a message about options, or about name and password
{
	byte code;
	byte id;                      // 0x1
	word size;                    // 0x2
	byte data[1];                 // 0x4
};
CHECK_SIZE(s_ppp_control, 0x6);

// Returns true for the options of the addresses that we ask for: our own and those of two name servers.
__forceinline long is_address(byte type)
{
	return type == k_ipcp_address || type == k_ipcp_name_server_1 || type == k_ipcp_name_server_2;
}

// Adds an option of six bytes and returns the end of it.
__forceinline byte *add_option(byte *out, byte type, const void *value)
{
	out[0] = type;
	out[1] = k_option_size_dword;
	*(dword *)(out + k_option_head_size) = *(const dword *)value;
	return out + out[1];
}

// Each type for a session is the next one after the type for the search that belongs to it (0x8863 and 0x8864, 0x3c12 and
// 0x3c13).
__forceinline word session_type(word search_type) { return _byteswap_ushort(_byteswap_ushort(search_type) + 1); }
__forceinline word search_type(word session_type) { return _byteswap_ushort(_byteswap_ushort(session_type) - 1); }

// Takes the next part off the bytes that are left, and gives its content. False if the bytes do not hold all of it.
__forceinline bool read_tag(const s_tag *tag, dword &left, dword &tag_size, const char *&content)
{
	if (left < sizeof(s_tag))
		return false;
	left -= sizeof(s_tag);
	content = (const char *)(tag + 1);
	tag_size = _byteswap_ushort(tag->size);
	if (tag_size > left)
		return false;
	left -= tag_size;
	return true;
}

// Takes over all options of a message that has been checked. `option` and `left` are only room for the loop.
__forceinline void apply_options(c_stack *stack, s_ppp_control *message, dword size, word protocol, byte *&option, dword &left)
{
	option = message->data;
	left = size - k_ppp_control_size;
	while (left > 0)
	{
		byte option_size = option[1];
		stack->ppp_handle_option(option, protocol, message->code, 0, 1);
		option += option_size;
		left -= option_size;
	}
}

// Keeps the parts of an offer that have to be in our answer (pppoe_send_discovery): the service and, unless they are 0, what
// the server wants back. False if there is no memory.
__forceinline bool keep_parts(c_stack *stack, const s_tag *service, const s_tag *cookie, const s_tag *relay)
{
	dword service_size = _byteswap_ushort(service->size) + sizeof(s_tag);
	dword cookie_size = cookie != 0 ? _byteswap_ushort(cookie->size) + sizeof(s_tag) : 0;
	dword relay_size = relay != 0 ? _byteswap_ushort(relay->size) + sizeof(s_tag) : 0;
	dword parts_size = service_size + cookie_size + relay_size;
	stack->heap_free(stack->ppp_offers);
	stack->ppp_offers = (s_ppp_offers *)stack->heap_allocate(k_ppp_offers_head_size + parts_size, k_ppp_offers_tag);
	if (stack->ppp_offers == 0)
		return false;
	stack->ppp_offers->count = parts_size;
	if (service_size > 0)
		memcpy(stack->ppp_offers->parts, service, service_size);
	if (cookie_size > 0)
		memcpy(stack->ppp_offers->parts + service_size, cookie, cookie_size);
	if (relay_size > 0)
		memcpy(stack->ppp_offers->parts + cookie_size + service_size, relay, relay_size);
	return true;
}

// Prepares the next step of a PPP connection and goes to it: the options of the link, the password, the options of the addresses,
// the end. The step for the password is left out if the server wants none. Without an address at the end the search has failed.
// @retail 0x3da86a
void c_stack::ppp_next_state(byte state)
{
	// the options of the link
	if (state == k_search_ppp_link)
	{
		ppp_id = ppp_next_id++;
		ppp_link = k_ppp_asked;
		ppp_receive_size = k_ppp_packet_size;
		ppp_magic = ppp_magic != 0 ? ppp_magic : random_dword();
		ppp_option_flags &= ~(k_ppp_without_magic | k_ppp_without_size | k_ppp_wants_plain | k_ppp_wants_digest);
		ppp_logon = k_ppp_logon_not_yet;
		link_state = PPP_PHASE(link_state, k_ppp_phase_link);
	}
	// the password, or straight on to the addresses
	if (state == k_search_ppp_password)
	{
		if (!(ppp_option_flags & (k_ppp_wants_plain | k_ppp_wants_digest)))
		{
			ppp_logon = k_ppp_logon_none;
			state = k_search_ppp_address;
		}
		else
		{
			ppp_logon = ppp_option_flags & k_ppp_wants_plain ? k_ppp_logon_plain : k_ppp_logon_digest;
			link_state = PPP_PHASE(link_state, k_ppp_phase_password) | (ppp_option_flags & k_ppp_wants_plain ? k_ppp_password_plain : k_ppp_password_digest);
		}
	}
	// the options of the addresses
	if (state == k_search_ppp_address)
	{
		ppp_id = ppp_next_id++;
		ppp_ip = k_ppp_asked;
		link_state = PPP_PHASE(link_state, k_ppp_phase_address);
		if (state_flags & k_search_own_name_servers)
			ppp_option_flags |= k_ppp_without_name_servers;
	}
	// the end: what was found
	if (state == k_search_ppp_ready)
	{
		if (new_address.value == 0)
		{
			link_state |= k_link_failed | k_ppp_no_address;
			state = k_search_off;
		}
		if (new_name_servers[0].value == 0)
		{
			new_name_servers[0] = new_name_servers[1];
			new_name_servers[1].value = 0;
		}
		if (new_name_servers[0].value == 0)
			link_state |= k_ppp_no_name_server;
	}
	address_set_state(state, 0);
}

// Sends the message that looks for a PPP server, or asks the chosen one for a session (k_search_ppp_session).
// A failed allocation stops the loop. The timer retries only while the state has tries left.
// @retail 0x3d9d1a
void c_stack::pppoe_send_discovery()
{
	long search = search_state == k_search_ppp_server;
	dword service_size = strlen(ppp_service);
	dword size = (search ? sizeof(s_tag) + service_size : ppp_offers->count) + sizeof(s_tag) + sizeof(transaction);
	// A repeated search tries the alternate type first, then the usual type unless k_search_other_types selects the alternate again.
	for (long count = search && state_repeats > 0 ? 2 : 1; count != 0; count--)
	{
		s_packet *packet = packet_allocate(k_pppoe_tag, k_packet_has_ethernet | k_packet_from_heap, size + k_pppoe_head_size, 0, 0, 0);
		if (packet == 0)
			break;
		s_discovery_packet *out = (s_discovery_packet *)packet->ethernet_header();
		s_tag *tag = (s_tag *)&out->message.protocol;
		if (search)
			MAC_SET_EVERYBODY(out->ethernet.destination);
		else
			out->ethernet.destination = ppp_mac;
		out->ethernet.source = mac;
		out->ethernet.type = (state_flags & k_search_other_types) || count == 2 ? k_ethernet_pppoe_discovery_2 : k_ethernet_pppoe_discovery;
		out->message.code = search ? k_pppoe_search : k_pppoe_request;
		out->message.session = 0;
		out->message.version = k_pppoe_version;
		out->message.size = _byteswap_ushort((word)size);
		if (search)
		{
			tag->type = k_tag_service;
			tag->size = _byteswap_ushort((word)service_size);
			memcpy(tag + 1, ppp_service, service_size);
			tag = (s_tag *)((byte *)(tag + 1) + service_size);
		}
		else
		{
			memcpy(tag, ppp_offers->parts, ppp_offers->count);
			tag = (s_tag *)((byte *)tag + ppp_offers->count);
		}
		tag->type = k_tag_number;
		tag->size = _byteswap_ushort(sizeof(transaction));
		*(dword *)(tag + 1) = transaction;
		output_add(packet, 0);
		link_state |= search ? k_pppoe_search_sent : k_pppoe_request_sent;
	}
}

// Takes a packet of a session: an IP packet, which counts only once the connection stands, or a control message about options or the
// password. If it is of another kind, the server hears that we do not know that. A session that is not ours is ended.
__forceinline void receive_in_session(c_stack *stack, s_packet *packet, const s_ethernet_header *ethernet, s_pppoe_message *message, dword type,
	dword size)
{
	if (message->code != k_pppoe_session_data || size < k_ppp_head_size)
		return;
	if (stack->ppp_session == 0)    // we have no session
	{
		stack->ppp_end_session(&ethernet->source, (word)type, message->session);
		return;
	}
	if (memcmp(&ethernet->source, &stack->ppp_mac, sizeof(stack->ppp_mac)) != 0)    // from another server
	{
		stack->ppp_end_session(&ethernet->source, (word)type, message->session);
		return;
	}
	if (stack->ppp_type != (word)type)    // with the other pair of types
	{
		stack->ppp_end_session(&ethernet->source, (word)type, message->session);
		return;
	}
	if (stack->ppp_session != message->session)    // from this server, but of another session
	{
		stack->ppp_end_session(&ethernet->source, (word)type, message->session);
		return;
	}

	stack->ppp_receive_time = stack->time;
	packet->flags |= k_packet_ppp;
	packet->size = (word)(size - k_ppp_head_size);
	packet->data = message->data;
	if (message->protocol == k_ppp_ip_packet)
	{
		if (stack->search_state == k_search_ppp_ready)
		{
			packet->flags = (packet->flags & ~k_packet_type) | k_packet_ip;
			stack->ip_receive_packet(packet);
		}
	}
	else if (message->protocol == k_ppp_lcp || message->protocol == k_ppp_ipcp)
		stack->ppp_receive_options(packet, message->protocol);
	else if (message->protocol == k_ppp_pap || message->protocol == k_ppp_chap)
		stack->ppp_receive_password(packet, message->protocol);
	else if (stack->ppp_link == k_ppp_both_stand)
		stack->ppp_send_message(k_ppp_lcp, k_ppp_protocol_reject, stack->ppp_next_id++, &message->protocol, sizeof(message->protocol), packet->data,
			packet->size, 0, 0, 0, 0, 0, 0, 0);
}

// Keeps an offer for the program, once for each server: one whose name has the same first half as one of the list (same_name_first_half)
// counts as known. The loop reads the message again from `first` until the service list fills or the tags end. `left` and
// `tag_size` are only room for the loop. When the offer list is full, the search ends.
__forceinline void keep_offer(c_stack *stack, const char *text, dword text_size, s_tag *first, dword total, dword &left, dword &tag_size)
{
	s_ppp_offer *offer = stack->ppp_offers->offers;
	for (dword count = stack->ppp_offers->count; count > 0; count--, offer++)
		if (stack->same_name_first_half(text, text_size, offer->name, strlen(offer->name)))
			return;
	memcpy(offer->name, text, text_size > sizeof(offer->name) - 1 ? sizeof(offer->name) - 1 : text_size);
	s_tag *part = first;
	left = total;
	while (left > 0)
	{
		const char *content;
		if (!read_tag(part, left, tag_size, content))
			break;
		if (part->type == k_tag_end)
			break;
		if (part->type == k_tag_service)
		{
			offer->services[offer->service_count] = offer->service_names[offer->service_count];
			memcpy(offer->services[offer->service_count], content, tag_size > sizeof(offer->service_names[0]) - 1
				? sizeof(offer->service_names[0]) - 1 : tag_size);
			if (++offer->service_count == sizeof(offer->services) / sizeof(offer->services[0]))
				break;
		}
		part = (s_tag *)((byte *)(part + 1) + tag_size);
	}
	dword offer_count = stack->ppp_offers->count + 1;
	stack->ppp_offers->count = offer_count;
	if (offer_count == stack->parameters.max_ppp_offers)
		stack->address_set_state(k_search_off, 0);
}

// Begins the session that the server has given us: keeps its number, frees the parts of the offer, and goes on with the options of the link.
__forceinline void begin_session(c_stack *stack, const s_pppoe_message *message)
{
	stack->ppp_session = message->session;
	stack->ppp_type = stack->state_flags & k_search_other_types ? k_ethernet_pppoe_session_2 : k_ethernet_pppoe_session;
	stack->state_flags |= k_search_has_news;
	if (stack->logon_event != 0)
		KeSetEvent((KEVENT *)stack->logon_event, 1, 0);
	stack->heap_free(stack->ppp_offers);
	stack->ppp_offers = 0;
	stack->ppp_next_state(k_search_ppp_link);
}

// Takes a packet of PPP over Ethernet. In the search: the offer of a server, which is kept for the program or answered at once;
// the session that it gives us; or the end of the session. In a session: an IP packet, or a control message about options or the
// password. What does not fit the state is ignored, as is an offer if there is no memory to answer it; an offer or a session that
// is damaged leaves its bit in link_state (k_pppoe_...). The steps: is it a good answer to our question; its parts; an offer: is it
// what the settings want, then keep_offer for the program, or keep_parts to take it; begin_session; and receive_in_session, which has
// the packets of an established session.
// @retail 0x3dbf00
void c_stack::pppoe_receive(s_packet *packet, dword type)
{
	if (search_state < k_search_ppp || (packet->flags & k_packet_broadcast))
		return;
	s_ethernet_header *ethernet = (s_ethernet_header *)packet->ethernet_header();
	s_pppoe_message *message = (s_pppoe_message *)packet->data;
	dword size = packet->size;
	if (type != k_ethernet_pppoe_session && type != k_ethernet_pppoe_session_2)
	{
		if (message->code == k_pppoe_offer || message->code == k_pppoe_session)
		{
			// an answer to our question: it must fit the state, and only a session has a number
			long is_offer = message->code == k_pppoe_offer;
			if ((is_offer && search_state != k_search_ppp_server) || (!is_offer && search_state != k_search_ppp_session))
				return;
			if (is_offer && ppp_old_session != 0 && memcmp(&ppp_old_mac, &ethernet->source, sizeof(ppp_old_mac)) == 0)
			{
				// this is the server of our last session, which it may still have: ends it, once
				ppp_end_session(&ethernet->source, session_type((word)type), ppp_old_session);
				ppp_old_session = 0;
			}
			link_state |= is_offer ? k_pppoe_got_offer : k_pppoe_got_session;
			if ((message->code == k_pppoe_offer && message->session != 0) || (message->code == k_pppoe_session && message->session == 0))
			{
				link_state |= k_pppoe_bad_session;
				return;
			}

			// the parts of the message: our number, and of an offer its name, the service that we want, and what the server wants back.
			// `service` stays 0 if the settings name one and the server offers none that same_name_first_half takes for it; without a name
			// in the settings any will do
			s_tag *name = 0;
			s_tag *service = 0;
			s_tag *number = 0;
			s_tag *cookie = 0;
			s_tag *relay = 0;
			s_tag *first = (s_tag *)&message->protocol;
			s_tag *tag = first;
			dword total = size - k_pppoe_head_size;
			dword left = size - k_pppoe_head_size;
			dword tag_size;
			dword wanted_size = strlen(ppp_service);
			// Read tags until the end marker or the last byte. Reject the message if a tag fails.
			while (left > 0)
			{
				const char *content;
				if (!read_tag(tag, left, tag_size, content))
				{
					link_state |= k_pppoe_bad_message;
					return;
				}
				if (tag->type == k_tag_end)
					break;
				if (tag->type == k_tag_number)
				{
					if (tag_size != sizeof(transaction))
					{
						link_state |= k_pppoe_bad_message;
						return;
					}
					if (number == 0)
						number = tag;
				}
				else if (is_offer)
				{
					if (tag->type == k_tag_service)
					{
						if ((wanted_size == 0 && (service == 0 || _byteswap_ushort(service->size) == 0))
							|| (wanted_size != 0 && same_name_first_half(ppp_service, wanted_size, content, tag_size)))
							service = tag;
					}
					else if (tag->type == k_tag_server_name)
					{
						if (name == 0)
							name = tag;
					}
					else if (tag->type == k_tag_cookie)
					{
						if (cookie == 0)
							cookie = tag;
					}
					else if (tag->type == k_tag_relay)
					{
						if (relay == 0)
							relay = tag;
					}
				}
				tag = (s_tag *)((byte *)(tag + 1) + tag_size);
			}
			// Match the transaction before considering the server and service in an offer.
			if (number == 0)
			{
				link_state |= k_pppoe_no_number;
				return;
			}
			if (*(dword *)(number + 1) != transaction)
				return;

			if (is_offer)
			{
				if (service == 0)
				{
					link_state |= k_pppoe_other_service;
					return;
				}
				if (name == 0)
				{
					link_state |= k_pppoe_no_server_name;
					return;
				}
				const char *text = (const char *)(name + 1);
				dword text_size = _byteswap_ushort(name->size);
				dword own_size = strlen(ppp_server_name);
				if (own_size != 0 && !same_name_first_half(ppp_server_name, own_size, text, text_size))
				{
					link_state |= k_pppoe_other_server;
					return;
				}
				// A search for several servers saves the offer without starting a session.
				if (state_flags & k_search_collects_servers)
				{
					keep_offer(this, text, text_size, first, total, left, tag_size);
					return;
				}

				// takes this server
				if (!keep_parts(this, service, cookie, relay))
					return;
				ppp_mac = ethernet->source;
				address_set_state(k_search_ppp_session, 0);
				return;
			}

			// A session confirmation starts the link. Offers returned above.
			begin_session(this, message);
			return;
		}
		if (message->code == k_pppoe_end && ppp_session != 0 && ppp_session == message->session)
			address_failed(k_link_failed | k_ppp_session_ended);
		return;
	}

	receive_in_session(this, packet, ethernet, message, type, size);
}

// Tells a server that a session has ended. Without memory nothing is sent.
// @retail 0x3d9ecf
void c_stack::pppoe_send_end(const s_mac *to, word type, word session)
{
	s_packet *packet = packet_allocate(k_pppoe_tag, k_packet_has_ethernet | k_packet_from_heap, k_pppoe_head_size, 0, 0, 0);
	if (packet != 0)
	{
		s_ethernet_header *ethernet = (s_ethernet_header *)packet->ethernet_header();
		s_pppoe_message *data = (s_pppoe_message *)(ethernet + 1);
		ethernet->destination = *to;
		ethernet->source = mac;
		ethernet->type = type;
		data->session = session;
		data->size = 0;
		data->version = k_pppoe_version;
		data->code = k_pppoe_end;
		output_add(packet, 0);
	}
}

// Ends a session: the current one if `to` is 0, or one that a server believes to have with us. Does nothing if there is none.
// @retail 0x3da37f
void c_stack::ppp_end_session(const s_mac *to, word type, word session)
{
	if (to == 0)
	{
		to = &ppp_mac;
		type = ppp_type;
		session = ppp_session;
		ppp_session = 0;
	}
	if (session != 0)
	{
		ppp_send_message(k_ppp_lcp, k_ppp_terminate_request, ppp_next_id++, 0, 0, 0, 0, 0, 0, 0, 0, to, type, session);
		pppoe_send_end(to, search_type(type), session);
	}
}

// Sends a PPP control message whose data is `a` to `d`, one after the other. It goes to the server of the session if `to` is 0.
// Without memory nothing is sent.
// @retail 0x3da1ad
void c_stack::ppp_send_message(word protocol, byte code, byte id, const void *a, dword a_size, const void *b, dword b_size,
	const void *c, dword c_size, const void *d, dword d_size, const s_mac *to, word type, word session)
{
	if (to == 0)
	{
		to = &ppp_mac;
		type = ppp_type;
		session = ppp_session;
	}
	s_packet *packet = packet_allocate(k_ppp_control_tag, k_packet_ppp | k_packet_from_heap, a_size + b_size + c_size + d_size + k_ppp_control_size, 0, 0, 0);
	if (packet != 0)
	{
		s_ethernet_header *ethernet = (s_ethernet_header *)packet->ethernet_header();
		s_pppoe_message *data = (s_pppoe_message *)(ethernet + 1);
		s_ppp_control *message = (s_ppp_control *)data->data;
		ethernet->destination = *to;
		ethernet->source = mac;
		ethernet->type = type;
		data->session = session;
		data->version = k_pppoe_version;
		data->code = k_pppoe_session_data;
		data->size = _byteswap_ushort(packet->size + sizeof(data->protocol));
		data->protocol = protocol;
		message->code = code;
		message->id = id;
		message->size = _byteswap_ushort(packet->size);
		byte *out = message->data;
		if (a_size > 0)
		{
			memcpy(out, a, a_size);
			out += a_size;
		}
		if (b_size > 0)
		{
			memcpy(out, b, b_size);
			out += b_size;
		}
		if (c_size > 0)
		{
			memcpy(out, c, c_size);
			out += c_size;
		}
		if (d_size > 0)
			memcpy(out, d, d_size);
		output_add(packet, 0);
	}
}

// Asks the server for the options that we want, of the link or of the addresses by the state, without those that it has refused.
// Without memory nothing is sent. address_timed_out asks again if there are tries left.
// @retail 0x3da404
void c_stack::ppp_send_options()
{
	byte options[k_ppp_options_room];
	byte *out = options;
	word protocol;
	if (search_state == k_search_ppp_link)
	{
		if (!(ppp_option_flags & k_ppp_without_size))
		{
			out[0] = k_lcp_size;
			out[1] = k_option_size_word;
			*(word *)(out + k_option_head_size) = _byteswap_ushort(ppp_receive_size);
			out += out[1];
		}
		if (!(ppp_option_flags & k_ppp_without_magic))
			out = add_option(out, k_lcp_magic, &ppp_magic);
		protocol = k_ppp_lcp;
	}
	else
	{
		if (!(ppp_option_flags & k_ppp_without_address))
			out = add_option(out, k_ipcp_address, &new_address);
		if (!(ppp_option_flags & k_ppp_without_name_server_1))
			out = add_option(out, k_ipcp_name_server_1, &new_name_servers[0]);
		if (!(ppp_option_flags & k_ppp_without_name_server_2))
			out = add_option(out, k_ipcp_name_server_2, &new_name_servers[1]);
		protocol = k_ppp_ipcp;
	}
	link_state |= k_ppp_options_sent;
	ppp_send_message(protocol, k_ppp_configure_request, ppp_id, options, out - options, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

// Looks at one option of a message and tells what it is: damaged, unknown, one that we want to have another value, or good
// (k_option_...). `code` is that of the message: in a request the option belongs to the server, in an answer it is one of ours.
// There are three ways to call this. Only to check: `answer` and `apply` are 0. To take a good value over: `apply` is 1 and
// `answer` 0. To write an answer to a request: `answer` leads to the place for the next option in it; if the server's value will
// not do, the one that we want is put there and the place moves on, and nothing is taken over.
// @retail 0x3d9f44
long c_stack::ppp_handle_option(const byte *option, word protocol, byte code, byte **answer, long apply)
{
	byte size = option[1];
	byte type = option[0];
	long of_link = protocol == k_ppp_lcp;
	byte *out = answer != 0 ? *answer : 0;
	if (of_link)
	{
		// of the link: the size of a packet, a random number (magic), how one proves who one is
		if (type == k_lcp_size)
		{
			if (size != k_option_size_word)
				return k_option_bad;
			word value = _byteswap_ushort(*(word *)(option + k_option_head_size));
			if (code == k_ppp_configure_request)
			{
				if (apply && out == 0)
					ppp_send_size = value;
			}
			else if (apply && code != k_ppp_configure_ack)
			{
				if (code != k_ppp_configure_reject && value <= k_ppp_packet_size)
					ppp_receive_size = value;
				else
					ppp_option_flags |= k_ppp_without_size;
			}
			return k_option_good;
		}
		else if (type == k_lcp_magic)
		{
			if (size != k_option_size_dword)
				return k_option_bad;
			dword magic = *(dword *)(option + k_option_head_size);
			if (code == k_ppp_configure_request)
			{
				// if the number is ours, it may be our own message that has come back: the answer then asks for another number
				if (magic != ppp_magic)
				{
					if (apply && out == 0)
						ppp_remote_magic = magic;
				}
				else
				{
					if (out != 0)
					{
						out[0] = k_lcp_magic;
						out[1] = k_option_size_dword;
						*(dword *)(out + k_option_head_size) = ~magic;
						*answer = out + k_option_size_dword;
					}
					return k_option_change;
				}
			}
			else if (apply && code != k_ppp_configure_ack)
			{
				// the other side does not know the option, or wants another number from us
				if (code == k_ppp_configure_reject)
					ppp_option_flags |= k_ppp_without_magic;
				else
					ppp_magic = random_dword();
			}
			return k_option_good;
		}
		else if (code == k_ppp_configure_request && type == k_lcp_authentication)
		{
			if (size < k_option_size_word)
				return k_option_bad;
			word method = *(word *)(option + k_option_head_size);
			long plain = size == k_option_size_word && method == k_ppp_pap;
			long digest = size == k_option_size_chap && method == k_ppp_chap && option[4] == k_chap_md5;
			if (plain || digest)
			{
				// adds this way to those that the server has wanted before, and clears all other flags: options that it has refused
				// can be asked for again
				if (apply && out == 0)
					ppp_option_flags = (digest ? k_ppp_wants_digest : 0) | (plain ? k_ppp_wants_plain
						: 0) | (ppp_option_flags & (k_ppp_wants_plain | k_ppp_wants_digest));
				return k_option_good;
			}
			else
			{
				if (out != 0)
				{
					out[0] = k_lcp_authentication;
					out[1] = k_option_size_chap;
					*(word *)(out + k_option_head_size) = k_ppp_chap;
					out[4] = k_chap_md5;
					*answer = out + k_option_size_chap;
				}
				return k_option_change;
			}
		}
	}
	else if (code == k_ppp_configure_request)
	{
		// of the address, asked by the server: it may have any
		if (type == k_ipcp_address)
		{
			if (size == k_option_size_dword)
				return k_option_good;
			return k_option_bad;
		}
	}
	else if (is_address(type))
	{
		// our own address and those of two name servers, in an answer
		s_ip_address *to;
		byte bit;
		if (type == k_ipcp_address)
		{
			to = &new_address;
			bit = k_ppp_without_address;
		}
		else
		{
			to = &new_name_servers[type != k_ipcp_name_server_1];
			bit = type == k_ipcp_name_server_1 ? k_ppp_without_name_server_1 : k_ppp_without_name_server_2;
		}
		if (size != k_option_size_dword)
			return k_option_bad;
		if (apply)
		{
			s_ip_address value = *(s_ip_address *)(option + k_option_head_size);
			if (code != k_ppp_configure_ack)
			{
				if (code != k_ppp_configure_reject && value.is_host())
					*to = value;
				else
					ppp_option_flags |= bit;
			}
		}
		return k_option_good;
	}
	return k_option_unknown;
}

// Answers an echo request of the server with our random number and the data of the request, once the link stands.
__forceinline void answer_echo(c_stack *stack, const s_ppp_control *message, dword size)
{
	if (size < k_ppp_control_size + sizeof(stack->ppp_magic))
		return;
	if (stack->ppp_link != k_ppp_both_stand)
		return;
	stack->ppp_send_message(k_ppp_lcp, k_ppp_echo_reply, message->id, &stack->ppp_magic, sizeof(stack->ppp_magic),
		message->data + sizeof(stack->ppp_magic), size - k_ppp_control_size - sizeof(stack->ppp_magic), 0, 0, 0, 0, 0, 0, 0);
}

// The next five are the steps of ppp_receive_options. `state` is ppp_link or ppp_ip, which tells how far both sides agree. `option` (the option
// that is next), `left` (the bytes from it on) and `out` are variables of that function: with their own the steps give other code
// (docs/STEERED.md).

// Finds out whether any option of a message is unknown to us, or should have another value. False if one is damaged.
__forceinline bool check_options(c_stack *stack, const s_ppp_control *message, word protocol, byte *&option, dword &left, long &unknown,
	long &needs_change)
{
	while (left > 0)
	{
		if (left < k_option_head_size)
			return false;
		byte option_size = option[1];
		if (option_size < k_option_head_size || option_size > left)
			return false;
		long verdict = stack->ppp_handle_option(option, protocol, message->code, 0, 0);
		if (verdict == k_option_bad)
			return false;
		if (verdict == k_option_unknown)
			unknown = 1;
		else if (verdict == k_option_change)
			needs_change = 1;
		option += option_size;
		left -= option_size;
	}
	return true;
}

// Accepts the server's options. Advances from k_ppp_ours_stand. A repeated request in k_ppp_both_stand gets another acknowledgment.
__forceinline void accept_options(c_stack *stack, s_ppp_control *message, dword size, word protocol, byte *state, byte *&option, dword &left)
{
	apply_options(stack, message, size, protocol, option, left);
	stack->link_state |= k_ppp_theirs_accepted;
	stack->ppp_send_message(protocol, k_ppp_configure_ack, message->id, message->data, size - k_ppp_control_size, 0, 0, 0, 0, 0, 0, 0, 0, 0);
	if (*state == k_ppp_both_stand)
		return;
	if (*state == k_ppp_ours_stand)
	{
		*state = k_ppp_both_stand;
		stack->ppp_next_state(stack->search_state == k_search_ppp_link ? k_search_ppp_password : k_search_ppp_ready);
	}
	else
		*state = k_ppp_theirs_stand;
}

// Refuses the options that we do not know: sends them back, put together in the message itself.
__forceinline void refuse_options(c_stack *stack, s_ppp_control *message, word protocol, byte *state, byte *&option, dword &left, byte *&out)
{
	byte *data = message->data;
	out = data;
	while (left > 0)
	{
		byte option_size = option[1];
		if (stack->ppp_handle_option(option, protocol, message->code, 0, 0) == k_option_unknown)
		{
			memcpy(out, option, option_size);
			out += option_size;
		}
		option += option_size;
		left -= option_size;
	}
	stack->link_state |= k_ppp_theirs_refused;
	stack->ppp_send_message(protocol, k_ppp_configure_reject, message->id, data, out - data, 0, 0, 0, 0, 0, 0, 0, 0, 0);
	if (*state == k_ppp_theirs_stand)
		*state = k_ppp_asked;
}

// Asks the server for other values: sends each option that we want to have changed, once, with the value that we want.
__forceinline void change_options(c_stack *stack, s_ppp_control *message, word protocol, byte *state, byte *&option, dword &left, byte *&out)
{
	byte answer[k_ppp_options_room];
	out = answer;
	while (left > 0)
	{
		byte option_size = option[1];
		byte *old;
		for (old = answer; old < out; old += old[1])
			if (*old == option[0])
				goto next;
		stack->ppp_handle_option(option, protocol, message->code, &out, 1);
next:
		option += option_size;
		left -= option_size;
	}
	stack->link_state |= k_ppp_theirs_changed;
	stack->ppp_send_message(protocol, k_ppp_configure_nak, message->id, answer, out - answer, 0, 0, 0, 0, 0, 0, 0, 0, 0);
	if (*state == k_ppp_theirs_stand)
		*state = k_ppp_asked;
}

// Takes the answer of the server to our own options. If it agrees and we have agreed to its options, the connection goes on to its next
// state; else we wait for those, and if it agrees a second time meanwhile, we ask again. If it wants other values or refuses some, we change
// our request and ask again.
__forceinline void take_options_answer(c_stack *stack, s_ppp_control *message, dword size, word protocol, byte *state, byte *&option, dword &left)
{
	stack->ppp_id = stack->ppp_next_id++;
	stack->state_repeats = 0;
	apply_options(stack, message, size, protocol, option, left);
	if (message->code == k_ppp_configure_ack)
	{
		stack->link_state |= k_ppp_ours_accepted;
		if (*state == k_ppp_theirs_stand)
		{
			*state = k_ppp_both_stand;
			stack->ppp_next_state(stack->search_state == k_search_ppp_link ? k_search_ppp_password : k_search_ppp_ready);
			return;
		}
		if (*state == k_ppp_asked)
		{
			*state = k_ppp_ours_stand;
			return;
		}
		*state = k_ppp_asked;
	}
	else
	{
		stack->link_state |= message->code == k_ppp_configure_nak ? k_ppp_ours_changed : k_ppp_ours_refused;
		if (*state == k_ppp_ours_stand)
			*state = k_ppp_asked;
	}
	stack->ppp_send_options();
}

// Takes a control message of the link or of the addresses. Most are about options: each side asks for its own and answers those
// of the other, and when both have agreed, ppp_next_state goes on. Termination and rejection can end the link. LCP echo requests
// go to answer_echo. An unknown code gets a rejection before k_search_ppp_ready. First comes a check of the options, then the
// request of the server, which is accepted, or sent back with what we refuse or want to have changed; or its answer to our own.
// @retail 0x3db524
void c_stack::ppp_receive_options(s_packet *packet, word protocol)
{
	s_ppp_control *message = (s_ppp_control *)packet->data;
	if (packet->size < k_ppp_control_size)
		return;
	dword size = _byteswap_ushort(message->size);
	if (size < k_ppp_control_size || size > packet->size)
		return;
	packet->size = (word)size;
	if (search_state < k_search_ppp_link)
		return;
	if (message->code == k_ppp_terminate_request || message->code == k_ppp_code_reject || message->code == k_ppp_protocol_reject)
	{
		address_failed(k_link_failed | k_ppp_link_ended);
		return;
	}
	if (protocol == k_ppp_lcp)
	{
		if (message->code == k_ppp_echo_reply || message->code == k_ppp_discard_request)
			return;
		if (message->code == k_ppp_echo_request)
		{
			answer_echo(this, message, size);
			return;
		}
	}
	if (message->code >= k_ppp_configure_request && message->code <= k_ppp_configure_reject)
	{
		byte *state;
		if (protocol == k_ppp_lcp)
			state = &ppp_link;
		else
			state = &ppp_ip;
		if (*state == k_ppp_not_begun)
			return;

		// first pass: is no option damaged, and are all of them known and good?
		long unknown = 0;
		long needs_change = 0;
		byte *option = message->data;
		dword left = size - k_ppp_control_size;
		dword options_size = size - k_ppp_control_size;
		if (!check_options(this, message, protocol, option, left, unknown, needs_change))
			return;

		if (message->code == k_ppp_configure_request)
		{
			// the server asks for its options; if it does so while we log on, it has started the link over
			if (search_state == k_search_ppp_password)
				ppp_next_state(k_search_ppp_link);
			link_state |= k_ppp_theirs_got;
			if (!unknown && !needs_change)
				accept_options(this, message, size, protocol, state, option, left);
			else
			{
				if (*state == k_ppp_both_stand)
					return;
				left = options_size;
				option = message->data;
				byte *out;
				if (unknown)
				{
					refuse_options(this, message, protocol, state, option, left, out);
					return;
				}
				else
					change_options(this, message, protocol, state, option, left, out);
			}
		}
		else
		{
			// the answer to our own options
			if (message->id != ppp_id || *state == k_ppp_both_stand || unknown || needs_change)
				return;
			take_options_answer(this, message, size, protocol, state, option, left);
		}
	}
	else if (search_state < k_search_ppp_ready)
		ppp_send_message(protocol, k_ppp_code_reject, ppp_next_id++, message, packet->size, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

// Sends name and password as they are. If the server wants a digest, this sends nothing: the server begins, with a challenge that
// ppp_receive_password answers.
// @retail 0x3da2f5
void c_stack::ppp_send_password()
{
	if (!(ppp_option_flags & k_ppp_wants_digest))
	{
		ppp_id = ppp_next_id++;
		byte user_size = (byte)strlen(ppp_user);
		byte password_size = (byte)strlen(ppp_password);
		ppp_send_message(k_ppp_pap, k_pap_request, ppp_id, &user_size, 1, ppp_user, user_size, &password_size, 1, ppp_password, password_size, 0, 0, 0);
	}
}

// Takes a message about name and password: answers the challenge of the server with a digest; goes on to the addresses when it
// has accepted us; or ends the search with an error when it has refused us. With the digest the server may ask again at any time
// later: then we only answer, a good result changes nothing, and a refusal ends the connection. A damaged message only leaves its bit in
// link_state (k_ppp_password_bad_message).
// @retail 0x3db9b5
void c_stack::ppp_receive_password(s_packet *packet, word protocol)
{
	s_ppp_control *message = (s_ppp_control *)packet->data;
	if (packet->size < k_ppp_control_size)
	{
		link_state |= k_ppp_password_bad_message;
		return;
	}
	dword size = _byteswap_ushort(message->size);
	if (size < k_ppp_control_size || size > packet->size)
	{
		link_state |= k_ppp_password_bad_message;
		return;
	}
	packet->size = (word)size;
	long plain = HAS_FLAG(ppp_option_flags, k_ppp_wants_plain);
	long digest = HAS_FLAG(ppp_option_flags, k_ppp_wants_digest);
	if (search_state < k_search_ppp_password || (search_state > k_search_ppp_password && !digest))
		return;
	if (plain != (protocol == k_ppp_pap))
		return;
	dword user_size = strlen(ppp_user);
	dword password_size = strlen(ppp_password);
	if (digest)
	{
		if (message->code == k_chap_success)
			goto accepted;
		else if (message->code == k_chap_failure)
			goto refused;
		else if (message->code == k_chap_challenge)
		{
			if (size < k_ppp_control_size + 1 || size < (dword)message->data[0] + k_ppp_control_size + 1)
			{
				link_state |= k_ppp_password_bad_message;
				return;
			}
			// the digest is over the number of the message, the password and what the server has sent (RFC 1994)
			s_md5 context;
			md5_start(&context);
			md5_add(&context, &message->id, 1);
			if (password_size > 0)
				md5_add(&context, ppp_password, password_size);
			if (message->data[0] > 0)
				md5_add(&context, message->data + 1, message->data[0]);
			md5_finish(&context);
			context.digest_size = sizeof(context.digest);    // is in front of the digest, and is sent with it
			ppp_send_message(k_ppp_chap, k_chap_response, message->id, &context.digest_size, 1 + sizeof(context.digest), ppp_user, user_size, 0,
				0, 0, 0, 0, 0, 0);
		}
	}
	else
	{
		if (message->code == k_pap_ack)
			goto accepted;
		else if (message->code == k_pap_nak)
			goto refused;
	}
	return;
accepted:
	if (search_state == k_search_ppp_password)
		ppp_next_state(k_search_ppp_address);
	return;
refused:
	address_failed(k_link_failed | k_ppp_password_refused);
}

// Asks a silent server whether it is still there, and ends the connection if it stays silent too long. Called with every tick.
// @retail 0x3dbb61
void c_stack::ppp_tick()
{
	if (search_state == k_search_ppp_ready)
	{
		dword delay = SECONDS(parameters.ppp_echo_seconds);
		dword now = time;
		if (ppp_receive_time + delay < now)
		{
			if (ppp_receive_time + SECONDS(parameters.ppp_lost_time * k_lost_time_unit) < now)
				address_failed(0);
			else if (ppp_echo_time + delay < now)
			{
				ppp_send_message(k_ppp_lcp, k_ppp_echo_request, ppp_next_id++, &ppp_magic, sizeof(ppp_magic), 0, 0, 0, 0, 0, 0, 0, 0, 0);
				ppp_echo_time = now;
			}
		}
	}
}
