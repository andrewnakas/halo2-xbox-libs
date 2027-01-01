// The functions of the C library that the test can name. On Windows most have another name for the linker, see names_on_windows.h in native/libcmt/include.
#include "console.h"
#ifdef _WIN32
#include "names_on_windows.h"
#endif

#define EACH_FUNCTION(X) \
	/* the start and the end */ \
	X(_rtinit) X(_cinit) X(exit_program) X(_amsg_exit) \
	/* the heap */ \
	X(_msize) \
	/* files */ \
	X(_sopen) X(_close) X(_read) X(_write) X(_lseek) X(_commit) X(_get_osfhandle) X(_isatty) X(_fsopen) X(_fcloseall) X(_flushall) \
	X(_lseek_lk) X(_lseeki64_lk) X(_chsize_lk) X(_setmode_lk) \
	/* a thread */ \
	X(_getptd) X(_errno) X(__doserrno) X(_dosmaperr) X(_lock) X(_unlock) X(_setmbcp)

// those with other names in the host's C library
#define EACH_RENAMED(X) \
	X(malloc) X(free) X(realloc) X(calloc) X(fopen) X(fclose) X(fseek) X(ftell) X(fflush) X(atexit) X(rand) X(srand) X(time) \
	X(fread) X(fwrite) X(fgets) X(fscanf) X(printf) X(strtok)

#define DECLARE(name) void name();
#define DECLARE_RENAMED(name) void crt_##name();
extern "C" { EACH_FUNCTION(DECLARE) EACH_RENAMED(DECLARE_RENAMED) }

// `new` and `delete`, which the library has under names of its own here, see native/crt/include/crt_system_names.h
extern "C" void *crt_new(size_t size);
extern "C" void crt_delete(void *memory);

#define ENTRY(name) FUNCTION_CALLED(#name, name),         // not FUNCTION, which would get the other name
#define ENTRY_RENAMED(name) FUNCTION_CALLED(#name, crt_##name),
static const s_function k_functions[] = { EACH_FUNCTION(ENTRY) EACH_RENAMED(ENTRY_RENAMED) FUNCTION_CALLED("new", crt_new),
	FUNCTION_CALLED("delete", crt_delete) };
KNOWN_FUNCTIONS(k_functions)
