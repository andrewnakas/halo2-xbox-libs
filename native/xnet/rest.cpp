// The few functions that src/xnet declares and does not define, because the linker of the original finds them by their addresses. A port
// needs this file, too.
#include "xnet.h"
extern "C"
{
#include "../../in_c/xnet/sums.h"
}

// These two are declared a second time for callers that pass a structure in place of a number; both forms are one function in the original.
void s_packet::set_ports(s_port source, s_port destination)
{
	set_ports(source.value, destination.value);
}

void c_stack::sockets_drop_address(s_ip_address address)
{
	sockets_drop_address(address.value);
}

// The checksum of the packets has its address in its name; the C version is in in_c/xnet/checksum.c.
extern "C" dword __stdcall checksum_add_3dfe90(dword sum, const void *data, dword size)
{
	return checksum_add(sum, data, size);
}
