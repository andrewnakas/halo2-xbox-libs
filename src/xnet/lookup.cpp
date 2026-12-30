// Names (DNS, RFC 1035): questions to the name servers and their answers. Begin with start_lookup, then lookup_receive; the
// methods of s_wire_name at the end write and read names as they are in the messages.
// @flags /O1 /Oi /Ob1
#include "xnet.h"
#include "atomic_numbers.h"
#include "layout_checks.h"

struct s_label                    // a part of a name
{
	byte size;
	char text[1];

	const s_label *next() const { return (const s_label *)(text + size); }
	bool last() const { return size == 0; }
};
CHECK_SIZE(s_label, 0x2);

extern "C" int __cdecl _strnicmp(const char *, const char *, unsigned int);    // src/libcmt/strings.cpp

extern "C" unsigned int __cdecl strlen(const char *);
#pragma intrinsic(strlen)

enum                              // numbers in the messages of RFC 1035
{
	k_name_is_answer = 0x8000,    // s_name_message::flags
	k_name_kind = 0x7800,         // 0 = a usual question
	k_name_recurse = 0x100,       // the server is to ask others if it does not know the answer
	k_name_result = 0xf,
	k_name_unknown = 3,           // a result: there is no such name
	k_name_type_address = 1,
	k_name_class_internet = 1,
	k_longest_name = 255,
	k_longest_label = 63,
	k_label_is_pointer = 0xc0,    // these two bits in the place of a size; the place in the message is told by
	k_pointer_high_bits = 0x3f,   // the rest of that byte and the byte after it
};
enum                              // sizes in the messages
{
	k_question_tail_size = 2 * sizeof(word),    // after the name of a question: type and class
	k_answer_head_size = 3 * sizeof(word) + sizeof(dword),    // after the name of an answer: type, class, how long it is good, size of the content
};

struct s_name_message             // the names and answers follow
{
	word id;
	word flags;                   // 0x2: in network order, as the others
	word question_count;          // 0x4
	word answer_count;            // 0x6
	word authority_count;         // 0x8: of two more parts, which are not looked at
	word additional_count;
};
CHECK_SIZE(s_name_message, 0xc);

// Starts to ask the name servers for the addresses of a name. `out` gets the place of the result, which the caller frees with
// free_lookup: its status is WSAEINPROGRESS until the lookup ends, with 0 or an error; then `event` is set, if it is not 0.
// Returns 0 if the lookup has begun, WSAEFAULT if it is not a good name, WSASYSCALLFAILURE if `event` is no event, or WSAENOBUFS.
// @retail 0x3d7084
long c_stack::start_lookup(const char *name, HANDLE event, s_lookup_result **out)
{
	s_wire_name wire;
	if (!wire.encode(name))
		return WSAEFAULT;
	dword size = wire.size();
	s_lookup *lookup = (s_lookup *)heap_allocate_zero(size + sizeof(s_lookup), k_lookup_tag);
	if (lookup == 0)
		return WSAENOBUFS;
	if (event != 0)
	{
		lookup->event = reference_event(event);
		if (lookup->event == 0)
		{
			heap_free(lookup);
			return WSASYSCALLFAILURE;
		}
	}
	memcpy(lookup + 1, &wire, size);
	lookup->id = _byteswap_ushort((word)increment(&packet_id));
	lookup->name = (s_wire_name *)(lookup + 1);
	initialize_timer(&lookup->timer, &c_stack::lookup_timed_out);
	lookup->waiting = 1;
	lookup->result.status = WSAEINPROGRESS;
	*out = &lookup->result;
	s_irql irql;
	irql.raise();
	lookup->next = lookups;
	lookups = lookup;
	lookup_ask(lookup);
	irql.lower();
	return 0;
}

// Frees a lookup by its result, also while it still waits. Returns 0, or WSAEINVAL if there is none.
// @retail 0x3d6cf8
long c_stack::free_lookup(const s_lookup_result *result)
{
	long error;
	s_irql irql;
	irql.raise();
	s_lookup **link = &lookups;
	s_lookup *lookup;
	while ((lookup = *link) != 0)
	{
		if (result == &lookup->result)
			break;
		link = &lookup->next;
	}
	if (lookup == 0)
		error = WSAEINVAL;
	else
	{
		timer_set(&lookup->timer, k_never);
		if (lookup->event != 0)
			ObfDereferenceObject(lookup->event);
		*link = lookup->next;
		heap_free(lookup);
		error = 0;
	}
	irql.lower();
	return error;
}

