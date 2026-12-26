// Online library: messages between users. The listing, deletion, sending and flag change of messages of a user, the tasks
// that read the whole list or one message from the server, and the pump that keeps the lists of all users up to date.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

typedef unsigned short wchar;

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memmove(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	char *strcpy(char *, const char *);
	char *strncpy(char *, const char *, unsigned int);
	int __stdcall MultiByteToWideChar(dword, dword, const char *, int, wchar *, int);
}

#pragma pack(push, 1)
struct s_attribute { byte id; byte type; word offset; };       // the offset is the value itself for small types

struct s_attributes { word count; word used; union { word key; s_attribute attribute; } items[1]; };

struct s_file_info { dword size; dword flags; dword name_length; char name[1]; };

struct s_file                     // 0x10c bytes: a file sent with an attribute
{
	void *task;
	word index;                   // 0x4
	word unknown_06;
	union
	{
		char path[0x104];
		const void *data;
	};
};

struct s_pending;

struct s_context                  // the attributes to send
{
	s_pending *pending;
	qword id;                     // 0x4
	qword uploaded;               // 0xc
	dword flags;                  // 0x14
	byte *data;                   // 0x18
	word capacity;                // 0x1c
	word limit;                   // 0x1e
	word minutes;                 // 0x20
	word file_count;              // 0x22
	s_file files[16];             // 0x24
	byte kind;                    // 0x10e4
	s_attributes attributes;      // 0x10e5
};

struct s_message                  // 0x34 bytes: a message between users
{
	qword id;                     // 0x0
	qword team;                   // 0x8
	dword time;                   // 0x10
	long number;                  // 0x14
	dword flags;                  // 0x18
	dword title_id;               // 0x1c
	word minutes;                 // 0x20
	word size;                    // 0x22
	byte type;                    // 0x24
	char name[15];                // 0x25
};

struct s_message_reply            // one message with its attributes
{
	dword type;
	byte unknown_04[0x20 - 4];
	HRESULT result;               // 0x20
	s_message message;            // 0x24
	s_attributes attributes;      // 0x58
};

struct s_list_reply               // all messages of a user
{
	dword type;
	byte unknown_04[0x20 - 4];
	HRESULT result;               // 0x20
	word count;                   // 0x24
	s_message messages[1];        // 0x26
};
#pragma pack(pop)

#pragma pack(push, 4)
struct s_user_id { qword id; dword flags; };

struct s_user                     // 0x70 bytes, four per console
{
	s_user_id id;
	char name[0x64];              // 0xc
};

struct s_guid { dword a; word b; word c; byte d[8]; };

struct s_numbers { dword count; long numbers[6]; };

struct s_message_list
{
	s_pending *task;              // 0x0
	s_pending *first;             // 0x4: deletions that wait for the task
	void *handle;                 // 0x8
	dword wanted_count;           // 0xc: messages to fetch one by one
	long wanted[4];               // 0x10
	word count;                   // 0x20
	word new_count;               // 0x22
	s_message messages[125];      // 0x24
};

struct s_request                  // the web request inside a task
{
	byte unknown_00[0xc];
	HRESULT result;
	byte unknown_10[0x150 - 0x10];
};

struct s_logon_task { void *run; void *cleanup; void *event; };

struct __single_inheritance c_client;
typedef HRESULT (c_client::*pending_callback)(s_pending *);
typedef void (c_client::*pending_cleanup)(s_pending *);
typedef HRESULT (c_client::*add_callback)(void *, long, long, s_message *);
typedef void (c_client::*message_callback)(void *, long, s_message *, s_pending *);

struct s_post                     // the web request to make after the uploads
{
	dword field_0, field_4;
	char url[0x80];               // 0x8
	dword info_size;              // 0x88
	dword body_size;              // 0x8c
	dword reply_size;             // 0x90
	byte data[4];                 // 0x94
};

struct s_body                     // a request to the message server
{
	dword type;
	dword size;
	dword sequence;
	byte address[0x14];           // 0xc
	qword key;                    // 0x20
	long number;                  // 0x28
	dword field_2c;
	dword field_30;
	byte reply[4];                // 0x34
};

#pragma pack(push, 1)
struct s_send_body
{
	byte unknown_00[0x20];
	qword key;                    // 0x20
	qword id;                     // 0x28
	dword flags;                  // 0x30
	dword title_id;               // 0x34
	word minutes;                 // 0x38
	word attributes_size;         // 0x3a
	word user_count;              // 0x3c
	byte kind;                    // 0x3e
	char name[15];                // 0x3f
	qword users[1];               // 0x4e, then the attributes
};
#pragma pack(pop)

struct s_pending                  // a message task
{
	pending_callback run;         // 0x0
	pending_cleanup cleanup;      // 0x4
	void *event;                  // 0x8
	void *pool;                   // 0xc
	long state;                   // 0x10
	long user;                    // 0x14
	s_pending *next;              // 0x18
	s_request request;            // 0x1c
	long request_open;            // 0x16c
	s_context *context;           // 0x170
	qword total;                  // 0x174
	union
	{
		s_post post;              // 0x17c
		s_body body;
		byte data[4];
	};
};

struct s_user_state               // 0x48 bytes
{
	qword key;
	byte unknown_08[4];
	dword flags;                  // 0xc
	byte unknown_10[0x38 - 0x10];
	s_message_list *messages;     // 0x38
	byte unknown_3c[0xc];
};

struct s_listener { add_callback add; message_callback changed; long user; void *object; };

struct c_flags
{
	dword field_0;
	struct { dword field_0; byte unknown_04[0xb0 - 4]; } users[4];

	void function_3bbaa8(long user, s_message *message);
	long function_3bbd14(long user, long silent, s_numbers *added, s_numbers *removed);
};

