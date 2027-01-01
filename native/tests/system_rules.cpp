// Start each case with its own drives. A successful case returns every handle before the program ends.
#include "base_names.h"
#include "pc.h"
#include <assert.h>

// Match the lock storage in native/instead/include/crt_lib.h.
static_assert(sizeof(RTL_CRITICAL_SECTION) == 16 + 3 * sizeof(void *), "CRT lock size");

s_own_title g_own_title = { 0x12340064, "Rules" };
void heap_rules();
void file_rules();
void stream_rules();

int title_main(int, char **, char **)
{
	const s_left before = what_is_left();
	const char *name = getenv("NATIVE_CASE");
	if (!strcmp(name, "heap"))
		heap_rules();
	else if (!strcmp(name, "files"))
		file_rules();
	else if (!strcmp(name, "streams"))
		stream_rules();
	else
		abort();
	const s_left after = what_is_left();
	assert(after.handles == before.handles && after.game_blocks == before.game_blocks);
	puts(name);
	program_ends(0);
	return 0;
}
