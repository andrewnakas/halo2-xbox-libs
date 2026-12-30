// MD5, a digest of 16 bytes (RFC 1321). The functions are in src/xnet/digests.cpp: start, add as often as you like, finish; then the digest
// is in the record. md5_start always returns 1. The other two return 0 if no digest is begun, and md5_finish ends it: for a second one call
// md5_start again. After a 0 the digest means nothing. The network library uses MD5 for the password of PPP, the online library for Kerberos.
#pragma once
#include "xl.h"

struct s_md5                      // an MD5 digest while it is made
{
	dword magic;                  // k_md5_magic from md5_start to md5_finish
	dword block[16];              // 0x4: the data that does not fill a block yet
	dword state[4];               // 0x44
	dword bits_low;               // 0x54: how many bits have come in
	union
	{
		dword bits_high;          // 0x58
		struct
		{
			byte unused_58[3];
			byte digest_size;     // 0x5b: PPP wants the size in front of the digest; the number of bits is not needed anymore then
		};
	};
	byte digest[16];              // 0x5c
	dword pad_6c;
};

long __stdcall md5_start(s_md5 *md5);
long __stdcall md5_add(s_md5 *md5, const void *data, dword size);
long __stdcall md5_finish(s_md5 *md5);
