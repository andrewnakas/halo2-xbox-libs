// getsockopt, setsockopt and ioctlsocket. Begin with call_setsockopt: like call_getsockopt it looks first at the level,
// SOL_SOCKET or that of TCP, then at the option. The sizes of the two buffers have rules of their own, see socket_set_sizes.
// @flags /O1 /Oi /Ob1
#include "xnet.h"

// Gets an option of a socket: a number of four bytes, or of one byte if there is no room for four; `size` tells which. SO_LINGER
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
	// the value of the option, by its level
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
			goto unsupported;
		case TCP_NODELAY:
			result = HAS_FLAG(socket->flags, k_socket_no_delay);
			break;
		}
		break;
	}
store:              // The listening test joins the other numeric options here.
	// gives it back, in one byte or in four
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
	goto done;
unsupported:        // An unknown option and one that needs another socket type give the same error.
	error = WSAENOPROTOOPT;
done:               // The linger record comes straight here because it has its own size.
	let_go(socket);
	if (report_error(error))
		return SOCKET_ERROR;
	return 0;
}

// Sets an option of a socket: from a number of four bytes, or from one byte if `size` is less. SO_LINGER always needs four bytes.
// k_option_plain lets the socket talk without protection. It counts only if `size` is four and `value` is the address of the
// online library's object. Otherwise nothing happens, without an error.
// For a split socket this option is always an error.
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
	// The level selects options for the socket as a whole or for TCP alone.
	switch (level)
	{
	case SOL_SOCKET:
	{
		s_irql irql;
		irql.raise();
		// Change socket settings at raised interrupt level. Each early exit must lower it again.
		switch (option)
		{
		default:
			irql.lower();
			goto bad_option;
		case SO_LINGER:
			if (!(socket->flags & k_socket_stream))
			{
				irql.lower();
				goto bad_option;
			}
			socket->linger = *(const dword *)value;
			break;
		case SO_BROADCAST:
			if (socket->flags & (k_socket_stream | k_socket_split))
			{
				irql.lower();
				goto bad_option;
			}
			socket->change(k_socket_broadcast, number ? k_socket_broadcast : 0);
			break;
		// A second request to enable the same address flag counts as an invalid value.
		case SO_REUSEADDR:
			if ((socket->flags & k_socket_reuse) && number)
			{
				irql.lower();
				goto invalid;
			}
			socket->change(k_socket_reuse, number ? k_socket_reuse : 0);
			break;
		case SO_EXCLUSIVEADDRUSE:
			if ((socket->flags & k_socket_exclusive) && number)
			{
				irql.lower();
				goto invalid;
			}
			socket->change(k_socket_exclusive, number ? k_socket_exclusive : 0);
			break;
		case SO_DONTLINGER:
			if (!(socket->flags & k_socket_stream))
			{
				irql.lower();
				goto bad_option;
			}
			socket->linger_on = number == 0;
			break;
		// Resize one buffer at a time, keeping the size of the other.
		case SO_SNDBUF:
			error = socket_set_sizes(socket, number, socket->receive_size);    // a status, in `error` only for the compiler (docs/STEERED.md)
			if (FAILED(error))
			{
				irql.lower();
				goto invalid;
			}
			break;
		case k_option_plain:
			if (socket->flags & k_socket_split)
			{
				irql.lower();
				goto bad_option;
			}
			if (size == k_option_plain_size && (void *)value == client)
				socket->set(k_socket_plain);
			break;
		case SO_RCVTIMEO:
			socket->receive_timeout = number;
			break;
		case SO_SNDTIMEO:
			socket->send_timeout = number;
			break;
		case SO_RCVBUF:
			error = socket_set_sizes(socket, socket->send_size, number);    // a status, too
			if (FAILED(error))
			{
				irql.lower();
				goto invalid;
			}
			break;
		}
		irql.lower();
		break;
	}
	default:
invalid:            // Unknown levels, repeated address flags and rejected sizes share this error.
		error = WSAEINVAL;
		break;
	case k_protocol_tcp:
		if (!(socket->flags & k_socket_stream))
			goto bad_option;
		switch (option)
		{
		default:
			goto bad_option;
		case TCP_NODELAY:
			socket->change(k_socket_no_delay, number ? k_socket_no_delay : 0);
			break;
		}
		break;
	}
	goto done;
bad_option:         // Unknown options and options for the wrong kind of socket meet here.
	error = WSAENOPROTOOPT;
done:               // Release the socket before reporting either kind of error.
	let_go(socket);
	if (report_error(error))
		return SOCKET_ERROR;
	return 0;
}

// Does one of two commands: tells how much can be read (FIONREAD), or sets whether calls wait (FIONBIO). What can be read is
// what a stream has got up to the first gap, or the first datagram; an empty datagram counts as one byte, so that it can be told
// from none.
// @retail 0x3cd930
long c_stack::call_ioctlsocket(dword handle, long command, dword *argument)
{
	long error = 0;
	if (!check_started(this))
		return SOCKET_ERROR;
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
	let_go(socket);
	if (report_error(error))
		return SOCKET_ERROR;
	return 0;
}

// Sets how many bytes may wait to be sent and to be read, within the limits of the parameters. As soon as a stream has begun to
// connect, the size for reading cannot get smaller, because the other side was told already how much it may send: this is an error
// (WSAEINVAL as a status), and that size stays as it is. The size for sending is set anyway.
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
