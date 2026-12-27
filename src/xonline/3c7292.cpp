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
struct s_file_request;
struct s_file_task;
struct s_lookup_task;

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
	union { dword flags; byte flag_bytes[4]; }; // 0x18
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

struct s_file_request             // puts together the request for a file: finds the server, adds the teams of the user
{
	HRESULT (c_client::*run)(s_file_request *);
	void (c_client::*cleanup)(s_file_request *);
	void *event;                  // 0x8
	void *name_task;              // 0xc: looks for the server
	void *teams_task;             // 0x10: asks for the teams of the user
	s_request *request;           // 0x14
	dword user;                   // 0x18
	const char *url;              // 0x1c
	char *body;                   // 0x20: the name of the file, then the teams
	dword size;                   // 0x24: without the teams
	dword space;                  // 0x28: room in body
};

struct s_file_task
{
	s_request request;
	s_file_request file_request;  // 0x150
};

struct s_mirror                   // 0x1f8 bytes: another server for the package
{
	word field_0;                 // only copied
	word length;                  // of the text, with its zero
	char url[0x1f4];
};

struct s_mirror_list              // the answer to a question for servers
{
	word field_0;
	word count;                   // 0x2
	dword size;                   // 0x4: of the package
	dword needed;                 // 0x8: room on the disk, in clusters
	dword folder_id;              // 0xc
	byte key[16];                 // 0x10
	byte public_key[0x11c];       // 0x20
	s_mirror first;               // 0x13c: each as long as its text
};

struct s_package
{
	byte unknown_290[0x29c - 0x290];   // the places are those in s_install
	dword title_id;               // 0x29c
	qword id;                     // 0x2a0
	byte unknown_2a8[4];
	char url[0x200];              // 0x2ac
	byte key[16];                 // 0x4ac
	byte public_key[0x11c];       // 0x4bc
	byte unknown_5d8[0x5f4 - 0x5d8];
	dword folder_id;              // 0x5f4
	dword total;                  // 0x5f8: size of the package
	dword needed_blocks;          // 0x5fc: room on the disk
	dword mirror_count;           // 0x600
	dword next_mirror;            // 0x604: the first one that was not tried yet
	byte unknown_608[0x21e9c - 0x608];
	s_mirror mirrors[65];         // 0x21e9c
	byte unknown_29e94[0x29fb0 - 0x29e94];
};

struct s_install                  // the transfer that brings a package, with the package
{
	byte unknown_000[0x30];
	s_address address;            // 0x30
	byte unknown_3c[0x290 - 0x3c];
	s_package package;            // 0x290
	void *file_request;           // 0x29fb0
	dword needed;                 // 0x29fb4: room on the disk, in clusters
	dword missing;                // 0x29fb8: how many clusters are too few
};

struct s_file_name                // the server name of a file
{
	byte unknown_00[0x18];
	dword size;                   // 0x18
	byte body[4];                 // 0x1c
};

struct s_name_record              // 0x94 bytes: a name with the server it stands for; a record of the cache file
{
	wchar name[0x40];
	s_server server;              // 0x80
	s_time expires;               // 0x8c
};

struct s_query { dword found; dword pending; void *key; dword data_size; void *data; };

#pragma pack(push, 1)
struct s_lookup_answer            // 0x416 bytes
{
	s_server server;
	s_time expires;               // 0xc
	word name_length;             // 0x14
	char name[0x400];             // 0x16
};
#pragma pack(pop)

struct s_lookup_task              // 0x628 bytes
{
	void *run;
	void *cleanup;
	void *event;                  // 0x8
	s_request *request;           // 0xc
	dword state;                  // 0x10: LOOKUP_..
	HRESULT result;               // 0x14
	long request_pooled;          // 0x18: the request is from the heap of the library itself
	long pooled;                  // 0x1c: the task is
	word length;                  // 0x20: the request: the name in UTF-8
	char text[0xdf - 0x22];       // 0x22
	s_lookup_answer answer;       // 0xdf
	void *cache_task;             // 0x4f8
	s_name_record record;         // 0x4fc
	wchar name[0x40];             // 0x590: the name to look for
	void *cache;                  // 0x610: the file with earlier answers
	s_query query;                // 0x614
};
#pragma pack(pop)

