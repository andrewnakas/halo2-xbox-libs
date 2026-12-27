// Online library: the question whether there is new content for a title (a file with earlier answers, the logon, the web
// request), and the installer of downloaded packages: checks of the signed cabinet head, its folders and hashes, other
// servers when one fails, unpacking the blocks, the small states of the installer, and its end. A package is a cabinet;
// while it is installed, cache.xcd in its folder keeps the head and how far the installation has come.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

#define ONLINE_DONE 0x1500f0                 // the task is finished; from the package: more data is needed
#define ONLINE_LOGGED_ON 0x1510f0            // of the logon task: the logon stands
#define ONLINE_E_NO_CLIENT 0x80150005        // the library is not started
#define ONLINE_E_NO_MEMORY 0x80150008
#define ONLINE_E_BUSY 0x80150009             // the task exists already
#define CONTENT_IS_NEW 0x153101
#define CONTENT_NOTHING_NEW 0x153102
#define REQUEST_AGAIN 0x15fffe               // a new request is in the buffer: connect once more
#define REQUEST_NOT_NEEDED 0x15ffff          // everything is there already: no request
#define STORAGE_NOT_CHANGED 0x15c013         // the installer then keeps what is there
#define E_INVALID_DATA 0x8007000d
#define E_SERVICE_ERROR 0x8007042a
#define E_NOT_FOUND 0x80070490
#define E_BAD_NET_REPLY 0x8007003a
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_PATH_NOT_FOUND 3
#define ERROR_NO_MORE_ITEMS 0x103            // also as the result of the list of files, like the next one
#define ERROR_IO_PENDING 0x3e5
#define HTTP_OK 200
#define HTTP_PARTIAL 206
#define HTTP_RANGE_NOT_SATISFIABLE 416

#define DOMAIN_GSRV 'VRSG'                    // the text "GSRV" in memory; its settings lie 12 places further on
#define CONTENT_SERVICE 4                    // number of the service in the table of the logon
#define CONTENT_FILE 5                       // number of the file with the earlier answers
#define CONTENT_QUERY_SIZE 0x15              // s_content_query without the padding
#define CONTENT_TASK_TAG 0x8044
#define FIRST_CONTENT_TIME 0x1c16d689bbd8600 // 2001-11-15 00:01: without an earlier answer everything after this is new

// s_content_task.state
#define CONTENT_READ_RECORD 0
#define CONTENT_WAIT_LOGON 1
#define CONTENT_SEND 2
#define CONTENT_WAIT_REPLY 3
#define CONTENT_WAIT_FILE 4
#define CONTENT_DONE 5
#define CONTENT_NO_ACCOUNT 6
// s_content_task.file_state
#define RECORDS_OPENING 1
#define RECORDS_OPEN 2
#define RECORDS_WRITING 5
#define RECORDS_WRITTEN 6

#define CABINET_VERSION 0x103
#define FILE_CONTINUED 0x8000                // attribute of a cabinet's file: a further part, date and time are its place

// s_package.flags
#define PACKAGE_READING 1                    // the cache file is read
#define PACKAGE_WRITING 2
#define PACKAGE_PLAIN 0x1000000              // not encrypted; a server checks the signature
#define PACKAGE_COUNTED 0x2000000            // counted in install_count
#define PACKAGE_UTILITY_DRIVE 0x4000000      // formats the utility drive first; has a second signature file, target.xbx
#define PACKAGE_FRESH 0x8000000              // no question for servers, no look for an earlier part
#define PACKAGE_NOT_INSTALLED 0x10000000     // looked already: it is not installed
#define PACKAGE_CONTINUED 0x20000000         // the next entry goes on with the open file
#define PACKAGE_RESUMED 0x40000000           // the cache file of an earlier attempt is used
#define PACKAGE_DONE 0x80000000              // nothing more to receive
// s_package.state: the place in the table at 56b508
#define PACKAGE_STATE_WAIT_SERVERS 0         // the list of servers, or the request of a plain package
#define PACKAGE_STATE_START 1
#define PACKAGE_STATE_READ_CACHE 2           // the head of the cache file is read
#define PACKAGE_STATE_DELETE_OLD 3           // the old folder is being deleted
#define PACKAGE_STATE_MAKE_FOLDER 4          // the folder of the cache file is being made
#define PACKAGE_STATE_FIND_FILE 5            // resumed: looks for the first file of the folder
#define PACKAGE_STATE_CHECK_INSTALLED 6
#define PACKAGE_STATE_WAIT 7                 // for wait_task, then next_state
#define PACKAGE_STATE_RECEIVE_HEAD 8
#define PACKAGE_STATE_WAIT_SIGNATURE 9       // the server's word on the signature
#define PACKAGE_STATE_UNPACK 10
#define PACKAGE_STATE_OPEN_FILE 11
#define PACKAGE_STATE_WRITE_FILE 12
#define PACKAGE_STATE_SAVE_PROGRESS 13       // the number of the folder goes into the cache file
#define PACKAGE_STATE_MAKE_FILE_FOLDER 14    // the folder of the next file is being made
#define PACKAGE_STATE_CHECK_FILE_LIST 15
#define PACKAGE_STATE_FINISH 16              // marks the signature file as complete
#define PACKAGE_STATE_DELETE_CACHE 17
#define PACKAGE_STATE_WAIT_END 18            // for end_task
#define PACKAGE_STATE_DONE 19

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memmove(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	dword __stdcall GetLastError();
	int __stdcall CloseHandle(void *);
	int __stdcall DeleteFileA(const char *);
	int __stdcall GetFileTime(void *, qword *, qword *, qword *);
	dword __stdcall XGetGameRegion();
	dword __stdcall XGetParentalControlSetting();
	int __stdcall XFormatUtilityDrive();
	int __stdcall XCloseContentSignatures(void *);
	void *__stdcall XLoadContentSignaturesEx(dword, const char *path);
	int __stdcall XInstallContentSignaturesEx(dword, dword, const char *path, dword flags);
	int __stdcall XInstallContentSignaturesWithFileName(dword, dword, const char *path, dword flags);
}

