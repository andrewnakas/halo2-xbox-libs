// Online library: the peer list (its presence and block list requests, the parser of the reply, the merge of the wanted
// names, reading the list), the queued request messages (poll, finish, build), and sending and answering a game invite.
// @flags /O1 /Oi
#include "xl.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	char *strncpy(char *, const char *, unsigned int);
}

#pragma pack(push, 4)
struct s_user_id { qword id; dword flags; };

struct s_user                     // 0x70 bytes, four per console
{
	qword id;
	dword flags;
	byte unknown_0c[0x70 - 0xc];
};

struct s_key { dword part[2]; };  // 8 bytes, compared bytewise

struct s_peer_flags
{
	union
	{
		dword value;
		struct
		{
			dword flag_0 : 1;
			dword flag_1 : 1;
			dword flag_2 : 1;
			dword flag_3 : 1;
			dword flag_4 : 1;
			dword flag_5 : 3;
			dword flag_8 : 1;
			dword flag_9 : 1;
			dword flag_10 : 1;
			dword flag_11 : 1;
			dword flag_12 : 15;
			dword flag_27 : 1;
			dword flag_28 : 1;
			dword flag_29 : 1;
			dword flag_30 : 1;
			dword flag_31 : 1;
		};
	};
};

#pragma pack(push, 1)
struct s_peer_data                // 0x3d bytes, what the game reads
{
	qword id;
	dword field_8;
	s_peer_flags flags;           // 0xc
	s_key key;                    // 0x10
	dword field_18;
	byte size;                    // 0x1c
	byte data[0x20];              // 0x1d
};

struct s_peer_entry               // one peer in the reply of the server
{
	qword id;
	dword field_8;
	dword flags;                  // 0xc
	s_key key;                    // 0x10
	word size;                    // 0x18
	byte data[1];                 // 0x1a
};

struct s_peer_reply_entry { dword type; word size; };

struct s_peer_reply               // the block list reply
{
	dword type;
	dword size;                   // 0x4
	byte unknown_08[0x2a - 8];
	HRESULT result;               // 0x2a
	byte unknown_2e[6];
	word count;                   // 0x34
	dword unknown_36;
	dword name_count;             // 0x3a
	dword names[1];               // 0x3e
};

struct s_peer_body                // the requests of the peer list
{
	dword type;                   // 0x0
	dword size;                   // 0x4
	long user;                    // 0x8
	byte address[0x14];           // 0xc
	qword id;                     // 0x20
	word field_28;
	dword field_2a;
	word field_2e;
	dword field_30;
};
#pragma pack(pop)

struct s_peer                     // 0x44 bytes
{
	s_peer_data data;
	s_peer *next;                 // 0x40
};

struct __single_inheritance c_client;
struct s_peer_task;
struct c_peer_list;
struct s_invite;
struct s_pending;
struct s_context;
typedef HRESULT (c_client::*task_callback)(s_peer_task *);
typedef void (c_client::*task_release)(s_peer_task *);
typedef HRESULT (c_client::*list_callback)(c_peer_list *);
typedef void (c_client::*list_cleanup)(c_peer_list *);
typedef HRESULT (c_client::*add_callback)(c_peer_list *, long, long, s_invite *);
typedef void (c_client::*message_callback)(c_peer_list *, long, s_invite *, void *);
typedef HRESULT (c_client::*pending_callback)(s_pending *);
typedef void (c_client::*pending_cleanup)(s_pending *);

struct s_peer_task                // 0x2c8 bytes, 0x1a50 for the block list
{
	task_callback run;            // 0x0
	byte unknown_04[0xe8 - 4];
	qword received;               // 0xe8
	byte unknown_f0[0x164 - 0xf0];
	dword state;                  // 0x164
	HRESULT result;               // 0x168
	s_peer_body *body;            // 0x16c
	dword body_size;              // 0x170
	void *reply;                  // 0x174
	dword reply_size;             // 0x178
	dword unknown_17c;
	dword tag;                    // 0x180
	byte unknown_184[0x198 - 0x184];
	task_release release;         // 0x198
	dword unknown_19c;
	s_peer_reply reply_data;      // 0x1a0
	byte unknown_1e2[0x2c8 - 0x1e2];
};

struct c_peer_pool
{
	s_peer peers[1000];           // 0x0
	s_peer *free;                 // 0x109a0
	s_peer *used;                 // 0x109a4

	void function_3a5d58(s_peer *peer);
	void function_3a6974();
};

struct s_peer_group               // 0x14 bytes: peers with the same key
{
	s_key key;
	byte flagged;                 // 0x8
	long field_c;
	dword count;                  // 0x10
};

struct s_peer_slot { dword order; s_peer *peer; s_peer_group *group; };
struct s_peer_name { qword id; dword order; dword unknown_c; };