struct s_summary;

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_08[0xc8 - 8];
	s_logon_task *logon;          // 0xc8
	byte unknown_cc[4];
	s_user *users;                // 0xd0
	byte unknown_d4[0x13a8 - 0xd4];
	s_user_state states[4];       // 0x13a8
	dword sequence;               // 0x14c8
	byte unknown_14cc[0x14fc - 0x14cc];
	s_listener listeners[8];      // 0x14fc
	long field_157c;
	c_flags flags;                // 0x1580
	byte unknown_1844[0x1858 - 0x1844];
	dword field_1858;
	dword title_count;            // 0x185c
	dword titles[1];              // 0x1860

	void function_3aa1a9(s_context *context, s_user_id user, qword *total);
	HRESULT function_3aa282(long user, s_summary *out, dword *count);
	HRESULT function_3aa39b(long user, long number, long block);
	HRESULT function_3aa54d(long user, s_context *context, dword count, const s_user_id *users, void *event, s_pending **out);
	HRESULT function_3aa83a(dword field_0, dword field_4, const char *url, dword info_size, dword body_size, dword reply_size, long user, s_context *context, pending_callback run, pending_cleanup cleanup, void *event, s_pending **out, void **info, void **body);
	HRESULT function_3aa93a(void *pool, long user, long number, word size, dword set, dword clear, void *event, s_pending **out);
	HRESULT function_3aaa12(s_pending *pending);
	HRESULT function_3aae77(s_pending *pending);
	long function_3ab026(s_pending *pending, long user, long number);
	HRESULT function_3ab06f(long user, long number, dword set, dword clear, void *event, s_pending **out);
	HRESULT function_3ab112(long user, void *event, s_pending **out);
	HRESULT function_3ab1d9(long user, long number, void *event, s_pending **out);
	void function_3ab2b5(s_logon_task *task);

	long visible(s_message *message) { long listed; return function_3a9e39(message, &listed); }

	s_user *function_3a0f6c();
	HRESULT function_3a38b7(long service, void *);
	HRESULT function_3a9299(void *pool, dword info_size, dword body_size, dword reply_size, long user, pending_callback run, pending_cleanup cleanup, void *event, s_pending **pending, void **info, void **body, void **reply);
	void function_3a936e(s_pending *pending);
	void release_context(s_pending *pending);
	HRESULT function_3a89dd(s_context *context);
	long function_3a924f(byte type, dword flags);
	long function_3a98e8(dword size, s_attributes *attributes, s_message *message, qword *total);
	void function_3a9c9f(long user, s_message *message, s_pending *pending);
	void function_3c210d(void *);
	void function_3c20d2(void *, dword tag);
	HRESULT function_3a9407(s_pending *pending);
	HRESULT function_3a94b5(s_pending *pending);
	long function_3a9881(s_message *message);
	void function_3a9c60(long user, s_message *message);
	long function_3a9e39(s_message *message, long *listed);
	HRESULT function_3a9e99(void *pool, dword type, dword body_size, dword reply_size, long user, pending_callback run, void *event, s_pending **pending, s_body **body, void **reply);
	HRESULT function_3a9f0c(s_pending *pending);
	long function_3aa003(long user, s_message *message);
	HRESULT function_3aca10(long, long user, const wchar *name, qword time, const char *path, dword flags, void *event, void **task);
	HRESULT function_3acd01(long, long user, const wchar *name, qword time, const void *data, dword size, dword flags, void *event, void **task);
	void function_3aeb54(long user, s_message *message);
	HRESULT function_3b065b(void *task);
	void function_3b0670(void *task);
	HRESULT function_3b9d63(s_request *, void *data, dword *size, qword *, qword *, dword *status, long);
	HRESULT function_3ba40f(long, long, const char *url, void *reply, dword reply_size, long, long, void *request, dword request_size, dword timeout, void *event, s_request *, long, long);
	void function_3c1f83(s_request *);
	void *function_3c209b(dword size, dword tag);
	void *function_3c20e5(dword size, dword tag);
	void function_3b064a(void *task);
	dword function_3cfd65(void *address, long);
};

extern c_client *data_48480c;
extern long data_484820, data_484824;

void __stdcall function_3303f3(qword *);
void __stdcall function_3a8453(const s_message *message, s_summary *out, long listed);
void __stdcall function_3a84d8(word minutes, qword *time);
long __stdcall function_3a851f(const s_message *message, const qword *now);
long __stdcall function_3a8574(byte kind, word attribute);
int __cdecl function_3c1133(char *out, dword size, const char *format, ...);
long __stdcall function_3cd0c0(void *out, dword size);

struct s_summary { byte unknown_00[0x40]; };

long c_client::function_3a924f(byte type, dword flags)
{
	if (flags & 1)
		return 1;
	if ((flags & 0x20) && title_count > 0)
		return 1;
	switch (type)
	{
	case 1:
	case 4:
	case 5:
	case 6:
	case 7:
		break;
	case 2:
		return 1;
	default:
		if (data_484824)
			return 1;
		break;
	case 3:
		if (flags & 4)
			return 1;
		break;
	}
	return data_484820;
}

__forceinline void c_client::release_context(s_pending *pending)
{
	if (pending->context != 0)
	{
		if (pending->context->file_count > 0)
		{
			s_file *file = &pending->context->files[pending->context->file_count - 1];
			if (file->task != 0)
			{
				function_3b0670(file->task);
				file->task = 0;
			}
		}
		pending->context->pending = 0;
		if (pending->context->flags & 0x200000)
			function_3a89dd(pending->context);
		pending->context = 0;
	}
}

