// An address from a DHCP server (RFC 2131): the messages. Begin with dhcp_send and dhcp_receive; when each message is sent, and
// what follows if no answer comes, is in address.cpp.
// @flags /O1 /Oi /Ob1
#include "xnet.h"
#include "layout_checks.h"

extern "C" unsigned int __cdecl strlen(const char *);
#pragma intrinsic(strlen)

// Numbers of DHCP (RFC 2131 and 2132).
enum
{
	k_dhcp_magic = 0x63538263,    // in front of the options: 99, 130, 83, 99
	k_dhcp_head_size = 0xf0,      // of a message without its options
	k_dhcp_least_options = 0x3c,  // so that a message has the 300 bytes that old servers expect
	k_dhcp_message_size = 0x1ec,  // the room for a message that we send

	k_dhcp_from_client = 1,       // s_dhcp_message::operation
	k_dhcp_from_server = 2,
	k_dhcp_ethernet = 1,          // s_dhcp_message::hardware_type

	k_dhcp_discover = 1,          // the types of messages
	k_dhcp_offer = 2,
	k_dhcp_request = 3,
	k_dhcp_decline = 4,
	k_dhcp_ack = 5,
	k_dhcp_nak = 6,
	k_dhcp_inform = 8,

	k_dhcp_option_none = 0,       // k_dhcp_option_...: the options. This one is a byte that only fills
	k_dhcp_option_mask = 1,
	k_dhcp_option_routers = 3,
	k_dhcp_option_name_servers = 6,
	k_dhcp_option_host_name = 12,
	k_dhcp_option_address = 0x32,    // that the client wants
	k_dhcp_option_time = 0x33,    // of the lease, in seconds
	k_dhcp_option_overload = 0x34,    // k_dhcp_overload_...
	k_dhcp_option_type = 0x35,
	k_dhcp_option_server = 0x36,
	k_dhcp_option_wanted = 0x37,  // the options that the client asks for
	k_dhcp_option_vendor = 0x3c,  // of the client
	k_dhcp_option_client = 0x3d,
	k_dhcp_option_end = 0xff,

	k_dhcp_overload_file = 1,     // these fields of the message hold options, too
	k_dhcp_overload_server_name = 2,
};

#define k_vendor "XBOX 1.0"             // k_dhcp_option_vendor

#pragma pack(push, 1)
struct s_dhcp_message             // 0xf0 bytes and the options
{
	byte operation;
	byte hardware_type;           // 0x1
	byte hardware_size;           // 0x2
	byte hops;                    // 0x3
	dword transaction;            // 0x4
	word seconds;                 // 0x8
	word flags;                   // 0xa
	dword client_address;         // 0xc
	dword your_address;           // 0x10
	dword server_address;         // 0x14
	dword relay_address;          // 0x18
	s_mac mac;                    // 0x1c
	byte mac_rest[10];            // 0x22: hardware addresses of other kinds are longer
	byte server_name[0x40];       // 0x2c
	byte file[0x80];              // 0x6c
	dword magic;                  // 0xec
	byte options[1];              // 0xf0

	long find_option(dword size, byte code, dword wanted, long several, const byte **out, dword *out_size);
};
CHECK_SIZE(s_dhcp_message, 0xf1);
struct s_dhcp_packet { s_udp_header udp; s_dhcp_message message; };
#pragma pack(pop)
CHECK_SIZE(s_dhcp_packet, 0xf9);

// True in the states in which we have asked for a lease: for the old one, for a new one, or for more time. A macro, because an inline
// function gives other code.
#define WAITS_FOR_LEASE(state) \
	((state) == k_search_saved || (state) == k_search_request || (state) == k_search_renew || (state) == k_search_rebind)

// Finds the type of a DHCP message, which every answer needs. True if it is an offer, a confirmation or a refusal.
__forceinline bool find_type(s_dhcp_message *message, dword size, const byte **out)
{
	const byte *type;
	if (message->find_option(size, k_dhcp_option_type, 1, 0, &type, 0) && (*type == k_dhcp_offer || *type == k_dhcp_ack || *type == k_dhcp_nak))
	{
		*out = type;
		return true;
	}
	return false;
}

// Finds the address of the server, which every answer needs. False if it is missing or not that of a host.
__forceinline bool find_server(s_dhcp_message *message, dword size, s_ip_address **out)
{
	return message->find_option(size, k_dhcp_option_server, sizeof(s_ip_address), 0, (const byte **)out, 0) && (*out)->is_host();
}

