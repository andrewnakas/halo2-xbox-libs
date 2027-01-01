// The keys and start values of ciphers that the sources of the online library leave out on purpose. Every one here is made up. The original has its own;
// in the emulator these take their places, with the help of the table g_made_up_values (native/xnet/tests/original_console.py).
#include "xl.h"

typedef const byte key[16];
extern key g_online_cipher_key_head = { 'm', 'a', 'd', 'e', ' ', 'u', 'p', ' ', 'k', 'e', 'y', ' ', 'o', 'n', 'e', '.' };
extern key g_online_cipher_key_tail = { 'm', 'a', 'd', 'e', ' ', 'u', 'p', ' ', 'k', 'e', 'y', ' ', 't', 'w', 'o', '.' };
extern key g_online_memory_unit_cipher_key = { 't', 'h', 'e', ' ', 'k', 'e', 'y', ' ', 'o', 'f', ' ', 'u', 'n', 'i', 't', 's' };
extern key g_online_memory_unit_digest_key = { 'd', 'i', 'g', 'e', 's', 't', 's', ' ', 'o', 'f', ' ', 'u', 'n', 'i', 't', 's' };
extern key g_online_console_key_secret = { 'a', ' ', 's', 'e', 'c', 'r', 'e', 't', ' ', 'o', 'f', ' ', 'o', 'u', 'r', 's' };
extern key g_online_test_console_key = { 'k', 'e', 'y', ' ', 'f', 'o', 'r', ' ', 't', 'e', 's', 't', 'i', 'n', 'g', '.' };
extern key g_online_empty_disk_key = { 0 };
extern key g_online_ticket_digest_key = { 'd', 'i', 'g', 'e', 's', 't', ' ', 'o', 'f', ' ', 't', 'i', 'c', 'k', 'e', 't' };
extern const byte g_online_disk_cipher_start[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
extern const qword g_online_user_cipher_start = 0x1112131415161718LL;

struct s_made_up_value { const char *name; const void *value; dword size; };
#define VALUE(name) { #name, &name, sizeof(name) }
extern "C" { extern const s_made_up_value g_made_up_values[] = {
	VALUE(g_online_cipher_key_head), VALUE(g_online_cipher_key_tail), VALUE(g_online_memory_unit_cipher_key), VALUE(g_online_memory_unit_digest_key),
	VALUE(g_online_console_key_secret), VALUE(g_online_test_console_key), VALUE(g_online_empty_disk_key), VALUE(g_online_ticket_digest_key),
	VALUE(g_online_disk_cipher_start), VALUE(g_online_user_cipher_start), { 0, 0, 0 } }; }
