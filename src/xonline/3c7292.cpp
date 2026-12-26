// Online library: names of files on the storage server (making and checking them), the task that puts together the request for a
// file, folders of downloaded content on the disk with their sizes, and looking up the server that a name stands for.
// @flags /O1 /Oi
#include "xl.h"
#include <xboxkrnl/xboxkrnl.h>
// @symbol _memmove 0x320890

typedef unsigned short wchar;

#pragma pack(push, 4)
struct s_time { dword low, high; };
union s_large { struct { dword low, high; }; qword value; };
struct s_file_attributes { dword attributes; s_time created; s_time accessed; s_time written; dword size_high; dword size; };
struct s_find_data { dword attributes; s_time created; s_time accessed; s_time written; dword size_high; dword size; dword reserved[2]; char name[0x104]; char short_name[14]; };

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	unsigned int strlen(const char *);
	char *strcpy(char *, const char *);
	char *strcat(char *, const char *);
	char *__cdecl strncpy(char *, const char *, unsigned int);
	unsigned int __cdecl wcslen(const wchar *);
	wchar *__cdecl wcscat(wchar *, const wchar *);
	wchar *__cdecl wcscpy(wchar *, const wchar *);
	wchar *__cdecl wcschr(const wchar *, wchar);
	wchar *__cdecl wcsncpy(wchar *, const wchar *, unsigned int);
	wchar __cdecl towlower(wchar);
	int __cdecl swprintf(wchar *, const wchar *, ...);
	char *__stdcall lstrcpynA(char *, const char *, int);
	dword __stdcall GetLastError();
	int __stdcall CloseHandle(void *);
	void *__stdcall FindFirstFileA(const char *, s_find_data *);
	int __stdcall FindNextFileA(void *, s_find_data *);
	int __stdcall CompareFileTime(const s_time *, const s_time *);
	int __stdcall GetFileAttributesExA(const char *, int, s_file_attributes *);
	int __stdcall GetDiskFreeSpaceExA(const char *, qword *, qword *, qword *);
	int __stdcall MultiByteToWideChar(dword, dword, const char *, int, wchar *, int);
	int __stdcall XRemoveContent(const char *path);
	int __stdcall XGetContentInstallLocationFromIDs(dword title_id, qword id, char *path);
}

struct __single_inheritance c_client;
struct s_range;
struct s_file_task;
struct s_resolve_task;

struct s_address { dword id; dword address; word port; word unknown_a; };

struct s_server { dword address; word port; word unknown_6; dword unknown_8; };

struct s_stream                   // where the body comes from, and who is told
{
	void (*more)();
	void (*received)();           // 0x4
	void (*notify)();             // 0x8
	void (*close)();              // 0xc
	void *before;                 // 0x10
	void *block;                  // 0x14
	void *after;                  // 0x18
};

struct s_wait_task { void (*run)(); void *cleanup; void *event; long state; };

struct s_request                  // 0x150 bytes: a web request
{
	void *run;                    // 0x0
	void *cleanup;                // 0x4
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	HRESULT final;                // 0x10
	dword state;                  // 0x14
	union { dword flags; byte flag_bytes[4]; };  // 0x18
	dword timeout;                // 0x1c
	dword started;                // 0x20
	long method;                  // 0x24
	dword delay;                  // 0x28
	dword number;                 // 0x2c
	s_address address;            // 0x30
	byte unknown_3c[0x10];
	const void *body;             // 0x4c
	dword body_size;              // 0x50
	byte unknown_54[0xa8 - 0x54];
	dword used;                   // 0xa8
	byte *data;                   // 0xac
	byte *buffer;                 // 0xb0
	dword buffer_size;            // 0xb4
	byte unknown_b8[0xd0 - 0xb8];
	qword total;                  // 0xd0
	qword done;                   // 0xd8
	qword sent;                   // 0xe0
	qword size;                   // 0xe8
	byte unknown_f0[0xf8 - 0xf0];
	char *reply;                  // 0xf8
	dword reply_used;             // 0xfc
	dword reply_size;             // 0x100
	s_stream stream;              // 0x104
	byte unknown_120[0x140 - 0x120];
	s_wait_task wait;             // 0x140
};

struct s_range                    // puts together the request for a file: its name, then the proofs of the right to read it
{
	HRESULT (c_client::*run)(s_range *);
	void (c_client::*cleanup)(s_range *);
	void *event;                  // 0x8
	void *name_task;              // 0xc
	void *rights_task;            // 0x10
	s_request *request;           // 0x14
	dword user;                   // 0x18
	const char *url;              // 0x1c
	char *body;                   // 0x20
	dword size;                   // 0x24
	dword space;                  // 0x28
};

struct s_file_task
{
	s_request request;
	s_range range;                // 0x150
};

struct s_mirror                   // 0x1f8 bytes: another server for the package
{
	word field_0;
	word length;
	char url[0x1f4];
};

struct s_mirror_list              // the answer to a question for servers
{
	word field_0;
	word count;                   // 0x2
	dword size;                   // 0x4
	dword needed;                 // 0x8
	dword folder_id;              // 0xc
	byte key[16];                 // 0x10
	byte public_key[0x11c];       // 0x20
	s_mirror first;               // 0x13c: each as long as its text
};

