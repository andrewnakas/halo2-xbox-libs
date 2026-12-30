// What these functions call of other libraries: only the number of the running thread, for which this asks the test.
#include "console.h"

extern "C" dword GetCurrentThreadId() { return ask("GetCurrentThreadId"); }