#pragma pack(push, 4)
struct s_transfer                 // an asynchronous read or write, 0x34 bytes
{
	byte unknown_00[0x1c];
	void *file;                   // 0x1c
	byte unknown_20[0x34 - 0x20];
};

struct s_cabinet                  // the head of a cabinet with its reserved part, 0x60 bytes
{
	dword signature;              // 0x0
	dword reserved_4;
	dword size;                   // 0x8
	dword reserved_c;
	dword files_offset;           // 0x10
	dword reserved_14;
	word version;                 // 0x18
	word folder_count;            // 0x1a
	word file_count;              // 0x1c
	word flags;                   // 0x1e: 1 continued, 2 to be continued, 4 with reserved parts
	word set;                     // 0x20
	word number;                  // 0x22
	word head_extra;              // 0x24: sizes of the reserved parts
	byte folder_extra;            // 0x26
	byte block_extra;             // 0x27
	byte folders_digest[0x1c];    // 0x28: of the list of folders
	byte files_digest[0x1c];      // 0x44: of the list of files
};

struct s_cabinet_folder           // 0x24 bytes
{
	dword offset;
	word block_count;
	word method;                  // 0x6
	byte digest[0x1c];            // 0x8: of its blocks
};

struct s_cabinet_file
{
	dword size;
	dword offset;
	word folder;                  // 0x8
	word date;                    // 0xa: with time, the place in the target file
	word time;                    // 0xc
	word attributes;              // 0xe
};

struct s_mirror                   // 0x1f8 bytes: another server for the package
{
	word unknown_0;
	word length;
	char url[0x1f4];
};

struct s_request                  // 0x150 bytes: a web request
{
	byte unknown_00[0x10];
	HRESULT server_result;        // 0x10: the server's own word (header X-Err), or 0
	byte unknown_14[0x150 - 0x14];
};

struct __single_inheritance c_client;
struct s_content_task;

struct s_content_query            // 0x15 bytes
{
	dword title_id;
	dword parental_control;       // 0x4
	dword flags;                  // 0x8
	qword since;                  // 0xc: only content from this time on counts
	byte country;                 // 0x14
};

struct s_content_record           // 0x1c bytes: an earlier answer
{
	dword title_id;
	byte country;                 // 0x4
	dword unknown_8;
	qword since;                  // 0xc: what the next question starts from
	qword not_before;             // 0x14: no question before this time
};

struct s_record_query { dword found, unknown_04; s_content_record *record; dword unknown_0c, unknown_10; };

struct s_content_task             // 0x298 bytes
{
	HRESULT (c_client::*run)(s_content_task *);
	void (c_client::*cleanup)(s_content_task *);
	void *event;                  // 0x8
	dword unknown_0c;
	s_request request;            // 0x10
	void *logon;                  // 0x160
	void *file_task;              // 0x164
	void *file;                   // 0x168
	dword file_state;             // 0x16c: RECORDS_..
	dword has_record;             // 0x170: there was an earlier answer
	long state;                   // 0x174: CONTENT_..
	HRESULT result;               // 0x178
	HRESULT kept_result;          // 0x17c: the result, once the file is written
	byte reply[0x100];            // 0x180
	s_content_query query;        // 0x280
};

struct s_package                  // 0x29d20 bytes
{
	void *run;
	void *cleanup;
	void *event;                  // 0x8
	dword title_id;               // 0xc: these four name the folder of the package
	dword id_low;
	dword id_high;
	dword place;                  // 0x18: kind of folder; 12: the path is folder_path
	char url[0x200];              // 0x1c
	byte key[16];                 // 0x21c
	byte public_key[0x350 - 0x22c]; // 0x22c
	long state;                   // 0x350: PACKAGE_STATE_..
	dword size;                   // 0x354: of the file that is written, or of the package's head
	dword position;               // 0x358
	dword block;                  // 0x35c: bytes of the write under way, or in front of the next block
	union
	{
		dword flags;              // 0x360
		struct { dword unknown_flags : 24; dword plain : 1; dword unknown_25 : 6; dword done : 1; };
	};
	dword folder_path;            // 0x364: address of a text if place is 12; else a number from the list of servers
	dword total;                  // 0x368: size of the whole package
	dword needed_blocks;          // 0x36c: room on the disk
	dword mirror_count;           // 0x370
	dword next_mirror;            // 0x374
	s_cabinet head;               // 0x378
	dword folder;                 // 0x3d8
	dword folder_position;        // 0x3dc
	s_cabinet_file *entry;        // 0x3e0
	const char *entry_name;       // 0x3e4
	void *entry_data;             // 0x3e8
	dword allocated;              // 0x3ec: length that the file on the disk has already
	dword checksum;               // 0x3f0
	word packed_size;             // 0x3f4
	word unpacked_size;           // 0x3f6
	dword output_size;            // 0x3f8: unpacked and not written yet
	byte hash[0x59c - 0x3fc];     // 0x3fc: of the current folder
	s_transfer file;              // 0x59c: the file that is written
	s_transfer folder_task;       // 0x5d0: makes or deletes folders
	byte unknown_604[0x628 - 0x604];
	void *files;                  // 0x628: the list of files begins with the handle of the cache file
	byte unknown_62c[0x1068 - 0x62c];
	s_cabinet_folder folders[100]; // 0x1068
	byte input[0x10000];          // 0x1e78
	char path[0x200];             // 0x11e78
	byte unpacker[0x7994];        // 0x12078
	byte output[0x8200];          // 0x19a0c
	s_mirror mirrors[65];         // 0x21c0c: the unpacker's window has the same place
	byte unknown_29c04[0x29d14 - 0x29c04];
	void *wait_task;              // 0x29d14: waited for in PACKAGE_STATE_WAIT
	void *end_task;               // 0x29d18: waited for before the end
	dword next_state;             // 0x29d1c
};