void c_client::function_3a936e(s_pending *pending)
{
	release_context(pending);
	if (pending->request_open)
	{
		function_3c1f83(&pending->request);
		pending->request_open = 0;
	}
	if (pending->pool != 0)
		function_3c210d(pending);
	else
		function_3c20d2(pending, 0x91);
}

long c_client::function_3a9881(s_message *message)
{
	if (message->number == 0 || (message->number & 0x80000000))
		return 0;
	if (message->flags & 0x40)
	{
		if ((message->flags & 0x80) || message->team == 0)
			return 0;
	}
	else if ((message->flags & 0x80) && message->team == 0)
		return 0;
	message->flags &= ~0x200000;
	switch (message->type)
	{
	case 4:
		if (!(message->flags & 0x40))
			return 0;
		break;
	case 5:
	case 6:
		if (!(message->flags & 0x80))
			return 0;
		break;
	}
	if (message->size != 0 && (message->size < 4 || message->size > 0x1000))
		return 0;
	return 1;
}

void c_client::function_3a9c60(long user, s_message *message)
{
	for (dword i = 0; i < 8; i++)
	{
		add_callback add = listeners[i].add;
		if (add != 0 && (listeners[i].user == -1 || listeners[i].user == user))
			(this->*add)(listeners[i].object, user, 1, message);
	}
}

void c_client::function_3a9c9f(long user, s_message *message, s_pending *pending)
{
	s_message_list *list = states[user].messages;
	s_message *entry = list->messages;
	word i;
	for (i = 0; i < list->count; entry++, i++)
	{
		if (entry->number == message->number)
		{
			entry->flags = message->flags;
			break;
		}
	}
	if (i < list->count)
	{
		long tell = (long)pending->pool;
		if (entry->flags & 0x200000)
		{
			entry->flags &= ~0x200000;
			list->new_count--;
			tell = 1;
		}
		if (tell)
		{
			for (dword j = 0; j < 8; j++)
				if ((listeners[j].user == -1 || listeners[j].user == user) && listeners[j].changed != 0)
					(this->*listeners[j].changed)(listeners[j].object, user, entry, pending);
			flags.function_3bbaa8(user, entry);
		}
	}
}

long c_client::function_3a9e39(s_message *message, long *listed)
{
	*listed = 0;
	if (message->title_id == title_id)
		return 1;
	for (dword i = 0; i < title_count; i++)
	{
		if (titles[i] == message->title_id)
		{
			*listed = 1;
			return 1;
		}
	}
	dword flags = 0;
	if (message->flags & 0x800000)
		flags = 4;
	return function_3a924f(message->type, flags);
}

HRESULT c_client::function_3a9f0c(s_pending *pending)
{
	HRESULT result;
	switch (pending->state)
	{
	case 1:
		result = function_3b065b(&pending->request);
		if (result == 0)
			break;
		if (SUCCEEDED(result))
		{
			s_message_reply *data;
			dword size;
			qword start, end;
			dword status;
			result = function_3b9d63(&pending->request, &data, &size, &start, &end, &status, 0);
			if (SUCCEEDED(result))
			{
				s_message_reply *reply;
				if (data != 0 && status == 200 && size >= 0x58 && (reply = data)->type == 0x68)
				{
					result = reply->result;
					if (SUCCEEDED(result))
					{
						s_message *message = &reply->message;
						if (!function_3a9881(message))
							goto bad;
						if (reply->message.size > 0)
						{
							if (!function_3a98e8(size - 0x58, &reply->attributes, message, &pending->total))
								goto bad;
						}
						else
							pending->total = 0;
						function_3a9c9f(pending->user, message, pending);
						result = 0x1500f0;
					}
				}
				else
bad:
					result = 0x8015000a;
			}
		}
		pending->request.result = result;
		pending->state = 2;
		break;
	case 2:
		result = pending->request.result;
		break;
	}
	return result;
}

long c_client::function_3aa003(long user, s_message *message)
{
	long handled = 0;
	qword now;
	long listed;
	function_3303f3(&now);
	if (function_3a851f(message, &now))
		return 0;
	s_message_list *list = states[user].messages;
	s_message *first = list->messages;
	s_message *entry = first;
	word left = list->count;
	while (left > 0)
	{
		left--;
		if (function_3a851f(entry, &now))
		{
			if (function_3a9e39(entry, &listed))
				function_3a9c60(user, entry);
			memcpy(entry, entry + 1, left * sizeof(s_message));
			list->count--;
		}
		else
		{
			if (entry->number == message->number)
			{
				entry->flags = message->flags;
				return 0;
			}
			entry++;
		}
	}
	if (list->count == 125)
	{
		list->count = 124;
		if (function_3a9e39(&list->messages[124], &listed))
			function_3a9c60(user, &list->messages[124]);
	}
	memmove(first + 1, first, list->count * sizeof(s_message));
	*first = *message;
	list->count++;
	if (function_3a9e39(first, &listed))
	{
		for (dword i = 0; i < 8; i++)
		{
			add_callback add = listeners[i].add;
			if (add != 0 && (listeners[i].user == -1 || listeners[i].user == user))
			{
				void *object = listeners[i].object;
				if ((this->*add)(object, user, 0, first))
					handled = 1;
			}
		}
		function_3aeb54(user, first);
		if (!handled)
			flags.function_3bbaa8(user, first);
	}
	return handled;
}

