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

	void function_3b201f(s_install *task);
	HRESULT function_3b2024(s_install *task);
	HRESULT function_3b22c5(s_install *task);
	HRESULT function_3b2460(s_install *task);
	HRESULT function_3b260d(s_install *task);
	HRESULT function_3b26ac(s_install *task);
	HRESULT function_3b2731(s_install *task);
	HRESULT function_3b2a0a(s_install *task);
	HRESULT function_3b2b92(s_install *task);
	HRESULT function_3b2cbb(s_install *task);
	HRESULT function_3b2e12(s_package *package);
	HRESULT function_3b2e89(s_install *task, dword method, dword title_id, dword id_low, dword id_high, dword place, dword flags, dword timeout, dword wait_task, dword end_task, void *event);
	HRESULT function_3b303d(qword session, long add);
	HRESULT function_3b30b6(qword session);
	HRESULT function_3b314c(s_match_task *task, qword *session, xuid_t *key);
	HRESULT function_3b317e(s_match_task *task, byte ***rows, dword *count);
	HRESULT function_3b31f8(s_match_row *row, long, const s_column *columns, byte *out);
	HRESULT function_3b32f9(dword rows, dword count, const s_column *columns);
	dword function_3b3356(long changed_only, dword count, const s_attribute *attributes);

	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	HRESULT function_3b132b(s_install *task, const byte *data);
	HRESULT function_3b13de(s_package *package, dword folder);
	void function_3b148c(s_package *package);
	HRESULT function_3b14d3(s_install *task);
	HRESULT function_3b1657(s_install *task);
	HRESULT function_3b177c(s_install *task);
	HRESULT function_3b1790(s_install *task);
	HRESULT function_3b1f63(s_install *task, byte *data);
	void function_3b1f84(s_install *task);
	HRESULT function_3c133c(dword service, const char *url, dword port, byte *data, dword *used, long, long, qword *time, qword offset, long);
	HRESULT function_3c1d7f(s_install *task, void **event);
	HRESULT function_3c2195(s_transfer *transfer, long read);
	void function_3c21f5(void *file, void *data, dword size, s_large position, void *event, s_transfer *transfer);
	HRESULT function_3c224d(s_transfer *transfer, dword *size, byte **data);
	HRESULT function_3c817c(void *file, dword size);
	HRESULT function_3c91f1(long, const char *path, dword size, dword, void *buffer, long, long, long, void *event, s_transfer *);
	__forceinline HRESULT delete_folder(const char *path, dword size, void *name, dword name_size, void *event, s_transfer *transfer)
	{
		return function_3c91f1(1, path, size, name_size, name, 0, 0, 0, event, transfer);
	}
	__forceinline HRESULT make_folder(const char *path, dword size, void *event, s_transfer *transfer)
	{
		return function_3c91f1(0, path, size, 0, 0, 1, 0, 0, event, transfer);
	}
	__forceinline HRESULT unpack_first(s_package *package, dword size)
	{
		return function_3c9b5b(package->file.file, package->head.files_offset, package->head.file_count, package->flags & PACKAGE_PLAIN ? 4 : 0,
			package->key, 0x10, size, package->output, 0x8200, package->head.files_digest, package->event, package->files);
	}
	void function_3c991f(void *memory, dword size, void *unpacker);
	HRESULT function_3c9b5b(void *file, dword offset, word count, dword flags, const byte *key, dword key_size, dword size, void *buffer, dword buffer_size, const byte *digest, void *event, void *files);
	HRESULT function_3c9c9e(void *files, dword *, s_cabinet_file **entry, const char **name, void **data);
};

dword __stdcall function_3314b0();
HRESULT __stdcall function_3c7d1d(dword, dword, dword, dword folder, dword, dword *size, char *path);
HRESULT __stdcall function_3c7ef2(dword, dword, dword, dword folder, const char *name, dword, dword *size, char *path);

extern install_callback const data_56b508[19];           // the steps of the package, by its state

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

void c_client::function_3b201f(s_install *task)
{
	function_3b1f84(task);
}