struct s_install                  // 0x29fc0 bytes: the transfer that brings the package, with the package
{
	void *run;
	void *cleanup;
	void *event;                  // 0x8
	dword unknown_0c;
	HRESULT server_result;        // 0x10: the server's own word, or 0
	byte unknown_14[0x30 - 0x14];
	dword service;                // 0x30
	dword address;                // 0x34
	word port;                    // 0x38
	word field_3a;
	byte unknown_3c[0xa8 - 0x3c];
	dword request_size;           // 0xa8: of the HTTP request
	byte *request_text;           // 0xac
	byte *buffer;                 // 0xb0
	dword buffer_size;            // 0xb4
	dword status;                 // 0xb8
	byte unknown_bc[0xd0 - 0xbc];
	qword total;                  // 0xd0: bytes to receive
	qword done;                   // 0xd8
	byte unknown_e0[0xf0 - 0xe0];
	dword received;               // 0xf0: bytes in the buffer
	byte head_state : 2;          // 0xf4: 0 when the head of the answer is through
	byte unknown_f5[3];
	byte *file_head;              // 0xf8: what a storage server sends in front of the file
	dword file_head_used;         // 0xfc
	dword file_head_size;         // 0x100
	byte unknown_104[0x140 - 0x104];
	s_request request;            // 0x140
	s_package package;            // 0x290
	void *request_task;           // 0x29fb0: puts the request together (plain packages)
};

struct s_account;
struct s_user { byte unknown_00[0x70]; };
struct s_machine { byte unknown_00[0x6c]; byte country; byte unknown_6d[3]; };

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_08[0x1c - 8];
	dword domain[2];              // 0x1c: four letters, null-terminated
	s_machine machine;            // 0x24
	long settings;                // 0x94
	byte unknown_98[0x1398 - 0x98];
	s_content_task *content_task; // 0x1398
	long content_started;         // 0x139c: somebody has asked for new content
	long install_count;           // 0x13a0: packages that are being installed

	long machine_account_save();
	HRESULT content_run(s_content_task *task);
	void content_end(s_content_task *task);
	HRESULT content_start(dword flags, void *event, s_content_task **out);
	HRESULT package_check_head(const s_cabinet *head);
	HRESULT package_check_signature(const s_package *package, const byte *head, const byte *signature);
	HRESULT package_take_servers(s_install *task);
	HRESULT package_take_signed_head(s_install *task, const byte *data);
	HRESULT package_take_folders(s_install *task, const byte *data);
	HRESULT package_begin_folder(s_package *package, dword folder);
	void package_start_over(s_package *package);
	HRESULT package_try_next_server(HRESULT error, s_install *task);
	HRESULT package_answered(s_install *task);
	long package_head_is_through(s_install *task);
	long package_wants_more(s_install *task);
	HRESULT package_wait_signature(s_install *task);
	HRESULT package_unpack(s_install *task);
	HRESULT package_file_folder_made(s_install *task);
	HRESULT package_wait_servers(s_install *task);
	HRESULT package_wait(s_install *task);
	HRESULT package_check_installed(s_install *task);
	HRESULT package_check_file_list(s_install *task);
	HRESULT package_finish(s_install *task);
	HRESULT package_wait_end(s_install *task);
	HRESULT package_delete_cache(s_install *task);
	HRESULT package_take_head(s_install *task, const byte *data);
	void package_clean_up(s_install *task);

	long logon_is_complete();
	HRESULT logon_start(s_user *users, dword *services, long service_count, void *event, void **out);
	void task_init(void *task);
	HRESULT task_continue(void *task);
	HRESULT task_close(void *task);
	void accounts_seal(s_account *account, const qword *vector);
	HRESULT accounts_list(s_user *users, dword *count);
	HRESULT web_request_get_results(s_request *, byte **data, dword *size, qword *, qword *, dword *status, long);
	HRESULT web_request_init(long, long, const char *url, void *reply, dword reply_size, long, long, void *request, dword request_size, dword timeout, void *event, s_request *, long, long);
	void cache_close(void *file);
	HRESULT cache_save(void *file, void *task);
	HRESULT cache_find(void *file, s_record_query *query);
	HRESULT cache_remove(void *file, s_record_query *query);
	HRESULT cache_open(long, long, void *event, long, void **file, void **task);
	HRESULT web_request_print_get(dword service, const char *url, dword address, byte *data, dword *used, long, long, qword *time, qword offset, long);
	HRESULT web_url_find_path(const char *url, dword length, const char **path, dword *path_length);
	HRESULT web_url_read_address(const char *url, dword length, dword *address, word *port);
	void web_request_shut_down(s_request *);
	void *memory_allocate_cleared(dword size, dword tag);
	void memory_free(void *, dword tag);
	HRESULT package_check_plain_head(s_install *task, const byte *data);
	HRESULT package_read_server_list(s_install *task, byte *data, dword size);
	HRESULT content_hash_start(const byte *key, dword key_size, dword size, dword plain, const byte *digest, void *hash);
	HRESULT content_hash_add(void *hash, const void *data, dword size);
	HRESULT content_hash_check(void *hash);
	void lzx_reset(void *unpacker);
	bool lzx_unpack(void *unpacker, dword unpacked_size, const byte *data, dword packed_size, byte *out, dword *written);
	HRESULT package_get_signature_results(s_request *, HRESULT **results, dword *count);
	HRESULT cabinet_files_start(void *file, dword offset, word count, dword flags, const byte *key, dword key_size, dword size, void *buffer, dword buffer_size, const byte *digest, void *event, void *files);
	HRESULT cabinet_files_end(void *files);
	void file_close(void *files);
	HRESULT cabinet_files_next(void *files, dword *, s_cabinet_file **entry, const char **name, void **data);
	HRESULT cabinet_files_check(void *files);
};

