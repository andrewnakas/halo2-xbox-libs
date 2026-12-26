// Online library: starting the logon task and the task that changes the users of a logon, the name check request,
// and the bookkeeping of the peer list (pool of peers, groups by address key, sort order, request body).
// @flags /O1 /Oi
#include "xl.h"

typedef unsigned short wchar;

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	void __cdecl qsort(void *, unsigned int, unsigned int, int (__cdecl *)(const void *, const void *));
	dword __stdcall XNetGetEthernetLinkStatus();
	void *__stdcall CreateEventA(void *, long, long, const char *);
	int __stdcall WideCharToMultiByte(dword, dword, const wchar *, int, char *, int, const char *, long *);
}

// stores value if *slot is empty; returns what was there
inline void *set_if_empty(void **slot, void *value)
{
	__asm
	{
		mov eax, 0
		mov ecx, slot
		mov edx, value
		cmpxchg [ecx], edx
	}
}

#pragma pack(push, 4)
struct s_user_id { qword id; dword flags; };

struct s_user                     // 0x70 bytes, four per console
{
	qword id;
	dword flags;                  // low two bits: guest number
	byte unknown_0c[0x70 - 0xc];
};

struct s_service                  // 0x14 bytes
{
	dword id;
	byte unknown_04[8];
	long result;
	long field_10;
};

struct s_address { short family; word port; dword address; byte zero[8]; };

struct __single_inheritance c_client;
struct s_logon_task;
typedef HRESULT (c_client::*logon_callback)(s_logon_task *);
struct s_name_task;
typedef HRESULT (c_client::*name_callback)(s_name_task *);

struct s_logon_task               // 0x414 bytes
{
	logon_callback run;           // 0x0
	logon_callback cleanup;       // 0x4
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword field_10;
	dword state;                  // 0x14
	byte unknown_18[0x30 - 0x18];
	dword flag_0 : 3;             // 0x30
	dword no_event : 1;
	dword flag_4 : 3;
	dword error_7 : 3;
	dword error_10 : 3;
	dword error_13 : 3;
	dword flag_16 : 16;
	dword socket_error;           // 0x34
	dword field_38, field_3c, field_40, field_44, field_48;
	long socket;                  // 0x4c
	void *buffer;                 // 0x50
	byte unknown_54[0xb4 - 0x54];
	dword field_b4;
	dword field_b8;
	byte unknown_bc[0xcc - 0xbc];
	s_user users[4];              // 0xcc
	s_service services[16];       // 0x28c
	byte unknown_3cc[0x414 - 0x3cc];

	void set_socket_error();
};

struct s_request                  // the web request inside a task
{
	byte unknown_00[0xc];
	HRESULT result;
	byte unknown_10[0x150 - 0x10];
};

struct s_name_task
{
	name_callback run;            // 0x0
	void (c_client::*cleanup)(s_name_task *);
	void *event;                  // 0x8
	dword state;                  // 0xc
	s_request request;            // 0x10
	dword request_open;           // 0x160
	word count;                   // 0x164
	word unknown_166;
	byte data[1];                 // 0x168
};

struct s_name_request { dword title_id; word language; word count; byte names[1]; };