long c_client::function_3a98e8(dword size, s_attributes *attributes, s_message *message, qword *total)
{
	long has_c1 = 0;
	long has_c2 = 0;
	long has_c3 = 0;
	long has_c4 = 0;
	long has_c5 = 0;
	long has_81_of_3 = 0;
	long has_81_of_7 = 0;
	if (size < message->size)
		return 0;
	if (size > message->size)
		size = message->size;
	dword left = size - 4;
	if (left < attributes->count * sizeof(s_attribute))
		return 0;
	if (attributes->used != message->size - 4 - attributes->count * sizeof(s_attribute))
		return 0;
	*total = 0;
	left -= attributes->count * sizeof(s_attribute);
	byte *data = (byte *)&attributes->items[attributes->count];
	for (word i = 0; i < attributes->count; i++)
	{
		s_attribute *attribute = &attributes->items[i].attribute;
		word key = attributes->items[i].key;
		if (!function_3a8574(message->type, key))
			return 0;
		dword length;
		switch ((byte)(key >> 8))
		{
		case 1:
		case 2:
		case 3:
			length = 0;
			break;
		case 4:
		case 11:
			length = 4;
			break;
		case 6:
		{
			if (attribute->offset + 2 > left)
				return 0;
			byte *text = data + attribute->offset;
			word text_length = *(word *)text;
			if (text_length == 0)
				return 0;
			if (text_length + attribute->offset + 2 > left)
				return 0;
			if (text[text_length + 1] != 0)
				return 0;
			length = 0;
			break;
		}
		case 5:
		case 7:
			length = 8;
			break;
		case 8:
		{
			if (attribute->offset + 2 > left)
				return 0;
			byte *blob = data + attribute->offset;
			if (*(word *)blob == 0)
				return 0;
			length = *(word *)blob + 2;
			break;
		}
		case 9:
		{
			if (attribute->offset + 0xc > left)
				return 0;
			s_file_info *info = (s_file_info *)(data + attribute->offset);
			if (info->size == 0)
				return 0;
			if (info->name_length <= 1)
				return 0;
			if (info->name_length + attribute->offset + 0xc > left)
				return 0;
			const char *name = info->name;
			dword j;
			for (j = 0; j < info->name_length - 1; j++)
				if (name[j] == 0)
					break;
			if (j != info->name_length - 1)
				return 0;
			if (name[j] != 0)
				return 0;
			if (key == 0x9c1 && (info->flags & 2))
				return 0;
			*total += info->size;
			length = 0;
			break;
		}
		case 10:
			if (*(byte *)&attribute->offset > 1)
				return 0;
			length = 0;
			break;
		default:
			return 0;
		}
		if (length > 0 && attribute->offset + length > left)
			return 0;
		if (attribute->id == 0xc1)
		{
			if (attribute->type != 9 || has_c1)
				return 0;
			has_c1 = 1;
		}
		else if (attribute->id == 0xc2)
		{
			if (attribute->type != 3 || has_c2)
				return 0;
			has_c2 = 1;
		}
		else if (attribute->id == 0xc3)
		{
			if (attribute->type != 4 || has_c3)
				return 0;
			has_c3 = 1;
			if (*(dword *)(data + attribute->offset) == 0)
				return 0;
		}
		else if (attribute->id == 0xc4)
		{
			if (attribute->type != 6 || has_c4)
				return 0;
			has_c4 = 1;
		}
		else if (attribute->id == 0xc5)
		{
			if (attribute->type != 4 || has_c5)
				return 0;
			has_c5 = 1;
		}
		if (message->type == 3 && attribute->id == 0x81)
		{
			if (attribute->type != 5 || has_81_of_3)
				return 0;
			has_81_of_3 = 1;
		}
		if (message->type == 7 && attribute->id == 0x81)
		{
			if (attribute->type != 11 || has_81_of_7)
				return 0;
			has_81_of_7 = 1;
		}
	}
	if (message->flags & 4)
	{
		if (!has_c1 || !has_c2 || !has_c3)
			return 0;
	}
	else if (has_c1 || has_c2 || has_c3)
		return 0;
	if (message->flags & 8)
	{
		if (!has_c4 || !has_c5)
			return 0;
	}
	else if (has_c4 || has_c5)
		return 0;
	switch (message->type)
	{
	case 3:
		if (!has_81_of_3)
			return 0;
		break;
	case 7:
		if (!has_81_of_7)
			return 0;
		break;
	}
	return 1;
}

HRESULT c_client::function_3a9299(void *pool, dword info_size, dword body_size, dword reply_size, long user, pending_callback run, pending_cleanup cleanup, void *event, s_pending **pending, void **info, void **body, void **reply)
{
	*pending = (s_pending *)(pool != 0 ? function_3c20e5(info_size + body_size + reply_size + 0x17c, 0x91) : function_3c209b(info_size + body_size + reply_size + 0x17c, 0x91));
	if (*pending == 0)
		return 0x8007000e;
	(*pending)->pool = pool;
	function_3b064a(*pending);
	(*pending)->run = run;
	(*pending)->cleanup = cleanup;
	(*pending)->event = event;
	(*pending)->state = 2;
	(*pending)->user = user;
	(*pending)->next = 0;
	memset(&(*pending)->request, 0, sizeof(s_request));
	(*pending)->request_open = 0;
	(*pending)->context = 0;
	(*pending)->total = 0;
	*info = (*pending)->data;
	*body = (byte *)*info + info_size;
	*reply = (byte *)*body + body_size;
	return 0;
}

HRESULT c_client::function_3a9e99(void *pool, dword type, dword body_size, dword reply_size, long user, pending_callback run, void *event, s_pending **pending, s_body **body, void **reply)
{
	void *info;
	HRESULT result = function_3a9299(pool, 0, body_size, reply_size, user, run, &c_client::function_3a936e, event, pending, (void **)body, &info, reply);
	if (SUCCEEDED(result))
	{
		(*body)->type = type;
		(*body)->size = body_size - 0x20;
		(*body)->sequence = sequence++;
		function_3cfd65((*body)->address, 0);
	}
	return result;
}

