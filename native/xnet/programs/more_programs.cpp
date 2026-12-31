// Without the online library there are no more programs than those of programs.cpp. native/xonline has its own file in the place of this one.
#include "basics.h"

extern const s_program g_more_programs[] = { { 0, 0 } };
bool close_file(void *) { return false; }
bool transfer_file(void *, void *, dword, const int64 *, bool, dword *) { return false; }
