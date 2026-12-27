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
typedef HRESULT (c_client::*client_method)(void *);           // a step of a task or a call-back of a request, whatever it is given
#define CLIENT_METHOD(name) reinterpret_cast<client_method>(&c_client::name)
struct s_file_request;
struct s_file_task;
struct s_lookup_task;

struct s_address { dword id; dword address; word port; word unknown_a; };

struct s_server { dword address; word port; word unknown_6; dword unknown_8; };

struct s_stream                   // where the body comes from, and who is told
{
	client_method more;
	client_method received;           // 0x4
	client_method notify;             // 0x8
	client_method close;              // 0xc
	void *before;                 // 0x10
	void *block;                  // 0x14
	void *after;                  // 0x18
};

struct s_wait_task { client_method run; void *cleanup; void *event; long state; };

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

	HRESULT storage_check_facility(dword facility);
	HRESULT storage_write_name(long facility, word action, dword user, const char *name, byte field_9, dword packing, dword first, dword second, const s_time *time, const byte *hash, byte *out, dword *size);
	HRESULT storage_get_folder(dword facility, const char *name, char *out, dword *size);
	HRESULT storage_get_server(void *task, s_address *out);
	HRESULT storage_file_request_run(s_file_request *task);
	void storage_block_close(s_file_task *task);
	HRESULT storage_add_teams(long facility, dword user, char *out, dword *size, void *event, void **task);
	HRESULT storage_make_path(long facility, qword user_id, qword team_id, const wchar *name, wchar *out, dword *size);
	HRESULT storage_block_start(long facility, dword user, s_file_task *task, const wchar *name, char *name_body, dword name_size, dword space, dword reply_size, const char *url, byte *buffer, dword buffer_size, const void *data, dword size, dword flags, dword timeout, void *event, s_file_request *file_request, HRESULT (c_client::*run)(s_file_request *), client_method close, client_method received);
	HRESULT file_set_size(void *file, dword size);
	HRESULT hex_to_number(const char *text, dword length, qword *out);
	HRESULT package_read_server_list(s_install *task, const byte *data, dword size);
	void storage_lookup_close(s_lookup_task *task);
	HRESULT storage_lookup_get_result(s_lookup_task *task, s_server *out);
	HRESULT storage_lookup_run(s_lookup_task *task);

	HRESULT console_get_id(dword *out);
	byte *text_to_utf8(word *length, byte *out, const wchar *text);
	s_user *logon_get_users();
	void task_init(void *task);
	HRESULT task_continue(void *task);
	void task_close(void *task);
	HRESULT teams_pack_info(dword mask, char *buffer, dword *size);
	HRESULT teams_ask_start(dword mask, void *event, s_request *target, char *out, dword size, void **task);
	HRESULT web_request_start(const char *path, const char *headers, dword headers_size, const void *body, dword size, s_request *request);
	HRESULT web_request_init(dword service, long, const char *path, void *reply, dword reply_size, const char *headers, dword headers_size, const void *body, dword body_size, dword timeout, void *event, s_request *request, void *options, void *before);
	HRESULT cache_set_compare(void *file, long (__stdcall *compare)(const void *, const void *));
	void cache_close(void *file);
	HRESULT cache_find(void *file, s_query *query);
	HRESULT cache_find_next(void *file, s_query *query);
	HRESULT cache_remove(void *file, s_query *query);
	HRESULT cache_save_and_close(void *file, void *task);
	HRESULT cache_store(void *file, void *task, const void *key, const void *data, long);
	HRESULT web_request_print_post(dword service, const char *path, dword address, byte *out, dword *size, const char *headers, dword headers_size, qword length, dword flags);
	HRESULT web_url_find_path(const char *url, dword length, const char **path, dword *path_length);
	HRESULT web_url_read_address(const char *url, dword length, dword *address, word *port);
	void web_request_shut_down(s_request *request);
	void memory_free(void *, dword tag);
	void *heap_allocate_cleared(dword size, dword tag);
	void heap_free(void *);
	HRESULT storage_open_server(dword id, dword *address);
	HRESULT storage_lookup_start(const wchar *name, long, long, void *event, void **task);

	HRESULT web_request_has_more(void *);
	HRESULT web_request_no_callback(void *);
	HRESULT web_request_block_ready(void *);
	HRESULT web_request_copy_block(void *);
};

int __cdecl online_print(char *out, dword size, const char *format, ...);
void __stdcall function_2d61cb(void *event);
void __stdcall function_3303f3(s_time *time);

extern const char *const g_online_storage_folders[6];      // folders by kind
extern const char *g_online_storage_lookup_headers;
extern dword g_online_storage_lookup_headers_size;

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