HRESULT c_client::function_3b2024(s_install *task)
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
		result = function_3b1f63(task, task->buffer);
		if (FAILED(result))
			return result;
		if ((dword)task->total != package->head.size)
			return E_INVALID_DATA;
		result = function_3b132b(task, task->buffer + FOLDERS_OFFSET);
		if (FAILED(result))
			return result;
		if (package->size > task->total)
			return E_INVALID_DATA;
		*(dword *)(task->buffer + PROGRESS_OFFSET) = 0;
		result = function_3c817c(package->file.file, (package->size + 0x1ff) & ~0x1ff);
		if (FAILED(result))
			return result;
	}
	if (package->flags & PACKAGE_WRITING)
	{
		s_transfer *file = &package->file;
		result = function_3b065b(file);
		if (result != 0)
		{
			package->flags &= ~PACKAGE_WRITING;
			if (FAILED(result))
				return result;
			result = function_3c224d(file, &size, 0);
			if (FAILED(result))
				return result;
			task->received -= package->block;
			memmove(task->buffer, task->buffer + package->block, task->received);
			size += package->position;
			package->position += package->block;
			if (size >= package->size)
			{
				result = function_3b13de(package, 0);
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
		function_3c21f5(file->file, task->buffer, bytes, at_position(package->position), package->event, file);
		result = function_3c2195(file, 0);
		if (FAILED(result))
			return result;
		package->flags |= PACKAGE_WRITING;
	}
	return 0;
}

HRESULT c_client::function_3b22c5(s_install *task)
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
		result = function_3c7ef2(package->title_id, package->id_low, package->id_high, package->folder_path, package->entry_name, version, &size, package->path);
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
	result = function_3c817c(package->file.file, wanted);
	if (FAILED(result))
		return result;
	package->allocated = wanted;
	package->state = PACKAGE_STATE_UNPACK;
	return 0;
}

HRESULT c_client::function_3b2460(s_install *task)
{
	s_package *package = &task->package;
	s_transfer *file = &package->file;
	HRESULT result;
	if (package->flags & PACKAGE_WRITING)
	{
		dword written;
		result = function_3b065b(file);
		if (result == 0)
			return 0;
		package->flags &= ~PACKAGE_WRITING;
		if (FAILED(result))
			return result;
		result = function_3c224d(file, &written, 0);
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
				result = function_3c817c(package->file.file, package->size);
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
		result = function_3c817c(package->file.file, wanted);
		if (FAILED(result))
			return result;
		package->allocated = wanted;
	}
	function_3c21f5(file->file, package->output, bytes, at_position(package->position), package->event, file);
	result = function_3c2195(file, 0);
	if (FAILED(result))
		return result;
	package->flags |= PACKAGE_WRITING;
	return 0;
}

