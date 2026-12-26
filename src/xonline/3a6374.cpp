// Online library: request state machine of a session (3a6374, 3a641c), the table walks of the client (3a64d4 to 3a6dcf),
// the session teardown and the invite send and answer (3a6f06 to 3a76ee).
// @flags /O1
typedef unsigned char byte;
typedef unsigned short word;
typedef unsigned long dword;
typedef long HRESULT;

#define FIELD(type, base, off) (*(type *)((byte *)(base) + (off)))

// the client's and the session's fields that retail reaches through a global symbol displacement
extern byte data_01c574;
extern byte data_01773c;
extern byte data_1500f0;
extern byte data_1500f1;
#define SESSION_DWORD(self, sym) (*(dword *)((byte *)(self) + (dword)&(sym)))

struct xuid_t { dword a, b, c; };

// one user slot of the client: 0x70 bytes
struct s_user { dword a, b; byte unknown_08[0x70 - 8]; };

struct c_client;

// a request object: 0x2c8 bytes (0x1a50 for the 0x18 one), fields used by this file only
struct c_request
{
	byte unknown_00[0x164];
	dword state;                  // 0x164
	dword field_168;
	byte *buffer;                 // 0x16c
	dword field_170;
	dword field_174;
	dword field_178;
	byte unknown_17c[0x1a0 - 0x17c];
	dword field_1a0;
	dword field_1a4;
};

// a session, allocated by function_3a71e3 (0x1c578 bytes)
struct c_session
{
	byte unknown_00[0xc];
	c_request *field_0c;          // 0x0c
	c_request *field_10;          // 0x10
	c_request *field_14;          // 0x14
	c_request *field_18;          // 0x18
	dword user_index;             // 0x1c

	HRESULT function_3a6374();
	HRESULT function_3a641c();
};

// the client object (data_48480c); its own fields are reached through FIELD() and symbol displacements
struct c_client
{
	HRESULT function_3a5d94(long, long, long, long);
	HRESULT function_3a5e3f(long);
	HRESULT function_3a69a3(long);
	HRESULT function_3a6ba5(long, long, long, long);
	long function_3a0f6c();
	HRESULT function_3cfd65(byte *, dword);
	HRESULT function_3b065b(void *);
	HRESULT function_3b0670(void *);
	HRESULT function_3a67ab(long, long);
	HRESULT function_3a9e2f(long);
	HRESULT function_3a6f70(long);
	HRESULT function_3a6cb6();
	HRESULT function_3a641c();
	HRESULT function_3a680e(long);
	HRESULT function_3a6fb1(long);
	HRESULT function_3a7074(long);
	HRESULT function_3a7136(long, long, long, long, long, long, long, long, long, long, long);
	HRESULT function_3a71e3(long, long, long, long);
	HRESULT function_3a743d(long, long, long, long, long, long, long, long, long, long);
	HRESULT function_3a76ee(long, long, long, long, long);
	HRESULT function_3a66cc(long, long, long, long);
	HRESULT function_3a6dcf(long, long, long);
	HRESULT function_3a6f06(long, long, long);
	HRESULT function_3a666c(long, dword *);
	long function_3a9208(long);
	HRESULT function_3a9e2f2(long);
	HRESULT function_3a66cc(long, long, dword *, long);
};

extern c_client *data_48480c;

void *__stdcall function_3a91fc(long);
void __stdcall function_3a8ea5(long, dword *, dword *);
HRESULT __stdcall function_2d61cb(dword);

#define OWNER(self) (*(c_client **)((byte *)(self) + (dword)&data_01c574))

// 3a6374: first request of the session, state 3 -> sends the 0x413 message, then the request goes on
HRESULT c_session::function_3a6374()
{
	HRESULT result = 0;
	long base = OWNER(this)->function_3a0f6c();
	if (field_14->state == 3)
	{
		field_14->field_170 = 0x28;
		byte *buf = field_14->buffer;
		FIELD(dword, buf, 0) = 0x413;
		FIELD(dword, buf, 4) = 8;
		FIELD(dword, buf, 8) = user_index;
		FIELD(dword, buf, 0x20) = ((s_user *)base)[user_index].a;
		FIELD(dword, buf, 0x24) = ((s_user *)base)[user_index].b;
		if (OWNER(this)->function_3cfd65(buf + 0xc, result) != 6)
			result = 0x80004005;
		else
		{
			field_14->field_174 = (dword)&field_14->field_1a0;
			field_14->field_178 = 0x124;
			field_14->state = result;
			SESSION_DWORD(this, data_01773c) = result;
		}
	}
	return result;
}

