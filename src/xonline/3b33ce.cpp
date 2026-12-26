// Online library: statistics requests (packing, sending, taking the answer), and the texts of messages: a small cache of
// texts that is filled from a file or, when a text is missing there, from the message server.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

typedef unsigned short wchar;

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memmove(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	unsigned int __cdecl wcslen(const wchar *);
	wchar *__cdecl wcsncpy(wchar *, const wchar *, unsigned int);
	int __stdcall MultiByteToWideChar(dword, dword, const char *, int, wchar *, int);
	int __stdcall WideCharToMultiByte(dword, dword, const wchar *, int, char *, int, const char *, int *);
	int __stdcall lstrlenW(const wchar *);
}

#pragma pack(push, 4)
struct __single_inheritance c_client;
struct s_statistics_task;
struct s_text_task;
struct s_request;
typedef HRESULT (c_client::*statistics_callback)(s_statistics_task *);
typedef HRESULT (c_client::*text_callback)(s_text_task *);

struct s_user                     // 0x70 bytes, four per console
{
	qword id;
	byte unknown_08[0x68];
};

struct s_network_address { byte unknown_00[0x24]; };

struct s_statistic                // 0x10 bytes
{
	dword id;                     // bits 20-23: its type
	dword wanted;
	union
	{
		qword value;
		struct { const wchar *text; dword size; };
	};
};

struct s_id_request               // the short form: asks for one id
{
	dword size;
	qword id;                     // 0x4
	dword title_id;               // 0xc
};

struct s_update_request
{
	dword size;
	qword id;                     // 0x4
	dword title_id;               // 0xc
	s_network_address address;    // 0x10
	dword field_34;
	dword field_38;
	dword field_3c;
	dword field_40;
	dword count;                  // 0x44
	dword offsets[1];             // 0x48: the packed values follow
};

struct s_search_request
{
	dword size;
	dword title_id;               // 0x4
	dword view;                   // 0x8
	s_network_address address;    // 0xc
	word user_count;              // 0x30
	word user_index;              // 0x32
	dword count;                  // 0x34
	dword offsets[1];             // 0x38
};

struct s_statistics_task          // 0x50 bytes
{
	statistics_callback run;
	void (c_client::*cleanup)(s_statistics_task *);
	void *event;                  // 0x8
	s_request *request;           // 0xc
	dword kind;                   // 0x10
	dword id_low, id_high;        // 0x14
	dword key[4];                 // 0x1c
	dword answer_size;            // 0x2c
	dword status;                 // 0x30
	dword row_count;              // 0x34
	dword total;                  // 0x38
	void **rows;                  // 0x3c
	byte *answer;                 // 0x40
	dword answer_limit;           // 0x44
	void *body;                   // 0x48
	void *network;                // 0x4c
};

struct s_text_task                // 0x10 bytes
{
	text_callback run;
	void (c_client::*cleanup)(s_text_task *);
	void *event;                  // 0x8
	s_text_task *next;            // 0xc
};

struct s_text                     // 0xc bytes
{
	dword id;
	word language;
	wchar *text;                  // 0x8
};

struct s_text_record              // 0x78 bytes: as the file keeps it
{
	dword id;
	word language;
	wchar text[0x39];
};

struct s_file_query { dword found; dword size; void *key; dword data_size; void *data; };

#pragma pack(push, 1)
struct s_text_request
{
	word version;
	word language;
	word count;
	dword ids[4];
};
#pragma pack(pop)

struct c_texts                    // 0x1784 bytes
{
	s_text_task *first;
	s_text_task *current;         // 0x4
	dword state;                  // 0x8
	c_client *client;             // 0xc
	dword title_id;               // 0x10
	dword count;                  // 0x14
	dword used;                   // 0x18
	s_text items[100];            // 0x1c
	byte texts[0x1000];           // 0x4cc
	void *file;                   // 0x14cc
	void *file_task;              // 0x14d0
	s_file_query query;           // 0x14d4
	s_text_record record;         // 0x14e8
	dword failures;               // 0x1560
	s_request *request;           // 0x1564
	dword request_size;           // 0x1568
	s_text_request *body;         // 0x156c
	dword *next_id;               // 0x1570
	byte *answer;                 // 0x1574
	dword answer_size;            // 0x1578
	dword answer_position;        // 0x157c
	byte request_buffer[0x16];    // 0x1580
	byte answer_buffer[0x1ee];    // 0x1596

