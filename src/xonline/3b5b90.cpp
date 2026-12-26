// Online library: the friends list, everything from the start of the service to its end. Blocking and unblocking a user, the tasks that
// keep the list of blocked users in a file, the order of the friends (comparing, sorting, moving one entry), changing single
// entries, removing, answering and inviting friends, the task that fetches the lists of all users, the news about friends, the task
// of one user, and the functions that create these tasks. The small functions at the top belong to the file before this one; the
// compiler has to see them (they keep registers, write nothing, and do not keep pointers), so the three chunks stand together here.
// @flags /O1 /Oi
#include "xl.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	unsigned int strlen(const char *);
	int __cdecl _stricmp(const char *, const char *);
}

#pragma pack(push, 4)
struct s_user_id { qword id; dword flags; };
struct s_16 { dword words[4]; };

struct s_user                     // 0x70 bytes, four per console
{
	qword id;
	dword flags;                  // low two bits: guest number
	char name[0x60];              // 0xc
	HRESULT result;               // 0x6c
};

struct s_friend                   // 0x74 bytes; the game reads the first 0x56
{
	qword id;
	dword field_8;
	char name[0x10];              // 0xc
	dword flags;                  // 0x1c
	qword field_20;
	qword session;                // 0x28
	dword title_id;               // 0x30
	byte data_size;               // 0x34
	byte data[0x20];              // 0x35
	byte unknown_55[0x68 - 0x55];
	qword invited_session;        // 0x68
	dword version;                // 0x70: -1 being removed, -2 new
};

struct s_friend_list
{
	qword user;
	dword version;                // 0x8
	word count;                   // 0xc
	byte unknown_0e[0x30 - 0xe];
	s_friend friends[100];        // 0x30
};

struct s_blocked { qword id; dword flags; dword unknown_0c; };

struct s_blocked_list
{
	qword user;
	dword version;                // 0x8
	word count;                   // 0xc
	byte unknown_0e[0x30 - 0xe];
	s_blocked blocked[250];       // 0x30
};

#pragma pack(push, 1)
struct s_friend_entry             // one friend in the reply of the server
{
	qword id;
	word name_size;               // 0x8
	byte kind;                    // 0xa
};

struct s_game_friend { qword id; byte unknown_08[0x56 - 8]; };
#pragma pack(pop)

struct s_change                   // 0x18 bytes: a user to block or to unblock
{
	long block;
	dword unknown_04;
	qword id;                     // 0x8
	s_change *next;               // 0x10
	dword unknown_14;
};

struct s_transfer                 // 0x14 bytes
{
	dword size;
	dword field_4;
	void *buffer;                 // 0x8
	dword capacity;               // 0xc
	void *current;                // 0x10
};

struct __single_inheritance c_client;
struct s_task;
typedef HRESULT (c_client::*task_callback)(s_task *);
typedef void (c_client::*task_release)(s_task *);

struct s_lists_body;
struct s_body;

struct s_request                  // 0x10 bytes: a message under way
{
	void *task;
	s_request *next;              // 0x4
	s_body *body;                 // 0x8
	dword on_heap;                // 0xc
};

struct s_task                     // 0x64 bytes
{
	task_callback run;
	task_release cleanup;
	void *event;                  // 0x8
	dword kind;                   // 0xc
	dword state;                  // 0x10
	long user;                    // 0x14
	s_request *requests;          // 0x18
	s_transfer transfer;          // 0x1c
	s_blocked_list *list;         // 0x30
	dword failed_at;              // 0x34: time of the last failure
	dword field_38;
	s_user *users;                // 0x3c
	s_lists_body *body;           // 0x40
	dword body_size;              // 0x44
	void *reply;                  // 0x48
	dword reply_size;             // 0x4c
	void *out;                    // 0x50
	union
	{
		dword *out_count;         // 0x54
		long handle;
	};
	dword friends_open;           // 0x58
	dword blocked_open;           // 0x5c
	void *lookup;                 // 0x60
};

struct s_leave_body               // 0x28 bytes: tells the server that a user is gone
{
	dword message;
	dword size;                   // 0x4
	dword sequence;               // 0x8
	byte address[0x14];           // 0xc
	qword user;                   // 0x20
};

struct s_leave_task;
struct s_leave_task               // 0x1c bytes
{
	HRESULT (c_client::*run)(s_leave_task *);
	void (c_client::*cleanup)(s_leave_task *);
	void *event;                  // 0x8
	s_task *friends;              // 0xc
	void *request;                // 0x10
	s_leave_body *body;           // 0x14
	dword count;                  // 0x18
};

struct s_peers                    // 0x1988 bytes
{
	void *first;
	void *unknown_04;
	long handle;                  // 0x8
	byte unknown_0c[0x1988 - 0xc];
};

struct s_message { qword id; byte unknown_08[0x24 - 8]; byte type; };

struct s_user_state               // 0x48 bytes
{
	qword id;
	dword sequence;               // 0x8
	union
	{
		dword flags;              // 0xc
		struct { dword flag_0 : 4; dword busy : 1; };
	};
	dword unknown_10;
	qword session;                // 0x14
	qword last_session;           // 0x1c
	dword unknown_24;
	s_change *changes;            // 0x28
	s_friend_list *friends;       // 0x2c
	s_blocked_list *blocked;      // 0x30
	s_task *task;                 // 0x34
	s_peers *peers;               // 0x38
	void *info;                   // 0x3c
	void *pending;                // 0x40
	dword unknown_44;
};

#pragma pack(push, 2)
struct s_body                     // a request
{
	dword message;
	dword size;                   // 0x4: of the part behind the address
	dword sequence;               // 0x8
	byte address[0x14];           // 0xc
	qword user;                   // 0x20
	union
	{
		struct
		{
			qword target;         // 0x28
			union
			{
				dword block;      // 0x30
				struct { qword target_session; word accepted; };
			};
		};
		struct { qword session; word count; qword targets[1]; };
	};
};
#pragma pack(pop)

#pragma pack(push, 1)
struct s_lists_body               // asks for the lists of a user; the name follows
{
	dword message;
	dword size;                   // 0x4
	dword sequence;               // 0x8
	byte address[0x14];           // 0xc
	qword user;                   // 0x20
	word name_size;               // 0x28
	byte own_address[0x24];       // 0x2a
	dword field_4e;
	dword field_52;
	s_16 field_56;
	dword friends_version;        // 0x66
	dword blocked_version;        // 0x6a
	byte unknown_6e[8];
	dword title_id;               // 0x76
	byte unknown_7a[0x98 - 0x7a];
};

struct s_lists_reply              // the lists of one user
{
	dword message;
	dword size;                   // 0x4: of the part behind the address
	dword sequence;               // 0x8
	byte address[0x14];           // 0xc
	HRESULT result;               // 0x20
	dword friends_version;        // 0x24
	word friend_count;            // 0x28
	dword blocked_version;        // 0x2a
	word blocked_count;           // 0x2e
	byte data[1];                 // 0x30
};

struct s_notice                   // 0x3e bytes: news about the friends of a user
{
	dword message;
	dword size;                   // 0x4
	dword sequence;               // 0x8
	byte address[0x14];           // 0xc
	qword user;                   // 0x20
	word kind;                    // 0x28
	HRESULT result;               // 0x2a
	byte unknown_2e[6];
	word entry_count;             // 0x34
	dword unknown_36;
	dword id_count;               // 0x3a
};                                // the ids follow

struct s_entry_header { dword unknown_00; word size; };
struct s_change_entry             
{
	dword version;
	qword id;                     // 0x4
	word kind;                    // 0xc
	HRESULT result;               // 0xe
	word name_size;               // 0x12
	char name[1];                 // 0x14
};
struct s_state_entry              // two blobs at the end
{
	qword id;
	dword title_id;               // 0x8
	dword flags;                  // 0xc
	qword session;                // 0x10
	word first_size;              // 0x18
	word second_size;             // 0x1a
	byte data[1];                 // 0x1c
};
struct s_invite_entry             // 0x1c bytes
{
	qword id;
	qword session;                // 0x8
	dword title_id;               // 0x10
	qword field_14;
};
struct s_answer_entry { qword id; byte unknown_08[0x10]; word accepted; };   // 0x1a bytes
#pragma pack(pop)

typedef HRESULT (c_client::*add_callback)(void *, long user, long valid, s_message *message);

