// The online library's exported entries: each forwards to the client object. Startup and cleanup of the client,
// the results of the logon steps, the ciphered tickets, the lookup of the logon servers' names,
// and the request for a service ticket (sent as a datagram, repeated with growing timeouts).
// @flags /O1 /Oi
#include "xl.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	void *__stdcall HeapCreate(dword, dword, dword);
	int __stdcall HeapDestroy(void *);
	dword __stdcall GetLastError();
	__declspec(dllimport) extern byte XboxHDKey[16];
}

// stores value if *slot holds expected; returns what was there
inline long exchange_if(long *slot, long value, long expected)
{
	__asm
	{
		mov eax, expected
		mov ecx, slot
		mov edx, value
		cmpxchg [ecx], edx
	}
}

#pragma pack(push, 4)
struct s_user                     // 0x70 bytes, four per console
{
	qword id;
	dword flags;                  // low two bits: guest number
	byte unknown_0c[0x50 - 0xc];
	byte key[16];                 // 0x50
	byte unknown_60[0x10];
};

struct s_service_ticket { byte unknown_00[0x30]; dword count; };

struct s_service                  // 0x14 bytes
{
	dword id;
	dword address;
	dword field_8;
	long result;
	s_service_ticket *ticket;
};

struct s_address { short family; word port; dword address; byte zero[8]; };
struct s_buffer { dword size; void *data; };
struct s_overlapped { dword internal, internal_high, offset, offset_high; void *event; };

struct s_addresses                // 0x28 bytes: answer of a name lookup
{
	long status;
	dword count;
	dword list[8];
};

struct s_server                   // 0x44 bytes: a server of the logon service
{
	char name[0x18];
	long state;                   // 0x18: 0 new, 1 looking up, 2 failed, 3 not found, 4 known
	s_addresses addresses;        // 0x1c
};

struct __single_inheritance c_client;
struct s_lookup;
typedef HRESULT (c_client::*lookup_callback)(s_lookup *);
struct s_lookup                   // 0x18 bytes
{
	lookup_callback run;
	void (c_client::*cleanup)(s_lookup *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	s_server *server;             // 0x10
	s_addresses *answer;          // 0x14
};

struct s_ticket                   // 0x568 bytes
{
	dword machine_low, machine_high;
	byte unknown_08[0xa8 - 8];
	void *field_a8;
	void *field_ac;
	byte unknown_b0[0x568 - 0xb0];
};

struct s_receive { byte unknown_00[0x38]; };

struct s_ticket_task              // 0x670 bytes: asks for a service ticket
{
	void *run;
	void *cleanup;
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword state;                  // 0x10
	dword refused;                // 0x14
	dword attempt;                // 0x18
	dword deadline;               // 0x1c
	byte timer[0x14];             // 0x20
	long field_34;
	void *user;                   // 0x38
	s_lookup lookup;              // 0x3c
	s_addresses *addresses;       // 0x54
	s_overlapped send;            // 0x58
	s_buffer buffer;              // 0x6c
	s_receive receive;            // 0x74
	byte reply[0x5c0];            // 0xac
	s_ticket *ticket;             // 0x66c
};

struct s_console_task             // 0xb4 bytes: the step that logs the console and its users on
{
	byte unknown_00[0xc];
	HRESULT result;
	byte unknown_10[0x88 - 0x10];
	void *field_88;
	byte unknown_8c[0xa4 - 0x8c];
	dword cached;                 // 0xa4
	byte unknown_a8[4];
	void *field_ac;
	void *ticket;                 // 0xb0
};

struct s_services_task            // 0x698 bytes
{
	byte unknown_00[0xc];
	HRESULT result;
	byte unknown_10[0x684 - 0x10];
	dword cached;                 // 0x684
	byte unknown_688[0x694 - 0x688];
	void *ticket;                 // 0x694
};

struct s_logon_task               // 0x414 bytes
{
	byte unknown_00[0xc];
	HRESULT result;               // 0xc
	byte unknown_10[0x24 - 0x10];
	dword field_24, field_28;
	byte unknown_2c[4];
	dword flag_0 : 1;             // 0x30
	dword flag_1 : 1;
	dword flag_2 : 1;
	dword no_memory : 1;
	dword flag_4 : 3;
	dword machine_state : 3;      // 7
	dword ticket_state : 3;       // 10
	dword services_state : 3;     // 13
	dword machine_lookup : 2;     // 16
	dword ticket_lookup : 2;      // 18
	dword services_lookup : 2;    // 20
	dword flag_22 : 10;
	dword error;                  // 0x34
	byte unknown_38[0x4c - 0x38];
	long socket;                  // 0x4c
	byte unknown_50[0xbc - 0x50];
	long user_results[4];         // 0xbc
	s_user users[4];              // 0xcc
	s_service services[16];       // 0x28c
	dword ticket_count;           // 0x3cc
	void *tickets[16];            // 0x3d0
	dword unknown_410;
};

struct s_certificate              // of the running executable
{
	byte unknown_00[8];
	dword title_id;               // 0x8
	byte unknown_0c[0xa0 - 0xc];
	dword region;                 // 0xa0
	byte unknown_a4[8];
	dword version;                // 0xac
	byte unknown_b0[0x1d4 - 0xb0];
	dword domain;                 // 0x1d4
};

struct s_task_1398 { byte unknown_00[0x164]; void *field_164; byte unknown_168[8]; void *field_170; };
struct s_task_18a4 { byte unknown_00[0x14d0]; void *field_14d0; };
struct s_events_1580 { void function_3bbcd3(void *client); };

struct s_logon_record             // 0x204 bytes: who is on, for the title started next
{
	byte size;
	byte version;
	word total_size;
	s_user users[4];              // 0x4
	dword services[16];           // 0x1c4
};

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	dword title_version;          // 0x8
	dword title_region;           // 0xc
	char serial[12];              // 0x10
	dword domain[2];              // 0x1c: four letters, null-terminated
	dword machine_low;            // 0x24
	dword machine_high;           // 0x28
	byte unknown_2c[0x94 - 0x2c];
	long field_94;                // 0x94
	void *heap;                   // 0x98
	dword unknown_9c;
	byte field_a0[0x20];
	void *logon_event;            // 0xc0
	s_logon_task *current;        // 0xc4
	s_logon_task *logon;          // 0xc8
	s_logon_task *change;         // 0xcc
	s_user *online_users;         // 0xd0
	s_service services[16];       // 0xd4
	s_user users[4];              // 0x214
	s_user kept_users[4];         // 0x3d4
	dword user_count;             // 0x594
	s_user *user_list[4];         // 0x598
	byte unknown_5a8[0x5ec - 0x5a8];
	s_server servers[3];          // 0x5ec
	byte unknown_6b8[0x724 - 0x6b8];
	void *field_724, *field_728;
	dword field_72c;
	void *field_730, *field_734;
	dword field_738;
	byte unknown_73c[0xca8 - 0x73c];
	void *field_ca8, *field_cac;
	dword field_cb0;
	byte unknown_cb4[0x1398 - 0xcb4];
	s_task_1398 *field_1398;
	long field_139c;
	byte unknown_13a0[0x14d8 - 0x13a0];
	void *field_14d8;
	dword unknown_14dc;
	void *field_14e0;
	byte unknown_14e4[0x1580 - 0x14e4];
	s_events_1580 field_1580;
	byte unknown_1581[0x1850 - 0x1581];
	dword field_1850, field_1854, field_1858, field_185c;
	byte unknown_1860[0x10];
	void *field_1870[13];
	s_task_18a4 *field_18a4;
	byte unknown_18a8[0x1ba0 - 0x18a8];