struct s_install                  // the transfer that brings a package, with the package
{
	byte unknown_000[0x30];
	s_address address;            // 0x30
	byte unknown_3c[0x29c - 0x3c];
	dword title_id;               // 0x29c
	qword id;                     // 0x2a0
	byte unknown_2a8[4];
	char url[0x200];              // 0x2ac
	byte key[16];                 // 0x4ac
	byte public_key[0x11c];       // 0x4bc
	byte unknown_5d8[0x5f4 - 0x5d8];
	dword folder_id;              // 0x5f4
	dword total;                  // 0x5f8
	dword field_5fc;
	dword mirror_count;           // 0x600
	dword mirror;                 // 0x604
	byte unknown_608[0x21e9c - 0x608];
	s_mirror mirrors[65];         // 0x21e9c
	byte unknown_29e94[0x29fb4 - 0x29e94];
	dword needed;                 // 0x29fb4
	dword missing;                // 0x29fb8
};

struct s_file_name                // the server name of a file
{
	byte unknown_00[0x18];
	dword size;                   // 0x18
	byte body[4];                 // 0x1c
};

struct s_record                   // 0x94 bytes: a name with the server it stands for
{
	wchar name[0x40];
	s_server server;              // 0x80
	s_time expires;               // 0x8c
};

struct s_query { dword found; dword size; void *key; dword data_size; void *data; };

#pragma pack(push, 1)
struct s_resolve_answer           // 0x416 bytes
{
	s_server server;
	s_time expires;               // 0xc
	word name_length;             // 0x14
	char name[0x400];             // 0x16
};
#pragma pack(pop)

struct s_resolve_task             // 0x628 bytes
{
	void *run;
	void *cleanup;
	void *event;                  // 0x8
	s_request *request;           // 0xc
	dword state;                  // 0x10
	HRESULT result;               // 0x14
	long request_pooled;          // 0x18
	long pooled;                  // 0x1c
	word length;                  // 0x20
	char text[0xdf - 0x22];       // 0x22
	s_resolve_answer answer;      // 0xdf
	void *file_task;              // 0x4f8
	s_record record;              // 0x4fc
	wchar name[0x40];             // 0x590
	void *file;                   // 0x610
	s_query query;                // 0x614
};
#pragma pack(pop)

#pragma pack(push, 1)
struct s_name                     // how a file is called: this, then the name, then what depends on the kind of request
{
	word what;                    // 0x0
	word version;                 // 0x2
	dword service;                // 0x4
	long team;                    // 0x8
	qword user_id;                // 0xc
	dword machine[2];             // 0x14
	word length;                  // 0x1c
};

struct s_name_write { dword zero[2]; s_time time; dword field_10; word extra; };     // 0x16 bytes
struct s_name_read { dword zero[2]; word extra; };                                   // 0xa bytes

struct s_file_head                // 0x90 bytes
{
	dword title_id;               // 0x0
	dword field_4;
	byte guest;                   // 0x8
	byte kind;                    // 0x9
	dword field_a;
	byte hash[0x14];              // 0xe
	byte unknown_22[100];
	dword disk_size;              // 0x86
	word field_8a;
	dword size;                   // 0x8c
};

struct s_range_head               // 0x19 bytes
{
	dword title_id;               // 0x0
	dword field_4;
	byte guest;                   // 0x8
	dword field_9;
	dword field_d;
	s_time time;                  // 0x11
};
#pragma pack(pop)