struct s_info { dword changed; byte unknown_04[0xb0 - 4]; };

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_08[0xd0 - 8];
	s_user *users;                // 0xd0
	byte unknown_d4[0x6b8 - 0xd4];
	byte user_marks[4];           // 0x6b8
	byte unknown_6bc[0x13a8 - 0x6bc];
	s_user_state states[4];       // 0x13a8
	dword sequence;               // 0x14c8
	s_task *blocked_task;         // 0x14cc
	s_task *friends_task;         // 0x14d0
	void *friends_file;           // 0x14d4
	void *friends_file_task;      // 0x14d8
	void *blocked_file;           // 0x14dc
	void *blocked_file_task;      // 0x14e0
	dword field_14e4;
	dword field_14e8;
	s_16 field_14ec;
	byte unknown_14fc[0x1584 - 0x14fc];
	s_info infos[4];              // 0x1584

	HRESULT function_3b5b90(long user, s_friend *who);
	HRESULT function_3b5bd8(long user, s_user_id who);
	HRESULT function_3b5cf4(long user, s_user_id who);
	HRESULT function_3b5e0c(s_task *task);
	HRESULT function_3b5e30(s_task *task);
	HRESULT function_3b5fd4(s_task *task);
	long function_3b6262(const s_friend *a, const s_friend *b);
	HRESULT function_3b6362(s_friend_list *list);
	HRESULT function_3b647e(s_friend_list *list, dword index);
	HRESULT function_3b6554(void *, long user, long valid, s_message *message);
	dword function_3b65f8(long user, dword count, s_game_friend *friends);
	void function_3b661a(s_task *task);
	HRESULT function_3b66b5(s_friend_list *list, word count, dword version, byte **data, byte *end);
	HRESULT function_3b67c2(s_friend_list *list, qword id, dword title, dword flags, qword session, word size, const byte *data, word more_size, const byte *more);
	HRESULT function_3b699d(s_friend_list *list, qword id, const char *name, dword name_size, dword flags, dword version);
	HRESULT function_3b6ad2(s_friend_list *list, qword id, dword version);
	void function_3b6ba0(s_friend_list *list, qword id, dword clear, dword set);
	void function_3b6bf2(s_friend_list *list, qword id, dword title, qword session, qword field_20);
	void function_3b6c6b(s_friend_list *list, qword id, qword session);
	void function_3b6ce2(s_friend_list *list);
	HRESULT function_3b6d0e(long user, const s_user_id *who);
	HRESULT function_3b6e23(long user, qword session, dword count, const s_game_friend *friends);

	HRESULT function_3b7003(long user, const s_user_id *who, long answer);
	HRESULT function_3b71e4(long user, s_friend *who, long answer);
	HRESULT function_3b7462(s_task *task);
	HRESULT function_3b7b95(s_notice *notice, qword size);
	HRESULT function_3b7e92(s_task *task);
	HRESULT function_3b82cc(s_task **out, void *event, dword kind, long user);

	HRESULT function_3b839a(s_user *users, void *event, s_task **out);
	HRESULT function_3b8568(long, s_user *users, void *event, s_leave_task **out);
	HRESULT function_3b87be(void *event, s_task **out);
	HRESULT function_3b87f3(long user, void *event, s_task **out);
	HRESULT function_3b8b4f(long user, long, void *event, s_task **out, void *blocked, dword *count);
	HRESULT function_3b8c0b(void *event, s_task **out);

	void function_3a67ab(void *pending, HRESULT result);
	void function_3a8ec9(add_callback, void *, long user, void *object);
	void function_3a8fac(add_callback, void *, long user, void *object);
	void function_3a9d57(void *peer, long from, long to);
	void function_3a9dd2(long user, s_peers *peers);
	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	void function_3b0670(void *task);
	HRESULT function_3b463b(void *event, void **lookup);
	HRESULT function_3b4896(s_task *task);
	HRESULT function_3b4bc3(dword message, dword size, s_body **out);
	HRESULT function_3b4c15(s_body *body, dword size, dword, s_task *task, long, long);
	HRESULT function_3b4cf9(long user, s_friend *who);
	HRESULT function_3b4e51(s_leave_task *task);
	void function_3b4f6f(s_leave_task *task);
	HRESULT function_3b4fbf(s_task *task);
	HRESULT function_3b5001(s_task *task);
	void function_3b5027(s_task *task);
	HRESULT function_3b50bb(s_task *task);
	HRESULT function_3b50fd(s_task *task);
	void function_3b5123(s_task *task);
	HRESULT function_3b51b7(s_task *task);
	void function_3b529e(s_task *task);
	void function_3b5395(s_task *task);
	long function_3b53cb(long user);
	s_user_state *function_3b53e3(qword id);
	long function_3b5414(qword id);
	s_user_state *function_3b5439(dword sequence);
	s_friend *function_3b5465(s_friend_list *list, qword id);
	HRESULT function_3b54e0(s_task *task);
	HRESULT function_3b552e(s_blocked_list *list, word count, dword version, byte **data, byte *end);
	HRESULT function_3b55b7(s_blocked_list *list, qword id);
	HRESULT function_3b5641(s_blocked_list *list, qword id);
	long function_3b56b7(s_friend_list *list, long);
	long function_3b572c(s_blocked_list *list);
	HRESULT function_3b5a06(long user, dword first, dword *count, s_game_friend *friends, dword *, dword *);
	HRESULT function_3b9d63(void *task, void **data, dword *, qword *size, qword *total, dword *status, long);
	HRESULT function_3ba54a(long, long, const void *, void *reply, dword *reply_size, long, long, s_lists_body *body, dword size, dword timeout, void *event, long, s_request *);
	HRESULT function_3c048b(void *file, s_transfer *transfer);
	HRESULT function_3c0936(void *file, void *task, s_transfer *transfer);
	HRESULT function_3c10f5(void *file, void *task, const void *key, const void *data, long);
	void *function_3c209b(dword size, dword tag);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
	void function_3c20d7(void *);
	void *function_3c20e5(dword size, dword tag);
	void function_3c210d(void *);
	dword function_3cf929(long user);
	long function_3cf94a(long user, void *event);
	void function_3cf955(long user, long handle);
	void function_3cf93f(long user, dword *ids, dword count);
	long function_3cfd65(void *address, long);
};
#pragma pack(pop)

void __stdcall function_2d61cb(void *event);
dword __stdcall function_3314b0();
long __stdcall function_3b46fc(dword message);
dword __stdcall function_3cd17d(void *);
extern const byte data_48482c[8];
extern void *data_46550c;

HRESULT c_client::function_3b4bc3(dword message, dword size, s_body **out)
{
	s_body *body = (s_body *)function_3c209b(size, 0x20);
	if (body == 0)
		return 0x8007000e;
	body->message = message;
	body->size = size - 0x20;
	body->sequence = sequence++;
	function_3cfd65(body->address, 0);
	*out = body;
	return 0;
}

long c_client::function_3b53cb(long user)
{
	return states[user].task != 0;
}

s_friend *c_client::function_3b5465(s_friend_list *list, qword id)
{
	for (dword i = 0; i < list->count; i++)
		if (list->friends[i].id == id)
			return &list->friends[i];
	return 0;
}

long __stdcall function_3b46fc(dword message)
{
	switch (message)
	{
	case 0x407:
		return 0;
	case 0x412:
		return 3;
	case 0x413:
		return 4;
	}
	return 1;
}

s_user_state *c_client::function_3b53e3(qword id)
{
	dword i;
	for (i = 0; i < 4; i++)
		if (states[i].id == id)
			break;
	return &states[i];
}

s_user_state *c_client::function_3b5439(dword sequence)
{
	for (dword i = 0; i < 4; i++)
		if (states[i].sequence == sequence)
			return &states[i];
	return 0;
}

long c_client::function_3b5414(qword id)
{
	dword i;
	for (i = 0; i < 4; i++)
		if (states[i].id == id)
			break;
	return i;
}

HRESULT c_client::function_3b552e(s_blocked_list *list, word count, dword version, byte **data, byte *end)
{
	dword i;
	if (count > 250)
		return 0x80150001;
	list->count = count;
	list->version = version;
	for (i = 0; i < count; i++)
	{
		qword *id = (qword *)*data;
		*data += sizeof(qword);
		if (*data > end)
			return 0x80150001;
		list->blocked[i].id = *id;
	}
	for (; i < 250; i++)
		list->blocked[i].id = 0;
	return 0;
}

HRESULT c_client::function_3b5b90(long user, s_friend *who)
{
	if (this == 0)
		return 0x80150005;
	if (friends_task != 0 && function_3b53cb(user))
	{
		if (who->title_id != title_id)
			return function_3b4cf9(user, who);
		return 0x8015200b;
	}
	return 0x8015200c;
}

