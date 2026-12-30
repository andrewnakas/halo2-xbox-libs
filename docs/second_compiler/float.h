// Stand-in for the compiler's own header: the limits of floating point numbers, their classes, and the floating point unit.
#pragma once
#define DBL_MAX 1.7976931348623158e+308
#define DBL_MIN 2.2250738585072014e-308
#define _SW_INEXACT 0x01      // the exceptions in the status word
#define _SW_UNDERFLOW 0x02
#define _SW_OVERFLOW 0x04
#define _SW_ZERODIVIDE 0x08
#define _SW_INVALID 0x10
#define _SW_DENORMAL 0x80000
#define _EM_INEXACT 0x01      // the control word: which exceptions are masked
#define _EM_UNDERFLOW 0x02
#define _EM_OVERFLOW 0x04
#define _EM_ZERODIVIDE 0x08
#define _EM_INVALID 0x10
#define _EM_DENORMAL 0x80000
#define _IC_AFFINE 0x40000
#define _MCW_RC 0x300         // ... how it rounds
#define _RC_NEAR 0x000
#define _RC_DOWN 0x100
#define _RC_UP 0x200
#define _RC_CHOP 0x300
#define _MCW_PC 0x30000       // ... how many bits a result has
#define _PC_64 0x00000
#define _PC_53 0x10000
#define _PC_24 0x20000
#define _FPCLASS_SNAN 0x0001  // the answers of _fpclass
#define _FPCLASS_QNAN 0x0002
#define _FPCLASS_NINF 0x0004
#define _FPCLASS_NN 0x0008
#define _FPCLASS_ND 0x0010
#define _FPCLASS_NZ 0x0020
#define _FPCLASS_PZ 0x0040
#define _FPCLASS_PD 0x0080
#define _FPCLASS_PN 0x0100
#define _FPCLASS_PINF 0x0200
