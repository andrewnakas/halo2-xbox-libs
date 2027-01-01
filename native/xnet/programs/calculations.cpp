// The program of the run `calculations`: calls the functions of the library that only compute, each many times with made-up inputs, and notes a short
// number for every few calls that depends on all that came out. The original gets the same calls in the emulator, so equal notes mean equal
// results. All messages in here are whole and good; the names and addresses that a program can pass are also wrong ones. Begin with calculations at
// the end.
#include "console.h"
#include "key_exchange.h"

long __stdcall find_dhcp_option(const byte *options, dword size, byte code, dword wanted, long several, const byte **out, dword *out_size, byte *overload);

// ---- made-up inputs, the same in every run

static dword g_random = 1;

static dword any_number()
{
	g_random = g_random * 1664525 + 1013904223;
	return g_random >> 8;
}
static dword any_number(dword limit) { return any_number() % limit; }    // never two of them in one expression: compilers differ in which comes first

static void fill(void *data, dword size)
{
	for (byte *out = (byte *)data; size > 0; size--)
		*out++ = (byte)any_number();
}

// ---- what comes out

// The checksum FNV-1a, with its public numbers
const dword k_sum_start = 0x811c9dc5, k_sum_factor = 0x1000193;
static dword g_sum;

static void add(const void *data, dword size)
{
	for (const byte *in = (const byte *)data; size > 0; size--)
		g_sum = (g_sum ^ *in++) * k_sum_factor;
}
static void add(dword number) { add(&number, sizeof(number)); }

// Notes the number for the last calls and begins a new one. `turn`: which of the turns of the group it was.
static void tell(const char *group, dword turn)
{
	note("%s, turn %u: %x", group, turn, g_sum);
	g_sum = k_sum_start;
}

// ---- the groups

// Names as a program gives them, and as they lie in the messages.
static void names()
{
	static const char *const k_names[] = { "", ".", "a", "a.", "www.name.example", "www..example", ".example", "WWW.Name.Example", "www" };
	s_wire_name wire, other;
	for (dword i = 0; i < 400; i++)
	{
		char text[300];
		dword length = 0;
		if (i < sizeof(k_names) / sizeof(k_names[0]))
			while ((text[length] = k_names[i][length]) != 0)
				length++;
		else
		{
			// parts of 1 to 66 letters, more than 63 are too many, up to 280 letters in all
			dword limit = any_number(280);
			while (length < limit)
			{
				dword longest = any_number(8) ? 20 : 66;
				for (dword part = 1 + any_number(longest); part > 0 && length < 285; part--)
				{
					char first = any_number(2) ? 'a' : 'A';
					text[length++] = (char)(first + any_number(26));
				}
				text[length++] = '.';
			}
			if (any_number(2) && length > 0)
				length--;
			text[length] = 0;
		}
		long good = wire.encode(text);
		add(good);
		add(wire.size());
		add(wire.labels, wire.size());
		if (i % 50 == 49)
			tell("names", i / 50);
		if (!good || wire.size() > 240)
			continue;
		// a message with this name behind a head of 12 bytes, then one letter and the rest of the name by a pointer
		byte message[600];
		memset(message, 0, sizeof(message));
		memcpy(message + 12, wire.labels, wire.size());
		byte *second = message + 12 + wire.size();
		second[0] = 1;
		second[1] = 'x';
		second[2] = 0xc0;
		second[3] = 12;
		const byte *end = second + 10;
		const byte *after = other.decode(message, end, message + 12);
		add(after - message);
		add(other.labels, other.size());
		add(other.matches(wire.labels));
		after = other.decode(message, end, second);
		add(after - message);
		add(other.labels, other.size());
		add(other.matches(wire.labels));
		add(wire.matches((const byte *)"\3www\4name\0"));
	}
	tell("names", 8);
}