struct c_peer_list
{
	list_callback run;            // 0x0
	list_cleanup cleanup;         // 0x4
	dword unknown_08;
	void *notify;                 // 0xc
	s_peer_task *start_task;      // 0x10
	s_peer_task *stop_task;       // 0x14
	s_peer_task *block_task;      // 0x18
	long user;                    // 0x1c
	c_peer_pool pool;             // 0x20
	s_peer_slot slots[1000];      // 0x109c8
	dword slot_count;             // 0x138a8
	dword unknown_138ac;
	s_peer_name names[1000];      // 0x138b0
	dword name_count;             // 0x17730
	long names_waiting;           // 0x17734
	long changed;                 // 0x17738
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
	HRESULT function_3a6374();
	HRESULT function_3a641c();
	HRESULT function_3a64d4(s_peer_entry *entry, const void *data);
	HRESULT function_3a6cb6();
	HRESULT function_3a6dcf(long slot, long on, s_invite *message);
};

struct s_invite                   // 0x34 bytes: a message between users
{
	qword id;                     // 0x0
	dword field_8;
	char name[0x10];              // 0xc
	dword title_id;               // 0x1c
	qword session;                // 0x20
	qword field_28;               // 0x28
	dword field_30;
};

struct s_message                  // the same 0x34 bytes in the list of messages
{
	qword id;                     // 0x0
	byte unknown_08[0xc];
	dword field_14;
	byte unknown_18[0x24 - 0x18];
	byte type;                    // 0x24
	byte unknown_25[0x34 - 0x25];
};

struct s_pending { dword unknown_00[2]; void *event; };

struct s_pending_info { HRESULT result; dword expected; dword time; };

struct s_pending_body             // a request message
{
	dword type;                   // 0x0
	dword size;                   // 0x4
	dword sequence;               // 0x8
	byte address[0x14];           // 0xc
	qword id;                     // 0x20
	qword target;                 // 0x28
	union { qword session; struct { dword title_id; dword field_34; }; };
	word count;                   // 0x38
	word length;                  // 0x3a
	qword ids[1];                 // 0x3c
};

struct s_friend { qword id; byte unknown_08[0x18 - 8]; dword unknown_18; dword flag_0 : 30; dword flag_30 : 2; byte unknown_20[0x70 - 0x20]; long state; };
struct s_friend_list;

struct s_friend_task { dword unknown_00[2]; void *event; };

struct s_user_state               // 0x48 bytes
{
	byte unknown_00[0xc];
	dword flags;                  // 0xc
	byte unknown_10[0xc];
	qword session;                // 0x1c
	byte unknown_24[8];
	s_friend_list *friends;       // 0x2c
	dword unknown_30;
	s_friend_task *task;          // 0x34
	byte unknown_38[8];
	s_pending *pending;           // 0x40
	dword unknown_44;
};

#pragma pack(push, 2)
struct s_new_friend               // 0x56 bytes
{
	qword id;
	dword field_8;
	char name[0x14];              // 0xc
	qword field_20;
	qword session;                // 0x28
	dword title_id;               // 0x30
	byte unknown_34[0x56 - 0x34];
};
#pragma pack(pop)

struct c_flags { long function_3bba92(long user); };