struct s_peer_task
{
	byte unknown_00[0x164];
	dword field_164;
	dword field_168;
	void *body;                   // 0x16c
	dword body_size;              // 0x170
	byte *reply;                  // 0x174
	dword reply_size;             // 0x178
	byte unknown_17c[0x1a0 - 0x17c];
	byte reply_data[0x124];       // 0x1a0
};

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_08[0x9c - 8];
	long field_9c;                // 0x9c
	byte unknown_a0[0xc0 - 0xa0];
	void *logon_event;            // 0xc0
	s_logon_task *current;        // 0xc4
	s_logon_task *logon;          // 0xc8
	s_logon_task *change;         // 0xcc
	s_user *old_users;            // 0xd0
	s_service services[16];       // 0xd4
	s_user users[4];              // 0x214
	s_user kept_users[4];         // 0x3d4
	long user_count;              // 0x594
	s_user *user_list[4];         // 0x598
	byte unknown_5a8[0x6b8 - 0x5a8];
	dword field_6b8;
	byte unknown_6bc[0x730 - 0x6bc];
	dword field_730, field_734, field_738;
	byte unknown_73c[0xca8 - 0x73c];
	dword field_ca8, field_cac, field_cb0;

	HRESULT function_3a4fd5(s_user *users, dword *services, long service_count, void *event, s_logon_task **out);
	HRESULT function_3a55d3(s_user *users, void *event, s_logon_task **out);
	HRESULT function_3a596e(s_name_task *task, long, HRESULT *results);
	void function_3a59e0(s_name_task *task);
	HRESULT function_3a5a13(s_name_task *task);
	HRESULT function_3a5aea(word count, dword request_size, dword reply_size, name_callback run, void *event, s_name_task **out, void **request, void **reply);
	HRESULT function_3a5b82(word count, const wchar **names, word language, void *event, s_name_task **out);
	HRESULT function_3a5ce4(long type, long);
	HRESULT function_3a5e69(long, long index);
	HRESULT function_3a5ea6(s_peer_task *task);
	void function_3a5ecd(s_peer_task *task);

	s_user *function_3a0f6c();
	void function_3a1134();
	void function_3a1171();
	HRESULT function_3a3700(s_logon_task *);
	HRESULT function_3a3a80(s_logon_task *);
	HRESULT function_3ae379(long);
	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	HRESULT function_3b46fc(long);
	HRESULT function_3b4722(long);
	HRESULT function_3b57b9();
	HRESULT function_3b839a(s_user *, void *event, dword *);
	HRESULT function_3b8568(s_user *, s_user *, void *event, dword *);
	HRESULT function_3b9d63(s_request *, byte **data, dword *size, qword *, qword *, dword *status, long);
	HRESULT function_3ba40f(long, long, const char *, void *reply, dword reply_size, long, long, void *request, dword request_size, dword timeout, void *event, s_request *, long, long);
	HRESULT function_3c0ff8(long, long, void *event, long, dword *, dword *);
	void function_3c1f83(s_request *);
	void *function_3c209b(dword size, dword tag);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
	HRESULT function_3c64e3(s_peer_task *);
	void function_3cfd2e();
	dword function_3cfd65(void *address, long);
};

long __stdcall function_3cd188(long, long, long);
long __stdcall function_3cd1b4(long, long, long, const void *, long);
long __stdcall function_3cd1d2(long, const void *, long);
dword __stdcall function_3cd718();
void __stdcall function_3303f3(qword *);
extern const char *data_465404;

__forceinline void s_logon_task::set_socket_error()
{
	error_7 = 4;
	error_10 = 4;
	error_13 = 4;
	socket_error = function_3cd718();
}

__forceinline long bind_socket(long socket, const s_address *address)
{
	return function_3cd1d2(socket, address, sizeof(*address));
}

