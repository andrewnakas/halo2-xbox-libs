// The online library's friend requests and team recruiting (build and queue the request message), blob value lookup, request context.
// @flags /O1
#include "xl.h"

extern "C" void *memcpy(void *, const void *, unsigned);
extern "C" void *memset(void *, int, unsigned);
extern "C" char *strncpy(char *, const char *, unsigned);
extern "C" int __cdecl _stricmp(const char *, const char *);
extern "C" unsigned wcslen(const word *);
#pragma intrinsic(memcpy, memset)
extern "C" int __stdcall MultiByteToWideChar(dword, dword, const char *, int, word *, int);
extern "C" int __stdcall WideCharToMultiByte(dword, dword, const word *, int, char *, int, const char *, int *);

inline dword string_length(const char *s)
{
	const char *start = s + 1;
	char c;
	do
		c = *s++;
	while (c);
	return s - start;
}

struct s_id { dword low, high; };
struct s_user { s_id id; dword unknown_08; char name[0x64]; };   // 0x70

struct s_friend { dword low, high; byte unknown_08[0x68]; long state; };

struct s_friend_list { byte unknown_00[0xc]; word count; };

struct s_slot
{
	s_friend_list *list;
	byte unknown_04[0x10];
	dword pending;
	byte unknown_18[0x30];
};

struct s_context_entry { dword field_0; word field_4; word unknown_6; union { char text[0x104]; dword value; }; };

struct s_context
{
	dword field_0;
	dword field_4;
	dword field_8;
	dword field_c;
	dword field_10;
	dword field_14;
	byte *buffer;
	word capacity;
	word field_1e;
	word field_20;
	word entry_count;
	s_context_entry entries[16];
	byte kind;
	word count;
	word used;
	word items[1];
};

struct s_pending { dword field_0; dword field_4; dword field_8; };

struct s_request
{
	byte unknown_00[0x20];
	s_id user;
	dword field_28, field_2c, field_30, field_34, field_38;
	byte unknown_3c[0x20];
};

struct s_blob { dword field_0; word length; byte data[1]; };

struct s_invite { dword low, high; byte unknown_08[0xc]; dword field_14; byte unknown_18[4]; byte type; byte unknown_1d[0x17]; };

struct s_scratch { qword q0, q1; dword d0, d1; };
struct s_entry { byte key; byte type; word offset; };

struct s_info
{
	byte unknown_00[0x46];
	word valid;
	byte unknown_48[0x10];
	word entry_count;
	word unknown_5a;
	s_entry entries[1];
};

struct s_object { byte unknown_00[0x10]; long type; dword field_14; };

struct s_time_object { dword unknown_00; dword unknown_04; dword unknown_08; dword unknown_0c; dword time; byte unknown_14[0xc]; word minutes; };

struct c_client
{
	long references;
	dword title_id;
	byte unknown_08[0xc8];
	s_user *users;                 // 0xd0
	byte unknown_d4[0x1300];
	s_slot slots[1];               // 0x13d4
	byte unknown_141c[0x14d0 - 0x141c];
	dword field_14d0;
	byte unknown_14d4[0x1854 - 0x14d4];
	dword field_1854;

	HRESULT function_3a5e69(const char *name, dword index);
	long function_3b53cb(dword index);
	s_friend *function_3b5465(s_friend_list *list, dword low, dword high);
	s_friend *function_3b54a1(s_friend_list *list, const char *name);
	__declspec(noinline) HRESULT function_3a88e3(byte kind, word a, word b, dword c, dword d, dword flags, word e, s_context **out);
	__declspec(noinline) HRESULT function_3a89dd(s_context *context);
	HRESULT function_3a987c(const char *name, dword index, s_context *context, dword a, const void *b);
	dword function_3a9044(s_context *context);
	dword function_3a9208(s_context *context);
	HRESULT function_3a7136(dword a, dword b, dword size, dword c, dword d, dword index, s_context *context, dword flags, s_pending **pending, s_context **out_a, s_request **out_b);
	void function_3a906b(void *pending, dword size, void *out);
	HRESULT function_3a90cb(void *pending);
	void function_3a9033(void *pending);
	void function_3a6f70(void *pending);
	void function_3a8ea5(dword index, s_invite **list, dword *count);
	void function_3ae996(dword index);
	HRESULT function_3b9d63(void *a, s_info **info, dword *b, dword *c, dword *d, dword *e, dword f);
	HRESULT function_3c6f4d(dword a, dword b, const word *c, dword d, dword e, dword f, dword g, dword h);
	void *function_3c209b(dword size, dword tag);
	void function_3c20d2(void *p, dword tag);