// Finds the time of the lease in seconds, in network order. False if it is missing or shorter than `least_minutes`.
__forceinline bool find_time(s_dhcp_message *message, dword size, const dword **out, const byte &least_minutes)
{
	return message->find_option(size, k_dhcp_option_time, sizeof(dword), 0, (const byte **)out, 0) && _byteswap_ulong(**out) >= (dword)least_minutes * k_minute;
}

// Takes the routers and then the name servers out of a confirmation, each address once, as many as there is room for. The routers
// of a fixed address stay, and so do fixed name servers.
__forceinline void take_lists(c_stack *stack, s_dhcp_message *message, dword size)
{
	enum { k_most_listed = k_most_routers };    // the list of name servers has room for as many
	s_ip_address *to = stack->new_routers;
	byte code = k_dhcp_option_routers;
	for (;;)
	{
		s_ip_address *out = to;
		dword room = k_most_listed;
		if (code != k_dhcp_option_routers || !(stack->link_state & k_link_fixed))
		{
			memset(to, 0, k_most_listed * sizeof(*to));
			s_ip_address *part;
			dword left;
			if (message->find_option(size, code, sizeof(*part), 1, (const byte **)&part, &left))
				for (left /= sizeof(*part); left > 0 && room > 0; left--, part++)
					if (part->is_host())
					{
						s_ip_address *same;
						for (same = to; same < out; same++)
							if (same->value == part->value)
								break;
						if (same == out)
						{
							*out++ = *part;
							room--;
						}
					}
		}
		if (code == k_dhcp_option_name_servers || (stack->state_flags & k_search_own_name_servers))
			break;
		to = stack->new_name_servers;
		code = k_dhcp_option_name_servers;
	}
}

// Sends the DHCP message that fits the state: discover, request, decline or inform. Only a renewal goes straight to the server,
// all others go to everybody. Without memory nothing is sent; when the time of the state has run out, address_timed_out decides
// whether there is another try.
// @retail 0x3d9a57
void c_stack::dhcp_send()
{
	s_packet *packet = packet_allocate(k_dhcp_packet_tag, k_packet_plain | k_packet_from_heap | k_packet_udp, k_dhcp_message_size, 0, 0, 0);
	if (packet == 0)
		return;
	s_dhcp_packet *datagram = (s_dhcp_packet *)packet->transport_header();
	// the head of the message
	s_dhcp_message *message = &datagram->message;
	byte *options = message->options;
	memset(message, 0, k_dhcp_message_size);
	message->operation = k_dhcp_from_client;
	message->hardware_type = k_dhcp_ethernet;
	message->hardware_size = sizeof(s_mac);
	message->transaction = _byteswap_ulong(transaction);
	message->mac = mac;
	message->magic = k_dhcp_magic;
	if (search_state == k_search_inform || search_state == k_search_renew || search_state == k_search_rebind)
		message->client_address = new_address.value;
	// the options, each with its number, its size and its content: first the type of the message, then the name of this console, unless
	// the message is only k_dhcp_inform
	byte *out = options;
	*out++ = k_dhcp_option_type;
	*out++ = 1;
	if (search_state == k_search_inform)
	{
		link_state |= k_dhcp_inform_sent;
		*out++ = k_dhcp_inform;
	}
	else
	{
		if (search_state == k_search_discover)
		{
			link_state |= k_dhcp_discover_sent;
			*out++ = k_dhcp_discover;
		}
		else if (search_state == k_search_decline)
		{
			link_state |= k_dhcp_decline_sent;
			*out++ = k_dhcp_decline;
		}
		else
		{
			link_state |= k_dhcp_request_sent;
			*out++ = k_dhcp_request;
		}
		if (host_name[0] != 0)
		{
			*out++ = k_dhcp_option_host_name;
			dword length = strlen(host_name);
			*out++ = (byte)length;
			memcpy(out, host_name, length);
			out += length;
		}
	}
	// who we are, and what we want to know
	*out++ = k_dhcp_option_client;
	*out++ = 1 + sizeof(s_mac);
	*out++ = k_dhcp_ethernet;
	*(s_mac *)out = mac;
	out += sizeof(s_mac);
	if (search_state != k_search_decline)
	{
		*out++ = k_dhcp_option_vendor;
		*out++ = sizeof(k_vendor) - 1;
		memcpy(out, k_vendor, sizeof(k_vendor) - 1);
		out += sizeof(k_vendor) - 1;
		*out++ = k_dhcp_option_wanted;
		if (search_state == k_search_inform)
		{
			*out++ = 1;
			*out++ = k_dhcp_option_name_servers;
		}
		else
		{
			*out++ = 3;
			*out++ = k_dhcp_option_mask;
			*out++ = k_dhcp_option_routers;
			*out++ = k_dhcp_option_name_servers;
		}
	}
	if (new_address.value != 0 && (search_state == k_search_saved || search_state == k_search_discover || search_state == k_search_request
		|| search_state == k_search_decline))
	{
		*out++ = k_dhcp_option_address;
		*out++ = sizeof(dword);
		*(dword *)out = new_address.value;
		out += sizeof(dword);
	}
	if (lease_server.value != 0 && (search_state == k_search_request || search_state == k_search_decline))
	{
		*out++ = k_dhcp_option_server;
		*out++ = sizeof(dword);
		*(dword *)out = lease_server.value;
		out += sizeof(dword);
	}
	// the end; what is missing to the least size stays 0
	*out++ = k_dhcp_option_end;
	if (out < options + k_dhcp_least_options)
		out = options + k_dhcp_least_options;
	packet->size = (word)(out - options + k_dhcp_head_size + sizeof(s_udp_header) + sizeof(s_ip_header));
	datagram->udp.source = k_dhcp_client_port;
	datagram->udp.destination = k_dhcp_server_port;
	s_ip_address to(search_state == k_search_renew ? lease_server.value : k_address_everybody);
	send_ip_packet(packet, to, k_protocol_udp, 0);
}