HRESULT c_client::function_3a4fd5(s_user *in_users, dword *in_services, long in_count, void *event, s_logon_task **out)
{
	HRESULT result;
	long i, j;

	if (this == 0)
		return 0x80150005;

	long has_2 = 0;
	long has_6 = 0;
	long has_f = 0;
	long has_12 = 0;
	long has_13 = 0;
	long has_14 = 0;
	s_logon_task *task = 0;

	if (!(XNetGetEthernetLinkStatus() & 1))
	{
		result = 0x80151000;
		goto done;
	}
	function_3cfd2e();
	task = (s_logon_task *)function_3c20a0(sizeof(s_logon_task), 0x801a);
	if (task == 0)
	{
		result = 0x80150008;
		goto done;
	}
	if (set_if_empty((void **)&logon, task) != 0)
	{
		result = 0x80150009;
		goto done;
	}
	current = logon;
	task->buffer = function_3c20a0(0x38f8, 0x8043);
	if (task->buffer == 0)
	{
		result = 0x80150008;
		goto done;
	}

	long count = 0;
	for (i = 0; i < in_count; i++)
	{
		for (j = 0; j < count; j++)
			if (task->services[j].id == in_services[i])
				break;
		if (j == count)
		{
			task->services[count++].id = in_services[i];
			switch (in_services[i])
			{
			case 0x14: has_14 = 1; break;
			case 0x13: has_13 = 1; break;
			case 0x12: has_12 = 1; break;
			case 0xf: has_f = 1; break;
			case 6: has_6 = 1; break;
			case 2: has_2 = 1; break;
			}
		}
	}
	if (in_users != 0)
	{
		for (i = 0; i < 4; i++)
		{
			if (in_users[i].id != 0)
			{
				task->services[count++].id = 1;
				if (!has_12)
				{
					task->services[count++].id = 0x12;
					has_12 = 1;
				}
				break;
			}
		}
	}
	if (has_6 && !has_14)
		task->services[count++].id = 0x14;
	if (has_13 && !has_2)
	{
		task->services[count++].id = 2;
		has_2 = 1;
	}
	if (has_12)
	{
		if (!has_2)
			task->services[count++].id = 2;
		if (!has_f)
		{
			task->services[count++].id = 0xf;
			has_f = 1;
		}
	}
	if (has_f)
		task->services[count++].id = 0xe;

	for (j = 0; j < count - 1; j++)
		for (i = j + 1; i < count; i++)
			if (task->services[j].id > task->services[i].id)
			{
				dword id = task->services[j].id;
				task->services[j].id = task->services[i].id;
				task->services[i].id = id;
			}
	for (i = 0; i < 16; i++)
		task->services[i].result = 1;

	if (in_users != 0)
		memcpy(task->users, in_users, sizeof(task->users));
	else
		memset(task->users, 0, sizeof(task->users));

	for (i = 0; i < 4; i++)
	{
		if (task->users[i].id != 0 && (task->users[i].flags & 3))
		{
			task->users[i].flags |= 0x30000;
			for (j = 0; j < 4; j++)
				if (task->users[j].id == task->users[i].id && !(task->users[j].flags & 3))
					break;
			if (j == 4)
			{
				result = 0x80150004;
				goto done;
			}
		}
	}

	user_count = 0;
	for (i = 0; i < 4; i++)
	{
		if (task->users[i].id != 0)
		{
			for (j = 0; j < user_count; j++)
				if (user_list[j]->id == task->users[i].id)
					break;
			if (j == user_count)
				user_list[user_count++] = &task->users[i];
		}
	}
	for (i = 0; i < user_count - 1; i++)
		for (j = i + 1; j < user_count; j++)
			if (user_list[i]->id > user_list[j]->id)
			{
				s_user *user = user_list[i];
				user_list[i] = user_list[j];
				user_list[j] = user;
			}

	function_3b064a(task);
	task->run = &c_client::function_3a3a80;
	task->cleanup = &c_client::function_3a3700;
	task->result = 0;
	task->field_10 = 0;
	task->socket = -1;
	task->field_38 = 1;
	task->field_3c = 1;
	task->field_40 = 1;
	if (field_9c)
	{
		task->field_3c = 0;
		task->field_40 = 0;
		task->field_44 = 1;
		field_9c = 0;
	}
	qword time;
	function_3303f3(&time);
	if (time < 0x1c19a15f088ea60)
		task->field_40 = 0;

	void *used_event = event;
	if (used_event == 0)
	{
		used_event = logon_event = CreateEventA(0, 0, 0, 0);
		if (used_event == 0)
		{
			task->no_event = 1;
			result = 0x80150008;
			goto done;
		}
	}
	task->event = used_event;
	task->state = 1;
	*out = task;

	if (field_738 == 0 || field_738 == 8)
	{
		result = function_3c0ff8(1, 0, event, 0, &field_730, &field_734);
		if (FAILED(result))
			function_3a1134();
		else
			field_738 = 1;
	}
	if (field_cb0 == 0 || field_cb0 == 8)
	{
		result = function_3c0ff8(2, 0, event, 0, &field_ca8, &field_cac);
		if (FAILED(result))
			function_3a1171();
		else
			field_cb0 = 1;
	}

	task->socket = function_3cd188(2, 2, 0);
	if (task->socket == -1)
	{
		task->set_socket_error();
		task->result = 0x80150007;
		goto done;
	}
	s_address address;
	address.family = 2;
	address.address = 0;
	address.port = 0xe904;
	if (bind_socket(task->socket, &address) != 0)
	{
		task->set_socket_error();
		task->result = 0x80150007;
		goto done;
	}
	function_3cd1b4(task->socket, 0xffff, 0x4001, this, 4);
	if (FAILED(function_3b57b9()))
	{
		result = 0x80150008;
		goto done;
	}
	if (FAILED(function_3b839a(task->users, task->event, &task->field_b4)))
	{
		result = 0x80150008;
		goto done;
	}
	function_3a3a80(task);
	result = 0;
done:
	if (FAILED(result))
	{
		*out = 0;
		if (task != 0)
		{
			if (task->buffer != 0)
				function_3c20d2(task->buffer, 0x8043);
			if (logon == task)
			{
				logon = 0;
				current = 0;
			}
			function_3c20d2(task, 0x801a);
		}
	}
	return result;
}