struct s_user { qword id; byte flags; byte guest; byte unknown_0a[0x70 - 0xa]; };

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	dword field_8;
	byte unknown_0c[0x1850 - 0xc];
	dword field_1850;

	HRESULT function_3c737a(dword kind);
	HRESULT function_3c7394(long kind, word what, dword user, const char *name, byte file_kind, dword field_a, dword first, dword second, const s_time *time, const byte *hash, byte *out, dword *size);
	HRESULT function_3c75b1(dword kind, const char *name, char *out, dword *size);
	HRESULT function_3c7761(void *task, s_address *out);
	HRESULT function_3c77a3(s_range *task);
	void function_3c791a(s_file_task *task);
	HRESULT function_3c7955(long kind, dword user, char *out, dword *size, void *event, void **task);
	HRESULT function_3c79f2(long kind, qword user_id, qword team_id, const wchar *name, wchar *out, dword *size);
	HRESULT function_3c7b28(long kind, dword user, s_file_task *task, const wchar *name, char *file, dword file_size, dword space, dword head_size, const char *url, byte *body, dword body_size, const void *data, dword size, dword flags, dword timeout, void *event, s_range *range, HRESULT (c_client::*run)(s_range *), void (*close)(), void (*received)());
	HRESULT function_3c817c(void *file, dword size);
	HRESULT function_3c81d1(const char *text, dword length, qword *out);
	HRESULT function_3c8296(s_install *task, const byte *data, dword size);
	void function_3c8489(s_resolve_task *task);
	HRESULT function_3c850a(s_resolve_task *task, s_server *out);
	HRESULT function_3c85d2(s_resolve_task *task);

	void function_3a08e5(dword *out);
	s_user *function_3a0f6c();
	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	void function_3b0670(void *task);
	HRESULT function_3ae9ae(dword mask, char *buffer, dword *size);
	HRESULT function_3afcc9(dword mask, void *event, s_request *target, char *out, dword size, void **task);
	HRESULT function_3b99e0(const char *path, const char *headers, dword headers_size, const void *body, dword size, s_request *request);
	HRESULT function_3ba40f(dword service, long, const char *path, void *reply, dword reply_size, const char *headers, dword headers_size, const void *body, dword body_size, dword timeout, void *event, s_request *request, void *options, void *before);
	void function_3ba6a3(word *length, char *out, const wchar *text);
	HRESULT function_3bec86(void *file, long (__stdcall *compare)(const wchar *, const wchar *));
	void function_3bf685(void *file);
	HRESULT function_3c048b(void *file, s_query *query);
	HRESULT function_3c04ed(void *file, s_query *query);
	HRESULT function_3c0540(void *file, s_query *query);
	HRESULT function_3c0596(void *file, void *task);
	HRESULT function_3c10f5(void *file, void *task, const void *key, const void *data, long);
	HRESULT function_3c1515(dword service, const char *path, dword address, byte *out, dword *size, const char *headers, dword headers_size, qword length, dword flags);
	HRESULT function_3c17a8(const char *url, dword length, const char **path, dword *path_length);
	HRESULT function_3c17e0(const char *url, dword length, dword *address, word *port);
	void function_3c1f83(s_request *request);
	void function_3c20d2(void *, dword tag);
	void *function_3c20f9(dword size, dword tag);
	void function_3c210d(void *);
	HRESULT function_3c8a68(dword id, dword *address);
	HRESULT function_3c8ab3(const wchar *name, long, long, void *event, void **task);
	__forceinline HRESULT write_head(s_request *request, const char *url, qword length)
	{
		request->used = request->buffer_size;
		return function_3c1515(request->address.id, url, request->address.address, request->buffer, &request->used, 0, 0, length, request->flags);
	}
	__forceinline HRESULT write_head2(dword service, const char *url, dword address, byte *buffer, dword size, dword *used, qword length, dword flags)
	{
		*used = size;
		return function_3c1515(service, url, address, buffer, used, 0, 0, length, flags);
	}
	__forceinline HRESULT write_head3(s_request *request, const char *url, const char *headers, dword headers_size, qword length)
	{
		request->used = request->buffer_size;
		return function_3c1515(request->address.id, url, request->address.address, request->buffer, &request->used, headers, headers_size, length, request->flags);
	}
};

int __cdecl function_3c1133(char *out, dword size, const char *format, ...);
void __stdcall function_2d61cb(void *event);
void __stdcall function_3303f3(s_time *time);
void function_3b9b4f();
void function_3b9b7b();
void function_3b9b80();
void function_3b9be5();

extern const char *const data_56c570[6];      // folders by kind
extern const char *data_56c6fc;
extern dword data_56c700;

#define LAST_ERROR() HRESULT_FROM_WIN32(GetLastError())
#define TOO_SMALL 0x8007007a
#define BAD_NAME 0x8015c005
#define BAD_KIND 0x8015c009
#define DONE 0x1500f0
#define NOT_FOUND 0x1500f1
#define IS_FOLDER 0x10

HRESULT __stdcall function_3c7292(const byte *name, dword *size)
{
	HRESULT result;
	dword length = sizeof(s_name);
	if (*size < length)
	goto bad;
	length = ((s_name *)name)->length + sizeof(s_name);
	if (length > *size)
	goto bad;
	dword extra;
	switch (((s_name *)name)->what)
	{
	case 1:
		name += length;
		length += sizeof(s_name_write);
		if (length > *size)
		goto bad;
		extra = ((s_name_write *)name)->extra;
		break;
	case 2:
		name += length;
		length += sizeof(s_name_read);
		if (length > *size)
		goto bad;
		extra = ((s_name_read *)name)->extra;
		break;
	default:
		return 50;
	}
	length += extra;
	if (length > *size)
		goto bad;
	if (length != *size)
	{
bad:
		result = BAD_NAME;
	}
	else
		result = 0;
	*size = length;
	return result;
}

HRESULT __stdcall function_3c72f2(s_file_name *name)
{
	return function_3c7292(name->body, &name->size);
}

// the part of a path behind the last slash
HRESULT __stdcall function_3c7306(const char *path, char *out, dword *size)
{
	dword length = strlen(path);
	for (const char *at = path + length - 1; at >= path; at--)
	{
		if (*at == '/')
		{
			length = length - (at - path);
			if (length < *size)
				strcpy(out, at + 1);
			*size = length;
			return 0;
		}
	}
	return 0x8015c008;
}

HRESULT __stdcall function_3c7357(s_file_name *name, dword *size)
{
	if (name->size > 0x198)
		return BAD_NAME;
	*size = name->size + 0x1c;
	return 0;
}

HRESULT c_client::function_3c737a(dword kind)
{
	if (kind > 0 && kind <= 5)
		return 0;
	return BAD_KIND;
}

