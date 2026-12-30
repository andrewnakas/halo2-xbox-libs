; Jumps to functions of the kernel, one for each that some code calls with a plain call.
; A program reaches the kernel through a table that has a place for each function it uses; the addresses are written there when the program
; is loaded. __imp__XcSHAInit@4 is the place of XcSHAInit. If a function is declared with __declspec(dllimport), as they all are in
; include/xboxkrnl/xboxkrnl.h, the compiler calls through the table. If not, it makes a plain call, and the linker adds a jump through the
; table for this call to go to. So the linker made what is here: no source had it, and it is given as assembly.
;
; A jump has the name of its kernel function with the jump's own address after it. The number keeps it apart from the function that
; xboxkrnl.h declares, and tools/referee.py knows the jump by it. Only RtlUnwind has none, because the C library calls it under its own
; name; its address is in include/crt_eh.h.
;
; A jump changes neither registers nor stack, so the kernel's function returns to the caller, and what is said below is what that function
; does. The compiler writes the name of a C function with an underscore in front, and here it is written the same way. @4 at its end means
; that it takes 4 bytes of arguments off the stack (__stdcall). DbgPrint has no such number: there the caller does it (__cdecl).

	.686
	.model flat

	extern __imp__XcSHAFinal@8:dword
	extern __imp__XcSHAUpdate@12:dword
	extern __imp__XcSHAInit@4:dword
	extern __imp__XcHMAC@28:dword
	extern __imp__ExQueryNonVolatileSetting@20:dword
	extern __imp__RtlUnwind@16:dword
	extern __imp__DbgPrint:dword
	extern __imp__XcRC4Crypt@12:dword
	extern __imp__XcRC4Key@12:dword
	extern __imp__XcBlockCryptCBC@28:dword
	extern __imp__XcKeyTable@12:dword
	extern __imp__XcDESKeyParity@8:dword
	extern __imp__XcModExp@20:dword
	extern __imp__XcVerifyPKCS1Signature@12:dword
	extern __imp__XcPKGetKeyLen@4:dword

	comment ~ for the checker: this file has the address of RtlUnwind
#include "crt_eh.h"
	~

_TEXT	segment para public 'CODE'

; ---- digests and settings

; Ends a SHA-1 digest and writes its 20 bytes to `digest`. A digest is a number made from data of any length, and other data practically never
; have the same one. XcSHAInit begins it, XcSHAUpdate adds the data, in as many pieces as the caller likes.
; void __stdcall XcSHAFinal(void *context, void *digest)
; @asm 0x2d6f84
	public _XcSHAFinal_2d6f84@8
_XcSHAFinal_2d6f84@8 proc near
	jmp dword ptr [__imp__XcSHAFinal@8]
_XcSHAFinal_2d6f84@8 endp

; Adds `size` bytes to a digest.
; void __stdcall XcSHAUpdate(void *context, const void *data, unsigned long size)
; @asm 0x2d6f8a
	public _XcSHAUpdate_2d6f8a@12
_XcSHAUpdate_2d6f8a@12 proc near
	jmp dword ptr [__imp__XcSHAUpdate@12]
_XcSHAUpdate_2d6f8a@12 endp

; Begins a digest. `context` is a buffer of the caller, 116 bytes, in which the kernel keeps the digest until XcSHAFinal.
; void __stdcall XcSHAInit(void *context)
; @asm 0x2d6f90
	public _XcSHAInit_2d6f90@4
_XcSHAInit_2d6f90@4 proc near
	jmp dword ptr [__imp__XcSHAInit@4]
_XcSHAInit_2d6f90@4 endp

; Makes a digest that nobody can make or check without the key: HMAC with SHA-1 (RFC 2104), 20 bytes. The data can come in two pieces, which
; count as one. Who has only one gives 0 and 0 for the second.
; void __stdcall XcHMAC(const void *key, unsigned long key_size, const void *first, unsigned long first_size, const void *second,
;     unsigned long second_size, void *digest)
; @asm 0x2d6f96
	public _XcHMAC_2d6f96@28
_XcHMAC_2d6f96@28 proc near
	jmp dword ptr [__imp__XcHMAC@28]
_XcHMAC_2d6f96@28 endp

; Reads one of the settings that the console keeps while it is switched off. `index` says which: an XC_ number of xboxkrnl.h; XC_MAX_OS
; stands for all settings of the owner at once, XC_MAX_ALL for all that there are. `value` has room for `size` bytes, `type` gets the kind of
; the value, a REG_ number, and `result_size` its size in bytes; `result_size` may be 0. Returns an NT status, which is negative if the
; setting could not be read.
; long __stdcall ExQueryNonVolatileSetting(unsigned long index, unsigned long *type, void *value, unsigned long size,
;     unsigned long *result_size)
; @asm 0x2d6f9c
	public _ExQueryNonVolatileSetting_2d6f9c@20
_ExQueryNonVolatileSetting_2d6f9c@20 proc near
	jmp dword ptr [__imp__ExQueryNonVolatileSetting@20]
_ExQueryNonVolatileSetting_2d6f9c@20 endp

; ---- exceptions and the debugger

; Unwinds the stack for an exception: lets the functions clean up that were entered after the one that handles it. Functions that handle
; exceptions or clean up after them have an entry in a list that begins at fs:[0], the newest first. The kernel calls the handler of each entry
; that is newer than `frame` and takes the entry out. Then it goes on at `resume`; both callers, in src/libcmt, give the place after their
; call. `record` describes the exception, or is 0. `value` is left in eax.
; void __stdcall RtlUnwind(void *frame, void *resume, void *record, void *value)
; @asm 0x36d1dc
	public _RtlUnwind@16