// Takes an answer of a DHCP server and goes to the next state of the search: after an offer the lease is asked for; a
// confirmation brings the lease, or for a fixed address only the name servers; after a refusal the search begins again, or ends
// if the lease was to be renewed (address_failed). The address then stays in use if only its own server was asked
// (k_search_renew), and is given up if all were (k_search_rebind). An answer that is too short, or belongs to another question
// or another machine, is ignored. One that is damaged in another way or does not fit the state only leaves its bit in link_state
// (k_dhcp_...); so does a renewed lease with another address or mask, besides k_dhcp_got_lease.
// @retail 0x3db0f1
void c_stack::dhcp_receive(s_packet *packet, s_udp_header *udp, dword size)
{
	// is it the answer to our last question, is it whole, and does it say what it is and from which server?
	if (size < k_dhcp_head_size)
		return;
	s_dhcp_message *message = (s_dhcp_message *)(udp + 1);
	if (_byteswap_ulong(message->transaction) != transaction)
		return;
	if (memcmp(&message->mac, &mac, sizeof(mac)) != 0)
		return;
	if (message->operation != k_dhcp_from_server || message->hardware_type != k_dhcp_ethernet || message->hardware_size != sizeof(s_mac)
		|| message->magic != k_dhcp_magic)
	{
		link_state |= k_dhcp_bad_message;
		return;
	}
	const byte *type;
	if (!find_type(message, size, &type))
	{
		link_state |= k_dhcp_no_type;
		return;
	}
	s_ip_address *server;
	if (!find_server(message, size, &server))
	{
		link_state |= k_dhcp_no_server;
		return;
	}

	// a refusal
	if (*type == k_dhcp_nak)
	{
		if (!WAITS_FOR_LEASE(search_state))
		{
			link_state |= k_dhcp_early_refusal;
			return;
		}
		link_state |= k_dhcp_got_refusal;
		if (search_state != k_search_saved && search_state != k_search_request)
		{
			if (search_state == k_search_renew || search_state == k_search_rebind)    // always true here: as in the original the test has no effect
				address_failed(0);
		}
		else
		{
			state_flags &= ~k_search_has_lease;
			discover_anew(this);
		}
		return;
	}
	if (search_state != k_search_inform && !((s_ip_address *)&message->your_address)->is_host())
	{
		link_state |= k_dhcp_bad_address;
		return;
	}

	// an offer: asks for it
	if (*type == k_dhcp_offer)
	{
		if (search_state != k_search_discover)
		{
			link_state |= k_dhcp_early_offer;
			return;
		}
		link_state |= k_dhcp_got_offer;
		new_address.value = message->your_address;
		lease_server = *server;
		state_flags &= ~k_search_has_lease;
		transaction--;    // the server wants to see the same number again
		address_set_state(k_search_request, 0);
		return;
	}

	// a confirmation: of a lease, or the answer to k_dhcp_inform, in which a lease time and a mask are not looked for
	if (!WAITS_FOR_LEASE(search_state) && search_state != k_search_inform)
	{
		link_state |= k_dhcp_early_lease;
		return;
	}
	const dword *time_option = 0;
	const dword *mask_option = 0;
	if (search_state != k_search_inform)
	{
		if (!find_time(message, size, &time_option, parameters.min_lease_minutes))
		{
			link_state |= k_dhcp_bad_time;
			return;
		}
		if (!message->find_option(size, k_dhcp_option_mask, sizeof(dword), 0, (const byte **)&mask_option, 0) || !is_mask(*mask_option))
		{
			link_state |= k_dhcp_bad_mask;
			return;
		}
	}
	link_state |= k_dhcp_got_lease;
	if (search_state != k_search_renew && search_state != k_search_rebind)
	{
		take_lists(this, message, size);
		if (search_state == k_search_inform)
		{
			lease_server = *server;
			address_set_state(k_search_fixed_ready, 0);
			return;
		}
		new_address.value = message->your_address;
		new_mask.value = *mask_option;
	}
	else if (new_address.value != message->your_address || new_mask.value != *mask_option)    // a lease that is renewed must stay the same
	{
		link_state |= k_dhcp_other_lease;
		return;
	}
	// the times of the lease, from now on
	lease_server = *server;
	lease_mac = ((s_ethernet_header *)packet->ethernet_header())->source;
	lease_start = time;
	lease_time = _byteswap_ulong(*time_option);
	lease_time = MIN(lease_time, (dword)parameters.max_lease_days * k_day);
	renew_time = LEASE_RENEW_TIME(lease_time);
	rebind_time = LEASE_REBIND_TIME(lease_time);
	if (search_state == k_search_renew || search_state == k_search_rebind)
		address_set_state(k_search_lease_ready, 0);
	else
	{
		transaction--;            // keeps the number, for k_search_decline
		address_set_state(k_search_lease_check, 0);
	}
}