extern const qword g_online_user_cipher_start;

void __stdcall function_2d6f84(void *context, byte *digest);                       // XcSHAFinal
void __stdcall function_2d6f8a(void *context, const void *data, dword size);       // XcSHAUpdate
void __stdcall function_2d6f90(void *context);                                     // XcSHAInit
bool __stdcall function_36d20c(const byte *signature, const void *key, const byte *digest);   // XcVerifyPKCS1Signature
dword __stdcall function_36d212(const void *key);                                  // XcPKGetKeyLen
void __stdcall function_3303f3(qword *);
HRESULT __stdcall online_content_get_folder(dword, dword, dword, dword folder, dword, dword *size, char *path);
HRESULT __stdcall online_content_get_path(dword, dword, dword, dword folder, const char *name, dword, dword *size, char *path);
long __stdcall function_3cf9d6(long, dword, void *, dword size);
long __stdcall function_3cfa8d(long, dword, const void *, dword size);

inline void *claim(void *volatile *place, void *value)
{
	__asm
	{
		mov eax, 0
		mov ecx, place
		mov edx, value
		cmpxchg [ecx], edx
	}
}

inline long decrement(long *value)
{
	__asm
	{
		mov eax, 0xffffffff
		mov ecx, value
		xadd [ecx], eax
		dec eax
	}
}

__forceinline long get_settings(long handle, dword kind, void *data, dword size)
{
	return function_3cf9d6(handle, kind, data, size);
}

__forceinline long set_settings(long handle, dword kind, const void *data, dword size)
{
	return function_3cfa8d(handle, kind, data, size);
}

// Puts the data of the machine in front of the machine account in the settings, encrypts it and writes it back. True if it was
// written.
// @retail 0x3b0c03
long c_client::machine_account_save()
{
	byte account[0x1ec];          // its first part is the data of the machine
	if (get_settings(settings, (domain[0] == DOMAIN_GSRV ? 12 : 0) + 1, account, sizeof(account)) == 0)
		memset(account, 0, sizeof(account));
	memcpy(account, &machine, sizeof(machine));
	accounts_seal((s_account *)account, &g_online_user_cipher_start);
	return set_settings(settings, (domain[0] == DOMAIN_GSRV ? 12 : 0) + 1, account, sizeof(account)) != 0;
}

// Run: looks up the earlier answer in the file, waits for the logon, asks the server whether there is new content. When there
// is, the earlier answer is removed from the file.
// @retail 0x3b0ca0
HRESULT c_client::content_run(s_content_task *task)
{
	HRESULT result;
	if (task->state == CONTENT_NO_ACCOUNT)
	{
		result = CONTENT_NOTHING_NEW;
		goto done;
	}
	if (task->file_state == RECORDS_OPENING || task->file_state == RECORDS_WRITING)
	{
		result = task_continue(task->file_task);
		if (result == ONLINE_DONE)
		{
			if (task->file_state == RECORDS_OPENING)
				task->file_state = RECORDS_OPEN;
			else if (task->file_state == RECORDS_WRITING)
				task->file_state = RECORDS_WRITTEN;
		}
		if (FAILED(result))
			goto done;
	}
	if (task->logon != 0 && task->state >= CONTENT_WAIT_LOGON && task->state <= CONTENT_WAIT_REPLY)
	{
		result = task_continue(task->logon);
		if (result == ONLINE_LOGGED_ON)
		{
			if (task->state == CONTENT_WAIT_LOGON)
				task->state = CONTENT_SEND;
		}
		else if (FAILED(result))
			goto done;
	}
	{
		long again;
		s_content_record record;
		s_record_query query;
		do
		{
			again = 0;
			switch (task->state)
			{
			case CONTENT_READ_RECORD:
				if (task->file_state != RECORDS_OPEN)
					break;
				memset(&record, 0, sizeof(record));
				record.title_id = task->query.title_id;
				record.country = task->query.country;
				memset(&query, 0, sizeof(query));
				query.record = &record;
				result = cache_find(task->file, &query);
				if (FAILED(result))
					goto done;
				if (query.found != 0)
				{
					qword now;
					function_3303f3(&now);
					if (record.not_before > now)
					{
						result = CONTENT_NOTHING_NEW;
						goto done;
					}
					task->query.since = record.since;
					task->has_record = 1;
				}
				else
					task->query.since = FIRST_CONTENT_TIME;
				task->state = task->logon == 0 ? CONTENT_SEND : CONTENT_WAIT_LOGON;
				again = 1;
				break;
			case CONTENT_SEND:
				result = web_request_init(CONTENT_SERVICE, 1, "/xbos/ContentAvailable.ashx", task->reply, sizeof(task->reply), 0, 0, &task->query, CONTENT_QUERY_SIZE, 10000, task->event, &task->request, 0, 0);
				if (FAILED(result))
					goto done;
				task->state = CONTENT_WAIT_REPLY;
				break;
			case CONTENT_WAIT_REPLY:
				result = task_continue(&task->request);
				if (result == 0)
					break;
				if (result != CONTENT_IS_NEW)
					goto done;
				if (!task->has_record)
					goto done;
				memset(&query, 0, sizeof(query));
				task->kept_result = CONTENT_IS_NEW;
				memset(&record, 0, sizeof(record));
				record.title_id = task->query.title_id;
				record.country = task->query.country;
				query.record = &record;
				cache_remove(task->file, &query);
				result = cache_save(task->file, task->file_task);
				if (FAILED(result))
					goto done;
				task->file_state = RECORDS_WRITING;
				task->state = CONTENT_WAIT_FILE;
				break;
			case CONTENT_WAIT_FILE:
				if (task->file_state == RECORDS_WRITTEN)
					task->result = task->kept_result;
				break;
			}
		}
		while (again);
	}
	result = task->result;
done:
	if (result != 0)
	{
		task->result = result;
		task->state = CONTENT_DONE;
	}
	return result;
}