	HRESULT function_3a0904(dword *heap_size);
	long function_3a0a96();
	HRESULT function_3a0bc4(byte *serial);
	void function_3a0bfa();
	HRESULT function_3a0da5(s_lookup *lookup, s_addresses **addresses);
	HRESULT function_3a0dcd(s_ticket_task *task, s_ticket **ticket);
	void function_3a0e21(s_console_task *task);
	HRESULT function_3a0e6a(s_console_task *task, void **ticket, dword *cached);
	HRESULT function_3a0ea2(s_services_task *task, void **ticket, dword *cached);
	void function_3a0eda(s_logon_task *task);
	HRESULT function_3a0f2c(s_logon_task *task);
	HRESULT function_3a0f41(s_logon_task *task, long *results);
	s_user *function_3a0f6c();
	long function_3a0f7a(qword id);
	long function_3a0fa8();
	long function_3a0fb8();
	HRESULT function_3a105a(s_logon_record *record);
	void function_3a10f7();
	void function_3a1134();
	void function_3a1171();
	void function_3a11b9(byte *block, byte *digest);
	long function_3a1308(byte *block, byte *digest);
	HRESULT function_3a1459(s_lookup *lookup);
	void function_3a1512(s_lookup *lookup);
	HRESULT function_3a1544(long index, void *event, s_lookup *lookup);
	HRESULT function_3a1630(s_ticket_task *task);
	HRESULT function_3a174c(s_ticket_task *task);

