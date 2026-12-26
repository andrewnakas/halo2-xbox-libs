// Network library: the socket calls that move data and wait (bind, connect, select, receive, send, results of
// overlapped calls), creating and closing sockets.
// @flags /O1 /Oi
#include "xnet.h"

long c_stack::function_3ceb6f(dword handle)
{
	if (!started())
	{
		SetLastError(k_error_not_started);
		return -1;
	}
	s_socket *socket = function_3cd748(handle);
	if (socket == 0)
		return -1;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	function_3ce216(socket, socket->receive, NET_ERROR(0x2777));
	function_3ce216(socket, socket->send, NET_ERROR(0x2777));
	KfLowerIrql(irql);
	socket->signature = k_socket_free;
	return 0;
}