#pragma pack(push, 1)
struct s_name                     // how a file is called: this, then the name, a wish, and what depends on the action
{
	word action;                  // 0x0: ACTION_..
	word version;                 // 0x2: 1
	dword service;                // 0x4
	long team;                    // 0x8: 1 if the file belongs to a team
	qword user_id;                // 0xc
	dword machine[2];             // 0x14: number of the console
	word length;                  // 0x1c: of the name
};

struct s_write_wish               // 0x16 bytes
{
	dword zero[2];
	s_time time;                  // 0x8
	dword largest_size;           // 0x10
	word extra;                   // 0x14: bytes that follow; here 0
};
struct s_read_wish { dword zero[2]; word extra; };                                   // 0xa bytes

struct s_write_head               // 0x90 bytes: what the server gets in front of a file
{
	dword title_id;               // 0x0
	dword title_version;          // 0x4
	byte field_8;                 // 0x8: bits 8 to 15 of the user's flags
	byte field_9;                 // 0x9: always 0
	dword packing;                // 0xa: 0 a cabinet, 1 one block of memory
	byte hash[0x14];              // 0xe: of the signature
	byte unknown_22[100];
	dword disk_size;              // 0x86
	word field_8a;
	dword size;                   // 0x8c
};

struct s_read_head                // 0x19 bytes: the same for a file that is read
{
	dword title_id;               // 0x0
	dword title_version;          // 0x4
	byte field_8;                 // 0x8: bits 8 to 15 of the user's flags
	dword field_9;
	dword field_d;
	s_time time;                  // 0x11: of the copy that is here already; 0 = none
};
#pragma pack(pop)

struct s_user { qword id; byte flags; byte flags_8; byte unknown_0a[0x70 - 0xa]; };

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	dword title_version;          // 0x8
	byte unknown_0c[0x1850 - 0xc];
	dword storage_title_id;       // 0x1850: the title whose storage is used

	HRESULT function_3c737a(dword facility);
	HRESULT function_3c7394(long facility, word action, dword user, const char *name, byte field_9, dword packing, dword first, dword second, const s_time *time, const byte *hash, byte *out, dword *size);
	HRESULT function_3c75b1(dword facility, const char *name, char *out, dword *size);
	HRESULT function_3c7761(void *task, s_address *out);
	HRESULT function_3c77a3(s_file_request *task);
	void function_3c791a(s_file_task *task);
	HRESULT function_3c7955(long facility, dword user, char *out, dword *size, void *event, void **task);
	HRESULT function_3c79f2(long facility, qword user_id, qword team_id, const wchar *name, wchar *out, dword *size);
	HRESULT function_3c7b28(long facility, dword user, s_file_task *task, const wchar *name, char *name_body, dword name_size, dword space, dword reply_size, const char *url, byte *buffer, dword buffer_size, const void *data, dword size, dword flags, dword timeout, void *event, s_file_request *file_request, HRESULT (c_client::*run)(s_file_request *), void (*close)(), void (*received)());
	HRESULT function_3c817c(void *file, dword size);
	HRESULT function_3c81d1(const char *text, dword length, qword *out);
	HRESULT function_3c8296(s_install *task, const byte *data, dword size);
	void function_3c8489(s_lookup_task *task);
	HRESULT function_3c850a(s_lookup_task *task, s_server *out);
	HRESULT function_3c85d2(s_lookup_task *task);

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
	HRESULT function_3bec86(void *file, long (__stdcall *compare)(const void *, const void *));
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
#define ONLINE_DONE 0x1500f0             // the task is finished
#define LOOKUP_FOUND 0x1500f1            // the end of a look-up that found a server
#define ONLINE_NO_USER 0x80150003        // nobody is logged on
#define ONLINE_E_NO_CLIENT 0x80150005    // the library is not started
#define ONLINE_BAD_USER_INDEX 0x80151006 // more than the four users
#define ONLINE_TEAMS_UNKNOWN 0x80152102  // the teams of the users have to be asked for first
#define STORAGE_BAD_NAME 0x8015c005      // the record of the name is damaged
#define STORAGE_BAD_TEXT 0x8015c008      // the name has no slash
#define STORAGE_BAD_FACILITY 0x8015c009
#define E_OUTOFMEMORY 0x8007000e
#define E_BUFFER_TOO_SMALL 0x8007007a
#define E_DISK_FULL 0x80070070
#define E_INVALID_DATA 0x8007000d
#define ERROR_NOT_SUPPORTED 50
#define FILE_IS_FOLDER 0x10              // FILE_ATTRIBUTE_DIRECTORY
#define CP_UTF8 65001
#define CLUSTER_SIZE 0x4000              // of the hard disk
#define CLUSTER_MASK 0x3fff
#define NEW_FOLDER_CLUSTERS 20           // are added for a package that is not on the disk yet

