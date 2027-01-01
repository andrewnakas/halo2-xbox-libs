// XNet's empty program list. To add a program and keep both file functions, see docs/examples/more_programs.cpp.
#include "basics.h"

extern const s_program g_more_programs[] = { { 0, 0 } };
bool close_file(void *) { return false; }
bool transfer_file(void *, void *, dword, const int64 *, bool, dword *) { return false; }
