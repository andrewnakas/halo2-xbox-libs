// Network library: the settings of the network. Options of the messages for an address (DHCP), a connection by PPP over
// ethernet: search for a server, options of both sides, name and password; the states on the way to an address.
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

	long function_3d9c89(dword size, byte code, dword wanted, long several, const byte **out, dword *out_size);
};

struct s_tag { word type; word size; };   // of a message of the search, the content follows
struct s_ppp_message
{
	s_ppp_header header;
	byte code;                    // 0x16
	byte id;                      // 0x17
	word size;                    // 0x18
	byte data[1];                 // 0x1a
};
#pragma pack(pop)

#define MAX(a, b) ((a) > (b) ? (a) : (b))

long __stdcall function_3d961a(const byte *options, dword size, byte code, dword wanted, long several, const byte **out, dword *out_size, byte *overload);

__forceinline bool is_empty(const s_mac *mac)
{
	return *(dword *)mac == 0 && *(word *)(mac->bytes + 4) == 0;
}

// ones in front, zeros behind
__forceinline bool is_mask(dword mask)
{
	dword zeros = ~_byteswap_ulong(mask);
	return (zeros & (zeros + 1)) == 0;
}

__forceinline void set_broadcast(s_mac *mac)
{
	*(dword *)mac = 0xffffffff;
	*(word *)(mac->bytes + 4) = 0xffff;
}

// the other fields of the message can hold options too
long s_lease_message::function_3d9c89(dword size, byte code, dword wanted, long several, const byte **out, dword *out_size)
{
	byte overload = 0;
	if (function_3d961a(options, size - 0xf0, code, wanted, several, out, out_size, &overload))
		return 1;
	if ((overload & 1) && function_3d961a(file, sizeof(file), code, wanted, several, out, out_size, 0))
		return 1;
	if ((overload & 2) && function_3d961a(server_name, sizeof(server_name), code, wanted, several, out, out_size, 0))
		return 1;
	return 0;
}

// looks for a server, or asks the found one for a session
void c_stack::function_3d9d1a()
{
	long search = online_state == 0x11;
	dword service_size = strlen(ppp_service);
	dword size = (search ? service_size + 4 : ppp_offers->count) + 8;
	for (long count = search && state_tries > 0 ? 2 : 1; count != 0; count--)
	{
		s_packet *packet = function_3d0732('ITEN', 0x4040000, size + 6, 0, 0, 0);
		if (packet == 0)
			break;
		s_ppp_header *header = (s_ppp_header *)packet->function_3d03ea();
		s_tag *tag = (s_tag *)&header->protocol;
		if (search)
			set_broadcast(&header->ethernet.destination);
		else
			header->ethernet.destination = ppp_mac;
		header->ethernet.source = mac;
		header->ethernet.type = (state_flags & 0x80) || count == 2 ? 0x123c : 0x6388;
		header->session = 0;
		header->code = search ? 9 : 0x19;
		header->version = 0x11;
		header->size = _byteswap_ushort((word)size);
		if (search)
		{
			tag->type = 0x101;
			tag->size = _byteswap_ushort((word)service_size);
			memcpy(tag + 1, ppp_service, service_size);
			tag = (s_tag *)((byte *)(tag + 1) + service_size);
		}
		else
		{
			memcpy(tag, ppp_offers->parts, ppp_offers->count);
			tag = (s_tag *)((byte *)tag + ppp_offers->count);
		}
		tag->type = 0x301;
		tag->size = _byteswap_ushort(4);
		*(dword *)(tag + 1) = transaction;
		function_3dc87d(packet, 0);
		link_state |= search ? 0x4000 : 0x10000;
	}
}

// ends a session
void c_stack::function_3d9ecf(const s_mac *to, word type, word session)
{
	s_packet *packet = function_3d0732('ITEN', 0x4040000, 6, 0, 0, 0);
	if (packet != 0)
	{
		s_ppp_header *header = (s_ppp_header *)packet->function_3d03ea();
		header->ethernet.destination = *to;
		header->ethernet.source = mac;
		header->ethernet.type = type;
		header->session = session;
		header->size = 0;
		header->version = 0x11;
		header->code = 0xa7;
		function_3dc87d(packet, 0);
	}
}