// whose storage a file belongs to, and where it goes on the disk (see online_storage_folders)
#define FACILITY_LIMITED 1               // of this kind only 20 folders stay on the disk
#define FACILITY_MESSAGE 2               // files of messages
#define FACILITY_TEAM 3
#define FACILITY_TITLE 4
#define FACILITY_USER 5

// s_name.action
#define ACTION_WRITE 1
#define ACTION_READ 2

#define SERVICE_LOOKUP 14
#define SERVICE_STORAGE 15
#define TAG_LOOKUP 0x50
#define REQUEST_FILLS_REPLY 8            // in the third byte of s_request.flags: the first bytes of the content go to a buffer of their own

// s_lookup_task.state
#define LOOKUP_OPEN_CACHE 0
#define LOOKUP_SEARCH_CACHE 1
#define LOOKUP_ASK 2
#define LOOKUP_WAIT_ANSWER 3
#define LOOKUP_STORE 4
#define LOOKUP_WAIT_STORE 5
#define LOOKUP_SAVE_CACHE 6
#define LOOKUP_WAIT_SAVE 7
#define LOOKUP_FAILED 8
#define LOOKUP_DONE 9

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
	switch (((s_name *)name)->action)
	{
	case ACTION_WRITE:
		name += length;
		length += sizeof(s_write_wish);
		if (length > *size)
		goto bad;
		extra = ((s_write_wish *)name)->extra;
		break;
	case ACTION_READ:
		name += length;
		length += sizeof(s_read_wish);
		if (length > *size)
		goto bad;
		extra = ((s_read_wish *)name)->extra;
		break;
	default:
		return ERROR_NOT_SUPPORTED;
	}
	length += extra;
	if (length > *size)
		goto bad;
	if (length != *size)
	{
bad:
		result = STORAGE_BAD_NAME;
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
	const char *at = path + length - 1;
	while (at >= path)
	{
		if (*at == '/')
		{
			dword count = &path[length] - at;
			at++;
			if (count < *size)
				strcpy(out, at);
			*size = count;
			return 0;
		}
		at--;
	}
	return STORAGE_BAD_TEXT;
}

HRESULT __stdcall function_3c7357(s_file_name *name, dword *size)
{
	if (name->size > 0x198)
		return STORAGE_BAD_NAME;
	*size = name->size + 0x1c;
	return 0;
}

HRESULT c_client::function_3c737a(dword facility)
{
	if (facility > 0 && facility <= FACILITY_USER)
		return 0;
	return STORAGE_BAD_FACILITY;
}