	HRESULT function_3a78cc(dword index, xuid_t target, s_context *context, dword flags, dword *out);
	HRESULT function_3a7aeb(dword index, const char *name, s_context *context, dword flags, dword *out);
	HRESULT function_3a7da3(dword index, xuid_t target, xuid_t other, s_blob *blob, s_context *context, dword flags, dword *out);
	HRESULT function_3a7fa5(dword index, xuid_t target, const char *name, s_blob *blob, s_context *context, dword flags, dword *out);
	HRESULT function_3a81ad(dword index, xuid_t target, dword answer, dword flags, dword *out);
	HRESULT function_3a85d4(s_object *object, word key, dword size, void *buffer, dword *out_size, dword *out_high);
	HRESULT function_3a87b3(s_object *object, dword key, dword a, dword size, dword b, dword c);

	HRESULT function_3a8a17(s_context *context, word key, dword aux, const void *value, dword flags);
	HRESULT function_3a71e3(dword, dword, dword);
	HRESULT function_3a743d(dword, dword, dword, dword, qword, dword, dword, dword);
	HRESULT function_3a76ee(dword, dword, dword, dword, dword);
};

extern c_client *data_48480c;
extern const char data_56aff8[], data_56b010[], data_56b030[], data_56b04c[], data_56b06c[];
extern qword data_465478;

void __stdcall function_3303f3(qword *);
dword __stdcall function_3314b0();
HRESULT __stdcall function_3c70c5(dword, dword, dword, dword, dword, dword);

#define U(o) index[users].id.low
HRESULT c_client::function_3a78cc(dword index, xuid_t target, s_context *context, dword flags, dword *out)
{
	HRESULT result;
	dword wlen, length;
	s_context *created;
	s_pending *pending;
	s_request *request;
	s_context *other;

	if (this == 0)
		return 0x80150005;
	*out = 0;
	pending = 0;
	created = 0;
	result = function_3a5e69(data_56aff8, index);
	if (FAILED(result))
		goto done;
	if (field_14d0 == 0)
	{
		result = 0x8015200c;
		goto done;
	}
	if (target.low == index[users].id.low && target.high == index[users].id.high)
	{
		result = 0x8015200a;
		goto done;
	}
	if (function_3b53cb(index))
	{
		s_friend_list *list = *(s_friend_list **)((byte *)this + index * 0x48 + 0x13d4);
		if (list->count >= 0x64)
		{
			result = 0x80152002;
			goto done;
		}
		s_friend *found = function_3b5465(list, target.low, target.high);
		if (found && found->state != -1)
		{
			result = 0x80152007;
			goto done;
		}
	}
	if (context == 0)
	{
		result = function_3a88e3(2, 0, 0, 0, 0, 0, 0, &created);
		if (FAILED(result))
			goto done;
		context = created;
	}
	result = function_3a987c(data_56aff8, index, context, 1, &target);
	if (FAILED(result))
		goto done;
	length = function_3a9044(context);
	wlen = (word)length;
	result = function_3a7136(0, 0x416, wlen + 0x46, 0, 0x100, index, context, flags, &pending, &other, &request);
	if (FAILED(result))
		goto done;
	request->user = index[users].id;
	request->field_28 = target.low;
	request->field_2c = target.high;
	request->field_30 = function_3a9208(context);
	*(word *)((byte *)request + 0x34) = (word)length;
	memset((byte *)request + 0x36, 0, 16);
	function_3a906b(pending, wlen, (byte *)request + 0x46);
	result = function_3a90cb(pending);
	if (FAILED(result))
		goto done;
	if (created)
	{
		function_3a9033(pending);
		created = 0;
	}
	*out = (dword)pending;
	pending = 0;
done:
	if (created)
	{
		function_3a89dd(created);
		created = 0;
	}
	if (pending)
		function_3a6f70(pending);
	return result;
}