	void add(s_text_task *task) { task->next = first; first = task; }
	c_texts *function_3b3bb9(c_client *client, dword title_id);
	void function_3b3c31();
	HRESULT function_3b3c57();
	HRESULT function_3b3d12(s_text_task *task);
	HRESULT function_3b3db2(dword id, word language);
	HRESULT function_3b3dfc(dword id, word language, const wchar *text);
	HRESULT function_3b3ed6(dword id, word language, dword size, wchar *out);
	HRESULT function_3b3f83(s_text_task *task);
};

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_0008[0x18a4 - 8];
	c_texts *texts;               // 0x18a4

	void function_3b33ce(long wanted_only, const void *base, dword count, const s_statistic *statistics, dword *offsets, byte *out);
	HRESULT function_3b3525(s_statistics_task *task);
	HRESULT function_3b361d(void *body, dword size, s_statistics_task *task, dword kind);
	void function_3b3657(s_statistics_task *task);
	HRESULT function_3b36c2(s_statistics_task **out, dword size, dword answer_limit, qword id, void *event, dword row_count, dword kind);
	HRESULT function_3b381f(qword id, void *event, s_statistics_task **out);
	HRESULT function_3b38a3(qword id, dword a, dword b, dword c, dword d, dword count, s_statistic *statistics, void *event, s_statistics_task **out);
	HRESULT function_3b399f(dword view, dword row_count, dword count, const s_statistic *statistics, dword answer_limit, void *event, s_statistics_task **out);
	HRESULT function_3b3a94(dword a, dword b, dword c, dword d, dword count, s_statistic *statistics, void *event, s_statistics_task **out);
	HRESULT function_3b3b0f(qword id, dword a, dword b, dword c, dword d, dword count, s_statistic *statistics, void *event, s_statistics_task **out);
	HRESULT function_3b3b64(dword view, dword row_count, dword count, const s_statistic *statistics, dword answer_limit, void *event, s_statistics_task **out);
	HRESULT function_3b3b7a(qword id, void *event, s_statistics_task **out);
	void function_3b3e92(s_text_task *task);
	HRESULT function_3b45fc(dword id, word language, dword size, wchar *out);
	HRESULT function_3b4630(s_text_task *task);
	HRESULT function_3b463b(void *event, s_text_task **out);
	long function_3b4740(dword title);
	long function_3b474f(dword title);

	s_user *function_3a0f6c();
	dword function_3a0fb8();
	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	void function_3b0670(void *task);
	HRESULT function_3b303d(qword id, long add);
	HRESULT function_3b30b6(qword id);
	dword function_3b3356(long wanted_only, dword count, const s_statistic *statistics);
	HRESULT function_3b9d63(s_request *request, byte **data, dword *size, qword *total, qword *position, dword *status, long);
	HRESULT function_3ba54a(dword service, long, const char *path, byte *answer, dword *answer_size, long, long, const void *body, dword size, dword timeout, void *event, long, s_request **out);
	void function_3bf685(void *file);
	HRESULT function_3c048b(void *file, s_file_query *query);
	HRESULT function_3c0596(void *file, void *task);
	HRESULT function_3c0936(void *file, void *task, s_file_query *query);
	HRESULT function_3c0ff8(long kind, long, void *event, long, void **file, void **task);
	HRESULT function_3c10f5(void *file, void *task, const void *key, const void *data, long);
	void *function_3c209b(dword size, dword tag);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
};

void __stdcall function_2d61cb(void *event);
void __stdcall function_3cd172(void *);
dword __stdcall function_3cd17d(s_network_address *);
extern const char *const data_465500[];