HRESULT c_client::function_3c7394(long facility, word action, dword user, const char *name, byte field_9, dword packing, dword first, dword second, const s_time *time, const byte *hash, byte *out, dword *size)
{
	HRESULT result = 0;
	s_user *users;
	byte user_flags;
	long team = 0;
	dword length = strlen(name);
	if (facility == FACILITY_TEAM)
		team = 1;
	if (*size >= sizeof(s_name))
	{
		s_name *head = (s_name *)out;
		head->action = action;
		head->version = 1;
		head->service = SERVICE_STORAGE;
		head->team = team;
		function_3a08e5(head->machine);
		users = function_3a0f6c();
		if (users == 0)
			return ONLINE_NO_USER;
		if (user >= 4)
			return ONLINE_BAD_USER_INDEX;
		head->user_id = users[user].id;
		user_flags = users[user].flags_8;
		head->length = (word)length;
	}
	dword total = length + sizeof(s_name);
	byte *const &text = out + sizeof(s_name);     // a reference only for the compiler
	if (total <= *size)
		memcpy(text, name, length);
	if (action == ACTION_WRITE)
	{
		s_write_wish *write = (s_write_wish *)(out + total);
		total += sizeof(s_write_wish);
		if (total <= *size)
		{
			memset(write->zero, 0, sizeof(write->zero));
			write->time = *time;
			write->extra = 0;
			write->largest_size = 100000000;
		}
	}
	else
	{
		s_read_wish *read = (s_read_wish *)(out + total);
		total += sizeof(s_read_wish);
		if (total <= *size)
		{
			memset(read->zero, 0, sizeof(read->zero));
			read->extra = 0;
		}
	}
	switch (action)
	{
	case ACTION_WRITE:
		{
			s_write_head *head = (s_write_head *)(out + total);
			total += sizeof(s_write_head);
			if (total <= *size)
			{
				head->title_id = storage_title_id;
				head->title_version = title_version;
				head->field_9 = field_9;
				head->packing = packing;
				head->disk_size = first;
				head->size = second;
				head->field_8 = users[user].flags_8;
				head->field_8a = 0;
				if (hash != 0)
					memcpy(head->hash, hash, sizeof(head->hash));
				else
					memset(head->hash, 0, sizeof(head->hash));
				memset(head->unknown_22, 0, sizeof(head->unknown_22));
			}
		}
		break;
	case ACTION_READ:
	case 4:
		{
			s_read_head *head = (s_read_head *)(out + total);
			total += sizeof(s_read_head);
			if (total <= *size)
			{
				head->title_id = storage_title_id;
				head->title_version = title_version;
				head->field_8 = user_flags;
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
				head[0] = storage_title_id;
				head[1] = title_version;
			}
		}
		break;
	}
	if (total > *size)
		result = E_BUFFER_TOO_SMALL;
	*size = total;
	return result;
}

HRESULT c_client::function_3c75b1(dword facility, const char *name, char *out, dword *size)
{
	HRESULT result = function_3c737a(facility);
	if (FAILED(result))
		return result;
	if (facility > 0 && facility <= FACILITY_USER)
	{
		const char *folder = data_56c570[facility];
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
				result = E_BUFFER_TOO_SMALL;
			else
				*(word *)(out + length - 1) = '\\';
			*size = length;
		}
		else
			*size = length;
		return result;
	}
	return STORAGE_BAD_FACILITY;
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
			if (found.attributes & FILE_IS_FOLDER)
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
	HRESULT result = function_3c850a((s_lookup_task *)task, &server);
	if (SUCCEEDED(result))
	{
		out->port = server.port;
		out->unknown_a = 0;
		out->id = SERVICE_STORAGE;
		result = function_3c8a68(server.address, &out->address);
	}
	return result;
}

HRESULT c_client::function_3c77a3(s_file_request *task)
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
	if (task->teams_task != 0)
	{
		result = function_3b065b(task->teams_task);
		if (result != 0)
		{
			if (FAILED(result))
				goto done;
			s_request *request = task->request;
			dword added = task->space - task->size;
			result = function_3ae9ae(1 << task->user, task->body + task->size, &added);
			if (FAILED(result))
				goto done;
			function_3b0670(task->teams_task);
			task->teams_task = 0;
			qword length = request->size + task->size + added;
			result = function_3c1515(request->address.id, task->url, request->address.address, request->buffer, &(request->used = request->buffer_size), 0, 0, length, request->flags);
			if (FAILED(result))
				goto done;
			memcpy(request->buffer + request->used, task->body, task->size + added);
			request->used += task->size + added;
			if (request->used > request->buffer_size)
			{
				result = E_BUFFER_TOO_SMALL;
				goto done;
			}
		}
	}
	if (task->name_task == 0 && task->teams_task == 0)
		result = ONLINE_DONE;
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
	release(this, &task->file_request.name_task);
	release(this, &task->file_request.teams_task);
}

