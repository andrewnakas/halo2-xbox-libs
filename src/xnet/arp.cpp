// The neighbors on the local network and their hardware addresses (ARP, RFC 826). Begin with arp_find, which output_run
// (output.cpp) asks where to send a packet; arp_receive learns the addresses.
// @flags /O1 /Oi /Ob1
#include "xnet.h"
#include "layout_checks.h"

#pragma pack(push, 1)
struct s_arp_message
{
	word hardware;
	word protocol;                // 0x2
	byte hardware_size;           // 0x4
	byte protocol_size;           // 0x5
	word operation;               // 0x6
	s_mac sender_mac;             // 0x8
	dword sender;                 // 0xe
	s_mac target_mac;             // 0x12
	dword target;                 // 0x18
};
CHECK_SIZE(s_arp_message, 0x1c);
#pragma pack(pop)

enum
{
	k_arp_request = 0x100,        // in network order
	k_arp_reply = 0x200,
	k_arp_ethernet = 0x100,       // kinds of hardware
	k_arp_ieee_802 = 0x600,
};

// Finds the entry of a neighbor. If there is none, `create` (k_neighbor_...) says whether to return 0, to make an entry, or to
// make one and ask the neighbor at once. A new entry goes to a free one of the five places where the address may be. If none
// is free, it replaces one of the last four that is not being asked; the first place is never replaced. Returns 0 if all four are
// being asked.
// @retail 0x3dc970
s_neighbor *c_stack::arp_find(s_ip_address address, long create)
{
	if (last_neighbor->address == address.value)
		return last_neighbor;
	s_neighbor *entry = &neighbors[address.value % (k_neighbor_count - k_neighbor_places)];
	if (entry->address != address.value)
	{
		s_neighbor *first = entry;
		s_neighbor *end = first + k_neighbor_places;
		for (entry = first + 1; entry < end; entry++)
			if (entry->address == address.value)
				goto found;
		if (!create)
			return 0;
		entry = first;
		if (first->state != k_neighbor_unused)
		{
			for (entry = first + 1; entry < end; entry++)
				if (entry->state == k_neighbor_unused)
					break;
			if (entry == end)
			{
				for (entry = first + 1; entry < end; entry++)
					if (entry->state < k_neighbor_asked)
						break;
				if (entry == end)
					return 0;
			}
		}
		entry->address = address.value;
		if (create == k_neighbor_create_and_ask)
		{
			entry->state = parameters.ask_tries + k_neighbor_asked;    // arp_timer_due counts it down to k_neighbor_asked
			entry->time = timer_set_before(&neighbor_timer, SECONDS(parameters.ask_seconds));
			arp_send(k_arp_request, this->address, address.value, 0);
		}
		else
			entry->state = k_neighbor_asked;
	}
found:
	last_neighbor = entry;
	return entry;
}

// Sends a question or an answer about a hardware address (`operation`: k_arp_request or k_arp_reply), to the machine `to`, or to
// everybody if that is 0. If there is no memory for the packet, nothing is sent.
// @retail 0x3dc8b9
void c_stack::arp_send(word operation, s_ip_address source, dword target, const s_mac *to)
{
	s_packet *packet = packet_allocate(k_arp_packet_tag, k_packet_first | k_packet_has_ethernet | k_packet_from_heap, sizeof(s_arp_message), 0, 0, 0);
	if (packet == 0)
		return;
	s_ethernet_header *ethernet = (s_ethernet_header *)packet->ethernet_header();
	s_arp_message *message = (s_arp_message *)packet->data;
	if (to != 0)
	{
		ethernet->destination = *to;
		message->target_mac = *to;
	}
	else
	{
		MAC_SET_EVERYBODY(ethernet->destination);
		*(dword *)&message->target_mac.bytes[0] = 0;
		*(word *)&message->target_mac.bytes[4] = 0;
	}
	ethernet->source = mac;
	ethernet->type = k_ethernet_arp;
	message->hardware = k_arp_ethernet;
	message->protocol = k_ethernet_ip;
	message->hardware_size = sizeof(s_mac);
	message->protocol_size = sizeof(s_ip_address);
	message->operation = operation;
	message->sender_mac = mac;
	message->sender = source.value;
	message->target = target;
	output_add(packet, 0);
}

