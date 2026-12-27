// Online library: the address of the current server, the start of a look-up of a name on the server, tasks that make or delete
// a folder with everything in it, find files or walk through a tree of folders, the running hash of a download (plain
// or keyed), the front of the unpacker, the signature functions with the key of the logon, and the reader for the file list of a cabinet.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memcpy 0x320890

typedef unsigned short wchar;

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	unsigned int strlen(const char *);
	char *strcpy(char *, const char *);
	int __cdecl _stricmp(const char *, const char *);
	dword __stdcall GetLastError();
	void __stdcall SetLastError(dword);
	int __stdcall CloseHandle(void *);
	int __stdcall GetFileAttributesExA(const char *, int, void *);
	int __stdcall CreateDirectoryA(const char *, void *);
	int __stdcall RemoveDirectoryA(const char *);
	int __stdcall DeleteFileA(const char *);
	void *__stdcall FindFirstFileA(const char *, struct s_found_file *);
	int __stdcall FindNextFileA(void *, struct s_found_file *);
	char *__stdcall lstrcpynA(char *, const char *, int);
	void *__stdcall LocalAlloc(dword flags, dword size);
	void *__stdcall LocalFree(void *);
	void __stdcall XShaHmacInitialize(const byte *key, dword key_size, byte *context);
	void __stdcall XShaHmacComputeFinal(byte *context, const byte *key, dword key_size, byte *digest);
}

#pragma pack(push, 4)
struct s_file_attributes          // 0x24 bytes
{
	dword attributes;
	qword times[3];
	dword size_high, size_low;
};

struct s_found_file               // 0x140 bytes
{
	dword attributes;
	qword times[3];
	dword size_high, size_low;
	dword unknown_24[2];
	char name[260];               // 0x2c
	char short_name[14];
};

struct __single_inheritance c_client;

struct s_lookup_task              // 0x628 bytes: looks up a name, in a cache with earlier answers first
{
	HRESULT (c_client::*run)(s_lookup_task *);
	void (c_client::*cleanup)(s_lookup_task *);
	void *event;                  // 0x8
	void *request;                // 0xc
	dword state;                  // 0x10
	HRESULT result;               // 0x14
	long request_pooled;          // 0x18: the request is from the heap of the library itself
	long pooled;                  // 0x1c: the task is
	byte unknown_20[0x4f8 - 0x20];
	void *cache_task;             // 0x4f8
	byte unknown_4fc[0x590 - 0x4fc];
	wchar name[64];               // 0x590
	void *cache;                  // 0x610
	byte unknown_614[0x628 - 0x614];
};

struct s_name_list { dword count; const char *names[2]; };