HRESULT c_client::function_3a55d3(s_user *in_users, void *event, s_logon_task **out)
{
	HRESULT result;
	long i, j;

	if (this == 0)
		return 0x80150005;

	s_logon_task *task = (s_logon_task *)function_3c20a0(sizeof(s_logon_task), 0x801a);
	if (task == 0)
	{
		result = 0x80150008;
		goto done;
	}
	if (set_if_empty((void **)&change, task) != 0)
	{
		result = 0x80150009;
		goto done;
	}
	current = change;
	field_6b8 = 0;
	memcpy(task->services, services, sizeof(services));
	for (i = 0; i < 16; i++)
	{
		task->services[i].result = 1;
		task->services[i].field_10 = 0;
	}
	memcpy(task->users, in_users, sizeof(task->users));

	for (i = 0; i < 4; i++)
	{
		if (task->users[i].id != 0 && (task->users[i].flags & 3))
		{
			task->users[i].flags |= 0x30000;
			for (j = 0; j < 4; j++)
				if (task->users[j].id == task->users[i].id && !(task->users[j].flags & 3))
					break;
			if (j == 4)
			{
				result = 0x80150004;
				goto done;
			}
		}
	}

	user_count = 0;
	for (i = 0; i < 4; i++)
	{
		if (task->users[i].id != 0)
		{
			for (j = 0; j < user_count; j++)
				if (user_list[j]->id == task->users[i].id)
					break;
			if (j == user_count)
				user_list[user_count++] = &task->users[i];
		}
	}
	for (i = 0; i < user_count - 1; i++)
		for (j = i + 1; j < user_count; j++)
			if (user_list[i]->id > user_list[j]->id)
			{
				s_user *user = user_list[i];
				user_list[i] = user_list[j];
				user_list[j] = user;
			}

	function_3b064a(task);
	task->run = &c_client::function_3a3a80;
	task->cleanup = &c_client::function_3a3700;
	task->result = 0;
	task->field_10 = 0;
	task->socket = -1;
	task->field_48 = 1;
	logon->field_b8 = 1;
	task->field_38 = 1;
	task->field_3c = 1;
	task->field_40 = 1;
	if (event == 0)
		task->event = logon->event;
	else
		task->event = event;
	task->state = 1;
	*out = task;

	task->socket = function_3cd188(2, 2, 0);
	if (task->socket == -1)
	{
		task->set_socket_error();
		result = 0x80150007;
		goto done;
	}
	s_address address;
	address.family = 2;
	address.address = 0;
	address.port = 0xe904;
	if (bind_socket(task->socket, &address) != 0)
	{
		task->set_socket_error();
		result = 0x80150007;
		goto done;
	}
	function_3cd1b4(task->socket, 0xffff, 0x4001, this, 4);
	if (FAILED(function_3b8568(users, task->users, task->event, &task->field_b4)))
	{
		result = 0x80150008;
		goto done;
	}
	memset(kept_users, 0, sizeof(kept_users));
	for (i = 0; i < 4; i++)
	{
		if (users[i].id == task->users[i].id && !(users[i].flags & 3) && !(task->users[i].flags & 3))
			kept_users[i] = users[i];
	}
	old_users = kept_users;
	function_3a3a80(task);
	result = 0;
done:
	if (FAILED(result))
	{
		*out = 0;
		if (task != 0)
		{
			if (change == task)
			{
				change = 0;
				current = 0;
			}
			function_3c20d2(task, 0x801a);
		}
	}
	return result;
}