HRESULT c_client::function_3b5bd8(long user, s_user_id who)
{
	if (this == 0)
		return 0x80150005;
	s_body *body = 0;
	if (blocked_task == 0)
		return 0x8015200c;
	if (who.id == users[user].id)
		return 0x8015200a;
	HRESULT result = function_3b4bc3(0x3f0, 0x30, &body);
	if (FAILED(result))
		return result;
	body->user = states[user].id;
	body->target = who.id;
	s_change *change;
	if (states[user].changes == 0)
	{
		change = states[user].changes = (s_change *)function_3c20a0(sizeof(s_change), 0x8035);
		if (change == 0)
			return 0x8007000e;
	}
	else
	{
		s_change *last = states[user].changes;
		while (last->next != 0)
			last = last->next;
		change = last->next = (s_change *)function_3c20a0(sizeof(s_change), 0x8035);
		if (change == 0)
			return 0x8007000e;
	}
	change->block = 1;
	change->id = who.id;
	function_2d61cb(blocked_task->event);
	return function_3b4c15(body, 0x30, 0x100, blocked_task, 0, 0);
}

HRESULT c_client::function_3b5cf4(long user, s_user_id who)
{
	if (this == 0)
		return 0x80150005;
	s_body *body = 0;
	if (blocked_task == 0)
		return 0x8015200c;
	if (who.id == users[user].id)
		return 0x8015200a;
	HRESULT result = function_3b4bc3(0x3f1, 0x30, &body);
	if (FAILED(result))
		return result;
	body->user = states[user].id;
	body->target = who.id;
	s_change *change;
	if (states[user].changes == 0)
	{
		change = states[user].changes = (s_change *)function_3c20a0(sizeof(s_change), 0x8035);
		if (change == 0)
			return 0x8007000e;
	}
	else
	{
		s_change *last = states[user].changes;
		while (last->next != 0)
			last = last->next;
		change = last->next = (s_change *)function_3c20a0(sizeof(s_change), 0x8035);
		if (change == 0)
			return 0x8007000e;
	}
	change->block = 0;
	change->id = who.id;
	function_2d61cb(blocked_task->event);
	return function_3b4c15(body, 0x30, 0x100, blocked_task, 0, 0);
}

HRESULT c_client::function_3b5e0c(s_task *task)
{
	HRESULT result = function_3b51b7(task);
	if (FAILED(result))
		return result;
	return task->requests != 0 ? 0 : 0x1500f2;
}

HRESULT c_client::function_3b5e30(s_task *task)
{
	HRESULT result = 0;
	long done = 0;
	switch (task->state)
	{
	case 0:
		if (blocked_task != 0 && states[0].changes != 0)
		{
			result = function_3b065b(blocked_task);
			function_2d61cb(task->event);
			break;
		}
		else
		{
			result = function_3b50bb(task);
			if (result != 0)
			{
				if (result == 1 && blocked_task != 0)
					result = function_3b065b(blocked_task);
				function_2d61cb(task->event);
				goto finish;
			}
			else
				task->state = 1;
		}
	case 1:
		result = function_3b065b(blocked_file_task);
		if (result != 0x1500f0)
			break;
		memset(&task->transfer, 0, sizeof(task->transfer));
		task->transfer.buffer = task->list;
		task->transfer.current = task->list;
		task->transfer.capacity = sizeof(s_blocked_list);
		result = function_3c048b(blocked_file, &task->transfer);
		if (FAILED(result))
			goto failed;
		if (task->transfer.size != 0 && task->transfer.field_4 != 0)
		{
			result = function_3c0936(blocked_file, blocked_file_task, &task->transfer);
			if (FAILED(result))
				goto failed;
		}
		task->state = 2;
	case 2:
		result = function_3b065b(blocked_file_task);
		if (result != 0x1500f0)
			break;
		if (task->transfer.size != 0)
		{
			s_blocked_list *list = task->list;
			memcpy(task->out, list->blocked, sizeof(list->blocked));
			*task->out_count = list->count;
		}
		result = function_3b50fd(task);
		if (FAILED(result))
			goto failed;
		task->state = 3;
	case 3:
		result = function_3b065b(blocked_file_task);
		if (result != 0x1500f0)
			break;
		function_3b5123(task);
		task->state = 12;
	case 12:
		result = 0x1500f0;
		done = 1;
		break;
	}
finish:
	if (SUCCEEDED(result) && !done)
		result = 0;
	else
failed:
		function_3b529e(task);
	return result;
}

HRESULT c_client::function_3b5fd4(s_task *task)
{
	HRESULT result = 0;
	dword i;
	function_3b51b7(task);
	switch (task->state)
	{
	case 10:
		result = function_3b065b(blocked_file_task);
		if (result != 0x1500f0)
			goto finish;
		for (i = 0; i < 4; i++)
			if (states[i].changes != 0)
			{
				task->user = i;
				task->state = 1;
				function_2d61cb(task->event);
				goto done;
			}
		result = function_3b50fd(task);
		if (FAILED(result))
			goto failed;
		task->state = 3;
	case 3:
		result = function_3b065b(blocked_file_task);
		if (result != 0x1500f0)
			goto finish;
		function_3b5123(task);
		task->state = 7;
		break;
	case 7:
		for (i = 0; i < 4; i++)
			if (states[i].changes != 0)
			{
				task->state = 0;
				task->user = i;
				break;
			}
		if (i >= 4)
			break;
	case 0:
		result = function_3b50bb(task);
		if (result != 0)
		{
			function_2d61cb(task->event);
			goto finish;
		}
		task->state = 1;
	case 1:
		result = function_3b065b(blocked_file_task);
		if (result != 0x1500f0)
			goto finish;
		memset(&task->transfer, 0, sizeof(task->transfer));
		task->transfer.buffer = task->list;
		task->transfer.current = task->list;
		task->transfer.capacity = sizeof(s_blocked_list);
		task->list->user = states[task->user].id;
		result = function_3c048b(blocked_file, &task->transfer);
		if (FAILED(result))
			goto failed;
		if (task->transfer.size != 0 && task->transfer.field_4 != 0)
		{
			result = function_3c0936(blocked_file, blocked_file_task, &task->transfer);
			if (FAILED(result))
				goto failed;
		}
		else
			function_2d61cb(task->event);
		task->state = 2;
		break;
	case 2:
		result = function_3b065b(blocked_file_task);
		if (result != 0x1500f0)
			goto finish;
		{
			s_blocked_list *list = task->list;
			while (states[task->user].changes != 0)
			{
				s_change *change = states[task->user].changes;
				states[task->user].changes = change->next;
				if (change->block)
					function_3b55b7(list, change->id);
				else
					function_3b5641(list, change->id);
				function_3c20d2(change, 0x8035);
			}
			if (!function_3b572c(list))
				list->version = 0;
		}
		result = function_3c10f5(blocked_file, blocked_file_task, task->list, task->list, 1);
		if (FAILED(result))
			goto failed;
		task->state = 10;
		break;
	}
	result = 0;
finish:
	if (SUCCEEDED(result))
	{
done:
		result = 0;
		if ((task->requests == 0 && task->state == 7) || task->state == 12)
			result = 0x1500f2;
	}
	else
failed:
		function_3b529e(task);
	return result;
}

long c_client::function_3b6262(const s_friend *a, const s_friend *b)
{
	long difference = (a->version == -1) - (b->version == -1);
	if (difference != 0)
		return difference;
	if (a->flags != b->flags)
	{
		difference = (b->flags & 0x8000000) - (a->flags & 0x8000000);
		if (difference != 0)
			return difference;
		difference = (b->flags & 0x10000000) - (a->flags & 0x10000000);
		if (difference != 0)
			return difference;
		difference = ((b->flags & 0x4000000) && !(b->flags & 0x20000000)) - ((a->flags & 0x4000000) && !(a->flags & 0x20000000));
		if (difference != 0)
			return difference;
		difference = ((b->flags >> 1) & 0x40000000) - ((a->flags >> 1) & 0x40000000);
		if (difference != 0)
			return difference;
		difference = (b->flags & 0x40000000) - (a->flags & 0x40000000);
		if (difference != 0)
			return difference;
	}
	long first = a->flags & 1;
	if (a->flags & 4)
		first = 0;
	long second = b->flags & 1;
	if (b->flags & 4)
		second = 0;
	difference = second - first;
	if (difference != 0)
		return difference;
	if (a->title_id != title_id)
		first = 0;
	if (b->title_id != title_id)
		second = 0;
	difference = second - first;
	if (difference != 0)
		return difference;
	return _stricmp(a->name, b->name);
}