	HRESULT function_3a38b7(long, long);
	HRESULT function_3a4fd5(long, long, long, long, long);
	HRESULT function_3a55d3(long, long, long);
	HRESULT function_3b05ef(long);
	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	HRESULT function_3b0670(void *task);
	long function_3b07d9(void *data, const void *key);
	HRESULT function_3b0a87(long, long);
	HRESULT function_3b0fbe(long, long, long);
	HRESULT function_3b314c(long, long, long);
	HRESULT function_3b317e(long, long, long);
	HRESULT function_3b31f8(long, long, long, long);
	HRESULT function_3b32f9(long, long, long);
	HRESULT function_3b381f(qword, long, long);
	HRESULT function_3b3a94(long, long, long, long, long, long, long, long);
	HRESULT function_3b3b0f(qword, long, long, long, long, long, long, long, long);
	HRESULT function_3b3b64(long, long, long, long, long, long, long);
	HRESULT function_3b3b7a(qword, long, long);
	HRESULT function_3b4740(long);
	HRESULT function_3b474f(long);
	HRESULT function_3b4763(long, long, long);
	HRESULT function_3b499a(long);
	HRESULT function_3b49bd(long, long, long, long);
	HRESULT function_3b49ce(long);
	HRESULT function_3b594b(qword, long, long, long, long);
	HRESULT function_3b5b90(long, long);
	HRESULT function_3b5bd8(long, xuid_t);
	HRESULT function_3b5cf4(long, xuid_t);
	HRESULT function_3b65f8(long, long, long);
	HRESULT function_3b6d0e(long, long);
	HRESULT function_3b6e23(qword, long, long, long);
	HRESULT function_3b7003(long, long, long);
	HRESULT function_3b71e4(long, long, long);
	HRESULT function_3b87be(long, long);
	HRESULT function_3b87f3(long, long, long);
	HRESULT function_3b8b4f(long, long, long, long, long, long);
	HRESULT function_3b8c0b(long, long);
	HRESULT function_3b8efe(long, xuid_t, long, long, long, long);
	HRESULT function_3ba817(long, long, long, long, long);
	HRESULT function_3bb567(long, long, long, long);
	HRESULT function_3bb741(long, long, long, long);
	void *function_3beca2(void *);
	HRESULT function_3bf685(void *);
	HRESULT function_3c0596(void *, void *task);
	HRESULT function_3c0ff8(long, long, long, long, void **, void **);
	void function_3c210d(void *);
	HRESULT function_3c2282(s_receive *, dword *size, long, long);
	HRESULT function_3c248a(s_receive *, long);
	HRESULT function_3c2507(long socket, s_buffer *, long count, long, void *event, s_receive *);
	HRESULT function_3c3d33(long, void *user, void *data, dword *size, s_ticket *);
	HRESULT function_3c406d(void *data, dword size, s_ticket *);
	void function_3cf913(void *);
	dword function_3cfbd1(dword address, dword);
	void function_3cf990(void *timer, void *event, dword milliseconds);
};

extern c_client *data_48480c;
extern long data_484810;
extern const char *const data_4653c0[3];
extern dword data_4653cc;
extern dword data_4653d4[];
extern const byte data_56ae28[8], data_56ae58[16], data_56ae6c[16], data_56ae80[8], data_56ae8c[16];

void __stdcall function_2d6426(dword milliseconds);
void __stdcall function_2d6f96(const void *key, dword key_size, const void *, dword, const void *, dword, void *digest);   // XcHMAC
long __stdcall function_2d6f9c(dword index, dword *type, void *data, dword size, dword *result_size);                     // ExQueryNonVolatileSetting
void __stdcall function_36d1f4(dword cipher, dword size, void *out, const void *in, void *table, dword encrypt, void *feedback);   // XcBlockCryptCBC
void __stdcall function_36d1fa(dword cipher, void *table, const void *key);                                               // XcKeyTable
void __stdcall function_36d200(void *key, dword size);                                                                    // XcDESKeyParity
dword __stdcall function_3314b0();
void __stdcall function_3bbd36(void *);
int __cdecl function_3c1133(char *, unsigned int, const char *, ...);
void *__stdcall function_3c205d(dword size, dword tag);
void __stdcall function_3c2073(void *, dword tag);
long __stdcall function_3cd125(s_server *, void *event, s_addresses **);
long __stdcall function_3cd13c(s_addresses *);
long __stdcall function_3cd263(long socket, s_buffer *, long count, dword *sent, long, const s_address *, long, s_overlapped *, long);
long __stdcall function_3cd58d(dword version, void *);
void __stdcall function_3cd688();
dword __stdcall function_3cd718();
long __stdcall function_3cf8ae();
void __stdcall function_3cf8fc(long);
long __stdcall function_3cf9d6(long, dword, void *, dword size);