void c_client::function_3b33ce(long wanted_only, const void *base, dword count, const s_statistic *statistics, dword *offsets, byte *out)
{
	for (dword i = 0; i < count; i++)
	{
		if (wanted_only && !statistics[i].wanted)
			continue;
		switch (statistics[i].id & 0xf00000)
		{
		case 0xf00000:
			*offsets++ = out - (byte *)base;
			*(dword *)out = statistics[i].id;
			out += 4;
			break;
		case 0x200000:
			*offsets++ = out - (byte *)base;
			*(dword *)out = statistics[i].id;
			out += 4;
			*(word *)out = (word)statistics[i].size;
			out += 2;
			if (statistics[i].text != 0)
			{
				memcpy(out, statistics[i].text, statistics[i].size);
				out += statistics[i].size;
			}
			break;
		case 0x100000:
		{
			*offsets++ = out - (byte *)base;
			dword size = WideCharToMultiByte(65001, 0, statistics[i].text, lstrlenW(statistics[i].text) + 1, 0, 0, 0, 0);
			*(dword *)out = statistics[i].id;
			out += 4;
			*(word *)out = (word)size;
			out += 2;
			WideCharToMultiByte(65001, 0, statistics[i].text, lstrlenW(statistics[i].text) + 1, (char *)out, size, 0, 0);
			out += size;
			break;
		}
		case 0:
			*offsets++ = out - (byte *)base;
			*(dword *)out = statistics[i].id;
			out += 4;
			*(qword *)out = statistics[i].value;
			out += 8;
			break;
		}
	}
}

HRESULT c_client::function_3b3525(s_statistics_task *task)
{
	HRESULT result;
	byte *data = 0;
	dword status = 0;
	dword size = 0;
	qword total;
	qword position;
	if (task->request == 0)
	{
		result = 0x1500f0;
		goto done;
	}
	result = function_3b065b(task->request);
	if (result != 0)
	{
		if (SUCCEEDED(result))
		{
			result = function_3b9d63(task->request, &data, &size, &total, &position, &status, 0);
			if (SUCCEEDED(result))
			{
				task->status = status;
				if (data != 0 && status == 200)
				{
					if (task->kind == 0)
					{
						if (size > 0)
						{
							task->id_low = ((dword *)data)[0];
							task->id_high = ((dword *)data)[1];
							memcpy(task->key, data + 8, 16);
							function_3b303d(*(qword *)&task->id_low, 1);
						}
					}
					else if (task->kind != 2)
						task->answer_size = (dword)total;
				}
				else
					result = 0x8015511e;
			}
		}
		if (task->request != 0)
		{
			function_3b0670(task->request);
			task->request = 0;
		}
	}
	if (SUCCEEDED(result) && result != 0x1500f0)
		result = 0;
done:
	return result;
}

HRESULT c_client::function_3b361d(void *body, dword size, s_statistics_task *task, dword kind)
{
	return function_3ba54a(6, kind, data_465500[kind], task->answer, &task->answer_limit, 0, 0, body, size, 30000, task->event, 0, &task->request);
}

void c_client::function_3b3657(s_statistics_task *task)
{
	if (task->request != 0)
	{
		function_3b0670(task->request);
		task->request = 0;
	}
	if (task->body != 0)
		function_3c20d2(task->body, 0x1c);
	if (task->answer != 0)
		function_3c20d2(task->answer, 0x1d);
	if (task->rows != 0)
		function_3c20d2(task->rows, 0x1e);
	if (task->network != 0)
		function_3cd172(task->network);
	function_3c20d2(task, 0x801b);
}

HRESULT c_client::function_3b36c2(s_statistics_task **out, dword size, dword answer_limit, qword id, void *event, dword row_count, dword kind)
{
	HRESULT result = 0;
	*out = (s_statistics_task *)function_3c20a0(sizeof(s_statistics_task), 0x801b);
	if (*out == 0)
		goto failed;
	function_3b064a(*out);
	(*out)->run = &c_client::function_3b3525;
	(*out)->cleanup = &c_client::function_3b3657;
	(*out)->event = event;
	(*out)->body = function_3c20a0(size, 0x1c);
	if ((*out)->body == 0)
		goto failed;
	if (answer_limit != 0)
	{
		if (answer_limit < 0x118)
			answer_limit = 0x118;
		(*out)->answer = (byte *)function_3c209b(answer_limit, 0x1d);
		if ((*out)->answer == 0)
			goto failed;
		(*out)->answer_limit = answer_limit;
	}
	else
	{
		(*out)->answer = 0;
		(*out)->answer_limit = 0x118;
	}
	if (row_count != 0)
	{
		(*out)->rows = (void **)function_3c209b(row_count * 4, 0x1e);
		if ((*out)->rows == 0)
			goto failed;
	}
	else
		(*out)->rows = 0;
	(*out)->kind = kind;
	(*out)->answer_size = 0;
	(*out)->request = 0;
	(*out)->status = 0;
	(*out)->row_count = row_count;
	(*out)->network = 0;
	*(qword *)&(*out)->id_low = id;
	goto done;
failed:
	result = 0x8007000e;
	if (*out != 0)
	{
		if ((*out)->body != 0)
			function_3c20d2((*out)->body, 0x1c);
		if ((*out)->answer != 0)
			function_3c20d2((*out)->answer, 0x1d);
		if ((*out)->rows != 0)
			function_3c20d2((*out)->rows, 0x1e);
		function_3c20d2(*out, 0x801b);
		*out = 0;
	}
done:
	return result;
}

