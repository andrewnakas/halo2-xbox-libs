// The one function of program_on_windows.c that somebody calls: a console whose chips have registers or memory below 4 gigabytes.
#pragma once

#ifdef __cplusplus
extern "C"
#endif
void free_low_addresses(void);    // from now on Windows gives out the addresses there again. The stack of the program lies above them already
