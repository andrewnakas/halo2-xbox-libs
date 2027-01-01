// The control protocol of the internet (ICMP, RFC 792). icmp_receive handles redirects and, when k_search_answers_echo is set,
// echo requests. The helper header_size checks the IP version in a redirect.
// @flags /O1 /Oi /Ob1
#include "xnet.h"
#include "layout_checks.h"

enum                              // s_control_message::type
{
	k_icmp_echo_reply = 0,
	k_icmp_redirect = 5,
	k_icmp_echo_request = 8,
};
// s_control_message::code of a redirect: what is to go to the other router. This stack makes no difference between them: it
// always changes only the way to the one address that the message names.
enum
{
	k_redirect_network = 0,
	k_redirect_host = 1,
	k_redirect_service_network = 2,    // these two: only packets of the same service type
	k_redirect_service_host = 3,
};
enum
{
	k_icmp_head_size = 8,         // of a message up to its data
	k_redirect_least_data = 8,    // of the packet that a redirect is about there are its header and at least this many bytes
	k_echo_most_size = 0x48,      // a longer echo request is not answered; with the 8 bytes of the head
};

struct s_control_message
{
	byte type;
	byte code;
	word checksum;                // 0x2
	s_ip_address gateway;         // 0x4: of a redirect: the better router
	s_ip_header packet;           // 0x8: the start of the packet that this is about
};
CHECK_SIZE(s_control_message, 0x1c);

// Returns the size of an IP header, or 0 if it is not one of version 4.
__forceinline dword header_size(const s_ip_header *header)
{
	return (header->version & 0xf0) == k_ip_version_4 ? ip_header_size(header->version) : 0;
}

// Ignores broadcasts and loopback packets. Skips redirects in k_search_ppp_ready. Answers echo requests only when
// k_search_answers_echo is set during a settings test. The source must be a host, the IP header must have no options,
// and the request must fit k_echo_most_size. Without memory for the answer the request is dropped.
// @retail 0x3dffcc
void c_stack::icmp_receive(s_packet *packet, s_ip_header *ip, void *data, dword size)
{
	if (size < k_icmp_head_size)
		return;
	s_control_message *message = (s_control_message *)data;
	if (checksum_add_3dfe90(0, message, size) != k_checksum_good)
		return;
	if (packet->flags & (k_packet_broadcast | k_packet_loopback))
		return;
	if (message->type == k_icmp_redirect && search_state != k_search_ppp_ready
		&& (message->code == k_redirect_network || message->code == k_redirect_host || message->code == k_redirect_service_network
			|| message->code == k_redirect_service_host))
	{
		size -= k_icmp_head_size;
		if (size < sizeof(message->packet))
			return;
		dword inner_size = header_size(&message->packet);
		if (inner_size == 0 || size < inner_size + k_redirect_least_data || inner_size != sizeof(message->packet))
			return;
		route_redirect(message->packet.destination, ip->source, message->gateway);
	}
	else if (message->type == k_icmp_echo_request && (state_flags & k_search_answers_echo))
	{
		if (!ip->source.is_host())
			return;
		dword options_size = ip_header_size(ip->version) - sizeof(*ip);
		if (options_size > 0 || size > k_echo_most_size)
			return;
		// the answer is a copy of the request with another type; send_ip_packet makes a new IP header
		s_packet *answer = packet_allocate(k_icmp_packet_tag, k_packet_plain | k_packet_from_heap | k_packet_ip, size, 0, 0, 0);
		if (answer != 0)
		{
			byte *to = answer->data;
			memcpy(to, ip, size + sizeof(*ip));
			message = (s_control_message *)(to + sizeof(*ip));
			message->type = k_icmp_echo_reply;
			message->checksum = 0;
			message->checksum = (word)~checksum_add_3dfe90(0, message, size);
			send_ip_packet(answer, ip->source, k_protocol_icmp, 0);
		}
	}
}