HRESULT c_client::function_3c7394(long kind, word what, dword user, const char *name, byte file_kind, dword field_a, dword first, dword second, const s_time *time, const byte *hash, byte *out, dword *size)
{
	HRESULT result = 0;
	s_user *users;
	byte guest;
	long team = 0;
	dword length = strlen(name);
	if (kind == 3)
		team = 1;
	if (*size >= sizeof(s_name))
	{
		s_name *head = (s_name *)out;
		head->what = what;
		head->version = 1;
		head->service = 15;
		head->team = team;
		function_3a08e5(head->machine);
		users = function_3a0f6c();
		if (users == 0)
			return 0x80150003;
		if (user >= 4)
			return 0x80151006;
		head->user_id = users[user].id;
		guest = users[user].guest;
		head->length = (word)length;
	}
	dword total = length + sizeof(s_name);
	byte *const &text = out + sizeof(s_name);
	if (total <= *size)
		memcpy(text, name, length);
	if (what == 1)
	{
		s_name_write *write = (s_name_write *)(out + total);
		total += sizeof(s_name_write);
		if (total <= *size)
		{
			memset(write->zero, 0, sizeof(write->zero));
			write->time = *time;
			write->extra = 0;
			write->field_10 = 100000000;
		}
	}
	else
	{
		s_name_read *read = (s_name_read *)(out + total);
		total += sizeof(s_name_read);
		if (total <= *size)
		{
			memset(read->zero, 0, sizeof(read->zero));
			read->extra = 0;
		}
	}
	switch (what)
	{
	case 1:
		{
			s_file_head *head = (s_file_head *)(out + total);
			total += sizeof(s_file_head);
			if (total <= *size)
			{
				head->title_id = field_1850;
				head->field_4 = field_8;
				head->kind = file_kind;
				head->field_a = field_a;
				head->disk_size = first;
				head->size = second;
				head->guest = users[user].guest;
				head->field_8a = 0;
				if (hash != 0)
					memcpy(head->hash, hash, sizeof(head->hash));
				else
					memset(head->hash, 0, sizeof(head->hash));
				memset(head->unknown_22, 0, sizeof(head->unknown_22));
			}
		}
		break;
	case 2:
	case 4:
		{
			s_range_head *head = (s_range_head *)(out + total);
			total += sizeof(s_range_head);
			if (total <= *size)
			{
				head->title_id = field_1850;
				head->field_4 = field_8;
				head->guest = guest;
				head->field_9 = first;
				head->field_d = second;
				if (time != 0)
					head->time = *time;
				else
					memset(&head->time, 0, sizeof(head->time));
			}
		}
		break;
	case 3:
		{
			dword *head = (dword *)(out + total);
			total += 8;
			if (total <= *size)
			{
				head[0] = field_1850;
				head[1] = field_8;
			}
		}
		break;
	}
	if (total > *size)
		result = TOO_SMALL;
	*size = total;
	return result;
}

__forceinline void copy_text(char *out, const char *text)
{
	while ((*out++ = *text++) != 0)
		;
}

HRESULT c_client::function_3c75b1(dword kind, const char *name, char *out, dword *size)
{
	HRESULT result = function_3c737a(kind);
	if (FAILED(result))
		return result;
	if (kind > 0 && kind <= 5)
	{
		const char *folder = data_56c570[kind];
		dword length = strlen(folder);
		dword left;
		if (length >= *size)
			left = 0;
		else
		{
			left = *size - length;
			const char *from = folder;
			char *to = out;
			char c;
			do
			{
				c = *from++;
				*to++ = c;
			}
			while (c != 0);
		}
		result = function_3c7306(name, out + length, &left);
		length += left;
		if (SUCCEEDED(result))
		{
			if (length > *size)
				result = TOO_SMALL;
			else
				*(word *)(out + length - 1) = '\\';
		}
		*size = length;
	}
	else
		result = BAD_KIND;
	return result;
}

// removes the oldest package when there are too many; 1 = there are more
HRESULT __stdcall function_3c7640(dword limit, long)
{
	HRESULT result = 0;
	dword count = 0;
	s_find_data oldest;
	s_find_data found;
	char path[0x200];
	oldest.created.low = 0xffffffff;
	oldest.created.high = 0xffffffff;
	void *handle = FindFirstFileA("t:\\$y\\*.*", &found);
	if (handle != (void *)-1)
	{
		do
		{
			if (found.attributes & IS_FOLDER)
			{
				count++;
				if (CompareFileTime(&found.created, &oldest.created) < 0)
					oldest = found;
			}
		}
		while (FindNextFileA(handle, &found));
		CloseHandle(handle);
		if (count > limit)
		{
			strcpy(path, "t:\\$y\\");
			strcat(path, oldest.name);
			if (!XRemoveContent(path))
				result = LAST_ERROR();
			else
				count--;
			if (count > limit)
				result = 1;
		}
	}
	return result;
}

HRESULT c_client::function_3c7761(void *task, s_address *out)
{
	s_server server;
	HRESULT result = function_3c850a((s_resolve_task *)task, &server);
	if (SUCCEEDED(result))
	{
		out->port = server.port;
		out->unknown_a = 0;
		out->id = 15;
		result = function_3c8a68(server.address, &out->address);
	}
	return result;
}