HRESULT c_client::function_3a596e(s_name_task *task, long, HRESULT *results)
{
	if (this == 0)
		return 0x80150005;
	if (task->state != 1)
		return 0x80150009;

	byte *data;
	dword size;
	qword start, end;
	dword status;
	HRESULT result = function_3b9d63(&task->request, &data, &size, &start, &end, &status, 0);
	if (SUCCEEDED(result))
	{
		memcpy(results, data + 2, *(word *)data * 4);
		if (result == 0x1500f0)
			result = 0;
	}
	return result;
}

void c_client::function_3a59e0(s_name_task *task)
{
	if (task->request_open)
	{
		function_3c1f83(&task->request);
		task->request_open = 0;
	}
	function_3c20d2(task, 0xa7);
}

HRESULT c_client::function_3a5a13(s_name_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case 0:
		result = function_3b065b(&task->request);
		if (result == 0)
			return 0;
		if (SUCCEEDED(result))
		{
			byte *data;
			dword size;
			qword start, end;
			dword status;
			result = function_3b9d63(&task->request, &data, &size, &start, &end, &status, 0);
			if (SUCCEEDED(result))
			{
				if (data != 0 && status == 200)
				{
					if (size < 2)
						result = 0x8015000a;
					else
					{
						word count = *(word *)data;
						if (count != task->count || size < count * sizeof(long) + 2)
							result = 0x8015000a;
						else
						{
							result = 0x1500f0;
							for (word i = 0; i < count; i++)
								if (((long *)(data + 2))[i] < 0)
								{
									result = 1;
									break;
								}
						}
					}
				}
				else
					result = 0x80150007;
			}
		}
		task->request.result = result;
		task->state = 1;
		break;
	case 1:
		result = task->request.result;
		break;
	default:
		result = 0x80004005;
		break;
	}
	return result;
}

HRESULT c_client::function_3a5aea(word count, dword request_size, dword reply_size, name_callback run, void *event, s_name_task **out, void **request, void **reply)
{
	*out = (s_name_task *)function_3c209b(request_size + reply_size + 0x168, 0xa7);
	if (*out == 0)
		return 0x8007000e;
	function_3b064a(*out);
	(*out)->run = run;
	(*out)->cleanup = &c_client::function_3a59e0;
	(*out)->event = event;
	(*out)->state = 1;
	memset(&(*out)->request, 0, sizeof(s_request));
	(*out)->request_open = 0;
	(*out)->count = count;
	*request = (*out)->data;
	*reply = (byte *)*request + request_size;
	return 0;
}