HRESULT c_client::function_3b381f(qword id, void *event, s_statistics_task **out)
{
	if (this == 0)
		return 0x80150005;
	s_statistics_task *task = 0;
	*out = 0;
	HRESULT result = function_3b30b6(id);
	if (SUCCEEDED(result))
	{
		result = function_3b36c2(&task, sizeof(s_id_request), 0, id, event, 0, 2);
		if (SUCCEEDED(result))
		{
			s_id_request *body = (s_id_request *)task->body;
			body->size = sizeof(s_id_request);
			body->title_id = title_id;
			body->id = id;
			result = function_3b361d(task->body, sizeof(s_id_request), task, 2);
			*out = task;
		}
	}
	return result;
}

HRESULT c_client::function_3b38a3(qword id, dword a, dword b, dword c, dword d, dword count, s_statistic *statistics, void *event, s_statistics_task **out)
{
	dword i;
	s_statistics_task *task = 0;
	dword wanted = 0;
	*out = 0;
	for (i = 0; i < count; i++)
		if (statistics[i].wanted == 1)
			wanted++;
	dword size = function_3b3356(1, count, statistics) + 0x48;
	HRESULT result = function_3b36c2(&task, size, 0, id, event, 0, 0);
	if (SUCCEEDED(result))
	{
		s_update_request *body = (s_update_request *)task->body;
		function_3cd17d(&body->address);
		body->size = size;
		body->title_id = title_id;
		body->field_34 = b;
		body->field_38 = d;
		body->field_3c = a;
		body->field_40 = c;
		body->id = id;
		body->count = wanted;
		s_update_request *base = (s_update_request *)task->body;
		function_3b33ce(1, base, count, statistics, base->offsets, (byte *)&base->offsets[wanted]);
		for (i = 0; i < count; i++)
			statistics[i].wanted = 0;
		result = function_3b361d(task->body, body->size, task, 0);
		*out = task;
	}
	return result;
}

