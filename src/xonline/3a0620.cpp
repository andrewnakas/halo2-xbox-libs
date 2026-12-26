// The online library's exported entries: each forwards to the client object. Startup and cleanup of the client.
// @flags /O1
typedef unsigned char byte;
typedef unsigned short word;
typedef unsigned long dword;
typedef long HRESULT;

struct xuid_t { dword a, b, c; };

struct s_task
{
	byte unknown_00[0xc];
	HRESULT result;
	byte *results;
	byte unknown_14[0x66c - 0x14];
	byte *field_66c;
};

struct s_logon_result { byte unknown_00[0x24]; dword field_24; dword field_28; };

struct s_event_source_3bbcd3 { void function_3bbcd3(void *owner); };

struct c_client
{
	long references;            // 0x0
	dword title_id;             // 0x4
	dword title_version;
	dword title_region;
	byte unknown_10[0xc];
	dword logon_server_tag;     // 0x1c
	byte unknown_20[4];
	dword field_24[0x1c];
	long logon_event;           // 0x94
	void *heap;                 // 0x98
	byte unknown_9c[0x1580 - 0x9c];
	s_event_source_3bbcd3 field_1580;
	byte unknown_1581[0x1ba0 - 0x1581];

	HRESULT function_3b065b(void *task);
	HRESULT function_3b0670(void *task);
	HRESULT function_3b0a87(long, long);
	HRESULT function_3a4fd5(long, long, long, long, long);
	HRESULT function_3a0f2c(long);
	HRESULT function_3a55d3(long, long, long);
	HRESULT function_3a0f41(long, long);
	HRESULT function_3a0f6c();
	HRESULT function_3a38b7(long, long);
	HRESULT function_3a105a(long);
	HRESULT function_3b05ef(long);
	HRESULT function_3b0fbe(long, long, long);
	HRESULT function_3b3a94(long, long, long, long, long, long, long, long);
	HRESULT function_3b3b0f(long, word, long, long, long, long, long, long, long, long);
	HRESULT function_3b314c(long, long, long);
	HRESULT function_3b381f(long, word, long, long);
	HRESULT function_3b3b7a(long, long, long, long);
	HRESULT function_3b5bd8(long, xuid_t);
	HRESULT function_3b8efe(long, xuid_t, long, long, long, long);
	HRESULT function_3a0904(dword *parameters);
	void function_3a0bfa();
	void function_3a10f7();
	HRESULT function_3a0a96();
	void function_3cf913(void *);
};

extern c_client *data_48480c;
extern long data_484810;

HRESULT __stdcall function_3a0620(void *task) { return data_48480c->function_3b065b(task); }
HRESULT __stdcall function_3a062b(void *task) { return data_48480c->function_3b0670(task); }
HRESULT __stdcall function_3a0636(long a, long b) { return data_48480c->function_3b0a87(a, b); }
HRESULT __stdcall function_3a0641(long a, long b, long c, long d, long e) { return data_48480c->function_3a4fd5(a, b, c, d, e); }
HRESULT __stdcall function_3a06a8(long a, long b, long c, long d, long e, long f, long g, long h) { return data_48480c->function_3b3a94(a, b, c, d, e, f, g, h); }
HRESULT __stdcall function_3a06b7(long a, word b, long c, long d, long e, long f, long g, long h, long i, long j) { return data_48480c->function_3b3b0f(a, b, c, d, e, f, g, h, i, j); }
HRESULT __stdcall function_3a06f2(long a, word b, long c, long d) { return data_48480c->function_3b381f(a, b, c, d); }
HRESULT __stdcall function_3a084c(long a, xuid_t user) { return data_48480c->function_3b5bd8(a, user); }
HRESULT __stdcall function_3a0890(long a, xuid_t user, long b, long c, long d, long e) { return data_48480c->function_3b8efe(a, user, b, c, d, e); }

struct c_logon { byte unknown_00[0x24]; dword field_24, field_28; HRESULT function_3a08e5(dword *out); };
HRESULT c_logon::function_3a08e5(dword *out)
{
	if (this == 0)
		return 0x80150005;
	out[0] = field_24;
	out[1] = field_28;
	return 0;
}

HRESULT __stdcall function_3a0da5(s_task *task, byte **results)
{
	if (task->result == 0x1500f0)
		*results = task->results + 0x1c;
	else
		*results = 0;
	return task->result;
}

struct c_socket_event;
long __stdcall function_3cf8fc(long);
void __stdcall function_3cf913(void *);
extern "C" int __stdcall HeapDestroy(void *);

void c_client::function_3a0bfa()
{
	if (logon_event != -1)
		function_3cf8fc(logon_event);
	function_3a10f7();
	function_3a0a96();
	HeapDestroy(heap);
	heap = 0;
	function_3cf913(0);
}

extern "C" void __stdcall Sleep(dword);
inline long try_lock(long *lock) { __asm { mov eax, 0
 mov ecx, lock
 mov edx, 1
 cmpxchg [ecx], edx } }
void __stdcall function_3cd688();
void __stdcall function_3c2073(void *, dword);
void __stdcall function_2d6426(dword);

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