// Looks for an option in a row of options. True if it is there and has the size `wanted` or, with `several`, once or more times
// that size; then `out` gets the place of its data, and `out_size`, which may be 0, the size in bytes. A damaged row ends the
// search. On the way `overload`, which may be 0 too, gets the value of the option that says where more options are: it counts
// also if the wanted option is not found, so that the caller can look there.
// @retail 0x3d961a
long __stdcall find_dhcp_option(const byte *options, dword size, byte code, dword wanted, long several, const byte **out, dword *out_size, byte *overload)
{
	while (size > 0)
	{
		byte type = *options++;
		size--;
		if (type == k_dhcp_option_end)
			break;
		if (type == k_dhcp_option_none)
			continue;
		if (size == 0)
			break;
		byte length = *options++;
		size--;
		if (length == 0)
			break;
		if (length > size)
			break;
		if (type == k_dhcp_option_overload && overload != 0 && *overload == 0 && length == 1)
			*overload = *options;
		if (type == code)
		{
			if (!several)
			{
				if (length != wanted)
					break;
			}
			else if (length < wanted || length % wanted != 0)
				break;
			*out = options;
			if (out_size != 0)
				*out_size = length;
			return 1;
		}
		options += length;
		size -= length;
	}
	return 0;
}

// Looks for an option of the message, also in the two fields that the server may use for more options. True if it is there and
// has the right size.
// @retail 0x3d9c89
long s_dhcp_message::find_option(dword size, byte code, dword wanted, long several, const byte **out, dword *out_size)
{
	byte overload = 0;
	if (find_dhcp_option(options, size - k_dhcp_head_size, code, wanted, several, out, out_size, &overload))
		return 1;
	if ((overload & k_dhcp_overload_file) && find_dhcp_option(file, sizeof(file), code, wanted, several, out, out_size, 0))
		return 1;
	if ((overload & k_dhcp_overload_server_name) && find_dhcp_option(server_name, sizeof(server_name), code, wanted, several, out, out_size, 0))
		return 1;
	return 0;
}