// Clean-up of the question for new content.
// @retail 0x3b0f54
void c_client::content_end(s_content_task *task)
{
	if (task != 0)
	{
		if (task->file_task != 0)
			task_close(task->file_task);
		if (task->file != 0)
			cache_close(task->file);
		if (task->logon != 0)
			task_close(task->logon);
		web_request_shut_down(&task->request);
		if (content_task == task)
			content_task = 0;
		memory_free(task, CONTENT_TASK_TAG);
	}
}

// Starts the question whether there is new content for this title; only one can run at a time. It logs on by itself if nobody
// is logged on, and ends at once if the console has no account.
// @retail 0x3b0fbe
HRESULT c_client::content_start(dword flags, void *event, s_content_task **out)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	*out = 0;
	s_content_task *task = (s_content_task *)memory_allocate_cleared(sizeof(s_content_task), CONTENT_TASK_TAG);
	if (task == 0)
		return ONLINE_E_NO_MEMORY;
	if (claim((void *volatile *)&content_task, task) != 0)
	{
		memory_free(task, CONTENT_TASK_TAG);
		return ONLINE_E_BUSY;
	}
	content_started = 1;
	task_init(task);
	task->run = &c_client::content_run;
	task->cleanup = &c_client::content_end;
	task->event = event;
	task->state = CONTENT_READ_RECORD;
	task->result = 0;
	byte country = machine.country;
	if (country == 0)
	{
		dword game_region = XGetGameRegion();
		if (game_region & 4)
			country = 0x23;                    // country numbers
		else
			country = game_region & 2 ? 0x35 : 0x67;
	}
	task->query.title_id = title_id;
	task->query.country = country;
	task->query.parental_control = XGetParentalControlSetting();
	task->query.flags = flags;
	if (!logon_is_complete())
	{
		s_user accounts[16];
		s_user users[4];
		dword service = CONTENT_SERVICE;
		dword count;
		if (FAILED(accounts_list(accounts, &count)) || count == 0)
			task->state = CONTENT_NO_ACCOUNT;
		if (task->state != CONTENT_NO_ACCOUNT)
		{
			memset(users, 0, sizeof(users));
			result = logon_start(users, &service, 1, task->event, &task->logon);
			if (FAILED(result))
				goto failed;
		}
	}
	result = cache_open(CONTENT_FILE, 0, event, 0, &task->file, &task->file_task);
	if (SUCCEEDED(result))
	{
		task->file_state = RECORDS_OPENING;
		*out = task;
		result = 0;
	}
	else
	{
failed:
		content_end(task);
		*out = 0;
	}
	return result;
}

// Checks the fixed fields in the head of the cabinet: signature, version, a set of one, sizes of the reserved parts.
// @retail 0x3b1165
HRESULT c_client::package_check_head(const s_cabinet *head)
{
	bool bad = head->signature != 'FCSM' || head->version != CABINET_VERSION || (head->flags & 7) != 4 || head->number != 0
		|| head->head_extra != 0x158 || head->folder_extra != 0x1c;
	if (bad)
		return E_INVALID_DATA;
	return 0;
}

__forceinline bool is_signed(const byte *signature, const void *key, const byte *digest)
{
	return (function_36d212(key) & 0x7fffffff) <= 0x4000 && function_36d20c(signature, key, digest);
}

// Checks the signature over the first 0x7c bytes of the head with the public key from the list of servers.
// @retail 0x3b11a5
HRESULT c_client::package_check_signature(const s_package *package, const byte *head, const byte *signature)
{
	byte context[0x74];
	byte digest[20];
	const void *key = package->public_key;
	dword size = 0x7c;
	function_2d6f90(context);
	function_2d6f8a(context, &size, sizeof(size));
	function_2d6f8a(context, head, size);
	function_2d6f84(context, digest);
	if (!is_signed(signature, key, digest))
		return E_INVALID_DATA;
	return 0;
}

// The answer to the question for servers has arrived: takes the keys and the servers from it.
// @retail 0x3b1229
HRESULT c_client::package_take_servers(s_install *task)
{
	dword status = 0;
	s_request *request = &task->request;
	byte *data;
	dword size;
	qword total;
	HRESULT result = web_request_get_results(request, &data, &size, 0, &total, &status, 0);
	if (SUCCEEDED(result))
	{
		if (status != HTTP_OK)
		{
			result = request->server_result;
			if (SUCCEEDED(result))
				result = E_SERVICE_ERROR;
		}
		else if (request->server_result == 1)
			result = E_NOT_FOUND;
		else
			result = package_read_server_list(task, data, size);
	}
	return result;
}

// Head of an encrypted package: checks the signature, decrypts the head and checks its hash and its fields.
// @retail 0x3b1298
HRESULT c_client::package_take_signed_head(s_install *task, const byte *data)
{
	s_package *package = &task->package;
	HRESULT result = package_check_signature(package, data, data + 0x80);
	if (FAILED(result))
		goto done;
	memcpy(&package->head, data, sizeof(package->head));
	result = content_hash_start(package->key, sizeof(package->key), sizeof(package->head), 0, data + 0x60, package->hash);
	if (FAILED(result))
		goto done;
	result = content_hash_add(package->hash, &package->head, sizeof(package->head));
	if (FAILED(result))
		goto done;
	result = content_hash_check(package->hash);
	if (FAILED(result))
		goto done;
	result = package_check_head(&package->head);
	if (FAILED(result))
		goto done;
	return 0;
done:
	return result;
}