struct s_folder_task              // 0x58 bytes
{
	HRESULT (c_client::*run)(s_folder_task *);
	void (c_client::*cleanup)(s_folder_task *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword kind;                   // 0x10: FOLDER_..
	char *path;                   // 0x14: what is made or deleted; for a search first the pattern, then each name that is found
	dword size;                   // 0x18: length of the whole path
	dword capacity;               // 0x1c: room in path
	char *name;                   // 0x20: the folder found in the current one
	dword name_length;            // 0x24
	dword length;                 // 0x28: of the path of the folder that is being deleted
	dword position;               // 0x2c: end of the part that is being made
	dword flags;                  // 0x30: MAKE_.., DELETE_.., FIND_..
	void *find;                   // 0x34
	void *found_task;             // 0x38: runs for each file or folder that is found
	void *last_task;              // 0x3c: runs at the end
	s_name_list kept_folders;     // 0x40: these stay; the lists are always empty
	s_name_list kept_files;       // 0x4c
};

struct s_walk_task                // 0x378 bytes
{
	HRESULT (c_client::*run)(s_walk_task *);
	void (c_client::*cleanup)(s_walk_task *);
	void *event;                  // 0x8
	dword state;                  // 0xc: WALK_..
	HRESULT result;               // 0x10
	char *path;                   // 0x14
	dword length;                 // 0x18
	char *target;                 // 0x1c: a second path that moves along
	dword target_length;          // 0x20
	dword capacity;               // 0x24: room in each path
	dword field_28;               // 0x28: from the caller, not used
	s_found_file found;           // 0x2c
	dword depth;                  // 0x16c
	void *finds[128];             // 0x170: the search in the folder of each depth
	void *folder_task;            // 0x370: runs for each folder, if there is one
	void *file_task;              // 0x374: runs for each file, if there is one
};

struct s_digest { byte hash[20]; dword nonce[2]; };

struct s_hash                     // 0x1a0 bytes: a running hash over a part of a cabinet, which is decrypted at the same time
{
	dword size;                   // 0x0: -1 unknown
	dword done;                   // 0x4: bytes that were added
	dword flags;                  // 0x8: HASH_..
	const byte *key;              // 0xc
	dword key_size;               // 0x10
	byte digest[20];              // 0x14: what the hash has to be
	byte context[0x74];           // 0x28
	byte cipher[0x104];           // 0x9c
};

struct s_transfer                 // an asynchronous read or write, 0x34 bytes
{
	byte unknown_00[0x34];
};

struct s_cabinet_file             // an entry of the list; its name follows
{
	dword size;
	dword offset;                 // in the unpacked folder
	word folder;                  // 0x8
	word date;                    // 0xa: with time, the place in the target file
	word time;                    // 0xc
	word attributes;              // 0xe
};

struct s_file_list                // 0xa3c bytes
{
	void *file;
	dword unknown_04;
	qword offset;                 // 0x8: where the next block is in the file
	byte *buffer;                 // 0x10
	dword buffer_size;            // 0x14
	word index;                   // 0x18: of the next entry
	word count;                   // 0x1a: of the entries
	word start;                   // 0x1c: what is in the buffer and not handed out yet
	word end;                     // 0x1e
	word unknown_20;
	byte flags;                   // 0x22: LIST_..
	byte padding;                 // 0x23: so that the next entry begins at a multiple of 4
	byte own_buffer[0x840];       // 0x24
	s_hash hash;                  // 0x864
	s_transfer transfer;          // 0xa04
	void *event;                  // 0xa38
};

struct s_unpacker                 // 0x7994 bytes
{
	byte *window;
	dword window_size;            // 0x4
	dword window_mask;            // 0x8
	dword last_offsets[3];        // 0xc: the last three distances
	short main_table[0x400];      // 0x18: symbol, or minus the number of a node
	short length_table[0x100];    // 0x818
	byte main_lengths[0xa18];     // 0xa18: bits of each symbol
	byte length_lengths[249];     // 0x1430
	byte unknown_1529[3];
	byte low_table[0x80];         // 0x152c: code for the low three bits of a distance
	byte low_lengths[8];          // 0x15ac
	short main_nodes[0x1430][2];  // 0x15b4
	short length_nodes[498][2];   // 0x6674
	const byte *input;            // 0x6e3c
	const byte *input_end;        // 0x6e40
	byte *output;                 // 0x6e44
	dword position;               // 0x6e48: bytes unpacked so far
	byte old_main_lengths[0xa18]; // 0x6e4c
	byte old_length_lengths[249]; // 0x7864
	byte unknown_795d[3];
	dword bits;                   // 0x7960: the next bits of the input, the first one on top
	char bit_count;               // 0x7964: how many of them, less 16
	byte unknown_7965[3];
	dword slots;                  // 0x7968: for distances, by the size of the window
	bool first_block;             // 0x796c
	bool failed;                  // 0x796d
	dword window_position;        // 0x7970
	dword translated_size;        // 0x7974: size of the program whose call addresses are packed as absolute ones; 0 = none
	dword translated_position;    // 0x7978
	dword frame;                  // 0x797c: how many blocks were unpacked
	long block_size;              // 0x7980
	long block_left;              // 0x7984
	long block_type;              // 0x7988: BLOCK_..
	long state;                   // 0x798c: UNPACK_..
	bool long_matches;            // 0x7990: matches over 257 bytes have a length of their own; never set
};

struct s_signing_key { byte unknown_00[0x50]; byte key[0x14]; };   // from the server; the first part goes out with each signature
struct s_signature { byte unknown_00[0x50]; byte digest[0x14]; };

struct s_signature_context        // 0x7c bytes: a signature that is being made
{
	dword flags;
	const byte *key;              // 0x4
	byte context[0x74];           // 0x8
};
#pragma pack(pop)

struct s_request;
struct c_client;
typedef HRESULT (c_client::*walk_state)(s_walk_task *);

struct c_client
{
	byte unknown_0000[0x6bc];
	s_signing_key signing_key;    // 0x6bc
	dword signing_key_known;      // 0x720
	byte unknown_0724[0x1b9c - 0x724];
	dword server_address;         // 0x1b9c: of the server whose name was looked up last

	HRESULT storage_open_server(dword address, dword *out);
	HRESULT storage_lookup_start(const wchar *name, long no_cache, long pooled, void *event, s_lookup_task **out);
	HRESULT path_cut_last(char *path, dword *length);
	HRESULT path_add_next(char *path, dword end, dword *length);
	HRESULT folder_make_step(s_folder_task *task);
	long folder_is_in_list(const s_name_list *list, const char *name);
	HRESULT folder_delete_step(s_folder_task *task);
	HRESULT folder_find_step(s_folder_task *task);
	void folder_task_stop_search(s_folder_task *task);
	HRESULT folder_task_run(s_folder_task *task);
	void folder_task_close(s_folder_task *task);
	HRESULT folder_task_init(long kind, char *path, dword size, dword capacity, char *name, long flags, void *found_task, void *last_task, void *event, s_folder_task *task);
	HRESULT folder_walk_next(s_walk_task *task);
	HRESULT folder_walk_run_folder_task(s_walk_task *task);
	HRESULT folder_walk_run_file_task(s_walk_task *task);
	void folder_walk_stop_search(s_walk_task *task);
	HRESULT folder_walk_end(s_walk_task *task);
	HRESULT folder_walk_run(s_walk_task *task);
	void folder_walk_close(s_walk_task *task);
	HRESULT folder_walk_init(char *path, char *target, dword capacity, dword field_28, void *folder_task, void *file_task, void *event, s_walk_task *task);
	HRESULT content_hash_start(const byte *key, dword key_size, dword size, dword plain, const s_digest *digest, s_hash *hash);
	HRESULT content_hash_add(s_hash *hash, byte *data, dword size);
	HRESULT content_hash_check(s_hash *hash);
	HRESULT content_hash_get_rest(const s_hash *hash, dword *left);
	void lzx_reset(s_unpacker *unpacker);
	bool lzx_init(byte *window, dword size, s_unpacker *unpacker);
	bool lzx_unpack(s_unpacker *unpacker, dword unpacked_size, const byte *data, dword packed_size, byte *out, dword *written);
	HRESULT package_get_signature_results(s_request *request, HRESULT **results, dword *count);
	HRESULT cabinet_files_start(void *file, dword offset, word count, dword flags, const byte *key, dword key_size, dword size, byte *buffer, dword buffer_size, const s_digest *digest, void *event, s_file_list *list);
	HRESULT cabinet_files_end(s_file_list *list);
	void file_close(void **file);
	HRESULT cabinet_files_next(s_file_list *list, dword *index, s_cabinet_file **entry, const char **name, dword *name_length);
	HRESULT cabinet_files_check(s_file_list *list);

