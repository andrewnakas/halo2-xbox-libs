// Start-up code of file-scope objects behind a one-bit guard; these were compiled for size.
// @flags /O1
#include "xl.h"
#include <stdlib.h>

void __cdecl function_379710();
void __cdecl function_379730();
void __cdecl function_379740();
void __cdecl function_3798b0();
extern byte data_47705c, data_479754, data_479784, data_47d8f8;   // one bit each: the object is constructed
void function_376a30() { data_47705c |= 1; atexit(function_379710); }
void function_376a70() { data_479754 |= 1; atexit(function_379730); }
void function_376a90() { data_479784 |= 1; atexit(function_379740); }
void function_3778b0() { data_47d8f8 |= 1; atexit(function_3798b0); }

