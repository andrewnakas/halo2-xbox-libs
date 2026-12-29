// The public functions of the network library (src/xnet): the sockets, under their public names, and some of the library's own. The title
// calls them, and the online library (src/xonline). What they do is said where they are defined, in the file named here. As in Win32 they
// are C functions.
//
// The number of declarations in this header decides, with those of xonline_lib.h, whether 3c8ab3 in xonline/storage_lookup.cpp gives the bytes
// of the original: see docs/STEERED.md, G, before you add or take away some.
#pragma once
#include "xl.h"

struct s_buffer;
struct s_overlapped;
struct s_socket_address;
struct s_fd_set;
struct s_version;
struct s_wait { long seconds; long microseconds; };     // how long `select` waits; the public name is timeval
struct s_block8;
struct s_ip_address;
struct s_console_address;
struct s_lookup_result;
struct s_network_state;
struct s_parameters;
struct s_probe_results;

extern struct c_stack *g_network_stack;      // the one object of the network library, see xnet/stack.cpp; 0 while nobody uses the network

extern "C"
{
	// socket_calls.cpp
	dword __stdcall socket(long family, long type, long protocol);
	long __stdcall closesocket(dword handle);
	long __stdcall shutdown(dword handle, long how);
	long __stdcall ioctlsocket(dword handle, long command, dword *argument);
	long __stdcall setsockopt(dword handle, long level, long option, const void *value, long size);
	long __stdcall getsockopt(dword handle, long level, long option, char *value, long *size);
	long __stdcall bind(dword handle, const s_socket_address *address, long size);
	long __stdcall connect(dword handle, const s_socket_address *address, long size);
	long __stdcall select(long count, s_fd_set *read, s_fd_set *write, s_fd_set *except, const s_wait *timeout);
	long __stdcall WSAGetOverlappedResult(dword handle, s_overlapped *overlapped, dword *bytes, long wait, dword *flags);
	long __stdcall cancel_socket_requests(dword handle);
	long __stdcall recv(dword handle, char *data, dword size, dword flags);
	long __stdcall WSARecv(dword handle, s_buffer *buffers, dword count, dword *bytes, dword *flags, s_overlapped *overlapped, void *completion);
	long __stdcall recvfrom(dword handle, char *data, dword size, dword flags, s_socket_address *address, long *address_size);
	long __stdcall send(dword handle, const char *data, dword size, dword flags);
	long __stdcall WSASend(dword handle, s_buffer *buffers, dword count, dword *bytes, dword flags, s_overlapped *overlapped, void *completion);
	long __stdcall sendto(dword handle, char *data, dword size, dword flags, const s_socket_address *address, long address_size);
	long __stdcall WSASendTo(dword handle, s_buffer *buffers, dword count, dword *bytes, dword flags, const s_socket_address *address, long size,
		s_overlapped *overlapped, void *completion);
	dword __stdcall WSAGetLastError();
	dword __stdcall inet_addr(const char *name);
	dword __stdcall htonl(dword number);
	word __stdcall htons(word number);
	// stack.cpp
	long __stdcall network_start(const s_parameters *parameters);
	long __stdcall network_stop();
	long __stdcall WSAStartup(word version, s_version *out);
	long __stdcall WSACleanup();
	// network_entries.cpp
	long __stdcall network_get_state(s_network_state *state);
	long __stdcall network_random_bytes(void *data, dword size);
	long __stdcall network_make_key(s_block8 *id, void *key);
	long __stdcall network_add_key(const s_block8 *id, const void *key);
	long __stdcall network_remove_key(const s_block8 *id);
	long __stdcall network_address_for_console(const s_console_address *console, const s_block8 *key_id, dword *out);
	long __stdcall network_address_for_direct_server(const s_console_address *server, dword service_id, const s_block8 *key_id, dword *out);
	long __stdcall network_get_machine_id(const s_console_address *console, void *out);
	long __stdcall network_start_lookup(const char *name, void *event, s_lookup_result **out);
	long __stdcall network_free_lookup(const s_lookup_result *result);
	long __stdcall network_listen(const s_block8 *key_id, const void *data, dword data_size, dword bits_per_second, dword flags);
	long __stdcall network_start_probe(dword console_count, const s_console_address **consoles, const s_block8 **key_ids, const void **keys,
		dword service_count, const s_ip_address *addresses, const dword *services, dword answers, dword bits_per_second, dword flags,
		void *event, s_probe_results **out);
	long __stdcall network_free_probe(const s_probe_results *results);
	dword __stdcall network_get_own_address(s_console_address *out);
	long __stdcall network_address_for_server(dword address, dword service_id, dword *out);
	long __stdcall network_console_for_address(dword address, s_console_address *console, s_block8 *key_id);
	long __stdcall network_close_channel(dword address);
	long __stdcall network_connect_channel(dword address);
	long __stdcall network_get_channel_state(dword address);
	long __stdcall network_probe_online_service(long unused, void *event, s_probe_results **out);
	// settings_disk.cpp
	void *__stdcall open_settings_disk();
	long __stdcall close_settings_disk(void *disk);
	long __stdcall read_settings_sector(void *disk, dword index, void *data, dword size);          // `index`: k_settings_..
	long __stdcall write_settings_sector(void *disk, dword index, const void *data, dword size);
	long __stdcall save_connection(long always, long forget_session);
	long __stdcall network_set_forwarded_port(word number);
}