HRESULT c_client::function_3c77a3(s_range *task)
{
	HRESULT result = 0;
	if (task->name_task != 0)
	{
		result = function_3b065b(task->name_task);
		if (result != 0)
		{
			if (FAILED(result))
				goto done;
			result = function_3c7761(task->name_task, &task->request->address);
			if (FAILED(result))
				goto done;
			function_3b0670(task->name_task);
			task->name_task = 0;
		}
	}
	if (task->rights_task != 0)
	{
		result = function_3b065b(task->rights_task);
		if (result != 0)
		{
			if (FAILED(result))
				goto done;
			s_request *request = task->request;
			dword added = task->space - task->size;
			result = function_3ae9ae(1 << task->user, task->body + task->size, &added);
			if (FAILED(result))
				goto done;
			function_3b0670(task->rights_task);
			task->rights_task = 0;
			request->used = request->buffer_size;
			result = function_3c1515(request->address.id, task->url, request->address.address, request->buffer, &request->used, 0, 0, request->size + task->size + added, request->flags);
			if (FAILED(result))
				goto done;
			memcpy(request->buffer + request->used, task->body, task->size + added);
			request->used += task->size + added;
			if (request->used > request->buffer_size)
			{
				result = TOO_SMALL;
				goto done;
			}
		}
	}
	if (task->name_task == 0 && task->rights_task == 0)
		result = DONE;
done:
	return result;
}

__forceinline void release(c_client *client, void **task)
{
	if (*task != 0)
	{
		client->function_3b0670(*task);
		*task = 0;
	}
}

void c_client::function_3c791a(s_file_task *task)
{
	release(this, &task->range.name_task);
	release(this, &task->range.rights_task);
}

HRESULT c_client::function_3c7955(long kind, dword user, char *out, dword *size, void *event, void **task)
{
	HRESULT result = 0;
	dword space = *size;
	*task = 0;
	if (kind == 3)
	{
		dword mask = 1 << user;
		result = function_3ae9ae(mask, out, size);
		if (result == 0x80152102)
		{
			result = function_3afcc9(mask, event, 0, out, space, task);
			if (FAILED(result))
				goto failed;
			result = 0x80152102;
			goto done;
		}
		if (FAILED(result))
			goto failed;
		if (*size > space)
		{
			result = TOO_SMALL;
			goto failed;
		}
		result = 0;
		goto done;
failed:
		if (*task != 0)
		{
			function_3b0670(*task);
			*task = 0;
		}
	}
	else
		*size = 0;
done:
	return result;
}

HRESULT c_client::function_3c79f2(long kind, qword user_id, qword team_id, const wchar *name, wchar *out, dword *size)
{
	HRESULT result = 0;
	if (this == 0)
		return 0x80150005;
	const wchar *format;
	dword length;
	switch (kind)
	{
	case 3:
		format = L"//tteam.%08x/u:%016I64x/%08x/%016I64x/";
		length = wcslen(format) + 24;
		if (out != 0 && length < *size)
			swprintf(out, format, field_1850, team_id, field_1850, user_id);
		break;
	case 4:
		format = L"//title.%08x/t:%08x/";
		length = wcslen(format) + 8;
		if (out != 0 && length < *size)
			swprintf(out, format, field_1850, field_1850);
		break;
	case 5:
		format = L"//tuser.%08x/u:%016I64x/%08x/";
		length = wcslen(format) + 16;
		if (out != 0 && length < *size)
			swprintf(out, format, field_1850, user_id, field_1850);
		break;
	case 1:
		result = BAD_KIND;
		goto done;
	case 2:
		result = BAD_KIND;
		goto done;
	default:
		result = BAD_KIND;
		goto done;
	}
	length += wcslen(name) + 1;
	if (length <= *size)
	{
		if (out != 0)
			wcscat(out, name);
	}
	else
		result = TOO_SMALL;
	*size = length;
done:
	return result;
}

HRESULT c_client::function_3c7b28(long kind, dword user, s_file_task *task, const wchar *name, char *file, dword file_size, dword space, dword head_size, const char *url, byte *body, dword body_size, const void *data, dword size, dword flags, dword timeout, void *event, s_range *range, HRESULT (c_client::*run)(s_range *), void (*close)(), void (*received)())
{
	if (this == 0)
		return 0x80150005;
	HRESULT result;
	dword length;
	s_request *request = &task->request;
	function_3b064a(request);
	request->method = -1;
	request->event = event;
	request->buffer = body;
	request->buffer_size = body_size;
	request->timeout = timeout;
	request->wait.run = function_3b9be5;
	request->wait.state = 0;
	request->result = 0;
	request->sent = 0;
	request->done = 0;
	request->total = 0;
	request->delay = 0;
	if (head_size > 0)
	{
		request->flag_bytes[2] |= 8;
		request->reply = file;
		request->reply_used = 0;
		request->reply_size = head_size;
	}
	function_3b064a(range);
	range->event = event;
	range->run = run;
	range->user = user;
	range->url = url;
	range->body = file;
	range->size = file_size;
	range->space = space;
	range->cleanup = 0;
	range->request = request;
	function_3b064a(&request->wait);
	request->wait.event = event;
	request->wait.run = function_3b9be5;
	request->wait.state = 0;
	s_stream *stream = &request->stream;
	stream->more = function_3b9b4f;
	stream->received = received != 0 ? received : function_3b9b7b;
	stream->close = close;
	stream->block = &request->wait;
	stream->notify = function_3b9b80;
	stream->before = range;
	stream->after = 0;
	result = function_3c8ab3(name, 0, 1, event, &range->name_task);
	if (FAILED(result))
		goto failed;
	result = function_3c7955(kind, user, file + file_size, &space, event, &range->rights_task);
	if (SUCCEEDED(result))
	{
		length = file_size;
		length += space;
	}
	else if (result == 0x80152102)
		length = file_size;
	else
		goto failed;
	request->body = data;
	request->body_size = size;
	request->size = size;
	result = function_3b99e0(url, 0, 0, file, length, request);
	if (FAILED(result))
	{
failed:
		if (range->name_task != 0)
			function_3b0670(range->name_task);
		if (range->rights_task != 0)
			function_3b0670(range->rights_task);
	}
	return result;
}

