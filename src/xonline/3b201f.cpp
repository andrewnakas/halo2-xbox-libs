// Online library: the installer of downloaded packages. A package is a cabinet that arrives over a transfer or stands on the
// disk; one function per state of the installer. Behind it: the matchmaking sessions of this console, the results of a
// search for sessions, and the sizes of packed attributes.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

#define ONLINE_DONE 0x1500f0                 // the task is finished; from the package: more data is needed
#define ONLINE_E_NO_CLIENT 0x80150005        // the library is not started
#define MATCH_E_NO_SUCH_SESSION 0x80155100   // not one of this console's sessions
#define MATCH_E_FAILED 0x8015511e            // the server did not answer with status 200
#define E_FAIL 0x80004005
#define E_INVALID_DATA 0x8007000d
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_PATH_NOT_FOUND 3
#define ERROR_NO_MORE_ITEMS 0x103            // also as the result of the list of files, like the next one
#define ERROR_IO_PENDING 0x3e5
#define HTTP_OK 200
#define GENERIC_READ_WRITE 0xc0000000
#define CP_UTF8 65001

#define CACHE_FILE "cache.xcd"               // in the folder of the package: its head, and how far the installation has come
#define FOLDERS_OFFSET 0x180                 // of the list of folders in the package
#define CACHE_HEAD_SIZE 0xf90                // up to the end of 100 folders
#define PROGRESS_OFFSET 0x7c                 // where the cache file keeps the number of the current folder
#define GROW_STEP 0x200000                   // files grow in steps of 2 MB
#define FILE_CONTINUED 0x8000                // attribute of a cabinet's file: a further part, date and time are its place

// the type of an attribute, in its id
#define ATTRIBUTE_TYPE 0xf00000
#define ATTRIBUTE_NUMBER 0
#define ATTRIBUTE_TEXT 0x100000              // UTF-8 on the line, 16-bit characters for the title
#define ATTRIBUTE_BYTES 0x200000
#define ATTRIBUTE_NULL 0xf00000              // without a value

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

typedef unsigned short wchar;

#pragma pack(push, 4)
union s_large { struct { dword low; long high; }; int64 value; };

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memmove(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	dword __stdcall GetLastError();
	int __stdcall CloseHandle(void *);
	void *__stdcall CreateFileA(const char *, dword access, dword share, void *, dword disposition, dword flags, void *);
	int __stdcall GetFileSizeEx(void *, s_large *);
	int __stdcall GetFileTime(void *, qword *, qword *, qword *);
	dword __stdcall SetFilePointer(void *, long, long *, dword);
	int __stdcall MultiByteToWideChar(dword, dword, const char *, int, wchar *, int);
	int __stdcall WideCharToMultiByte(dword, dword, const wchar *, int, char *, int, const char *, int *);
	int __stdcall lstrlenW(const wchar *);
}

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
	word flags;                   // 0x1e
	byte unknown_20[0x44 - 0x20];
	byte files_digest[0x1c];      // 0x44: of the list of files
};