// one option of a message, code: 1 = the other side asks, 2 = it agrees, 3 = it wants another value, 4 = it refuses.
// 0 = bad, 1 = unknown, 2 = other value wanted, 3 = good
long c_stack::function_3d9f44(const byte *option, word protocol, byte code, byte **answer, long apply)
{
	byte size = option[1];
	byte type = option[0];
	long of_link = protocol == 0x21c0;
	byte *out = answer != 0 ? *answer : 0;
	if (of_link)
	{
		if (type == 1)
		{
			if (size != 4)
				return 0;
			word value = _byteswap_ushort(*(word *)(option + 2));
			if (code == 1)
			{
				if (apply && out == 0)
					ppp_send_size = value;
			}
			else if (apply && code != 2)
			{
				if (code != 4 && value <= 1492)
					ppp_receive_size = value;
				else
					ppp_refused |= 2;
			}
		}
		else if (type == 5)
		{
			if (size != 6)
				return 0;
			dword magic = *(dword *)(option + 2);
			if (code == 1)
			{
				if (magic != ppp_magic)
				{
					if (apply && out == 0)
						ppp_remote_magic = magic;
				}
				else
				{
					if (out != 0)
					{
						out[0] = 5;
						out[1] = 6;
						*(dword *)(out + 2) = ~magic;
						*answer = out + 6;
					}
					return 2;
				}
			}
			else if (apply && code != 2)
			{
				if (code == 4)
					ppp_refused |= 1;
				else
					ppp_magic = function_3d03bb();
			}
		}
		else if (code == 1 && type == 3)
		{
			if (size < 4)
				return 0;
			word method = *(word *)(option + 2);
			long plain = size == 4 && method == 0x23c0;
			long digest = size == 5 && method == 0x23c2 && option[4] == 5;
			if (plain || digest)
			{
				if (apply && out == 0)
					ppp_refused = (digest ? 8 : 0) | (plain ? 4 : 0) | (ppp_refused & 0xc);
			}
			else
			{
				if (out != 0)
				{
					out[0] = 3;
					out[1] = 5;
					*(word *)(out + 2) = 0x23c2;
					out[4] = 5;
					*answer = out + 5;
				}
				return 2;
			}
		}
		else
			return 1;
	}
	else if (code == 1)
	{
		if (type != 3)
			return 1;
		if (size != 6)
			return 0;
	}
	else
	{
		s_ip_address *to;
		byte bit;
		if (type != 3 && type != 0x81 && type != 0x83)
			return 1;
		if (type == 3)
		{
			to = &field_8f0;
			bit = 0x10;
		}
		else
		{
			to = &field_8f8[type != 0x81];
			bit = type == 0x81 ? 0x20 : 0x40;
		}
		if (size != 6)
			return 0;
		if (apply)
		{
			s_ip_address value = *(s_ip_address *)(option + 2);
			if (code != 2)
			{
				if (code != 4 && value.function_3d0846())
					*to = value;
				else
					ppp_refused |= bit;
			}
		}
	}
	return 3;
}

void c_stack::function_3da1ad(word protocol, byte code, byte id, const void *a, dword a_size, const void *b, dword b_size,
	const void *c, dword c_size, const void *d, dword d_size, const s_mac *to, word type, word session)
{
	if (to == 0)
	{
		to = &ppp_mac;
		type = ppp_type;
		session = ppp_session;
	}
	s_packet *packet = function_3d0732('KTEN', 0xc0000, a_size + b_size + c_size + d_size + 4, 0, 0, 0);
	if (packet != 0)
	{
		s_ppp_message *message = (s_ppp_message *)packet->function_3d03ea();
		message->header.ethernet.destination = *to;
		message->header.ethernet.source = mac;
		message->header.ethernet.type = type;
		message->header.session = session;
		message->header.version = 0x11;
		message->header.code = 0;
		message->header.size = _byteswap_ushort(packet->size + 2);
		message->header.protocol = protocol;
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
		function_3dc87d(packet, 0);
	}
}