void c_client::function_3aa1a9(s_context *context, s_user_id user, qword *total)
{
	*total = 0;
	if (context->file_count > 0)
	{
		s_guid guid;
		function_3cd0c0(&guid, sizeof(guid));
		s_file *file = context->files;
		for (word i = 0; i < context->file_count; file++, i++)
		{
			s_attribute *attribute = &context->attributes.items[file->index].attribute;
			s_file_info *info = (s_file_info *)(context->data + attribute->offset);
			function_3c1133(info->name, 0x44, "//msg.%02x/u:%016I64x/%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x_%02x",
				(byte)(user.flags >> 8), user.id, guid.a, guid.b, guid.c, guid.d[0], guid.d[1], guid.d[2], guid.d[3],
				guid.d[4], guid.d[5], guid.d[6], guid.d[7], attribute->id);
			*total += info->size;
		}
	}
}

HRESULT c_client::function_3aa282(long user, s_summary *out, dword *count)
{
	if (this == 0)
		return 0x80150005;
	HRESULT result = 0;
	dword written = 0;
	qword now;
	long listed;
	if (states[user].flags & 0x80)
		result = 0x155a01;
	function_3303f3(&now);
	s_message *message = states[user].messages->messages;
	word left = states[user].messages->count;
	s_summary *next = out;
	while (left > 0)
	{
		left--;
		if (function_3a851f(message, &now))
		{
			if (function_3a9e39(message, &listed))
				function_3a9c60(user, message);
			memcpy(message, message + 1, left * sizeof(s_message));
			states[user].messages->count--;
		}
		else
		{
			if (function_3a9e39(message, &listed))
			{
				function_3a8453(message, next, listed);
				written++;
				next++;
			}
			message++;
		}
	}
	memset(next, 0, (125 - written) * sizeof(s_summary));
	*count = written;
	return result;
}

HRESULT c_client::function_3aa39b(long user, long number, long block)
{
	if (this == 0)
		return 0x80150005;
	HRESULT result = 0x80155a01;
	s_pending *pending = 0;
	s_message *message = states[user].messages->messages;
	for (word i = 0; i < states[user].messages->count; message++, i++)
	{
		if (message->number == number)
		{
			if (visible(message))
			{
				s_body *body;
				void *reply;
				result = function_3a9e99(0, 0x10, 0x30, 0x100, user, &c_client::function_3a9407, logon->event, &pending, &body, &reply);
				if (SUCCEEDED(result))
				{
					body->key = states[user].key;
					body->number = number;
					body->field_2c = 0;
					if (block && message->id != 0)
						body->field_2c |= 1;
					if (states[user].messages->task == 0)
					{
						result = function_3ba40f(0x12, 0, "/xpnfront/xmessaging.srf", reply, 0x100, 0, 0, body, 0x30, 30000, pending->event, &pending->request, 0, 0);
						if (FAILED(result))
							goto done;
						pending->request_open = 1;
						pending->state = 1;
						states[user].messages->task = pending;
					}
					else
					{
						pending->next = states[user].messages->first;
						states[user].messages->first = pending;
					}
					pending = 0;
					function_3a9c60(user, message);
					states[user].messages->count--;
					if (i < states[user].messages->count)
						memmove(message, message + 1, (states[user].messages->count - i) * sizeof(s_message));
				}
done:
				if (pending != 0)
					function_3a936e(pending);
			}
			break;
		}
	}
	return result;
}

HRESULT c_client::function_3aa54d(long user, s_context *context, dword count, const s_user_id *to, void *event, s_pending **out)
{
	if (this == 0)
		return 0x80150005;
	HRESULT result;
	s_pending *pending = 0;
	s_send_body *body;
	void *reply;
	word header, attributes_size;
	*out = 0;
	if (context->attributes.count > 0)
	{
		header = context->attributes.count * sizeof(s_attribute) + 4;
		attributes_size = header + context->attributes.used;
	}
	else
	{
		header = 0;
		attributes_size = 0;
	}
	dword body_size = attributes_size + count * 8 + 0x4e;
	dword reply_size = count * 12 + 0x126;
	result = function_3a9e99(0, 0x11, body_size, reply_size, user, &c_client::function_3a94b5, event, &pending, (s_body **)&body, &reply);
	if (SUCCEEDED(result))
	{
		qword total;
		function_3aa1a9(context, users[user].id, &total);
		pending->total = total + body_size;
		body->key = states[user].key;
		body->id = context->id;
		body->flags = context->flags;
		body->title_id = field_1858;
		body->minutes = context->minutes;
		body->attributes_size = attributes_size;
		body->user_count = (word)count;
		body->kind = context->kind;
		memset(body->name, 0, sizeof(body->name));
		s_user *me = function_3a0f6c();
		strncpy(body->name, me[user].name, sizeof(body->name));
		qword *ids = body->users;
		const s_user_id *next = to;
		for (dword i = 0; i < count; i++)
			*ids++ = (next++)->id;
		if (context->attributes.count > 0)
		{
			memcpy(ids, &context->attributes, header);
			memcpy((byte *)ids + header, context->data, context->attributes.used);
		}
		if (context->file_count > 0)
		{
			wchar name[0x100];
			qword time;
			s_file *file = &context->files[context->file_count - 1];
			s_file_info *info = (s_file_info *)(context->data + context->attributes.items[file->index].attribute.offset);
			MultiByteToWideChar(0, 0, info->name, -1, name, 0x100);
			function_3a84d8(context->minutes, &time);
			if (info->size == 0)
				result = function_3aca10(2, user, name, time, file->path, 0, event, &file->task);
			else
				result = function_3acd01(2, user, name, time, file->data, info->size, 0, event, &file->task);
			if (FAILED(result))
				goto done;
			pending->state = 0;
		}
		else
		{
			result = function_3ba40f(0x12, 1, "/xpnfront/xmessaging.srf", reply, reply_size, 0, 0, body, body_size, 30000, pending->event, &pending->request, 0, 0);
			if (FAILED(result))
				goto done;
			pending->request_open = 1;
			pending->state = 1;
		}
		pending->context = context;
		context->pending = pending;
		*out = pending;
		pending = 0;
	}
done:
	if (pending != 0)
		function_3a936e(pending);
	return result;
}

