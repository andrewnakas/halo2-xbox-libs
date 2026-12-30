// What the C library of Windows has under the same names as the sources of src/libcmt and src/xapilib. crt_names.h reads this first, on Windows only.
//
// Its headers define many of the constants as macros, of which crt_names.h makes enums. And a function that both have would take the place of the other one,
// also for the C library of Windows itself. So the functions and variables here get other names, as those in crt_names.h do on every system.
#pragma once

#define __THROW                   // a word of the headers of Linux

#undef _iob
#undef _UPPER
#undef _LOWER
#undef _DIGIT
#undef _SPACE
#undef _PUNCT
#undef _CONTROL
#undef _BLANK
#undef _HEX
#undef _ALPHA
#undef _LEADBYTE
#undef _EM_INEXACT
#undef _EM_UNDERFLOW
#undef _EM_OVERFLOW
#undef _EM_ZERODIVIDE
#undef _EM_INVALID
#undef _EM_DENORMAL
#undef _MCW_RC
#undef _RC_NEAR
#undef _RC_DOWN
#undef _RC_UP
#undef _RC_CHOP
#undef _MCW_PC
#undef _PC_64
#undef _PC_53
#undef _PC_24
#undef _IC_AFFINE
#undef _FPCLASS_SNAN
#undef _FPCLASS_QNAN
#undef _FPCLASS_NINF
#undef _FPCLASS_NN
#undef _FPCLASS_ND
#undef _FPCLASS_NZ
#undef _FPCLASS_PZ
#undef _FPCLASS_PD
#undef _FPCLASS_PN
#undef _FPCLASS_PINF
#undef _DOMAIN
#undef _SING
#undef _OVERFLOW
#undef _UNDERFLOW
#undef _TLOSS
#undef _PLOSS

#define _amsg_exit crt_amsg_exit
#define _callnewh crt_callnewh
#define _clearfp crt_clearfp
#define _close crt_close
#define _commit crt_commit
#define _control87 crt_control87
#define _controlfp crt_controlfp
#define __doserrno crt_doserrno
#define _errno crt_errno
#define _exception crt_exception
#define _fcloseall crt_fcloseall
#define _filbuf crt_filbuf
#define _flsbuf crt_flsbuf
#define _flushall crt_flushall
#define _fpclass crt_fpclass
#define _fsopen crt_fsopen
#define _get_osfhandle crt_get_osfhandle
#define _iob crt_iob
#define _isatty crt_isatty
#define _isctype crt_isctype
#define _ismbcspace crt_ismbcspace
#define _lock crt_lock
#define _lseek crt_lseek
#define _matherr crt_matherr
#define _msize crt_msize
#define _onexit crt_onexit
#define _purecall crt_purecall
#define _read crt_read
#define _set_errno crt_set_errno
#define _setmbcp crt_setmbcp
#define _sopen crt_sopen
#define _tls_index crt_tls_index
#define _unlock crt_unlock
#define _write crt_write

extern "C" char *crt_strncpy(char *to, const char *from, size_t count);         // a function in io.h of Windows calls strncpy