HRESULT c_client::function_3c7955(long facility, dword user, char *out, dword *size, void *event, void **task)
{
	HRESULT result = 0;
	dword space = *size;
	*task = 0;
	if (facility == FACILITY_TEAM)
	{
		result = function_3ae9ae(1 << user, out, size);
		if (result == ONLINE_TEAMS_UNKNOWN)
		{
			result = function_3afcc9(1 << user, event, 0, out, space, task);
			if (SUCCEEDED(result))
				result = ONLINE_TEAMS_UNKNOWN;
			else
				goto failed;
		}
		else if (FAILED(result))
			goto failed;
		else if (*size > space)
		{
			result = E_BUFFER_TOO_SMALL;
failed:
			if (*task != 0)
			{
				function_3b0670(*task);
				*task = 0;
			}
		}
		else
			result = 0;
	}
	else
		*size = 0;
	return result;
}

HRESULT c_client::function_3c79f2(long facility, qword user_id, qword team_id, const wchar *name, wchar *out, dword *size)
{
	HRESULT result = 0;
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	const wchar *format;
	dword length;
	switch (facility)
	{
	case FACILITY_TEAM:
		format = L"//tteam.%08x/u:%016I64x/%08x/%016I64x/";
		length = wcslen(format) + 24;
		if (out != 0 && length < *size)
			swprintf(out, format, storage_title_id, team_id, storage_title_id, user_id);
		break;
	case FACILITY_TITLE:
		format = L"//title.%08x/t:%08x/";
		length = wcslen(format) + 8;
		if (out != 0 && length < *size)
			swprintf(out, format, storage_title_id, storage_title_id);
		break;
	case FACILITY_USER:
		format = L"//tuser.%08x/u:%016I64x/%08x/";
		length = wcslen(format) + 16;
		if (out != 0 && length < *size)
			swprintf(out, format, storage_title_id, user_id, storage_title_id);
		break;
	case FACILITY_LIMITED:
		result = STORAGE_BAD_FACILITY;
		goto done;
	case FACILITY_MESSAGE:
		result = STORAGE_BAD_FACILITY;
		goto done;
	default:
		result = STORAGE_BAD_FACILITY;
		goto done;
	}
	length += wcslen(name) + 1;
	if (length <= *size)
	{
		if (out != 0)
			wcscat(out, name);
	}
	else
		result = E_BUFFER_TOO_SMALL;
	*size = length;
done:
	return result;
}

HRESULT c_client::function_3c7b28(long facility, dword user, s_file_task *task, const wchar *name, char *name_body, dword name_size, dword space, dword reply_size, const char *url, byte *buffer, dword buffer_size, const void *data, dword size, dword flags, dword timeout, void *event, s_file_request *file_request, HRESULT (c_client::*run)(s_file_request *), void (*close)(), void (*received)())
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	HRESULT result;
	dword length;
	s_request *request = &task->request;
	function_3b064a(request);
	request->method = -1;
	request->event = event;
	request->buffer = buffer;
	request->buffer_size = buffer_size;
	request->timeout = timeout;
	request->wait.run = function_3b9be5;
	request->wait.state = 0;
	request->result = 0;
	request->sent = 0;
	request->done = 0;
	request->total = 0;
	request->delay = 0;
	if (reply_size > 0)
	{
		request->flag_bytes[2] |= REQUEST_FILLS_REPLY;
		request->reply = name_body;
		request->reply_used = 0;
		request->reply_size = reply_size;
	}
	function_3b064a(file_request);
	file_request->event = event;
	file_request->run = run;
	file_request->user = user;
	file_request->url = url;
	file_request->body = name_body;
	file_request->size = name_size;
	file_request->space = space;
	file_request->cleanup = 0;
	file_request->request = request;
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
	stream->before = file_request;
	stream->after = 0;
	result = function_3c8ab3(name, 0, 1, event, &file_request->name_task);
	if (FAILED(result))
		goto failed;
	result = function_3c7955(facility, user, name_body + name_size, &space, event, &file_request->teams_task);
	if (SUCCEEDED(result))
		length = *(volatile dword *)&name_size + space;     // volatile only for the compiler
	else if (result == ONLINE_TEAMS_UNKNOWN)
		length = name_size;
	else
		goto failed;
	request->body = data;
	request->body_size = size;
	request->size = size;
	result = function_3b99e0(url, 0, 0, name_body, length, request);
	if (FAILED(result))
	{
failed:
		if (file_request->name_task != 0)
			function_3b0670(file_request->name_task);
		if (file_request->teams_task != 0)
			function_3b0670(file_request->teams_task);
	}
	return result;
}