// Looks through all entries: asks again where no answer has come, gives up after the last try and releases the packets that wait
// for the answer, and forgets entries that are too old.
// @retail 0x3dca58
void c_stack::arp_timer_due(s_timer *timer)
{
	dword next = k_never;
	dword now = time;
	s_neighbor *entry = neighbors;
	for (long i = 0; i < k_neighbor_count; i++, entry++)
	{
		if (entry->state == k_neighbor_unused)
			continue;
		if (now >= entry->time)
		{
			if (entry->state > k_neighbor_asked)
			{
				entry->time = now + SECONDS(parameters.ask_seconds);
				entry->state--;
				arp_send(k_arp_request, address, entry->address, 0);
			}
			else if (entry->state == k_neighbor_asked)
			{
				entry->waiting.release_all(this);
				entry->time = now + MINUTES(parameters.silent_minutes);
				entry->state = k_neighbor_silent;
			}
			else
			{
				entry->time = k_never;
				entry->state = k_neighbor_unused;
				entry->address = 0;
			}
		}
		if (next > entry->time)
			next = entry->time;
	}
	timer_set(timer, next);
}

// Takes an ARP message: learns the hardware address of the sender, answers a question for ours, and finds out if somebody else
// has the address that we want. A damaged message is ignored.
// @retail 0x3dcb0b
void c_stack::arp_receive(s_packet *packet)
{
	packet->ethernet_header();    // the result is not used
	s_arp_message *message = (s_arp_message *)packet->data;
	if (packet->size < sizeof(*message))
		return;
	if (message->hardware != k_arp_ethernet && message->hardware != k_arp_ieee_802)
		return;
	if (message->protocol != k_ethernet_ip || message->hardware_size != sizeof(s_mac) || message->protocol_size != sizeof(s_ip_address))
		return;
	if (message->operation != k_arp_request && message->operation != k_arp_reply)
		return;
	s_ip_address *sender = (s_ip_address *)&message->sender;
	if (sender->value != 0 && !sender->is_host())
		return;
	s_mac *sender_mac = &message->sender_mac;
	if ((sender_mac->bytes[0] & k_mac_group) || memcmp(sender_mac, &mac, sizeof(mac)) == 0)    // the second: we ourselves
		return;
	s_ip_address *target = (s_ip_address *)&message->target;
	if (target->value != 0 && !target->is_host())
		return;
	// Is this the address that arp_check listens for? The sender has it; with `strict` the target counts, too, of a question or an answer
	dword asked = asked_address;
	if (sender->value == asked && asked != 0)
	{
		asked_address = 0;
		address_taken(sender_mac);
		return;
	}
	if (asked_strictly != 0 && target->value == asked_address && asked_address != 0)
	{
		asked_address = 0;
		address_taken(&message->target_mac);
		return;
	}
	if (address.value != 0 && mask != 0)
	{
		// learns: a new entry is made only if the packet is for us
		if (sender->value != 0 && sender->value != address.value && sender->value != target->value)
		{
			s_neighbor *entry = arp_find(*sender, target->value == address.value);    // k_neighbor_create or k_neighbor_only_find
			if (entry != 0)
			{
				entry->state = k_neighbor_known;
				entry->time = timer_set_before(&neighbor_timer, MINUTES(parameters.neighbor_minutes));
				entry->mac = *sender_mac;
				if (entry->waiting.head != 0)
				{
					output.add_list_first(&entry->waiting);
					output_request();
				}
			}
		}
		if (message->operation == k_arp_request && target->value == address.value)
			arp_send(k_arp_reply, address, sender->value, sender_mac);
	}
}

// Asks who has the address `target`, and listens for it: address_taken is called when the sender of an ARP message has it. With
// `strict` it is enough that a question or an answer has it as its target. 0 for `target` ends the listening. With
// k_address_everybody our own address is announced to everybody instead.
// @retail 0x3dcd20
void c_stack::arp_check(s_ip_address source, s_ip_address target, long strict)
{
	if (target.value == k_address_everybody)
		arp_send(k_arp_reply, address, address.value, 0);
	else
	{
		asked_strictly = strict;
		asked_address = target.value;
		if (target.value != 0)
			arp_send(k_arp_request, source, target.value, 0);
	}
}

// Forgets all neighbors. Each packet that waits for one is given to its release function; with `quiet` it is freed without that.
// @retail 0x3dc6a1
void c_stack::arp_reset(long quiet)
{
	s_neighbor *entry = neighbors;
	for (long i = 0; i < k_neighbor_count; i++, entry++)
	{
		if (entry->waiting.head != 0)
		{
			if (quiet)
				entry->waiting.free_all(this);
			else
				entry->waiting.release_all(this);
		}
	}
	asked_address = 0;
	asked_strictly = 0;
	last_neighbor = neighbors;
	memset(neighbors, 0, sizeof(neighbors));
	timer_set(&neighbor_timer, k_never);
}