// Copies the list of folders and checks its hash. Up to the first folder reaches what is kept in the cache file.
// @retail 0x3b132b
HRESULT c_client::package_take_folders(s_install *task, const byte *data)
{
	HRESULT result;
	dword size = task->package.head.folder_count * sizeof(s_cabinet_folder);
	if (task->package.head.folder_count > 100)
		goto bad;
	memcpy(task->package.folders, data, size);
	result = content_hash_start(task->package.key, sizeof(task->package.key), size, task->package.plain, task->package.head.folders_digest, task->package.hash);
	if (FAILED(result))
		goto done;
	result = content_hash_add(task->package.hash, task->package.folders, size);
	if (FAILED(result))
		goto done;
	result = content_hash_check(task->package.hash);
	if (FAILED(result))
		goto done;
	task->package.size = task->package.folders[0].offset;
	if (task->package.size < task->package.head.files_offset)
bad:
		result = E_INVALID_DATA;
	else
		result = 0;
done:
	return result;
}

// Prepares a folder of the cabinet: a fresh hash over its bytes and a fresh unpacker.
// @retail 0x3b13de
HRESULT c_client::package_begin_folder(s_package *package, dword index)
{
	s_cabinet_folder *folder = &package->folders[index];
	if (index >= package->head.folder_count)
		return E_INVALID_DATA;
	memset(&package->checksum, 0, 8);
	package->output_size = 0;
	package->block = 0;
	dword size = (index == package->head.folder_count - 1 ? package->head.size : folder[1].offset) - folder->offset;
	HRESULT result = content_hash_start(package->key, sizeof(package->key), size, package->plain, folder->digest, package->hash);
	if (FAILED(result))
		return result;
	lzx_reset(package->unpacker);
	package->folder = index;
	package->folder_position = 0;
	return 0;
}

// Gives up what an earlier attempt has left and begins the package anew.
// @retail 0x3b148c
void c_client::package_start_over(s_package *package)
{
	package->size = 0;
	package->position = 0;
	package->entry = 0;
	if (package->files != 0 && package->files != (void *)-1)
	{
		package->file.file = package->files;
		package->files = (void *)-1;
	}
	package->flags &= ~PACKAGE_RESUMED;
	package->state = PACKAGE_STATE_START;
}

// Callback when the request has failed: writes a request for the next server of the list, or returns the error if there is
// none. A resumed package asks for the rest only.
// @retail 0x3b14d3
HRESULT c_client::package_try_next_server(HRESULT error, s_install *task)
{
	s_mirror *mirror = task->package.mirrors;
	qword time;
	qword *range_time;
	qword range_start;
	dword i;
	if (task->package.flags & PACKAGE_RESUMED)
	{
		if (!GetFileTime(task->package.files, 0, 0, &time))
		{
			HRESULT_FROM_WIN32(GetLastError());         // the value is lost: the first error is returned
			goto done;
		}
		range_time = &time;
		range_start = task->package.folders[task->package.folder].offset;
	}
	else
	{
		range_time = 0;
		range_start = 0;
	}
	i = task->package.next_mirror;
	mirror += i;
	for (; i < task->package.mirror_count; i++, mirror++)
	{
		const char *path;
		dword path_length;
		dword length = mirror->length;
		if (SUCCEEDED(web_url_find_path(mirror->url, mirror->length, &path, &path_length)) && path != mirror->url && path_length != 0)
		{
			memcpy(task->package.url, path, path_length);
			task->package.url[path_length] = 0;
			if (SUCCEEDED(web_url_read_address(mirror->url, length - path_length, &task->address, &task->port)))
			{
				task->service = 0;
				task->field_3a = 0;
				dword *next = &task->package.next_mirror;     // the two pointers are only for the compiler
				*next = i + 1;
				dword *request_size = &task->request_size;
				task->request_size = task->buffer_size;
				task->status = 0;
				task->server_result = 0;
				if (FAILED(web_request_print_get(task->service, task->package.url, task->address, task->request_text, request_size, 0, 0, range_time, range_start, 0)))
					goto done;
				return REQUEST_AGAIN;
			}
		}
	}
	task->package.next_mirror = task->package.mirror_count;
done:
	return error;
}

// Callback when the head of the answer has arrived: decides by the HTTP status how the package goes on.
// @retail 0x3b1657
HRESULT c_client::package_answered(s_install *task)
{
	HRESULT result = 0;
	s_package *package = &task->package;
	switch (task->status)
	{
	case HTTP_OK:
		if ((package->flags & PACKAGE_PLAIN) && task->server_result == STORAGE_NOT_CHANGED)
		{
			task->package.flags |= PACKAGE_DONE;
			if (package->file.file != (void *)-1 && package->file.file != 0)
				CloseHandle(package->file.file);
			task->done = task->file_head_used;
			task->total = task->file_head_size;
			package->state = PACKAGE_STATE_DELETE_CACHE;
			task->server_result = 0;
		}
		else
		{
			package->state = PACKAGE_STATE_RECEIVE_HEAD;
			if (package->flags & PACKAGE_RESUMED)
				package_start_over(package);
		}
		break;
	case HTTP_PARTIAL:
	{
		qword total = task->package.total;
		if (total > task->total)
		{
			task->done = total - task->total;
			task->total = total;
		}
		break;
	}
	case HTTP_RANGE_NOT_SATISFIABLE:
		package->flags |= PACKAGE_DONE;
		package->state = PACKAGE_STATE_FINISH;
		break;
	default:
		result = package_try_next_server(E_BAD_NET_REPLY, task);
		break;
	}
	return result;
}

// Callback: true when the head of the answer is through, so that a received part can be handed to the package.
// @retail 0x3b177c
long c_client::package_head_is_through(s_install *task)
{
	return task->head_state == 0;
}

// Callback: true until the package is complete.
// @retail 0x3b1790
long c_client::package_wants_more(s_install *task)
{
	return !task->package.done;
}