HRESULT c_client::function_3a7aeb(dword index, const char *name, s_context *context, dword flags, dword *out)
{
	HRESULT result;
	dword wlen, length;
	word name_length;
	s_context *created;
	s_pending *pending;
	s_request *request;
	s_context *other;
	byte *slot;

	if (this == 0)
		return 0x80150005;
	pending = 0;
	created = 0;
	*out = 0;
	result = function_3a5e69(data_56b010, index);
	if (FAILED(result))
		goto done;
	slot = (byte *)this + index * 0x48;
	if (*(dword *)(slot + 0x13e8) != 0)
	{
		result = 0x80150009;
		goto done;
	}
	name_length = string_length(name) + 1;
	if (name_length <= 1 || name_length > 0x10)
	{
		result = 0x80070057;
		goto done;
	}
	if (field_14d0 == 0 || function_3b53cb(index) == 0)
	{
		result = 0x8015200c;
		goto done;
	}
	{
			if (_stricmp(name, index[users].name) == 0)
		{
			result = 0x8015200a;
			goto done;
		}
		s_friend_list *list = *(s_friend_list **)(slot + 0x13d4);
		if (list->count >= 0x64)
		{
			result = 0x80152002;
			goto done;
		}
		s_friend *found = function_3b54a1(list, name);
		if (found && found->state != -1)
		{
			result = 0x80152007;
			goto done;
		}
		if (context == 0)
		{
			result = function_3a88e3(2, 0, 0, 0, 0, 0, 0, &created);
			if (FAILED(result))
				goto done;
			context = created;
		}
		result = function_3a987c(data_56b010, index, context, 0, 0);
		if (FAILED(result))
			goto done;
		length = function_3a9044(context);
		wlen = (word)length;
		result = function_3a7136(0, 0x416, wlen + 0x46, 0, 0x100, index, context, flags, &pending, &other, &request);
		if (FAILED(result))
			goto done;
		request->user = index[users].id;
		request->field_28 = 0;
		request->field_2c = 0;
		request->field_30 = function_3a9208(context);
		*(word *)((byte *)request + 0x34) = (word)length;
		memcpy((byte *)request + 0x36, name, name_length);
		memset((byte *)request + 0x36 + name_length, 0, 0x10 - name_length);
		function_3a906b(pending, wlen, (byte *)request + 0x46);
		other->field_8 = function_3314b0();
		if (other->field_8 == 0)
			other->field_8++;
		*(dword *)(slot + 0x13e8) = (dword)pending;
		result = function_3a90cb(pending);
		if (FAILED(result))
			goto done;
		if (created)
		{
			function_3a9033(pending);
			created = 0;
		}
		*out = (dword)pending;
		pending = 0;
	}
done:
	if (created)
	{
		function_3a89dd(created);
		created = 0;
	}
	if (pending)
		function_3a6f70(pending);
	return result;
}

HRESULT c_client::function_3a7da3(dword index, xuid_t target, xuid_t other, s_blob *blob, s_context *context, dword flags, dword *out)
{
	HRESULT result;
	dword wlen, length;
	s_context *created;
	s_pending *pending;
	s_request *request;
	s_context *other_context;
	dword *p;

	if (this == 0)
		return 0x80150005;
	*out = 0;
	created = 0;
	pending = 0;
	result = function_3a5e69(data_56b030, index);
	if (FAILED(result))
		goto done;
	if (context == 0)
	{
		result = function_3a88e3(4, 0, 0, target.low, target.high, 0x40, 0, &created);
		if (FAILED(result))
			goto done;
		context = created;
	}
	result = function_3a987c(data_56b030, index, context, 1, &other);
	if (FAILED(result))
		goto done;
	length = function_3a9044(context);
	wlen = (word)length;
	result = function_3a7136(2, 0x40f, blob->length + wlen + 0x58, 0x45a, 0x100, index, context, flags, &pending, &other_context, &request);
	if (FAILED(result))
		goto done;
	s_user *u = users;
	request->user = index[users].id;
	p = &field_1854;
	if (*p == 0)
		*p = title_id;
	request->field_28 = *p;
	request->field_2c = target.low;
	request->field_30 = target.high;
	request->field_34 = other.low;
	request->field_38 = other.high;
	memset((byte *)request + 0x3c, 0, 16);
	*(dword *)((byte *)request + 0x4c) = blob->field_0;
	*(dword *)((byte *)request + 0x50) = function_3a9208(context);
	*(word *)((byte *)request + 0x54) = blob->length;
	*(word *)((byte *)request + 0x56) = (word)length;
	function_3a906b(pending, wlen, (byte *)request + 0x58);
	memcpy((byte *)request + 0x58 + wlen, blob->data, blob->length);
	result = function_3a90cb(pending);
	if (FAILED(result))
		goto done;
	if (created)
	{
		function_3a9033(pending);
		created = 0;
	}
	*out = (dword)pending;
	pending = 0;
done:
	if (created)
	{
		function_3a89dd(created);
		created = 0;
	}
	if (pending)
		function_3a6f70(pending);
	return result;
}