// Addresses as text and as numbers.
static void addresses()
{
	static const char *const k_texts[] = { "192.0.2.1", "0", "", "255.255.255.255", "1.2.3", "1.2", "127.1", "0x7f.1", "0x7f000001", "017.1", "08",
		" 1 . 2 . 3 . 4",
		"1.2.3.4.5", "1.2.3.4 ", "300.1.1.1", "1.2.3.x", "a", "0x", "4294967296", "1..2", "0xC0.0X0.0xaB.0xfF", "0xABCDEF01", "0x9a", "0xG1", "0x1g" };
	for (dword i = 0; i < sizeof(k_texts) / sizeof(k_texts[0]); i++)
		note("inet_addr(\"%s\"): %x", k_texts[i], inet_addr(k_texts[i]));
	for (dword i = 0; i < 2000; i++)
	{
		dword number = any_number() << 8;
		s_ip_address address(number ^ any_number());
		if (i % 4 == 0)
			((byte *)&address)[0] = (byte)(i % 16 ? 224 + any_number(32) : any_number(2) * 127);
		add(address.is_host());
		add(address.class_mask().value);
		add(address.is_made_up());
		word source = htons((word)(990 + any_number(300)));
		add(port_size(source, htons((word)(990 + any_number(300)))));
		if (i % 500 == 499)
			tell("addresses", i / 500);
	}
	add(port_size(htons(1000), htons(1000)));
	tell("addresses", 4);
}

// How packets are laid out: every type, with 0 to 40 bytes of data and with clear parts, and where their parts lie.
static void packets()
{
	for (dword type = k_packet_other; type <= k_packet_secure_split; type++)
	{
		for (dword size = 0; size <= 40; size++)
			for (dword ports = 0; ports < 3; ports++)
			{
				dword clear_size = type == k_packet_secure_split ? any_number(20) : 0;
				s_packet *packet = g_network_stack->packet_allocate(k_udp_packet_tag, type | PACKET_SET_PORT_SIZE(ports), size, clear_size, 0, 0);
				memset(packet->data, 0, packet->size);
				add(packet->size);
				add(packet->flags);
				if (type < k_packet_ip)
				{
					g_network_stack->packet_free(packet);
					continue;
				}
				add(packet->transport_header() - packet->data);
				add(packet->data - packet->ethernet_header());
				if (type >= k_packet_message)
				{
					dword parts[5];
					byte code = 0, units = 0;
					packet->get_parts(&parts[0], &parts[1], &parts[2], &parts[3], &parts[4], &code, &units);
					add(parts, sizeof(parts));
					add(code);
					add(units);
				}
				if (type == k_packet_secure_split)
					add(packet->clear_payload() - packet->data);
				if (type != k_packet_message && type != k_packet_ip)
				{
					add(packet->payload() - packet->data);
					// ports that fit into so many bytes
					word source = htons((word)(ports == 0 ? 1000 : ports == 1 ? 1000 + any_number(256) : any_number(0x10000)));
					packet->set_ports(source, htons((word)(1000 + (ports ? any_number(256) : 0))));
					if (type == k_packet_tcp || type == k_packet_secure_tcp)
						add(packet->tcp_fields() - packet->data);
					add(packet->data, packet->size);
				}
				g_network_stack->packet_free(packet);
			}
		tell("packets of type", type);
	}
}

// ---- rows of parts, each with its kind and its size

// The attributes of the messages that open a channel.
static void attributes()
{
	byte row[6 * (sizeof(s_attribute) + 23 * 4)];
	dword size = 0;
	memset(row, 0, sizeof(row));
	for (dword count = any_number(6); count > 0; count--)
	{
		s_attribute *attribute = (s_attribute *)(row + size);
		attribute->type = (word)(k_attribute_number + any_number(8));
		attribute->size = (word)(sizeof(s_attribute) + any_number(24) * 4);
		fill(attribute + 1, attribute->size - sizeof(s_attribute));
		size += attribute->size;
	}
	add(attributes_are_whole((const s_attribute *)row, size));
	for (word type = k_attribute_number; type < k_attribute_number + 8; type++)
	{
		const byte *found = (const byte *)find_attribute((const s_attribute *)row, size, type);
		add(found != 0 ? found - row : 0xffffffff);
	}
}

// The options of TCP: nothing, the size of the segments, or one that the library does not know; behind the last one maybe the end.
static void tcp_options()
{
	byte row[4 * 10];
	dword size = 0;
	for (dword count = any_number(4); count > 0; count--)
	{
		dword kind = any_number(3);
		if (kind == 0)
			row[size++] = k_tcp_option_none;
		else if (kind == 1)
		{
			row[size++] = k_tcp_option_segment_size;
			row[size++] = k_segment_size_option_size;
			row[size++] = (byte)any_number(8);
			row[size++] = (byte)any_number();
		}
		else
		{
			dword length = 2 + any_number(8);
			row[size] = (byte)(3 + any_number(6));
			row[size + 1] = (byte)length;
			fill(row + size + 2, length - 2);
			size += length;
		}
	}
	row[size] = k_tcp_option_end;
	dword most = 0;
	add(g_network_stack->tcp_read_options(row, size + any_number(2), &most));
	add(most);
}