	__forceinline void *allocate(long pooled, dword size, dword tag)
	{
		return pooled ? heap_allocate_cleared(size, tag) : memory_allocate_cleared(size, tag);
	}
	const s_signing_key *get_signing_key() { return signing_key_known ? &signing_key : 0; }

	void task_init(void *task);
	HRESULT task_continue(void *task);
	HRESULT web_request_get_results(s_request *request, HRESULT **data, dword *size, qword *total, qword *position, dword *status, long);
	HRESULT cache_open(long kind, long compare, void *event, long pooled, void **file, void **task);
	void *memory_allocate_cleared(dword size, dword tag);
	void memory_free(void *, dword tag);
	void *heap_allocate_cleared(dword size, dword tag);
	void heap_free(void *);
	HRESULT file_transfer_start(s_transfer *transfer, long read);
	void file_transfer_init(void *file, void *data, dword size, qword position, void *event, s_transfer *transfer);
	HRESULT file_transfer_get_result(s_transfer *transfer, dword *size, byte **data);
	void storage_lookup_close(s_lookup_task *task);
	HRESULT storage_lookup_run(s_lookup_task *task);
};

void __stdcall function_2d61cb(void *event);
void __stdcall function_2d64bb(byte *context, const void *data, dword size);       // XcHMAC's update
void __stdcall function_2d6f84(void *context, void *digest);                       // XcSHAFinal
void __stdcall function_2d6f8a(void *context, const void *data, dword size);       // XcSHAUpdate
void __stdcall function_2d6f90(void *context);                                     // XcSHAInit
void __stdcall function_36d1e8(void *cipher, dword size, void *data);              // XcRC4Crypt
void __stdcall function_36d1ee(void *cipher, dword size, const void *key);         // XcRC4Key
void __stdcall online_storage_lookup_get_host(const wchar *from, wchar *name);
void __stdcall lzx_reset_translation(s_unpacker *unpacker);
long __stdcall lzx_unpack_blocks(s_unpacker *unpacker, dword size);
void __stdcall lzx_start_frame(s_unpacker *unpacker);
HRESULT __stdcall function_3cd316(dword address, dword service, dword *out);
void __stdcall function_3cd344(dword address);

extern c_client *g_online_client;
extern const walk_state g_online_folder_walk_steps[4];
extern const byte g_lzx_distance_bits[];
extern void *(__stdcall *g_online_signature_begin_call)(dword flags);
extern dword (__stdcall *g_online_signature_add_call)(void *hash, const void *data, dword size);
extern dword (__stdcall *g_online_signature_end_call)(void *hash, void *signature);

#define ONLINE_DONE 0x1500f0             // the task is finished
#define ONLINE_E_NO_CLIENT 0x80150005    // the library is not started
#define E_NOTIMPL 0x80004001
#define E_FAIL 0x80004005
#define E_INVALID_DATA 0x8007000d
#define E_OUTOFMEMORY 0x8007000e
#define E_BAD_LENGTH 0x80070018
#define E_FILE_EXISTS 0x80070050
#define E_BUFFER_TOO_SMALL 0x8007007a
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_PATH_NOT_FOUND 3
#define ERROR_NOT_ENOUGH_MEMORY 8
#define ERROR_NO_MORE_FILES 0x12
#define ERROR_NOT_READY 0x15
#define ERROR_DIR_NOT_EMPTY 0x91
#define FILE_IS_FOLDER 0x10              // FILE_ATTRIBUTE_DIRECTORY
#define INVALID_HANDLE (void *)-1

#define SERVICE_STORAGE 0xf
#define CACHE_SERVER_NAMES 10            // kind of cache file
#define TAG_LOOKUP 0x50
#define TAG_FOLDER_TASK 0xd
#define LOOKUP_OPEN_CACHE 0              // s_lookup_task.state, where a look-up begins
#define LOOKUP_ASK 2

// s_folder_task.kind
#define FOLDER_MAKE 0
#define FOLDER_DELETE 1                  // with everything in it
#define FOLDER_FIND 2
// s_folder_task.flags; the caller gives the lower half
#define MAKE_WITHOUT_LAST 1              // the last part of the path is the name of a file
#define MAKE_FROM_HERE 0x80000000        // a part of the path that exists is found; the rest is made
#define DELETE_EMPTY 0x40000000          // everything in the folder is gone, now the folder itself
#define FIND_FILES 1
#define FIND_FOLDERS 2
#define FIND_TASK_RUNS 0x20000000        // the task for the last one is at work

// s_walk_task.state, the place in online_folder_walk_steps
#define WALK_NEXT 0
#define WALK_FOLDER 1                    // the task for a folder is at work
#define WALK_FILE 2                      // the task for a file is at work
#define WALK_END 3
#define WALK_DONE 4

#define LITERALS 0x100                   // symbols of the main code that are bytes; behind them 8 for each slot of distances
#define LENGTH_SYMBOLS 249
// s_unpacker.state
#define UNPACK_BLOCK_STARTS 1
#define UNPACK_IN_BLOCK 2

#define HASH_PLAIN 1                     // no key, no encryption: only SHA-1

// Turns the address of a server into one that the network can use for the storage service, and keeps it. An earlier one is
// given up.
// @retail 0x3c8a68
HRESULT c_client::storage_open_server(dword address, dword *out)
{
	HRESULT result = function_3cd316(address, SERVICE_STORAGE, &address);
	if (result == 0)
	{
		if (memcmp(&address, &server_address, sizeof(address)) != 0)
		{
			if (server_address != 0)
				function_3cd344(server_address);
			server_address = address;
		}
		*out = address;
	}
	return result;
}

// Starts to look for the server of a path, with or without the file of earlier answers.
// @retail 0x3c8ab3
HRESULT c_client::storage_lookup_start(const wchar *name, long no_cache, long pooled, void *event, s_lookup_task **out)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	s_lookup_task *task = (s_lookup_task *)allocate(pooled, sizeof(s_lookup_task), TAG_LOOKUP);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->pooled = pooled;
	online_storage_lookup_get_host(name, task->name);
	task_init(task);
	task->result = E_FAIL;
	task->run = &c_client::storage_lookup_run;
	task->cleanup = &c_client::storage_lookup_close;
	task->event = event;
	if (no_cache == 0)
	{
		task->state = LOOKUP_OPEN_CACHE;
		task->request_pooled = 1;
		result = cache_open(CACHE_SERVER_NAMES, 0, event, pooled, &task->cache, &task->cache_task);
		if (SUCCEEDED(result))
			goto started;
		task->cache = 0;
		task->cache_task = 0;
	}
	task->request_pooled = pooled;
	task->request = allocate(pooled, 0x150, TAG_LOOKUP);
	if (task->request == 0)
	{
		result = E_OUTOFMEMORY;
		if (task->pooled)
			heap_free(task);
		goto done;
	}
	result = 0;
	task->state = LOOKUP_ASK;
started:
	*out = task;
done:
	return result;
}