HRESULT c_client::function_3a7fa5(dword index, xuid_t target, const char *name, s_blob *blob, s_context *context, dword flags, dword *out)
{
	HRESULT result;
	dword wlen, length;
	s_context *created;
	s_pending *pending;
	s_request *request;
	s_context *other_context;
	dword *p;

	if (this == 0)
		return 0x80150005;
	*out = 0;
	created = 0;
	pending = 0;
	result = function_3a5e69(data_56b04c, index);
	if (FAILED(result))
		return result;
	if (context == 0)
	{
		result = function_3a88e3(4, 0, 0, target.low, target.high, 0x40, 0, &created);
		if (FAILED(result))
			goto done;
		context = created;
	}
	result = function_3a987c(data_56b04c, index, context, 0, 0);
	if (FAILED(result))
		goto done;
	length = function_3a9044(context);
	wlen = (word)length;
	result = function_3a7136(2, 0x40f, blob->length + wlen + 0x58, 0x45a, 0x100, index, context, flags, &pending, &other_context, &request);
	if (FAILED(result))
		goto done;
	index *= 0x70;
	request->user = index[users].id;
	p = &field_1854;
	if (*p == 0)
		*p = title_id;
	request->field_28 = *p;
	request->field_2c = target.low;
	request->field_30 = target.high;
	request->field_34 = 0;
	request->field_38 = 0;
	strncpy((char *)request + 0x3c, name, 0x10);
	*(dword *)((byte *)request + 0x4c) = blob->field_0;
	*(dword *)((byte *)request + 0x50) = function_3a9208(context);
	*(word *)((byte *)request + 0x54) = blob->length;
	*(word *)((byte *)request + 0x56) = (word)length;
	{
		byte *dest = (byte *)request + 0x58;
		function_3a906b(pending, wlen, dest);
		memcpy(dest + wlen, blob->data, blob->length);
	}
	result = function_3a90cb(pending);
	if (FAILED(result))
		goto done;
	if (created)
	{
		function_3a9033(pending);
		created = 0;
	}
	*out = (dword)pending;
	pending = 0;
done:
	if (created)
	{
		function_3a89dd(created);
		created = 0;
	}
	if (pending)
		function_3a6f70(pending);
	return result;
}

HRESULT c_client::function_3a81ad(dword index, xuid_t target, dword answer, dword flags, dword *out)
{
	HRESULT result;
	s_context *other;
	s_pending *pending;
	s_request *request;
	s_invite *list;
	dword count;
	dword i = 0;

	if (this == 0)
		return 0x80150005;
	pending = 0;
	*out = 0;
	result = function_3a5e69(data_56b06c, index);
	if (FAILED(result))
		goto done;
	function_3a8ea5(index, &list, &count);
	for (; i < count; i++)
	{
		if (list[i].type == 4 && list[i].low == target.low && list[i].high == target.high)
			break;
	}
	if (i >= count)
	{
		result = 0x8015210b;
		goto done;
	}
	result = function_3a7136(2, 0x410, 0x39, 0x45b, 0x100, index, 0, flags, &pending, &other, &request);
	if (FAILED(result))
		goto done;
	request->user = index[users].id;
	{
		dword *p = &field_1854;
		if (*p == 0)
			*p = title_id;
		request->field_28 = *p;
	}
	request->field_2c = target.low;
	request->field_30 = target.high;
	request->field_34 = list[i].field_14;
	*((byte *)request + 0x38) = (byte)answer;
	result = function_3a90cb(pending);
	if (FAILED(result))
		goto done;
	if (answer == 0 || answer == 2)
		function_3ae996(index);
	*out = (dword)pending;
	pending = 0;
done:
	if (pending)
		function_3a6f70(pending);
	return result;
}

