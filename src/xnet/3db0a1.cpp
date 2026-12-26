// Network library: the settings of the network, second part. Answers about an address (DHCP), the messages of a
// connection by PPP over ethernet: offers of servers, options of both sides, name and password; what happens after a time.
// @flags /O1 /Oi
#include "xnet.h"

extern "C" unsigned int __cdecl strlen(const char *);
#pragma intrinsic(strlen)

#pragma pack(push, 1)
struct s_lease_message            // 0xf0 bytes and the options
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
	byte unknown_22[10];
	byte server_name[0x40];       // 0x2c
	byte file[0x80];              // 0x6c
	dword magic;                  // 0xec
	byte options[1];              // 0xf0

	long function_3d9c89(dword size, byte code, dword wanted, long several, const void **out, dword *out_size);
};

struct s_tag { word type; word size; };   // of a message of the search, the content follows

struct s_ppp_data                 // behind the header of the ethernet
{
	byte version;
	byte code;                    // 0x1
	word session;                 // 0x2
	word size;                    // 0x4
	word protocol;                // 0x6
	byte data[1];                 // 0x8
};

struct s_ppp_control              // a message about options, or about name and password
{
	byte code;
	byte id;                      // 0x1
	word size;                    // 0x2
	byte data[1];                 // 0x4
};

struct s_digest_context           // 0x70 bytes
{
	byte unknown_00[0x5b];
	byte digest_size;             // 0x5b: only for the message: the size stands in front of the digest
	byte digest[16];              // 0x5c
	dword unknown_6c;
};
#pragma pack(pop)

void __stdcall function_3dfc5e(s_digest_context *context);
void __stdcall function_3dfc9c(s_digest_context *context, const void *data, dword size);
void __stdcall function_3dfdca(s_digest_context *context);

#define MIN(a, b) ((a) < (b) ? (a) : (b))

// ones in front, zeros behind
__forceinline bool is_mask(dword mask)
{
	dword zeros = ~_byteswap_ulong(mask);
	return (zeros & (zeros + 1)) == 0;
}

// 2 = offer, 5 = good, 6 = refused; others are not wanted
__forceinline bool find_type(s_lease_message *message, dword size, const byte **out)
{
	const byte *type;
	if (message->function_3d9c89(size, 0x35, 1, 0, (const void **)&type, 0) && (*type == 2 || *type == 5 || *type == 6))
	{
		*out = type;
		return true;
	}
	return false;
}

__forceinline bool find_server(s_lease_message *message, dword size, s_ip_address **out)
{
	return message->function_3d9c89(size, 0x36, 4, 0, (const void **)out, 0) && (*out)->function_3d0846();
}

__forceinline bool find_time(s_lease_message *message, dword size, const dword **out, const byte &least_minutes)
{
	return message->function_3d9c89(size, 0x33, 4, 0, (const void **)out, 0) && _byteswap_ulong(**out) >= (dword)least_minutes * 60;
}

__forceinline bool find_mask(s_lease_message *message, dword size, const dword **out)
{
	return message->function_3d9c89(size, 1, 4, 0, (const void **)out, 0) && is_mask(**out);
}

// an error: gives the address back, or starts without one
void c_stack::function_3db0a1(dword reason)
{
	if (online_state == 5 || online_state == 0xc || online_state == 0xe || online_state == 0x16)
		function_3daa3a();
	else
	{
		link_state |= reason;
		if (online_state == 0x14)
			link_state |= 0x80010000;
	}
	function_3da4de(0, 0);
}

