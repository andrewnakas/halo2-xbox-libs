// getsockopt, setsockopt and ioctlsocket. Begin with call_setsockopt: like call_getsockopt it looks first at the level,
// SOL_SOCKET or that of TCP, then at the option. The sizes of the two buffers have rules of their own, see socket_set_sizes.
// @flags /O1 /Oi /Ob1
#include "xnet.h"

// Gives an option of a socket: a number of four bytes, or of one byte if there is no room for four; `size` tells which. SO_LINGER
// always gives four bytes, so there must be room for them.
// @retail 0x3cda55
long c_stack::call_getsockopt(dword handle, long level, long option, char *value, long *size)
{
	long error = socket_start_error();
	if (report_error(error))
		return SOCKET_ERROR;
	s_socket *socket = acquire_socket(handle);
	if (socket == 0)
		return SOCKET_ERROR;
	memset(value, 0, *size);
	long result;
	switch (level)
	{
	default:
		error = WSAEINVAL;
		goto done;
	case SOL_SOCKET:
		switch (option)
		{
		case SO_BROADCAST:
			if (socket->flags & (k_socket_stream | k_socket_split))
				goto unsupported;
			result = HAS_FLAG(socket->flags, k_socket_broadcast);
			break;
		case SO_REUSEADDR:
			result = HAS_FLAG(socket->flags, k_socket_reuse);
			break;
		case SO_ACCEPTCONN:
			if (!(socket->flags & k_socket_stream))
				goto unsupported;
			result = socket->state == k_state_listen;
			goto store;
		case SO_EXCLUSIVEADDRUSE:
			result = HAS_FLAG(socket->flags, k_socket_exclusive);
			break;
		case SO_DONTLINGER:
			if (!(socket->flags & k_socket_stream))
				goto unsupported;
			result = socket->linger_on == 0;
			break;
		case SO_LINGER:
			if (!(socket->flags & k_socket_stream))
				goto unsupported;
			*(dword *)value = socket->linger;
			*size = sizeof(dword);
			goto done;
		case SO_TYPE:
			result = (socket->flags & k_socket_stream) ? SOCK_STREAM : SOCK_DGRAM;
			break;
		case SO_RCVTIMEO:
			result = socket->receive_timeout;
			break;
		case SO_SNDTIMEO:
			result = socket->send_timeout;
			break;
		case SO_RCVBUF:
			result = socket->receive_size;
			break;
		case SO_SNDBUF:
			result = socket->send_size;
			break;
		default:
			goto unsupported;
		}
		break;
	case k_protocol_tcp:
		if (!(socket->flags & k_socket_stream))
			goto unsupported;
		switch (option)
		{
		default:
unsupported:
			error = WSAENOPROTOOPT;
			goto done;
		case TCP_NODELAY:
			result = HAS_FLAG(socket->flags, k_socket_no_delay);
			break;
		}
		break;
	}
store:
	if (*size < sizeof(dword))
	{
		*value = (char)result;
		*size = 1;
	}
	else
	{
		*(long *)value = result;
		*size = sizeof(dword);
	}
done:
	socket->signature = k_signature_free;
	if (report_error(error))
		return SOCKET_ERROR;
	return 0;
}