struct s_cabinet_folder           // 0x24 bytes
{
	dword offset;
	word block_count;
	word method;
	byte digest[20];              // 0x8
	byte unknown_1c[8];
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

struct __single_inheritance c_client;
struct s_install;
struct s_package;
typedef HRESULT (c_client::*package_callback)(s_package *);
typedef HRESULT (c_client::*install_callback)(s_install *);

struct s_package                  // 0x29d30 bytes
{
	package_callback run;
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
	dword flags;                  // 0x360: PACKAGE_..
	dword folder_path;            // 0x364: address of a text if place is 12; else a number from the list of servers
	dword servers[4];             // 0x368: size of the package, room on the disk, number of other servers, the next one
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
	byte files[0x102c - 0x628];   // 0x628: the list of files; begins with the handle of the cache file
	s_transfer cache_transfer;    // 0x102c: the last part of the list of files, with the cache file
	byte unknown_1060[8];
	s_cabinet_folder folders[100]; // 0x1068
	byte input[0x10000];          // 0x1e78
	char path[0x200];             // 0x11e78; also a sector of the cache file
	byte unpacker[0x7994];        // 0x12078
	byte output[0x8200];          // 0x19a0c
	byte window[0x8108];          // 0x21c0c: of the unpacker; before that the other servers
	dword wait_task;              // 0x29d14: waited for in PACKAGE_STATE_WAIT
	dword end_task;               // 0x29d18: waited for before the end
	dword next_state;             // 0x29d1c: after PACKAGE_STATE_WAIT
	void *field_29d20;
	byte unknown_29d24[0xc];
};

struct s_install                  // 0x29fc0 bytes: the transfer that brings the package, with the package
{
	void *run;
	void *cleanup;
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword server_result;          // 0x10
	byte unknown_14[0x1c - 0x14];
	dword timeout;                // 0x1c
	dword started;                // 0x20: time of the last change of state
	dword method;
	dword delay;
	byte unknown_2c[4];
	dword service;                // 0x30
	dword address;                // 0x34
	byte unknown_38[0xa8 - 0x38];
	dword request_size;           // 0xa8: of the HTTP request
	byte *request_text;
	byte *buffer;                 // 0xb0
	dword buffer_size;            // 0xb4
	byte unknown_b8[0xd0 - 0xb8];
	qword total;                  // 0xd0: bytes to receive
	qword done;
	qword sent;
	byte unknown_e8[8];
	dword received;               // 0xf0: bytes in the buffer
	byte unknown_f4[0x104 - 0xf4];
	install_callback callbacks[6]; // 0x104: failed, answered, head is through, more to come, notify, clean-up
	void *tasks[3];               // 0x11c: before the request, for each part received, at the end
	byte unknown_128[0x290 - 0x128];
	s_package package;            // 0x290
};

struct s_attribute                // 0x10 bytes: a property of a session
{
	dword id;                     // bits 20-23: ATTRIBUTE_..
	dword changed;                // the server does not have the value yet
	union
	{
		qword value;
		struct { const wchar *text; dword size; };
	};
};

struct s_column { dword type; dword size; };

struct s_match_row               // a session that was found: offsets of its attributes
{
	byte unknown_00[0x50];        // begins with the size of the row
	dword count;                  // 0x50
	dword offsets[1];             // 0x54
};

struct s_match_task               // 0x50 bytes: a request to the matchmaking servers; its head is in 3b33ce.cpp
{
	byte unknown_00[0x14];
	dword id_low;                 // 0x14: the session
	dword id_high;
	dword key[4];                 // 0x1c
	byte *answer_size;            // 0x2c: a number, added to the address below
	dword status;                 // 0x30
	dword row_limit;              // 0x34: length of rows
	dword row_count;              // 0x38
	byte **rows;                  // 0x3c
	byte *answer;                 // 0x40
};

struct c_client
{
	byte unknown_0000[0x13a0];
	long install_count;           // 0x13a0: packages that are being installed
	byte unknown_13a4[0x1b7c - 0x13a4];
	qword own_sessions[4];        // 0x1b7c: made by this console, the last used first

	void package_close(s_install *task);
	HRESULT package_receive_head(s_install *task);
	HRESULT package_open_file(s_install *task);
	HRESULT package_write_file(s_install *task);
	HRESULT package_old_deleted(s_install *task);
	HRESULT package_create_cache(s_install *task);
	HRESULT package_look_for_cache(s_install *task);
	HRESULT package_resume(s_install *task);
	HRESULT package_find_file(s_install *task);
	HRESULT package_save_progress(s_install *task);
	HRESULT package_run(s_package *package);
	HRESULT package_init(s_install *task, dword method, dword title_id, dword id_low, dword id_high, dword place, dword flags, dword timeout, dword wait_task, dword end_task, void *event);
	HRESULT match_touch_session(qword session, long add);
	HRESULT match_forget_session(qword session);
	HRESULT match_session_get_info(s_match_task *task, qword *session, xuid_t *key);
	HRESULT match_search_get_results(s_match_task *task, byte ***rows, dword *count);
	HRESULT match_search_parse(s_match_row *row, long, const s_column *columns, byte *out);
	HRESULT match_search_results_length(dword rows, dword count, const s_column *columns);
	dword match_packed_size(long changed_only, dword count, const s_attribute *attributes);