// The options of DHCP (RFC 2132): between some of them a 0, which has no size, and 255 at the end.
static void dhcp_options()
{
	byte row[8 * 15 + 1];
	dword size = 0;
	for (dword count = any_number(8); count > 0; count--)
	{
		dword length = 1 + any_number(12);
		if (any_number(4) == 0)
			row[size++] = 0;
		row[size++] = (byte)(1 + any_number(60));
		row[size++] = (byte)length;
		fill(row + size, length);
		size += length;
	}
	row[size++] = 0xff;
	for (dword code = 1; code <= 60; code++)
	{
		const byte *found = row;
		dword found_size = 0;
		byte overload = 0;
		add(find_dhcp_option(row, size, (byte)code, 1 + code % 4, code % 2, &found, &found_size, &overload));
		add(found - row);
		add(found_size);
		add(overload);
	}
}

static void rows()
{
	for (dword i = 0; i < 600; i++)
	{
		attributes();
		tcp_options();
		dhcp_options();
		if (i % 100 == 99)
			tell("rows", i / 100);
	}
}

// Digests: SHA-1 and MD5 of data in pieces, and signatures with a key.
static void digests()
{
	static byte data[2000];
	for (dword i = 0; i < 300; i++)
	{
		byte key[k_key_size], digest[k_digest_size], twelve[12];
		dword size = i < 140 ? i : any_number(sizeof(data));
		dword cut = any_number(size + 1);
		dword second = any_number(size - cut + 1);
		fill(data, size);
		fill(key, sizeof(key));
		sha1_digest(data, cut, data + cut, second, data + cut + second, size - cut - second, digest, sizeof(digest));
		add(digest, sizeof(digest));
		hmac_digest(key, sizeof(key), data, cut, data + cut, size - cut, twelve, sizeof(twelve));
		add(twelve, sizeof(twelve));
		add(hmac_is_right(key, sizeof(key), data, cut, data + cut, size - cut, twelve, sizeof(twelve)));
		twelve[any_number(12)] ^= 1 << any_number(8);
		add(hmac_is_right(key, sizeof(key), data, cut, data + cut, size - cut, twelve, sizeof(twelve)));
		s_md5 md5;
		memset(&md5, 0, sizeof(md5));
		add(md5_start(&md5));
		add(md5_add(&md5, data, cut));
		add(md5_add(&md5, data + cut, size - cut));
		add(md5_finish(&md5));
		add(md5.digest, sizeof(md5.digest));
		if (i % 50 == 49)
			tell("digests", i / 50);
	}
	s_md5 md5;
	md5_start(&md5);
	md5_add(&md5, "abc", 3);
	md5_finish(&md5);
	note("MD5 of abc begins with %x", htonl(*(dword *)md5.digest));    // RFC 1321: 90015098
}

// The cipher of the channels, and the start value that it gets for each packet.
static void ciphers()
{
	for (dword i = 0; i < 200; i++)
	{
		byte key[k_triple_des_key_size], data[256], plain[256];
		s_block8 vector, feedback;
		dword size = any_number(sizeof(data) / 8 + 1) * 8;
		dword key_size = any_number(2) ? k_des_key_size : k_triple_des_key_size;
		fill(key, sizeof(key));
		fill(data, sizeof(data));
		fill(&vector, sizeof(vector));
		memcpy(plain, data, sizeof(data));
		g_network_stack->packet_vector(&vector, any_number(), &feedback);
		add(&feedback, sizeof(feedback));
		g_network_stack->cipher_run(1, key, key_size, &feedback, data, size);      // encrypts,
		add(data, sizeof(data));
		g_network_stack->cipher_run(0, key, key_size, &feedback, data, size);      // and decrypts
		add(memcmp(data, plain, sizeof(data)) == 0);
		if (i % 50 == 49)
			tell("ciphers", i / 50);
	}
}

