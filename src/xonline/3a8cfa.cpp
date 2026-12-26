// Online library: messages between users. Reading back an attribute that is to be sent, the listeners told about new and
// removed messages, the send task (uploads the attached files first), the checks of a received message, the message list.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

typedef unsigned short wchar;

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memmove(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	unsigned int strlen(const char *);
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

struct s_context                  // the attributes to send
{
	dword field_0;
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

struct s_send_reply
{
	dword type;
	byte unknown_04[0x20 - 4];
	HRESULT result;               // 0x20
	word count;                   // 0x24
	struct { qword id; HRESULT result; } users[1];   // 0x26
};

struct s_send_body
{
	byte unknown_00[0x3a];
	word attributes_size;         // 0x3a
	word user_count;              // 0x3c
	byte unknown_3e[0x4e - 0x3e];
	qword users[1];               // 0x4e, then the attributes
};
#pragma pack(pop)

#pragma pack(push, 4)
struct s_message_list
{
	byte unknown_00[0x20];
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

struct __single_inheritance c_client;
struct s_pending;
struct s_user_id;
typedef HRESULT (c_client::*pending_callback)(s_pending *);
typedef void (c_client::*pending_cleanup)(s_pending *);
typedef HRESULT (c_client::*add_callback)(void *, long, long, s_message *);
typedef void (c_client::*message_callback)(void *, long, s_message *, s_pending *);

struct s_pending_info { HRESULT result; dword expected; dword time; };

struct s_post                     // the web request to make after the uploads
{
	dword field_0, field_4;
	char url[0x80];               // 0x8
	dword info_size;              // 0x88
	dword body_size;              // 0x8c
	dword reply_size;             // 0x90
	byte data[4];                 // 0x94
};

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
		byte data[4];
	};
};

struct s_body { dword type; dword size; dword sequence; byte address[0x14]; };

struct s_message_task { void *task; s_pending *first; void *handle; };

struct s_user_state               // 0x48 bytes
{
	byte unknown_00[0xc];
	dword flags;                  // 0xc
	byte unknown_10[0x38 - 0x10];
	s_message_list *messages;     // 0x38
	byte unknown_3c[0xc];
};

struct s_listener { add_callback add; message_callback changed; long user; void *object; };

struct c_flags { void function_3bbaa8(long user, s_message *message); };

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_08[0x13a8 - 8];
	s_user_state states[4];       // 0x13a8
	dword sequence;               // 0x14c8
	byte unknown_14cc[0x14fc - 0x14cc];
	s_listener listeners[8];      // 0x14fc
	byte unknown_157c[4];
	c_flags flags;                // 0x1580
	byte unknown_1581[0x185c - 0x1584];
	dword title_count;            // 0x185c
	dword titles[1];              // 0x1860

	HRESULT function_3a8cfa(s_context *context, word key, dword size, void *value, dword *value_size, dword *value_flags);
	void function_3a8ea5(long user, s_message **messages, dword *count);
	void function_3a8ec9(add_callback add, message_callback changed, dword user, void *object);
	void function_3a8fac(add_callback add, message_callback changed, dword user, void *object);
	HRESULT function_3a90cb(s_pending *pending);
	qword function_3a9010(s_context *context);
	word function_3a901d(s_context *context);
	void function_3a9033(s_pending *pending);
	word function_3a9044(s_context *context);
	void function_3a906b(s_pending *pending, dword size, byte *out);
	s_pending_info *function_3a91fc(s_pending *pending);
	long function_3a9208(s_pending *pending);
	HRESULT function_3a9212(s_pending *pending, dword **data, dword *size);
	HRESULT function_3a987c(const char *name, long user, s_context *context, dword count, const s_user_id *users);
	long function_3a9881(s_message *message);
	long function_3a98e8(dword size, s_attributes *attributes, s_message *message, qword *total);
	void function_3a9d57(s_pending *pending, long, long user);
	long function_3a924f(byte type, dword flags);
	HRESULT function_3a9299(void *pool, dword info_size, dword body_size, dword reply_size, long user, pending_callback run, pending_cleanup cleanup, void *event, s_pending **pending, void **info, void **body, void **reply);
	void function_3a936e(s_pending *pending);
	HRESULT function_3a9407(s_pending *pending);
	HRESULT function_3a94b5(s_pending *pending);
	void function_3a9c60(long user, s_message *message);
	void function_3a9c9f(long user, s_message *message, s_pending *pending);
	void function_3a9dd2(long user, s_message_task *task);
	void function_3a9e2f(s_pending *pending);
	HRESULT function_3a9e34(s_pending *pending);
	long function_3a9e39(s_message *message, long *listed);
	HRESULT function_3a9e99(void *pool, dword type, dword body_size, dword reply_size, long user, pending_callback run, void *event, s_pending **pending, s_body **body, void **reply);
	HRESULT function_3a9f0c(s_pending *pending);
	long function_3aa003(long user, s_message *message);
	void release_context(s_pending *pending);

	HRESULT function_3a85d4(void *query, word key, dword size, void *value, dword *value_size, dword *value_flags);
	HRESULT function_3a87b3(void *query, word key, void *buffer, dword size, dword, dword);
	HRESULT function_3a88c7(dword, dword, dword, dword);
	HRESULT function_3a88e3(byte kind, word limit, word capacity, qword id, dword flags, word minutes, s_context **out);
	HRESULT function_3a89dd(s_context *context);
	HRESULT function_3a8a17(s_context *context, word key, dword size, const void *value, dword flags);
	HRESULT function_3aca10(long, long user, const wchar *name, qword time, const char *path, dword flags, void *event, void **task);
	HRESULT function_3acd01(long, long user, const wchar *name, qword time, const void *data, dword size, dword flags, void *event, void **task);
	HRESULT function_3acec8(void *task, long, long, qword *size);
	void function_3aeb54(long user, s_message *message);
	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	void function_3b0670(void *task);
	HRESULT function_3b9d63(s_request *, void *data, dword *size, qword *, qword *, dword *status, long);
	HRESULT function_3ba40f(long, long, const char *url, void *reply, dword reply_size, long, long, void *request, dword request_size, dword timeout, void *event, s_request *, long, long);
	void function_3c1f83(s_request *);
	void *function_3c209b(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
	void *function_3c20e5(dword size, dword tag);
	void function_3c210d(void *);
	void function_3cf955(long user, void *);
	dword function_3cfd65(void *address, long);
};

extern c_client *data_48480c;
extern long data_484820, data_484824;

void __stdcall function_3303f3(qword *);
void __stdcall function_3a84d8(word minutes, qword *time);
long __stdcall function_3a851f(const s_message *message, const qword *now);
long __stdcall function_3a8574(byte kind, word attribute);

HRESULT c_client::function_3a8cfa(s_context *context, word key, dword size, void *value, dword *value_size, dword *value_flags)
{
	HRESULT result;
	if (this == 0)
		return 0x80150005;
	dword attached = 0;
	word count = context->attributes.count;
	s_attribute *attribute = &context->attributes.items[0].attribute;
	for (word i = 0; i < count; attribute++, i++)
	{
		if (attribute->id == (byte)key)
		{
			word type = attribute->type;
			if ((byte)type != (byte)(key >> 8))
			{
				result = 0x8015000c;
				goto done;
			}
			const void *source;
			dword length;
			long flag;
			switch ((byte)type)
			{
			case 1:
				length = 0;
				source = 0;
				break;
			case 2:
				length = 1;
				source = &attribute->offset;
				break;
			case 3:
				length = 2;
				source = &attribute->offset;
				break;
			case 4:
			case 11:
				length = 4;
				source = context->data + attribute->offset;
				break;
			case 6:
			{
				byte *text = context->data + attribute->offset;
				int written = MultiByteToWideChar(0xfde9, 0, (char *)text + 2, *(word *)text, (wchar *)value, size >> 1);
				if (written < 0)
				{
					result = 0x80004005;
					goto done;
				}
				source = 0;
				length = written;
				break;
			}
			case 5:
			case 7:
				length = 8;
				source = context->data + attribute->offset;
				break;
			case 8:
			{
				byte *blob = context->data + attribute->offset;
				length = *(word *)blob;
				source = blob + 2;
				break;
			}
			case 9:
			{
				s_file *file = context->files;
				for (word j = 0; j < context->file_count; file++, j++)
				{
					if (file->index == i)
					{
						s_file_info *info = (s_file_info *)(context->data + attribute->offset);
						length = info->size;
						if (length != 0)
							source = file->data;
						else
						{
							source = file->path;
							length = strlen(file->path) + 1;
						}
						attached = info->flags;
						break;
					}
				}
				break;
			}
			case 10:
				flag = *(byte *)&attribute->offset != 0;
				length = 4;
				source = &flag;
				break;
			default:
				source = 0;
				length = 0;
				break;
			}
			if (size >= length)
			{
				if (source != 0)
					memcpy(value, source, length);
				result = 0;
			}
			else
				result = 0x80150001;
			if (value_size != 0)
				*value_size = length;
			if (value_flags != 0)
				*value_flags = attached;
			goto done;
		}
	}
	result = 0x80155a03;
done:
	return result;
}

void c_client::function_3a8ea5(long user, s_message **messages, dword *count)
{
	s_message_list *list = states[user].messages;
	*messages = list->messages;
	*count = list->count;
}

void c_client::function_3a8ec9(add_callback add, message_callback changed, dword user, void *object)
{
	for (dword i = 0; i < 8; i++)
	{
		if (listeners[i].add == 0)
		{
			listeners[i].add = add;
			listeners[i].changed = changed;
			listeners[i].user = user;
			listeners[i].object = object;
			dword j;
			if (user == -1)
				j = 0;
			else
				j = user;
			for (; j < 4; j++)
			{
				s_message_list *list = states[j].messages;
				if (list != 0)
				{
					s_message *message = list->messages;
					for (word k = 0; k < list->count; message++, k++)
					{
						if ((this->*add)(object, j, 0, message) && !(message->flags & 0x200000))
						{
							message->flags |= 0x200000;
							list->new_count++;
						}
					}
				}
				if (user != -1)
					break;
			}
			break;
		}
	}
}

void c_client::function_3a8fac(add_callback add, message_callback changed, dword user, void *object)
{
	for (dword i = 0; i < 8; i++)
	{
		if (listeners[i].add == add && listeners[i].changed == changed && listeners[i].user == user && listeners[i].object == object)
		{
			listeners[i].add = 0;
			listeners[i].user = -1;
			listeners[i].changed = 0;
			listeners[i].object = 0;
			break;
		}
	}
}

qword c_client::function_3a9010(s_context *context)
{
	return context->id;
}

word c_client::function_3a901d(s_context *context)
{
	return context->limit - context->attributes.count;
}

// the task frees its attributes itself
void c_client::function_3a9033(s_pending *pending)
{
	pending->context->flags |= 0x200000;
}

word c_client::function_3a9044(s_context *context)
{
	word size;
	if (context->attributes.count > 0)
	{
		size = context->attributes.count * sizeof(s_attribute) + 4;
		size += context->attributes.used;
	}
	else
		size = 0;
	return size;
}

void c_client::function_3a906b(s_pending *pending, dword size, byte *out)
{
	s_context *context = pending->context;
	if (context->attributes.count > 0)
	{
		word header = context->attributes.count * sizeof(s_attribute) + 4;
		memcpy(out, &context->attributes, header);
		memcpy(out + header, context->data, context->attributes.used);
	}
}

HRESULT c_client::function_3a90cb(s_pending *pending)
{
	HRESULT result;
	s_context *context = pending->context;
	if (context != 0 && context->file_count > 0)
	{
		wchar name[0x100];
		qword time;
		s_file *file = &context->files[context->file_count - 1];
		s_file_info *info = (s_file_info *)(context->data + context->attributes.items[file->index].attribute.offset);
		MultiByteToWideChar(0, 0, info->name, -1, name, 0x100);
		function_3a84d8(context->minutes, &time);
		if (info->size == 0)
			result = function_3aca10(2, pending->user, name, time, file->path, 0, pending->event, &file->task);
		else
			result = function_3acd01(2, pending->user, name, time, file->data, info->size, 0, pending->event, &file->task);
		if (SUCCEEDED(result))
			pending->state = 0;
	}
	else
	{
		byte *body = pending->post.data + pending->post.info_size;
		byte *reply = body + pending->post.body_size;
		result = function_3ba40f(pending->post.field_0, pending->post.field_4, pending->post.url, reply, pending->post.reply_size, 0, 0, body, pending->post.body_size, 30000, pending->event, &pending->request, 0, 0);
		if (SUCCEEDED(result))
		{
			pending->request_open = 1;
			pending->state = 1;
		}
	}
	return result;
}

s_pending_info *c_client::function_3a91fc(s_pending *pending)
{
	return (s_pending_info *)pending->post.data;
}

long c_client::function_3a9208(s_pending *pending)
{
	return pending->user;
}

HRESULT c_client::function_3a9212(s_pending *pending, dword **data, dword *size)
{
	dword status;
	HRESULT result = function_3b9d63(&pending->request, data, size, 0, 0, &status, 0);
	if (SUCCEEDED(result) && (*data == 0 || status != 200))
		result = 0x8015000a;
	return result;
}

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
		pending->context->field_0 = 0;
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

HRESULT c_client::function_3a9407(s_pending *pending)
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
			dword *data;
			dword size;
			qword start, end;
			dword status;
			result = function_3b9d63(&pending->request, &data, &size, &start, &end, &status, 0);
			if (SUCCEEDED(result))
			{
				if (data != 0 && status == 200 && size >= 0x24 && *data == 0x69)
				{
					result = data[8];
					if (SUCCEEDED(result))
						result = 0x1500f0;
				}
				else
					result = 0x8015000a;
			}
		}
		pending->request.result = result;
		pending->state = 2;
		if (FAILED(result))
			states[pending->user].flags |= 0x40;
		break;
	case 2:
		result = pending->request.result;
		break;
	}
	return result;
}

