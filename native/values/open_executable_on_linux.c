#include "open_executable.h"
#pragma push_macro("long")             // this header needs the `long` of the compiler, for which port.h has another meaning with 64 bits
#undef long
#include <sys/stat.h>
#pragma pop_macro("long")

e_opening open_executable(const char *path, FILE **file, char shown[k_path_room])
{
	struct stat found;

	if (path == NULL)
		path = getenv("RETAIL_XBE");
	if (path == NULL || *path == 0)
		return _opening_unnamed;
	snprintf(shown, k_path_room, "%s", path);
	if (stat(path, &found) != 0)
		return errno == EACCES ? _opening_forbidden : _opening_missing;
	if (S_ISDIR(found.st_mode))
		return _opening_folder;
	if (!S_ISREG(found.st_mode))
		return _opening_missing;       // a device or a pipe, which could keep the program waiting
	*file = fopen(path, "rb");
	return *file != NULL ? _opening_good : _opening_forbidden;
}