	void task_init(void *task);
	HRESULT task_continue(void *task);
	HRESULT package_take_folders(s_install *task, const byte *data);
	HRESULT package_begin_folder(s_package *package, dword folder);
	void package_start_over(s_package *package);
	HRESULT package_try_next_server(s_install *task);
	HRESULT package_answered(s_install *task);
	HRESULT package_head_is_through(s_install *task);
	HRESULT package_wants_more(s_install *task);
	HRESULT package_take_head(s_install *task, byte *data);
	void package_clean_up(s_install *task);
	HRESULT web_request_print_get(dword service, const char *url, dword port, byte *data, dword *used, long, long, qword *time, qword offset, long);
	HRESULT web_request_make_event(s_install *task, void **event);
	HRESULT file_transfer_start(s_transfer *transfer, long read);
	void file_transfer_init(void *file, void *data, dword size, s_large position, void *event, s_transfer *transfer);
	HRESULT file_transfer_get_result(s_transfer *transfer, dword *size, byte **data);
	HRESULT file_set_size(void *file, dword size);
	HRESULT folder_task_init(long, const char *path, dword size, dword, void *buffer, long, long, long, void *event, s_transfer *);
	__forceinline HRESULT delete_folder(const char *path, dword size, void *name, dword name_size, void *event, s_transfer *transfer)
	{
		return folder_task_init(1, path, size, name_size, name, 0, 0, 0, event, transfer);
	}
	__forceinline HRESULT make_folder(const char *path, dword size, void *event, s_transfer *transfer)
	{
		return folder_task_init(0, path, size, 0, 0, 1, 0, 0, event, transfer);
	}
	__forceinline HRESULT unpack_first(s_package *package, dword size)
	{
		return cabinet_files_start(package->file.file, package->head.files_offset, package->head.file_count, package->flags & PACKAGE_PLAIN ? 4 : 0,
			package->key, 0x10, size, package->output, 0x8200, package->head.files_digest, package->event, package->files);
	}
	void lzx_init(void *memory, dword size, void *unpacker);
	HRESULT cabinet_files_start(void *file, dword offset, word count, dword flags, const byte *key, dword key_size, dword size, void *buffer, dword buffer_size, const byte *digest, void *event, void *files);
	HRESULT cabinet_files_next(void *files, dword *, s_cabinet_file **entry, const char **name, void **data);
};

dword __stdcall function_3314b0();
HRESULT __stdcall online_content_get_folder(dword, dword, dword, dword folder, dword, dword *size, char *path);
HRESULT __stdcall online_content_get_path(dword, dword, dword, dword folder, const char *name, dword, dword *size, char *path);

extern install_callback const g_online_package_steps[19];           // the steps of the package, by its state

inline s_large at_position(dword low)
{
	s_large position;
	position.value = low;
	return position;
}

inline long increment(long *value)
{
	__asm
	{
		mov eax, 1
		mov ecx, value
		xadd [ecx], eax
		inc eax
	}
}

// Callback when the request is closed: cleans up the package.
// @retail 0x3b201f
void c_client::package_close(s_install *task)
{
	package_clean_up(task);
}

// State 8: receives the head, the folders and the list of files, checks them and writes them into the cache file.
// @retail 0x3b2024
HRESULT c_client::package_receive_head(s_install *task)
{
	HRESULT result;
	s_package *package = &task->package;
	dword size;
	if (package->size == 0)
	{
		dword needed = CACHE_HEAD_SIZE;
		if (task->total < needed)
			needed = (dword)task->total;
		if (task->received < needed)
			return ONLINE_DONE;
		result = package_take_head(task, task->buffer);
		if (FAILED(result))
			return result;
		if ((dword)task->total != package->head.size)
			return E_INVALID_DATA;
		result = package_take_folders(task, task->buffer + FOLDERS_OFFSET);
		if (FAILED(result))
			return result;
		if (package->size > task->total)
			return E_INVALID_DATA;
		*(dword *)(task->buffer + PROGRESS_OFFSET) = 0;
		result = file_set_size(package->file.file, (package->size + 0x1ff) & ~0x1ff);
		if (FAILED(result))
			return result;
	}
	if (package->flags & PACKAGE_WRITING)
	{
		s_transfer *file = &package->file;
		result = task_continue(file);
		if (result != 0)
		{
			package->flags &= ~PACKAGE_WRITING;
			if (FAILED(result))
				return result;
			result = file_transfer_get_result(file, &size, 0);
			if (FAILED(result))
				return result;
			task->received -= package->block;
			memmove(task->buffer, task->buffer + package->block, task->received);
			size += package->position;
			package->position += package->block;
			if (size >= package->size)
			{
				result = package_begin_folder(package, 0);
				if (FAILED(result))
					return result;
				size = package->size - package->head.files_offset;
				result = unpack_first(package, size);
				if (FAILED(result))
					return result;
				package->file.file = (void *)-1;
				package->state = PACKAGE_STATE_CHECK_FILE_LIST;
				if (task->received != 0)
					return 0;
			}
			return ONLINE_DONE;
		}
	}
	if (!(package->flags & PACKAGE_WRITING))
	{
		dword bytes;
		s_transfer *file = &package->file;
		if (package->position + task->received >= package->size)
		{
			package->block = package->size - package->position;
			bytes = (package->block + 0x1ff) & ~0x1ff;
		}
		else
		{
			bytes = task->received & ~0x1ff;
			package->block = bytes;
		}
		file_transfer_init(file->file, task->buffer, bytes, at_position(package->position), package->event, file);
		result = file_transfer_start(file, 0);
		if (FAILED(result))
			return result;
		package->flags |= PACKAGE_WRITING;
	}
	return 0;
}

// State 11: opens the target of the next entry, makes its folder if there is none, and sets the length of the file, at most 2
// MB more at a time.
// @retail 0x3b22c5
HRESULT c_client::package_open_file(s_install *task)
{
	s_package *package = &task->package;
	HRESULT result;
	s_large present;
	if (!(package->entry->attributes & FILE_CONTINUED))
	{
		if (package->file.file != (void *)-1)
		{
			CloseHandle(package->file.file);
			package->file.file = (void *)-1;
		}
		dword version = package->place;
		dword size = 0x200;
		result = online_content_get_path(package->title_id, package->id_low, package->id_high, package->folder_path, package->entry_name, version, &size, package->path);
		if (FAILED(result))
			return result;
		package->file.file = CreateFileA(package->path, GENERIC_READ_WRITE, 1, 0, 4, 0x68000080, 0);
		if (package->file.file == (void *)-1)
		{
			dword error = GetLastError();
			if (error == ERROR_PATH_NOT_FOUND)
			{
				result = make_folder(package->path, size, package->event, &package->folder_task);
				if (FAILED(result))
					return result;
				package->state = PACKAGE_STATE_MAKE_FILE_FOLDER;
				return 0;
			}
			return HRESULT_FROM_WIN32(error);
		}
	}
	else if (package->file.file == (void *)-1)
		return E_FAIL;
	if (!GetFileSizeEx(package->file.file, &present))
		return HRESULT_FROM_WIN32(GetLastError());
	dword wanted = (package->size + 0x1ff) & ~0x1ff;
	if (present.value < wanted && wanted - present.low > GROW_STEP)
		wanted = ((present.low + 0x1ff) & ~0x1ff) + GROW_STEP;
	result = file_set_size(package->file.file, wanted);
	if (FAILED(result))
		return result;
	package->allocated = wanted;
	package->state = PACKAGE_STATE_UNPACK;
	return 0;
}

// State 12: writes the unpacked bytes, whole sectors as long as the file goes on. A complete file is cut to its length.
// @retail 0x3b2460
HRESULT c_client::package_write_file(s_install *task)
{
	s_package *package = &task->package;
	s_transfer *file = &package->file;
	HRESULT result;
	if (package->flags & PACKAGE_WRITING)
	{
		dword written;
		result = task_continue(file);
		if (result == 0)
			return 0;
		package->flags &= ~PACKAGE_WRITING;
		if (FAILED(result))
			return result;
		result = file_transfer_get_result(file, &written, 0);
		if (FAILED(result))
			return result;
		package->output_size -= package->block;
		package->folder_position += package->block;
		package->unpacked_size = (word)package->output_size;
		memmove(package->output, package->output + package->block, package->output_size);
		package->block = package->output_size;
		package->position += written;
		if (package->position >= package->size)
		{
			if (package->position > package->size)
			{
				result = file_set_size(package->file.file, package->size);
				if (FAILED(result))
					return result;
			}
			package->entry = 0;
		}
		else
			package->unpacked_size = 0;
		package->state = PACKAGE_STATE_UNPACK;
		return 0;
	}
	dword bytes = package->output_size;
	if (bytes >= package->size - package->position)
	{
		package->block = package->size - package->position;
		bytes = (package->block + 0x1ff) & ~0x1ff;
	}
	else
	{
		bytes &= ~0x1ff;
		package->block = bytes;
	}
	if (package->allocated < package->position + bytes)
	{
		dword wanted = (package->size + 0x1ff) & ~0x1ff;
		if (wanted - package->allocated > GROW_STEP)
			wanted = package->allocated + GROW_STEP;
		result = file_set_size(package->file.file, wanted);
		if (FAILED(result))
			return result;
		package->allocated = wanted;
	}
	file_transfer_init(file->file, package->output, bytes, at_position(package->position), package->event, file);
	result = file_transfer_start(file, 0);
	if (FAILED(result))
		return result;
	package->flags |= PACKAGE_WRITING;
	return 0;
}

// State 3: the old folder is deleted; makes the folder for the cache file.
// @retail 0x3b260d
HRESULT c_client::package_old_deleted(s_install *task)
{
	s_package *package = &task->package;
	HRESULT result = task_continue(&package->folder_task);
	if (result == 0 || FAILED(result))
		return result;
	{
		dword size = 0x200;
		result = online_content_get_path(package->title_id, package->id_low, package->id_high, package->folder_path, CACHE_FILE, package->place, &size, package->path);
		if (SUCCEEDED(result))
		{
			result = make_folder(package->path, size, package->event, &package->folder_task);
			if (SUCCEEDED(result))
			{
				package->next_state = PACKAGE_STATE_RECEIVE_HEAD;
				package->state = PACKAGE_STATE_MAKE_FOLDER;
			}
		}
	}
	return result;
}

// State 4: the folder is made; creates the cache file.
// @retail 0x3b26ac
HRESULT c_client::package_create_cache(s_install *task)
{
	s_package *package = &task->package;
	HRESULT result = task_continue(&package->folder_task);
	if (result == 0 || FAILED(result))
		goto done;
	result = 0;
	package->file.file = CreateFileA(package->path, GENERIC_READ_WRITE, 1, 0, 2, 0x60000080, 0);
	if (package->file.file == (void *)-1)
	{
		result = HRESULT_FROM_WIN32(GetLastError());
		goto done;
	}
	package->next_state = PACKAGE_STATE_RECEIVE_HEAD;
	package->state = PACKAGE_STATE_WAIT;
done:
	return result;
}

// State 1: looks for the cache file of an earlier attempt. Without one it sees whether the package is installed, then deletes
// the old folder and writes the request for the whole package.
// @retail 0x3b2731
HRESULT c_client::package_look_for_cache(s_install *task)
{
	s_package *package = &task->package;
	s_transfer *file = &package->file;
	dword size = 0x200;
	s_large present;
	HRESULT result = online_content_get_path(package->title_id, package->id_low, package->id_high, package->folder_path, CACHE_FILE,
		package->place, &size, package->path);
	if (FAILED(result))
		goto done;
	if (!(package->flags & PACKAGE_FRESH))
	{
		if (file->file != 0 && file->file != (void *)-1)
			goto next;
		file->file = CreateFileA(package->path, GENERIC_READ_WRITE, 1, 0, 3, 0x68000080, 0);
		if (file->file != (void *)-1)
		{
			if (GetFileSizeEx(file->file, &present))
			{
				if (present.low > FOLDERS_OFFSET)
				{
					package->size = CACHE_HEAD_SIZE;
					if (present.low < CACHE_HEAD_SIZE)
						package->size = present.low;
					file_transfer_init(file->file, package->output, (package->size + 0x1ff) & ~0x1ff, at_position(0), package->event, file);
					result = file_transfer_start(file, 1);
					if (FAILED(result))
						goto done;
					package->flags |= PACKAGE_RESUMED;
					package->state = PACKAGE_STATE_READ_CACHE;
				}
				goto next;
			}
		}
		else
		{
			dword error = GetLastError();
			if ((error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) && !(package->flags & PACKAGE_NOT_INSTALLED))
			{
				package->state = PACKAGE_STATE_CHECK_INSTALLED;
				goto done;
			}
		}
	}
	package->flags &= ~PACKAGE_RESUMED;
	result = 0;
next:
	if (!(package->flags & PACKAGE_RESUMED))
	{
		if (file->file != (void *)-1)
		{
			CloseHandle(file->file);
			file->file = (void *)-1;
		}
		if (!(package->flags & PACKAGE_PLAIN))
		{
			task->request_size = task->buffer_size;
			task->request_text = task->buffer;
			result = web_request_print_get(task->service, package->url, task->address, task->buffer, &task->request_size, 0, 0, 0, 0, 0);
			if (FAILED(result))
				goto done;
			size = 0x200;
			result = online_content_get_folder(package->title_id, package->id_low, package->id_high, package->folder_path,
				package->place, &size, package->path);
			if (FAILED(result))
				goto done;
			result = delete_folder(package->path, size, package->output, 0x200, package->event, &package->folder_task);
			if (FAILED(result))
				goto done;
			package->state = PACKAGE_STATE_DELETE_OLD;
		}
		else
		{
			size = 0x200;
			result = online_content_get_path(package->title_id, package->id_low, package->id_high, package->folder_path, CACHE_FILE,
				package->place, &size, package->path);
			if (FAILED(result))
				goto done;
			result = make_folder(package->path, size, package->event, &package->folder_task);
			if (FAILED(result))
				goto done;
			package->next_state = PACKAGE_STATE_RECEIVE_HEAD;
			package->state = PACKAGE_STATE_MAKE_FOLDER;
		}
	}
done:
	return result;
}

// State 2: checks the head in the cache file and writes the request for the rest, from the folder that was not finished. If
// anything is wrong it starts over.
// @retail 0x3b2a0a
HRESULT c_client::package_resume(s_install *task)
{
	byte *data = 0;
	s_package *package = &task->package;
	dword size;
	dword folder;
	qword time;
	HRESULT result = task_continue(&package->file);
	if (result == 0)
		goto done;
	if (FAILED(result))
		goto failed;
	result = file_transfer_get_result(&package->file, &size, &data);
	if (FAILED(result))
		goto failed;
	result = package_take_head(task, data);
	if (FAILED(result))
		goto failed;
	result = package_take_folders(task, data + FOLDERS_OFFSET);
	if (FAILED(result))
		goto failed;
	folder = *(dword *)(data + PROGRESS_OFFSET);
	if (folder >= package->head.folder_count || folder >= 100)
		goto failed;
	result = package_begin_folder(package, folder);
	if (FAILED(result))
		goto failed;
	if (!GetFileTime(package->file.file, 0, 0, &time))
	{
		result = HRESULT_FROM_WIN32(GetLastError());
		goto failed;
	}
	size = package->size - package->head.files_offset;
	result = unpack_first(package, size);
	if (FAILED(result))
		goto failed;
	package->file.file = (void *)-1;
	task->request_size = task->buffer_size;
	task->request_text = task->buffer;
	result = web_request_print_get(task->service, package->url, task->address, task->buffer, &task->request_size, 0, 0, &time, at_position(package->folders[folder].offset).value, 0);
	if (FAILED(result))
		goto failed;
	package->state = PACKAGE_STATE_CHECK_FILE_LIST;
	goto done;
failed:
	package_start_over(package);
	result = 0;
done:
	return result;
}

// State 5: a resumed package looks in the list of files for the first one of its folder.
// @retail 0x3b2b92
HRESULT c_client::package_find_file(s_install *task)
{
	s_package *package = &task->package;
	dword unused;
	HRESULT result = cabinet_files_next(package->files, &unused, &package->entry, &package->entry_name, &package->entry_data);
	if (FAILED(result))
		goto failed;
	if (result == ERROR_IO_PENDING)
		return 0;
	if (result == ERROR_NO_MORE_ITEMS)
		goto failed;
	if (package->entry->folder != package->folder)
		return 0;
	package->size = package->entry->size;
	package->position = 0;
	if (package->entry->attributes & FILE_CONTINUED)
	{
		dword offset = package->entry->time << 16 | package->entry->date;
		dword size = 0x200;
		if (FAILED(online_content_get_path(package->title_id, package->id_low, package->id_high, package->folder_path, package->entry_name, package->place, &size, package->path)))
			goto failed;
		package->file.file = CreateFileA(package->path, GENERIC_READ_WRITE, 1, 0, 3, 0x68000080, 0);
		if (package->file.file == (void *)-1)
			goto failed;
		if (SetFilePointer(package->file.file, offset, 0, 0) == -1)
			goto failed;
		package->size += offset;
		package->position += offset;
	}
	package->next_state = PACKAGE_STATE_OPEN_FILE;
	package->state = PACKAGE_STATE_WAIT;
	return 0;
failed:
	package_start_over(package);
	return 0;
}

// State 13: writes the number of the folder that begins now into the cache file.
// @retail 0x3b2cbb
HRESULT c_client::package_save_progress(s_install *task)
{
	s_package *package = &task->package;
	HRESULT result;
	s_transfer *target = &package->cache_transfer;
	byte *data = (byte *)package->path;
	dword size;
	if (package->flags & PACKAGE_READING)
	{
		result = task_continue(target);
		if (result == 0)
			return 0;
		package->flags &= ~PACKAGE_READING;
		if (FAILED(result))
			return result;
		result = file_transfer_get_result(target, &size, &data);
		if (FAILED(result))
			return result;
		if (size != 0x200)
			return E_INVALID_DATA;
		*(dword *)(data + PROGRESS_OFFSET) = package->folder;
		file_transfer_init(target->file, data, 0x200, at_position(0), package->event, target);
		result = file_transfer_start(target, 0);
		if (FAILED(result))
			return result;
		package->flags |= PACKAGE_WRITING;
	}
	else if (package->flags & PACKAGE_WRITING)
	{
		result = task_continue(target);
		if (result == 0)
			return 0;
		package->flags &= ~PACKAGE_WRITING;
		if (FAILED(result))
			return result;
		result = file_transfer_get_result(target, &size, &data);
		if (FAILED(result))
			return result;
		if (package->flags & PACKAGE_CONTINUED)
		{
			package->state = PACKAGE_STATE_UNPACK;
			package->flags &= ~PACKAGE_CONTINUED;
		}
		else
			package->state = PACKAGE_STATE_OPEN_FILE;
	}
	else
	{
		file_transfer_init(target->file, data, 0x200, at_position(0), package->event, target);
		result = file_transfer_start(target, 1);
		if (FAILED(result))
			return result;
		package->flags |= PACKAGE_READING;
	}
	return 0;
}

// Run of the package: does the step for its state. After an error the package is cleaned up and stays at the end.
// @retail 0x3b2e12
HRESULT c_client::package_run(s_package *package)
{
	HRESULT result = 0;
	s_install *task = (s_install *)((byte *)package - 0x290);
	long state = task->package.state;
	if (task->package.state < PACKAGE_STATE_DONE)
		result = (this->*g_online_package_steps[state])(task);
	else if (task->package.state != PACKAGE_STATE_DONE)
		result = E_FAIL;
	if (FAILED(result))
	{
		package_clean_up(task);
		task->result = result;
		task->package.state = PACKAGE_STATE_DONE;
	}
	if (task->package.state == PACKAGE_STATE_DONE)
	{
		result = task->result;
		if (SUCCEEDED(result))
			result = ONLINE_DONE;
	}
	if (state != task->package.state)
		task->started = function_3314b0();
	return result;
}

// Prepares a package and the request that brings it. The request runs the package before it starts, after each received part
// and at the end.
// @retail 0x3b2e89
HRESULT c_client::package_init(s_install *task, dword method, dword title_id, dword id_low, dword id_high, dword place, dword flags, dword timeout, dword wait_task, dword end_task, void *event)
{
	HRESULT result;
	memset(task, 0, sizeof(s_install));
	s_package *package = &task->package;
	task_init(task);
	task->event = event;
	task->buffer = package->input;
	task->buffer_size = sizeof(package->input);
	task->result = 0;
	task->timeout = timeout;
	task->sent = 0;
	task->done = 0;
	task->total = 0;
	task->delay = 0;
	task->method = method;
	result = web_request_make_event(task, &event);
	if (FAILED(result))
	{
		package_clean_up(task);
		goto done;
	}
	task_init(package);
	package->event = event;
	package->title_id = title_id;
	package->id_low = id_low;
	package->id_high = id_high;
	package->place = place;
	package->run = &c_client::package_run;
	package->state = PACKAGE_STATE_WAIT_SERVERS;
	package->next_state = PACKAGE_STATE_DONE;
	package->servers[0] = 0;
	package->servers[1] = 0;
	package->servers[2] = 0;
	package->servers[3] = 0;
	package->flags = flags;
	package->wait_task = wait_task;
	package->end_task = end_task;
	if (flags & PACKAGE_FRESH)
		package->state = PACKAGE_STATE_START;
	task->callbacks[0] = &c_client::package_try_next_server;
	task->callbacks[1] = &c_client::package_answered;
	task->callbacks[2] = &c_client::package_head_is_through;
	task->callbacks[3] = &c_client::package_wants_more;
	task->callbacks[4] = 0;
	task->callbacks[5] = (install_callback)&c_client::package_close;
	task->tasks[0] = package;
	task->tasks[1] = package;
	task->tasks[2] = package;
	lzx_init(package->window, 0x8000, package->unpacker);
	if (!(package->flags & PACKAGE_COUNTED))
	{
		increment(&install_count);
		package->flags |= PACKAGE_COUNTED;
	}
done:
	return result;
}

// Puts a session in front of the list of the last four of this console. If it is not in the list it is added, or an error if
// that is not wanted.
// @retail 0x3b303d
HRESULT c_client::match_touch_session(qword session, long add)
{
	for (dword i = 0; i < 4; i++)
	{
		if (own_sessions[i] != 0 && memcmp(&session, &own_sessions[i], sizeof(session)) == 0)
		{
			memmove(&own_sessions[1], own_sessions, i * sizeof(session));
			own_sessions[0] = session;
			return 0;
		}
	}
	if (!add)
		return MATCH_E_NO_SUCH_SESSION;
	memmove(&own_sessions[1], own_sessions, 3 * sizeof(session));
	own_sessions[0] = session;
	return 0;
}

// Takes a session out of the list; an error if it is not one of this console.
// @retail 0x3b30b6
HRESULT c_client::match_forget_session(qword session)
{
	byte none[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	for (dword i = 0; i < 4; i++)
	{
		if (own_sessions[i] != 0 && memcmp(&session, &own_sessions[i], sizeof(session)) == 0)
		{
			memmove(&own_sessions[i], &own_sessions[i + 1], (3 - i) * sizeof(session));
			own_sessions[3] = *(qword *)none;
			return 0;
		}
	}
	return MATCH_E_NO_SUCH_SESSION;
}

// The id and the key of a session that was made.
// @retail 0x3b314c
HRESULT c_client::match_session_get_info(s_match_task *task, qword *session, xuid_t *key)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	((dword *)session)[0] = task->id_low;
	((dword *)session)[1] = task->id_high;
	struct s_four { dword a[4]; };
	*(s_four *)key = *(s_four *)task->key;
	return 0;
}

// Cuts the answer of a search into its rows and gives the list of them.
// @retail 0x3b317e
HRESULT c_client::match_search_get_results(s_match_task *task, byte ***rows, dword *count)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	HRESULT result = 0;
	*count = 0;
	if (task->status != HTTP_OK)
		result = MATCH_E_FAILED;
	else
	{
		byte *data = task->answer;
		byte *row = data + 12;
		byte *end = task->answer_size + (dword)data;
		for (dword i = 0; i < task->row_limit; i++)
		{
			if (row + 0x54 > end)
				break;
			byte *next = row + *(dword *)row;
			if (next <= end)
			{
				task->rows[i] = row;
				(*count)++;
			}
			row = next;
		}
		*rows = task->rows;
		task->row_count = *count;
	}
	return result;
}

