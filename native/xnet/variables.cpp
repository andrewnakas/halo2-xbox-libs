// The variables that src/xnet only declares, for whoever uses the network library outside of the console. Their values in the original are in the
// executable. Here are those that the comments of src/xnet name, and for the parameters a choice of ours (start_parameters.h).
#include "xnet.h"
#include "key_exchange.h"
#include "start_parameters.h"

// ---- what begins empty

long g_stack_lock;
c_stack *g_network_stack;
KINTERRUPT g_chip_interrupt;

// ---- public numbers

// The prime of the key exchange, from RFC 2409, "First Oakley Group". The lowest dword comes first.
extern const dword g_exchange_prime[k_exchange_size / sizeof(dword)] =
{
	0xffffffff, 0xffffffff, 0xa63a3620, 0xf44c42e9, 0x625e7ec6, 0xe485b576, 0x6d51c245, 0x4fe1356d,
	0xf25f1437, 0x302b0a6d, 0xcd3a431b, 0xef9519b3, 0x8e3404dd, 0x514a0879, 0x3b139b22, 0x020bbea6,
	0x8a67cc74, 0x29024e08, 0x80dc1cd1, 0xc4c6628b, 0x2168c234, 0xc90fdaa2, 0xffffffff, 0xffffffff,
};
// Its base, from the same place
extern const byte g_exchange_base[k_exchange_size] = { 2 };

// The number that each step of MD5 adds, from RFC 1321
extern const dword g_md5_constants[64] =
{
	0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
	0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
	0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
	0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
	0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
	0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
	0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
	0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391,
};

// January 1, 2002, as the kernel counts: in units of 100 ns from January 1, 1601, which is 146,462 days before
extern const int64 g_oldest_time = 146462 * 86400LL * 10000000;

// ---- what a program may set, and what is only for the console

// The parameters of a program that gives none, and the limits for those that one gives. Here every value is allowed; only the first byte, in which a program
// says how long its record is, is kept as 0, as on the console.
extern const s_parameters g_default_parameters = k_start_parameters;
extern const byte g_lowest_parameters[sizeof(s_parameters)] = { 0 };
extern const byte g_highest_parameters[sizeof(s_parameters)] =
{
#define EIGHT 255, 255, 255, 255, 255, 255, 255, 255
	0, 255, 255, 255, 255, 255, 255, 255, EIGHT, EIGHT, EIGHT, EIGHT, EIGHT, EIGHT, EIGHT, EIGHT, 255, 255, 255, 255,
};

// The disc drive, for the challenge of the logon server
OBJECT_STRING g_network_cdrom_device = RTL_CONSTANT_STRING("\\Device\\CdRom0");