// Checks that the lengths in the record of a name fit together, and gives the size that it should have.
// @retail 0x3c7292
HRESULT __stdcall online_storage_check_name(const byte *name, dword *size)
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

// The same for a record with its size in front.
// @retail 0x3c72f2
HRESULT __stdcall online_storage_check_file_name(s_file_name *name)
{
	return online_storage_check_name(name->body, &name->size);
}

// the part of a path behind the last slash
// @retail 0x3c7306
HRESULT __stdcall online_storage_last_part(const char *path, char *out, dword *size)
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

// The size of the record of a name with its head; an error above 0x198 bytes.
// @retail 0x3c7357
HRESULT __stdcall online_storage_get_name_size(s_file_name *name, dword *size)
{
	if (name->size > 0x198)
		return STORAGE_BAD_NAME;
	*size = name->size + 0x1c;
	return 0;
}

// An error if the kind of storage is not 1 to 5.
// @retail 0x3c737a
HRESULT c_client::storage_check_facility(dword facility)
{
	if (facility > 0 && facility <= FACILITY_USER)
		return 0;
	return STORAGE_BAD_FACILITY;
}

// Makes the record that tells the server which file is meant, who asks from which console, and what is to be done.
// @retail 0x3c7394
HRESULT c_client::storage_write_name(long facility, word action, dword user, const char *name, byte field_9, dword packing, dword first, dword second, const s_time *time, const byte *hash, byte *out, dword *size)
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
		console_get_id(head->machine);
		users = logon_get_users();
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