HRESULT __stdcall function_3a0620(void *task) { return data_48480c->function_3b065b(task); }
HRESULT __stdcall function_3a062b(void *task) { return data_48480c->function_3b0670(task); }
HRESULT __stdcall function_3a0636(long a, long b) { return data_48480c->function_3b0a87(a, b); }
HRESULT __stdcall function_3a0641(long a, long b, long c, long d, long e) { return data_48480c->function_3a4fd5(a, b, c, d, e); }
HRESULT __stdcall function_3a0650(s_logon_task *task) { return data_48480c->function_3a0f2c(task); }
HRESULT __stdcall function_3a065b(long a, long b, long c) { return data_48480c->function_3a55d3(a, b, c); }
HRESULT __stdcall function_3a0666(s_logon_task *task, long *results) { return data_48480c->function_3a0f41(task, results); }
s_user *__stdcall function_3a0671() { return data_48480c->function_3a0f6c(); }
HRESULT __stdcall function_3a067c(long a, long b) { return data_48480c->function_3a38b7(a, b); }
HRESULT __stdcall function_3a0687(s_logon_record *record) { return data_48480c->function_3a105a(record); }
HRESULT __stdcall function_3a0692(long a) { return data_48480c->function_3b05ef(a); }
HRESULT __stdcall function_3a069d(long a, long b, long c) { return data_48480c->function_3b0fbe(a, b, c); }
HRESULT __stdcall function_3a06a8(long a, long b, long c, long d, long e, long f, long g, long h) { return data_48480c->function_3b3a94(a, b, c, d, e, f, g, h); }
HRESULT __stdcall function_3a06b7(qword a, long c, long d, long e, long f, long g, long h, long i, long j) { return data_48480c->function_3b3b0f(a, c, d, e, f, g, h, i, j); }
HRESULT __stdcall function_3a06e7(long a, long b, long c) { return data_48480c->function_3b314c(a, b, c); }
HRESULT __stdcall function_3a06f2(qword a, long c, long d) { return data_48480c->function_3b381f(a, c, d); }
HRESULT __stdcall function_3a0710(qword a, long c, long d) { return data_48480c->function_3b3b7a(a, c, d); }
HRESULT __stdcall function_3a072e(long a, long b, long c, long d, long e, long f, long g) { return data_48480c->function_3b3b64(a, b, c, d, e, f, g); }
HRESULT __stdcall function_3a073d(long a, long b, long c) { return data_48480c->function_3b317e(a, b, c); }
HRESULT __stdcall function_3a0748(long a, long b, long c, long d) { return data_48480c->function_3b31f8(a, b, c, d); }
HRESULT __stdcall function_3a0753(long a, long b, long c) { return data_48480c->function_3b32f9(a, b, c); }
HRESULT __stdcall function_3a075e(long a) { return data_48480c->function_3b4740(a); }
HRESULT __stdcall function_3a0769(long a) { return data_48480c->function_3b474f(a); }
HRESULT __stdcall function_3a0774(qword a, long c, long d, long e, long f) { return data_48480c->function_3b594b(a, c, d, e, f); }
HRESULT __stdcall function_3a0798(long a, long b, long c) { return data_48480c->function_3b4763(a, b, c); }
HRESULT __stdcall function_3a07a3(long a, long b) { return data_48480c->function_3b87be(a, b); }
HRESULT __stdcall function_3a07ae(long a, long b, long c) { return data_48480c->function_3b87f3(a, b, c); }
HRESULT __stdcall function_3a07b9(long a) { return data_48480c->function_3b499a(a); }
HRESULT __stdcall function_3a07c4(long a, long b, long c) { return data_48480c->function_3b65f8(a, b, c); }
HRESULT __stdcall function_3a07cf(long a, long b, long c, long d) { return data_48480c->function_3b49bd(a, b, c, d); }
HRESULT __stdcall function_3a07da(long a, long b) { return data_48480c->function_3b6d0e(a, b); }
HRESULT __stdcall function_3a07e5(qword a, long c, long d, long e) { return data_48480c->function_3b6e23(a, c, d, e); }
HRESULT __stdcall function_3a0806(long a, long b, long c) { return data_48480c->function_3b7003(a, b, c); }
HRESULT __stdcall function_3a0811(long a, long b, long c) { return data_48480c->function_3b71e4(a, b, c); }
HRESULT __stdcall function_3a081c(long a, long b) { return data_48480c->function_3b5b90(a, b); }
HRESULT __stdcall function_3a0827(long a) { return data_48480c->function_3b49ce(a); }
HRESULT __stdcall function_3a0832(long a, long b, long c, long d, long e, long f) { return data_48480c->function_3b8b4f(a, b, c, d, e, f); }
HRESULT __stdcall function_3a0841(long a, long b) { return data_48480c->function_3b8c0b(a, b); }
HRESULT __stdcall function_3a084c(long a, xuid_t user) { return data_48480c->function_3b5bd8(a, user); }
HRESULT __stdcall function_3a086e(long a, xuid_t user) { return data_48480c->function_3b5cf4(a, user); }
HRESULT __stdcall function_3a0890(long a, xuid_t user, long b, long c, long d, long e) { return data_48480c->function_3b8efe(a, user, b, c, d, e); }
HRESULT __stdcall function_3a08c0(long a, long b, long c, long d) { return data_48480c->function_3bb567(a, b, c, d); }
HRESULT __stdcall function_3a08cb(long a, long b, long c, long d) { return data_48480c->function_3bb741(a, b, c, d); }
HRESULT __stdcall function_3a08d6(long a, long b, long c, long d, long e) { return data_48480c->function_3ba817(a, b, c, d, e); }

struct c_machine_task { byte unknown_00[0x24]; dword field_24, field_28; HRESULT function_3a08e5(dword *out); };
HRESULT c_machine_task::function_3a08e5(dword *out)
{
	if (this == 0)
		return 0x80150005;
	out[0] = field_24;
	out[1] = field_28;
	return 0;
}

__forceinline long get_settings(long handle, dword kind, void *data, dword size)
{
	return function_3cf9d6(handle, kind, data, size);
}