HRESULT c_client::function_3aa83a(dword field_0, dword field_4, const char *url, dword info_size, dword body_size, dword reply_size, long user, s_context *context, pending_callback run, pending_cleanup cleanup, void *event, s_pending **out, void **info, void **body)
{
	qword total = 0;
	s_context *used;
	if (context != 0)
		used = context;
	s_pending *pending;
	s_post *post;
	void *reply;
	HRESULT result = function_3a9299(0, info_size + sizeof(s_post) - 4, body_size, reply_size, user, run, cleanup, event, &pending, (void **)&post, body, &reply);
	if (SUCCEEDED(result))
	{
		if (context != 0)
		{
			used->pending = pending;
			pending->context = used;
			function_3aa1a9(used, users[pending->user].id, &total);
		}
		pending->total = body_size + total;
		post->field_0 = field_0;
		post->field_4 = field_4;
		strcpy(post->url, url);
		post->info_size = info_size;
		post->body_size = body_size;
		post->reply_size = reply_size;
		*out = pending;
		*info = post->data;
	}
	return result;
}

HRESULT c_client::function_3aa93a(void *pool, long user, long number, word size, dword set, dword clear, void *event, s_pending **out)
{
	*out = 0;
	s_pending *pending = 0;
	s_body *body;
	void *reply;
	dword reply_size = size + 0x158;
	HRESULT result = function_3a9e99(pool, 0xf, 0x34, reply_size, user, &c_client::function_3a9f0c, event, &pending, &body, &reply);
	if (SUCCEEDED(result))
	{
		body->key = states[user].key;
		body->number = number;
		body->field_2c = set;
		body->field_30 = clear;
		result = function_3ba40f(0x12, 2, "/xpnfront/xmessaging.srf", reply, reply_size, 0, 0, body, 0x34, 30000, pending->event, &pending->request, 0, 0);
		if (SUCCEEDED(result))
		{
			pending->request_open = 1;
			pending->state = 1;
			*out = pending;
			pending = 0;
		}
	}
	if (pending != 0)
		function_3a936e(pending);
	return result;
}

HRESULT c_client::function_3aaa12(s_pending *pending)
{
	HRESULT result;
	switch (pending->state)
	{
	case 1:
		result = function_3b065b(&pending->request);
		if (result == 0)
			break;
		if (SUCCEEDED(result))
		{
			s_list_reply *data;
			dword size;
			qword start, end;
			dword status;
			result = function_3b9d63(&pending->request, &data, &size, &start, &end, &status, 0);
			if (SUCCEEDED(result))
			{
				s_list_reply *reply;
				if (data != 0 && status == 200 && size >= 0x26 && (reply = data)->type == 0x66)
				{
					result = reply->result;
					if (SUCCEEDED(result))
					{
						long known[125], added[125];
						qword now;
	long listed;
						word *count = &reply->count;
						if (size < *count * sizeof(s_message) + 0x26)
							goto bad;
						memset(known, 0, sizeof(known));
						memset(added, 0, sizeof(added));
						function_3303f3(&now);
						s_message_list *list = states[pending->user].messages;
						s_message *messages = reply->messages;
						s_message *message = messages;
						s_message *entry;
						word i, j;
						for (i = 0; i < *count; message++, i++)
						{
							if (!function_3a9881(message))
								goto bad;
							if (!function_3a851f(message, &now))
							{
								entry = list->messages;
								for (j = 0; j < list->count; entry++, j++)
								{
									if (entry->number == message->number)
									{
										known[j] = 1;
										break;
									}
								}
								if (j >= list->count)
								{
									added[i] = 1;
									for (dword k = 0; k < list->wanted_count; k++)
									{
										if (list->wanted[k] == message->number)
										{
											list->wanted_count--;
											if (k < list->wanted_count)
												memmove(&list->wanted[k], &list->wanted[k + 1], (list->wanted_count - k) * sizeof(long));
											break;
										}
									}
								}
							}
						}
						entry = list->messages;
						for (i = 0; i < list->count; entry++, i++)
						{
							if (!known[i])
							{
								if (entry->flags & 0x200000)
								{
									entry->flags &= ~0x200000;
									list->new_count--;
								}
								if (function_3a9e39(entry, &listed))
									function_3a9c60(pending->user, entry);
							}
						}
						long first = 0;
						list->count = 0;
						list->new_count = 0;
						memset(list->messages, 0, sizeof(list->messages));
						word first_size;
						message = messages;
						entry = list->messages;
						for (i = 0; i < *count; message++, i++)
						{
							if (!function_3a851f(message, &now))
							{
								*entry = *message;
								if (added[i] && function_3a9e39(entry, &listed))
								{
									long untold = 1;
									for (dword k = 0; k < 8; k++)
									{
										add_callback add = listeners[k].add;
										if (add != 0 && (listeners[k].user == -1 || listeners[k].user == pending->user))
										{
											void *object = listeners[k].object;
											if ((this->*add)(object, pending->user, 0, entry))
											{
												if (first == 0)
												{
													first = entry->number;
													first_size = entry->size;
												}
												else if (first != entry->number && !(entry->flags & 0x200000))
												{
													entry->flags |= 0x200000;
													list->new_count++;
												}
												untold = 0;
											}
										}
									}
									function_3aeb54(pending->user, entry);
									if (untold)
										flags.function_3bbaa8(pending->user, entry);
								}
								entry++;
								list->count++;
								if (list->count >= 125)
									break;
							}
						}
						if (first != 0)
						{
							function_3c1f83(&pending->request);
							memset(&pending->request, 0, sizeof(pending->request));
							pending->request_open = 0;
							pending->run = &c_client::function_3a9f0c;
							s_body *body = &pending->body;
							body->type = 0xf;
							body->size = 0x14;
							body->sequence = sequence++;
							function_3cfd65(body->address, 0);
							body->key = states[pending->user].key;
							body->number = first;
							body->field_2c = 0;
							body->field_30 = 0;
							void *const &answer = body->reply;
							result = function_3ba40f(0x12, 2, "/xpnfront/xmessaging.srf", answer, first_size + 0x158, 0, 0, body, 0x34, 30000, pending->event, &pending->request, 0, 0);
							if (SUCCEEDED(result))
							{
								pending->request_open = 1;
								result = 0;
								break;
							}
						}
						else
							result = 0x1500f0;
					}
				}
				else
bad:
					result = 0x8015000a;
			}
		}
		pending->request.result = result;
		pending->state = 2;
		break;
	case 2:
		result = pending->request.result;
		break;
	}
	return result;
}