HRESULT c_client::function_3a5b82(word count, const wchar **names, word language, void *event, s_name_task **out)
{
	if (this == 0)
		return 0x80150005;

	s_name_task *task;
	s_name_request *request;
	void *reply;
	dword size = 0;
	word i;
	for (i = 0; i < count; i++)
		size += WideCharToMultiByte(0xfde9, 0, names[i], -1, 0, 0, 0, 0);
	*out = 0;
	size += count * 2 + 8;
	dword reply_size = count * 4 + 0x102;
	HRESULT result = function_3a5aea(count, size, reply_size, &c_client::function_3a5a13, event, &task, (void **)&request, &reply);
	if (SUCCEEDED(result))
	{
		request->title_id = title_id;
		request->language = language;
		request->count = count;
		byte *name = request->names;
		dword left = size - 8;
		for (i = 0; i < count; i++)
		{
			left -= 2;
			int length = WideCharToMultiByte(0xfde9, 0, names[i], -1, (char *)name + 2, left, 0, 0);
			left -= length;
			*(word *)name = (word)length;
			name += length + 2;
		}
		result = function_3ba40f(2, 0, data_465404, reply, reply_size, 0, 0, request, size, 30000, event, &task->request, 0, 0);
		if (SUCCEEDED(result))
		{
			task->request_open = 1;
			task->state = 0;
			*out = task;
			task = 0;
		}
	}
	if (task != 0)
		function_3a59e0(task);
	return result;
}

HRESULT c_client::function_3a5ce4(long type, long value)
{
	if (type == 0)
		return function_3b46fc(value);
	if (type == 1)
		return function_3b4722(value);
	return function_3ae379(value);
}

HRESULT c_client::function_3a5e69(long, long index)
{
	HRESULT result = 0;
	s_user *user = function_3a0f6c();
	if (user == 0)
		result = 0x80150002;
	else
	{
		user += index;
		if (((dword *)&user->id)[0] == 0 && ((dword *)&user->id)[1] == 0)   // tested by halves
			result = 0x80150003;
		else if (user->flags & 3)
			result = 0x80150004;
	}
	return result;
}

HRESULT c_client::function_3a5ea6(s_peer_task *task)
{
	HRESULT result = function_3c64e3(task);
	if (result != 0 && SUCCEEDED(result))
	{
		result = *(HRESULT *)(task->reply + 0x2a);
		if (result == 0)
			result = 0x1500f0;
	}
	return result;
}

void c_client::function_3a5ecd(s_peer_task *task)
{
	if (task->body != 0)
	{
		function_3c20d2(task->body, 0x8f);
		task->body = 0;
	}
}

// ---- the peer list

struct s_peer                     // 0x44 bytes
{
	qword id;
	dword field_8;
	dword flag_0 : 1;             // 0xc
	dword flag_1 : 1;
	dword flag_2 : 1;
	dword flag_3 : 1;
	dword flag_4 : 1;
	dword flag_5 : 22;
	dword flag_27 : 1;
	dword flag_28 : 4;
	byte key[8];                  // 0x10
	byte unknown_18[0x40 - 0x18];
	s_peer *next;                 // 0x40
};

struct c_peer_pool
{
	s_peer peers[1000];           // 0x0
	s_peer *free;                 // 0x109a0
	s_peer *used;                 // 0x109a4

	void function_3a5d0d(s_peer *peer);
	void function_3a5d2d(s_peer *peer);
	void function_3a5d58(s_peer *peer);
	s_peer *function_3a5d78();
};

struct s_peer_group               // 0x14 bytes: peers with the same key
{
	byte key[8];
	byte flagged;                 // 0x8
	long field_c;
	dword count;                  // 0x10
};

struct s_peer_slot { dword order; s_peer *peer; s_peer_group *group; };
struct s_peer_name { qword id; dword order; dword unknown_c; };

struct c_peer_list
{
	byte unknown_00[0x10];
	s_peer_task *task;            // 0x10
	byte unknown_14[8];
	long user;                    // 0x1c
	c_peer_pool pool;             // 0x20
	s_peer_slot slots[1000];      // 0x109c8
	dword slot_count;             // 0x138a8
	dword unknown_138ac;
	s_peer_name names[1000];      // 0x138b0
	dword name_count;             // 0x17730
	byte unknown_17734[8];
	dword state;                  // 0x1773c
	s_peer_group groups[1000];    // 0x17740
	s_peer_group no_group;        // 0x1c560
	c_client *client;             // 0x1c574