HRESULT c_client::function_3a0904(dword *heap_size)
{
	byte settings[0x1ec];

	heap = HeapCreate(0, 0x1000, heap_size != 0 && *heap_size != 0 ? *heap_size : 0x20000);
	if (heap == 0)
		return 0x8007000e;

	s_certificate *certificate = *(s_certificate **)0x10118;
	title_id = certificate->title_id;
	title_version = certificate->version;
	title_region = certificate->region;
	if (certificate->domain != 0)
		domain[0] = certificate->domain;
	memcpy(serial, "999999999999", 12);
	field_1850 = title_id;
	field_1854 = 0;
	field_1858 = title_id;
	field_185c = 0;
	for (dword i = 0; i < 3; i++)
		function_3c1133(servers[i].name, sizeof(servers[i].name), data_4653c0[i], *(char *)domain == 0 ? "" : ".", domain);

	field_94 = function_3cf8ae();
	if (field_94 == -1)
		return 0x80004005;
	if (FAILED(function_3c0ff8(0, 0, 0, 0, &field_724, &field_728)))
		function_3a10f7();
	else
		field_72c = 1;
	if (get_settings(field_94, (domain[0] == 'VRSG' ? 12 : 0) + 1, settings, sizeof(settings)) != 0)
	{
		memcpy(&machine_low, settings, 0x70);
		if (function_3b07d9(&machine_low, data_56ae28) == 0)
			memset(&machine_low, 0, 0x6c);
	}
	function_3bbd36(field_a0);
	function_3cf913(this);
	references = 1;
	return 0;
}

long c_client::function_3a0a96()
{
	long idle = 1;
	if (field_728 != 0)
		function_3b0670(field_728);
	if (field_734 != 0)
		function_3b0670(field_734);
	if (field_cac != 0)
		function_3b0670(field_cac);
	if (field_14d8 != 0)
	{
		function_3b0670(field_14d8);
		idle = 0;
	}
	if (field_14e0 != 0)
	{
		function_3b0670(field_14e0);
		idle = 0;
	}
	if (field_18a4 != 0 && field_18a4->field_14d0 != 0)
	{
		function_3b0670(field_18a4->field_14d0);
		idle = 0;
	}
	if (field_1398 != 0)
	{
		if (field_139c == 0)
		{
			if (field_1398->field_164 != 0)
			{
				function_3b0670(field_1398->field_164);
				idle = 0;
			}
			if (field_1398->field_170 != 0)
			{
				function_3b0670(field_1398->field_170);
				idle = 0;
			}
		}
		else if (field_1398->field_164 != 0)
		{
			function_3b0670(field_1398->field_164);
			idle = 0;
		}
	}
	for (int i = 0; i < 13; i++)
	{
		if (field_1870[i] != 0)
		{
			if (FAILED(function_3bf685(field_1870[i])))
			{
				void *task = function_3beca2(field_1870[i]);
				if (task != 0 && SUCCEEDED(function_3c0596(field_1870[i], task)))
					while (function_3b065b(task) == 0)
						;
			}
			field_1870[i] = 0;
		}
	}
	return idle;
}

HRESULT c_client::function_3a0bc4(byte *serial)
{
	if (this == 0)
		return 0x80150005;
	HRESULT result = 0;
	dword type;
	long status = function_2d6f9c(0x100, &type, serial, 12, (dword *)&serial);
	if (status != 0)
		result = status;
	return result;
}

void c_client::function_3a0bfa()
{
	if (field_94 != -1)
		function_3cf8fc(field_94);
	function_3a10f7();
	function_3a0a96();
	HeapDestroy(heap);
	heap = 0;
	function_3cf913(0);
}

__forceinline HRESULT last_error()
{
	HRESULT result = HRESULT_FROM_WIN32(GetLastError());
	if (SUCCEEDED(result))
		result = 0x80004005;
	return result;
}

HRESULT __stdcall function_3a0c39(dword *heap_size)
{
	byte network[0x190];

	while (try_lock(&data_484810) != 0)
		function_2d6426(0);
	HRESULT result = 0;
	if (function_3cd58d(0x200, network) != 0)
	{
		result = HRESULT_FROM_WIN32(GetLastError());
		if (SUCCEEDED(result))
			result = 0x80004005;
	}
	if (result == 0)
	{
		c_client *client = data_48480c;
		if (client == 0)
		{
			client = (c_client *)function_3c205d(sizeof(c_client), 0x8001);
			if (client == 0)
				result = 0x8007000e;
			else
			{
				memset(client, 0, sizeof(c_client));
				result = client->function_3a0904(heap_size);
				if (FAILED(result))
				{
					client->function_3a0bfa();
					function_3c2073(client, 0x8001);
					client = 0;
				}
				else
					data_48480c = client;
			}
		}
		else
			client->references++;
		if (FAILED(result))
			function_3cd688();
		else
			client->field_1580.function_3bbcd3(client);
	}
	data_484810 = 0;
	return result;
}

HRESULT __stdcall function_3a0d36()
{
	HRESULT result = 0;
	while (try_lock(&data_484810) != 0)
		function_2d6426(0);
	c_client *client = data_48480c;
	if (client == 0)
		result = 0x80150005;
	else
	{
		client->field_1580.function_3bbcd3(0);
		if (--client->references == 0)
		{
			client->function_3a0bfa();
			function_3c2073(client, 0x8001);
			data_48480c = 0;
		}
		function_3cd688();
	}
	data_484810 = 0;
	return result;
}