HRESULT c_client::function_3aae77(s_pending *pending)
{
	HRESULT result;
	switch (pending->state)
	{
	case 1:
		result = function_3b065b(&pending->request);
		if (result == 0)
			break;
		if (SUCCEEDED(result))
		{
			s_message_reply *data;
			dword size;
			qword start, end;
			dword status;
			result = function_3b9d63(&pending->request, &data, &size, &start, &end, &status, 0);
			if (SUCCEEDED(result))
			{
				s_message_reply *reply;
				if (data != 0 && status == 200 && size >= 0x58 && (reply = data)->type == 0x67)
				{
					result = reply->result;
					if (SUCCEEDED(result))
					{
						s_message *message = &reply->message;
						if (!function_3a9881(message))
							goto bad;
						if (function_3aa003(pending->user, message))
						{
							long number = reply->message.number;
							word message_size = reply->message.size;
							function_3c1f83(&pending->request);
							memset(&pending->request, 0, sizeof(pending->request));
							pending->request_open = 0;
							pending->run = &c_client::function_3a9f0c;
							s_body *body = &pending->body;
							body->type = 0xf;
							body->size = 0x14;
							body->sequence = sequence++;
							function_3cfd65(body->address, 0);
							body->key = states[pending->user].key;
							body->number = number;
							body->field_2c = 0;
							body->field_30 = 0;
							void *const &answer = body->reply;
							result = function_3ba40f(0x12, 2, "/xpnfront/xmessaging.srf", answer, message_size + 0x158, 0, 0, body, 0x34, 30000, pending->event, &pending->request, 0, 0);
							if (SUCCEEDED(result))
							{
								pending->request_open = 1;
								result = 0;
								break;
							}
						}
						else
							result = 0x1500f0;
					}
				}
				else
bad:
					result = 0x8015000a;
			}
		}
		pending->request.result = result;
		pending->state = 2;
		break;
	case 2:
		result = pending->request.result;
		break;
	}
	return result;
}

long c_client::function_3ab026(s_pending *pending, long user, long number)
{
	if (pending->run != &c_client::function_3aae77)
		return 0;
	return pending->body.number == number;
}

HRESULT __stdcall function_3ab04a(long user, s_summary *out, dword *count)
{
	return data_48480c->function_3aa282(user, out, count);
}

HRESULT __stdcall function_3ab055(long user, long number, long block)
{
	return data_48480c->function_3aa39b(user, number, block);
}

HRESULT __stdcall function_3ab060(long user, s_context *context, dword count, const s_user_id *users, void *event, s_pending **out)
{
	return data_48480c->function_3aa54d(user, context, count, users, event, out);
}

HRESULT c_client::function_3ab06f(long user, long number, dword set, dword clear, void *event, s_pending **out)
{
	if (this == 0)
		return 0x80150005;
	*out = 0;
	s_message *message = states[user].messages->messages;
	for (word i = 0; i < states[user].messages->count; message++, i++)
	{
		if (message->number == number)
		{
			long listed;
			if (!function_3a9e39(message, &listed))
				break;
			if (message->size == 0)
				return 0x80155a05;
			HRESULT result = function_3aa93a(0, user, message->number, message->size, set, clear, event, out);
			if (SUCCEEDED(result))
				message->flags = (message->flags | set) & ~clear;
			return result;
		}
	}
	return 0x80155a01;
}

HRESULT c_client::function_3ab112(long user, void *event, s_pending **out)
{
	*out = 0;
	s_pending *pending = 0;
	s_body *body;
	void *reply;
	HRESULT result = function_3a9e99((void *)1, 0xd, 0x34, 0x1a8a, user, &c_client::function_3aaa12, event, &pending, &body, &reply);
	if (SUCCEEDED(result))
	{
		body->size = 8;
		body->key = states[user].key;
		result = function_3ba40f(0x12, 0, "/xpnfront/xmessaging.srf", reply, 0x1a8a, 0, 0, body, 0x28, 30000, pending->event, &pending->request, 0, 0);
		if (SUCCEEDED(result))
		{
			pending->request_open = 1;
			pending->state = 1;
			*out = pending;
			pending = 0;
		}
	}
	if (pending != 0)
		function_3a936e(pending);
	return result;
}