HRESULT c_client::function_3b6362(s_friend_list *list)
{
	if (list != 0)
	{
		s_friend *friends = list->friends;
		if (friends != 0 && list->count > 0 && list->count <= 100)
		{
			dword count = list->count;
			s_friend moved;
			dword i;
			for (i = count - 1; i > 0; i--)
				if (function_3b6262(&friends[i - 1], &friends[i]) > 0)
				{
					moved = friends[i - 1];
					friends[i - 1] = friends[i];
					friends[i] = moved;
				}
			for (i = 2; i < count; i++)
			{
				dword at = i;
				moved = friends[i];
				while (function_3b6262(&moved, &friends[at - 1]) < 0)
				{
					friends[at] = friends[at - 1];
					at--;
				}
				friends[at] = moved;
			}
		}
	}
	return 0;
}

HRESULT c_client::function_3b647e(s_friend_list *list, dword index)
{
	if (list != 0)
	{
		s_friend *friends = list->friends;
		if (friends != 0)
		{
			dword count = list->count;
			if (count > index)
			{
				s_friend moved = friends[index];
				dword at = index;
				while (at > 0 && function_3b6262(&moved, &friends[at - 1]) < 0)
				{
					friends[at] = friends[at - 1];
					at--;
				}
				while (at < count - 1 && function_3b6262(&moved, &friends[at + 1]) > 0)
				{
					friends[at] = friends[at + 1];
					at++;
				}
				friends[at] = moved;
			}
		}
	}
	return 0;
}

HRESULT c_client::function_3b6554(void *, long user, long valid, s_message *message)
{
	if (valid && message->type == 3)
	{
		s_friend_list *list = states[user].friends;
		if (list != 0)
		{
			for (word i = 0; i < list->count; i++)
				if (list->friends[i].id == message->id)
				{
					if (list->friends[i].flags & 0x8000000)
					{
						list->friends[i].flags &= ~0x8000000;
						function_3b6362(list);
						states[user].flags |= 8;
						function_2d61cb(states[user].task->event);
					}
					break;
				}
		}
	}
	return 0;
}

dword c_client::function_3b65f8(long user, dword count, s_game_friend *friends)
{
	if (this == 0)
		return 0;
	function_3b5a06(user, 0, &count, friends, 0, 0);
	return count;
}

void c_client::function_3b661a(s_task *task)
{
	if (task->state != 12)
	{
		if (task->state == 5 || task->state == 6)
			task->state = 8;
		while (function_3b065b(task) == 0)
			;
	}
	function_3a8fac(&c_client::function_3b6554, 0, task->user, task);
	function_3b529e(task);
	states[task->user].flags &= ~0x10;
	if (states[task->user].friends != 0)
	{
		function_3c20d7(states[task->user].friends);
		states[task->user].friends = 0;
	}
	states[task->user].task = 0;
	function_3c20d2(task, 0x1f);
}

HRESULT c_client::function_3b66b5(s_friend_list *list, word count, dword version, byte **data, byte *end)
{
	if (count > 100)
		return 0x80150001;
	list->version = version;
	list->count = count;
	memset(list->friends, 0, sizeof(list->friends));
	for (dword i = 0; i < count; i++)
	{
		s_friend_entry *entry = (s_friend_entry *)*data;
		*data += sizeof(s_friend_entry);
		if (*data > end)
			return 0x80150001;
		list->friends[i].id = entry->id;
		if (entry->kind == 0)
			list->friends[i].flags = 0;
		else if (entry->kind == 1)
			list->friends[i].flags = 0x40000000;
		else if (entry->kind == 2)
			list->friends[i].flags = 0x80000000;
		else
			return 0x80150007;
		if (entry->name_size > 0x10 || *data + entry->name_size > end)
			return 0x80150001;
		memcpy(list->friends[i].name, *data, entry->name_size);
		*data += entry->name_size;
		list->friends[i].version = version;
	}
	if (!function_3b56b7(list, 0))
		return 0x80150007;
	function_3b6362(list);
	return 0;
}

HRESULT c_client::function_3b67c2(s_friend_list *list, qword id, dword title, dword flags, qword session, word size, const byte *data, word more_size, const byte *more)
{
	if (id == 0)
		return 0x80070057;
	dword i;
	for (i = 0; i < list->count; i++)
		if (list->friends[i].id == id)
			break;
	if (i == list->count)
	{
		if (list->count == 100)
		{
			i--;
			if (list->friends[i].version == -1)
				memset(&list->friends[i], 0, sizeof(s_friend));
			else
				return 0x80004005;
		}
		else
			list->count++;
		list->friends[i].version = -1;
	}
	list->friends[i].id = id;
	list->friends[i].flags = (list->friends[i].flags & 0xfc000000) | flags;
	list->friends[i].session = session;
	list->friends[i].title_id = title;
	list->friends[i].data_size = (byte)size + (byte)more_size;
	if (memcmp(&list->friends[i].session, &list->friends[i].invited_session, 8) != 0)
		list->friends[i].flags &= ~0x8000000;
	else if (memcmp(&list->friends[i].session, data_48482c, 8) != 0)
		list->friends[i].flags |= 0x8000000;
	if (memcmp(&list->friends[i].session, data_48482c, 8) != 0)
	{
		long user = function_3b5414(list->user);
		if (memcmp(&list->friends[i].session, &states[user].session, 8) == 0)
			list->friends[i].flags &= ~0x3c000000;
	}
	if (size > 0 && data != 0)
		memcpy(list->friends[i].data, data, size);
	if (more_size > 0 && more != 0)
		memcpy(list->friends[i].data + size, more, more_size);
	memset(list->friends[i].data + size + more_size, 0, 0x20 - more_size - size);
	function_3b647e(list, i);
	return 0;
}

HRESULT c_client::function_3b699d(s_friend_list *list, qword id, const char *name, dword name_size, dword flags, dword version)
{
	if (id == 0 || name_size > 0x10 || name_size == 0)
		return 0x80070057;
	dword i;
	for (i = 0; i < list->count; i++)
		if (list->friends[i].id == id)
			break;
	if (i == list->count)
	{
		if (list->count == 100)
		{
			i--;
			if (list->friends[i].version == -1)
				memset(&list->friends[i], 0, sizeof(s_friend));
			else
				return 0x80004005;
		}
		else
			list->count++;
	}
	if (version >= list->friends[i].version || list->friends[i].version == -1 || list->friends[i].version == -2)
	{
		list->friends[i].id = id;
		list->friends[i].flags = (list->friends[i].flags & 0x3fffffff) | flags;
		list->friends[i].version = version;
		if (name_size > 0 && name != 0)
		{
			memcpy(list->friends[i].name, name, name_size);
			if (name_size < 0x10)
				list->friends[i].name[name_size] = 0;
			else
				list->friends[i].name[0xf] = 0;
		}
		if (version != -1 && version != -2)
			list->version++;
		function_3b647e(list, i);
	}
	return 0;
}

HRESULT c_client::function_3b6ad2(s_friend_list *list, qword id, dword version)
{
	for (dword i = 0; i < list->count; i++)
		if (list->friends[i].id == id)
		{
			if (version != -1 && version != -2)
			{
				if (version >= list->friends[i].version || list->friends[i].version == -1 || list->friends[i].version == -2)
				{
					for (i++; i < list->count; i++)
						list->friends[i - 1] = list->friends[i];
					list->count--;
					list->version++;
					memset(&list->friends[list->count], 0, sizeof(s_friend));
				}
			}
			else
			{
				list->friends[i].flags &= ~0x3c000000;
				list->friends[i].version = version;
				memset(&list->friends[i].invited_session, 0, 8);
				function_3b647e(list, i);
			}
			break;
		}
	return 0;
}

void c_client::function_3b6ba0(s_friend_list *list, qword id, dword clear, dword set)
{
	dword count = list->count;
	for (dword i = 0; i < count; i++)
		if (list->friends[i].id == id)
		{
			list->friends[i].flags = (list->friends[i].flags & ~clear) | set;
			function_3b647e(list, i);
			break;
		}
}

void c_client::function_3b6bf2(s_friend_list *list, qword id, dword title, qword session, qword field_20)
{
	for (dword i = 0; i < list->count; i++)
		if (list->friends[i].id == id)
		{
			list->friends[i].session = session;
			list->friends[i].field_20 = field_20;
			list->friends[i].title_id = title;
			list->friends[i].invited_session = session;
			list->friends[i].flags |= 0x8000000;
			function_3b647e(list, i);
			break;
		}
}

void c_client::function_3b6c6b(s_friend_list *list, qword id, qword session)
{
	for (dword i = 0; i < list->count; i++)
		if (list->friends[i].id == id)
		{
			if (memcmp(&session, &list->friends[i].session, 8) == 0)
			{
				list->friends[i].flags &= ~0x8000000;
				memset(&list->friends[i].field_20, 0, 8);
				memset(&list->friends[i].invited_session, 0, 8);
				function_3b647e(list, i);
			}
			break;
		}
}