HRESULT __stdcall function_3c7d1d(dword title_id, qword id, const char *given, dword place, dword *size, char *out)
{
	dword length;
	int printed;
	switch (place)
	{
	case 0:
	case 1:          // downloaded content
		length = 24;
		if (*size <= length)
			goto too_small;
		printed = function_3c1133(out, *size, "%c:\\$c\\%016I64x\\", (char)(place == 1 ? 'u' : place == 0 ? 't' : 'd'), id);
		if (printed < 0)
			goto too_small;
		*size = printed;
		goto done;
	case 2:          // content on the disc of the title
		length = 33;
		if (*size <= length)
			goto too_small;
		printed = function_3c1133(out, *size, "d:\\$c\\%08x\\%016I64x\\", title_id, id);
		if (printed < 0)
			goto too_small;
		*size = printed;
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
		printed = function_3c1133(out, *size, "y:\\");
		if (printed < 0)
			goto too_small;
		*size = printed;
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
		printed = function_3c1133(out, *size, "f:\\$c\\%016I64x\\", id);
		if (printed < 0)
			goto too_small;
		*size = printed;
		goto done;
	case 12:          // the caller gives the folder
		length = strlen(given);
		if (length >= *size)
		{
too_small:
			*size = length;
			return E_BUFFER_TOO_SMALL;
		}
		strcpy(out, given);
		*size = length;
		break;
	}
done:
	return 0;
}

HRESULT __stdcall function_3c7ef2(dword title_id, qword id, const char *folder, const char *name, dword place, dword *size, char *out)
{
	dword used = *size;
	dword length = strlen(name);
	HRESULT result = function_3c7d1d(title_id, id, folder, place, &used, out);
	if (SUCCEEDED(result))
	{
		*size -= used;
		if (*size <= length)
			result = E_BUFFER_TOO_SMALL;
		else
			lstrcpynA(out + used, name, *size);
	}
	*size = length + used;
	return result;
}