// Sends the question to the next name server and starts the timer for the answer. The lookup ends with WSAHOST_NOT_FOUND if we
// know no name server. Without memory for the packet no timer runs anymore: then only a late answer to an earlier question ends
// the lookup, or the caller, who frees it.
// @retail 0x3d6d6b
void c_stack::lookup_ask(s_lookup *lookup)
{
	dword count = 0;
	while (count < k_most_name_servers && name_servers[count].value != 0)
		count++;
	if (count == 0)
	{
		lookup_finish(lookup, WSAHOST_NOT_FOUND);
		return;
	}
	s_ip_address server = name_servers[lookup->tries % count];
	dword size = lookup->name->size();
	s_packet *packet = packet_allocate(k_question_packet_tag, k_packet_plain | k_packet_from_heap | k_packet_udp,
		sizeof(s_name_message) + size + k_question_tail_size, 0, 0, 0);
	if (packet == 0)
		return;
	s_udp_header *udp = (s_udp_header *)packet->transport_header();
	s_name_message *message = (s_name_message *)(udp + 1);
	udp->source = k_lookup_port;
	byte *question = (byte *)(message + 1);
	udp->destination = k_dns_port;
	memset(udp + 1, 0, sizeof(*message));
	message->id = lookup->id;
	message->flags = _byteswap_ushort(k_name_recurse);
	message->question_count = _byteswap_ushort(1);
	memcpy(question, lookup->name, size);
	question += size;
	((word *)question)[0] = _byteswap_ushort(k_name_type_address);
	((word *)question)[1] = _byteswap_ushort(k_name_class_internet);
	timer_set_before(&lookup->timer, SECONDS(parameters.lookup_seconds));
	send_ip_packet(packet, server, k_protocol_udp, 0);
}

// Returns how many bytes of a message are left from `from` on; `end` is the place after its last byte.
inline dword bytes_left(const byte *from, const byte *end)
{
	return end - from;
}

// Takes an answer of a name server: up to k_lookup_address_count addresses, with which the lookup ends, or that there is no such
// name. Any other answer is ignored, and the lookup goes on.
// @retail 0x3d6e80
void c_stack::lookup_receive(s_packet *packet, s_udp_header *udp, dword size)
{
	if ((packet->flags & k_packet_broadcast) || ((s_ip_header *)packet->data)->destination.value == k_address_everybody)
		return;
	s_name_message *message = (s_name_message *)(udp + 1);
	if (size < sizeof(*message))
		return;
	word flags = _byteswap_ushort(message->flags);
	if (!(flags & k_name_is_answer) || (flags & k_name_kind))
		return;
	if (message->question_count != _byteswap_ushort(1))
		return;
	s_lookup *lookup;
	for (lookup = lookups; lookup != 0; lookup = lookup->next)
		if (lookup->id == message->id)
			break;
	if (lookup == 0 || !lookup->waiting)
		return;
	if ((flags & k_name_result) == k_name_unknown)
	{
		lookup_finish(lookup, WSAHOST_NOT_FOUND);
		return;
	}
	if ((flags & k_name_result) != 0)
		return;
	const byte *end = (const byte *)message + size;
	const byte *part = (const byte *)(message + 1);
	s_wire_name name;
	if (part - end == 0)          // no question in it; a difference only for the code of the comparison (docs/STEERED.md)
		return;
	part = name.decode(message, end, part);
	if (part == 0)
		return;
	if (bytes_left(part, end) < k_question_tail_size)
		return;
	part += k_question_tail_size;
	if (!name.matches(lookup->name->labels))
		return;
	// the answers; one may be an address or something else, such as another name
	long found = 0;
	for (word answers = _byteswap_ushort(message->answer_count); answers > 0; answers--)
	{
		part = name.decode(message, end, part);
		if (part == 0)
			return;
		if (bytes_left(part, end) < k_answer_head_size)
			return;
		word type = *(const word *)part;
		part += sizeof(type);
		word answer_class = *(const word *)part;
		part += sizeof(answer_class) + sizeof(dword);    // and how long the answer is good
		word content_size = _byteswap_ushort(*(const word *)part);
		part += sizeof(content_size);
		if (end - part < content_size)
			return;
		if (_byteswap_ushort(type) == k_name_type_address && _byteswap_ushort(answer_class) == k_name_class_internet && content_size == sizeof(dword))
		{
			lookup->result.addresses[found++] = *(const dword *)part;
			if (found == k_lookup_address_count)
				break;
		}
		part += content_size;
	}
	if (found != 0)
	{
		lookup->result.count = found;
		lookup_finish(lookup, 0);
	}
}

