// Online library: the friends list. Blocking and unblocking a user, the tasks that keep the list of blocked users in a file, the order
// of the friends (comparing, sorting, moving one entry), reading the list from a reply, changing single entries, removing a
// friend and inviting friends to a session.
// @flags /O1 /Oi
#include "xl.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	int __cdecl _stricmp(const char *, const char *);
}

#pragma pack(push, 4)
struct s_user_id { qword id; dword flags; };

struct s_user { qword id; byte unknown_08[0x70 - 8]; };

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

struct s_task
{
	void *run;
	void *cleanup;
	void *event;                  // 0x8
	dword kind;                   // 0xc
	dword state;                  // 0x10
	long user;                    // 0x14
	void *requests;               // 0x18
	s_transfer transfer;          // 0x1c
	s_blocked_list *list;         // 0x30
	byte unknown_34[0x50 - 0x34];
	void *out;                    // 0x50
	dword *out_count;             // 0x54
};

struct s_message { qword id; byte unknown_08[0x24 - 8]; byte type; };

struct s_user_state               // 0x48 bytes
{
	qword id;
	dword unknown_08;
	dword flags;                  // 0xc
	dword unknown_10;
	qword session;                // 0x14
	byte unknown_1c[0x28 - 0x1c];
	s_change *changes;            // 0x28
	s_friend_list *friends;       // 0x2c
	s_blocked_list *blocked;      // 0x30
	s_task *task;                 // 0x34
	byte unknown_38[0x48 - 0x38];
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
		qword target;             // 0x28
		struct { qword session; word count; qword targets[1]; };
	};
};
#pragma pack(pop)

struct __single_inheritance c_client;
typedef HRESULT (c_client::*add_callback)(void *, long user, long valid, s_message *message);

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_08[0xd0 - 8];
	s_user *users;                // 0xd0
	byte unknown_d4[0x13a8 - 0xd4];
	s_user_state states[4];       // 0x13a8
	dword sequence;               // 0x14c8
	s_task *blocked_task;         // 0x14cc
	s_task *friends_task;         // 0x14d0
	dword field_14d4;
	dword field_14d8;
	void *blocked_file;           // 0x14dc
	void *blocked_file_task;      // 0x14e0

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

	void function_3a8fac(add_callback, void *, long user, void *object);
	HRESULT function_3b065b(void *task);
	HRESULT function_3b4bc3(dword message, dword size, s_body **out);
	HRESULT function_3b4c15(s_body *body, dword size, dword, s_task *task, long, long);
	HRESULT function_3b4cf9(long user, s_friend *who);
	HRESULT function_3b50bb(s_task *task);
	HRESULT function_3b50fd(s_task *task);
	void function_3b5123(s_task *task);
	HRESULT function_3b51b7(s_task *task);
	void function_3b529e(s_task *task);
	long function_3b53cb(long user);
	long function_3b5414(qword id);
	s_friend *function_3b5465(s_friend_list *list, qword id);
	HRESULT function_3b55b7(s_blocked_list *list, qword id);
	HRESULT function_3b5641(s_blocked_list *list, qword id);
	long function_3b56b7(s_friend_list *list, long);
	long function_3b572c(s_blocked_list *list);
	HRESULT function_3b5a06(long user, dword first, dword *count, s_game_friend *friends, dword *, dword *);
	HRESULT function_3c048b(void *file, s_transfer *transfer);
	HRESULT function_3c0936(void *file, void *task, s_transfer *transfer);
	HRESULT function_3c10f5(void *file, void *task, const void *key, const void *data, long);
	void *function_3c209b(dword size, dword tag);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
	void function_3c20d7(void *);
	long function_3cfd65(void *address, long);
};
#pragma pack(pop)

void __stdcall function_2d61cb(void *event);
extern const byte data_48482c[8];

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

long c_client::function_3b5414(qword id)
{
	dword i;
	for (i = 0; i < 4; i++)
		if (states[i].id == id)
			break;
	return i;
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