HRESULT c_client::function_3b260d(s_install *task)
{
	s_package *package = &task->package;
	HRESULT result = function_3b065b(&package->folder_task);
	if (result == 0 || FAILED(result))
		return result;
	{
		dword size = 0x200;
		result = function_3c7ef2(package->title_id, package->id_low, package->id_high, package->folder_path, CACHE_FILE, package->place, &size, package->path);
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

HRESULT c_client::function_3b26ac(s_install *task)
{
	s_package *package = &task->package;
	HRESULT result = function_3b065b(&package->folder_task);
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

HRESULT c_client::function_3b2731(s_install *task)
{
	s_package *package = &task->package;
	s_transfer *file = &package->file;
	dword size = 0x200;
	s_large present;
	HRESULT result = function_3c7ef2(package->title_id, package->id_low, package->id_high, package->folder_path, CACHE_FILE,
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
					function_3c21f5(file->file, package->output, (package->size + 0x1ff) & ~0x1ff, at_position(0), package->event, file);
					result = function_3c2195(file, 1);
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
			result = function_3c133c(task->service, package->url, task->address, task->buffer, &task->request_size, 0, 0, 0, 0, 0);
			if (FAILED(result))
				goto done;
			size = 0x200;
			result = function_3c7d1d(package->title_id, package->id_low, package->id_high, package->folder_path,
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
			result = function_3c7ef2(package->title_id, package->id_low, package->id_high, package->folder_path, CACHE_FILE,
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

HRESULT c_client::function_3b2a0a(s_install *task)
{
	byte *data = 0;
	s_package *package = &task->package;
	dword size;
	dword folder;
	qword time;
	HRESULT result = function_3b065b(&package->file);
	if (result == 0)
		goto done;
	if (FAILED(result))
		goto failed;
	result = function_3c224d(&package->file, &size, &data);
	if (FAILED(result))
		goto failed;
	result = function_3b1f63(task, data);
	if (FAILED(result))
		goto failed;
	result = function_3b132b(task, data + FOLDERS_OFFSET);
	if (FAILED(result))
		goto failed;
	folder = *(dword *)(data + PROGRESS_OFFSET);
	if (folder >= package->head.folder_count || folder >= 100)
		goto failed;
	result = function_3b13de(package, folder);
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
	result = function_3c133c(task->service, package->url, task->address, task->buffer, &task->request_size, 0, 0, &time, at_position(package->folders[folder].offset).value, 0);
	if (FAILED(result))
		goto failed;
	package->state = PACKAGE_STATE_CHECK_FILE_LIST;
	goto done;
failed:
	function_3b148c(package);
	result = 0;
done:
	return result;
}

HRESULT c_client::function_3b2b92(s_install *task)
{
	s_package *package = &task->package;
	dword unused;
	HRESULT result = function_3c9c9e(package->files, &unused, &package->entry, &package->entry_name, &package->entry_data);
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
		if (FAILED(function_3c7ef2(package->title_id, package->id_low, package->id_high, package->folder_path, package->entry_name, package->place, &size, package->path)))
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
	function_3b148c(package);
	return 0;
}

HRESULT c_client::function_3b2cbb(s_install *task)
{
	s_package *package = &task->package;
	HRESULT result;
	s_transfer *target = &package->cache_transfer;
	byte *data = (byte *)package->path;
	dword size;
	if (package->flags & PACKAGE_READING)
	{
		result = function_3b065b(target);
		if (result == 0)
			return 0;
		package->flags &= ~PACKAGE_READING;
		if (FAILED(result))
			return result;
		result = function_3c224d(target, &size, &data);
		if (FAILED(result))
			return result;
		if (size != 0x200)
			return E_INVALID_DATA;
		*(dword *)(data + PROGRESS_OFFSET) = package->folder;
		function_3c21f5(target->file, data, 0x200, at_position(0), package->event, target);
		result = function_3c2195(target, 0);
		if (FAILED(result))
			return result;
		package->flags |= PACKAGE_WRITING;
	}
	else if (package->flags & PACKAGE_WRITING)
	{
		result = function_3b065b(target);
		if (result == 0)
			return 0;
		package->flags &= ~PACKAGE_WRITING;
		if (FAILED(result))
			return result;
		result = function_3c224d(target, &size, &data);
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
		function_3c21f5(target->file, data, 0x200, at_position(0), package->event, target);
		result = function_3c2195(target, 1);
		if (FAILED(result))
			return result;
		package->flags |= PACKAGE_READING;
	}
	return 0;
}

HRESULT c_client::function_3b2e12(s_package *package)
{
	HRESULT result = 0;
	s_install *task = (s_install *)((byte *)package - 0x290);
	long state = task->package.state;
	if (task->package.state < PACKAGE_STATE_DONE)
		result = (this->*data_56b508[state])(task);
	else if (task->package.state != PACKAGE_STATE_DONE)
		result = E_FAIL;
	if (FAILED(result))
	{
		function_3b1f84(task);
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

HRESULT c_client::function_3b2e89(s_install *task, dword method, dword title_id, dword id_low, dword id_high, dword place, dword flags, dword timeout, dword wait_task, dword end_task, void *event)
{
	HRESULT result;
	memset(task, 0, sizeof(s_install));
	s_package *package = &task->package;
	function_3b064a(task);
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
	result = function_3c1d7f(task, &event);
	if (FAILED(result))
	{
		function_3b1f84(task);
		goto done;
	}
	function_3b064a(package);
	package->event = event;
	package->title_id = title_id;
	package->id_low = id_low;
	package->id_high = id_high;
	package->place = place;
	package->run = &c_client::function_3b2e12;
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
	task->callbacks[0] = &c_client::function_3b14d3;
	task->callbacks[1] = &c_client::function_3b1657;
	task->callbacks[2] = &c_client::function_3b177c;
	task->callbacks[3] = &c_client::function_3b1790;
	task->callbacks[4] = 0;
	task->callbacks[5] = (install_callback)&c_client::function_3b201f;
	task->tasks[0] = package;
	task->tasks[1] = package;
	task->tasks[2] = package;
	function_3c991f(package->window, 0x8000, package->unpacker);
	if (!(package->flags & PACKAGE_COUNTED))
	{
		increment(&install_count);
		package->flags |= PACKAGE_COUNTED;
	}
done:
	return result;
}

HRESULT c_client::function_3b303d(qword session, long add)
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

HRESULT c_client::function_3b30b6(qword session)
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

HRESULT c_client::function_3b314c(s_match_task *task, qword *session, xuid_t *key)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	((dword *)session)[0] = task->id_low;
	((dword *)session)[1] = task->id_high;
	struct s_four { dword a[4]; };
	*(s_four *)key = *(s_four *)task->key;
	return 0;
}

HRESULT c_client::function_3b317e(s_match_task *task, byte ***rows, dword *count)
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

HRESULT c_client::function_3b31f8(s_match_row *row, long, const s_column *columns, byte *out)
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

HRESULT c_client::function_3b32f9(dword rows, dword count, const s_column *columns)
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

dword c_client::function_3b3356(long changed_only, dword count, const s_attribute *attributes)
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