HRESULT c_client::function_3a94b5(s_pending *pending)
{
	HRESULT result;
	dword size;
	s_send_reply *data;
	dword status;
	qword end, start;
	switch (pending->state)
	{
	case 1:
		result = function_3b065b(&pending->request);
		if (result == 0)
			goto done;
		if (FAILED(result))
			goto finished;
		result = function_3b9d63(&pending->request, &data, &size, &start, &end, &status, 0);
		if (FAILED(result))
			goto finished;
		if (data != 0 && status == 200)
		{
			if (pending->run != &c_client::function_3a94b5)
				goto finished;
			if (size >= 0x26 && data->type == 0x6a && size >= data->count * 12 + 0x26)
			{
				result = data->result;
				if (FAILED(result))
					goto finished;
				if (data->count >= 1)
				{
					word failed = 0;
					for (word i = 0; i < data->count; i++)
					{
						if (data->users[i].result & 0x80000000)
							failed++;
						else if (data->users[i].result == 0)
							goto bad;
					}
					if (failed > 0)
						result = 1;
					else
						result = 0x1500f0;
					goto finished;
				}
			}
		}
bad:
		result = 0x8015000a;
		goto finished;
	case 0:
		{
			s_file *file = &pending->context->files[pending->context->file_count - 1];
			result = function_3b065b(file->task);
			if (result != 0)
			{
				qword uploaded;
				s_attribute *attribute = &pending->context->attributes.items[file->index].attribute;
				s_file_info *info = (s_file_info *)(pending->context->data + attribute->offset);
				if (info->size == 0)
				{
					s_send_body *body;
					if (pending->run != &c_client::function_3a94b5)
						body = (s_send_body *)(pending->post.data + pending->post.info_size);
					else
						body = (s_send_body *)pending->data;
					s_attributes *attributes = (s_attributes *)&body->users[body->user_count];
					info = (s_file_info *)((byte *)&attributes->items[attributes->count] + attribute->offset);
					uploaded = 0;
					function_3acec8(file->task, 0, 0, &uploaded);
					info->size = (dword)uploaded;
					pending->total += uploaded;
				}
				else
					uploaded = info->size;
				function_3b0670(file->task);
				file->task = 0;
				if (FAILED(result))
					goto finished;
				pending->context->uploaded += uploaded;
				pending->context->file_count--;
				if (pending->context->file_count > 0)
				{
					qword time;
					wchar name[0x100];
					file--;
					info = (s_file_info *)(pending->context->data + pending->context->attributes.items[file->index].attribute.offset);
					MultiByteToWideChar(0, 0, info->name, -1, name, 0x100);
					function_3a84d8(pending->context->minutes, &time);
					if (info->size == 0)
						result = function_3aca10(2, pending->user, name, time, file->path, 0x40000000, pending->event, &file->task);
					else
						result = function_3acd01(2, pending->user, name, time, file->data, info->size, 0x40000000, pending->event, &file->task);
					if (FAILED(result))
						goto finished;
					goto sent;
				}
				{
					long field_0, field_4;
					const char *url;
					byte *body = pending->data;
					dword body_size, reply_size;
					byte *reply;
					if (pending->run == &c_client::function_3a94b5)
					{
						s_send_body *send = (s_send_body *)body;
						field_0 = 0x12;
						field_4 = 1;
						url = "/xpnfront/xmessaging.srf";
						body_size = send->attributes_size + send->user_count * 8 + 0x4e;
						reply = body + body_size;
						reply_size = send->user_count * 12 + 0x126;
					}
					else
					{
						s_post *post = (s_post *)body;
						field_0 = post->field_0;
						field_4 = post->field_4;
						url = post->url;
						body = post->data + post->info_size;
						body_size = post->body_size;
						reply_size = post->reply_size;
						reply = body + body_size;
					}
					result = function_3ba40f(field_0, field_4, url, reply, reply_size, 0, 0, body, body_size, 30000, pending->event, &pending->request, 0, 0);
					if (FAILED(result))
					{
finished:
						release_context(pending);
						pending->request.result = result;
						pending->state = 2;
						return result;
					}
					else
					{
						pending->request_open = 1;
						pending->state = 1;
sent:
						result = 0;
					}
				}
			}
			break;
		}
	case 2:
		result = pending->request.result;
		break;
	}
done:
	return result;
}

