// The one variable that src/other only declares.
#include "other_lib.h"

// The processor can load the next lines of its cache ahead, as every one of today can.
bool g_heap_use_prefetch = true;