void c_client::function_3b6ce2(s_friend_list *list)
{
	for (dword i = 0; i < list->count; i++)
		list->friends[i].flags &= ~0x34000000;
	function_3b6362(list);
}

HRESULT c_client::function_3b6d0e(long user, const s_user_id *who)
{
	HRESULT result;
	if (this == 0)
		return 0x80150005;
	s_body *body = 0;
	if (friends_task == 0)
	{
		result = 0x8015200c;
		goto done;
	}
	if (function_3b53cb(user) && function_3b5465(states[user].friends, who->id) == 0)
	{
		result = 1;
		goto done;
	}
	result = function_3b4bc3(0x3ed, 0x30, &body);
	if (FAILED(result))
		goto done;
	body->user = states[user].id;
	body->target = who->id;
	result = function_3b4c15(body, 0x30, 0x100, friends_task, 0, 0);
	if (FAILED(result))
		goto done;
	if (function_3b53cb(user))
	{
		function_3b6ad2(states[user].friends, who->id, -1);
		function_3b6362(states[user].friends);
		states[user].flags |= 8;
		function_2d61cb(states[user].task->event);
	}
done:
	return result;
}

HRESULT c_client::function_3b6e23(long user, qword session, dword count, const s_game_friend *friends)
{
	HRESULT result;
	dword i;
	if (this == 0)
		return 0x80150005;
	s_body *body = 0;
	if (friends_task != 0 && (count == 0 || function_3b53cb(user)))
	{
		if (memcmp(&states[user].session, &session, 8) != 0 || memcmp(&session, data_48482c, 8) == 0)
		{
			result = 0;
			goto done;
		}
		if (count != 0)
		{
			for (i = 0; i < count; i++)
			{
				s_friend *found = function_3b5465(states[user].friends, friends[i].id);
				if (found != 0 && (found->flags & 0x4000000))
					break;
			}
			if (i == count)
			{
				result = 0;
				goto done;
			}
		}
		else
		{
			s_friend_list *list = states[user].friends;
			if (list != 0)
			{
				for (i = 0; i < list->count; i++)
					if (list->friends[i].flags & 0x4000000)
						break;
				if (i == list->count)
				{
					result = 0;
					goto done;
				}
			}
		}
		result = function_3b4bc3(0x3f3, count * 8 + 0x32, &body);
		if (FAILED(result))
			goto done;
			body->user = states[user].id;
		body->session = session;
		body->count = (word)count;
		{
			qword *targets = body->targets;
			for (i = 0; i < count; i++)
				targets[i] = friends[i].id;
		}
		result = function_3b4c15(body, count * 8 + 0x32, 0x100, friends_task, 0, 0);
		if (FAILED(result))
			goto done;
		if (function_3b53cb(user))
		{
			if (count > 0)
			{
				for (i = 0; i < count; i++)
					function_3b6ba0(states[user].friends, friends[i].id, 0x34000000, 0);
			}
			else
				function_3b6ce2(states[user].friends);
			states[user].flags |= 8;
			function_2d61cb(states[user].task->event);
		}
		else
			states[user].flags |= 4;
	}
	else
		result = 0x8015200c;
done:
	return result;
}

HRESULT c_client::function_3b7003(long user, const s_user_id *who, long answer)
{
	HRESULT result;
	if (this == 0)
		return 0x80150005;
	s_body *body = 0;
	dword size = 0;
	if (friends_task == 0)
	{
		result = 0x8015200c;
		goto done;
	}
	if (function_3b53cb(user))
	{
		s_friend *found = function_3b5465(states[user].friends, who->id);
		if (found == 0)
		{
			result = 0x80152008;
			goto done;
		}
		if (found->flags & 0x40000000)
		{
			result = 0x80152004;
			goto done;
		}
		if (!(found->flags & 0x80000000))
		{
			result = 1;
			goto done;
		}
	}
	switch (answer)
	{
	case 0:
	case 2:
		size = 0x34;
		result = function_3b4bc3(0x3ef, size, &body);
		if (FAILED(result))
			goto done;
		body->user = states[user].id;
		body->target = who->id;
		body->block = answer == 2;
		break;
	case 1:
		size = 0x30;
		result = function_3b4bc3(0x3ee, size, &body);
		if (FAILED(result))
			goto done;
		body->user = states[user].id;
		body->target = who->id;
		break;
	}
	result = function_3b4c15(body, size, 0x100, friends_task, 0, 0);
	if (FAILED(result))
		goto done;
	if (function_3b53cb(user))
	{
		if (answer == 1)
			function_3b6362(states[user].friends);
		else if (answer == 0 || answer == 2)
		{
			function_3b6ad2(states[user].friends, who->id, -1);
			function_3b6362(states[user].friends);
		}
		states[user].flags |= 8;
		function_2d61cb(states[user].task->event);
	}
done:
	return result;
}

HRESULT c_client::function_3b71e4(long user, s_friend *who, long answer)
{
	HRESULT result;
	if (this == 0)
		return 0x80150005;
	s_body *reply = 0;
	s_body *body = 0;
	if (friends_task != 0 && function_3b53cb(user))
	{
		s_friend *found = function_3b5465(states[user].friends, who->id);
		if (found == 0)
		{
			result = 0x80152008;
			goto done;
		}
		if (answer == 2)
		{
			result = function_3b4bc3(0x3ed, 0x30, &body);
			if (FAILED(result))
				goto done;
			body->user = states[user].id;
			body->target = who->id;
			result = function_3b4c15(body, 0x30, 0x100, friends_task, 0, 0);
			if (FAILED(result))
				goto done;
			if (function_3b53cb(user))
			{
				function_3b6ad2(states[user].friends, who->id, -1);
				function_3b6362(states[user].friends);
				states[user].flags |= 8;
				function_2d61cb(states[user].task->event);
			}
		}
		else if (found->flags & 0x8000000)
		{
			if (memcmp(&found->session, data_48482c, 8) == 0)
				{
				found->flags &= ~0x8000000;
				result = 0;
			}
			else if (memcmp(&found->session, &who->session, 8) == 0)
			{
				result = function_3b4bc3(0x3f4, 0x3a, &reply);
				if (FAILED(result))
					goto done;
				reply->user = states[user].id;
				reply->target = who->id;
				reply->target_session = who->session;
				states[user].flags |= 8;
				if (answer == 0)
				{
					reply->accepted = 0;
					function_3b6c6b(states[user].friends, who->id, who->session);
				}
				else if (answer == 1)
				{
					reply->accepted = 1;
					if (who->title_id != title_id || title_id == 0x4d2)
					{
						result = function_3b4cf9(user, who);
						if (FAILED(result))
							goto done;
					}
					function_3b6c6b(states[user].friends, who->id, who->session);
					function_3b6ce2(states[user].friends);
					states[user].flags |= 8;
					function_2d61cb(states[user].task->event);
				}
				result = function_3b4c15(reply, 0x3a, 0x100, friends_task, 0, 0);
			}
			else
				result = 0;
		}
		else
			result = 0;
	}
	else
		result = 0x8015200c;
done:
	return result;
}