// Copies the attributes of a session that was found into a record of the title, one behind the other in the order of the
// columns.
// @retail 0x3b31f8
HRESULT c_client::match_search_parse(s_match_row *row, long, const s_column *columns, byte *out)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	byte *to = out;
	for (dword i = 0; i < row->count; i++)
	{
		const byte *value = (byte *)row + row->offsets[i];
		switch (*(dword *)value)
		{
		case ATTRIBUTE_NUMBER:
			((dword *)to)[0] = *(dword *)(value + 4);
			((dword *)to)[1] = *(dword *)(value + 8);
			to += 8;
			break;
		case ATTRIBUTE_TEXT:
		{
			const char *text = (const char *)value + 6;
			MultiByteToWideChar(CP_UTF8, 0, text, *(word *)(value + 4), (wchar *)to, MultiByteToWideChar(CP_UTF8, 0, text, *(word *)(value + 4), 0, 0));
			to += columns[i].size;
			break;
		}
		case ATTRIBUTE_BYTES:
			*(word *)to = *(word *)(value + 4);
			to += 2;
			memcpy(to, value + 6, *(word *)(value + 4));
			to += columns[i].size;
			break;
		case ATTRIBUTE_NULL:
			if (columns[i].type == ATTRIBUTE_BYTES)
			{
				*(word *)to = 0;
				to += 2;
			}
			to += columns[i].size;
			break;
		}
	}
	return 0;
}