HRESULT c_client::function_3a0da5(s_lookup *lookup, s_addresses **addresses)
{
	if (lookup->result == 0x1500f0)
		*addresses = &lookup->server->addresses;
	else
		*addresses = 0;
	return lookup->result;
}

HRESULT c_client::function_3a0dcd(s_ticket_task *task, s_ticket **ticket)
{
	if (task->result == 0x1500f0)
	{
		if (task->ticket->field_a8 != 0)
		{
			function_3c210d(task->ticket->field_a8);
			task->ticket->field_a8 = 0;
		}
		*ticket = task->ticket;
		task->ticket = 0;
	}
	else
		*ticket = 0;
	return task->result;
}

void c_client::function_3a0e21(s_console_task *task)
{
	if (task->field_88 != 0)
		function_3b0670(task->field_88);
	if (task->field_ac != 0)
		function_3c210d(task->field_ac);
	if (task->ticket != 0)
		function_3c210d(task->ticket);
	function_3c210d(task);
}

HRESULT c_client::function_3a0e6a(s_console_task *task, void **ticket, dword *cached)
{
	if (task->result == 0x1500f0)
	{
		*cached = task->cached;
		*ticket = task->ticket;
		task->ticket = 0;
	}
	else
		*ticket = 0;
	return task->result;
}

HRESULT c_client::function_3a0ea2(s_services_task *task, void **ticket, dword *cached)
{
	if (task->result == 0x1500f0)
	{
		*cached = task->cached;
		*ticket = task->ticket;
		task->ticket = 0;
	}
	else
		*ticket = 0;
	return task->result;
}

void c_client::function_3a0eda(s_logon_task *task)
{
	dword i;
	for (i = 0; i < task->ticket_count; i++)
		function_3c210d(task->tickets[i]);
	task->ticket_count = 0;
	for (i = 0; i < 16; i++)
		task->services[i].result = 1;
}

HRESULT c_client::function_3a0f2c(s_logon_task *task)
{
	if (this == 0)
		return 0x80150005;
	return task->result;
}

HRESULT c_client::function_3a0f41(s_logon_task *task, long *results)
{
	if (this == 0)
		return 0x80150005;
	if (results != 0)
		memcpy(results, task->user_results, sizeof(task->user_results));
	return task->result;
}

s_user *c_client::function_3a0f6c()
{
	if (this == 0)
		return 0;
	return online_users;
}

long c_client::function_3a0f7a(qword id)
{
	for (dword i = 0; i < 4; i++)
		if (online_users[i].id == id && !(online_users[i].flags & 3))
			return i;
	return -1;
}

long c_client::function_3a0fa8()
{
	if (this == 0)
		return 0;
	return online_users != 0;
}

long c_client::function_3a0fb8()
{
	long result = 1;
	if (this == 0)
		return 1;

	union { byte bytes[4]; dword value; } address = { 0 };
	long other = 0;
	dword single = 0;
	for (int i = 0; i < 16; i++)
	{
		if (services[i].id == 0x14)
		{
			if (FAILED(services[i].result))
				return 1;
			address.value = services[i].address;
			single = services[i].ticket->count == 1;
		}
		else if (SUCCEEDED(services[i].result))
			other = 1;
	}
	if (address.value != 0 && other)
	{
		switch (function_3cfbd1(address.value, single))
		{
		case 0:
		case 1:
			result = 1;
			break;
		case 2:
			result = 2;
			break;
		case 3:
			result = 3;
			break;
		}
	}
	else
		return 1;
	return result;
}

HRESULT c_client::function_3a105a(s_logon_record *record)
{
	HRESULT result = 0;
	if (this == 0)
		return 0x80150005;
	if (logon == 0)
		result = 0x80150002;
	else
	{
		memset(record, 0, sizeof(*record));
		record->size = sizeof(*record) / 4 - 0x35;
		record->version = 1;
		record->total_size = sizeof(*record);
		if (online_users != 0)
			memcpy(record->users, online_users, sizeof(record->users));
		else
			memcpy(record->users, logon->users, sizeof(record->users));
		dword *list = record->services;
		dword count = 0;
		for (dword i = 0; i < 16; i++)
		{
			dword id = logon->services[i].id;
			if (id != 0 && id != 1 && id != 0xe)
				list[count++] = id;
		}
	}
	return result;
}

void c_client::function_3a10f7()
{
	if (field_728 != 0)
	{
		function_3b0670(field_728);
		field_728 = 0;
	}
	if (field_724 != 0)
	{
		function_3bf685(field_724);
		field_724 = 0;
	}
	field_72c = 8;
}

void c_client::function_3a1134()
{
	if (field_734 != 0)
	{
		function_3b0670(field_734);
		field_734 = 0;
	}
	if (field_730 != 0)
	{
		function_3bf685(field_730);
		field_730 = 0;
	}
	field_738 = 8;
}

