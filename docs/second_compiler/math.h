// Stand-in for the compiler's own header: mathematical functions, and what a program can learn of their errors.
#pragma once
#define _DOMAIN 1
#define _SING 2
#define _OVERFLOW 3
#define _UNDERFLOW 4
#define _TLOSS 5
struct _exception { int type; char *name; double arg1, arg2, retval; };
#ifdef __cplusplus
extern "C" {
#endif
double __cdecl atan(double);
double __cdecl cos(double);
double __cdecl exp(double);
double __cdecl fabs(double);
double __cdecl log(double);
double __cdecl pow(double, double);
double __cdecl sin(double);
double __cdecl sqrt(double);
int __cdecl _matherr(struct _exception *);
#ifdef __cplusplus
}
#endif