HRESULT c_client::function_3a987c(const char *name, long user, s_context *context, dword count, const s_user_id *users)
{
	return 0;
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

void c_client::function_3a9d57(s_pending *pending, long, long user)
{
	pending->user = user;
}

HRESULT __stdcall function_3a9d65(void *query, word key, dword size, void *value, dword *value_size, dword *value_flags)
{
	return data_48480c->function_3a85d4(query, key, size, value, value_size, value_flags);
}

HRESULT __stdcall function_3a9d74(void *query, word key, void *buffer, dword size, dword field_18, dword field_1c)
{
	return data_48480c->function_3a87b3(query, key, buffer, size, field_18, field_1c);
}

HRESULT __stdcall function_3a9d83(dword a, dword b, dword c, dword d)
{
	return data_48480c->function_3a88c7(a, b, c, d);
}

HRESULT __stdcall function_3a9d8e(byte kind, word limit, word capacity, qword id, dword flags, word minutes, s_context **out)
{
	return data_48480c->function_3a88e3(kind, limit, capacity, id, flags, minutes, out);
}

HRESULT __stdcall function_3a9db8(s_context *context)
{
	return data_48480c->function_3a89dd(context);
}

HRESULT __stdcall function_3a9dc3(s_context *context, word key, dword size, const void *value, dword flags)
{
	return data_48480c->function_3a8a17(context, key, size, value, flags);
}

void c_client::function_3a9dd2(long user, s_message_task *task)
{
	if (task->task != 0)
	{
		function_3b0670(task->task);
		task->task = 0;
	}
	while (task->first != 0)
	{
		s_pending *pending = task->first;
		task->first = pending->next;
		pending->next = 0;
		function_3a936e(pending);
	}
	if (task->handle != 0)
	{
		function_3cf955(user, task->handle);
		task->handle = 0;
	}
	function_3c20d2(task, 0x8092);
}

void c_client::function_3a9e2f(s_pending *pending)
{
	function_3a936e(pending);
}

HRESULT c_client::function_3a9e34(s_pending *pending)
{
	return function_3a94b5(pending);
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

HRESULT c_client::function_3a9f0c(s_pending *pending)
{
	HRESULT result;
	s_message_reply *data;
	dword size;
	dword status;
	qword end, start;
	switch (pending->state)
	{
	case 1:
		{
			result = function_3b065b(&pending->request);
			if (result == 0)
				goto done;
			if (FAILED(result))
				goto finished;
			result = function_3b9d63(&pending->request, &data, &size, &start, &end, &status, 0);
			if (FAILED(result))
				goto finished;
			s_message_reply *reply;
			if (data == 0 || status != 200 || size < 0x58)
			{
				result = 0x8015000a;
				goto finished;
			}
			reply = data;
			if (reply->type != 0x68)
			{
				result = 0x8015000a;
				goto finished;
			}
			result = reply->result;
			if (FAILED(result))
				goto finished;
			s_message *message = &reply->message;
			if (!function_3a9881(message))
			{
				result = 0x8015000a;
				goto finished;
			}
			if (reply->message.size > 0)
			{
				if (!function_3a98e8(size - 0x58, &reply->attributes, message, &pending->total))
				{
					result = 0x8015000a;
					goto finished;
				}
			}
			else
				pending->total = 0;
			function_3a9c9f(pending->user, message, pending);
			result = 0x1500f0;
			break;
		}
	case 2:
		result = pending->request.result;
		goto done;
	default:
		goto done;
	}
finished:
	pending->request.result = result;
	pending->state = 2;
done:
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
#pragma pack(pop)