void c_client::function_3a1171()
{
	if (field_cac != 0)
	{
		function_3b0670(field_cac);
		field_cac = 0;
	}
	if (field_ca8 != 0)
	{
		function_3bf685(field_ca8);
		field_ca8 = 0;
	}
	field_cb0 = 8;
}

long __stdcall function_3a11ae() { return data_48480c->function_3a0fb8(); }

struct s_feedback { dword words[2]; };

// ciphers the block with the keys of all users, then with the key of the hard disk; the digest is of the plain block
void c_client::function_3a11b9(byte *block, byte *digest)
{
	byte key[24];
	byte table[0x180];

	function_2d6f96(data_56ae8c, 16, block, 16, 0, 0, digest);
	for (dword i = 0; i < user_count; i++)
	{
		const byte *secret = user_list[i]->key;
		s_feedback feedback = *(const s_feedback *)data_56ae28;
		function_2d6f96(data_56ae6c, 16, secret, 16, 0, 0, key);
		function_2d6f96(data_56ae58, 16, secret, 16, 0, 0, key + 4);
		function_36d200(key, sizeof(key));
		function_36d1fa(1, table, key);
		function_36d1f4(1, 16, block, block, table, 1, &feedback);
	}
	{
		const byte *secret = XboxHDKey;
		s_feedback feedback = *(const s_feedback *)data_56ae80;
		function_2d6f96(data_56ae6c, 16, secret, 16, 0, 0, key);
		function_2d6f96(data_56ae58, 16, secret, 16, 0, 0, key + 4);
		function_36d200(key, sizeof(key));
		function_36d1fa(1, table, key);
		function_36d1f4(1, 16, block, block, table, 1, &feedback);
	}
}

// the way back; tells whether the digest fits
long c_client::function_3a1308(byte *block, byte *digest)
{
	byte key[24];
	byte table[0x180];
	byte own_digest[20];

	{
		const byte *secret = XboxHDKey;
		s_feedback feedback = *(const s_feedback *)data_56ae80;
		function_2d6f96(data_56ae6c, 16, secret, 16, 0, 0, key);
		function_2d6f96(data_56ae58, 16, secret, 16, 0, 0, key + 4);
		function_36d200(key, sizeof(key));
		function_36d1fa(1, table, key);
		function_36d1f4(1, 16, block, block, table, 0, &feedback);
	}
	for (long i = user_count - 1; i >= 0; i--)
	{
		const byte *secret = user_list[i]->key;
		s_feedback feedback = *(const s_feedback *)data_56ae28;
		function_2d6f96(data_56ae6c, 16, secret, 16, 0, 0, key);
		function_2d6f96(data_56ae58, 16, secret, 16, 0, 0, key + 4);
		function_36d200(key, sizeof(key));
		function_36d1fa(1, table, key);
		function_36d1f4(1, 16, block, block, table, 0, &feedback);
	}
	function_2d6f96(data_56ae8c, 16, block, 16, 0, 0, own_digest);
	return memcmp(own_digest, digest, sizeof(own_digest)) == 0;
}

HRESULT c_client::function_3a1459(s_lookup *lookup)
{
	s_server *server = lookup->server;
	s_addresses *answer = lookup->answer;
	if (lookup->result == 0)
	{
		if (answer == 0)
		{
			dword state = server->state;
			if (state >= 4)
				lookup->result = 0x1500f0;
			else if (state == 2)
				lookup->result = 0x80151904;
			else if (state == 3)
				lookup->result = 0x80151903;
		}
		else if (answer->status != 0x2734)
		{
			if (answer->status == 0)
			{
				memcpy(&server->addresses, answer, sizeof(server->addresses));
				server->state = 4;
				lookup->result = 0x1500f0;
			}
			else if (answer->status == 0x274c)
			{
				current->error = 0x274c;
				server->state = 2;
				lookup->result = 0x80151904;
			}
			else
			{
				current->error = answer->status;
				server->state = 3;
				lookup->result = 0x80151903;
			}
			lookup->answer = 0;
			function_3cd13c(answer);
		}
	}
	return lookup->result;
}

void c_client::function_3a1512(s_lookup *lookup)
{
	s_addresses *answer = lookup->answer;
	if (lookup->result == 0)
	{
		if (answer != 0)
		{
			function_3cd13c(answer);
			lookup->server->state = 0;
		}
		lookup->result = 0x80151904;
	}
	lookup->answer = 0;
	lookup->server = 0;
}

HRESULT c_client::function_3a1544(long index, void *event, s_lookup *lookup)
{
	HRESULT result = 0;
	memset(lookup, 0, sizeof(*lookup));
	s_server *server = &servers[index];
	function_3b064a(lookup);
	lookup->result = 0;
	lookup->run = &c_client::function_3a1459;
	lookup->cleanup = &c_client::function_3a1512;
	lookup->server = server;
	for (;;)
	{
		switch ((dword)exchange_if(&server->state, 1, 0))
		{
		case 3:
			exchange_if(&server->state, 0, 3);
			continue;
		case 2:
			exchange_if(&server->state, 0, 2);
			continue;
		case 1:
			lookup->result = 0;
			result = 0;
			break;
		case 4:
		case 5:
			lookup->result = 0x1500f0;
			result = 0;
			break;
		case 0:
		{
			lookup->event = event;
			HRESULT status = function_3cd125(server, event, &lookup->answer);
			if (status != 0 || lookup->answer == 0)
			{
				server->state = 3;
				lookup->answer = 0;
				status = 0x80151903;
			}
			result = status;
			lookup->result = status;
			break;
		}
		}
		break;
	}
	return result;
}