struct s_service_name { const char *name; dword unknown_04; dword field_8; dword unknown_0c[2]; };

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_08[0xd0 - 8];
	s_user *users;                // 0xd0
	byte unknown_d4[0x13a8 - 0xd4];
	s_user_state states[4];       // 0x13a8
	dword sequence;               // 0x14c8
	dword unknown_14cc;
	void *friends;                // 0x14d0
	byte unknown_14d4[0x1580 - 0x14d4];
	c_flags flags;                // 0x1580
	byte unknown_1581[0x1840 - 0x1584];
	c_peer_list *lists[4];        // 0x1840

	long function_3a666c(long user, s_message *message);
	void function_3a66cc(c_peer_list *list, long, s_invite *message, void *object);
	void function_3a67ab(s_pending *pending, HRESULT result);
	HRESULT function_3a680e(s_pending *pending);
	HRESULT function_3a69a3(c_peer_list *list);
	HRESULT function_3a6ba5(c_peer_list *list, dword order, dword count, s_peer_data *peers);
	HRESULT function_3a6f06(c_peer_list *list, long, long on, s_invite *message);
	void function_3a6f70(s_pending *pending);
	void function_3a6fb1(c_peer_list *list);
	HRESULT function_3a7074(c_peer_list *list);
	HRESULT function_3a7136(long type, dword message, dword size, dword expected, dword, long user, s_context *context, void *event, s_pending **pending, s_pending_info **info, s_pending_body **body);
	HRESULT function_3a71e3(long user, void *event, c_peer_list **out);
	HRESULT function_3a743d(long user, dword count, s_user_id *users, qword session, dword, s_context *context, void *event, s_pending **out);
	HRESULT function_3a76ee(long user, s_invite *invite, long answer, void *event, s_pending **out);

	s_user *function_3a0f6c();
	HRESULT function_3a5ce4(long type, long);
	HRESULT function_3a5d94(c_peer_list *list, dword order, dword count, s_user_id *users);
	HRESULT function_3a5e3f(c_peer_list *list);
	HRESULT function_3a5e69(const char *name, long user);
	HRESULT function_3a5ea6(s_peer_task *task);
	void function_3a5ecd(s_peer_task *task);
	HRESULT function_3a85d4(void *object, dword id, dword size, void *value, long, long);
	HRESULT function_3a88e3(long kind, long, long, long, long, long, long, s_context **out);
	void function_3a89dd(s_context *context);
	HRESULT function_3a8a17(s_context *context, dword id, dword size, const void *value, long);
	HRESULT function_3a8cfa(s_context *context, dword id, dword size, void *value, long, long);
	void function_3a8ea5(long user, s_message **messages, dword *count);
	void function_3a8ec9(add_callback, message_callback, long user, c_peer_list *list);
	void function_3a8fac(add_callback, message_callback, long user, c_peer_list *list);
	qword function_3a9010(s_context *context);
	word function_3a901d(s_context *context);
	void function_3a9033(s_pending *pending);
	dword function_3a9044(s_context *context);
	void function_3a906b(s_pending *pending, dword length, void *out);
	HRESULT function_3a90cb(s_pending *pending);
	s_pending_info *function_3a91fc(s_pending *pending);
	dword function_3a9208(void *pending);
	HRESULT function_3a9212(s_pending *pending, dword **data, dword *size);
	HRESULT function_3a987c(const char *name, long user, s_context *context, dword count, const s_user_id *users);
	void function_3a9e2f(s_pending *pending);
	HRESULT function_3a9e34(s_pending *pending);
	HRESULT function_3aa83a(const char *service, HRESULT, dword, dword, dword size, dword, long user, s_context *context, pending_callback run, pending_cleanup cleanup, void *event, s_pending **pending, s_pending_info **info, s_pending_body **body);
	HRESULT function_3ae672(s_peer_task *task);
	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	void function_3b0670(void *task);
	HRESULT function_3b463b(void *event, void **out);
	HRESULT function_3b4cf9(long user, s_new_friend *);
	long function_3b53cb(long user);
	s_friend *function_3b5465(s_friend_list *list, qword id);
	void function_3b6ba0(s_friend_list *list, qword id, dword, dword);
	void function_3b6c6b(s_friend_list *list, qword id, qword session);
	void function_3b6ce2(s_friend_list *list);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
	void function_3c64d5(s_peer_task *task, HRESULT);
	void function_3c65ae(s_peer_task *task);
	void function_3c661e(s_peer_task *task, s_service_name *service, void *event);
	void function_3cf93f(long user, dword *names, dword count);
	dword function_3cfd65(void *address, long);
};

extern c_client *data_48480c;
extern s_service_name data_56af2c[];

HRESULT __stdcall function_3b46fc(long);
HRESULT __stdcall function_3b4722(long);
long __stdcall function_2d61cb(void *event);
dword __stdcall function_3314b0();

// the named result keeps the three-way value of the byte compare
inline int compare_keys(const void *a, const void *b) { int order = memcmp(a, b, 8); return order; }

// defined here too: the callers below rely on the registers it leaves alone
void c_peer_list::function_3a60ea(long slot)
{
	s_peer_group *group = slots[slot].group;
	s_peer *peer = slots[slot].peer;
	if (--group->count == 0)
		memset(&group->key, 0, 8);
	else if (peer->data.flags.flag_27)
	{
		if (group->flagged)
			group->flagged--;
	}
}

HRESULT c_peer_list::function_3a6374()
{
	HRESULT result = 0;
	s_user *users = client->function_3a0f6c();
	if (stop_task->state == 3)
	{
		stop_task->body_size = 0x28;
		s_peer_body *body = stop_task->body;
		body->type = 0x413;
		body->size = 8;
		body->user = user;
		body->id = users[user].id;
		if (client->function_3cfd65(body->address, 0) != 6)
			result = 0x80004005;
		else
		{
			stop_task->reply = &stop_task->reply_data;
			stop_task->reply_size = 0x124;
			stop_task->state = 0;
			state = 0;
		}
	}
	return result;
}