HRESULT c_client::function_3ab1d9(long user, long number, void *event, s_pending **out)
{
	*out = 0;
	s_pending *pending = 0;
	s_body *body;
	void *reply;
	HRESULT result = function_3a9e99((void *)1, 0xe, 0x34, 0x1158, user, &c_client::function_3aae77, event, &pending, &body, &reply);
	if (SUCCEEDED(result))
	{
		body->size = 12;
		body->key = states[user].key;
		body->number = number;
		result = function_3ba40f(0x12, 0, "/xpnfront/xmessaging.srf", reply, 0x1158, 0, 0, body, 0x2c, 30000, pending->event, &pending->request, 0, 0);
		if (SUCCEEDED(result))
		{
			pending->request_open = 1;
			pending->state = 1;
			*out = pending;
			pending = 0;
		}
	}
	if (pending != 0)
		function_3a936e(pending);
	return result;
}

HRESULT __stdcall function_3ab2a6(long user, long number, dword set, dword clear, void *event, s_pending **out)
{
	return data_48480c->function_3ab06f(user, number, set, clear, event, out);
}

void c_client::function_3ab2b5(s_logon_task *task)
{
	long silent = 0;
	long any = 0;
	long busy = 0;
	dword i, j, k;
	if (field_157c)
	{
		for (i = 0; i < 8; i++)
			if (listeners[i].add != 0)
				break;
		if (i >= 8)
			silent = 1;
	}
	for (i = 0; i < 4; i++)
	{
		s_message_list *list = states[i].messages;
		if (list != 0)
		{
			any = 1;
			if (list->task != 0)
			{
				if (function_3b065b(list->task) != 0)
				{
					function_3b0670(list->task);
					list->task = 0;
					while (list->first != 0)
					{
						s_pending *pending = list->first;
						list->first = pending->next;
						byte *body = pending->data;
						void *const &answer = body + 0x30;
						HRESULT result = function_3ba40f(0x12, 0, "/xpnfront/xmessaging.srf", answer, 0x100, 0, 0, body, 0x30, 30000, pending->event, &pending->request, 0, 0);
						if (FAILED(result))
						{
							function_3a936e(pending);
							states[i].flags |= 0x40;
						}
						else
						{
							pending->request_open = 1;
							pending->state = 1;
							list->task = pending;
							busy = 1;
							break;
						}
					}
				}
				else
					busy = 1;
			}
			s_numbers added, removed;
			memset(&added, 0, sizeof(added));
			memset(&removed, 0, sizeof(removed));
			if (flags.function_3bbd14(i, silent, &added, &removed))
			{
				if (added.count <= 3 && removed.count <= 3)
				{
					for (j = 0; j < removed.count; j++)
					{
						word index;
						word count = list->count;
						s_message *message = list->messages;
						for (index = 0; index < count; message++, index++)
						{
							if (message->number == removed.numbers[j])
							{
								long listed;
								if (function_3a9e39(message, &listed))
									function_3a9c60(i, message);
								list->count--;
								if (index < list->count)
									memmove(message, message + 1, (list->count - index) * sizeof(s_message));
								break;
							}
						}
						if (index >= count)
						{
							if (list->task != 0 && function_3ab026(list->task, i, removed.numbers[j]))
							{
								states[i].flags |= 0x40;
								added.count = 0;
								break;
							}
							for (k = 0; k < list->wanted_count; k++)
							{
								if (list->wanted[k] == removed.numbers[j])
								{
									states[i].flags |= 0x40;
									added.count = 0;
									break;
								}
							}
							if (index < list->wanted_count)
								break;
						}
					}
					if (added.count > 0)
					{
						if (list->wanted_count + added.count <= 4)
						{
							for (dword n = 0; n < added.count; n++)
							{
								for (k = 0; k < removed.count; k++)
								{
									if (removed.numbers[k] == added.numbers[n])
									{
										states[i].flags |= 0x40;
										break;
									}
								}
								if (k < removed.count)
									break;
								list->wanted[list->wanted_count] = added.numbers[n];
								list->wanted_count++;
							}
						}
						else
							states[i].flags |= 0x40;
					}
				}
				else
					states[i].flags |= 0x40;
			}
		}
	}
	if (any && !busy && !silent)
	{
		if (FAILED(function_3a38b7(0x12, 0)))
		{
			for (i = 0; i < 4; i++)
			{
				if (states[i].messages != 0)
				{
					states[i].flags &= ~0x80;
					flags.users[i].field_0 = 0;
				}
			}
		}
		else
		{
			for (i = 0; i < 4; i++)
			{
				s_message_list *list = states[i].messages;
				if (list != 0)
				{
					if (states[i].flags & 0x40)
					{
						states[i].flags &= ~0x40;
						list->wanted_count = 0;
						if (function_3ab112(i, task->event, &list->task) == 0)
							return;
					}
					if (list->new_count > 0)
					{
						s_message *message = list->messages;
						for (word index = 0; index < list->count; message++, index++)
						{
							if (message->flags & 0x200000)
							{
								message->flags &= ~0x200000;
								list->new_count--;
								if (function_3aa93a((void *)1, i, message->number, message->size, 0, 0, task->event, &list->task) == 0)
									return;
							}
						}
					}
					if (states[i].flags & 0x80)
					{
						states[i].flags &= ~0x80;
						flags.users[i].field_0 = 0;
					}
					if (list->wanted_count > 0)
					{
						long number = list->wanted[0];
						list->wanted_count--;
						if (list->wanted_count > 0)
							memmove(&list->wanted[0], &list->wanted[1], list->wanted_count * sizeof(long));
						if (function_3ab1d9(i, number, task->event, &list->task) == 0)
							return;
					}
				}
			}
		}
	}
}
#pragma pack(pop)