// The folder on the disk for a stored file: that of its kind of storage, then the last part of the name.
// @retail 0x3c75b1
HRESULT c_client::storage_get_folder(dword facility, const char *name, char *out, dword *size)
{
	HRESULT result = storage_check_facility(facility);
	if (FAILED(result))
		return result;
	if (facility > 0 && facility <= FACILITY_USER)
	{
		const char *folder = g_online_storage_folders[facility];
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
		result = online_storage_last_part(name, out + length, &left);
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
// @retail 0x3c7640
HRESULT __stdcall online_storage_remove_oldest(dword limit, long)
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

// The address of the server that a look-up has found, as an address of the storage service.
// @retail 0x3c7761
HRESULT c_client::storage_get_server(void *task, s_address *out)
{
	s_server server;
	HRESULT result = storage_lookup_get_result((s_lookup_task *)task, &server);
	if (SUCCEEDED(result))
	{
		out->port = server.port;
		out->unknown_a = 0;
		out->id = SERVICE_STORAGE;
		result = storage_open_server(server.address, &out->address);
	}
	return result;
}

// Runs before the request: waits for the address of the server and for the teams of the user, then writes the request with them
// once more.
// @retail 0x3c77a3
HRESULT c_client::storage_file_request_run(s_file_request *task)
{
	HRESULT result = 0;
	if (task->name_task != 0)
	{
		result = task_continue(task->name_task);
		if (result != 0)
		{
			if (FAILED(result))
				goto done;
			result = storage_get_server(task->name_task, &task->request->address);
			if (FAILED(result))
				goto done;
			task_close(task->name_task);
			task->name_task = 0;
		}
	}
	if (task->teams_task != 0)
	{
		result = task_continue(task->teams_task);
		if (result != 0)
		{
			if (FAILED(result))
				goto done;
			s_request *request = task->request;
			dword added = task->space - task->size;
			result = teams_pack_info(1 << task->user, task->body + task->size, &added);
			if (FAILED(result))
				goto done;
			task_close(task->teams_task);
			task->teams_task = 0;
			qword length = request->size + task->size + added;
			result = web_request_print_post(request->address.id, task->url, request->address.address, request->buffer, &(request->used = request->buffer_size), 0, 0, length, request->flags);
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
		client->task_close(*task);
		*task = 0;
	}
}

// Callback when the request for a block is closed: ends the two tasks.
// @retail 0x3c791a
void c_client::storage_block_close(s_file_task *task)
{
	release(this, &task->file_request.name_task);
	release(this, &task->file_request.teams_task);
}

// Puts the teams of the user behind the name of a team's file. If they are not known a task is made that asks for them, and the
// result says so.
// @retail 0x3c7955
HRESULT c_client::storage_add_teams(long facility, dword user, char *out, dword *size, void *event, void **task)
{
	HRESULT result = 0;
	dword space = *size;
	*task = 0;
	if (facility == FACILITY_TEAM)
	{
		result = teams_pack_info(1 << user, out, size);
		if (result == ONLINE_TEAMS_UNKNOWN)
		{
			result = teams_ask_start(1 << user, event, 0, out, space, task);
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
				task_close(*task);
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

// Makes the name of a file on the server for a team, the title or a user.
// @retail 0x3c79f2
HRESULT c_client::storage_make_path(long facility, qword user_id, qword team_id, const wchar *name, wchar *out, dword *size)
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

// Starts a request that reads or writes one block of memory. It waits for the server's address and the teams first.
// @retail 0x3c7b28
HRESULT c_client::storage_block_start(long facility, dword user, s_file_task *task, const wchar *name, char *name_body, dword name_size, dword space, dword reply_size, const char *url, byte *buffer, dword buffer_size, const void *data, dword size, dword flags, dword timeout, void *event, s_file_request *file_request, HRESULT (c_client::*run)(s_file_request *), client_method close, client_method received)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	HRESULT result;
	dword length;
	s_request *request = &task->request;
	task_init(request);
	request->method = -1;
	request->event = event;
	request->buffer = buffer;
	request->buffer_size = buffer_size;
	request->timeout = timeout;
	request->wait.run = CLIENT_METHOD(web_request_block_ready);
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
	task_init(file_request);
	file_request->event = event;
	file_request->run = run;
	file_request->user = user;
	file_request->url = url;
	file_request->body = name_body;
	file_request->size = name_size;
	file_request->space = space;
	file_request->cleanup = 0;
	file_request->request = request;
	task_init(&request->wait);
	request->wait.event = event;
	request->wait.run = CLIENT_METHOD(web_request_block_ready);
	request->wait.state = 0;
	s_stream *stream = &request->stream;
	stream->more = CLIENT_METHOD(web_request_has_more);
	stream->received = received != 0 ? received : CLIENT_METHOD(web_request_no_callback);
	stream->close = close;
	stream->block = &request->wait;
	stream->notify = CLIENT_METHOD(web_request_copy_block);
	stream->before = file_request;
	stream->after = 0;
	result = storage_lookup_start(name, 0, 1, event, &file_request->name_task);
	if (FAILED(result))
		goto failed;
	result = storage_add_teams(facility, user, name_body + name_size, &space, event, &file_request->teams_task);
	if (SUCCEEDED(result))
		length = *(volatile dword *)&name_size + space;     // volatile only for the compiler
	else if (result == ONLINE_TEAMS_UNKNOWN)
		length = name_size;
	else
		goto failed;
	request->body = data;
	request->body_size = size;
	request->size = size;
	result = web_request_start(url, 0, 0, name_body, length, request);
	if (FAILED(result))
	{
failed:
		if (file_request->name_task != 0)
			task_close(file_request->name_task);
		if (file_request->teams_task != 0)
			task_close(file_request->teams_task);
	}
	return result;
}

// The folder of a package or of an update, by a number for the place.
// @retail 0x3c7d1d
HRESULT __stdcall online_content_get_folder(dword title_id, qword id, const char *given, dword place, dword *size, char *out)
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
		printed = online_print(out, *size, "%c:\\$c\\%016I64x\\", (char)(place == 1 ? 'u' : place == 0 ? 't' : 'd'), id);
		if (printed < 0)
			goto too_small;
		*size = printed;
		goto done;
	case 2:          // content on the disc of the title
		length = 33;
		if (*size <= length)
			goto too_small;
		printed = online_print(out, *size, "d:\\$c\\%08x\\%016I64x\\", title_id, id);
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
		printed = online_print(out, *size, "y:\\");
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
		printed = online_print(out, *size, "f:\\$c\\%016I64x\\", id);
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

// The same with the name of a file.
// @retail 0x3c7ef2
HRESULT __stdcall online_content_get_path(dword title_id, qword id, const char *folder, const char *name, dword place, dword *size, char *out)
{
	dword used = *size;
	dword length = strlen(name);
	HRESULT result = online_content_get_folder(title_id, id, folder, place, &used, out);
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
// @retail 0x3c7f64
dword __stdcall online_content_count_clusters(const char *path, dword cluster_size, long deep)
{
	char pattern[0x208];
	s_find_data found;
	dword count = 1;
	if (online_print(pattern, sizeof(pattern), "%s\\*.*", path) < 0)
		return 0;
	void *handle = FindFirstFileA(pattern, &found);
	if (handle == (void *)-1)
		return 0;
	do
	{
		if (!(found.attributes & FILE_IS_FOLDER))
			count += (found.size + cluster_size - 1) / cluster_size;
		else if (deep && found.name[0] != '.' && online_print(pattern, sizeof(pattern), "%s\\%s", path, found.name) > 0)
			count += online_content_count_clusters(pattern, cluster_size, 1);
	}
	while (FindNextFileA(handle, &found));
	CloseHandle(handle);
	return count;
}

// is there room for a package, with what an older version of it takes now
// @retail 0x3c8036
HRESULT __stdcall online_content_check_space(dword title_id, qword id, dword needed, dword *missing)
{
	HRESULT result = 0;
	char path[0x104];
	s_file_attributes attributes;
	if (!XGetContentInstallLocationFromIDs(title_id, id, path))
		return LAST_ERROR();
	s_large total;
	qword space;
	dword used = online_content_count_clusters(path, CLUSTER_SIZE, 1);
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

// Sets the end of an open file.
// @retail 0x3c817c
HRESULT c_client::file_set_size(void *file, dword size)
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
// @retail 0x3c81d1
HRESULT c_client::hex_to_number(const char *text, dword length, qword *out)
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

// Reads the list of servers for a package: its keys, sizes, the first server that can be used, and the others for later. Checks
// the room on the disk.
// @retail 0x3c8296
HRESULT c_client::package_read_server_list(s_install *task, const byte *data, dword size)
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
	result = online_content_check_space(package->title_id, package->id, list->needed, &task->missing);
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
			if (SUCCEEDED(web_url_find_path(url, length, &path, &path_length)) && path != url && path_length != 0)
			{
				length -= path_length;
				if (SUCCEEDED(web_url_read_address(url, length, &address, &port)))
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

// Ends a look-up and frees it.
// @retail 0x3c8489
void c_client::storage_lookup_close(s_lookup_task *task)
{
	release(this, &task->cache_task);
	void **cache = &task->cache;
	if (*cache != 0)
	{
		cache_close(*cache);
		*cache = 0;
	}
	if (task->request != 0)
	{
		web_request_shut_down(task->request);
		if (task->request_pooled)
			heap_free(task->request);
		else
			memory_free(task->request, TAG_LOOKUP);
		task->request = 0;
	}
	if (task->pooled)
		heap_free(task);
	else
		memory_free(task, TAG_LOOKUP);
}

// is the first name the beginning of the second one, up to a point
// @retail 0x3c8536
long __stdcall online_storage_lookup_fits(const void *a, const void *b)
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
// @retail 0x3c85a0
void __stdcall online_storage_lookup_get_host(const wchar *name, wchar *out)
{
	const wchar *start = wcschr(name + 1, '/') + 1;
	const wchar *end = wcschr(start, '/');
	wcsncpy(out, start, end - start);
}

// Looks for the name in the file with earlier answers and takes the longest one that fits and is still valid; else asks the
// server and stores the answer.
// @retail 0x3c85d2
HRESULT c_client::storage_lookup_run(s_lookup_task *task)
{
	HRESULT result = 0;
	switch (task->state)
	{
	case LOOKUP_OPEN_CACHE:
		result = task_continue(task->cache_task);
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
			cache_set_compare(task->cache, online_storage_lookup_fits);
			task->query.key = task->record.name;
			wcscpy(task->record.name, task->name);
			result = cache_find(task->cache, &task->query);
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
				result = cache_find_next(task->cache, &task->query);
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
				task->request = (s_request *)heap_allocate_cleared(sizeof(s_request), TAG_LOOKUP);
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
				cache_set_compare(task->cache, online_storage_lookup_fits);
				task->query.key = best.name;
				wcscpy(best.name, task->name);
				result = cache_find(task->cache, &task->query);
				while (SUCCEEDED(result) && task->query.found)
				{
					if (CompareFileTime(&task->record.expires, &now) < 0)
						cache_remove(task->cache, &task->query);
					wcscpy(best.name, task->name);
					result = cache_find_next(task->cache, &task->query);
				}
			}
		}
		break;
	case LOOKUP_ASK:
		text_to_utf8(&task->length, (byte *)task->text, task->name);
		result = web_request_init(SERVICE_LOOKUP, 0, "/stfd/resolvename.ashx", &task->answer, sizeof(task->answer), g_online_storage_lookup_headers, g_online_storage_lookup_headers_size, &task->length, task->length + 2, 60000, task->event, task->request, 0, 0);
		if (FAILED(result))
		{
			task->result = result;
			task->state = LOOKUP_FAILED;
		}
		task->state = LOOKUP_WAIT_ANSWER;
		break;
	case LOOKUP_WAIT_ANSWER:
		result = task_continue(task->request);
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
			cache_set_compare(task->cache, 0);
			result = cache_store(task->cache, task->cache_task, task->record.name, 0, 1);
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
		result = task_continue(task->cache_task);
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
		if (FAILED(cache_save_and_close(task->cache, task->cache_task)))
		{
			result = LOOKUP_FOUND;
			task->result = result;
			task->state = LOOKUP_DONE;
			break;
		}
		task->state = LOOKUP_WAIT_SAVE;
	case LOOKUP_WAIT_SAVE:
		result = task_continue(task->cache_task);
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