	HRESULT function_3a5ef0(long slot, long name);
	void function_3a5f7c(long slot);
	HRESULT function_3a5fa9(long slot);
	void function_3a60ea(long slot);
	void function_3a6264();
	HRESULT function_3a6281();
};

struct c_peer_names
{
	HRESULT function_3a5d94(c_peer_list *list, dword order, dword count, s_user_id *users);
	HRESULT function_3a5e3f(c_peer_list *list);
};

void c_peer_pool::function_3a5d0d(s_peer *peer)
{
	if (used == 0)
		used = peer;
	else
	{
		peer->next = used;
		used = peer;
	}
}

void c_peer_pool::function_3a5d2d(s_peer *peer)
{
	if (used == peer)
		used = used->next;
	else
	{
		s_peer *before = used;
		while (before->next != peer)
			before = before->next;
		before->next = before->next->next;
	}
}

void c_peer_pool::function_3a5d58(s_peer *peer)
{
	if (free == 0)
		free = peer;
	else
	{
		peer->next = free;
		free = peer;
	}
}

s_peer *c_peer_pool::function_3a5d78()
{
	s_peer *result = 0;
	s_peer *peer = free;
	if (peer != 0)
	{
		result = peer;
		free = peer->next;
		peer->next = 0;
	}
	return result;
}

HRESULT c_peer_names::function_3a5d94(c_peer_list *list, dword order, dword count, s_user_id *users)
{
	if (this == 0)
		return 0x80150005;
	for (dword i = 0; i < count; i++)
	{
		dword known = list->name_count;
		for (dword j = 0; j < known; j++)
			if (users[i].id == list->names[j].id && order == list->names[j].order)
				goto next;
		if (list->name_count >= 1000)
			break;
		list->names[list->name_count].id = users[i].id;
		list->names[list->name_count].order = order;
		list->name_count++;
next:	;
	}
	return 0;
}

HRESULT c_peer_names::function_3a5e3f(c_peer_list *list)
{
	if (this == 0)
		return 0x80150005;
	list->name_count = 0;
	memset(list->names, 0, sizeof(list->names));
	return 0;
}

HRESULT c_peer_list::function_3a5ef0(long slot, long name)
{
	HRESULT result = 0;
	s_peer *peer = pool.function_3a5d78();
	if (peer == 0)
		result = 0x80004005;
	else
	{
		slots[slot].order = names[name].order;
		slots[slot].peer = peer;
		slots[slot].group = &no_group;
		no_group.count++;
		slots[slot].peer->id = names[name].id;
		pool.function_3a5d0d(peer);
	}
	return result;
}

void c_peer_list::function_3a5f7c(long slot)
{
	pool.function_3a5d2d(slots[slot].peer);
	pool.function_3a5d58(slots[slot].peer);
	slots[slot].peer = 0;
}

// the named result keeps the three-way value of the byte compare
inline int compare_keys(const byte *a, const byte *b) { int order = memcmp(a, b, 8); return order; }

