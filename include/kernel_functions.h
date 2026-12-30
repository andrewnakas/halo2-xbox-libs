// Functions of the kernel for digests, ciphers and settings that several libraries call. A program calls the kernel through small jumps
// (src/imports); the libraries have two sets of these, and the number at the end of a name is the address of its jump, by which
// tools/referee.py knows it. Other functions of the kernel are in xboxkrnl.h.
#pragma once
#include "xl.h"
#include "cipher_sizes.h"

extern "C"
{

// SHA-1: start, add as often as you like, end. The digest has k_digest_size bytes, and `context`, which the caller provides, 116
void __stdcall XcSHAInit_2d6f90(void *context);
void __stdcall XcSHAUpdate_2d6f8a(void *context, const void *data, dword size);
void __stdcall XcSHAFinal_2d6f84(void *context, void *digest);
// HMAC, a digest that only the owner of the key can make: with SHA-1, of two pieces of data
void __stdcall XcHMAC_2d6f96(const void *key, dword key_size, const void *first, dword first_size, const void *second, dword second_size, void *digest);

// RC4, a cipher: the first makes a state of k_rc4_state_size bytes from a key, the second enciphers or deciphers in place and goes on with the state
void __stdcall XcRC4Key_36d1ee(void *state, dword key_size, const void *key);
void __stdcall XcRC4Crypt_36d1e8(void *state, dword size, void *data);

// DES, the older cipher, for blocks of 8 bytes. `cipher` 1 is triple DES
void __stdcall XcDESKeyParity_36d200(void *key, dword size);                   // sets the lowest bit of each byte of a key as DES wants it
void __stdcall XcKeyTable_36d1fa(dword cipher, void *table, const void *key);  // makes from a key the table that the next function needs
void __stdcall XcBlockCryptCBC_36d1f4(dword cipher, dword size, void *out, const void *in, const void *table, dword encrypt, void *feedback);
                                                                               // each block is mixed with the one before it, the first with `feedback`

// Computes base ^ exponent mod modulus, large numbers of `count` dwords each. Returns 0 if it fails.
long __stdcall XcModExp_36d206(void *result, const void *base, const void *exponent, const void *modulus, dword count);
bool __stdcall XcVerifyPKCS1Signature_36d20c(const void *signature, const void *key, const void *digest);     // is this the signature of the digest?

// Reads a setting that the console keeps while it is switched off, up to `size` bytes; `type` and `result_size` tell what it is. Returns a
// status, below 0 for a failure.
#define k_console_settings_size 256            // bytes: all settings in the console's memory chip, which XC_MAX_ALL reads at once
long __stdcall ExQueryNonVolatileSetting_2d6f9c(dword index, dword *type, void *data, dword size, dword *result_size);
}