// Cuts a path at its last backslash.
// @retail 0x3c8bc4
HRESULT c_client::path_cut_last(char *path, dword *length)
{
	dword left = *length;
	char *at = path + left;
	while (left != 0)
	{
		left--;
		at--;
		if (*at == '\\')
		{
			*at = 0;
			*length = left;
			return 0;
		}
	}
	return E_FAIL;
}

// The way back: puts the backslash in again, so that the path has one part more. 1 = it is complete.
// @retail 0x3c8bee
HRESULT c_client::path_add_next(char *path, dword end, dword *length)
{
	dword used = *length;
	char *at = path + used;
	if (used < end)
	{
		*at = '\\';
		do
		{
			at++;
			used++;
			if (*at == 0)
			{
				*length = used;
				return used == end;
			}
		} while (used < end);
	}
	return E_FAIL;
}

// Goes back to a part of the path that exists, then makes one folder after the other.
// @retail 0x3c8c26
HRESULT c_client::folder_make_step(s_folder_task *task)
{
	HRESULT result = 0;
	if (!(task->flags & MAKE_FROM_HERE))
	{
		s_file_attributes attributes;
		if (!GetFileAttributesExA(task->path, 0, &attributes))
		{
			dword error = GetLastError();
			if (error == ERROR_PATH_NOT_FOUND || error == ERROR_FILE_NOT_FOUND)
			{
				if (task->position == 0)
				{
					result = E_INVALID_DATA;
					goto done;
				}
				result = path_cut_last(task->path, &task->position);
				goto done;
			}
			if (strlen(task->path) != 2 || task->path[1] != ':')
			{
				result = HRESULT_FROM_WIN32(error);
				goto done;
			}
		}
		else if (!(attributes.attributes & FILE_IS_FOLDER))
		{
			result = E_FILE_EXISTS;
			goto done;
		}
		task->flags |= MAKE_FROM_HERE;
	}
	if (task->flags & MAKE_FROM_HERE)
	{
		result = path_add_next(task->path, task->size, &task->position);
		if (FAILED(result))
			goto done;
		if (result == 1)
		{
			if (task->flags & MAKE_WITHOUT_LAST)
			{
				result = ONLINE_DONE;
				goto done;
			}
			result = 0;
		}
		if (!CreateDirectoryA(task->path, 0))
		{
			result = HRESULT_FROM_WIN32(GetLastError());
			goto done;
		}
		if (result == 1)
			result = ONLINE_DONE;
	}
done:
	task->result = result;
	return result;
}

// True if a name is in the list; upper and lower case are the same.
// @retail 0x3c8d39
long c_client::folder_is_in_list(const s_name_list *list, const char *name)
{
	for (dword i = 0; i < list->count; i++)
		if (_stricmp(name, list->names[i]) == 0)
			return 1;
	return 0;
}