HRESULT __stdcall function_3a8316(dword a, dword b, dword c) { return data_48480c->function_3a71e3(a, b, c); }
HRESULT __stdcall function_3a8321(dword a, dword b, dword c, dword d, qword e, dword f, dword g, dword h) { return data_48480c->function_3a743d(a, b, c, d, e, f, g, h); }
HRESULT __stdcall function_3a834e(dword a, dword b, dword c, dword d, dword e) { return data_48480c->function_3a76ee(a, b, c, d, e); }
HRESULT __stdcall function_3a835d(dword a, xuid_t x, dword b, dword c, dword *d) { return data_48480c->function_3a78cc(a, x, (s_context *)b, c, d); }
HRESULT __stdcall function_3a838a(dword a, const char *b, s_context *c, dword d, dword *e) { return data_48480c->function_3a7aeb(a, b, c, d, e); }
HRESULT __stdcall function_3a8399(dword a, xuid_t x, xuid_t y, s_blob *b, s_context *c, dword d, dword *e) { return data_48480c->function_3a7da3(a, x, y, b, c, d, e); }
HRESULT __stdcall function_3a83d4(dword a, xuid_t x, const char *n, s_blob *b, s_context *c, dword d, dword *e) { return data_48480c->function_3a7fa5(a, x, n, b, c, d, e); }
HRESULT __stdcall function_3a8407(dword a, xuid_t x, dword b, dword c, dword *d) { return data_48480c->function_3a81ad(a, x, b, c, d); }

qword __stdcall function_3a8434(dword seconds)
{
	return ((qword)seconds + 0x2f422c080ull) * 10000000;
}

struct s_session { dword field_0, field_4, field_8, field_c, time, field_14, field_18, field_1c; word field_20, field_22; byte type; char name[0x10]; };
struct s_session_out
{
	dword field_0, field_4;
	byte unknown_08[4];
	byte type;
	byte unknown_0d[3];
	dword field_10, field_14;
	qword time;
	dword field_20, flags;
	dword field_28;
	word field_2c, field_2e;
	char name[0x10];
};

void __stdcall function_3a8453(s_session *source, s_session_out *dest, dword extra)
{
	memset(dest, 0, 0x40);
	dest->field_0 = source->field_0;
	dest->field_4 = source->field_4;
	dest->type = source->type;
	dest->field_10 = source->field_8;
	dest->field_14 = source->field_c;
	dest->time = function_3a8434(source->time);
	dest->field_20 = source->field_14;
	dest->flags = source->field_18;
	if (extra)
		dest->flags |= 0x100;
	dest->field_28 = source->field_1c;
	dest->field_2c = source->field_20;
	dest->field_2e = source->field_22;
	strncpy(dest->name, source->name, 0xf);
}

extern dword data_465448[], data_46544a[];

void __stdcall function_3a84d8(word minutes, qword *time)
{
	function_3303f3(time);
	if (minutes == 0)
		minutes = 0xa8c0;
	*time += (qword)minutes * 600000000;
	*time += data_465478;
}

dword __stdcall function_3a851f(s_session *session, qword *now)
{
	qword base = function_3a8434(session->time);
	qword span = (qword)session->field_20 * 600000000;
	return (int64)(*now - span - base) > 0;
}

#pragma pack(push, 2)
struct s_range_count { word count; word unknown_2[2]; };
struct s_range_list { word *list; word unknown_4; };
#pragma pack(pop)
extern s_range_count data_465448_table[];
extern s_range_list data_46544a_table[];

dword __stdcall function_3a8574(byte kind, word value)
{
	if ((char)value >= 0)
		return 1;
	if (value & 0x40)
		kind = 0;
	else if (kind >= 8)
		return 1;
	word count = ((s_range_count *)data_465448)[kind].count;
	word *list = ((s_range_list *)data_46544a)[kind].list;
	for (word i = 0; i < count; i++)
	{
		if ((byte)value == (byte)list[i] && value != list[i])
			return 0;
	}
	return 1;
}