// How large the answer to a search can get, for so many rows with these columns.
// @retail 0x3b32f9
HRESULT c_client::match_search_results_length(dword rows, dword count, const s_column *columns)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	dword size = 0x54;
	for (dword i = 0; i < count; i++)
	{
		size += 8;
		switch (columns[i].type)
		{
		case ATTRIBUTE_NUMBER:
			size += 8;
			break;
		case ATTRIBUTE_TEXT:
			size += columns[i].size * 2 + 2;
			break;
		case ATTRIBUTE_BYTES:
			size += columns[i].size + 2;
			break;
		}
	}
	return size * rows + 0x5c;
}

// How many bytes the attributes take in a request; if wanted, only those that have changed.
// @retail 0x3b3356
dword c_client::match_packed_size(long changed_only, dword count, const s_attribute *attributes)
{
	dword size = 0;
	for (dword i = 0; i < count; i++)
	{
		if (changed_only && !attributes[i].changed)
			continue;
		size += 8;
		switch (attributes[i].id & ATTRIBUTE_TYPE)
		{
		case ATTRIBUTE_NUMBER:
			size += 8;
			break;
		case ATTRIBUTE_TEXT:
			size += WideCharToMultiByte(CP_UTF8, 0, attributes[i].text, lstrlenW(attributes[i].text) + 1, 0, 0, 0, 0) + 2;
			break;
		case ATTRIBUTE_BYTES:
			size += attributes[i].size + 2;
			break;
		}
	}
	return size;
}
