// The C versions of the hand-written functions of the C runtime. Functions of the C library have the prefix crt_ here, so that they do not take
// the place of the ones that a compiler has itself. docs/IN_C.md says what these files are.
#ifndef IN_C_LIBCMT_CRT_H
#define IN_C_LIBCMT_CRT_H

#include <stddef.h>
#include <stdint.h>

// memcpy.c, strchr.c, strstr.c, compare_ascii.c, strings.c
void *crt_memcpy(void *to, const void *from, size_t count);
char *crt_strchr(const char *text, int c);
char *crt_strstr(const char *text, const char *part);
int crt_ascii_strnicmp(const char *a, const char *b, size_t count);
int crt_ascii_stricmp(const char *a, const char *b);
char *crt_strncpy(char *to, const char *from, size_t count);
int crt_strncmp(const char *a, const char *b, size_t count);
size_t crt_strspn(const char *text, const char *set);
char *crt_strpbrk(const char *text, const char *set);
char *crt_strrchr(const char *text, int c);

// long_integers.c, mul_div.c
uint64_t multiply_64(uint64_t a, uint64_t b);
uint64_t divide_64(uint64_t a, uint64_t b, uint64_t *remainder);
int64_t divide_signed_64(int64_t a, int64_t b);
int64_t remainder_signed_64(int64_t a, int64_t b);
uint64_t shift_left_64(uint64_t a, unsigned char bits);
uint64_t shift_right_64(uint64_t a, unsigned char bits);
int64_t shift_right_signed_64(int64_t a, unsigned char bits);
int32_t crt_MulDiv(int32_t a, int32_t b, int32_t c);

#endif