// Deletes one file of a tree, or a folder that has become empty. The files of a folder go first, then those of the folders in
// it.
// @retail 0x3c8d6f
HRESULT c_client::folder_delete_step(s_folder_task *task)
{
	s_found_file found;
	HRESULT result = 0;
	dword error;
	if (task->flags & DELETE_EMPTY)
	{
		if (!RemoveDirectoryA(task->path))
		{
			error = GetLastError();
			if (error == ERROR_DIR_NOT_EMPTY)
			{
				task->path[task->length] = '\\';
				task->length++;
				task->path[task->length] = 0;
				task->flags &= ~DELETE_EMPTY;
				goto done;
			}
			if (error != ERROR_PATH_NOT_FOUND && error != ERROR_FILE_NOT_FOUND)
			{
				result = HRESULT_FROM_WIN32(error);
				goto out;
			}
		}
		if (task->length + 1 == task->size)
		{
			result = ONLINE_DONE;
		}
		else
		{
			result = path_cut_last(task->path, &task->length);
		}
	}
	else
	{
		if (task->find == INVALID_HANDLE)
		{
			if (task->length + 4 >= task->capacity)
			{
				result = E_BUFFER_TOO_SMALL;
				goto done;
			}
			strcpy(task->path + task->length, "*.*");
			task->find = FindFirstFileA(task->path, &found);
			task->path[task->length] = 0;
			if (task->find == INVALID_HANDLE)
			{
				error = GetLastError();
				if (error == ERROR_PATH_NOT_FOUND || error == ERROR_FILE_NOT_FOUND)
				{
					task->length--;
					task->path[task->length] = 0;
					task->flags |= DELETE_EMPTY;
				}
				else
				{
					result = HRESULT_FROM_WIN32(error);
				}
				goto done;
			}
		}
		else if (!FindNextFileA(task->find, &found))
		{
			error = GetLastError();
			if (error == ERROR_NO_MORE_FILES)
			{
				CloseHandle(task->find);
				task->find = INVALID_HANDLE;
				if (task->name[0] == 0)
				{
					task->length--;
					task->path[task->length] = 0;
					task->flags |= DELETE_EMPTY;
					goto done;
				}
				else if (strlen(task->name) + task->length >= task->capacity)
				{
					result = E_BUFFER_TOO_SMALL;
					goto done;
				}
				else
				{
					strcpy(task->path + task->length, task->name);
					task->length += task->name_length;
					task->path[task->length] = '\\';
					task->length++;
					task->path[task->length] = 0;
					task->name[0] = 0;
					task->name_length = 0;
				}
			}
			else
			{
				result = HRESULT_FROM_WIN32(GetLastError());
			}
			goto out;
		}
		if (found.attributes & FILE_IS_FOLDER)
		{
			if (task->name[0] == 0)
			{
				task->name_length = strlen(found.name);
				if (task->length + task->name_length >= task->capacity)
				{
					result = E_BUFFER_TOO_SMALL;
					goto done;
				}
				lstrcpynA(task->name, task->path, 0x200);
				task->name[task->length] = '\\';
				if (task->length + strlen(found.name) + 1 >= 0x200)
				{
					result = E_BUFFER_TOO_SMALL;
					goto done;
				}
				strcpy(task->name + task->length + 1, found.name);
				if (folder_is_in_list(&task->kept_folders, task->name))
					task->name[0] = 0;
				else
					lstrcpynA(task->name, found.name, 0x200);
			}
		}
		else if (strlen(found.name) + task->length >= task->capacity)
		{
			result = E_BUFFER_TOO_SMALL;
		}
		else
		{
			strcpy(task->path + task->length, found.name);
			if (!folder_is_in_list(&task->kept_files, task->path) && !DeleteFileA(task->path))
			{
				result = HRESULT_FROM_WIN32(GetLastError());
			}
			else
				task->path[task->length] = 0;
		}
	}
done:
out:
	task->result = result;
	return result;
}

// Finds the next file or folder and runs a task for it; at the end it runs a last one.
// @retail 0x3c904d
HRESULT c_client::folder_find_step(s_folder_task *task)
{
	s_found_file found;
	HRESULT result = 0;
	if (!(task->flags & FIND_TASK_RUNS))
	{
		dword error;
		if (task->find == INVALID_HANDLE)
		{
			task->find = FindFirstFileA(task->path, &found);
			if (task->find == INVALID_HANDLE)
			{
				error = GetLastError();
				if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
				{
					result = HRESULT_FROM_WIN32(error);
					goto done;
				}
				goto no_more;
			}
		}
		else if (!FindNextFileA(task->find, &found))
		{
			error = GetLastError();
			if (error == ERROR_NO_MORE_FILES)
			{
no_more:
				if (task->last_task != 0)
				{
					result = task_continue(task->last_task);
					if (result == 0)
						goto done;
					if (FAILED(result))
						goto done;
				}
				result = ONLINE_DONE;
				goto done;
			}
			result = HRESULT_FROM_WIN32(error);
			goto done;
		}
		long folder = (found.attributes >> 4) & 1;
		if (!((folder && (task->flags & FIND_FOLDERS)) || (!folder && (task->flags & FIND_FILES))))
			goto done;
		task->size = strlen(found.name);
		if (task->size >= task->capacity)
		{
			result = E_BUFFER_TOO_SMALL;
			goto done;
		}
		strcpy(task->path, found.name);
		task->flags |= FIND_TASK_RUNS;
	}
	else
	{
		result = task_continue(task->found_task);
		if (result == 0)
			goto done;
		if (FAILED(result))
			goto done;
		task->flags &= ~FIND_TASK_RUNS;
		if (result == 0x1500f0)
			result = 0;
	}
done:
	return result;
}

// @retail 0x3c916b
void c_client::folder_task_stop_search(s_folder_task *task)
{
	if (task->find != INVALID_HANDLE)
	{
		CloseHandle(task->find);
		task->find = INVALID_HANDLE;
	}
}

// Does the next step: make, delete or find.
// @retail 0x3c9186
HRESULT c_client::folder_task_run(s_folder_task *task)
{
	HRESULT result = 0;
	if (task->event != 0)
		function_2d61cb(task->event);
	switch (task->kind)
	{
	case FOLDER_MAKE:
		result = folder_make_step(task);
		break;
	case FOLDER_DELETE:
		result = folder_delete_step(task);
		break;
	case FOLDER_FIND:
		result = folder_find_step(task);
		break;
	}
	task->result = result;
	return result;
}