// Asks again when no answer came in time, or gives up after the last try.
// @retail 0x3d705c
void c_stack::lookup_timed_out(s_timer *timer)
{
	s_lookup *lookup = AROUND(s_lookup, timer, timer);
	if (++lookup->tries >= parameters.lookup_tries)
		lookup_finish(lookup, WSAETIMEDOUT);
	else
		lookup_ask(lookup);
}

// Ends a lookup: stores its status and wakes who waits for it.
// @retail 0x3d6cc7
void c_stack::lookup_finish(s_lookup *lookup, dword status)
{
	lookup->result.status = status;
	lookup->waiting = 0;
	timer_set(&lookup->timer, k_never);
	if (lookup->event != 0)
		KeSetEvent(lookup->event, 1, 0);
}

// Writes a name in the form of the messages: "www.name.com" becomes 3 "www" 4 "name" 3 "com" 0. A good name has 1 to 253 bytes, and
// each part between the dots 1 to 63; a dot at the end is allowed. For any other the result is false, and `labels` an empty name.
// @retail 0x3d6b06
long s_wire_name::encode(const char *name)
{
	long good = 0;
	byte *label = labels;
	dword size = strlen(name);
	if (size + 2 <= k_longest_name)
	{
		// takes the name over with a dot in front; then each dot becomes the size of the part after it
		labels[0] = '.';
		memcpy(labels + 1, name, size + 1);
		while (*label != 0)
		{
			byte *end = label + 1;
			while (*end != 0 && *end != '.')
				end++;
			dword count = end - label - 1;
			if (count > k_longest_label)
			{
				*end = 0;
				goto failed;
			}
			if (count == 0 && *end != 0)
				goto failed;
			*label = (byte)count;
			label = end;
		}
		if (labels[0] != 0)
			good = 1;
	}
failed:
	if (!good)
	{
		labels[0] = 0;
		return 0;
	}
	return 1;
}

// Reads a name out of a message, from `from` on. Returns the place after it in the message, or 0 if the name is damaged. Where a
// part of the name should begin, there may be a pointer instead: a byte with its two highest bits set and one more, which give an
// earlier place in the message where the name goes on. The name then ends after the first such pointer, else after its 0. The size of
// a part is tested against the room for the name, but not against the end of the message.
// @retail 0x3d6b8c
const byte *s_wire_name::decode(const void *message, const byte *end, const byte *from)
{
	const byte *after = 0;
	const byte *start = from;
	byte *out = labels;
	const byte *last = labels + k_longest_name;
	while (start >= (const byte *)message && start < end)
	{
		const byte *in = start;
		byte count = *in++;
		while ((count & k_label_is_pointer) != k_label_is_pointer)
		{
			if ((count & k_label_is_pointer) != 0)
				goto failed;
			if (last - out <= count)
				goto failed;
			*out++ = count;
			if (count > 0)
			{
				memcpy(out, in, count);
				out += count;
				in += count;
				count = *in++;
			}
			else
				return after != 0 ? after : in;
		}
		if (bytes_left(in, end) == 0)
			goto failed;
		word offset = ((count & k_pointer_high_bits) << 8) | *in;
		if (after == 0)
			after = in + 1;
		end = start;
		start = (const byte *)message + offset;
	}
failed:
	labels[0] = 0;
	return 0;
}

// Returns the size of the name with the 0 at its end.
// @retail 0x3d6c63
dword s_wire_name::size()
{
	dword size = 1;
	const byte *label = labels;
	byte count;
	while ((count = *label) != 0)
	{
		size += count + 1;
		label += count + 1;
	}
	return size;
}

// Compares two names without regard to case, but only as far as the shorter one goes: "www" matches "www.name.com". True if they
// match.
// @retail 0x3d6c7a
long s_wire_name::matches(const byte *other)
{
	const s_label *a = (const s_label *)labels;
	const s_label *b = (const s_label *)other;
	while (!a->last() && !b->last())
	{
		if (a->size != b->size || _strnicmp(a->text, b->text, a->size) != 0)
			return 0;
		a = a->next();
		b = b->next();
	}
	return 1;
}