HRESULT c_client::function_3b7462(s_task *task)
{
	HRESULT result = 0;
	dword i;
	switch (task->state)
	{
	case 10:
		result = function_3b065b(friends_file_task);
		if (result != 0x1500f0)
			goto finish;
		result = function_3b065b(blocked_file_task);
		if (result != 0x1500f0)
			goto finish;
		if (task->list != 0)
		{
			function_3c20d7(task->list);
			task->list = 0;
		}
		for (i = 0; i < 4; i++)
		{
			if (states[i].friends != 0 && !function_3b53cb(i))
			{
				if (states[i].friends->version == -1)
				{
					function_3c20d7(states[i].friends);
					states[i].friends = 0;
				}
				else
				{
					task->list = (s_blocked_list *)states[i].friends;
					states[i].friends = 0;
					result = function_3c10f5(friends_file, friends_file_task, task->list, task->list, 1);
					if (FAILED(result))
						goto failed;
					break;
				}
			}
			if (states[i].blocked != 0)
			{
				if (states[i].blocked->version == -1)
				{
					function_3c20d7(states[i].blocked);
					states[i].blocked = 0;
				}
				else
				{
					task->list = states[i].blocked;
					states[i].blocked = 0;
					result = function_3c10f5(blocked_file, blocked_file_task, task->list, task->list, 1);
					if (FAILED(result))
						goto failed;
					break;
				}
			}
		}
		if (task->list != 0)
			goto zero;
		result = function_3b5001(task);
		if (FAILED(result))
			goto failed;
		result = function_3b50fd(task);
		if (FAILED(result))
			goto failed;
		task->state = 3;
	case 3:
		result = function_3b065b(friends_file_task);
		if (result != 0x1500f0)
			goto finish;
		result = function_3b065b(blocked_file_task);
		if (result != 0x1500f0)
			goto finish;
		function_3b5027(task);
		function_3b5123(task);
		task->state = 12;
	case 12:
		result = 0x1500f0;
		goto failed;
	case 4:
		{
			s_lists_reply *data = 0;
			dword status = 0;
			dword count = 0;
			qword size, total;
			s_lists_reply *reply;
			result = function_3b065b(task->requests->task);
			if (result == 0)
				goto zero;
			if (FAILED(result))
				goto failed;
			if (result != 0x1500f0)
				goto finish;
			result = function_3b9d63(task->requests->task, (void **)&data, 0, &size, &total, &status, 0);
			if (FAILED(result))
				goto failed;
			if (data == 0 || status != 200)
			{
				result = 0x80004005;
				goto failed;
			}
			for (i = 0; i < 4; i++)
				if (states[i].id != 0 && !(states[i].flags & 1))
					count++;
			reply = data;
			for (dword k = 0, offset = 0; k < count; k++)
			{
				s_user_state *state;
				byte *cursor, *end;
				dword j;
				offset += 0x20;
				if (offset > size || reply->size < 0x10)
				{
					result = 0x80150001;
					goto failed;
				}
				offset += reply->size;
				if (offset > size)
				{
					result = 0x80150001;
					goto failed;
				}
				state = function_3b5439(reply->sequence);
				if (state == 0)
				{
					result = 0x80150001;
					goto failed;
				}
				cursor = reply->data;
				end = cursor + reply->size - 0x10;
				if (FAILED(reply->result) || reply->result == 0x1512f0 || reply->result == 0x1512f1)
				{
					switch (reply->result)
					{
					case 0x80151200:
					case 0x1512f0:
					case 0x1512f1:
						for (j = 0; j < 4; j++)
							if (task->users[j].id == state->id && !(task->users[j].flags & 3))
								break;
						if (j < 4)
						{
							states[j].flags |= 0x40;
							if (reply->result != 0x1512f1)
							{
								if (SUCCEEDED(task->users[j].result))
									task->users[j].result = reply->result;
								user_marks[j] |= 1;
							}
						}
						break;
					default:
						result = reply->result;
						goto finish;
					}
				}
				if (state->friends->version != reply->friends_version)
				{
					result = function_3b66b5(state->friends, reply->friend_count, reply->friends_version, &cursor, end);
					if (FAILED(result))
						goto failed;
				}
				else if (state->friends->version != 0)
					state->friends->version = -1;
				if (state->blocked->version != reply->blocked_version)
				{
					result = function_3b552e(state->blocked, reply->blocked_count, reply->blocked_version, &cursor, end);
					if (FAILED(result))
						goto failed;
					if (cursor != end)
					{
						result = 0x80150001;
						goto failed;
					}
				}
				else if (state->blocked->version != 0)
					state->blocked->version = -1;
				state->flags |= 1;
				reply = (s_lists_reply *)((byte *)reply + reply->size + 0x20);
			}
			function_3b0670(task->requests->task);
			function_3c210d(task->requests);
			task->requests = 0;
			function_2d61cb(task->event);
			task->state = 10;
			goto zero;
		}
	case 0:
		result = function_3b4fbf(task);
		if (result != 0)
		{
			function_2d61cb(task->event);
			goto finish;
		}
		result = function_3b50bb(task);
		if (result != 0)
		{
			function_2d61cb(task->event);
			goto finish;
		}
		task->state = 1;
	case 1:
		{
			result = function_3b065b(friends_file_task);
			if (result != 0x1500f0)
				goto finish;
			result = function_3b065b(blocked_file_task);
			if (result != 0x1500f0)
				goto finish;
			for (i = 0; i < 4; i++)
				if (states[i].id != 0 && !(states[i].flags & 1))
				{
					memset(&task->transfer, 0, sizeof(task->transfer));
					task->transfer.buffer = states[i].friends;
					result = function_3c048b(friends_file, &task->transfer);
					if (FAILED(result))
						goto failed;
					memset(&task->transfer, 0, sizeof(task->transfer));
					task->transfer.buffer = states[i].blocked;
					result = function_3c048b(blocked_file, &task->transfer);
					if (FAILED(result))
						goto failed;
				}
			s_lists_body *body = task->body;
			for (i = 0; i < 4; i++)
				if (states[i].id != 0 && !(states[i].flags & 1))
				{
					dword length = strlen(task->users[i].name) + 1;
					memset(body, 0, length + sizeof(s_lists_body));
					body->message = 0x401;
					body->size = length + sizeof(s_lists_body) - 0x20;
					body->sequence = sequence++;
					function_3cfd65(body->address, 0);
					states[i].sequence = body->sequence;
					body->user = states[i].id;
					body->title_id = title_id;
					body->name_size = (word)length;
					function_3cd17d(&body->own_address);
					body->field_4e = field_14e4;
					body->field_52 = field_14e8;
					body->field_56 = field_14ec;
					body->friends_version = states[i].friends->version;
					body->blocked_version = states[i].blocked->version;
					memcpy(body + 1, task->users[i].name, length);
					body = (s_lists_body *)((byte *)(body + 1) + length);
				}
			s_request *request = (s_request *)function_3c20e5(sizeof(s_request), 0x8021);
			if (request == 0)
			{
				result = 0x8007000e;
				goto finish;
			}
			request->body = 0;
			request->on_heap = 1;
			result = function_3ba54a(1, function_3b46fc(0x401), data_46550c, task->reply, &task->reply_size, 0, 0, task->body, task->body_size, 30000, task->event, 1, request);
			if (SUCCEEDED(result))
			{
				request->next = task->requests;
				task->requests = request;
				task->state = 4;
				goto zero;
			}
			function_3c210d(request);
		}
		break;
	default:
		goto zero;
	}
finish:
	if (SUCCEEDED(result))
zero:
		result = 0;
	else
failed:
		function_3b529e(task);
	return result;
}

HRESULT c_client::function_3b7b95(s_notice *notice, qword size)
{
	HRESULT result;
	if (size < sizeof(s_notice) || size != notice->size + 0x20)
	{
		result = 0x80150001;
		goto done;
	}
	result = notice->result;
	if (FAILED(result))
	{
		result = 0x80150007;
		goto done;
	}
	{
		s_user_state *state = function_3b53e3(notice->user);
		byte *end = (byte *)notice + notice->size + 0x20;
		byte *data = (byte *)((dword *)(notice + 1) + notice->id_count);
		if (data > end)
		{
			result = 0x80150001;
			goto done;
		}
		function_3cf93f(function_3b5414(notice->user), (dword *)(notice + 1), notice->id_count);
		for (word i = 0; i < notice->entry_count; i++)
		{
			s_entry_header *header = (s_entry_header *)data;
			data += sizeof(s_entry_header);
			if (data > end)
			{
				result = 0x80150001;
				goto done;
			}
			byte *next = data + header->size;
			switch (notice->kind)
			{
			case 0:
			case 1:
				{
					s_change_entry *entry = (s_change_entry *)data;
					byte *name = data + 0x14;
					data += 0x14;
					if (data > end || data > next)
					{
						result = 0x80150001;
						goto done;
					}
					dword name_size = entry->name_size;
					data += name_size;
					if (data > end || data > next)
					{
						result = 0x80150001;
						goto done;
					}
					switch (entry->kind)
					{
					case 0:
						break;
					case 1:
						if (SUCCEEDED(entry->result))
							result = function_3b699d(state->friends, entry->id, (char *)name, name_size, 0x40000000, entry->version);
						if (state->pending != 0)
							function_3a67ab(state->pending, entry->result);
						break;
					case 2:
						if (SUCCEEDED(entry->result))
							result = function_3b699d(state->friends, entry->id, (char *)name, name_size, 0x80000000, entry->version);
						break;
					case 3:
						if (SUCCEEDED(entry->result))
							result = function_3b699d(state->friends, entry->id, (char *)name, name_size, 0, entry->version);
						break;
					case 4:
					case 5:
						if (SUCCEEDED(entry->result))
							result = function_3b6ad2(state->friends, entry->id, entry->version);
						break;
					default:
						result = 0x80070057;
						break;
					}
				}
				break;
			case 2:
				{
					s_state_entry *entry = (s_state_entry *)data;
					byte *blob = data + 0x1c;
					data += 0x1c;
					if (data > end || data > next)
					{
						result = 0x80150001;
						goto done;
					}
					data += entry->second_size + entry->first_size;
					if (data > end || data > next)
					{
						result = 0x80150001;
						goto done;
					}
					if (entry->second_size <= 8 && entry->first_size <= 0x18)
						function_3b67c2(state->friends, entry->id, entry->title_id, entry->flags, entry->session, entry->second_size, entry->data + entry->first_size, entry->first_size, blob);
				}
				break;
			case 3:
				{
					s_invite_entry *entry = (s_invite_entry *)data;
					data += sizeof(s_invite_entry);
					if (data > end || data > next)
					{
						result = 0x80150001;
						goto done;
					}
					function_3b6bf2(state->friends, entry->id, entry->title_id, entry->session, entry->field_14);
				}
				break;
			case 4:
				{
					s_answer_entry *entry = (s_answer_entry *)data;
					data += sizeof(s_answer_entry);
					if (data > end || data > next)
					{
						result = 0x80150001;
						goto done;
					}
					if (entry->accepted == 0)
						function_3b6ba0(state->friends, entry->id, 0, 0x20000000);
					else
						function_3b6ba0(state->friends, entry->id, 0, 0x10000000);
				}
				break;
			}
			if (data != next)
			{
				result = 0x80150001;
				goto done;
			}
		}
		if (data != end)
			result = 0x80150001;
	}
done:
	return result;
}