HRESULT c_client::function_3a85d4(s_object *object, word key, dword size, void *buffer, dword *out_size, dword *out_high)
{
	word i;
	s_info *info;
	dword high;
	s_scratch scratch;
	HRESULT result;
	word count;
	s_entry *entry;
	byte *base;
	dword length;
	const void *source;
	dword flag;

	if (this == 0)
		return 0x80150005;
	info = 0;
	high = 0;
	if (object->type != 2)
		return 0x80150009;
	result = function_3b9d63((byte *)object + 0x1c, &info, &scratch.d0, (dword *)&scratch.q0, (dword *)&scratch.q1, &scratch.d1, 0);
	if (FAILED(result))
		return result;
	if (out_size)
		*out_size = 0;
	result = 0x80155a03;
	if (info->valid == 0)
		return result;
	{
		count = info->entry_count;
		base = (byte *)&info->entries[count];
		for (i = 0; i < count; i++)
		{
			if (info->entries[i].key == (byte)key)
				break;
		}
		if (i < count)
		{
			entry = &info->entries[i];
			if (entry->type != (byte)(key >> 8))
				return 0x8015000c;
			switch (entry->type)
			{
			case 1:
				length = 0;
				source = 0;
				break;
			case 2:
				length = 1;
				source = (byte *)entry + 2;
				break;
			case 3:
				length = 2;
				source = (byte *)entry + 2;
				break;
			case 4:
			case 11:
				length = 4;
				source = base + entry->offset;
				break;
			case 5:
			case 7:
				length = 8;
				source = base + entry->offset;
				break;
			case 6:
				length = MultiByteToWideChar(0xfde9, 0, (char *)(base + entry->offset + 2), *(word *)(base + entry->offset), (word *)buffer, size >> 1);
				if ((long)length < 0)
					return 0x80004005;
				source = 0;
				break;
			case 8:
				length = *(word *)(base + entry->offset);
				source = base + entry->offset + 2;
				break;
			case 9:
				length = *(dword *)(base + entry->offset);
				high = *(dword *)(base + entry->offset + 4);
				source = 0;
				break;
			case 10:
				flag = *((byte *)entry + 2) != 0;
				length = 4;
				source = &flag;
				break;
			default:
				source = 0;
				length = 0;
				break;
			}
			if (entry->type == 9)
				result = 0x80155a02;
			else if (size < length)
				result = 0x80150001;
			else
			{
				if (source)
					memcpy(buffer, source, length);
				result = 0;
			}
			if (out_size)
				*out_size = length;
			if (out_high)
				*out_high = high;
		}
	}
	return result;
}

HRESULT c_client::function_3a87b3(s_object *object, dword key, dword a, dword size, dword b, dword c)
{
	s_info *info;
	s_scratch scratch;
	HRESULT result;
	word i;
	word count;
	s_entry *entry;
	byte *base;
	byte *item;
	word buffer[0x100];

	if (this == 0)
		return 0x80150005;
	info = 0;
	if (object->type != 2)
		return 0x80150009;
	result = function_3b9d63((byte *)object + 0x1c, &info, &scratch.d1, (dword *)&scratch.q0, (dword *)&scratch.q1, &scratch.d0, 0);
	if (FAILED(result))
		return result;
	result = 0x80155a03;
	if (info->valid == 0)
		return result;
	count = info->entry_count;
	base = (byte *)&info->entries[count];
	for (i = 0; i < count; i++)
	{
		if (info->entries[i].key == (byte)key)
			break;
	}
	if (i >= count)
		return result;
	entry = &info->entries[i];
	if (entry->type != 9)
		return 0x8015000c;
	item = base + entry->offset;
	if (item[4] & 2)
		return 0x8015000c;
	if (*(dword *)item > size)
		return 0x80150001;
	if (MultiByteToWideChar(0, 0, (char *)item + 0xc, -1, buffer, 0x100) <= 1)
		return 0x80150007;
	return function_3c6f4d(2, object->field_14, buffer, a, size, 0, b, c);
}

HRESULT __stdcall function_3a88c7(dword a, dword b, dword c, dword d)
{
	return function_3c70c5(a, b, c, d, 0, 0);
}

