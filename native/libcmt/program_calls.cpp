// The functions of the C library that the test calls one by one: SINGLE in tests/test_libcmt.py has their arguments. The long form of a number and the one
// that the coprocessor had are described in include/crt_float.h.
#include "message.h"
#include "crt_names.h"
#include "crt_float.h"
extern "C"
{
int32_t crt_MulDiv(int32_t, int32_t, int32_t);
int _ZeroTail(unsigned long *fraction, int bit);
int _IncMan(unsigned long *fraction, int bit);
int _RoundMan(unsigned long *fraction, int precision);
int _IsZeroMan(unsigned long *fraction);
void _ShrMan(unsigned long *fraction, int count);
int long_double_to_double(s_long_double *from, s_double_bits *to);
int long_double_to_float(s_long_double *from, unsigned long *to);
int __addl(unsigned long a, unsigned long b, unsigned long *sum);
void __add_12(u_long_double *a, u_long_double *b);
void __shl_12(u_long_double *a);
void __shr_12(u_long_double *a);
void __mtold12(const char *digits, unsigned int count, u_long_double *number);
void __ld12mul(u_long_double *a, u_long_double *b);
void __multtenpow12(u_long_double *number, int power, unsigned int keep_extra);
int $I10_OUTPUT(s_long_double_10 value, int digits, unsigned int flags, s_float_text *out);
void _cropzeros(char *text);
void _forcdecpt(char *text);
int _positive(double *value);
int _isctype(int c, int bits);
int _d_inttype(double x);
int _fpclass(double x);
int _powhlp(double x, double y, double *result);
int _sptype(double x);
double _set_exp(double x, int exponent);
double _decomp(double x, int *exponent_out);
int _errcode(unsigned int flags);
double _umatherr(int kind, int operation, double first, double second, double result, unsigned int control);
int _handle_exc(unsigned int flags, double *result, unsigned int control);
}
#define SINGLE_FUNCTIONS \
	SINGLE(_ZeroTail), SINGLE(_IncMan), SINGLE(_RoundMan), SINGLE(_IsZeroMan), SINGLE(_ShrMan), SINGLE(long_double_to_double), \
	SINGLE(long_double_to_float), SINGLE(__addl), SINGLE(__add_12), SINGLE(__shl_12), SINGLE(__shr_12), SINGLE(__mtold12), SINGLE(__ld12mul), \
	SINGLE(__multtenpow12), SINGLE($I10_OUTPUT), SINGLE(_cropzeros), SINGLE(_forcdecpt), SINGLE(_positive), SINGLE(_isctype), SINGLE(_d_inttype), \
	SINGLE(_fpclass), SINGLE(_powhlp), SINGLE(_sptype), SINGLE(_set_exp), SINGLE(_decomp), SINGLE(_errcode), SINGLE(_umatherr), SINGLE(_handle_exc), SINGLE(crt_MulDiv)
#include "single_calls.h"