__forceinline long send_to(long socket, s_buffer *buffers, long count, dword *sent, long flags, const s_address *address, long address_size, s_overlapped *overlapped, long done)
{
	return function_3cd263(socket, buffers, count, sent, flags, address, address_size, overlapped, done);
}

HRESULT c_client::function_3a1630(s_ticket_task *task)
{
	byte data[0x5c0];
	dword size = sizeof(data);

	HRESULT result = function_3c3d33(task->field_34, task->user, data, &size, task->ticket);
	if (FAILED(result))
	{
		current->no_memory = 1;
		result = 0x80150008;
	}
	else
	{
		s_address address;
		address.family = 2;
		address.address = task->addresses->list[task->attempt % task->addresses->count];
		address.port = 0x5800;
		s_buffer buffer;
		buffer.size = size;
		buffer.data = data;
		task->send.event = task->event;
		if (send_to(current->socket, &buffer, 1, &size, 0, &address, sizeof(address), &task->send, 0) == -1)
		{
			current->ticket_state = 4;
			current->error = function_3cd718();
			result = 0x80151908;
		}
		else
		{
			current->ticket_state = 1;
			task->deadline = function_3314b0() + data_4653d4[task->attempt];
			function_3cf990(task->timer, task->event, data_4653d4[task->attempt]);
		}
	}
	return result;
}

HRESULT c_client::function_3a174c(s_ticket_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case 6:
		result = function_3a1459(&task->lookup);
		if (result == 0x1500f0)
		{
			function_3a0da5(&task->lookup, &task->addresses);
			current->ticket_lookup = 2;
			task->buffer.size = sizeof(task->reply);
			task->buffer.data = task->reply;
			function_3c2507(current->socket, &task->buffer, 1, 0, task->event, &task->receive);
			result = function_3a1630(task);
			if (FAILED(result))
			{
				task->result = result;
				break;
			}
			result = function_3c248a(&task->receive, 0);
			if (FAILED(result))
			{
				current->ticket_state = 4;
				current->error = result;
				task->result = 0x80151908;
				break;
			}
			task->state = 8;
		}
		else if (FAILED(result))
		{
			current->ticket_lookup = 3;
			task->result = result;
		}
		break;
	case 8:
		result = function_3b065b(&task->receive);
		if (result == 0x1500f0)
		{
			dword size = 0;
			function_3c2282(&task->receive, &size, 0, 0);
			result = function_3c406d(task->reply, size, task->ticket);
			dword code = result & 0xffff;
			if (code == 0x25 || code == 0x19)
			{
				if (task->refused < 2)
				{
					task->refused++;
					result = function_3a1630(task);
					if (FAILED(result))
					{
						task->result = result;
						break;
					}
					result = function_3c248a(&task->receive, 0);
					if (FAILED(result))
					{
						current->ticket_state = 4;
						current->error = result;
						task->result = 0x80151908;
						break;
					}
				}
				else
				{
					current->ticket_state = 3;
					current->error = result;
					task->result = 0x80151908;
					break;
				}
			}
			else if (result == 0xc000006d)
			{
				result = function_3c248a(&task->receive, 0);
				if (FAILED(result))
				{
					current->ticket_state = 4;
					current->error = result;
					task->result = 0x80151908;
					break;
				}
			}
			else if (result == 0xc000009a)
			{
				current->ticket_state = 6;
				task->result = 0x80150008;
				break;
			}
			else if (FAILED(result))
			{
				current->ticket_state = 3;
				current->error = result;
				if (task->field_34 == 0 && (code == 6 || code == 0x18))
				{
					current->flag_4 |= 1;
					task->result = 0x80151006;
					break;
				}
				task->result = 0x80151908;
				break;
			}
			else
			{
				current->ticket_state = 2;
				task->state = 99;
				task->result = 0x1500f0;
				if (task->ticket->field_ac != 0)
				{
					function_3c210d(task->ticket->field_ac);
					task->ticket->field_ac = 0;
				}
			}
		}
		else if (FAILED(result))
		{
			current->ticket_state = 5;
			current->error = result;
			task->result = 0x80151908;
		}
		else if (function_3314b0() >= task->deadline)
		{
			task->attempt++;
			if (task->attempt >= data_4653cc)
			{
				current->ticket_state = 7;
				task->result = 0x80151909;
			}
			else
			{
				result = function_3a1630(task);
				if (FAILED(result))
					task->result = result;
			}
		}
		break;
	}
	if (task->result != 0)
		task->state = 99;
	return task->result;
}