// Ends the search and frees the task.
// @retail 0x3c91d4
void c_client::folder_task_close(s_folder_task *task)
{
	folder_task_stop_search(task);
	memory_free(task, TAG_FOLDER_TASK);
}

// Fills in a task that makes a folder, deletes one with everything in it, or finds files.
// @retail 0x3c91f1
HRESULT c_client::folder_task_init(long kind, char *path, dword size, dword capacity, char *name, long flags, void *found_task, void *last_task, void *event, s_folder_task *task)
{
	memset(task, 0, sizeof(*task));
	task->result = 0;
	task->find = INVALID_HANDLE;
	task->kind = kind;
	task->path = path;
	task->capacity = capacity;
	task->name = name;
	task->flags = flags & 0xffff;
	task->found_task = found_task;
	task->size = size;
	task->length = size;
	task->position = size;
	task->last_task = last_task;
	task_init(task);
	task->run = &c_client::folder_task_run;
	task->cleanup = &c_client::folder_task_close;
	task->event = event;
	if (event != 0)
		function_2d61cb(event);
	switch (task->kind)
	{
	case FOLDER_MAKE:
		if (task->flags & MAKE_WITHOUT_LAST)
		{
			HRESULT result = path_cut_last(task->path, &task->position);
			if (FAILED(result))
				return result;
		}
		break;
	case FOLDER_DELETE:
		if (path[size - 1] != '\\')
		{
			strcpy(path + task->length, "\\");
			task->length++;
			task->size++;
		}
		name[0] = 0;
		task->kept_folders.count = 0;
		task->kept_files.count = 0;
		break;
	}
	return 0;
}

// Step 0: the next file or folder. The path, and a second one if given, go down into each folder and up again at its end.
// @retail 0x3c92c3
HRESULT c_client::folder_walk_next(s_walk_task *task)
{
	HRESULT result;
	dword depth = task->depth;
	void **find = &task->finds[depth];
	dword error;
	if (*find == INVALID_HANDLE)
	{
		if (task->length + 4 >= task->capacity)
		{
			result = E_BUFFER_TOO_SMALL;
			goto failed;
		}
		strcpy(task->path + task->length, "*.*");
		*find = FindFirstFileA(task->path, &task->found);
		task->path[task->length] = 0;
		if (*find == INVALID_HANDLE)
		{
			error = GetLastError();
			if (error != ERROR_PATH_NOT_FOUND && error != ERROR_FILE_NOT_FOUND)
			{
				result = HRESULT_FROM_WIN32(error);
				goto failed;
			}
			goto up;
		}
	}
	else if (!FindNextFileA(*find, &task->found))
	{
		error = GetLastError();
		if (error == ERROR_NO_MORE_FILES)
		{
			CloseHandle(*find);
			*find = INVALID_HANDLE;
up:
			if (depth == 0)
			{
				task->state = WALK_END;
				return 0;
			}
			task->depth = depth - 1;
			task->length--;
			task->path[task->length] = 0;
			result = path_cut_last(task->path, &task->length);
			if (FAILED(result))
				goto failed;
			task->path[task->length] = '\\';
			task->length++;
			task->path[task->length] = 0;
			if (task->target != 0)
			{
				task->target_length--;
				task->target[task->target_length] = 0;
				result = path_cut_last(task->target, &task->target_length);
				if (FAILED(result))
					goto failed;
				task->target[task->target_length] = '\\';
				task->target_length++;
				task->target[task->target_length] = 0;
			}
			return 0;
		}
		result = HRESULT_FROM_WIN32(GetLastError());
		goto failed;
	}
	{
		dword length = strlen(task->found.name);
		if (task->found.attributes & FILE_IS_FOLDER)
		{
			if (task->length + length >= task->capacity)
			{
				result = E_BUFFER_TOO_SMALL;
				goto failed;
			}
			strcpy(task->path + task->length, task->found.name);
			task->length += length;
			task->path[task->length] = '\\';
			task->length++;
			task->path[task->length] = 0;
			if (task->target != 0)
			{
				if (task->target_length + length >= task->capacity)
				{
					result = E_BUFFER_TOO_SMALL;
					goto failed;
				}
				strcpy(task->target + task->target_length, task->found.name);
				task->target_length += length;
				task->target[task->target_length] = '\\';
				task->target_length++;
				task->target[task->target_length] = 0;
			}
			task->depth = depth + 1;
			if (task->folder_task != 0)
				task->state = WALK_FOLDER;
		}
		else if (task->file_task != 0)
			task->state = WALK_FILE;
	}
	return 0;
failed:
	task->result = result;
	return result;
}

// Step 1: runs the caller's task for a folder.
// @retail 0x3c94e8
HRESULT c_client::folder_walk_run_folder_task(s_walk_task *task)
{
	HRESULT result = task_continue(task->folder_task);
	if (result != 0)
	{
		if (FAILED(result))
		{
			task->result = result;
			return result;
		}
		task->state = WALK_NEXT;
	}
	return 0;
}

// Step 2: runs the caller's task for a file.
// @retail 0x3c950d
HRESULT c_client::folder_walk_run_file_task(s_walk_task *task)
{
	HRESULT result = task_continue(task->file_task);
	if (result != 0)
	{
		if (FAILED(result))
		{
			task->result = result;
			return result;
		}
		task->state = WALK_NEXT;
	}
	return 0;
}

