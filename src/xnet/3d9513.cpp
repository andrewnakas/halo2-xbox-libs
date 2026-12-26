// Network library: the settings of the network. Comparison of names, what the program sees of the settings, the settings kept
// on the disk; messages for an address (DHCP); a connection by PPP over ethernet: search for a server, options of both sides,
// name and password; the states on the way to an address and what happens in them after a time.
// @flags /O1 /Oi
#include "xnet.h"

extern "C"
{
	unsigned int __cdecl strlen(const char *);
	int __cdecl _wcsnicmp(const wchar_t *, const wchar_t *, unsigned int);
	int __stdcall MultiByteToWideChar(unsigned int page, dword flags, const char *from, int from_size, wchar_t *to, int to_size);
}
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
struct s_lease_packet { s_udp_header udp; s_lease_message message; };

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

struct s_ppp_message
{
	s_ppp_header header;
	byte code;                    // 0x16
	byte id;                      // 0x17
	word size;                    // 0x18
	byte data[1];                 // 0x1a
};

struct s_digest_context           // 0x70 bytes
{
	byte unknown_00[0x5b];
	byte digest_size;             // 0x5b: only for the message: the size stands in front of the digest
	byte digest[16];              // 0x5c
	dword unknown_6c;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct s_network_state            // 0x3a bytes: what the program sees
{
	dword link_state;
	s_ip_address address;         // 0x4
	dword mask;                   // 0x8
	dword routers[4];             // 0xc
	dword name_servers[4];        // 0x1c
	dword offer_count;            // 0x2c
	s_ppp_offer *offers;          // 0x30
	long has_router;              // 0x34
	word port;                    // 0x38
};
#pragma pack(pop)

void __stdcall function_3dfc5e(s_digest_context *context);
void __stdcall function_3dfc9c(s_digest_context *context, const void *data, dword size);
void __stdcall function_3dfdca(s_digest_context *context);

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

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

void c_stack::function_3d9513()
{
	function_3cfefc(&state_timer, 0xffffffff);
	function_3d0265(ppp_offers);
	ppp_offers = 0;
}

// 0 if the text was too long
long c_stack::function_3d953a(char *to, dword to_size, const char *from, dword from_size)
{
	char *out = to;
	dword left = to_size;
	for (; left > 1 && from_size > 0 && *from != 0; left--, from_size--)
		*out++ = *from++;
	*out = 0;
	if (from_size > 0 && *from != 0)
	{
		memset(to, 0, to_size);
		return 0;
	}
	return 1;
}

long c_stack::function_3d9596(const char *a, dword a_size, const char *b, dword b_size)
{
	wchar_t wide_a[64];
	wchar_t wide_b[64];
	if (a_size == 0 || b_size == 0)
		return a_size == b_size;
	dword a_count = MultiByteToWideChar(65001, 0, a, a_size, wide_a, 64);
	a_count /= 2;
	dword b_count = MultiByteToWideChar(65001, 0, b, b_size, wide_b, 64);
	b_count /= 2;
	return a_count == b_count && a_count <= 64 && _wcsnicmp(wide_a, wide_b, a_count) == 0;
}

// looks for an option of a message about an address
long __stdcall function_3d961a(const byte *options, dword size, byte code, dword wanted, long several, const byte **out, dword *out_size, byte *overload)
{
	while (size > 0)
	{
		byte type = *options++;
		size--;
		if (type == 0xff)
			break;
		if (type == 0)
			continue;
		if (size == 0)
			break;
		byte length = *options++;
		size--;
		if (length == 0)
			break;
		if (length > size)
			break;
		if (type == 0x34 && overload != 0 && *overload == 0 && length == 1)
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

long c_stack::function_3d96b0(void *out)
{
	s_network_state *state = (s_network_state *)out;
	memset(state, 0, sizeof(*state));
	s_irql irql;
	irql.raise();
	state->link_state = link_state;
	state->address = address;
	state->mask = mask;
	memcpy(state->routers, field_8d0, sizeof(state->routers));
	memcpy(state->name_servers, field_8e0, sizeof(state->name_servers));
	if (state_flags & 4)
	{
		state->offer_count = ppp_offers->count;
		state->offers = ppp_offers->offers;
	}
	if (online_state >= 12 && online_state <= 14 && !is_empty(&lease_mac))
	{
		long same = memcmp(&lease_mac, &field_918, 6) == 0;
		if (!same || (field_91e != 0 && !(state_flags & 0x100)))
		{
			state->has_router = 1;
			if (same)
				state->port = _byteswap_ushort(field_91e);
			else
				state->port = _byteswap_ushort(0x20c);
		}
	}
	irql.lower();
	return 0;
}

void c_stack::function_3d97a0()
{
	if (link_state & 1)
		return;
	link_state |= 1;
	if (online_state != 0)
	{
		address = field_8f0;
		mask = field_8f4.value;
		memcpy(field_8d0, field_908, sizeof(field_8d0));
		memcpy(field_8e0, field_8f8, sizeof(field_8e0));
	}
	s_ip_address *own = &address;
	dword value = own->value;
	if (value != 0 && online_state != 0x16)
	{
		s_ip_address *own_mask = (s_ip_address *)&mask;
		dword bits = own_mask->value;
		function_3d1114(value & bits, *own_mask, *own, 8, 1);
		for (dword i = 0; i < 4; i++)
		{
			if (field_8d0[i].value == 0)
				break;
			function_3d1114(0, 0, field_8d0[i], 4, (word)(i + 1));
		}
		function_3dcd20(0xffffffff, 0xffffffff, 0);
	}
}

long c_stack::function_3d9873(void *data)
{
	s_settings *settings = (s_settings *)data;
	s_irql irql;
	irql.raise();
	long result;
	if (settings == 0)
		result = (field_8cc >> 3) & 1;
	else
	{
		state_flags &= ~8;
		*(s_mac *)settings->field_194 = ppp_mac;
		settings->field_19a = ppp_session;
		settings->lease_date = 0;
		if (online_state == 12 || online_state == 13 || online_state == 14)
		{
			int64 now;
			KeQuerySystemTime((LARGE_INTEGER *)&now);
			if (now >= data_3e02e8)
			{
				dword passed = (time - lease_start) / 5;
				if (passed <= lease_time)
				{
					dword left = MIN(lease_time - passed, (dword)parameters.max_saved_days * 86400);
					if (left >= (dword)parameters.min_saved_hours * 3600)
					{
						settings->lease_date = now;
						settings->lease_time = left;
						settings->lease_address = field_8f0.value;
						settings->lease_mask = field_8f4.value;
						settings->lease_server = lease_server.value;
						memcpy(settings->lease_routers, field_908, sizeof(settings->lease_routers));
						memcpy(settings->lease_name_servers, field_8f8, sizeof(settings->lease_name_servers));
					}
				}
			}
		}
		result = 1;
	}
	irql.lower();
	return result;
}

long c_stack::function_3d99be(void *data, word number)
{
	s_settings *settings = (s_settings *)data;
	s_irql irql;
	irql.raise();
	long result = 0;
	port = number == 0 ? (word)0x20c : _byteswap_ushort(number);
	if (online_state >= 12 && online_state <= 14 && !is_empty(&lease_mac))
	{
		settings->port_mac = lease_mac;
		settings->port = number;
		state_flags |= 0x100;
		field_918 = lease_mac;
		field_91e = _byteswap_ushort(number);
		result = 1;
	}
	irql.lower();
	return result;
}

// asks for an address
void c_stack::function_3d9a57()
{
	s_packet *packet = function_3d0732('jTEN', 0x10040003, sizeof(s_lease_message) - 4 + 0xfc + 3, 0, 0, 0);
	if (packet == 0)
		return;
	s_lease_packet *lease = (s_lease_packet *)packet->function_3d03fe();
	s_lease_message *message = &lease->message;
	byte *options = message->options;
	memset(message, 0, 0x1ec);
	message->operation = 1;
	message->hardware_type = 1;
	message->hardware_size = 6;
	message->transaction = _byteswap_ulong(transaction);
	message->mac = mac;
	message->magic = 0x63538263;
	if (online_state == 4 || online_state == 13 || online_state == 14)
		message->client_address = field_8f0.value;
	byte *out = options;
	*out++ = 0x35;
	*out++ = 1;
	if (online_state == 4)
	{
		link_state |= 0x10000;
		*out++ = 8;
	}
	else
	{
		if (online_state == 9)
		{
			link_state |= 0x1000;
			*out++ = 1;
		}
		else if (online_state == 15)
		{
			link_state |= 0x40000;
			*out++ = 4;
		}
		else
		{
			link_state |= 0x4000;
			*out++ = 3;
		}
		if (host_name[0] != 0)
		{
			*out++ = 12;
			dword length = strlen(host_name);
			*out++ = (byte)length;
			memcpy(out, host_name, length);
			out += length;
		}
	}
	*out++ = 0x3d;
	*out++ = 7;
	*out++ = 1;
	*(s_mac *)out = mac;
	out += 6;
	if (online_state != 15)
	{
		*out++ = 0x3c;
		*out++ = 8;
		memcpy(out, "XBOX 1.0", 8);
		out += 8;
		*out++ = 0x37;
		if (online_state == 4)
		{
			*out++ = 1;
			*out++ = 6;
		}
		else
		{
			*out++ = 3;
			*out++ = 1;
			*out++ = 3;
			*out++ = 6;
		}
	}
	if (field_8f0.value != 0 && (online_state == 8 || online_state == 9 || online_state == 10 || online_state == 15))
	{
		*out++ = 0x32;
		*out++ = 4;
		*(dword *)out = field_8f0.value;
		out += 4;
	}
	if (lease_server.value != 0 && (online_state == 10 || online_state == 15))
	{
		*out++ = 0x36;
		*out++ = 4;
		*(dword *)out = lease_server.value;
		out += 4;
	}
	*out++ = 0xff;
	if (out < options + 0x3c)
		out = options + 0x3c;
	packet->size = (word)(out - options + 0x10c);
	lease->udp.source = 0x4400;
	lease->udp.destination = 0x4300;
	s_ip_address to(online_state == 13 ? lease_server.value : 0xffffffff);
	function_3d409b(packet, to, 17, 0);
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
		header->code = search ? 9 : 0x19;
		header->session = 0;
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
		s_ethernet_header *ethernet = (s_ethernet_header *)packet->function_3d03ea();
		s_ppp_data *data = (s_ppp_data *)(ethernet + 1);
		ethernet->destination = *to;
		ethernet->source = mac;
		ethernet->type = type;
		data->session = session;
		data->size = 0;
		data->version = 0x11;
		data->code = 0xa7;
		function_3dc87d(packet, 0);
	}
}

__forceinline long is_address(byte type)
{
	return type == 3 || type == 0x81 || type == 0x83;
}

// one option of a message, code: 1 = the other side asks, 2 = it agrees, 3 = it wants another value, 4 = it refuses.
// 0 = bad, 1 = unknown, 2 = other value wanted, 3 = good
long c_stack::function_3d9f44(const byte *option, word protocol, byte code, byte **answer, long apply)
{
	byte size = option[1];
	byte type = option[0];
	long of_link = protocol == 0x21c0;
	byte *out = answer != 0 ? *answer : 0;
	long result;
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
			result = 3;
			goto done;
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
			result = 3;
			goto done;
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
				result = 3;
				goto done;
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
	}
	else if (code == 1)
	{
		if (type == 3)
		{
			if (size != 6)
				goto bad;
			result = 3;
			goto done;
		}
	}
	else if (is_address(type))
	{
		s_ip_address *to;
		byte bit;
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
		{
bad:
			return 0;
		}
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
		result = 3;
		goto done;
	}
	return 1;
done:
	return result;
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
		s_ethernet_header *ethernet = (s_ethernet_header *)packet->function_3d03ea();
		s_ppp_data *data = (s_ppp_data *)(ethernet + 1);
		s_ppp_control *message = (s_ppp_control *)data->data;
		ethernet->destination = *to;
		ethernet->source = mac;
		ethernet->type = type;
		data->session = session;
		data->version = 0x11;
		data->code = 0;
		data->size = _byteswap_ushort(packet->size + 2);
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
	return out + out[1];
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
			out += out[1];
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
		}
		if (field_8f8[0].value == 0)
			link_state |= 0x1000000;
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

// 2 = offer, 5 = good, 6 = refused; others are not wanted
__forceinline bool find_type(s_lease_message *message, dword size, const byte **out)
{
	const byte *type;
	if (message->function_3d9c89(size, 0x35, 1, 0, (const byte **)&type, 0) && (*type == 2 || *type == 5 || *type == 6))
	{
		*out = type;
		return true;
	}
	return false;
}

__forceinline bool find_server(s_lease_message *message, dword size, s_ip_address **out)
{
	return message->function_3d9c89(size, 0x36, 4, 0, (const byte **)out, 0) && (*out)->function_3d0846();
}

__forceinline bool find_time(s_lease_message *message, dword size, const dword **out, const byte &least_minutes)
{
	return message->function_3d9c89(size, 0x33, 4, 0, (const byte **)out, 0) && _byteswap_ulong(**out) >= (dword)least_minutes * 60;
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
		if (!message->function_3d9c89(size, 1, 4, 0, (const byte **)&new_mask, 0) || !is_mask(*new_mask))
		{
			link_state |= 0x1000000;
			return;
		}
	}
	link_state |= 0x8000;
	if (online_state != 0xd && online_state != 0xe)
	{
		s_ip_address *to = field_908;
		byte code = 3;
		for (;;)
		{
			s_ip_address *out = to;
			dword room = 4;
			if (code != 3 || !(link_state & 4))
			{
				memset(to, 0, sizeof(field_908));
				s_ip_address *part;
				dword left;
				if (message->function_3d9c89(size, code, 4, 1, (const byte **)&part, &left))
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
		dword rest = size - 4;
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
				left = size - 4;
				while (left > 0)
				{
					byte option_size = option[1];
					function_3d9f44(option, protocol, message->code, 0, 1);
					option += option_size;
					left -= option_size;
				}
				link_state |= 0x8000;
				function_3da1ad(protocol, 2, message->id, message->data, size - 4, 0, 0, 0, 0, 0, 0, 0, 0, 0);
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
				left = rest;
				option = message->data;
				byte *out;
				if (unknown)
				{
					byte *data = message->data;
					out = data;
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
					if (*state == 3)
						*state = 1;
					return;
				}
				else
				{
					byte answer[0x1c];
					out = answer;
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
					if (*state == 3)
						*state = 1;
				}
			}
		}
		else
		{
			if (message->id != ppp_id || *state == 4 || unknown || other)
				return;
			ppp_id = ppp_next_id++;
			state_tries = 0;
			option = message->data;
			left = size - 4;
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
				goto accepted;
			else if (message->code == 4)
				goto refused;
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
accepted:
				if (online_state == 0x14)
					function_3da86a(0x15);
			}
			else if (message->code == 3)
			{
refused:
				function_3db0a1(0x80010000);
			}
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
void c_stack::function_3dbf00(s_packet *packet, dword type)
{
	if (online_state < 0x10 || (packet->flags & 0x1000000))
		return;
	s_ethernet_header *ethernet = (s_ethernet_header *)packet->function_3d03ea();
	s_ppp_data *message = (s_ppp_data *)packet->data;
	dword size = packet->size;
	if (type != 0x6488 && type != 0x133c)
	{
		if (message->code == 7 || message->code == 0x65)
		{
			long is_offer = message->code == 7;
			if ((is_offer && online_state != 0x11) || (!is_offer && online_state != 0x12))
				return;
			if (is_offer && ppp_old_session != 0 && memcmp(&ppp_old_mac, &ethernet->source, 6) == 0)
			{
				function_3da37f(&ethernet->source, _byteswap_ushort(_byteswap_ushort((word)type) + 1), ppp_old_session);
				ppp_old_session = 0;
			}
			link_state |= is_offer ? 0x8000 : 0x20000;
			if ((message->code == 7 && message->session != 0) || (message->code == 0x65 && message->session == 0))
			{
				link_state |= 0x800000;
				return;
			}
			s_tag *name = 0;
			s_tag *service = 0;
			s_tag *unique = 0;
			s_tag *cookie = 0;
			s_tag *relay = 0;
			s_tag *first = (s_tag *)&message->protocol;
			s_tag *tag = first;
			dword total = size - 6;
			dword left = size - 6;
			dword tag_size;
			dword wanted_size = strlen(ppp_service);
			while (left > 0)
			{
				if (left < 4)
					goto bad;
				left -= 4;
				const char *content = (const char *)(tag + 1);
				tag_size = _byteswap_ushort(tag->size);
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
						if ((wanted_size == 0 && (service == 0 || _byteswap_ushort(service->size) == 0))
							|| (wanted_size != 0 && function_3d9596(ppp_service, wanted_size, content, tag_size)))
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
					memcpy(offer->name, text, text_size > sizeof(offer->name) - 1 ? sizeof(offer->name) - 1 : text_size);
					s_tag *part = first;
					left = total;
					while (left > 0)
					{
						if (left < 4)
							break;
						left -= 4;
						const char *content = (const char *)(part + 1);
						tag_size = _byteswap_ushort(part->size);
						if (tag_size > left)
							break;
						left -= tag_size;
						if (part->type == 0)
							break;
						if (part->type == 0x101)
						{
							offer->services[offer->service_count] = offer->service_names[offer->service_count];
							memcpy(offer->services[offer->service_count], content, tag_size > sizeof(offer->service_names[0]) - 1 ? sizeof(offer->service_names[0]) - 1 : tag_size);
							if (++offer->service_count == 8)
								break;
						}
						part = (s_tag *)((byte *)(part + 1) + tag_size);
					}
					dword offer_count = ppp_offers->count + 1;
					ppp_offers->count = offer_count;
					if (offer_count == parameters.max_ppp_offers)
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
					memcpy(ppp_offers->parts + cookie_size + service_size, relay, relay_size);
				ppp_mac = ethernet->source;
				function_3da4de(0x12, 0);
				return;
			}
			ppp_session = message->session;
			ppp_type = state_flags & 0x80 ? 0x133c : 0x6488;
			state_flags |= 8;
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
		function_3da37f(&ethernet->source, (word)type, message->session);
		return;
	}
	if (memcmp(&ethernet->source, &ppp_mac, 6) != 0)
	{
		function_3da37f(&ethernet->source, (word)type, message->session);
		return;
	}
	if (ppp_type != (word)type)
	{
		function_3da37f(&ethernet->source, (word)type, message->session);
		return;
	}
	if (ppp_session != message->session)
	{
		function_3da37f(&ethernet->source, (word)type, message->session);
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