HRESULT c_peer_list::function_3a5fa9(long slot)
{
	s_peer *peer = slots[slot].peer;
	byte none[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	if (compare_keys(peer->key, none) == 0)
	{
		no_group.count++;
		slots[slot].group = &no_group;
	}
	else
	{
		dword unused = 1000;
		for (dword i = 0; i < 1000; i++)
		{
			if (compare_keys(peer->key, groups[i].key) == 0)
			{
				groups[i].count++;
				groups[i].field_c = peer->flag_4;
				if (peer->flag_27)
					groups[i].flagged++;
				return 0;
			}
			if (groups[i].count == 0 && unused == 1000)
				unused = i;
		}
		*(qword *)groups[unused].key = *(qword *)peer->key;
		groups[unused].count++;
		groups[unused].field_c = peer->flag_4;
		if (peer->flag_27)
			groups[unused].flagged++;
		slots[slot].group = &groups[unused];
	}
	return 0;
}

void c_peer_list::function_3a60ea(long slot)
{
	s_peer_group *group = slots[slot].group;
	s_peer *peer = slots[slot].peer;
	if (--group->count == 0)
		memset(group->key, 0, 8);
	else if (peer->flag_27)
	{
		if (group->flagged)
			group->flagged--;
	}
}

int __stdcall function_3a6122(const s_peer_group *a, const s_peer_group *b)
{
	if (a == b)
		return 0;
	if (a->flagged > b->flagged)
		return -1;
	if (a->flagged < b->flagged)
		return 1;
	if (a->field_c && !b->field_c)
		return -1;
	if (!a->field_c && b->field_c)
		return 1;
	if (a->count > b->count)
		return -1;
	if (a->count < b->count)
		return 1;
	return compare_keys(a->key, b->key);
}

struct s_peer_flags { byte unknown_00[0xc]; dword flags; };

int __stdcall function_3a6180(const s_peer_flags *a, const s_peer_flags *b)
{
	int order;
	if (a->flags != b->flags)
	{
		order = (b->flags & 0x8000000) - (a->flags & 0x8000000);
		if (order != 0)
			return order;
		order = (b->flags & 0x10000000) - (a->flags & 0x10000000);
		if (order != 0)
			return order;
		order = ((b->flags & 0x4000000) && !(b->flags & 0x20000000)) - ((a->flags & 0x4000000) && !(a->flags & 0x20000000));
		if (order != 0)
			return order;
		order = ((b->flags >> 1) & 0x40000000) - ((a->flags >> 1) & 0x40000000);
		if (order != 0)
			return order;
		order = (b->flags & 0x40000000) - (a->flags & 0x40000000);
		if (order != 0)
			return order;
	}
	int first = a->flags & 1;
	if (a->flags & 4)
		first = 0;
	int second = b->flags & 1;
	if (b->flags & 4)
		second = 0;
	return second - first;
}

int __cdecl function_3a622b(const void *left, const void *right)
{
	const s_peer_slot *a = (const s_peer_slot *)left;
	const s_peer_slot *b = (const s_peer_slot *)right;
	if (a->order > b->order)
		return -1;
	if (a->order < b->order)
		return 1;
	int order = function_3a6122(a->group, b->group);
	if (order == 0)
		order = function_3a6180((const s_peer_flags *)a->peer, (const s_peer_flags *)b->peer);
	return order;
}

void c_peer_list::function_3a6264()
{
	qsort(slots, slot_count, sizeof(s_peer_slot), function_3a622b);
}

#pragma pack(push, 1)
struct s_peer_body
{
	dword type;                   // 0x0
	dword size;                   // 0x4
	long user;                    // 0x8
	byte address[0x14];           // 0xc
	qword id;                     // 0x20
	word count;                   // 0x28
	qword ids[1];                 // 0x2a
};
#pragma pack(pop)

HRESULT c_peer_list::function_3a6281()
{
	HRESULT result = 0;
	s_user *users = client->function_3a0f6c();
	task->body_size = slot_count * 8 + 0x2a;
	s_peer_body *body = (s_peer_body *)task->body;
	body->type = 0x412;
	body->size = slot_count * 8 + 0xa;
	body->user = user;
	body->id = users[user].id;
	body->count = (word)slot_count;
	if (client->function_3cfd65(body->address, 0) != 6)
		result = 0x80004005;
	else
	{
		qword *ids = body->ids;
		for (dword i = 0; i < slot_count; i++)
			ids[i] = slots[i].peer->id;
		task->reply = task->reply_data;
		task->reply_size = 0x124;
		task->field_164 = 0;
		state = 1;
	}
	return result;
}
#pragma pack(pop)