// State 9: waits for the server's word on the signature of a plain package.
// @retail 0x3b17a5
HRESULT c_client::package_wait_signature(s_install *task)
{
	HRESULT result = task_continue(&task->request);
	if (result != 0)
	{
		HRESULT *results;
		dword count;
		result = package_get_signature_results(&task->request, &results, &count);
		if (SUCCEEDED(result) && count == 1 && SUCCEEDED(results[0]))
		{
			task->package.state = PACKAGE_STATE_UNPACK;
			result = 0;
		}
	}
	return result;
}

// State 10: takes the next entry of the list of files, or unpacks the next block. At the end of a folder its hash is checked;
// after the first folder the content signatures are installed.
// @retail 0x3b17f6
HRESULT c_client::package_unpack(s_install *task)
{
	HRESULT result = 0;
	s_package *package = &task->package;
	dword size;
	dword folder;
	const byte *data;
	char path[0x104];
	if (package->entry == 0)
	{
		result = cabinet_files_next(&package->files, &folder, &package->entry, &package->entry_name, &package->entry_data);
		if (FAILED(result))
			goto done;
		if (result == ERROR_IO_PENDING)
		{
			result = 0;
			goto done;
		}
		if (result == ERROR_NO_MORE_ITEMS)
		{
			result = content_hash_check(package->hash);
			if (FAILED(result))
				goto done;
			result = cabinet_files_end(&package->files);
			if (FAILED(result))
				goto done;
			package->flags |= PACKAGE_DONE;
			if (package->file.file != (void *)-1)
			{
				CloseHandle(package->file.file);
				package->file.file = (void *)-1;
			}
			package->state = PACKAGE_STATE_FINISH;
			result = ONLINE_DONE;
			goto done;
		}
		dword entry_size = package->entry->size;
		if (package->entry->attributes & FILE_CONTINUED)
		{
			package->size += entry_size;
			package->flags |= PACKAGE_CONTINUED;
		}
		else
		{
			package->position = 0;
			package->size = entry_size;
			package->state = PACKAGE_STATE_OPEN_FILE;
		}
		folder = package->entry->folder;
		if (folder != package->folder)
		{
			result = content_hash_check(package->hash);
			if (FAILED(result))
				goto done;
			if (package->folder == 0)
			{
				dword length = sizeof(path);
				if (package->file.file != (void *)-1)
				{
					CloseHandle(package->file.file);
					package->file.file = (void *)-1;
				}
				length = sizeof(path);
				result = online_content_get_folder(package->title_id, package->id_low, package->id_high, package->folder_path, package->place, &length, path);
				if (FAILED(result))
					goto done;
				if (!XInstallContentSignaturesEx(package->title_id, 0, path, 1))
					goto not_installed;
				if (package->flags & PACKAGE_UTILITY_DRIVE)
				{
					length = 0x200;
					result = online_content_get_path(package->title_id, package->id_low, package->id_high, package->folder_path, "target.xbx", package->place, &length, path);
					if (FAILED(result))
						goto done;
					if (!XInstallContentSignaturesWithFileName(package->title_id, 0, path, 3))
					{
not_installed:
						HRESULT error = HRESULT_FROM_WIN32(GetLastError());
						result = error;
						goto done;
					}
				}
			}
			result = package_begin_folder(package, folder);
			if (FAILED(result))
				goto done;
			package->state = PACKAGE_STATE_SAVE_PROGRESS;
			goto done;
		}
		if (package->state != PACKAGE_STATE_UNPACK)
			goto done;
	}
	data = task->buffer;
	size = task->received;
	if (package->unpacked_size == 0)
	{
		if (size < 8)
		{
			result = ONLINE_DONE;
			goto done;
		}
		result = content_hash_add(package->hash, data, 8);
		if (FAILED(result))
			goto done;
		*(qword *)&package->checksum = *(const qword *)data;
		size -= 8;
		data += 8;
		package->output_size = 0;
	}
	if (package->output_size == 0)
	{
		if (size >= package->packed_size)
		{
			result = content_hash_add(package->hash, data, package->packed_size);
			if (FAILED(result))
				goto done;
			dword method = package->folders[package->folder].method;
			switch (method & 15)
		{
		case 0:                                        // not packed
			memcpy(package->output, data, package->packed_size);
			package->output_size = package->packed_size;
			break;
		default:
			result = E_INVALID_DATA;
			goto done;
		case 3:                                        // LZX
			folder = 1 << ((method >> 8) & 0x1f);          // here the size of the window
			if (folder > 0x8000 || !lzx_unpack(package->unpacker, package->unpacked_size, data, package->packed_size, package->output + package->block, &package->output_size) || package->unpacked_size != package->output_size)
			{
				result = E_INVALID_DATA;
				goto done;
			}
			break;
		}
		package->output_size += package->block;
			package->block = 0;
			package->unpacked_size = (word)package->output_size;
			data += package->packed_size;
			size -= package->packed_size;
		}
		else
		{
			result = ONLINE_DONE;
			goto move;
		}
	}
	package->state = PACKAGE_STATE_WRITE_FILE;
move:
	task->received = size;
	memmove(task->buffer, data, size);
done:
	return result;
}

// State 14: the folder of the next file is made; opens the file again.
// @retail 0x3b1bf7
HRESULT c_client::package_file_folder_made(s_install *task)
{
	HRESULT result = task_continue(&task->package.folder_task);
	if (result != 0 && SUCCEEDED(result))
	{
		result = 0;
		task->package.state = PACKAGE_STATE_OPEN_FILE;
	}
	return result;
}

// State 0: waits for the list of servers, or until the request for a plain package is put together.
// @retail 0x3b1c1e
HRESULT c_client::package_wait_servers(s_install *task)
{
	HRESULT result = task_continue(task->package.flags & PACKAGE_PLAIN ? task->request_task : &task->request);
	if (result == 0 || FAILED(result))
		return result;
	if (!(task->package.flags & PACKAGE_PLAIN))
	{
		result = package_take_servers(task);
		if (FAILED(result))
			return result;
	}
	else
		result = 0;
	task->package.state = PACKAGE_STATE_START;
	return result;
}

