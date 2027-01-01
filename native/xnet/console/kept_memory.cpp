// Tells the test what the libraries have in their blocks of memory: with each note of a program goes an entry of the kind M with all words that have changed
// since the last one. So a run hears of a record with a wrong number even if nobody asks for that number before the end. Begin with tell_kept_memory.
// native/xnet/tests/kept_memory.py compares these entries.
#include "console.h"
#include <stddef.h>

#if __SIZEOF_POINTER__ == 4              // with 64 bits the records are longer, and nothing could be compared
enum { k_most_words = 0x1000, k_shadow_size = 0x100000 };

// From where to where the program lies, with its variables and the stacks of its threads.
#ifdef k_around_the_original
const dword k_program_first = 0x10000, k_program_end = 0x20000000;       // the original, and this console behind it
#elif defined(_WIN32)
extern "C" byte __ImageBase;             // from the linker
#define k_program_first (dword)(size_t)&__ImageBase
#define k_program_end (k_program_first + 0x4000000)
#else
extern "C" byte __executable_start, _end;                // from the linker
#define k_program_first (dword)(size_t)&__executable_start
#define k_program_end (dword)(size_t)&_end
#endif

static struct { dword place, word; } g_changed[k_most_words];
static dword g_changed_count;
static byte g_shadow[k_shadow_size];     // the pool as the test knows it
static const byte *g_pool;
static bool g_has_begun;

static void tell_changed()
{
	if (g_changed_count != 0)
		tell('M', g_changed, g_changed_count * sizeof(g_changed[0]));
	g_changed_count = 0;
}

static void note_word(dword place, dword word)
{
	dword *known = (dword *)(g_shadow + place);

	if (*known == word)
		return;
	*known = word;
	g_changed[g_changed_count].place = place;
	g_changed[g_changed_count].word = word;
	if (++g_changed_count == k_most_words)
		tell_changed();
}

// The numbers of the key exchange in the record of a key. Only a key that was exchanged has them; for the others these words mean nothing.
static bool is_exchange_number(dword tag, dword at)
{
	const dword in_key = at % sizeof(s_security_key);

	return tag == k_security_keys_tag && in_key >= offsetof(s_security_key, private_number) && in_key < offsetof(s_security_key, listener);
}

// The name in an s_lookup_task of the online library. What stands behind its end means nothing.
static bool is_name_to_look_up(dword size, dword at)
{
	enum { k_task_size = 0x628, k_name = 0x590, k_name_end = 0x610 };

	return size == k_task_size && at >= k_name && at < k_name_end;
}

// The head of a block counts, too: its size, and the tag with which the library has asked for it.
static void look_at_block(const void *memory, dword size, dword tag)
{
	dword place = (dword)((const byte *)memory - g_pool);

	if (tag == k_program_tag || place + size > k_shadow_size)
		return;
	note_word(place - 2 * sizeof(dword), size);
	note_word(place - sizeof(dword), tag);
	for (dword at = 0; at + sizeof(dword) <= size; at += sizeof(dword))
		if (!is_exchange_number(tag, at) && !is_name_to_look_up(size, at))
			note_word(place + at, *(const dword *)((const byte *)memory + at));
}

void tell_kept_memory()
{
	if (g_pool == 0)
		return;
	if (!g_has_begun)                    // by this the test knows which words are addresses, of the pool or of a function or a variable
	{
		const dword first[3] = { (dword)(size_t)g_pool, k_program_first, k_program_end };

		g_has_begun = true;
		tell('M', first, sizeof(first));
	}
	kernel_each_block(look_at_block);
	tell_changed();
}

void keep_memory_in_sight(const void *pool) { g_pool = (const byte *)pool; }
#else
void tell_kept_memory() {}
void keep_memory_in_sight(const void *) {}
#endif