// Closes the searches in the folders above the present one.
// @retail 0x3c9532
void c_client::folder_walk_stop_search(s_walk_task *task)
{
	for (dword i = 0; i < task->depth; i++)
	{
		if (task->finds[i] != INVALID_HANDLE)
		{
			CloseHandle(task->finds[i]);
			task->finds[i] = INVALID_HANDLE;
		}
	}
}

// Step 3: the tree is through.
// @retail 0x3c956b
HRESULT c_client::folder_walk_end(s_walk_task *task)
{
	folder_walk_stop_search(task);
	task->state = WALK_DONE;
	return 0;
}

// Does the next step.
// @retail 0x3c9583
HRESULT c_client::folder_walk_run(s_walk_task *task)
{
	HRESULT result = 0;
	if (task->event != 0)
		function_2d61cb(task->event);
	if (task->state < WALK_DONE)
		result = (this->*g_online_folder_walk_steps[task->state])(task);
	else if (task->state != WALK_DONE)
	{
		task->state = WALK_DONE;
		task->result = E_NOTIMPL;
	}
	if (task->state == WALK_DONE)
	{
		result = task->result;
		if (SUCCEEDED(result))
			result = ONLINE_DONE;
	}
	return result;
}

// Ends the searches and frees the task.
// @retail 0x3c95da
void c_client::folder_walk_close(s_walk_task *task)
{
	folder_walk_stop_search(task);
	memory_free(task, TAG_FOLDER_TASK);
}

// Fills in a task that goes through a tree of folders and runs other tasks for its files and folders.
// @retail 0x3c95f7
HRESULT c_client::folder_walk_init(char *path, char *target, dword capacity, dword field_28, void *folder_task, void *file_task, void *event, s_walk_task *task)
{
	memset(task, 0, sizeof(*task));
	task->length = strlen(path);
	task->path = path;
	if (target != 0)
	{
		task->target_length = strlen(target);
		task->target = target;
	}
	task->result = 0;
	task->state = WALK_NEXT;
	task->capacity = capacity;
	task->field_28 = field_28;
	task->folder_task = folder_task;
	task->file_task = file_task;
	for (dword i = 0; i < 128; i++)
		task->finds[i] = INVALID_HANDLE;
	task->depth = 0;
	task_init(task);
	task->run = &c_client::folder_walk_run;
	task->cleanup = &c_client::folder_walk_close;
	task->event = event;
	if (event != 0)
		function_2d61cb(event);
	return 0;
}

// Starts to check a part of a cabinet. With a key the bytes are RC4 with a key made from the expected hash, and the hash is an
// HMAC; plain ones only have a SHA-1.
// @retail 0x3c96ab
HRESULT c_client::content_hash_start(const byte *key, dword key_size, dword size, dword plain, const s_digest *digest, s_hash *hash)
{
	hash->size = size;
	hash->done = 0;
	hash->key = key;
	hash->flags = plain;
	hash->key_size = key_size;
	memcpy(hash->digest, digest->hash, sizeof(hash->digest));
	if (plain & HASH_PLAIN)
		function_2d6f90(hash->context);
	else
	{
		byte secret[20];
		dword nonce[2];
		XShaHmacInitialize(key, key_size, hash->context);
		function_2d64bb(hash->context, digest->hash, sizeof(digest->hash));
		XShaHmacComputeFinal(hash->context, key, key_size, secret);
		function_36d1ee(hash->cipher, sizeof(secret), secret);
		nonce[0] = digest->nonce[0];
		nonce[1] = digest->nonce[1];
		function_36d1e8(hash->cipher, sizeof(nonce), nonce);
		XShaHmacInitialize(key, key_size, hash->context);
		function_2d64bb(hash->context, nonce, sizeof(nonce));
	}
	return 0;
}

// Decrypts the next bytes in place and adds them to the hash. More than the announced size is an error.
// @retail 0x3c9760
HRESULT c_client::content_hash_add(s_hash *hash, byte *data, dword size)
{
	if (hash->size != -1 && hash->done + size > hash->size)
		return E_BAD_LENGTH;
	if (hash->flags & HASH_PLAIN)
		function_2d6f8a(hash->context, data, size);
	else
	{
		function_36d1e8(hash->cipher, size, data);
		function_2d64bb(hash->context, data, size);
	}
	hash->done += size;
	return 0;
}

// At the end: the size and the hash must be the expected ones.
// @retail 0x3c97bf
HRESULT c_client::content_hash_check(s_hash *hash)
{
	byte digest[20];
	if (hash->size != -1 && hash->done != hash->size)
		return E_BAD_LENGTH;
	if (hash->flags & HASH_PLAIN)
		function_2d6f84(hash->context, digest);
	else
		XShaHmacComputeFinal(hash->context, hash->key, hash->key_size, digest);
	return memcmp(hash->digest, digest, sizeof(digest)) == 0 ? 0 : E_INVALID_DATA;
}

// How many bytes are still to come, -1 if the size is not known.
// @retail 0x3c981a
HRESULT c_client::content_hash_get_rest(const s_hash *hash, dword *left)
{
	if (hash->size == -1)
		*left = -1;
	else if (hash->done > hash->size)
		*left = 0;
	else
		*left = hash->size - hash->done;
	return 0;
}