// State 7: waits for the other task, if there is one, then goes on with the next state. No request is sent if nothing is left
// to do.
// @retail 0x3b1c78
HRESULT c_client::package_wait(s_install *task)
{
	if (task->package.wait_task != 0)
	{
		HRESULT result = task_continue(task->package.wait_task);
		if (result == 0 || FAILED(result))
			return result;
	}
	task->package.state = task->package.next_state;
	return task->package.next_state != PACKAGE_STATE_WAIT_END ? ONLINE_DONE : REQUEST_NOT_NEEDED;
}

// State 6: there is no cache file. If the content signatures can be loaded the package is installed already; otherwise begins
// to install it.
// @retail 0x3b1cba
HRESULT c_client::package_check_installed(s_install *task)
{
	void *signatures = 0;
	if (!task->package.plain)
	{
		dword size = 0x8200;
		char *path = (char *)task->package.output;
		if (SUCCEEDED(online_content_get_folder(task->package.title_id, task->package.id_low, task->package.id_high, task->package.folder_path, task->package.place, &size, path)))
		{
			path[--size] = 0;
			signatures = XLoadContentSignaturesEx(0, path);
		}
	}
	if (signatures == 0)
	{
		task->package.flags |= PACKAGE_NOT_INSTALLED;
		task->package.state = PACKAGE_STATE_START;
		if (task->package.flags & PACKAGE_UTILITY_DRIVE)
			XFormatUtilityDrive();
	}
	else
	{
		XCloseContentSignatures(signatures);
		task->package.next_state = PACKAGE_STATE_WAIT_END;
		task->package.state = PACKAGE_STATE_WAIT;
	}
	return 0;
}

// State 15: reads the list of files once to check its hash, then sets it to its beginning.
// @retail 0x3b1d61
HRESULT c_client::package_check_file_list(s_install *task)
{
	s_package *package = &task->package;
	dword size;
	HRESULT result = cabinet_files_check(&package->files);
	if (FAILED(result))
		goto failed;
	if (result != 0)
		goto done;
	size = package->size - package->head.files_offset;
	result = cabinet_files_start(package->files, package->head.files_offset, package->head.file_count, package->flags & PACKAGE_PLAIN ? 4 : 0,
		package->key, sizeof(package->key), size, 0, 0, package->head.files_digest, package->event, &package->files);
	if (SUCCEEDED(result))
	{
		if (package->flags & PACKAGE_RESUMED)
			package->state = PACKAGE_STATE_FIND_FILE;
		else
			package->state = package->flags & PACKAGE_PLAIN ? PACKAGE_STATE_WAIT_SIGNATURE : PACKAGE_STATE_UNPACK;
	}
	else
	{
failed:
		package_start_over(package);
	}
done:
	return 0;
}

// State 16: marks the content signatures as complete and closes the cache file.
// @retail 0x3b1e0f
HRESULT c_client::package_finish(s_install *task)
{
	char *path = (char *)task->package.output;
	dword size = 0x8200;
	HRESULT result = online_content_get_folder(task->package.title_id, task->package.id_low, task->package.id_high, task->package.folder_path, task->package.place, &size, path);
	if (SUCCEEDED(result))
	{
		if (!XInstallContentSignaturesEx(task->package.title_id, 0, path, 2))
			result = HRESULT_FROM_WIN32(GetLastError());
		else
		{
			file_close(&task->package.files);
			result = 0;
			task->package.state = PACKAGE_STATE_WAIT_END;
		}
	}
	return result;
}

// State 18: waits for the task that has to end before the package may end.
// @retail 0x3b1ea9
HRESULT c_client::package_wait_end(s_install *task)
{
	HRESULT result = 0;
	if (task->package.end_task != 0)
	{
		result = task_continue(task->package.end_task);
		if (result == 0 || FAILED(result))
			goto done;
		result = 0;
	}
	task->package.state = PACKAGE_STATE_DELETE_CACHE;
done:
	return result;
}

// State 17: deletes the cache file.
// @retail 0x3b1ed6
HRESULT c_client::package_delete_cache(s_install *task)
{
	file_close(&task->package.files);
	dword size = 0x200;
	HRESULT result = online_content_get_path(task->package.title_id, task->package.id_low, task->package.id_high, task->package.folder_path, "cache.xcd", task->package.place, &size, task->package.path);
	if (SUCCEEDED(result))
	{
		if (!DeleteFileA(task->package.path))
		{
			dword error = GetLastError();
			if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
				return HRESULT_FROM_WIN32(error);
		}
		task->package.state = PACKAGE_STATE_DONE;
		result = 0;
	}
	return result;
}

// Checks and takes the head: a plain package is checked by a server, an encrypted one here.
// @retail 0x3b1f63
HRESULT c_client::package_take_head(s_install *task, const byte *data)
{
	if (task->package.plain)
		return package_check_plain_head(task, data);
	return package_take_signed_head(task, data);
}

// Closes the files and requests of the package and clears it.
// @retail 0x3b1f84
void c_client::package_clean_up(s_install *task)
{
	s_package *package = &task->package;
	if (package->file.file != (void *)-1)
	{
		CloseHandle(package->file.file);
		package->file.file = (void *)-1;
	}
	file_close(&package->files);
	web_request_shut_down(&task->request);
	if (package->flags & PACKAGE_COUNTED)
	{
		package->flags &= ~PACKAGE_COUNTED;
		decrement(&install_count);
	}
	if (task->request_task != 0)
	{
		task_close(task->request_task);
		task->request_task = 0;
	}
	memset(package, 0, sizeof(*package));
}