// how many clusters a folder takes
dword __stdcall function_3c7f64(const char *path, dword cluster_size, long deep)
{
	char pattern[0x208];
	s_find_data found;
	dword count = 1;
	if (function_3c1133(pattern, sizeof(pattern), "%s\\*.*", path) < 0)
		return 0;
	void *handle = FindFirstFileA(pattern, &found);
	if (handle == (void *)-1)
		return 0;
	do
	{
		if (!(found.attributes & FILE_IS_FOLDER))
			count += (found.size + cluster_size - 1) / cluster_size;
		else if (deep && found.name[0] != '.' && function_3c1133(pattern, sizeof(pattern), "%s\\%s", path, found.name) > 0)
			count += function_3c7f64(pattern, cluster_size, 1);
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
	dword used = function_3c7f64(path, CLUSTER_SIZE, 1);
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
			total.value = (total.value + CLUSTER_MASK) >> 14;
			used -= total.low;
		}
		used--;
	}
	else
		needed += NEW_FOLDER_CLUSTERS;
	if (GetDiskFreeSpaceExA("T:\\", &space, &total.value, 0))
	{
		qword left = (space >> 14) + used;
		if (left < needed)
		{
			result = E_DISK_FULL;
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
	dword count = length;
	qword value = 0;
	if (count == 0)
		count = strlen(text);
	if (count <= 16)
	{
		for (dword i = 0; i < count; i++)
		{
			qword digit = text[count - i - 1];
			if (digit >= '0' && digit <= '9')
				digit -= '0';
			else if (digit >= 'a' && digit <= 'f')
				digit -= 'a' - 10;
			else if (digit >= 'A' && digit <= 'F')
				digit -= 'A' - 10;
			else
				goto bad;
			value |= digit << (i * 4);
		}
		*out = value;
		result = 0;
	}
	else
	{
bad:
		result = E_INVALID_DATA;
	}
	return result;
}

HRESULT c_client::function_3c8296(s_install *task, const byte *data, dword size)
{
	HRESULT result;
	long found = 0;
	s_package *package = &task->package;
	s_mirror_list *list = (s_mirror_list *)data;
	if (list->count == 0)
	goto bad;
	memcpy(package->key, list->key, sizeof(package->key));
	memcpy(package->public_key, list->public_key, sizeof(package->public_key));
	package->folder_id = list->folder_id;
	package->total = list->size;
	package->needed_blocks = task->needed = list->needed;
	result = function_3c8036(package->title_id, package->id, list->needed, &task->missing);
	if (FAILED(result))
		goto done;
	if (list->count > 16)
		list->count = 16;
	{
		s_mirror *out = package->mirrors;
		package->mirror_count = 0;
		package->next_mirror = 0;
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
						memcpy(package->url, path, path_length);
						package->url[path_length] = 0;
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
						package->mirror_count++;
					}
				}
			}
		}
		if (found)
			result = 0;
		else
		{
bad:
			result = E_INVALID_DATA;
		}
	}
done:
	return result;
}

void c_client::function_3c8489(s_lookup_task *task)
{
	release(this, &task->cache_task);
	void **cache = &task->cache;
	if (*cache != 0)
	{
		function_3bf685(*cache);
		*cache = 0;
	}
	if (task->request != 0)
	{
		function_3c1f83(task->request);
		if (task->request_pooled)
			function_3c210d(task->request);
		else
			function_3c20d2(task->request, TAG_LOOKUP);
		task->request = 0;
	}
	if (task->pooled)
		function_3c210d(task);
	else
		function_3c20d2(task, TAG_LOOKUP);
}