HRESULT __stdcall function_3c7d1d(dword title_id, qword id, const char *name, dword which, dword *size, char *out)
{
	dword length;
	int made;
	switch (which)
	{
	case 0:
	case 1:
		length = 24;
		if (*size <= length)
			goto too_small;
		made = function_3c1133(out, *size, "%c:\\$c\\%016I64x\\", (char)(which == 1 ? 'u' : which == 0 ? 't' : 'd'), id);
		if (made < 0)
			goto too_small;
		*size = made;
		goto done;
	case 2:
		length = 33;
		if (*size <= length)
			goto too_small;
		made = function_3c1133(out, *size, "d:\\$c\\%08x\\%016I64x\\", title_id, id);
		if (made < 0)
			goto too_small;
		*size = made;
		goto done;
	case 3:
		length = 6;
		if (*size <= length)
			goto too_small;
		lstrcpynA(out, "t:\\$u\\", *size);
		*size = length;
		break;
	case 10:
		length = 6;
		if (*size <= length)
			goto too_small;
		lstrcpynA(out, "f:\\$u\\", *size);
		*size = length;
		break;
	case 4:
	case 5:
		length = 4;
		if (*size <= length)
			goto too_small;
		made = function_3c1133(out, *size, "y:\\");
		if (made < 0)
			goto too_small;
		*size = made;
		goto done;
	case 6:
		length = 6;
		if (*size <= length)
			goto too_small;
		lstrcpynA(out, "z:\\$t\\", *size);
		*size = length;
		break;
	case 7:
		length = 6;
		if (*size <= length)
			goto too_small;
		lstrcpynA(out, "z:\\$u\\", *size);
		*size = length;
		break;
	case 8:
		length = 3;
		if (*size <= length)
			goto too_small;
		lstrcpynA(out, "y:\\", *size);
		*size = length;
		break;
	case 9:
		length = 3;
		if (*size <= length)
			goto too_small;
		lstrcpynA(out, "d:\\", *size);
		*size = length;
		break;
	case 11:
		length = 23;
		if (*size <= length)
			goto too_small;
		made = function_3c1133(out, *size, "f:\\$c\\%016I64x\\", id);
		if (made < 0)
			goto too_small;
		*size = made;
		goto done;
	case 12:
		length = strlen(name);
		if (length >= *size)
		{
too_small:
			*size = length;
			return TOO_SMALL;
		}
		strcpy(out, name);
		*size = length;
		break;
	}
done:
	return 0;
}

HRESULT __stdcall function_3c7ef2(dword title_id, qword id, const char *folder, const char *name, dword which, dword *size, char *out)
{
	dword used = *size;
	dword length = strlen(name);
	HRESULT result = function_3c7d1d(title_id, id, folder, which, &used, out);
	if (SUCCEEDED(result))
	{
		*size -= used;
		if (*size <= length)
			result = TOO_SMALL;
		else
			lstrcpynA(out + used, name, *size);
	}
	*size = length + used;
	return result;
}

// how many clusters a folder takes
dword __stdcall function_3c7f64(const char *path, dword cluster_size, long deep)
{
	char text[0x208];
	s_find_data found;
	dword count = 1;
	if (function_3c1133(text, sizeof(text), "%s\\*.*", path) < 0)
		return 0;
	void *handle = FindFirstFileA(text, &found);
	if (handle == (void *)-1)
		return 0;
	do
	{
		if (!(found.attributes & IS_FOLDER))
			count += (found.size + cluster_size - 1) / cluster_size;
		else if (deep && found.name[0] != '.' && function_3c1133(text, sizeof(text), "%s\\%s", path, found.name) > 0)
			count += function_3c7f64(text, cluster_size, 1);
	}
	while (FindNextFileA(handle, &found));
	CloseHandle(handle);
	return count;
}