// 3a641c: the same for the 0x18 request, with its own message numbers
HRESULT c_session::function_3a641c()
{
	HRESULT result = 0;
	long base = OWNER(this)->function_3a0f6c();
	if (field_18->state == 3)
	{
		field_18->field_170 = 0x34;
		byte *buf = field_18->buffer;
		FIELD(dword, buf, 0) = 8;
		FIELD(dword, buf, 4) = 0x14;
		FIELD(dword, buf, 8) = user_index;
		FIELD(dword, buf, 0x20) = ((s_user *)base)[user_index].a;
		FIELD(dword, buf, 0x24) = ((s_user *)base)[user_index].b;
		FIELD(word, buf, 0x28) = 6;
		FIELD(dword, buf, 0x2a) = result;
		FIELD(word, buf, 0x2e) = 0x3e8;
		FIELD(dword, buf, 0x30) = 0x1870;
		if (OWNER(this)->function_3cfd65(buf + 0xc, result) != 6)
			result = 0x80004005;
		else
		{
			field_18->field_174 = (dword)&field_18->field_1a0;
			field_18->field_178 = 0x18ae;
			field_18->state = result;
		}
	}
	return result;
}

// 3a695e, 3a6969, 3a6f9b, 3a6fa6: forwarders to the client object
HRESULT __stdcall function_3a695e(long a, long b, long c, long d) { return data_48480c->function_3a5d94(a, b, c, d); }
HRESULT __stdcall function_3a6969(long a) { return data_48480c->function_3a5e3f(a); }
HRESULT __stdcall function_3a6f9b(long a) { return data_48480c->function_3a69a3(a); }
HRESULT __stdcall function_3a6fa6(long a, long b, long c, long d) { return data_48480c->function_3a6ba5(a, b, c, d); }

// 3a6f70: releases one entry, notifies the list when it is in use
HRESULT c_client::function_3a6f70(long x)
{
	dword *entry = (dword *)function_3a91fc(x);
	if (entry[2] != 0)
		function_3a67ab(x, entry[0]);
	return function_3a9e2f(x);
}

// 3a666c: looks for the key among the 0x34-byte entries of the list (count = a); 0 if found, 1 if not
HRESULT c_client::function_3a666c(long count, dword *key)
{
	dword table;
	dword n;
	function_3a8ea5(count, &table, &n);
	for (long i = 0; i < count; i++)
	{
		byte *e = (byte *)table + i * 0x34;
		if (((dword *)e)[0] == key[0] && ((dword *)e)[1] == key[1] && e[0x10] == ((byte *)key)[0x24] && ((dword *)e)[5] == key[5])
			return 0;
	}
	return 1;
}

// 3a67ab: stores the code of a result into the entry of a (p8, the client is ecx)
HRESULT c_client::function_3a67ab(long a, long code)
{
	dword *entry = (dword *)function_3a91fc(a);
	dword index = function_3a9208(a);
	if (code >= 0)
		code = (dword)&data_1500f0;
	else if (code == 0x80070524)
		code = 0x80152007;
	else if (code == 0x80070525)
		code = 0x80152008;
	entry[2] = 0;
	entry[0] = code;
	FIELD(dword, this, index * 72 + 0x13e8) = 0;
	return function_2d61cb(FIELD(dword, a, 8));
}

// 3a6974: clears the 0x4268 dwords of the table at this, then initialises its 1000 entries of 0x44 bytes (p0, ecx)
struct c_table
{
	byte unknown_00[0x109a4];
	dword field_109a4;
	void function_3a5d58(byte *entry);
	void function_3a6974();
};

void c_table::function_3a6974()
{
	dword *p = (dword *)this;
	for (long i = 0; i < 0x4268; i++)
		p[i] = 0;
	field_109a4 = 0;
	byte *entry = (byte *)this;
	for (long n = 0x3e8; n != 0; n--)
	{
		function_3a5d58(entry);
		entry += 0x44;
	}
}

// 3a6f06: finds the entry whose key matches (a, key[0], key[1]) and calls 3a6dcf on it (p16, stdcall)
HRESULT __stdcall function_3a6f06(c_client *c, long a, long b, dword *key)
{
	HRESULT result = 0;
	dword count = FIELD(dword, c, 0x138a8);
	dword index = 0;
	if (count != 0)
	{
		dword *entry = (dword *)FIELD(dword *, c, 0x109cc);
		do
		{
			if (entry[0] == key[0] && entry[1] == key[1])
				break;
			index++;
			entry = (dword *)((byte *)entry + 12);
		} while (index < count);
	}
	if (index != count)
		result = c->function_3a6dcf(index, b, (long)key);
	return result;
}