HRESULT c_peer_list::function_3a641c()
{
	HRESULT result = 0;
	s_user *users = client->function_3a0f6c();
	if (block_task->state == 3)
	{
		block_task->body_size = 0x34;
		s_peer_body *body = block_task->body;
		body->type = 8;
		body->size = 0x14;
		body->user = user;
		body->id = users[user].id;
		body->field_28 = 6;
		body->field_2a = 0;
		body->field_2e = 1000;
		body->field_30 = 0x1870;
		if (client->function_3cfd65(body->address, 0) != 6)
			result = 0x80004005;
		else
		{
			block_task->reply = &block_task->reply_data;
			block_task->reply_size = 0x18ae;
			block_task->state = 0;
		}
	}
	return result;
}

HRESULT c_peer_list::function_3a64d4(s_peer_entry *entry, const void *data)
{
	HRESULT result = 0;
	if (entry->id == 0)
		result = 0x80070057;
	else
	{
		s_peer_group *group = 0;
		s_peer *first = 0;
		for (dword i = 0; i < slot_count; i++)
		{
			if (slots[i].peer->data.id == entry->id)
			{
				if (first == 0)
				{
					first = slots[i].peer;
					byte none[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
					if (memcmp(&first->data.key, &entry->key, 8) != 0)
						first->data.flags.flag_27 = 0;
					first->data.flags.value = first->data.flags.value & 0xfc000000 | entry->flags;
					first->data.key = entry->key;
					first->data.field_18 = entry->field_8;
					if (entry->size > 0 && data != 0)
					{
						first->data.size = (byte)entry->size;
						memset(first->data.data, 0, sizeof(first->data.data));
						memcpy(first->data.data, data, entry->size);
					}
					if (compare_keys(&first->data.key, &slots[i].group->key) != 0)
					{
						if (compare_keys(none, &slots[i].group->key) != 0)
							function_3a60ea(i);
						function_3a5fa9(i);
					}
					else
						slots[i].group->field_c = slots[i].peer->data.flags.flag_4;
					group = slots[i].group;
				}
				else
				{
					slots[i].peer->data = first->data;
					slots[i].group = group;
				}
			}
		}
	}
	return result;
}

long c_client::function_3a666c(long user, s_message *message)
{
	s_message *messages;
	dword count;
	function_3a8ea5(user, &messages, &count);
	for (dword i = 0; i < count; i++)
		if (messages[i].id == message->id && messages[i].type == message->type && messages[i].field_14 != message->field_14)
			return 0;
	return 1;
}

void c_client::function_3a66cc(c_peer_list *list, long, s_invite *in, void *object)
{
	s_message *message = (s_message *)in;
	dword i;
	for (i = 0; i < list->slot_count; i++)
		if (list->slots[i].peer->data.id == message->id)
			break;
	if (i != list->slot_count)
	{
		s_peer *peer = list->slots[i].peer;
		s_peer_group *group = list->slots[i].group;
		byte key[8];
		memset(key, 0, 8);
		if (message->type == 3 && SUCCEEDED(function_3a85d4(object, 0x581, 8, key, 0, 0)))
		{
			if (message->type == 3 && compare_keys(key, &group->key) == 0)
			{
				if (!peer->data.flags.flag_27)
					group->flagged++;
				peer->data.flags.flag_27 = 1;
				peer->data.flags.flag_28 = 0;
				peer->data.flags.flag_29 = 0;
				list->changed = 1;
			}
		}
	}
}

void c_client::function_3a67ab(s_pending *pending, HRESULT result)
{
	s_pending_info *info = function_3a91fc(pending);
	dword user = function_3a9208(pending);
	if (SUCCEEDED(result))
		result = 0x1500f0;
	else if (result == 0x80070524)
		result = 0x80152007;
	else if (result == 0x80070525)
		result = 0x80152008;
	info->time = 0;
	info->result = result;
	states[user].pending = 0;
	function_2d61cb(pending->event);
}

HRESULT c_client::function_3a680e(s_pending *pending)
{
	s_pending_info *info = function_3a91fc(pending);
	HRESULT result = info->result;
	dword *data;
	dword size;
	if (result == 0)
	{
		result = function_3a9e34(pending);
		if (result == 0)
			goto done;
		if (FAILED(result))
			goto failed;
		result = function_3a9212(pending, &data, &size);
		if (FAILED(result))
			goto failed;
		if (info->expected != 0)
		{
			if (size < 0x20)
			{
				result = 0x8015000a;
				goto failed;
			}
			if (*data != info->expected)
			{
				result = 0x8015000a;
				goto failed;
			}
			switch (*data)
			{
			case 0x45a:
			if (size < 0x24)
			{
				result = 0x8015000a;
				goto failed;
			}
			result = data[8];
				break;
			case 0x45b:
			if (size < 0x24)
			{
				result = 0x8015000a;
				goto failed;
			}
			result = data[8];
				break;
			default:
				result = 0x80150007;
				goto failed;
			}
		}
		if (FAILED(result))
			goto failed;
		if (info->time == 0)
		{
			result = 0x1500f0;
			goto failed;
		}
		info->result = 0x1500f0;
		result = 0;
	}
	else if (SUCCEEDED(result) && info->time != 0)
	{
		if (friends != 0)
		{
			result = function_3b065b(friends);
			if (FAILED(result))
				goto failed;
		}
		dword user = function_3a9208(pending);
		if (states[user].task != 0)
		{
			result = function_3b065b(states[user].task);
			if (FAILED(result))
			{
failed:
				info->result = result;
				goto done;
			}
			if (result == 0x1500f1)
				states[user].flags |= 8;
		}
		if (info->time != 0)
		{
			if (function_3314b0() - info->time > 60000)
			{
				result = 0x800705b4;
				function_3a67ab(pending, result);
			}
			else
				result = 0;
		}
		else
			result = info->result;
	}
done:
	return result;
}

HRESULT __stdcall function_3a695e(c_peer_list *list, dword order, dword count, s_user_id *users)
{
	return data_48480c->function_3a5d94(list, order, count, users);
}

HRESULT __stdcall function_3a6969(c_peer_list *list)
{
	return data_48480c->function_3a5e3f(list);
}

void c_peer_pool::function_3a6974()
{
	memset(peers, 0, sizeof(peers));
	used = 0;
	for (dword i = 0; i < 1000; i++)
		function_3a5d58(&peers[i]);
}

HRESULT c_client::function_3a69a3(c_peer_list *list)
{
	HRESULT result = 0;
	if (this == 0)
		return 0x80150005;
	if (list->start_task->state == 3 && list->stop_task->state == 3)
	{
		if (list->name_count == 0)
			return list->function_3a6374();
		dword i;
		for (i = 0; i < list->slot_count; i++)
		{
			long found = 0;
			for (dword j = 0; j < list->name_count; j++)
			{
				if (list->slots[i].peer->data.id == list->names[j].id && list->slots[i].order == list->names[j].order)
				{
					memset(&list->names[j], 0, sizeof(list->names[j]));
					found = 1;
				}
			}
			if (!found)
			{
				list->function_3a60ea(i);
				list->function_3a5f7c(i);
				memset(&list->slots[i], 0, sizeof(list->slots[i]));
			}
		}
		dword slot = 0;
		for (i = 0; i < list->name_count; i++)
		{
			if (0 != list->names[i].id)
			{
				while (slot < 1000 && list->slots[slot].peer != 0)
					slot++;
				result = list->function_3a5ef0(slot, i);
				if (FAILED(result))
					goto done;
			}
		}
		for (i = list->slot_count; i > list->name_count; )
		{
			i--;
			if (list->slots[i].peer != 0)
			{
				while (list->slots[slot].peer != 0)
					slot++;
				list->slots[slot] = list->slots[i];
				memset(&list->slots[i], 0, sizeof(list->slots[i]));
			}
		}
		for (i = 0; i < list->name_count; i++)
		{
			list->names[i].id = list->slots[i].peer->data.id;
			list->names[i].order = list->slots[i].order;
		}
		list->slot_count = list->name_count;
		result = list->function_3a6281();
		if (SUCCEEDED(result))
			list->names_waiting = 0;
	}
	else
		list->names_waiting = 1;
done:
	return result;
}

// an entry of the sorted list seen from its peer on: its own order stands in front
struct s_slot_view { s_peer *peer; s_peer_group *group; dword next_order; };

HRESULT c_client::function_3a6ba5(c_peer_list *list, dword order, dword count, s_peer_data *peers)
{
	if (this == 0)
		return 0x80150005;
	memset(peers, 0, count * sizeof(s_peer_data));
	if (list->changed)
	{
		list->function_3a6264();
		list->changed = 0;
	}
	dword first;
	for (first = 0; first < list->slot_count; first++)
		if (order == list->slots[first].order)
			break;
	if (first < list->slot_count)
	{
		dword i = first;
		dword j = 0;
		s_peer_data *peer = peers;
		s_slot_view *slot = (s_slot_view *)&list->slots[first].peer;
		for (; i < list->slot_count && j < count && order == slot[-1].next_order; i++, peer++, j++, slot++)
		{
			*peer = slot->peer->data;
			if (peer->flags.flag_2)
			{
				if (!(peer->flags.value & 0x18000000))
					peer->flags.value &= 0xfc000000;
				else
					peer->flags.value &= ~4;
			}
			if (!peer->flags.flag_0)
			{
				peer->flags.flag_27 = 0;
				memset(&peer->key, 0, sizeof(peer->key));
				peer->field_18 = 0;
				peer->size = 0;
				memset(peer->data, 0, sizeof(peer->data));
			}
		}
	}
	return 0;
}

HRESULT c_peer_list::function_3a6cb6()
{
	s_peer_task *task = block_task;
	HRESULT result = task->result;
	qword received = task->received;
	if (SUCCEEDED(result))
	{
		s_peer_reply *reply = &task->reply_data;
		if (received < 0x3e || received != reply->size + 0x20)
			goto bad;
		result = reply->result;
		if (FAILED(result))
		{
			result = 0x80150007;
			goto done;
		}
		client->function_3cf93f(user, reply->names, reply->name_count);
		byte *end = (byte *)reply + reply->size + 0x20;
		byte *next = (byte *)&reply->names[reply->name_count];
		if (next > end)
			goto bad;
		for (dword i = 0; i < reply->count; i++)
		{
			s_peer_reply_entry *header = (s_peer_reply_entry *)next;
			next += sizeof(s_peer_reply_entry);
			if (next > end)
				goto bad;
			byte *limit = next + header->size;
			s_peer_entry *entry = (s_peer_entry *)next;
			next = entry->data;
			if (next > end || next > limit)
				goto bad;
			next += entry->size;
			if (next > end || next > limit)
				goto bad;
			if (entry->size <= 0x20)
				function_3a64d4(entry, entry->data);
		}
		if (next != end)
bad:
			result = 0x80150001;
	}
done:
	return result;
}

HRESULT c_peer_list::function_3a6dcf(long slot, long on, s_invite *in)
{
	HRESULT result = 0;
	s_message *message = (s_message *)in;
	s_peer *peer = slots[slot].peer;
	s_peer_group *group = slots[slot].group;
	changed = 1;
	switch (message->type)
	{
	case 6:
		if (on)
		{
			if (client->function_3a666c(user, message))
				peer->data.flags.flag_10 = 0;
			else
				changed = 0;
		}
		else
			peer->data.flags.flag_10 = 1;
		break;
	case 5:
		if (on)
		{
			if (client->function_3a666c(user, message))
				peer->data.flags.flag_9 = 0;
			else
				changed = 0;
		}
		else
			peer->data.flags.flag_9 = 1;
		break;
	case 4:
		if (on)
		{
			if (client->function_3a666c(user, message))
				peer->data.flags.flag_8 = 0;
			else
				changed = 0;
		}
		else
			peer->data.flags.flag_8 = 1;
		break;
	case 3:
		if (on)
		{
			peer->data.flags.flag_27 = 0;
			peer->data.flags.flag_28 = 0;
			peer->data.flags.flag_29 = 0;
			if (group->flagged)
				group->flagged--;
		}
		else
		{
			changed = 0;
			result = 1;
		}
		break;
	case 2:
		if (on)
			peer->data.flags.flag_31 = 0;
		else
			peer->data.flags.flag_31 = 1;
		break;
	case 1:
		if (on)
		{
			if (client->function_3a666c(user, message))
				peer->data.flags.flag_11 = 0;
			else
				changed = 0;
		}
		else
			peer->data.flags.flag_11 = 1;
		break;
	default:
		changed = 0;
		break;
	}
	return result;
}

HRESULT c_client::function_3a6f06(c_peer_list *list, long, long on, s_invite *message)
{
	HRESULT result = 0;
	dword i;
	for (i = 0; i < list->slot_count; i++)
		if (list->slots[i].peer->data.id == message->id)
			break;
	if (i != list->slot_count)
		result = list->function_3a6dcf(i, on, message);
	return result;
}

void c_client::function_3a6f70(s_pending *pending)
{
	s_pending_info *info = function_3a91fc(pending);
	if (info->time != 0)
		function_3a67ab(pending, info->result);
	function_3a9e2f(pending);
}

HRESULT __stdcall function_3a6f9b(c_peer_list *list)
{
	return data_48480c->function_3a69a3(list);
}

HRESULT __stdcall function_3a6fa6(c_peer_list *list, dword order, dword count, s_peer_data *peers)
{
	return data_48480c->function_3a6ba5(list, order, count, peers);
}

void c_client::function_3a6fb1(c_peer_list *list)
{
	if (list->notify != 0)
	{
		function_3b0670(list->notify);
		list->notify = 0;
	}
	if (list->start_task != 0)
	{
		function_3c65ae(list->start_task);
		list->start_task = 0;
	}
	if (list->block_task != 0)
	{
		function_3c65ae(list->block_task);
		list->block_task = 0;
	}
	if (list->state != 0)
	{
		if (SUCCEEDED(list->function_3a6374()))
		{
			dword start = function_3314b0();
			HRESULT result;
			do
			{
				result = function_3b065b(list->stop_task);
				if (function_3314b0() - start > 5000)
					break;
			}
			while (result == 0);
		}
	}
	if (list->stop_task != 0)
	{
		function_3c65ae(list->stop_task);
		list->stop_task = 0;
	}
	function_3a8fac(&c_client::function_3a6f06, &c_client::function_3a66cc, list->user, list);
	lists[list->user] = 0;
	function_3c20d2(list, 0x808e);
}

HRESULT c_client::function_3a7074(c_peer_list *list)
{
	HRESULT result = list->changed ? 0x1500f1 : 0;
	HRESULT status;
	if (list->notify != 0 && function_3b065b(list->notify) == 0x1500f1)
		result = 0x1500f1;
	if (list->names_waiting)
	{
		status = function_3a69a3(list);
		if (FAILED(status))
			goto failed;
	}
	if (list->start_task->state != 3)
	{
		status = function_3b065b(list->start_task);
		if (FAILED(status))
			goto failed;
	}
	if (list->stop_task->state != 3)
	{
		status = function_3b065b(list->stop_task);
		if (FAILED(status))
			goto failed;
	}
	if (list->block_task->state != 3)
	{
		status = function_3b065b(list->block_task);
		if (status != 0)
		{
			if (FAILED(status))
				goto failed;
			status = list->function_3a6cb6();
			if (FAILED(status))
				goto failed;
			result = 0x1500f1;
		}
	}
	if (flags.function_3bba92(list->user))
	{
		status = list->function_3a641c();
		if (FAILED(status))
failed:
			result = status;
	}
	return result;
}

HRESULT c_client::function_3a7136(long type, dword message, dword size, dword expected, dword field_18, long user, s_context *context, void *event, s_pending **pending, s_pending_info **info, s_pending_body **body)
{
	HRESULT result = function_3aa83a(data_56af2c[type].name, function_3a5ce4(type, message), data_56af2c[type].field_8, 0xc, size, field_18, user, context, &c_client::function_3a680e, &c_client::function_3a6f70, event, pending, info, body);
	if (SUCCEEDED(result))
	{
		(*body)->type = message;
		(*body)->size = size - 0x20;
		(*body)->sequence = sequence++;
		function_3cfd65((*body)->address, 0);
		(*info)->result = 0;
		(*info)->expected = expected;
		(*info)->time = 0;
	}
	return result;
}

HRESULT c_client::function_3a71e3(long user, void *event, c_peer_list **out)
{
	if (this == 0)
		return 0x80150005;
	c_peer_list *list = 0;
	HRESULT result = function_3a5e69("XOnlinePresenceInit", user);
	if (FAILED(result))
		goto done;
	function_3a0f6c();
	list = (c_peer_list *)function_3c20a0(sizeof(c_peer_list), 0x808e);
	if (list == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	function_3b064a(list);
	list->run = &c_client::function_3a7074;
	list->cleanup = &c_client::function_3a6fb1;
	list->user = user;
	list->pool.function_3a6974();

	s_peer_task *task;
	task = list->start_task = (s_peer_task *)function_3c20a0(sizeof(s_peer_task), 0x809c);
	if (task == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	function_3c661e(task, &data_56af2c[0], event);
	function_3c64d5(task, function_3b46fc(0x412));
	task->run = &c_client::function_3ae672;
	task->release = &c_client::function_3a5ecd;
	task->tag = 0x809c;
	task->state = 3;
	task->body_size = 0x1f6a;
	task->body = (s_peer_body *)function_3c20a0(task->body_size, 0x8f);
	if (task->body == 0)
	{
		result = 0x8007000e;
		goto done;
	}

	task = list->stop_task = (s_peer_task *)function_3c20a0(sizeof(s_peer_task), 0x809d);
	if (task == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	function_3c661e(task, &data_56af2c[0], event);
	function_3c64d5(task, function_3b46fc(0x413));
	task->run = &c_client::function_3ae672;
	task->release = &c_client::function_3a5ecd;
	task->tag = 0x809d;
	task->state = 3;
	task->body_size = 0x28;
	task->body = (s_peer_body *)function_3c20a0(task->body_size, 0x8f);
	if (task->body == 0)
	{
		result = 0x8007000e;
		goto done;
	}

	task = list->block_task = (s_peer_task *)function_3c20a0(0x1a50, 0x809e);
	if (task == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	function_3c661e(task, &data_56af2c[1], event);
	function_3c64d5(task, function_3b4722(8));
	task->run = &c_client::function_3a5ea6;
	task->release = &c_client::function_3a5ecd;
	task->tag = 0x809e;
	task->state = 3;
	task->body_size = 0x34;
	task->body = (s_peer_body *)function_3c20a0(task->body_size, 0x8f);
	if (task->body == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	result = function_3b463b(event, &list->notify);
	if (FAILED(result))
		goto done;
	list->client = this;
	*out = list;
	lists[user] = list;
	function_3a8ec9(&c_client::function_3a6f06, &c_client::function_3a66cc, user, list);
done:
	if (FAILED(result))
	{
		if (list != 0)
			function_3a6fb1(list);
	}
	return result;
}

HRESULT c_client::function_3a743d(long user, dword count, s_user_id *targets, qword session, dword, s_context *context, void *event, s_pending **out)
{
	s_pending_body *body;
	HRESULT result;
	if (this == 0)
		return 0x80150005;
	s_pending *pending = 0;
	s_context *created = 0;
	s_pending_info *info;
	qword value;
	dword length;
	*out = 0;
	result = function_3a5e69("XOnlineGameInviteSend", user);
	if (SUCCEEDED(result))
	{
		if (context != 0)
		{
			if (function_3a8cfa(context, 0x581, 8, &value, 0, 0) != 0x80155a03)
				goto check;
			if (function_3a901d(context) < 1)
			{
				result = 0x80150001;
				goto done;
			}
		}
		else
		{
			result = function_3a88e3(3, 1, 8, 0, 0, 0, 0, &created);
			if (FAILED(result))
				goto done;
			context = created;
		}
		result = function_3a8a17(context, 0x581, 8, &session, 0);
		if (FAILED(result))
			goto done;
check:
		result = function_3a987c("XOnlineGameInviteSend", user, context, count, targets);
		if (FAILED(result))
			goto done;
		length = function_3a9044(context);
		result = function_3a7136(0, 0x417, (word)length + count * 8 + 0x3c, 0, 0x100, user, context, event, &pending, &info, &body);
		if (FAILED(result))
			goto done;
		body->id = users[user].id;
		body->target = function_3a9010(context);
		body->title_id = title_id;
		body->field_34 = function_3a9208(context);
		body->count = (word)count;
		body->length = (word)length;
		qword *ids = body->ids;
		dword i;
		for (i = 0; i < count; i++)
			*ids++ = targets[i].id;
		function_3a906b(pending, (word)length, ids);
		result = function_3a90cb(pending);
		if (FAILED(result))
			goto done;
		if (created != 0)
		{
			function_3a9033(pending);
			created = 0;
		}
		states[user].session = session;
		if (friends != 0 && function_3b53cb(user))
		{
			for (i = 0; i < count; i++)
			{
				s_friend *found = function_3b5465(states[user].friends, targets[i].id);
				if (found != 0 && found->state != -1 && !found->flag_30)
					function_3b6ba0(states[user].friends, targets[i].id, 0x30000000, 0x4000000);
			}
			states[user].flags |= 8;
			function_2d61cb(states[user].task->event);
		}
		*out = pending;
		pending = 0;
	}
done:
	if (created != 0)
	{
		function_3a89dd(created);
		created = 0;
	}
	if (pending != 0)
		function_3a6f70(pending);
	return result;
}

HRESULT c_client::function_3a76ee(long user, s_invite *invite, long answer, void *event, s_pending **out)
{
	HRESULT result;
	if (this == 0)
		return 0x80150005;
	s_pending *pending = 0;
	*out = 0;
	result = function_3a5e69("XOnlineGameInviteAnswer", user);
	if (FAILED(result))
		goto done;
	s_pending_info *info;
	s_pending_body *body;
	result = function_3a7136(0, 0x3f4, 0x3a, 0, 0x100, user, 0, event, &pending, &info, &body);
	if (FAILED(result))
		goto done;
	body->id = users[user].id;
	body->target = invite->id;
	body->session = invite->session;
	if (answer == 2)
		body->count = 2;
	else if (answer == 1)
	{
		body->count = 1;
		if (invite->title_id != title_id || title_id == 0x4d2)
		{
			s_new_friend entry;
			memset(&entry, 0, sizeof(entry));
			entry.id = invite->id;
			strncpy(entry.name, invite->name, 15);
			entry.title_id = invite->title_id;
			entry.session = invite->session;
			entry.field_20 = invite->field_28;
			result = function_3b4cf9(user, &entry);
			if (FAILED(result))
				goto done;
		}
	}
	else
		body->count = 0;
	result = function_3a90cb(pending);
	if (FAILED(result))
		goto done;
	if (friends != 0 && function_3b53cb(user))
	{
		function_3b6c6b(states[user].friends, invite->id, invite->session);
		if (answer == 1)
			function_3b6ce2(states[user].friends);
		states[user].flags |= 8;
		function_2d61cb(states[user].task->event);
	}
	*out = pending;
	pending = 0;
done:
	if (pending != 0)
		function_3a6f70(pending);
	return result;
}
#pragma pack(pop)