// Sets an option of a socket: from a number of four bytes, or from one byte if `size` is less. SO_LINGER always needs four bytes.
// k_option_plain lets the socket talk without protection. It counts only if `size` is four and `value` is the address of the
// online library's object, as a proof that the caller may ask for it; else nothing happens, without an error. The game knows the
// address, too, but never uses it. For a split socket this option is always an error.
// @retail 0x3ce35a
long c_stack::call_setsockopt(dword handle, long level, long option, const char *value, long size)
{
	long error = socket_start_error();
	if (report_error(error))
		return SOCKET_ERROR;
	s_socket *socket = acquire_socket(handle);
	if (socket == 0)
		return SOCKET_ERROR;
	long number = size < (long)sizeof(dword) ? *(const byte *)value : *(const long *)value;
	switch (level)
	{
	case SOL_SOCKET:
	{
		s_irql irql;
		irql.raise();
		switch (option)
		{
		case SO_LINGER:
			if (!(socket->flags & k_socket_stream))
			{
				irql.lower();
				error = WSAENOPROTOOPT;
				goto bad;
			}
			socket->linger = *(const dword *)value;
			break;
		case SO_BROADCAST:
			if (socket->flags & (k_socket_stream | k_socket_split))
			{
				irql.lower();
				error = WSAENOPROTOOPT;
				goto bad;
			}
			socket->change(k_socket_broadcast, number ? k_socket_broadcast : 0);
			goto good;
		case SO_REUSEADDR:
			if ((socket->flags & k_socket_reuse) && number)
			{
				irql.lower();
				error = WSAEINVAL;
				goto done;
			}
			socket->change(k_socket_reuse, number ? k_socket_reuse : 0);
			goto good;
		case SO_EXCLUSIVEADDRUSE:
			if ((socket->flags & k_socket_exclusive) && number)
			{
				irql.lower();
				error = WSAEINVAL;
				goto bad;
			}
			socket->change(k_socket_exclusive, number ? k_socket_exclusive : 0);
			goto good;
		case SO_DONTLINGER:
			if (!(socket->flags & k_socket_stream))
			{
				irql.lower();
				error = WSAENOPROTOOPT;
				goto bad;
			}
			socket->linger_on = number == 0;
			break;
		case SO_SNDBUF:
			error = socket_set_sizes(socket, number, socket->receive_size);
			if (FAILED(error))
			{
				irql.lower();
				error = WSAEINVAL;
				goto done;
			}
			goto good;
		default:
			irql.lower();
			error = WSAENOPROTOOPT;
			goto bad_default;
		case k_option_plain:
			if (socket->flags & k_socket_split)
			{
				irql.lower();
				error = WSAENOPROTOOPT;
				goto bad;
			}
			if (size == sizeof(dword) && (void *)value == client)
				socket->set(k_socket_plain);
			break;
		case SO_RCVTIMEO:
			socket->receive_timeout = number;
			break;
		case SO_SNDTIMEO:
			socket->send_timeout = number;
			break;
		case SO_RCVBUF:
			error = socket_set_sizes(socket, socket->send_size, number);
			if (FAILED(error))
			{
				irql.lower();
				error = WSAEINVAL;
				goto done;
			}
			break;
		}
good:
		irql.lower();
		break;
	}
	default:
		error = WSAEINVAL;
		break;
	case k_protocol_tcp:
		if (!(socket->flags & k_socket_stream))
			goto bad_option;
		switch (option)
		{
		default:
bad_option:
			error = WSAENOPROTOOPT;
			break;
		case TCP_NODELAY:
			socket->change(k_socket_no_delay, number ? k_socket_no_delay : 0);
			break;
		}
		break;
// two labels at one place: worded for the compiler, which orders the exits by them
bad_default: ;
bad: ;
	}
done:
	socket->signature = k_signature_free;
	if (report_error(error))
		return SOCKET_ERROR;
	return 0;
}

// Does one of two commands: tells how much can be read (FIONREAD), or sets whether calls wait (FIONBIO). What can be read is all
// that a stream has got, or the first datagram; an empty datagram counts as one byte, so that it can be told from none.
// @retail 0x3cd930
long c_stack::call_ioctlsocket(dword handle, long command, dword *argument)
{
	long error = 0;
	if (!sockets_started())
	{
		SetLastError(WSANOTINITIALISED);
		return SOCKET_ERROR;
	}
	s_socket *socket = acquire_socket(handle);
	if (socket == 0)
		return SOCKET_ERROR;
	switch (command)
	{
	default:
		error = WSAENOPROTOOPT;
		break;
	case FIONREAD:
	{
		dword size;
		s_irql irql;
		irql.raise();
		if (!(socket->flags & k_socket_stream))
		{
			if (socket->received.Flink == &socket->received)
				size = 0;
			else
			{
				size = ((s_received *)socket->received.Flink)->size;
				if (size == 0)
					size = 1;
			}
		}
		else
			size = socket->received_size;
		*argument = size;
		irql.lower();
		break;
	}
	case FIONBIO:
		socket->change(k_socket_non_blocking, *argument ? k_socket_non_blocking : 0);
		break;
	}
	socket->signature = k_signature_free;
	if (report_error(error))
		return SOCKET_ERROR;
	return 0;
}

// Sets how many bytes may wait to be sent and to be read, within the limits of the parameters. As soon as a stream has begun to
// connect, less than before to be read is an error (WSAEINVAL as a status), since the other side knows the window; the size for
// sending is set all the same.
// @retail 0x3cd9f9
long c_stack::socket_set_sizes(s_socket *socket, long send_size, long receive_size)
{
	if (send_size > parameters.max_send_kilobytes * 1024)
		send_size = parameters.max_send_kilobytes * 1024;
	else if (send_size <= 0)
		send_size = 1;
	if (receive_size > parameters.max_receive_kilobytes * 1024)
		receive_size = parameters.max_receive_kilobytes * 1024;
	else if (receive_size <= 0)
		receive_size = 0;
	long status = 0;
	socket->send_size = send_size;
	if ((socket->flags & k_socket_stream) && socket->state > k_state_listen && receive_size < socket->receive_size)
		status = NET_ERROR(WSAEINVAL);
	else
		socket->receive_size = receive_size;
	if (FAILED(status) && send_size == 0)    // no difference for the program: keeps `send_size` in its register to the end (docs/STEERED.md)
		return status;
	return status;
}