// Sets the code lengths of all symbols, and those of the block before, to 0.
// @retail 0x3c984b
void __stdcall lzx_clear_lengths(s_unpacker *unpacker)
{
	memset(unpacker->main_lengths, 0, unpacker->slots * 8 + LITERALS);
	memset(unpacker->old_main_lengths, 0, unpacker->slots * 8 + LITERALS);
	memset(unpacker->length_lengths, 0, LENGTH_SYMBOLS);
	memset(unpacker->old_length_lengths, 0, LENGTH_SYMBOLS);
}

// Back to the state before the first block.
// @retail 0x3c98b8
void __stdcall lzx_reset_state(s_unpacker *unpacker)
{
	unpacker->last_offsets[0] = 1;
	unpacker->last_offsets[1] = 1;
	unpacker->last_offsets[2] = 1;
	unpacker->window_position = 0;
	unpacker->position = 0;
	unpacker->state = UNPACK_BLOCK_STARTS;
	unpacker->block_left = 0;
	unpacker->block_type = 0;
	unpacker->first_block = true;
	unpacker->translated_size = 0;
	unpacker->failed = false;
}

// Prepares the unpacker for new data that do not depend on the earlier ones.
// @retail 0x3c98fd
void c_client::lzx_reset(s_unpacker *unpacker)
{
	lzx_clear_lengths(unpacker);
	lzx_reset_state(unpacker);
	lzx_reset_translation(unpacker);
	unpacker->frame = 0;
}

// Gives the unpacker its window. The size of the window decides how many slots there are for distances.
// @retail 0x3c991f
bool c_client::lzx_init(byte *window, dword size, s_unpacker *unpacker)
{
	unpacker->window = window;
	unpacker->window_size = size;
	unpacker->window_mask = size - 1;
	unpacker->long_matches = false;
	unpacker->slots = 4;
	dword covered = 4;
	do
	{
		covered += 1 << g_lzx_distance_bits[unpacker->slots];
		unpacker->slots++;
	} while (covered < size);
	lzx_reset(unpacker);
	return true;
}

// Unpacks one block of a cabinet; false if the data are bad.
// @retail 0x3c997f
bool c_client::lzx_unpack(s_unpacker *unpacker, dword unpacked_size, const byte *data, dword packed_size, byte *out, dword *written)
{
	bool result = true;
	if (written != 0)
		*written = 0;
	unpacker->input = data;
	unpacker->input_end = data + packed_size + 4;
	unpacker->output = out;
	lzx_start_frame(unpacker);
	long size = lzx_unpack_blocks(unpacker, unpacked_size);
	if (size < 0)
		result = false;
	else
	{
		unpacker->position += size;
		if (written != 0)
			*written = size;
	}
	unpacker->frame++;
	return result;
}

// The server's answer about signatures: a list of results.
// @retail 0x3c99e5
HRESULT c_client::package_get_signature_results(s_request *request, HRESULT **results, dword *count)
{
	qword total;
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	HRESULT result = web_request_get_results(request, results, (dword *)&results, 0, &total, 0, 0);
	if (FAILED(result))
		return result;
	*count = (dword)results >> 2;
	return 0;
}

__forceinline const s_signing_key *find_signing_key()
{
	const s_signing_key *key = 0;
	if (g_online_client != 0)
		key = g_online_client->get_signing_key();
	return key;
}

// Starts a signature with the key that the server gave at the logon; -1 without a logon.
// @retail 0x3c9a23
void *__stdcall online_signature_begin(dword flags)
{
	const s_signing_key *key = find_signing_key();
	s_signature_context *hash;
	if (key == 0)
	{
		SetLastError(ERROR_NOT_READY);
		goto failed;
	}
	hash = (s_signature_context *)LocalAlloc(0, sizeof(s_signature_context));
	if (hash == 0)
	{
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		goto failed;
	}
	hash->flags = flags;
	hash->key = key->key;
	function_2d6f90(hash->context);
	return hash;
failed:
	return (void *)-1;
}

__forceinline bool has_signing_key()
{
	return g_online_client != 0 && g_online_client->get_signing_key() != 0;
}

// @retail 0x3c9a7c
dword __stdcall online_signature_add(s_signature_context *hash, const void *data, dword size)
{
	if (!has_signing_key())
		return ERROR_NOT_READY;
	function_2d6f8a(hash->context, data, size);
	return 0;
}

// Writes the signature: the first 0x50 bytes of the key's record, then an HMAC of the hash. Frees the memory.
// @retail 0x3c9ab7
dword __stdcall online_signature_end(s_signature_context *hash, s_signature *signature)
{
	const s_signing_key *key;
	byte digest[20];
	if (g_online_client == 0)
		return ERROR_NOT_READY;
	key = g_online_client->get_signing_key();
	if (key == 0)
		return ERROR_NOT_READY;
	if (signature != 0)
	{
		memcpy(signature, key, sizeof(*signature));     // the key itself is overwritten by the digest below
		function_2d6f84(hash->context, digest);
		XShaHmacInitialize(hash->key, 0x14, hash->context);
		function_2d64bb(hash->context, digest, sizeof(digest));
		XShaHmacComputeFinal(hash->context, hash->key, 0x14, signature->digest);
	}
	LocalFree(hash);
	return 0;
}

// Makes the three functions above known to XCalculateSignature.
// @retail 0x3c9b3a
HRESULT __stdcall online_signature_install()
{
	g_online_signature_begin_call = online_signature_begin;
	*(void **)&g_online_signature_add_call = online_signature_add;
	*(void **)&g_online_signature_end_call = online_signature_end;
	return 0;
}