// is the first name the beginning of the second one, up to a point
long __stdcall function_3c8536(const void *a, const void *b)
{
	const wchar *name = (const wchar *)a;
	const wchar *prefix = (const wchar *)b;
	if (wcslen(prefix) > wcslen(name))
		return 0;
	while (*prefix != 0)
	{
		if (towlower(*name++) != towlower(*prefix++))
			return 0;
	}
	if (*name != 0 && *name != '.')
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

HRESULT c_client::function_3c85d2(s_lookup_task *task)
{
	HRESULT result = 0;
	switch (task->state)
	{
	case LOOKUP_OPEN_CACHE:
		result = function_3b065b(task->cache_task);
		if (result == 0)
			break;
		if (FAILED(result))
		{
			task->result = result;
			task->state = LOOKUP_FAILED;
			goto done;
		}
		task->state = LOOKUP_SEARCH_CACHE;
		result = 0;
		function_2d61cb(task->event);
		goto done;
	case LOOKUP_SEARCH_CACHE:
		{
			s_name_record best;
			s_time now;
			long expired;
			memset(&best, 0, sizeof(best));
			function_3303f3(&now);
			expired = 0;
			function_3bec86(task->cache, function_3c8536);
			task->query.key = task->record.name;
			wcscpy(task->record.name, task->name);
			result = function_3c048b(task->cache, &task->query);
			if (FAILED(result))
			{
				task->result = result;
				task->state = LOOKUP_FAILED;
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
				result = function_3c04ed(task->cache, &task->query);
				if (FAILED(result))
				{
					task->result = result;
					task->state = LOOKUP_FAILED;
					goto done;
				}
			}
			if (wcslen(best.name) > 0)
			{
				task->state = LOOKUP_SAVE_CACHE;
				result = 0;
				function_2d61cb(task->event);
				memcpy(&task->record.server, &best.server, sizeof(best));     // too much: it runs over task->name up to its end
			}
			else
			{
				task->request = (s_request *)function_3c20f9(sizeof(s_request), TAG_LOOKUP);
				if (task->request == 0)
				{
					result = E_OUTOFMEMORY;
					task->result = result;
					break;
				}
				task->state = LOOKUP_ASK;
				result = 0;
				function_2d61cb(task->event);
			}
			if (expired)
			{
				memset(&best, 0, sizeof(best));
				function_3bec86(task->cache, function_3c8536);
				task->query.key = best.name;
				wcscpy(best.name, task->name);
				result = function_3c048b(task->cache, &task->query);
				while (SUCCEEDED(result) && task->query.found)
				{
					if (CompareFileTime(&task->record.expires, &now) < 0)
						function_3c0540(task->cache, &task->query);
					wcscpy(best.name, task->name);
					result = function_3c04ed(task->cache, &task->query);
				}
			}
		}
		break;
	case LOOKUP_ASK:
		function_3ba6a3(&task->length, task->text, task->name);
		result = function_3ba40f(SERVICE_LOOKUP, 0, "/stfd/resolvename.ashx", &task->answer, sizeof(task->answer), data_56c6fc, data_56c700, &task->length, task->length + 2, 60000, task->event, task->request, 0, 0);
		if (FAILED(result))
		{
			task->result = result;
			task->state = LOOKUP_FAILED;
		}
		task->state = LOOKUP_WAIT_ANSWER;
		break;
	case LOOKUP_WAIT_ANSWER:
		result = function_3b065b(task->request);
		if (result == 0)
			break;
		if (result != ONLINE_DONE)
		{
			task->state = LOOKUP_FAILED;
			task->result = result;
			break;
		}
		{
			memset(&task->record, 0, sizeof(task->record));
			task->record.server = task->answer.server;
			task->record.expires = task->answer.expires;
			if (task->cache != 0)
			{
				task->state = LOOKUP_STORE;
				result = 0;
				function_2d61cb(task->event);
				goto done;
			}
			else
			{
				result = LOOKUP_FOUND;
				task->result = result;
				task->state = LOOKUP_DONE;
			}
		}
		break;
	case LOOKUP_STORE:
		{
			if (MultiByteToWideChar(CP_UTF8, 0, task->answer.name, task->answer.name_length, task->record.name, 63) == 0 && task->answer.name_length != 0)
			{
				task->result = LOOKUP_FOUND;
				task->state = LOOKUP_DONE;
				break;
			}
			function_3bec86(task->cache, 0);
			result = function_3c10f5(task->cache, task->cache_task, task->record.name, 0, 1);
			if (FAILED(result))
			{
				result = LOOKUP_FOUND;
				task->result = result;
				task->state = LOOKUP_DONE;
				break;
			}
			task->state = LOOKUP_WAIT_STORE;
		}
		break;
	case LOOKUP_WAIT_STORE:
		result = function_3b065b(task->cache_task);
		if (result == 0)
			break;
		if (FAILED(result))
		{
			result = LOOKUP_FOUND;
			task->result = result;
			task->state = LOOKUP_DONE;
			break;
		}
		task->state = LOOKUP_SAVE_CACHE;
		result = 0;
		function_2d61cb(task->event);
		goto done;
	case LOOKUP_SAVE_CACHE:
		if (FAILED(function_3c0596(task->cache, task->cache_task)))
		{
			result = LOOKUP_FOUND;
			task->result = result;
			task->state = LOOKUP_DONE;
			break;
		}
		task->state = LOOKUP_WAIT_SAVE;
	case LOOKUP_WAIT_SAVE:
		result = function_3b065b(task->cache_task);
		if (result == 0)
			break;
		if (SUCCEEDED(result))
		{
			task->state = LOOKUP_DONE;
			result = LOOKUP_FOUND;
			task->result = result;
			task->cache = 0;
		}
		else
		{
			task->state = LOOKUP_DONE;
			result = LOOKUP_FOUND;
			task->result = result;
		}
		break;
	case LOOKUP_FAILED:
	case LOOKUP_DONE:
		result = task->result;
		break;
	}
done:
	return result;
}
