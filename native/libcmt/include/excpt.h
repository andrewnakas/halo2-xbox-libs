// Empty: what the sources of src/libcmt need of this header of the old compiler is in crt_names.h. Only a file that reads the headers of Windows needs theirs.
#ifdef _WIN32
#include_next <excpt.h>
#endif