// All of a channel but the pointers in it, which are not equally long on all processors.
static void add(const s_channel *channel)
{
	add(channel, OFFSET_OF(s_channel, waiting));
	add(&channel->nonce, OFFSET_OF(s_channel, key) - OFFSET_OF(s_channel, nonce));
	add(&channel->console, OFFSET_OF(s_channel, direct_key) - OFFSET_OF(s_channel, console));
}

// The keys: those made from the secret of a key, and those of a channel, for the side that asks and for the one that answers.
static void keys()
{
	for (dword i = 0; i < 60; i++)
	{
		s_block8 id;
		byte secret[k_key_size], hash_key[k_key_size], cipher_key[k_triple_des_key_size];
		static const byte k_kinds[] = { k_key_local, k_key_online, k_key_direct };
		fill(&id, sizeof(id));
		*(byte *)&id = (byte)((*(byte *)&id & 0x1f) | k_kinds[i % 3]);
		fill(secret, sizeof(secret));
		g_network_stack->key_derive(&id, secret, hash_key, sizeof(hash_key), cipher_key, sizeof(cipher_key));
		add(hash_key, sizeof(hash_key));
		add(cipher_key, sizeof(cipher_key));

		static s_channel channel;
		s_console_address own;
		memset(&channel, 0, sizeof(channel));
		fill(&channel.nonce, sizeof(channel.nonce));
		fill(&channel.answer_nonce, sizeof(channel.answer_nonce));
		fill(&channel.console, sizeof(channel.console));
		fill(&own, sizeof(own));
		byte private_number[k_exchange_size], public_number[k_exchange_size], other_number[k_exchange_size], seed[k_key_size];
		fill(private_number, sizeof(private_number));
		fill(public_number, sizeof(public_number));
		fill(other_number, sizeof(other_number));
		other_number[k_exchange_size - 1] &= 0x7f;    // below the prime
		fill(seed, sizeof(seed));
		add(is_weak_number(other_number));
		for (long initiator = 0; initiator < 2; initiator++)
		{
			channel.flags = i % 2 ? k_channel_online : k_channel_local;
			g_network_stack->channel_derive_keys(&channel, &own, secret, sizeof(secret), private_number, public_number, other_number, initiator);
			add(&channel);
			g_network_stack->channel_derive_direct_keys(&channel, secret, sizeof(secret), seed, sizeof(seed), initiator);
			add(&channel);
		}
		if (i % 15 == 14)
			tell("keys", i / 15);
	}
	// the numbers that are not taken: 0, 1, the prime less one and everything above
	byte number[k_exchange_size];
	memset(number, 0, sizeof(number));
	for (long i = 0; i < 4; i++, number[0]++)
		add(is_weak_number(number));
	for (long i = -3; i < 3; i++)
	{
		static const dword k_prime_end = 0xffffffff;
		memset(number, 0xff, sizeof(number));
		*(dword *)number = k_prime_end + i;
		add(is_weak_number(number));
	}
	// and the prime itself with a little more or less at each place
	for (dword i = 0; i < k_exchange_size / sizeof(dword); i++)
		for (long more = -1; more <= 1; more += 2)
		{
			memcpy(number, g_exchange_prime, sizeof(number));
			((dword *)number)[i] += more;
			add(is_weak_number(number));
		}
	tell("keys", 4);
}

// The stack's own memory: blocks are taken and given back in a made-up order; where they lie and what is free at the end.
static void memory()
{
	void *blocks[60];
	memset(blocks, 0, sizeof(blocks));
	for (dword i = 0; i < 3000; i++)
	{
		dword place = any_number(60);
		if (blocks[place] != 0)
		{
			g_network_stack->heap_free(blocks[place]);
			blocks[place] = 0;
		}
		else
		{
			dword size = any_number(4) ? any_number(200) : any_number(3000);
			byte *block = (byte *)g_network_stack->heap_allocate(size, k_udp_packet_tag);
			blocks[place] = block;
			add(block != 0 ? block - g_network_stack->heap : 0);
			if (block != 0)
				memset(block, 0xaa, size);
		}
		if (i % 500 == 499)
			tell("memory", i / 500);
	}
	for (dword i = 0; i < 60; i++)
		g_network_stack->heap_free(blocks[i]);
	for (s_heap_block *block = (s_heap_block *)g_network_stack->heap; (byte *)block < g_network_stack->heap_end; block += block->size)
	{
		add(block->size);
		add(block->previous_size);
		add(block->used);
	}
	tell("memory", 6);
}

