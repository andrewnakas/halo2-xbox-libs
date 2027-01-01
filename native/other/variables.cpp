// The one variable that src/other only declares.
#include "other_lib.h"

// The heap asks the processor to load cache lines ahead.
bool g_heap_use_prefetch = true;