HRESULT c_client::function_3b7e92(s_task *task)
{
	HRESULT result;
	s_notice *data = 0;
	dword status = 0;
	states[task->user].flags |= 0x10;
	if (task->lookup != 0 && function_3b065b(task->lookup) == 0x1500f1)
		states[task->user].flags |= 8;
	switch (task->state)
	{
	case 8:
		result = function_3b4fbf(task);
		if (result != 0)
		{
			function_2d61cb(task->event);
			goto finish;
		}
		task->state = 9;
	case 9:
		result = function_3b065b(friends_file_task);
		if (result != 0x1500f0)
			goto finish;
		{
			s_friend_list *list = states[task->user].friends;
			if (list != 0)
			{
				if (!function_3b56b7(list, 0))
					list->version = 0;
				task->list = (s_blocked_list *)states[task->user].friends;
				states[task->user].friends = 0;
				result = function_3c10f5(friends_file, friends_file_task, task->list, task->list, 1);
				if (FAILED(result))
					goto failed;
			}
		}
		task->state = 10;
	case 10:
		result = function_3b065b(friends_file_task);
		if (result != 0x1500f0)
			goto finish;
		if (task->list != 0)
		{
			function_3c20d7(task->list);
			task->list = 0;
		}
		result = function_3b5001(task);
		if (FAILED(result))
			goto failed;
		task->state = 11;
	case 11:
		result = function_3b065b(friends_file_task);
		if (result != 0x1500f0)
			goto finish;
		function_3b5027(task);
		task->state = 12;
	case 12:
		result = 0x1500f0;
		goto failed;
	case 6:
		if (task->requests == 0)
		{
			task->state = 8;
			function_2d61cb(task->event);
			break;
		}
	case 5:
		if (memcmp(&states[task->user].last_session, &states[task->user].session, 8) != 0)
		{
			function_3b6ce2(states[task->user].friends);
			states[task->user].last_session = states[task->user].session;
			states[task->user].flags |= 8;
		}
		if (task->requests == 0)
		{
			if (!(states[task->user].flags & 0x20) && !(function_3cf929(task->user) & 3))
			{
				states[task->user].flags |= 0x20;
				states[task->user].flags |= 8;
				function_2d61cb(task->event);
				break;
			}
			if (task->failed_at == 0 || function_3314b0() - task->failed_at >= 30000)
			{
				task->failed_at = 0;
				result = function_3b54e0(task);
				if (FAILED(result))
				{
					task->failed_at = function_3314b0();
					goto finish;
				}
				if (task->requests != 0)
					function_2d61cb(task->event);
			}
		}
		if (task->requests != 0)
		{
			qword size, total;
			result = function_3b065b(task->requests->task);
			if (result == 0)
				goto finish;
			if (result == 0x1500f0)
			{
				result = function_3b9d63(task->requests->task, (void **)&data, 0, &size, &total, &status, 0);
				if (data == 0 || status != 200)
				{
					task->failed_at = function_3314b0();
					result = 0x80150007;
				}
			}
			else if (FAILED(result))
				task->failed_at = function_3314b0();
			if (SUCCEEDED(result))
			{
				if (SUCCEEDED(function_3b7b95(data, size)))
					states[task->user].flags |= 8;
				else
					task->failed_at = function_3314b0();
			}
			if (task->requests != 0)
			{
				function_3b0670(task->requests->task);
				function_3c210d(task->requests);
				task->requests = 0;
			}
		}
		if (task->state == 6)
		{
			task->state = 8;
			function_2d61cb(task->event);
			states[task->user].flags &= ~8;
			break;
		}
		if (task->failed_at == 0 || function_3314b0() - task->failed_at >= 30000)
		{
			result = function_3b54e0(task);
			if (FAILED(result))
				goto failed;
		}
	default:
		result = 0;
		goto finish;
	}
	goto ready;
finish:
	if (SUCCEEDED(result))
	{
ready:
		if ((states[task->user].flags & 8) && (states[task->user].flags & 0x20) && task->state == 5)
		{
			states[task->user].flags &= ~8;
			result = 0x1500f1;
		}
		else
			result = 0;
		states[task->user].busy = task->state != 5;
	}
	else
failed:
		function_3b529e(task);
	return result;
}

HRESULT c_client::function_3b82cc(s_task **out, void *event, dword kind, long user)
{
	*out = (s_task *)function_3c20a0(sizeof(s_task), 0x1f);
	if (*out == 0)
		return 0x8007000e;
	function_3b064a(*out);
	(*out)->event = event;
	switch (kind)
	{
	case 0:
		(*out)->run = &c_client::function_3b4896;
		(*out)->cleanup = &c_client::function_3b5395;
		break;
	case 1:
		(*out)->run = &c_client::function_3b7462;
		(*out)->cleanup = &c_client::function_3b5395;
		break;
	case 2:
		(*out)->run = &c_client::function_3b5e0c;
		(*out)->cleanup = &c_client::function_3b5395;
		break;
	case 3:
		(*out)->run = &c_client::function_3b7e92;
		(*out)->cleanup = &c_client::function_3b661a;
		break;
	case 4:
		(*out)->run = &c_client::function_3b5fd4;
		(*out)->cleanup = &c_client::function_3b5395;
		break;
	case 5:
		(*out)->run = &c_client::function_3b5e30;
		(*out)->cleanup = &c_client::function_3b5395;
		break;
	}
	(*out)->kind = kind;
	(*out)->user = user;
	(*out)->requests = 0;
	(*out)->friends_open = 0;
	(*out)->blocked_open = 0;
	(*out)->lookup = 0;
	(*out)->failed_at = 0;
	(*out)->field_38 = 0;
	return 0;
}

HRESULT c_client::function_3b839a(s_user *users, void *event, s_task **out)
{
	HRESULT result;
	s_task *task = (s_task *)out;
	dword count = 0;
	*out = 0;
	result = function_3b82cc(&task, event, 1, 0);
	if (FAILED(result))
		goto failed;
	task->state = 0;
	task->users = users;
	for (dword i = 0; i < 4; i++)
		if (task->users[i].id != 0 && !(task->users[i].flags & 3) && !(states[i].flags & 1))
		{
			memset(&states[i], 0, sizeof(states[i]));
			states[i].id = task->users[i].id;
			states[i].flags |= 2;
			count++;
			states[i].friends = (s_friend_list *)function_3c20a0(sizeof(s_friend_list), 0x2033);
			if (states[i].friends == 0)
			{
				result = 0x8007000e;
				goto failed;
			}
			states[i].friends->user = task->users[i].id;
			states[i].blocked = (s_blocked_list *)function_3c20a0(sizeof(s_blocked_list), 0x2034);
			if (states[i].blocked == 0)
			{
				result = 0x8007000e;
				goto failed;
			}
			states[i].blocked->user = task->users[i].id;
			states[i].peers = (s_peers *)function_3c20a0(sizeof(s_peers), 0x8092);
			if (states[i].peers == 0)
			{
				result = 0x8007000e;
				goto failed;
			}
			states[i].flags |= 0x80;
			infos[i].changed = 1;
			task->body_size += strlen(users[i].name) + 1 + sizeof(s_lists_body);
		}
	if (count > 0)
	{
		task->body = (s_lists_body *)function_3c209b(task->body_size, 0x20);
		if (task->body == 0)
		{
			result = 0x8007000e;
			goto failed;
		}
		task->reply_size = count * 0x128c + 0x100;
		task->reply = function_3c209b(task->reply_size, 0x20);
		if (task->reply == 0)
		{
			result = 0x8007000e;
			goto failed;
		}
	}
	else
		task->state = 12;
	*out = task;
failed:
	if (FAILED(result))
		function_3b529e(task);
	return result;
}