// sends name and password
void c_stack::function_3da2f5()
{
	if (!(ppp_refused & 8))
	{
		ppp_id = ppp_next_id++;
		byte user_size = (byte)strlen(ppp_user);
		byte password_size = (byte)strlen(ppp_password);
		function_3da1ad(0x23c0, 1, ppp_id, &user_size, 1, ppp_user, user_size, &password_size, 1, ppp_password, password_size, 0, 0, 0);
	}
}

void c_stack::function_3da37f(const s_mac *to, word type, word session)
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
		function_3da1ad(0x21c0, 5, ppp_next_id++, 0, 0, 0, 0, 0, 0, 0, 0, to, type, session);
		function_3d9ecf(to, _byteswap_ushort(_byteswap_ushort(type) - 1), session);
	}
}

__forceinline byte *add_option(byte *out, byte type, const void *value)
{
	out[0] = type;
	out[1] = 6;
	*(dword *)(out + 2) = *(const dword *)value;
	return out + 6;
}

// asks for our options
void c_stack::function_3da404()
{
	byte options[0x1c];
	byte *out = options;
	word protocol;
	if (online_state == 0x13)
	{
		if (!(ppp_refused & 2))
		{
			out[0] = 1;
			out[1] = 4;
			*(word *)(out + 2) = _byteswap_ushort(ppp_receive_size);
			out += 4;
		}
		if (!(ppp_refused & 1))
		{
			out = add_option(out, 5, &ppp_magic);
		}
		protocol = 0x21c0;
	}
	else
	{
		if (!(ppp_refused & 0x10))
		{
			out = add_option(out, 3, &field_8f0);
		}
		if (!(ppp_refused & 0x20))
		{
			out = add_option(out, 0x81, &field_8f8[0]);
		}
		if (!(ppp_refused & 0x40))
		{
			out = add_option(out, 0x83, &field_8f8[1]);
		}
		protocol = 0x2180;
	}
	link_state |= 0x4000;
	function_3da1ad(protocol, 1, ppp_id, options, out - options, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

// goes to a state, or once more to the same one
void c_stack::function_3da4de(byte state, long again)
{
restart:
	transaction += state != online_state;
	online_state = state;
	if (again == 0)
		state_tries = 0;
	else if (state_tries < 0xff)
		state_tries++;
	function_3dcd20(0, 0, 0);
	switch (online_state)
	{
	case 0xc:
		if (!(link_state & 0x800))
		{
			state_flags |= 8;
			if (logon_event != 0)
				KeSetEvent((KEVENT *)logon_event, 1, 0);
		}
		function_3d97a0();
		break;
	case 0:
	case 5:
	case 0x16:
	case 0x1b:
		function_3d97a0();
		break;
	case 2:
	case 7:
	case 0xb:
		function_3dcd20(field_8f0, field_8f0, 0);
		break;
	case 0x19:
		function_3dcd20(field_8f0, field_8f0, 1);
		break;
	case 0x18:
		if (state_tries == 0)
		{
			if (state_attempts++ >= parameters.guess_attempts)
			{
				link_state |= 0x80000000;
				again = 0;
				state = 0;
				goto restart;
			}
			((byte *)&field_8f0)[0] = 169;
			((byte *)&field_8f0)[1] = 254;
			if (state_attempts == 1)
			{
				((byte *)&field_8f0)[2] = (byte)((mac.bytes[0] ^ mac.bytes[2] ^ mac.bytes[4]) % 254 + 1);
				((byte *)&field_8f0)[3] = (byte)((mac.bytes[1] ^ mac.bytes[3] ^ mac.bytes[5]) % 254 + 1);
			}
			else
			{
				((byte *)&field_8f0)[2] = (byte)(function_3d03bb() % 254 + 1);
				((byte *)&field_8f0)[3] = (byte)(function_3d03bb() % 254 + 1);
			}
		}
		function_3dcd20(0, field_8f0, 1);
		break;
	case 3:
		function_3dcd20(field_8f0, field_908[0], 0);
		break;
	case 9:
		if (state_tries == 0 && state_attempts++ >= parameters.lease_attempts)
		{
			if (parameters.field_5 & 4)
			{
				again = 0;
				state = 0x17;
				goto restart;
			}
			link_state |= 0xc0000000;
			again = 0;
			state = 0;
			goto restart;
		}
		function_3d9a57();
		break;
	case 4:
	case 8:
	case 0xa:
	case 0xd:
	case 0xe:
	case 0xf:
		function_3d9a57();
		break;
	case 0x11:
		if (state_tries == 0 && state_attempts++ >= parameters.ppp_attempts)
		{
			function_3db0a1(0xc0000000);
			return;
		}
		function_3d9d1a();
		break;
	case 0x12:
		function_3d9d1a();
		break;
	case 0x13:
	case 0x15:
		function_3da404();
		break;
	case 0x14:
		function_3da2f5();
		break;
	}
	dword when = 0xffffffff;
	switch (online_state)
	{
	case 1:
	case 6:
	case 0x10:
	case 0x17:
		when = time;
		break;
	case 2:
	case 3:
	case 7:
	case 0xb:
	case 0x19:
		when = time + parameters.ask_seconds * 5;
		break;
	case 0x1a:
		when = time + parameters.check_time * 5 / 5;
		break;
	case 0x18:
		when = time + parameters.guess_time * 5 / 5;
		break;
	case 4:
	case 8:
	case 9:
	case 0xa:
		when = time + parameters.lease_seconds * 5;
		break;
	case 0xc:
		when = lease_start + renew_time * 5;
		break;
	case 0xd:
	case 0xe:
		{
			when = time;
			dword end = lease_start + (online_state == 0xd ? rebind_time : lease_time) * 5;
			if (when < end)
			{
				dword half = (end - when) / 2;
				dword least = parameters.renew_seconds * 5;
				if (half >= least)
					when += half;
				else
					when += least;
				if (when > end)
					when = end;
			}
		}
		break;
	case 0xf:
		when = time + parameters.decline_seconds * 5;
		break;
	case 0x11:
	case 0x12:
	case 0x13:
	case 0x14:
	case 0x15:
		when = time + parameters.ppp_seconds * 5;
		break;
	}
	if (when < time)
		when = time;
	function_3cfefc(&state_timer, when);
}

// the next step of a connection by PPP
void c_stack::function_3da86a(byte state)
{
	if (state == 0x13)
	{
		ppp_id = ppp_next_id++;
		ppp_link = 1;
		ppp_receive_size = 1492;
		ppp_magic = ppp_magic != 0 ? ppp_magic : function_3d03bb();
		ppp_refused &= 0xf0;
		ppp_logon = 0;
		link_state = (link_state & 0xf0001fff) | 0x1000;
	}
	if (state == 0x14)
	{
		if (!(ppp_refused & 0xc))
		{
			ppp_logon = 3;
			state = 0x15;
		}
		else
		{
			ppp_logon = ppp_refused & 4 ? 1 : 2;
			link_state = (link_state & 0xf0002fff) | (ppp_refused & 4 ? 0x4000 : 0x8000) | 0x2000;
		}
	}
	if (state == 0x15)
	{
		ppp_id = ppp_next_id++;
		ppp_ip = 1;
		link_state = (link_state & 0xf0003fff) | 0x3000;
		if (state_flags & 0x40)
			ppp_refused |= 0x60;
	}
	if (state == 0x16)
	{
		if (field_8f0.value == 0)
		{
			link_state |= 0x80800000;
			state = 0;
		}
		if (field_8f8[0].value == 0)
		{
			field_8f8[0] = field_8f8[1];
			field_8f8[1].value = 0;
			if (field_8f8[0].value == 0)
				link_state |= 0x1000000;
		}
	}
	function_3da4de(state, 0);
}

// somebody else has the address
void c_stack::function_3da9b5(s_packet *packet)
{
	switch (online_state)
	{
	case 2:
		link_state |= 0x80000800;
		function_3da4de(0, 0);
		break;
	case 3:
		function_3da4de(state_flags & 0x40 ? 5 : 4, 0);
		break;
	case 7:
		state_flags &= ~0x10;
		field_8f0.value = 0;
		lease_server.value = 0;
		function_3da4de(9, 0);
		break;
	case 0xb:
		transaction--;
		link_state |= 0x20000000;
		function_3da4de(0xf, 0);
		break;
	case 0x18:
	case 0x19:
		field_8f0.value = 0;
		function_3da4de(0x1a, 0);
		break;
	}
}

// forgets all settings
void c_stack::function_3daa3a()
{
	function_3da37f(0, 0, 0);
	function_3cfefc(&state_timer, 0xffffffff);
	function_3dc6a1(0);
	function_3d1fe7();
	s_channel *channel = channels;
	if (channel != 0)
	{
		s_channel *end = channel + parameters.max_channels;
		for (; channel < end; channel++)
			if (channel->state != _channel_free && !(channel->flags & _channel_local))
				function_3d2a9b(channel, 0);
	}
	s_ip_address none(0);
	function_3ce268(none);
	function_3d63fb(0);
	function_3d0265(ppp_offers);
	memset(&online_state, 0, 0x1a0);
	address.value = 0;
	mask = 0;
	online_state = 0;
	memset(field_8d0, 0, sizeof(field_8d0));
	memset(field_8e0, 0, sizeof(field_8e0));
	port = 0x20c;
}

// starts with new settings
long c_stack::function_3daaff(void *data, dword start_flags)
{
	s_settings *settings = (s_settings *)data;
	s_irql irql;
	irql.raise();
	if (settings == 0)
	{
		state_flags &= ~2;
		irql.lower();
		return 0;
	}
	function_3daa3a();
	link_state = 0;
	if (start_flags & 1)
	{
		state_flags |= 1;
		if (start_flags & 2)
			state_flags |= 2;
		if (start_flags & 4)
		{
			ppp_offers = (s_ppp_offers *)function_3d0233(parameters.max_ppp_offers * sizeof(s_ppp_offer) + 4, 'JTEN');
			if (ppp_offers == 0)
			{
				function_3da4de(0, 0);
				irql.lower();
				return k_error_no_buffers;
			}
			state_flags |= 4;
		}
	}
	if (!(state_flags & 1))
	{
		field_918 = settings->port_mac;
		field_91e = _byteswap_ushort(settings->port);
	}
	if (!(PhyGetLinkState(0) & 1))
	{
		link_state |= 0x80000010;
		function_3da4de(0, 0);
		irql.lower();
		return 0;
	}
	if (settings->ways & 1)
	{
		if (!is_empty(&settings->mac) && !(settings->mac.bytes[0] & 1))
		{
			link_state |= 0x20;
			function_3d63fb(&settings->mac);
		}
		else
			link_state |= 0x80000040;
	}
	if (settings->ways & 8)
	{
		link_state |= 8;
		state_flags |= 0x40;
		s_ip_address *out = field_8f8;
		for (long i = 0; i < 2; i++)
		{
			s_ip_address server(settings->name_servers[i]);
			if (server.value != 0)
			{
				if (!server.function_3d0846())
					link_state |= 0x80000080;
				else
					*out++ = server;
			}
		}
	}
	if (settings->ways & 2)
	{
		link_state |= 2;
		if (!(state_flags & 4))
		{
			if (!function_3d953a(ppp_user, sizeof(ppp_user), settings->ppp_user, sizeof(settings->ppp_user)))
				link_state |= 0x80000100;
			if (!function_3d953a(ppp_password, sizeof(ppp_password), settings->ppp_password, sizeof(settings->ppp_password)))
				link_state |= 0x80000200;
			if (!function_3d953a(ppp_server_name, sizeof(ppp_server_name), settings->ppp_server_name, sizeof(settings->ppp_server_name)))
				link_state |= 0x80000400;
			if (!function_3d953a(ppp_service, sizeof(ppp_service), settings->ppp_service, sizeof(settings->ppp_service)))
				link_state |= 0x80000800;
		}
		ppp_old_mac = *(s_mac *)settings->field_194;
		ppp_old_session = settings->field_19a;
		ppp_receive_time = time;
		function_3da4de(link_state & 0x80000000 ? 0 : 0x10, 0);
		irql.lower();
		return 0;
	}
	else if (settings->ways & 4)
	{
		link_state |= 4;
		field_8f0.value = settings->address;
		field_8f4.value = settings->mask;
		field_908[0].value = settings->router;
		if (!field_8f0.function_3d0846())
		{
			field_8f0.value = 0;
			link_state |= 0x80000100;
		}
		if (field_8f4.value == 0 || !is_mask(field_8f4.value))
		{
			field_8f4 = field_8f0.function_3d05e3();
			link_state |= 0x80000200;
		}
		if (!field_908[0].function_3d0846() || (field_8f0.value != 0 && (field_8f0.value & field_8f4.value) != (field_908[0].value & field_8f4.value)))
		{
			field_908[0].value = 0;
			link_state |= 0x80000400;
		}
		function_3da4de(field_8f0.value != 0, 0);
		irql.lower();
		return 0;
	}
	else if (parameters.field_5 & 2)
	{
		function_3da4de(0x17, 0);
		irql.lower();
		return 0;
	}
	else
	{
		if (!function_3d953a(host_name, sizeof(host_name), settings->host_name, sizeof(settings->host_name)))
			link_state |= 0x80000100;
		if (!(state_flags & 1))
		{
			field_8f0.value = settings->lease_address;
			if (field_8f0.value != 0 && !field_8f0.function_3d0846())
			{
				field_8f0.value = 0;
				goto bad_lease;
			}
			if (settings->lease_date != 0)
			{
				if (settings->lease_date < data_3e02e8)
					goto bad_lease;
				if (settings->lease_time < (dword)parameters.min_saved_hours * 3600 || settings->lease_time > (dword)parameters.max_saved_days * 86400)
					goto bad_lease;
				if (!((s_ip_address *)&settings->lease_address)->function_3d0846())
					goto bad_lease;
				if (!is_mask(settings->lease_mask))
					goto bad_lease;
				if (!((s_ip_address *)&settings->lease_server)->function_3d0846())
					goto bad_lease;
				s_ip_address *part = (s_ip_address *)settings->lease_routers;
				s_ip_address *end = part + 4;
				for (dword i = 0; i < 2; i++)
				{
					for (; part < end && part->value != 0; part++)
						if (!part->function_3d0846())
							goto bad_lease;
					part = (s_ip_address *)settings->lease_name_servers;
					end = part + 4;
				}
				int64 now;
				KeQuerySystemTime((LARGE_INTEGER *)&now);
				if (now >= settings->lease_date && now < settings->lease_date + (int64)((qword)settings->lease_time * 10000000))
				{
					dword left = settings->lease_time - (dword)((now - settings->lease_date) / 10000000);
					if (left >= (dword)parameters.min_saved_hours * 3600)
					{
						lease_start = time;
						renew_time = left / 2;
						rebind_time = left * 7 / 8;
						lease_time = left;
						field_8f0.value = settings->lease_address;
						field_8f4.value = settings->lease_mask;
						lease_server.value = settings->lease_server;
						memcpy(field_908, settings->lease_routers, sizeof(field_908));
						if (!(state_flags & 0x40))
							memcpy(field_8f8, settings->lease_name_servers, sizeof(field_8f8));
						state_flags |= 0x10;
						goto start;
					}
				}
				link_state |= 0x200;
				goto start;
bad_lease:
				link_state |= 0x400;
			}
		}
start:
		function_3da4de(6, 0);
	}
	irql.lower();
	return 0;
}