_RtlUnwind@16 proc near
	jmp dword ptr [__imp__RtlUnwind@16]
_RtlUnwind@16 endp

; Prints a text for a debugger, with values put in as by printf. Returns an NT status.
; unsigned long __cdecl DbgPrint(const char *format, ...)
; @asm 0x36d1e2
	public _DbgPrint_36d1e2
_DbgPrint_36d1e2 proc near
	jmp dword ptr [__imp__DbgPrint]
_DbgPrint_36d1e2 endp

; ---- ciphers and signatures

; Encrypts or decrypts `size` bytes in place with the cipher RC4; both are the same. The key gives a stream of bytes without an end, and each
; byte of data is combined with the next one of it (exclusive or). A second call goes on in the stream where the first one stopped.
; void __stdcall XcRC4Crypt(void *state, unsigned long size, void *data)
; @asm 0x36d1e8
	public _XcRC4Crypt_36d1e8@12
_XcRC4Crypt_36d1e8@12 proc near
	jmp dword ptr [__imp__XcRC4Crypt@12]
_XcRC4Crypt_36d1e8@12 endp

; Begins the stream of XcRC4Crypt with a key. `state` is a buffer of the caller, in which the kernel keeps its place in the stream; all callers
; give 260 bytes.
; void __stdcall XcRC4Key(void *state, unsigned long key_size, const void *key)
; @asm 0x36d1ee
	public _XcRC4Key_36d1ee@12
_XcRC4Key_36d1ee@12 proc near
	jmp dword ptr [__imp__XcRC4Key@12]
_XcRC4Key_36d1ee@12 endp

; Encrypts (`encrypt` 1) or decrypts (0) `size` bytes with the cipher DES (`cipher` 0) or triple DES (1). These work on blocks of 8 bytes, and
; each block is combined with the encrypted one before it, so that equal blocks do not come out equal (CBC, cipher block
; chaining). The first block is combined with the 8 bytes at `feedback`. `table` comes from XcKeyTable. All callers give the same place for
; `out` and `in`.
; void __stdcall XcBlockCryptCBC(unsigned long cipher, unsigned long size, void *out, const void *in, const void *table,
;     unsigned long encrypt, void *feedback)
; @asm 0x36d1f4
	public _XcBlockCryptCBC_36d1f4@28
_XcBlockCryptCBC_36d1f4@28 proc near
	jmp dword ptr [__imp__XcBlockCryptCBC@28]
_XcBlockCryptCBC_36d1f4@28 endp

; Makes the table for XcBlockCryptCBC from a key. The key has 8 bytes for DES (`cipher` 0) and 24 for triple DES (1). The table of triple DES
; has 384 bytes.
; void __stdcall XcKeyTable(unsigned long cipher, void *table, const void *key)
; @asm 0x36d1fa
	public _XcKeyTable_36d1fa@12
_XcKeyTable_36d1fa@12 proc near
	jmp dword ptr [__imp__XcKeyTable@12]
_XcKeyTable_36d1fa@12 endp

; Sets the lowest bit of each byte of a DES key so that the byte has an odd number of set bits, as the standard asks (FIPS 46). The cipher
; itself does not use this bit. `size` is that of the key in bytes.
; void __stdcall XcDESKeyParity(void *key, unsigned long size)
; @asm 0x36d200
	public _XcDESKeyParity_36d200@8
_XcDESKeyParity_36d200@8 proc near
	jmp dword ptr [__imp__XcDESKeyParity@8]
_XcDESKeyParity_36d200@8 endp

; Computes `base` to the power of `exponent`, modulo `modulus`: the step of the Diffie-Hellman exchange, in which two sides agree on a key
; though others can listen. All four numbers have `count` dwords, the lowest first. Returns 0 on failure.
; unsigned long __stdcall XcModExp(void *result, const void *base, const void *exponent, const void *modulus, unsigned long count)
; @asm 0x36d206
	public _XcModExp_36d206@20
_XcModExp_36d206@20 proc near
	jmp dword ptr [__imp__XcModExp@20]
_XcModExp_36d206@20 endp

; Checks an RSA signature of a SHA-1 digest, in the form of the standard PKCS #1. `key` is the public key. Returns TRUE if the signature was
; made for this digest with the private key that belongs to it.
; unsigned char __stdcall XcVerifyPKCS1Signature(const void *signature, const void *key, const void *digest)
; @asm 0x36d20c
	public _XcVerifyPKCS1Signature_36d20c@12
_XcVerifyPKCS1Signature_36d20c@12 proc near
	jmp dword ptr [__imp__XcVerifyPKCS1Signature@12]
_XcVerifyPKCS1Signature_36d20c@12 endp

; Returns the length of a public key. In which unit is not known: the one caller, src/xonline/package.cpp, leaves the highest bit out and
; refuses keys above a limit.
; unsigned long __stdcall XcPKGetKeyLen(const void *key)
; @asm 0x36d212
	public _XcPKGetKeyLen_36d212@4
_XcPKGetKeyLen_36d212@4 proc near
	jmp dword ptr [__imp__XcPKGetKeyLen@4]
_XcPKGetKeyLen_36d212@4 endp
_TEXT	ends
	end