HRESULT c_client::function_3b399f(dword view, dword row_count, dword count, const s_statistic *statistics, dword answer_limit, void *event, s_statistics_task **out)
{
	s_statistics_task *task = 0;
	byte none[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	*out = 0;
	dword size = function_3b3356(0, count, statistics) + 0x38;
	HRESULT result = function_3b36c2(&task, size, answer_limit, *(qword *)none, event, row_count, 1);
	if (SUCCEEDED(result))
	{
		s_search_request *body = (s_search_request *)task->body;
		body->size = size;
		body->title_id = title_id;
		body->view = view;
		function_3cd17d(&body->address);
		body->user_count = 0;
		s_user *users = function_3a0f6c();
		if (users != 0)
			for (dword i = 0; i < 4; i++)
				if (users[i].id != 0)
					body->user_count++;
		body->user_index = (word)function_3a0fb8();
		body->count = count;
		s_search_request *base = (s_search_request *)task->body;
		function_3b33ce(0, base, count, statistics, base->offsets, (byte *)&base->offsets[count]);
		result = function_3b361d(task->body, body->size, task, 1);
		*out = task;
	}
	return result;
}

HRESULT c_client::function_3b3a94(dword a, dword b, dword c, dword d, dword count, s_statistic *statistics, void *event, s_statistics_task **out)
{
	if (this == 0)
		return 0x80150005;
	byte id[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	id[0] = (byte)(function_3a0fb8() << 4);
	for (dword i = 0; i < count; i++)
		statistics[i].wanted = 1;
	return function_3b38a3(*(qword *)id, a, b, c, d, count, statistics, event, out);
}

HRESULT c_client::function_3b3b0f(qword id, dword a, dword b, dword c, dword d, dword count, s_statistic *statistics, void *event, s_statistics_task **out)
{
	if (this == 0)
		return 0x80150005;
	if (FAILED(function_3b303d(id, 0)))
		return 0x80155100;
	return function_3b38a3(id, a, b, c, d, count, statistics, event, out);
}

HRESULT c_client::function_3b3b64(dword view, dword row_count, dword count, const s_statistic *statistics, dword answer_limit, void *event, s_statistics_task **out)
{
	if (this == 0)
		return 0x80150005;
	return function_3b399f(view, row_count, count, statistics, answer_limit, event, out);
}

HRESULT c_client::function_3b3b7a(qword id, void *event, s_statistics_task **out)
{
	if (this == 0)
		return 0x80150005;
	s_statistic statistic;
	statistic.id = 0;
	statistic.value = id;
	return function_3b399f(-1, 1, 1, &statistic, 0x118, event, out);
}

c_texts *c_texts::function_3b3bb9(c_client *client_, dword title_id_)
{
	first = 0;
	client = client_;
	title_id = title_id_;
	current = 0;
	count = 0;
	used = 0;
	file = 0;
	file_task = 0;
	failures = 0;
	request = 0;
	request_size = 0;
	body = 0;
	next_id = 0;
	answer_size = 0;
	answer_position = 0;
	state = 7;
	memset(items, 0, sizeof(items));
	memset(texts, 0, sizeof(texts));
	return this;
}

void c_texts::function_3b3c31()
{
	if (current == 0 && first != 0)
	{
		current = first;
		state = 7;
	}
	if (current != 0)
		function_2d61cb(current->event);
}

HRESULT c_texts::function_3b3c57()
{
	dword i = count;
	if (i == 0)
		return 0x8000ffff;
	for (; i > 0; i--)
		if (items[i].id == title_id)
			break;
	dword size = 0;
	wchar *text = items[i].text;
	if (text != 0)
	{
		size = (wcslen(text) + 1) * 2;
		memmove(text, size + (byte *)text, texts + used - (byte *)text - size);
		for (dword j = 0; j < count; j++)
			if (items[j].text > text)
				items[j].text = (wchar *)((byte *)items[j].text - size);
	}
	else
		size = 0;
	memmove(&items[i], &items[i + 1], (count - i - 1) * sizeof(s_text));
	used -= size;
	count--;
	return 0;
}

HRESULT c_texts::function_3b3d12(s_text_task *task)
{
	s_text_task *before = 0;
	s_text_task *place = first;
	while (place != 0 && place != task)
	{
		before = place;
		place = place->next;
	}
	if (place == 0)
		return 0x8000ffff;
	if (before != 0)
		before->next = place->next;
	else
		first = place->next;
	place->next = 0;
	if (task == current)
	{
		if (file_task != 0)
		{
			client->function_3b0670(file_task);
			file_task = 0;
		}
		if (file != 0)
		{
			client->function_3bf685(file);
			file = 0;
		}
		if (request != 0)
		{
			client->function_3b0670(request);
			request = 0;
		}
		current = 0;
		function_3b3c31();
	}
	return first == 0;
}

HRESULT c_texts::function_3b3db2(dword id, word language)
{
	if (count >= 100)
	{
		HRESULT result = function_3b3c57();
		if (FAILED(result))
			return result;
	}
	memmove(&items[1], items, count * sizeof(s_text));
	items[0].id = id;
	items[0].language = language;
	items[0].text = 0;
	count++;
	return 0;
}

HRESULT c_texts::function_3b3dfc(dword id, word language, const wchar *text)
{
	dword size = (wcslen(text) + 1) * 2;
	if (used + size > sizeof(texts))
	{
		HRESULT result = function_3b3c57();
		if (FAILED(result))
			return result;
	}
	for (dword i = 0; i < count; i++)
	{
		if (items[i].id == id && items[i].language == language)
		{
			memcpy(texts + used, text, size);
			items[i].text = (wchar *)(texts + used);
			used += size;
			return 0;
		}
	}
	return 1;
}

void c_client::function_3b3e92(s_text_task *task)
{
	if (texts->function_3b3d12(task) == 1)
	{
		function_3c20d2(texts, 0x802b);
		texts = 0;
	}
	function_3c20d2(task, 0x802c);
}

HRESULT c_texts::function_3b3ed6(dword id, word language, dword size, wchar *out)
{
	for (dword i = 0; i < count; i++)
	{
		if (items[i].id == id && items[i].language == language)
		{
			if (items[i].text != 0)
			{
				wcsncpy(out, items[i].text, size);
				out[size - 1] = 0;
			}
			else
				*out = 0;
			if (i > 0)
			{
				s_text text = items[i - 1];
				items[i - 1] = items[i];
				items[i] = text;
			}
			return 0;
		}
	}
	*out = 0;
	HRESULT result = function_3b3db2(id, language);
	if (SUCCEEDED(result))
		function_3b3c31();
	return result;
}

HRESULT c_texts::function_3b3f83(s_text_task *task)
{
	HRESULT result = 0;
	long found = 0;
	dword i;
	if (task != current)
		return 0;
	switch (state)
	{
	case 0:
		result = client->function_3c0ff8(7, 0, task->event, 1, &file, &file_task);
		if (FAILED(result))
			break;
		state = 1;
	case 1:
	{
		long missing = 0;
		result = client->function_3b065b(file_task);
		if (result != 0x1500f0)
			break;
		for (i = 0; i < count; i++)
		{
			if (items[i].text == 0)
			{
				memset(&record, 0, sizeof(record));
				record.id = items[i].id;
				record.language = items[i].language;
				memset(&query, 0, sizeof(query));
				query.key = &record;
				query.data = &record;
				query.data_size = sizeof(record);
				result = client->function_3c048b(file, &query);
				if (FAILED(result))
					goto failed;
				if (query.found != 0 && query.size != 0)
				{
					result = client->function_3c0936(file, file_task, &query);
					if (FAILED(result))
						goto failed;
					state = 2;
					break;
				}
				if (failures < 2)
					missing = 1;
				else
					function_3b3dfc(record.id, record.language, (const wchar *)L"");
			}
		}
		if (i >= count)
		{
			if (missing && failures < 2)
				state = 3;
			else
			{
				result = client->function_3c0596(file, file_task);
				file = 0;
				if (FAILED(result))
					goto failed;
				state = 6;
			}
			function_2d61cb(task->event);
			break;
		}
	}
	case 2:
		result = client->function_3b065b(file_task);
		if (result != 0x1500f0)
			break;
		result = function_3b3dfc(record.id, record.language, record.text);
		if (FAILED(result))
			goto failed;
		if (record.text[0] != 0)
			found = 1;
		state = 1;
		function_2d61cb(task->event);
		break;
	case 3:
	{
		dword limit = sizeof(answer_buffer);
		body = (s_text_request *)request_buffer;
		next_id = ((s_text_request *)request_buffer)->ids;
		request_size = 6;
		body->version = 1;
		body->count = 0;
		body->language = 0;
		for (dword i = 0; i < count; i++)
		{
			if (body->count >= 4)
				break;
			if (items[i].text == 0 && (body->count == 0 || body->language == items[i].language))
			{
				request_size += 4;
				body->language = items[i].language;
				body->count++;
				*next_id = items[i].id;
				next_id++;
			}
		}
		if (body->count == 0)
		{
			state = 1;
			function_2d61cb(task->event);
			break;
		}
		result = client->function_3ba54a(2, 0, "/msgserver/msgserver.ashx", answer_buffer, &limit, 0, 0, request_buffer, request_size, 60000, task->event, 1, &request);
		if (FAILED(result))
		{
			failures++;
			break;
		}
		next_id = ((s_text_request *)request_buffer)->ids;
		state = 4;
	}
	case 4:
	{
		byte *data = 0;
		dword status = 0;
		dword size = 0;
		qword total, position;
		result = client->function_3b065b(request);
		if (FAILED(result))
			failures++;
		if (result != 0x1500f0)
			break;
		result = client->function_3b9d63(request, &data, &size, &total, &position, &status, 0);
		if (FAILED(result) || data == 0 || status != 200)
		{
			failures++;
			goto done;
		}
		answer = data;
		answer_size = size;
		answer_position = 0;
		client->function_3b0670(request);
		request = 0;
		if (answer_size < 2 || *(word *)answer != body->count)
		{
			failures++;
			state = 1;
			function_2d61cb(task->event);
			break;
		}
		answer_position += 2;
		state = 5;
	}
	case 5:
		result = client->function_3b065b(file_task);
		if (result != 0x1500f0)
			break;
		if (answer_size > answer_position && answer_size - answer_position >= 2)
		{
			word *length = (word *)(answer + answer_position);
			answer_position += 2;
			if (answer_size - answer_position >= *length && (byte *)next_id < (byte *)body + request_size)
			{
				memset(&record, 0, sizeof(record));
				record.id = *next_id;
				record.language = body->language;
				record.text[MultiByteToWideChar(65001, 0, (char *)answer_buffer + answer_position, *length, record.text, 0x27)] = 0;
				answer_position += *length;
				next_id++;
				result = function_3b3dfc(record.id, record.language, record.text);
				if (FAILED(result))
					goto failed;
				if (record.text[0] != 0)
				{
					found = 1;
					result = client->function_3c10f5(file, file_task, &record, &record, 1);
					if (FAILED(result))
						goto failed;
				}
				state = 5;
				function_2d61cb(task->event);
				break;
			}
		}
		else if (answer_size != answer_position)
			failures++;
		else
			failures = 0;
		state = 1;
		function_2d61cb(task->event);
		break;
	case 6:
		result = client->function_3b065b(file_task);
		if (result != 0x1500f0)
			break;
		client->function_3b0670(file_task);
		file_task = 0;
		state = 7;
	case 7:
		for (i = 0; i < count; i++)
		{
			if (items[i].text == 0)
			{
				state = 0;
				function_2d61cb(task->event);
				break;
			}
		}
		break;
	default:
		return 0;
	}
done:
	if (FAILED(result))
		goto failed;
	if (found)
		return 0x1500f1;
	return 0;
failed:
	if (file_task != 0)
	{
		client->function_3b0670(file_task);
		file_task = 0;
	}
	if (file != 0)
	{
		client->function_3bf685(file);
		file = 0;
	}
	if (request != 0)
	{
		client->function_3b0670(request);
		request = 0;
	}
	state = 7;
	return 0;
}

HRESULT c_client::function_3b45fc(dword id, word language, dword size, wchar *out)
{
	if (this == 0)
		return 0x80150005;
	HRESULT result = 0;
	if (id != 0 && texts != 0)
		result = texts->function_3b3ed6(id, language, size, out);
	else if (size > 0)
		*out = 0;
	return result;
}

HRESULT c_client::function_3b4630(s_text_task *task)
{
	return texts->function_3b3f83(task);
}

HRESULT c_client::function_3b463b(void *event, s_text_task **out)
{
	if (this == 0)
		return 0x80150005;
	HRESULT result = 0;
	*out = 0;
	s_text_task *task = (s_text_task *)function_3c209b(sizeof(s_text_task), 0x802c);
	if (task == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	function_3b064a(task);
	task->next = 0;
	task->run = &c_client::function_3b4630;
	task->cleanup = &c_client::function_3b3e92;
	task->event = event;
	if (texts == 0)
	{
		texts = (c_texts *)function_3c209b(sizeof(c_texts), 0x802b);
		if (texts == 0)
		{
			result = 0x8007000e;
			goto done;
		}
		texts->function_3b3bb9(this, title_id);
	}
	texts->add(task);
	*out = task;
	task = 0;
done:
	if (task != 0)
		function_3c20d2(task, 0x802c);
	return result;
}

dword __stdcall function_3b46fc(dword kind)
{
	dword result;
	switch (kind)
	{
	case 0x407:
		result = 0;
		break;
	case 0x412:
		result = 3;
		break;
	case 0x413:
		result = 4;
		break;
	default:
		result = 1;
		break;
	}
	return result;
}

dword __stdcall function_3b4722(dword)
{
	return 2;
}

dword __stdcall function_3b4728(dword other, dword kind)
{
	return other == 0 ? function_3b46fc(kind) : 2;
}

long c_client::function_3b4740(dword title)
{
	return title == title_id;
}

long c_client::function_3b474f(dword title)
{
	return ((title_id ^ title) & 0xffff0000) == 0;
}