HRESULT c_client::function_3a88e3(byte kind, word a, word b, dword c, dword d, dword flags, word e, s_context **out)
{
	s_context *context;
	HRESULT result;

	if (this == 0)
		return 0x80150005;
	switch (kind)
	{
	case 1:
		break;
	case 2:
		break;
	case 3:
		break;
	case 4:
		if (!(flags & 0x40))
			return 0x80070057;
		break;
	case 5:
		if (!(flags & 0x80))
			return 0x80070057;
		break;
	case 6:
		if (!(flags & 0x80))
			return 0x80070057;
		break;
	case 7:
		return 0x80070057;
	default:
		break;
	}
	context = (s_context *)function_3c209b(a * 4 + 0x10e9, 0x93);
	if (context)
	{
		context->field_4 = c;
		context->field_8 = d;
		context->field_14 = flags;
		context->field_0 = 0;
		context->field_c = 0;
		context->field_10 = 0;
		if (b > 0)
			context->capacity = b;
		else
			context->capacity = 0x80;
		context->buffer = (byte *)function_3c209b(context->capacity, 0x93);
		if (context->buffer)
		{
			context->field_20 = e;
			context->kind = kind;
			context->field_1e = a;
			context->entry_count = 0;
			context->count = 0;
			context->used = 0;
			*out = context;
			return 0;
		}
	}
	result = 0x80150008;
	if (context)
		function_3c20d2(context, 0x20);
	return result;
}

HRESULT c_client::function_3a89dd(s_context *context)
{
	if (this == 0)
		return 0x80150005;
	if (context->buffer)
		function_3c20d2(context->buffer, 0x93);
	function_3c20d2(context, 0x93);
	return 0;
}

struct s_triple { dword a, b, c; };

HRESULT c_client::function_3a8a17(s_context *context, word key, dword aux, const void *value, dword flags)
{
	HRESULT result = 0;
	s_context_entry *slot;
	word *item;
	dword size;
	const void *data;
	s_triple triple;
	word available;

	if (this == 0)
		return 0x80150005;
	item = &context->items[context->count * 2];
	item[0] = key;
	size = 0;
	switch ((key >> 8) - 1)
	{
	case 0:
		item[1] = 0;
		goto finish;
	case 1:
		item[1] = 0;
		*(byte *)&item[1] = *(byte *)value;
		goto finish;
	case 2:
		item[1] = *(word *)value;
		goto finish;
	case 3:
	case 10:
		size = 4;
		data = value;
		goto append;
	case 4:
	case 6:
		size = 8;
		data = value;
		goto append;
	case 5:
		size = WideCharToMultiByte(0xfde9, 0, (const word *)value, wcslen((const word *)value) + 1, 0, 0, 0, 0) + 2;
		data = value;
		goto check;
	case 7:
		size = aux + 2;
		data = value;
		goto check;
	case 8:
		if (context->entry_count >= 16)
			return 0x80150001;
		slot = &context->entries[context->entry_count];
		slot->field_0 = 0;
		slot->field_4 = context->count;
		if (flags & 2)
		{
			strncpy(slot->text, (const char *)value, 0x104);
			triple.a = 0;
		}
		else
		{
			slot->value = (dword)value;
			triple.a = aux;
		}
		context->entry_count++;
		triple.b = flags;
		triple.c = 0x44;
		size = 0x50;
		data = 0;
		goto append;
	case 9:
		item[1] = 0;
		if (*(dword *)value != 0)
			*(byte *)&item[1] = 1;
		else
			*(byte *)&item[1] = 0;
	check:
		if ((word)size == 0)
			goto finish;
	append:
		available = context->capacity - context->used;
		if (available < (word)size)
		{
			dword new_capacity = context->capacity - available + size;
			if ((word)new_capacity + context->count * 4 + 8 > 0x1000)
				return 0x80155a08;
			byte *buffer = (byte *)function_3c209b((word)new_capacity, 0x93);
			if (buffer == 0)
				return 0x80150008;
			memcpy(buffer, context->buffer, context->used);
			function_3c20d2(context->buffer, 0x93);
			context->buffer = buffer;
			context->capacity = (word)new_capacity;
			result = 0;
		}
		item[1] = context->used;
		switch (*(byte *)((byte *)item + 1) - 6)
		{
		case 0:
			*(word *)(context->buffer + context->used) = (word)(size - 2);
			WideCharToMultiByte(0xfde9, 0, (const word *)data, aux >> 1, (char *)(context->buffer + context->used + 2), (word)size, 0, 0);
			break;
		case 2:
			*(word *)(context->buffer + context->used) = (word)aux;
			memcpy(context->buffer + context->used + 2, data, (word)aux);
			break;
		case 3:
			memcpy(context->buffer + context->used, &triple, 12);
			break;
		default:
			memcpy(context->buffer + context->used, data, (word)size);
			break;
		}
		goto finish;
	default:
		break;
	}
finish:
	context->count++;
	context->used += (word)size;
	return result;
}