// is there room for a package, with what an older version of it takes now
HRESULT __stdcall function_3c8036(dword title_id, qword id, dword needed, dword *missing)
{
	HRESULT result = 0;
	char path[0x104];
	s_file_attributes attributes;
	if (!XGetContentInstallLocationFromIDs(title_id, id, path))
		return LAST_ERROR();
	s_large total;
	qword space;
	dword used = function_3c7f64(path, 0x4000, 1);
	if (used > 0)
	{
		dword length = strlen(path);
		if (length != 0 && path[length - 1] != '\\')
		{
			path[length] = '\\';
			path[length + 1] = 0;
		}
		strcat(path, "cache.xcd");
		if (GetFileAttributesExA(path, 0, &attributes))
		{
			total.high = attributes.size_high;
			total.low = attributes.size;
			total.value = (total.value + 0x3fff) >> 14;
			used -= total.low;
		}
		used--;
	}
	else
		needed += 20;
	if (GetDiskFreeSpaceExA("T:\\", &space, &total.value, 0))
	{
		qword left = (space >> 14) + used;
		if (left < needed)
		{
			result = 0x80070070;
			if (missing != 0)
				*missing = needed - (dword)left;
		}
	}
	return result;
}

HRESULT c_client::function_3c817c(void *file, dword size)
{
	IO_STATUS_BLOCK status_block;
	FILE_END_OF_FILE_INFORMATION information;
	information.EndOfFile.QuadPart = size;
	NTSTATUS status = NtSetInformationFile(file, &status_block, &information, sizeof(information), FileEndOfFileInformation);
	if (status < 0)
		return HRESULT_FROM_WIN32(RtlNtStatusToDosError(status));
	return 0;
}

// a number in hexadecimal digits
HRESULT c_client::function_3c81d1(const char *text, dword length, qword *out)
{
	HRESULT result;
	qword value = 0;
	if (length == 0)
		length = strlen(text);
	if (length > 16)
		goto bad;
	for (dword i = 0; i < length; i++)
	{
		qword digit = text[length - i - 1];
		if (digit >= '0' && digit <= '9')
			digit -= '0';
		else if (digit >= 'a' && digit <= 'f')
			digit -= 'a' - 10;
		else if (digit >= 'A' && digit <= 'F')
			digit -= 'A' - 10;
		else
		{
bad:
			result = 0x8007000d;
			goto done;
		}
		value |= digit << (i * 4);
	}
	*out = value;
	result = 0;
done:
	return result;
}

HRESULT c_client::function_3c8296(s_install *task, const byte *data, dword size)
{
	HRESULT result;
	long found = 0;
	s_mirror_list *list = (s_mirror_list *)data;
	if (list->count == 0)
	goto bad;
	memcpy(task->key, list->key, sizeof(task->key));
	memcpy(task->public_key, list->public_key, sizeof(task->public_key));
	task->folder_id = list->folder_id;
	task->total = list->size;
	task->field_5fc = task->needed = list->needed;
	result = function_3c8036(task->title_id, task->id, list->needed, &task->missing);
	if (FAILED(result))
		goto done;
	if (list->count > 16)
		list->count = 16;
	{
		s_mirror *out = task->mirrors;
		task->mirror_count = 0;
		task->mirror = 0;
		dword offset = 0x13c;
		for (dword i = 0; i < list->count; i++)
		{
			s_mirror *mirror = (s_mirror *)(data + offset);
			dword length = mirror->length;
			offset += length + 4;
			if (offset > size || mirror->length == 0 || mirror->length > 500 || data[offset - 1] != 0)
			goto bad;
			const char *path;
			dword path_length;
			dword address;
			word port;
			const char *url = mirror->url;
			length--;
			if (SUCCEEDED(function_3c17a8(url, length, &path, &path_length)) && path != url && path_length != 0)
			{
				length -= path_length;
				if (SUCCEEDED(function_3c17e0(url, length, &address, &port)))
				{
					if (!found)
					{
						memcpy(task->url, path, path_length);
						task->url[path_length] = 0;
						task->address.id = 0;
						task->address.unknown_a = 0;
						task->address.address = address;
						task->address.port = port;
						found = 1;
					}
					else
					{
						out->field_0 = mirror->field_0;
						out->length = mirror->length;
						strncpy(out->url, url, mirror->length + 1);
						out++;
						task->mirror_count++;
					}
				}
			}
		}
		if (found)
			result = 0;
		else
		{
bad:
			result = 0x8007000d;
		}
	}
done:
	return result;
}

void c_client::function_3c8489(s_resolve_task *task)
{
	release(this, &task->file_task);
	void **file = &task->file;
	if (*file != 0)
	{
		function_3bf685(*file);
		*file = 0;
	}
	if (task->request != 0)
	{
		function_3c1f83(task->request);
		if (task->request_pooled)
			function_3c210d(task->request);
		else
			function_3c20d2(task->request, 0x50);
		task->request = 0;
	}
	if (task->pooled)
		function_3c210d(task);
	else
		function_3c20d2(task, 0x50);
}

HRESULT c_client::function_3c850a(s_resolve_task *task, s_server *out)
{
	if (this == 0)
		return 0x80150005;
	if (task->state == 9)
		*out = task->record.server;
	return task->result;
}

// is the first name the beginning of the second one, up to a point
__forceinline long same_letter(wchar a, wchar b)
{
	wchar wanted = towlower(a);
	return towlower(b) == wanted;
}

long __stdcall function_3c8536(const wchar *name, const wchar *prefix)
{
	dword length = wcslen(name);
	if (wcslen(prefix) > length)
		return 0;
	while (*prefix != 0)
	{
		if (!same_letter(*prefix++, *name++))
			return 0;
	}
	wchar last = *name;
	if (last != 0 && last != '.')
		return 0;
	return 1;
}