HRESULT c_client::function_3b8568(long, s_user *users, void *event, s_leave_task **out)
{
	HRESULT result;
	*out = 0;
	s_leave_task *task = (s_leave_task *)function_3c20a0(sizeof(s_leave_task), 0x1f);
	if (task == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	function_3b064a(task);
	task->run = &c_client::function_3b4e51;
	task->cleanup = &c_client::function_3b4f6f;
	task->event = event;
	task->body = (s_leave_body *)function_3c20a0(4 * sizeof(s_leave_body), 0x20);
	if (task->body == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	task->count = 0;
	{
		dword i, j;
		s_user_state old[4];
		memcpy(old, states, sizeof(old));
		for (i = 0; i < 4; i++)
		{
			memset(&states[i], 0, sizeof(states[i]));
			states[i].flags |= 2;
		}
		for (i = 0; i < 4; i++)
		{
			qword id = old[i].id;
			if (id == 0)
				continue;
			if (old[i].peers != 0 && old[i].peers->handle != 0)
			{
				function_3cf955(i, old[i].peers->handle);
				old[i].peers->handle = 0;
			}
			for (j = 0; j < 4; j++)
				if (id == users[j].id && !(users[j].flags & 3))
				{
					states[j] = old[i];
					if (i != j)
					{
						if (old[i].task != 0)
							function_3b529e(old[i].task);
						if (old[i].peers != 0 && old[i].peers->first != 0)
							function_3a9d57(old[i].peers->first, i, j);
					}
					goto next;
				}
			if (old[i].peers != 0)
			{
				function_3a9dd2(i, old[i].peers);
				old[i].peers = 0;
			}
			if (old[i].info != 0)
			{
				function_3c20d2(old[i].info, 0x80a6);
				old[i].info = 0;
			}
			if (old[i].task != 0)
				function_3b529e(old[i].task);
			if (old[i].friends != 0)
			{
				function_3c20d7(old[i].friends);
				old[i].friends = 0;
			}
			if (old[i].blocked != 0)
			{
				function_3c20d7(old[i].blocked);
				old[i].blocked = 0;
			}
			s_leave_body *body = &task->body[task->count];
			body->message = 0x400;
			body->size = 8;
			body->sequence = sequence++;
			function_3cfd65(body->address, 0);
			body->user = id;
			task->count++;
next:
			;
		}
	}
	result = function_3b839a(users, event, &task->friends);
	if (SUCCEEDED(result))
	{
		*out = task;
		function_2d61cb(task->event);
		task = 0;
	}
done:
	if (task != 0)
		function_3b4f6f(task);
	return result;
}

HRESULT c_client::function_3b87be(void *event, s_task **out)
{
	if (this == 0)
		return 0x80150005;
	*out = 0;
	HRESULT result = function_3b82cc(&friends_task, event, 2, 0);
	if (SUCCEEDED(result))
		*out = friends_task;
	return result;
}

HRESULT c_client::function_3b87f3(long user, void *event, s_task **out)
{
	HRESULT result;
	dword i;
	s_friend_list *list;
	if (this == 0)
		return 0x80150005;
	*out = 0;
	s_task *task = 0;
	if (friends_task == 0)
	{
		result = 0x8015200c;
		goto done;
	}
	result = function_3b82cc(&task, event, 3, user);
	if (FAILED(result))
		goto failed;
	while ((result = function_3b4fbf(task)) == 1)
	{
		if (friends_task != 0)
		{
			result = function_3b065b(friends_task);
			if (FAILED(result))
				goto failed;
		}
		for (i = 0; i < 4; i++)
			if (states[i].task != 0)
			{
				result = function_3b065b(states[i].task);
				if (FAILED(result))
					goto failed;
				if (result == 0x1500f1)
					states[i].flags |= 8;
			}
	}
	if (FAILED(result))
		goto failed;
	do
		result = function_3b065b(friends_file_task);
	while (result == 0);
	if (FAILED(result))
		goto failed;
	states[user].friends = (s_friend_list *)function_3c20a0(sizeof(s_friend_list), 0x2033);
	if (states[user].friends == 0)
	{
		result = 0x8007000e;
		goto failed;
	}
	states[user].friends->user = states[user].id;
	memset(&task->transfer, 0, sizeof(task->transfer));
	task->transfer.buffer = states[user].friends;
	task->transfer.current = states[user].friends;
	task->transfer.capacity = sizeof(s_friend_list);
	result = function_3c048b(friends_file, &task->transfer);
	if (FAILED(result))
		goto failed;
	if (task->transfer.size != 0)
	{
		if (task->transfer.field_4 != 0)
		{
			result = function_3c0936(friends_file, friends_file_task, &task->transfer);
			if (FAILED(result))
				goto failed;
		}
	}
	else
	{
		result = 0x80004005;
		goto failed;
	}
	do
		result = function_3b065b(friends_file_task);
	while (result == 0);
	if (FAILED(result))
		goto failed;
	list = states[user].friends;
	if (states[user].flags & 2)
	{
		states[user].flags &= ~6;
		for (i = 0; i < list->count; i++)
		{
			list->friends[i].flags &= 0xc0000000;
			list->friends[i].title_id = 0;
			memset(&list->friends[i].session, 0, 8);
			memset(&list->friends[i].field_20, 0, 8);
			memset(&list->friends[i].invited_session, 0, 8);
		}
		function_3b6362(list);
	}
	else if (states[user].flags & 4)
	{
		states[user].flags &= ~4;
		function_3b6ce2(list);
	}
	for (i = 0; i < list->count; i++)
		if (memcmp(&states[user].session, data_48482c, 8) != 0 && memcmp(&list->friends[i].session, &states[user].session, 8) == 0)
			list->friends[i].flags &= ~0x3c000000;
	function_3b5001(task);
	do
		result = function_3b065b(friends_file_task);
	while (result == 0);
	if (FAILED(result))
		goto failed;
	function_3b5027(task);
	states[user].flags &= ~0x28;
	task->state = 5;
	function_2d61cb(event);
	task->body_size = 0x34;
	task->body = (s_lists_body *)function_3c209b(task->body_size, 0x20);
	if (task->body == 0)
	{
		result = 0x8007000e;
		goto failed;
	}
	task->reply_size = 0x800;
	task->reply = function_3c209b(task->reply_size, 0x20);
	if (task->reply == 0)
	{
		result = 0x8007000e;
		goto failed;
	}
	result = function_3b463b(event, &task->lookup);
	if (FAILED(result))
		goto failed;
	function_3a8ec9(&c_client::function_3b6554, 0, user, task);
	if (event != 0)
		task->handle = function_3cf94a(user, event);
	*out = task;
	states[user].task = task;
	goto done;
failed:
	if (task != 0)
	{
		task->state = 12;
		function_3b661a(task);
	}
done:
	return result;
}

HRESULT c_client::function_3b8b4f(long user, long, void *event, s_task **out, void *blocked, dword *count)
{
	HRESULT result;
	if (this == 0)
		return 0x80150005;
	*out = 0;
	*count = 0;
	memset(blocked, 0, 4000);
	s_task *task = 0;
	result = function_3b82cc(&task, event, 5, user);
	if (FAILED(result))
		goto done;
	task->state = 0;
	task->out = blocked;
	task->out_count = count;
	task->list = (s_blocked_list *)function_3c20a0(sizeof(s_blocked_list), 0x2034);
	if (task->list == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	task->list->user = states[user].id;
	function_2d61cb(event);
	*out = task;
	task = 0;
done:
	if (task != 0)
		function_3b5395(task);
	return result;
}

HRESULT c_client::function_3b8c0b(void *event, s_task **out)
{
	HRESULT result;
	if (this == 0)
		return 0x80150005;
	s_task *task = 0;
	*out = 0;
	result = function_3b82cc(&task, event, 4, 0);
	if (FAILED(result))
		goto done;
	task->state = 7;
	task->list = (s_blocked_list *)function_3c20a0(sizeof(s_blocked_list), 0x2034);
	if (task->list == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	*out = task;
	blocked_task = task;
	task = 0;
done:
	if (task != 0)
		function_3b5395(task);
	return result;
}
