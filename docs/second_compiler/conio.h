// Stand-in for the compiler's own header: the ports of the processor.
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
int __cdecl _inp(unsigned short);
int __cdecl _outp(unsigned short, int);
#ifdef __cplusplus
}
#endif