// An address of one of the three networks for examples: 192.0.2, 198.51.100 or 203.0.113, and one of 16 machines in it.
static dword near_address()
{
	static const dword k_networks[] = { ADDRESS(192, 0, 2, 0), ADDRESS(198, 51, 100, 0), ADDRESS(203, 0, 113, 0) };
	dword result = k_networks[any_number(3)];
	((byte *)&result)[3] = (byte)(any_number(4) << 6);
	((byte *)&result)[3] += (byte)any_number(4);
	return result;
}

// Which router leads to an address.
static void routes()
{
	static const dword k_masks[] = { 0, 0xff, 0xffff, 0xffffff, 0xffffffff, 0xf0ffff, 0xc0ffffff };
	for (dword i = 0; i < 400; i++)
	{
		if (i % 8 == 0)               // few routes at a time, so that also those with short masks are asked for
			g_network_stack->route_remove_all();
		dword mask = k_masks[any_number(sizeof(k_masks) / sizeof(k_masks[0]))];
		dword destination = near_address() & mask, gateway = ADDRESS(203, 0, 113, any_number(256));
		g_network_stack->route_add(destination, mask, gateway, k_route_default, (word)any_number(4));
		for (dword j = 0; j < 10; j++)
		{
			s_route *route = g_network_stack->route_find(near_address());
			add(route != 0 ? route->gateway : 0);
			if (route != 0)
				g_network_stack->route_release(route);
		}
		if (i % 100 == 99)
			tell("routes", i / 100);
	}
}

// Buffers in pieces, texts of the settings, the window of a stream, and sorting.
static void odds_and_ends()
{
	static const char *const k_words[] = { "", "north", "North", "north-1", "north-2", "south", "n" };
	for (dword i = 0; i < 400; i++)
	{
		char pieces[3][40], out[120], to[24];
		s_buffer buffers[3];
		for (dword j = 0; j < 3; j++)
		{
			fill(pieces[j], sizeof(pieces[j]));
			buffers[j].data = (byte *)pieces[j];
			buffers[j].size = any_number(41);
		}
		memset(out, 0, sizeof(out));
		add(buffers_size(buffers, 3));
		dword offset = any_number(130);
		buffers_read(buffers, 3, offset, (byte *)out, any_number(121));
		add(out, sizeof(out));

		char text[32];
		memset(text, 0, sizeof(text));
		for (dword length = any_number(32), j = 0; j < length; j++)
			text[j] = (char)('a' + any_number(26));
		memset(to, 0, sizeof(to));
		add(g_network_stack->copy_text(to, sizeof(to), text, sizeof(text)));
		add(to, sizeof(to));
		const char *a = k_words[any_number(7)];
		const char *b = k_words[any_number(7)];
		add(g_network_stack->same_name_first_half(a, strlen(a), b, strlen(b)));

		static s_socket socket;
		socket.receive_next = any_number(2) ? any_number() : 0xffffff80 + any_number(256);    // often near the place where the numbers start over
		socket.receive_window = any_number(3) ? any_number(0x10000) : 0;
		dword start = socket.receive_next + any_number(0x3000) - 0x1000, from = 0, last = 0;
		dword end = start + (any_number(3) ? any_number(1500) : 0);
		add(g_network_stack->tcp_clip_to_window(&socket, start, end, &from, &last));
		add(from);
		add(last);

		dword numbers[40], count = 1 + any_number(40);
		fill(numbers, sizeof(numbers));
		g_network_stack->sort(numbers, count);
		add(numbers, count * sizeof(dword));
		add(g_network_stack->median(numbers, count));
		int64 difference = (int64)any_number() * 100;
		add(counter_to_microseconds(&difference));
		dword sum = any_number(0x10000), place = any_number(4);
		add(checksum_add_3dfe90(sum, pieces[0] + place, any_number(36)));
		if (i % 50 == 49)
			tell("odds and ends", i / 50);
	}
}

void calculations()
{
	g_sum = k_sum_start;
	names();
	addresses();
	packets();
	rows();
	digests();
	ciphers();
	keys();
	memory();
	odds_and_ends();
	routes();
}