// an answer about an address
void c_stack::function_3db0f1(s_packet *packet, s_udp_header *udp, dword size)
{
	if (size < 0xf0)
		return;
	s_lease_message *message = (s_lease_message *)(udp + 1);
	if (_byteswap_ulong(message->transaction) != transaction)
		return;
	if (memcmp(&message->mac, &mac, 6) != 0)
		return;
	if (message->operation != 2 || message->hardware_type != 1 || message->hardware_size != 6 || message->magic != 0x63538263)
	{
		link_state |= 0x80000;
		return;
	}
	const byte *type;
	if (!find_type(message, size, &type))
	{
		link_state |= 0x100000;
		return;
	}
	s_ip_address *server;
	if (!find_server(message, size, &server))
	{
		link_state |= 0x200000;
		return;
	}
	if (*type == 6)
	{
		if (online_state != 8 && online_state != 0xa && online_state != 0xd && online_state != 0xe)
		{
			link_state |= 0x8000000;
			return;
		}
		link_state |= 0x20000;
		if (online_state != 8 && online_state != 0xa)
		{
			if (online_state == 0xd || online_state == 0xe)
				function_3db0a1(0);
		}
		else
		{
			state_flags &= ~0x10;
			field_8f0.value = 0;
			lease_server.value = 0;
			function_3da4de(9, 0);
		}
		return;
	}
	if (online_state != 4 && !((s_ip_address *)&message->your_address)->function_3d0846())
	{
		link_state |= 0x400000;
		return;
	}
	if (*type == 2)
	{
		if (online_state != 9)
		{
			link_state |= 0x4000000;
			return;
		}
		link_state |= 0x2000;
		field_8f0.value = message->your_address;
		lease_server = *server;
		state_flags &= ~0x10;
		transaction--;
		function_3da4de(0xa, 0);
		return;
	}
	if (online_state != 8 && online_state != 0xa && online_state != 0xd && online_state != 0xe && online_state != 4)
	{
		link_state |= 0x2000000;
		return;
	}
	const dword *seconds = 0;
	const dword *new_mask = 0;
	if (online_state != 4)
	{
		if (!find_time(message, size, &seconds, parameters.min_lease_minutes))
		{
			link_state |= 0x800000;
			return;
		}
		if (!find_mask(message, size, &new_mask))
		{
			link_state |= 0x1000000;
			return;
		}
	}
	link_state |= 0x8000;
	if (online_state != 0xd && online_state != 0xe)
	{
		byte code = 3;
		s_ip_address *to = field_908;
		for (;;)
		{
			dword room = 4;
			s_ip_address *out = to;
			if (code != 3 || !(link_state & 4))
			{
				memset(to, 0, sizeof(field_908));
				s_ip_address *part;
				dword left;
				if (message->function_3d9c89(size, code, 4, 1, (const void **)&part, &left))
					for (left /= 4; left > 0 && room > 0; left--, part++)
						if (part->function_3d0846())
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
			if (code == 6 || (state_flags & 0x40))
				break;
			to = field_8f8;
			code = 6;
		}
		if (online_state == 4)
		{
			lease_server = *server;
			function_3da4de(5, 0);
			return;
		}
		field_8f0.value = message->your_address;
		field_8f4.value = *new_mask;
	}
	else if (field_8f0.value != message->your_address || field_8f4.value != *new_mask)
	{
		link_state |= 0x10000000;
		return;
	}
	lease_server = *server;
	lease_mac = ((s_ethernet_header *)packet->function_3d03ea())->source;
	lease_start = time;
	lease_time = _byteswap_ulong(*seconds);
	lease_time = MIN(lease_time, (dword)parameters.max_lease_days * 86400);
	renew_time = lease_time / 2;
	rebind_time = lease_time * 7 / 8;
	if (online_state == 0xd || online_state == 0xe)
		function_3da4de(0xc, 0);
	else
	{
		transaction--;
		function_3da4de(0xb, 0);
	}
}

// a message about options
void c_stack::function_3db524(s_packet *packet, word protocol)
{
	s_ppp_control *message = (s_ppp_control *)packet->data;
	if (packet->size < 4)
		return;
	dword size = _byteswap_ushort(message->size);
	if (size < 4 || size > packet->size)
		return;
	packet->size = (word)size;
	if (online_state < 0x13)
		return;
	if (message->code == 5 || message->code == 7 || message->code == 8)
	{
		function_3db0a1(0xa0000000);
		return;
	}
	if (protocol == 0x21c0)
	{
		if (message->code == 0xa || message->code == 0xb)
			return;
		if (message->code == 9)
		{
			if (size < 8)
				return;
			if (ppp_link != 4)
				return;
			function_3da1ad(0x21c0, 0xa, message->id, &ppp_magic, 4, message->data + 4, size - 8, 0, 0, 0, 0, 0, 0, 0);
			return;
		}
	}
	if (message->code >= 1 && message->code <= 4)
	{
		byte *state;
		if (protocol == 0x21c0)
			state = &ppp_link;
		else
			state = &ppp_ip;
		if (*state == 0)
			return;
		long unknown = 0;
		long other = 0;
		byte *option = message->data;
		dword left = size - 4;
		dword data_size = left;
		while (left > 0)
		{
			if (left < 2)
				return;
			byte option_size = option[1];
			if (option_size < 2 || option_size > left)
				return;
			long kind = function_3d9f44(option, protocol, message->code, 0, 0);
			if (kind == 0)
				return;
			if (kind == 1)
				unknown = 1;
			else if (kind == 2)
				other = 1;
			option += option_size;
			left -= option_size;
		}
		if (message->code == 1)
		{
			if (online_state == 0x14)
				function_3da86a(0x13);
			link_state |= 0x40000;
			if (!unknown && !other)
			{
				option = message->data;
				left = data_size;
				while (left > 0)
				{
					byte option_size = option[1];
					function_3d9f44(option, protocol, message->code, 0, 1);
					option += option_size;
					left -= option_size;
				}
				link_state |= 0x8000;
				function_3da1ad(protocol, 2, message->id, message->data, data_size, 0, 0, 0, 0, 0, 0, 0, 0, 0);
				if (*state == 4)
					return;
				if (*state == 2)
				{
					*state = 4;
					function_3da86a(online_state == 0x13 ? 0x14 : 0x16);
				}
				else
					*state = 3;
			}
			else
			{
				if (*state == 4)
					return;
				option = message->data;
				left = data_size;
				if (unknown)
				{
					byte *data = message->data;
					byte *out = data;
					while (left > 0)
					{
						byte option_size = option[1];
						if (function_3d9f44(option, protocol, message->code, 0, 0) == 1)
						{
							memcpy(out, option, option_size);
							out += option_size;
						}
						option += option_size;
						left -= option_size;
					}
					link_state |= 0x20000;
					function_3da1ad(protocol, 4, message->id, data, out - data, 0, 0, 0, 0, 0, 0, 0, 0, 0);
				}
				else
				{
					byte answer[0x1c];
					byte *out = answer;
					while (left > 0)
					{
						byte option_size = option[1];
						byte *old;
						for (old = answer; old < out; old += old[1])
							if (*old == *option)
								goto next;
						function_3d9f44(option, protocol, message->code, &out, 1);
next:
						option += option_size;
						left -= option_size;
					}
					link_state |= 0x10000;
					function_3da1ad(protocol, 3, message->id, answer, out - answer, 0, 0, 0, 0, 0, 0, 0, 0, 0);
				}
				if (*state == 3)
					*state = 1;
			}
		}
		else
		{
			if (message->id != ppp_id || *state == 4 || unknown || other)
				return;
			ppp_id = ppp_next_id++;
			state_tries = 0;
			option = message->data;
			left = data_size;
			while (left > 0)
			{
				byte option_size = option[1];
				function_3d9f44(option, protocol, message->code, 0, 1);
				option += option_size;
				left -= option_size;
			}
			if (message->code == 2)
			{
				link_state |= 0x80000;
				if (*state == 3)
				{
					*state = 4;
					function_3da86a(online_state == 0x13 ? 0x14 : 0x16);
					return;
				}
				if (*state == 1)
				{
					*state = 2;
					return;
				}
				*state = 1;
			}
			else
			{
				link_state |= message->code == 3 ? 0x100000 : 0x200000;
				if (*state == 2)
					*state = 1;
			}
			function_3da404();
		}
	}
	else if (online_state < 0x16)
		function_3da1ad(protocol, 7, ppp_next_id++, message, packet->size, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

// a message about name and password
void c_stack::function_3db9b5(s_packet *packet, word protocol)
{
	s_ppp_control *message = (s_ppp_control *)packet->data;
	if (packet->size < 4)
		goto bad;
	{
		dword size = _byteswap_ushort(message->size);
		if (size < 4 || size > packet->size)
			goto bad;
		packet->size = (word)size;
		long plain = (ppp_refused >> 2) & 1;
		long digest = (ppp_refused >> 3) & 1;
		if (online_state < 0x14 || (online_state > 0x14 && !digest))
			return;
		if (plain != (protocol == 0x23c0))
			return;
		dword user_size = strlen(ppp_user);
		dword password_size = strlen(ppp_password);
		if (digest)
		{
			if (message->code == 3)
			{
				if (online_state == 0x14)
					function_3da86a(0x15);
			}
			else if (message->code == 4)
				function_3db0a1(0x80010000);
			else if (message->code == 1)
			{
				if (size < 5 || size < (dword)message->data[0] + 5)
					goto bad;
				s_digest_context context;
				function_3dfc5e(&context);
				function_3dfc9c(&context, &message->id, 1);
				if (password_size > 0)
					function_3dfc9c(&context, ppp_password, password_size);
				if (message->data[0] > 0)
					function_3dfc9c(&context, message->data + 1, message->data[0]);
				function_3dfdca(&context);
				context.digest_size = sizeof(context.digest);
				function_3da1ad(0x23c2, 2, message->id, &context.digest_size, 1 + sizeof(context.digest), ppp_user, user_size, 0, 0, 0, 0, 0, 0, 0);
			}
		}
		else
		{
			if (message->code == 2)
			{
				if (online_state == 0x14)
					function_3da86a(0x15);
			}
			else if (message->code == 3)
				function_3db0a1(0x80010000);
		}
		return;
	}
bad:
	link_state |= 0x20000;
}

// every 0.2 seconds: asks whether the other side of the connection is still there
void c_stack::function_3dbb61()
{
	if (online_state == 0x16)
	{
		dword delay = parameters.ppp_echo_seconds * 5;
		dword now = time;
		if (ppp_receive_time + delay < now)
		{
			if (ppp_receive_time + parameters.ppp_lost_time * 50 < now)
				function_3db0a1(0);
			else if (ppp_echo_time + delay < now)
			{
				function_3da1ad(0x21c0, 9, ppp_next_id++, &ppp_magic, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0);
				ppp_echo_time = now;
			}
		}
	}
}

// no answer came in time
void c_stack::function_3dbbe6(s_timer *timer)
{
	switch (online_state)
	{
	case 1:
		if (state_flags & 1)
			function_3da4de(2, 0);
		else if (state_flags & 0x40)
			function_3da4de(5, 0);
		else
			function_3da4de(4, 0);
		break;
	case 2:
		if (state_tries >= parameters.ask_tries)
		{
			if (field_908[0].value != 0)
				function_3da4de(3, 0);
			else if (state_flags & 0x40)
				function_3da4de(5, 0);
			else
				function_3da4de(4, 0);
		}
		else
			goto again;
		break;
	case 3:
		if (state_tries >= parameters.ask_tries)
		{
			link_state |= 0x80001000;
			function_3da4de(state_flags & 0x40 ? 5 : 4, 0);
		}
		else
			goto again;
		break;
	case 4:
		if (state_tries >= parameters.inform_tries)
			function_3da4de(5, 0);
		else
			goto again;
		break;
	case 6:
		function_3da4de(state_flags & 0x10 ? 7 : 9, 0);
		break;
	case 8:
		if (state_tries >= parameters.reboot_tries)
			function_3da4de(9, 0);
		else
			goto again;
		break;
	case 9:
		if (state_tries >= parameters.offer_tries)
		{
			if (state_flags & 0x10)
			{
				link_state |= 0x800;
				function_3da4de(0xc, 0);
			}
			else if (parameters.field_5 & 4)
				function_3da4de(0x17, 0);
			else
			{
				link_state |= 0xc0000000;
				function_3da4de(0, 0);
			}
		}
		else
			goto again;
		break;
	case 0xa:
		if (state_tries >= parameters.request_tries)
		{
			field_8f0.value = 0;
			lease_server.value = 0;
			function_3da4de(9, 0);
		}
		else
		{
again:
			function_3da4de(online_state, 1);
		}
		break;
	case 7:
		if (!(state_flags & 1) || state_tries >= parameters.ask_tries)
			function_3da4de(8, 0);
		else
			goto again;
		break;
	case 0xb:
		if (!(state_flags & 1) || state_tries >= parameters.ask_tries)
			function_3da4de(0xc, 0);
		else
			goto again;
		break;
	case 0xc:
		function_3da4de(0xd, 0);
		break;
	case 0xd:
		if (time >= lease_start + rebind_time * 5)
			function_3da4de(0xe, 0);
		else
			goto again;
		break;
	case 0xe:
		if (time >= lease_start + lease_time * 5)
			function_3db0a1(0);
		else
			goto again;
		break;
	case 0xf:
		state_flags &= ~0x10;
		field_8f0.value = 0;
		lease_server.value = 0;
		function_3da4de(9, 0);
		break;
	case 0x10:
		function_3da86a(0x11);
		break;
	case 0x11:
		if (state_tries >= parameters.ppp_find_tries)
		{
			if (!(state_flags & 4) || ppp_offers->count == 0)
				function_3db0a1(0xc0000000);
			else
				function_3da4de(0, 0);
		}
		else
			goto again;
		break;
	case 0x12:
		if (state_tries >= parameters.ppp_session_tries)
			function_3da4de(0x11, 0);
		else
			goto again;
		break;
	case 0x13:
	case 0x14:
	case 0x15:
		if (state_tries >= parameters.ppp_option_tries)
			function_3db0a1(0xc0000000);
		else
		{
			if (online_state == 0x13)
			{
				if (ppp_link == 2)
					ppp_link = 1;
			}
			else if (online_state == 0x15)
			{
				if (ppp_ip == 2)
					ppp_ip = 1;
			}
			goto again;
		}
		break;
	case 0x17:
		field_908[0].value = 0;
		lease_server.value = 0;
		state_attempts = 0;
		field_8f4.value = 0xffff;
		function_3da4de(0x18, 0);
		break;
	case 0x18:
		if (state_tries >= parameters.guess_tries)
			function_3da4de(0x19, 0);
		else
			goto again;
		break;
	case 0x19:
		if (state_tries >= parameters.guess_tries)
			function_3da4de(0x1b, 0);
		else
			goto again;
		break;
	case 0x1a:
		function_3da4de(0x18, 0);
		break;
	}
}

// a packet of a connection by PPP over ethernet
void c_stack::function_3dbf00(s_packet *packet, word type)
{
	if (online_state < 0x10 || (packet->flags & 0x1000000))
		return;
	s_ethernet_header *ethernet = (s_ethernet_header *)packet->function_3d03ea();
	dword size = packet->size;
	s_ppp_data *message = (s_ppp_data *)packet->data;
	if (type != 0x6488 && type != 0x133c)
	{
		if (message->code == 7 || message->code == 0x65)
		{
			long is_offer = message->code == 7;
			if (is_offer)
			{
				if (online_state != 0x11)
					return;
				if (ppp_old_session != 0)
				{
					if (memcmp(&ppp_old_mac, &ethernet->source, 6) == 0)
					{
						function_3da37f(&ethernet->source, _byteswap_ushort(_byteswap_ushort(type) + 1), ppp_old_session);
						ppp_old_session = 0;
					}
				}
			}
			else if (online_state != 0x12)
				return;
			link_state |= is_offer ? 0x8000 : 0x20000;
			if ((message->code == 7 && message->session != 0) || (message->code == 0x65 && message->session == 0))
			{
				link_state |= 0x800000;
				return;
			}
			s_tag *first = (s_tag *)&message->protocol;
			s_tag *tag = first;
			dword total = size - 6;
			dword left = total;
			s_tag *service = 0;
			s_tag *name = 0;
			s_tag *unique = 0;
			s_tag *cookie = 0;
			s_tag *relay = 0;
			dword wanted_size = strlen(ppp_service);
			while (left > 0)
			{
				if (left < 4)
					goto bad;
				left -= 4;
				dword tag_size = _byteswap_ushort(tag->size);
				if (tag_size > left)
					goto bad;
				left -= tag_size;
				if (tag->type == 0)
					break;
				if (tag->type == 0x301)
				{
					if (tag_size != 4)
						goto bad;
					if (unique == 0)
						unique = tag;
				}
				else if (is_offer)
				{
					if (tag->type == 0x101)
					{
						if (wanted_size == 0)
						{
							if (service == 0 || _byteswap_ushort(service->size) == 0)
								service = tag;
						}
						else if (function_3d9596(ppp_service, wanted_size, (char *)(tag + 1), tag_size))
							service = tag;
					}
					else if (tag->type == 0x201)
					{
						if (name == 0)
							name = tag;
					}
					else if (tag->type == 0x401)
					{
						if (cookie == 0)
							cookie = tag;
					}
					else if (tag->type == 0x1001)
					{
						if (relay == 0)
							relay = tag;
					}
				}
				tag = (s_tag *)((byte *)(tag + 1) + tag_size);
			}
			if (unique == 0)
			{
				link_state |= 0x80000;
				return;
bad:
				link_state |= 0x40000;
				return;
			}
			if (*(dword *)(unique + 1) != transaction)
				return;
			if (is_offer)
			{
				if (service == 0)
				{
					link_state |= 0x400000;
					return;
				}
				if (name == 0)
				{
					link_state |= 0x100000;
					return;
				}
				const char *text = (const char *)(name + 1);
				dword text_size = _byteswap_ushort(name->size);
				dword own_size = strlen(ppp_server_name);
				if (own_size != 0 && !function_3d9596(ppp_server_name, own_size, text, text_size))
				{
					link_state |= 0x200000;
					return;
				}
				if (state_flags & 4)
				{
					// all offers are kept for the program
					s_ppp_offer *offer = ppp_offers->offers;
					for (dword count = ppp_offers->count; count > 0; count--, offer++)
						if (function_3d9596(text, text_size, offer->name, strlen(offer->name)))
							return;
					memcpy(offer->name, text, MIN(text_size, sizeof(offer->name) - 1));
					tag = first;
					left = total;
					while (left > 0)
					{
						if (left < 4)
							break;
						left -= 4;
						dword tag_size = _byteswap_ushort(tag->size);
						if (tag_size > left)
							break;
						left -= tag_size;
						if (tag->type == 0)
							break;
						if (tag->type == 0x101)
						{
							offer->services[offer->service_count] = offer->service_names[offer->service_count];
							memcpy(offer->services[offer->service_count], tag + 1, MIN(tag_size, sizeof(offer->service_names[0]) - 1));
							if (++offer->service_count == 8)
								break;
						}
						tag = (s_tag *)((byte *)(tag + 1) + tag_size);
					}
					if (++ppp_offers->count == parameters.max_ppp_offers)
						function_3da4de(0, 0);
					return;
				}
				dword service_size = _byteswap_ushort(service->size) + 4;
				dword cookie_size = cookie != 0 ? _byteswap_ushort(cookie->size) + 4 : 0;
				dword relay_size = relay != 0 ? _byteswap_ushort(relay->size) + 4 : 0;
				dword parts_size = service_size + cookie_size + relay_size;
				function_3d0265(ppp_offers);
				ppp_offers = (s_ppp_offers *)function_3d0130(parts_size + 4, 'JTEN');
				if (ppp_offers == 0)
					return;
				ppp_offers->count = parts_size;
				if (service_size > 0)
					memcpy(ppp_offers->parts, service, service_size);
				if (cookie_size > 0)
					memcpy(ppp_offers->parts + service_size, cookie, cookie_size);
				if (relay_size > 0)
					memcpy(ppp_offers->parts + service_size + cookie_size, relay, relay_size);
				ppp_mac = ethernet->source;
				function_3da4de(0x12, 0);
				return;
			}
			ppp_session = message->session;
			state_flags |= 8;
			ppp_type = state_flags & 0x80 ? 0x133c : 0x6488;
			if (logon_event != 0)
				KeSetEvent((KEVENT *)logon_event, 1, 0);
			function_3d0265(ppp_offers);
			ppp_offers = 0;
			function_3da86a(0x13);
			return;
		}
		if (message->code == 0xa7 && ppp_session != 0 && ppp_session == message->session)
			function_3db0a1(0x90000000);
		return;
	}
	if (message->code != 0 || size < 8)
		return;
	if (ppp_session == 0)
	{
		function_3da37f(&ethernet->source, type, message->session);
		return;
	}
	if (memcmp(&ethernet->source, &ppp_mac, 6) != 0)
	{
		function_3da37f(&ethernet->source, type, message->session);
		return;
	}
	if (ppp_type != type)
	{
		function_3da37f(&ethernet->source, type, message->session);
		return;
	}
	if (ppp_session != message->session)
	{
		function_3da37f(&ethernet->source, type, message->session);
		return;
	}
	ppp_receive_time = time;
	packet->flags |= 0x80000;
	packet->size = (word)(size - 8);
	packet->data = message->data;
	if (message->protocol == 0x2100)
	{
		if (online_state == 0x16)
		{
			packet->flags = (packet->flags & ~7) | 1;
			function_3d5991(packet);
		}
	}
	else if (message->protocol == 0x21c0 || message->protocol == 0x2180)
		function_3db524(packet, message->protocol);
	else if (message->protocol == 0x23c0 || message->protocol == 0x23c2)
		function_3db9b5(packet, message->protocol);
	else if (ppp_link == 4)
		function_3da1ad(0x21c0, 8, ppp_next_id++, &message->protocol, 2, packet->data, packet->size, 0, 0, 0, 0, 0, 0, 0);
}