// the server part of a name: between the second and the third slash
void __stdcall function_3c85a0(const wchar *name, wchar *out)
{
	const wchar *start = wcschr(name + 1, '/') + 1;
	const wchar *end = wcschr(start, '/');
	wcsncpy(out, start, end - start);
}

HRESULT c_client::function_3c85d2(s_resolve_task *task)
{
	HRESULT result = 0;
	switch (task->state)
	{
	case 0:
		result = function_3b065b(task->file_task);
		if (result == 0)
			break;
		if (FAILED(result))
		{
			task->result = result;
			task->state = 8;
			goto done;
		}
		task->state = 1;
		result = 0;
		function_2d61cb(task->event);
		goto done;
	case 1:
		{
			s_record best;
			s_time now;
			long expired;
			memset(&best, 0, sizeof(best));
			function_3303f3(&now);
			expired = 0;
			function_3bec86(task->file, function_3c8536);
			task->query.key = task->record.name;
			wcscpy(task->record.name, task->name);
			result = function_3c048b(task->file, &task->query);
			if (FAILED(result))
			{
				task->result = result;
				task->state = 8;
				goto done;
			}
			while (task->query.found)
			{
				if (CompareFileTime(&task->record.expires, &now) > 0)
				{
					if (wcslen(best.name) < wcslen(task->record.name))
						best = task->record;
				}
				else
					expired = 1;
				wcscpy(task->record.name, task->name);
				result = function_3c04ed(task->file, &task->query);
				if (FAILED(result))
				{
					task->result = result;
					task->state = 8;
					goto done;
				}
			}
			if (wcslen(best.name) > 0)
			{
				task->state = 6;
				result = 0;
				function_2d61cb(task->event);
				memcpy(&task->record.server, &best.server, sizeof(best));
			}
			else
			{
				task->request = (s_request *)function_3c20f9(sizeof(s_request), 0x50);
				if (task->request == 0)
				{
					result = 0x8007000e;
					task->result = result;
					break;
				}
				task->state = 2;
				result = 0;
				function_2d61cb(task->event);
			}
			if (expired)
			{
				memset(&best, 0, sizeof(best));
				function_3bec86(task->file, function_3c8536);
				task->query.key = best.name;
				wcscpy(best.name, task->name);
				result = function_3c048b(task->file, &task->query);
				while (SUCCEEDED(result) && task->query.found)
				{
					if (CompareFileTime(&task->record.expires, &now) < 0)
						function_3c0540(task->file, &task->query);
					wcscpy(best.name, task->name);
					result = function_3c04ed(task->file, &task->query);
				}
			}
		}
		break;
	case 2:
		function_3ba6a3(&task->length, task->text, task->name);
		result = function_3ba40f(14, 0, "/stfd/resolvename.ashx", &task->answer, sizeof(task->answer), data_56c6fc, data_56c700, &task->length, task->length + 2, 60000, task->event, task->request, 0, 0);
		if (FAILED(result))
		{
			task->result = result;
			task->state = 8;
		}
		task->state = 3;
		break;
	case 3:
		result = function_3b065b(task->request);
		if (result == 0)
			break;
		if (result != DONE)
		{
			task->state = 8;
			task->result = result;
			break;
		}
		{
			memset(&task->record, 0, sizeof(task->record));
			task->record.server = task->answer.server;
			task->record.expires = task->answer.expires;
			if (task->file != 0)
			{
				task->state = 4;
				result = 0;
				function_2d61cb(task->event);
				goto done;
			}
			else
			{
				result = NOT_FOUND;
				task->result = result;
				task->state = 9;
			}
		}
		break;
	case 4:
		{
			if (MultiByteToWideChar(65001, 0, task->answer.name, task->answer.name_length, task->record.name, 63) == 0 && task->answer.name_length != 0)
			{
				task->result = NOT_FOUND;
				task->state = 9;
				break;
			}
			function_3bec86(task->file, 0);
			result = function_3c10f5(task->file, task->file_task, task->record.name, 0, 1);
			if (FAILED(result))
			{
				result = NOT_FOUND;
				task->result = result;
				task->state = 9;
				break;
			}
			task->state = 5;
		}
		break;
	case 5:
		result = function_3b065b(task->file_task);
		if (result == 0)
			break;
		if (FAILED(result))
		{
			result = NOT_FOUND;
			task->result = result;
			task->state = 9;
			break;
		}
		task->state = 6;
		result = 0;
		function_2d61cb(task->event);
		goto done;
	case 6:
		if (FAILED(function_3c0596(task->file, task->file_task)))
		{
			result = NOT_FOUND;
			task->result = result;
			task->state = 9;
			break;
		}
		task->state = 7;
	case 7:
		result = function_3b065b(task->file_task);
		if (result == 0)
			break;
		if (SUCCEEDED(result))
		{
			task->state = 9;
			result = NOT_FOUND;
			task->result = result;
			task->file = 0;
		}
		else
		{
			task->state = 9;
			result = NOT_FOUND;
			task->result = result;
		}
		break;
	case 8:
	case 9:
		result = task->result;
		break;
	}
done:
	return result;
}
