// Online library: posting the files of a folder to the storage server. The task packs them into a cabinet (one folder with the
// signature file, one with all files), checks and signs it, and uploads it; each step of the task is one function here.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

typedef unsigned short wchar;

#pragma pack(push, 4)
union s_large { struct { dword low, high; }; qword value; };
struct s_overlapped { dword internal; dword internal_high; dword offset; dword offset_high; void *event; };
struct s_file_attributes { dword attributes; dword created[2]; dword accessed[2]; dword written[2]; dword size_high; dword size; };
struct s_find_data { dword attributes; dword created[2]; dword accessed[2]; dword written[2]; dword size_high; dword size; dword reserved[2]; char name[0x104]; char short_name[14]; };

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memmove(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	unsigned int strlen(const char *);
	char *strcpy(char *, const char *);
	char *strcat(char *, const char *);
	int __cdecl _stricmp(const char *, const char *);
	unsigned int __cdecl wcslen(const wchar *);
	dword __stdcall GetLastError();
	int __stdcall WriteFile(void *, const void *, dword, dword *, s_overlapped *);
	int __stdcall ReadFile(void *, void *, dword, dword *, s_overlapped *);
	int __stdcall FlushFileBuffers(void *);
	int __stdcall CloseHandle(void *);
	int __stdcall DeleteFileA(const char *);
	int __stdcall DuplicateHandle(void *, void *, void *, void **, dword, int, dword);
	int __stdcall GetFileAttributesExA(const char *, int, void *);
	int __stdcall GetFileSizeEx(void *, int64 *);
	int __stdcall SetFilePointerEx(void *, s_large, s_large *, dword);
	int __stdcall WideCharToMultiByte(dword, dword, const wchar *, int, char *, int, const char *, long *);
	void *__stdcall XCalculateSignatureBegin(dword flags);
	dword __stdcall XCalculateSignatureUpdate(void *, const void *, dword);
	dword __stdcall XCalculateSignatureEnd(void *, void *);
	dword __stdcall XCalculateSignatureGetSize(dword flags);
	int __stdcall XcsCreateSignatureFile(const char *path, const char *directory);
	int __stdcall XcsWriteSignatureFile();
	int __stdcall XcsRegisterSignatureWithData(long, long, const void *hash, dword hash_size, const char *name, dword offset, dword size, const void *data, dword data_size);
	int __stdcall XcsSetSignatureFileInformationEx(dword title_id, long, long, long, dword flags, const char *path, long);
}

struct __single_inheritance c_client;
typedef HRESULT (c_client::*client_method)(void *);           // a step of a task or a call-back of a request, whatever it is given
#define CLIENT_METHOD(name) reinterpret_cast<client_method>(&c_client::name)
struct s_user;

struct s_task                     // the head of every task
{
	HRESULT (c_client::*run)(void *);
	void (c_client::*cleanup)(void *);
	void *event;                  // 0x8
	long result;                  // 0xc: of a request; other tasks have their state here
};

struct s_file_name                // the server name of a file
{
	long facility;                // 0x0: whose storage: 3 a team, 4 the title, 5 a user
	const byte *before;           // 0x4: a task to wait for before the transfer; both point into data
	const byte *after;            // 0x8: a task that follows the transfer
	dword data_size;              // 0xc
	const byte *data;             // 0x10: the tasks that come with the name
	void *owner;                  // 0x14
	dword size;                   // 0x18
	byte body[4];                 // 0x1c: the name as the server gets it
};

struct s_sha { dword state[0x74 / 4]; };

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
	word set;                     // 0x20
	word index;                   // 0x22
	word reserve;                 // 0x24
	byte folder_reserve;          // 0x26
	byte data_reserve;            // 0x27
	byte folders_hash[0x14];      // 0x28
	byte unknown_3c[8];
	byte files_hash[0x14];        // 0x44
	byte unknown_58[8];
};

struct s_folder                   // 0x24 bytes
{
	dword offset;                 // 0x0
	word block_count;             // 0x4
	word compression;             // 0x6
	byte hash[0x14];              // 0x8
	byte unknown_1c[8];
};

struct s_block { dword checksum; word packed_size; word size; byte data[1]; };

struct s_cabinet_file { dword size; dword offset; word folder; word date; word time; word attributes; char name[0x200]; };

struct s_find                     // the task that lists the files, 0x378 bytes
{
	s_task task;                  // 0x0
	byte unknown_10[4];
	const char *path;             // 0x14: the folder of the found file
	dword path_length;            // 0x18
	byte unknown_1c[0x2c - 0x1c];
	s_find_data found;            // 0x2c
	byte unknown_16c[0x378 - 0x16c];
};

struct s_file_callback { HRESULT (c_client::*run)(s_file_callback *); void *cleanup; void *event; };

struct s_stream                   // how the request gets its body
{
	client_method more;
	client_method received;
	client_method notify;
	dword close;                  // 0xc
	dword before;                 // 0x10: tasks to wait for before the start, before each block, at the end
	void *block;                  // 0x14
	dword after;                  // 0x18
};

struct s_wait_task { client_method run; void *unknown_04; void *event; dword state; };

struct s_upload                   // the web request that sends a file, 0x150 bytes
{
	s_task task;                  // 0x0
	dword final;                  // 0x10
	dword unknown_14;
	dword flags;                  // 0x18
	dword timeout;                // 0x1c
	dword unknown_20;
	dword method;                 // 0x24
	dword delay;                  // 0x28: milliseconds to wait before the request
	dword call_number;            // 0x2c
	byte address[0x58 - 0x30];    // 0x30: service, address and port of the server
	void *file;                   // 0x58
	byte unknown_5c[0xb0 - 0x5c];
	byte *buffer;                 // 0xb0
	dword buffer_size;            // 0xb4
	byte unknown_b8[0xe0 - 0xb8];
	qword sent;                   // 0xe0
	int64 size;                   // 0xe8
	byte unknown_f0[0x104 - 0xf0];
	s_stream stream;              // 0x104
	byte unknown_120[8];
	long pooled;                  // 0x128
	byte unknown_12c[0x140 - 0x12c];
	s_wait_task wait;             // 0x140
};

struct s_files_task;
typedef HRESULT (c_client::*files_callback)(s_files_task *);

struct s_files_task               // 0x21f58 bytes, then the name
{
	files_callback run;           // 0x0
	void (c_client::*cleanup)(s_files_task *);
	void *event;                  // 0x8
	long state;                   // 0xc
	HRESULT result;               // 0x10
	dword title_id;               // 0x14
	dword flags;                  // 0x18: see FILES_WAIT
	long user;                    // 0x1c
	s_file_name name;             // 0x20
	byte unknown_40[0x58 - 0x40];
	word name_length;             // 0x58
	byte unknown_5a[0x1d4 - 0x5a];
	long step;                    // 0x1d4: STEP_..
	dword packed_size;            // 0x1d8: size of the files with the heads of their blocks; later the size of the cabinet so far
	dword written;                // 0x1dc: bytes that are written to the cabinet, for the progress
	dword disk_size;              // 0x1e0: the files in clusters of 16 KB
	dword files_size;             // 0x1e4
	dword signature_size;         // 0x1e8: of the signature file
	dword packed_signature_size;  // 0x1ec: with the heads of its blocks
	dword folder_count;           // 0x1f0
	dword file_count;             // 0x1f4
	dword unknown_1f8;
	dword folder;                 // 0x1fc
	dword file_index;             // 0x200
	dword names_offset;           // 0x204: of the current file in names
	dword names_size;             // 0x208
	dword relative_names_size;    // 0x20c: the names without the directory
	dword folder_size;            // 0x210: bytes of the files that are in the folder already
	dword unknown_214;
	dword file_size;              // 0x218
	dword output_used;            // 0x21c
	s_large file_position;        // 0x220: where the current file is read
	s_large entries_position;     // 0x228: where the next entry of a file goes in the cabinet
	s_large write_position;       // 0x230: where the next blocks go
	void *cabinet_file;           // 0x238: a second handle for what is written at once
	s_cabinet cabinet;            // 0x23c
	s_folder folders[100];        // 0x29c: the first has the signature file, the second the files
	s_find find;                  // 0x10ac
	s_file_callback file_found;   // 0x1424: called for each file of the list
	s_sha file_sha;               // 0x1430
	s_sha folder_sha;             // 0x14a4
	s_sha files_sha;              // 0x1518
	s_transfer read;              // 0x158c
	s_transfer write;             // 0x15c0
	byte input[0x8000];           // 0x15f4
	byte output[0x8400];          // 0x95f4
	char names[0x10000];          // 0x119f4: the paths of the files; at the end the hash of the signature
	char directory[0x200];        // 0x219f4
	char path[0x204];             // 0x21bf4
	s_upload upload;              // 0x21df8
	void *name_task;              // 0x21f48: finds the server
	void *teams_task;             // 0x21f4c: asks for the teams of the user
	byte unknown_21f50[8];
	byte extra[4];                // 0x21f58
};

#pragma pack(push, 1)
struct s_upload_head              // 0x90 bytes, behind the name
{
	dword title_id;               // 0x0
	dword title_version;          // 0x4
	byte field_8;                 // 0x8: bits 8 to 15 of the user's flags
	byte field_9;                 // 0x9: always 0
	dword packing;                // 0xa: 0 a cabinet, 1 one block of memory
	byte hash[0x14];              // 0xe: of the signature of the cabinet
	byte unknown_22[100];
	dword disk_size;              // 0x86
	word field_8a;
	dword size;                   // 0x8c
};
#pragma pack(pop)

struct s_user { qword id; byte flags; byte field_9; byte unknown_0a[0x70 - 0xa]; };

HRESULT __stdcall online_storage_check_file_name(s_file_name *name);
struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	dword title_version;          // 0x8
	byte unknown_0c[0x1850 - 0xc];
	dword storage_title_id;       // 0x1850: the title whose storage is used

	HRESULT storage_put_upload_head(s_files_task *task, byte field_9, dword packing, byte *out, dword *size);
	HRESULT storage_upload_count_file(s_file_callback *callback);
	HRESULT storage_upload_list_files(s_files_task *task);
	HRESULT storage_upload_wait_before(s_files_task *task);
	HRESULT storage_upload_find_server(s_files_task *task);
	HRESULT storage_upload_wait_teams(s_files_task *task);
	HRESULT storage_upload_start_signatures(s_files_task *task);
	HRESULT storage_upload_block_read(s_files_task *task);
	HRESULT storage_upload_block_written(s_files_task *task);
	HRESULT storage_upload_end_file(s_files_task *task);
	HRESULT storage_upload_last_written(s_files_task *task);
	HRESULT storage_upload_add_signatures(s_files_task *task);
	HRESULT storage_upload_end_cabinet(s_files_task *task);
	HRESULT storage_upload_send(s_files_task *task);
	HRESULT storage_upload_sending(s_files_task *task);
	HRESULT storage_upload_wait_after(s_files_task *task);
	HRESULT storage_upload_clean_up(s_files_task *task);
	HRESULT storage_upload_step(s_files_task *task);
	void storage_upload_close(s_files_task *task);
	HRESULT storage_upload_init(s_files_task *task, dword title_id, long user, s_file_name *name, const char *directory, dword flags, void *event);
	HRESULT storage_upload_folder_start(long facility, dword user, const wchar *name, qword time, const char *directory, dword flags, void *event, void **out);

	s_user *logon_get_users();
	HRESULT service_get_info(long service, void *);
	void task_init(void *task);
	HRESULT task_continue(void *task);
	void task_close(void *task);
	HRESULT web_request_start(const char *url, long, long, const byte *body, dword size, s_upload *upload);
	HRESULT stats_write_get_result(dword, dword, dword, dword);
	HRESULT web_request_begin_call(long service, long, s_upload *upload, int64 size, dword *, dword *);
	void web_request_shut_down(void *request);
	void *memory_allocate_cleared(dword size, dword tag);
	void memory_free_untagged(void *);
	void *heap_allocate_cleared(dword size, dword tag);
	void heap_free(void *);
	HRESULT file_transfer_start(s_transfer *transfer, long write);
	void file_transfer_init(void *file, void *data, dword size, s_large position, void *event, s_transfer *transfer);
	HRESULT file_transfer_get_result(s_transfer *transfer, dword *size, byte **data);
	HRESULT storage_download(dword, dword, dword, dword, dword, dword, dword);
	HRESULT storage_download_to_memory(dword, dword, dword, dword, dword, dword, dword, dword);
	HRESULT storage_download_get_result(dword, dword, dword, dword, dword, dword);
	HRESULT storage_check_facility(long facility);
	HRESULT storage_write_name(long facility, long, long user, const char *name, long, long, long, long, qword *time, long, byte *out, dword *size);
	HRESULT storage_get_server(void *task, void *out);
	HRESULT storage_add_teams(long facility, long user, byte *out, dword *size, void *event, void **task);
	HRESULT storage_make_path(dword, dword, dword, qword, dword, dword, dword);
	HRESULT file_set_size(void *file, dword size);
	HRESULT storage_lookup_start(const wchar *name, long, long, void *event, void **task);
	HRESULT folder_walk_init(const char *path, long, dword, long, long, s_file_callback *callback, void *event, s_find *find);

	HRESULT web_request_has_more(void *);
	HRESULT web_request_no_callback(void *);
	HRESULT web_request_file_run(void *);
	HRESULT web_request_read_block(void *);
};

extern c_client *g_online_client;
extern void *g_signature_file_handle;
extern files_callback const g_online_storage_upload_steps[17];

void function_36d1d7();
HRESULT __stdcall online_storage_get_name_size(s_file_name *name, dword *size);
void __stdcall function_2d61cb(void *event);
void __stdcall function_2d6f84(s_sha *sha, void *hash);
void __stdcall function_2d6f8a(s_sha *sha, const void *data, dword size);
void __stdcall function_2d6f90(s_sha *sha);

#define ONLINE_DONE              0x1500f0     // the task is finished
#define ONLINE_NO_USER           0x80150003   // nobody is logged on there
#define ONLINE_NOT_STARTED       0x80150005   // the library is not started
#define ONLINE_BAD_USER_INDEX    0x80151006   // more than the four users
#define STORAGE_TOO_LARGE        0x8015c003   // more than the limit in the name
#define STORAGE_NO_FILES         0x8015c004   // the folder has no files
#define STORAGE_BAD_NAME         0x8015c005   // the record of the name is damaged
#define STORAGE_BAD_TEXT         0x8015c008   // the text of the name cannot be converted
#define STORAGE_BAD_FACILITY     0x8015c009
#define E_FAIL                   0x80004005
#define E_OUTOFMEMORY            0x8007000e
#define E_BUFFER_TOO_SMALL       0x8007007a   // ERROR_INSUFFICIENT_BUFFER
#define E_TOO_MANY_NAMES         0x80070044   // ERROR_TOO_MANY_NAMES
#define FACILITY_TEAM 3                       // the storage of a team; 4 is the title's, 5 a user's
#define FILES_WAIT 0x80000000                 // the end of a read or write sets the event: the task must not set it itself
#define CLUSTER_MASK 0x3fff
// the steps of the files task, in the order of the table online_storage_upload_steps
enum
{
	STEP_LIST, STEP_WAIT_BEFORE, STEP_FIND_SERVER, STEP_WAIT_TEAMS, STEP_START_CABINET, STEP_START_SIGNATURES,
	STEP_NEXT_FILE, STEP_READ, STEP_WRITE, STEP_END_FILE, STEP_LAST_WRITE, STEP_ADD_SIGNATURES, STEP_END_CABINET,
	STEP_SEND, STEP_SENDING, STEP_WAIT_AFTER, STEP_CLEAN_UP, STEP_DONE
};

#define LAST_ERROR() HRESULT_FROM_WIN32(GetLastError())

// Public entry: the result of writing statistics, with the file that has to follow, if one is wanted.
// @retail 0x3ab6a6
HRESULT __stdcall XOnlineStatWriteGetResult(dword task, dword files, dword references, dword count)
{
	return g_online_client->stats_write_get_result(task, files, references, count);
}

// Public entry: makes the name of a file on the storage server.
// @retail 0x3ab6b1
HRESULT __stdcall XOnlineStorageCreateServerPath(dword facility, dword user_id_low, dword user_id_high, qword team_id, dword name, dword path, dword size)
{
	return g_online_client->storage_make_path(facility, user_id_low, user_id_high, team_id, name, path, size);
}

// Public entry: brings a stored package into a folder.
// @retail 0x3ab6db
HRESULT __stdcall XOnlineStorageDownload(dword facility, dword user, dword name, dword directory, dword flags, dword event, dword out)
{
	return g_online_client->storage_download(facility, user, name, directory, flags, event, out);
}

// Public entry: brings a stored block into memory.
// @retail 0x3ab6ea
HRESULT __stdcall XOnlineStorageDownloadToMemory(dword facility, dword user, dword name, dword buffer, dword size, dword flags, dword event, dword out)
{
	return g_online_client->storage_download_to_memory(facility, user, name, buffer, size, flags, event, out);
}

// Public entry: size and times of a block that was brought into memory.
// @retail 0x3ab6f9
HRESULT __stdcall XOnlineStorageDownloadToMemoryGetResults(dword task, dword data, dword size, dword total, dword created, dword written)
{
	return g_online_client->storage_download_get_result(task, data, size, total, created, written);
}

// Writes the entry of one file into the list of a cabinet and adds it to the hash of that list.
// @retail 0x3ab708
HRESULT __stdcall cabinet_write_file_entry(s_files_task *task, dword offset, const char *name, dword size, word folder, word attributes)
{
	HRESULT result = 0;
	s_cabinet_file file;
	dword written;
	file.size = size;
	file.offset = offset;
	file.folder = folder;
	file.date = 0;
	file.time = 0;
	file.attributes = attributes;
	strcpy(file.name, name);
	s_overlapped overlapped;
	memset(&overlapped, 0, sizeof(overlapped));
	overlapped.offset_high = task->entries_position.high;
	overlapped.offset = task->entries_position.low;
	dword length = strlen(name) + 0x11;
	if (!WriteFile(task->cabinet_file, &file, length, &written, &overlapped))
		result = LAST_ERROR();
	else
	{
		function_2d6f8a(&task->files_sha, &file, length);
		task->entries_position.value += length;
	}
	return result;
}

// Fills the space between the list of files and the data of the first folder with zeros.
// @retail 0x3ab7ff
HRESULT __stdcall cabinet_fill_file_list(s_files_task *task)
{
	HRESULT result = 0;
	dword size = task->folders[0].offset - task->entries_position.low;
	dword written;
	if (size != 0)
	{
		memset(task->output, 0, size);
		s_overlapped overlapped;
		memset(&overlapped, 0, sizeof(overlapped));
		overlapped.offset_high = task->entries_position.high;
		overlapped.offset = task->entries_position.low;
		if (!WriteFile(task->cabinet_file, task->output, size, &written, &overlapped))
		{
			result = LAST_ERROR();
			goto done;
		}
		function_2d6f8a(&task->files_sha, task->output, size);
		task->entries_position.value += size;
	}
	FlushFileBuffers(task->cabinet_file);
done:
	return result;
}

// Puts together what the server gets in front of the cabinet: the name, then title, sizes and the hash of the signature.
// @retail 0x3ab8c8
HRESULT c_client::storage_put_upload_head(s_files_task *task, byte field_9, dword packing, byte *out, dword *out_size)
{
	dword size = 0;
	HRESULT result = online_storage_check_file_name(&task->name);
	if (SUCCEEDED(result))
	{
		size = task->name.size;
		if (size <= *out_size)
		{
			memcpy(out, task->name.body, size);
			out += task->name.size;
		}
		s_user *users = logon_get_users();
		if (users == 0)
			return ONLINE_NO_USER;
		dword i;
		for (i = 0; i < 4; i++)
			if (memcmp((byte *)task + 0x48, &users[i].id, sizeof(qword)) == 0)                // the user in the name
				break;
		if (i == 4)
			return ONLINE_NO_USER;
		size += sizeof(s_upload_head);
		if (size <= *out_size)
		{
			s_upload_head *head = (s_upload_head *)out;
			head->title_id = task->title_id;
			head->title_version = title_version;
			head->field_9 = field_9;
			head->packing = packing;
			head->disk_size = task->disk_size;
			head->size = task->cabinet.size;
			head->field_8 = users[i].field_9;
			head->field_8a = 0;
			memcpy(head->hash, task->names, sizeof(head->hash));
			memset(head->unknown_22, 0, sizeof(head->unknown_22));
		}
		if (size > *out_size)
			result = E_BUFFER_TOO_SMALL;
	}
	*out_size = size;
	return result;
}

// Called for each file that is found: keeps its path, adds up the sizes and enters it into the signature file with an empty
// hash, so that the size of that file becomes known.
// @retail 0x3ab9f4
HRESULT c_client::storage_upload_count_file(s_file_callback *callback)
{
	s_files_task *task = (s_files_task *)((byte *)callback - 0x1424);
	s_find *find = (s_find *)((byte *)callback - 0x378);
	byte hash[0x14] = { 0 };
	dword length = find->path_length + strlen(find->found.name);
	if (length + task->names_offset >= 0x10000)
		return E_TOO_MANY_NAMES;
	strcpy(task->names + task->names_offset, find->path);
	strcpy(&task->names[task->names_offset + find->path_length], find->found.name);
	const char *name = task->names + task->names_offset + strlen(task->directory);
	if (_stricmp(name, "contentmeta.xbx") != 0 && _stricmp(name, "$.$$$") != 0)
	{
		task->files_size += find->found.size;
		task->disk_size += (find->found.size + CLUSTER_MASK) & ~CLUSTER_MASK;
		task->packed_size += find->found.size + ((find->found.size + 0x7fff) >> 15) * 8;
		if (!XcsRegisterSignatureWithData(-1, 1, hash, sizeof(hash), name, 0, find->found.size, hash, find->found.size))
			return LAST_ERROR();
		task->names_offset += length + 1;
		task->relative_names_size += strlen(name) + 1;
		task->file_count++;
	}
	return ONLINE_DONE;
}

// Step 0: goes through the files of the folder. At the end it writes the signature file once to learn its size, and checks the
// size of all against the limit.
// @retail 0x3abb72
HRESULT c_client::storage_upload_list_files(s_files_task *task)
{
	HRESULT result = task_continue(&task->find);
	if (result != 0 && SUCCEEDED(result))
	{
		if (task->file_count == 0)
			result = STORAGE_NO_FILES;
		else
		{
			s_file_attributes information;
			strcpy(task->path, task->directory);
			strcat(task->path, "contentmeta.xbx");
			if (XcsWriteSignatureFile())
			{
				if (GetFileAttributesExA(task->path, 0, &information))
				{
					task->signature_size = information.size;
					task->disk_size += (information.size + CLUSTER_MASK) & ~CLUSTER_MASK;
					if (task->packed_size > *(dword *)((byte *)task + task->name_length + 0x6a))   // the largest size, behind the text of the name
					{
						result = STORAGE_TOO_LARGE;
						goto done;
					}
					task->step = STEP_WAIT_BEFORE;
					result = 0;
				}
				else
				{
					result = LAST_ERROR();
					if (SUCCEEDED(result))
						result = E_FAIL;
				}
			}
			else
			{
				result = LAST_ERROR();
				if (SUCCEEDED(result))
					result = E_FAIL;
			}
			function_36d1d7();
			DeleteFileA(task->path);
		}
	}
done:
	return result;
}

// Step 1: waits for the task that came with the name to run first, if there is one.
// @retail 0x3abc79
HRESULT c_client::storage_upload_wait_before(s_files_task *task)
{
	HRESULT result = 0;
	if (task->name.before != 0)
	{
		result = task_continue((void *)task->name.before);
		if (result == 0 || FAILED(result))
			goto done;
		result = 0;
	}
	task->step = STEP_FIND_SERVER;
done:
	return result;
}

// Step 2: waits until the address of the server is known.
// @retail 0x3abca3
HRESULT c_client::storage_upload_find_server(s_files_task *task)
{
	HRESULT result = task_continue(task->name_task);
	if (result != 0 && SUCCEEDED(result))
	{
		result = storage_get_server(task->name_task, task->upload.address);
		if (SUCCEEDED(result))
		{
			task->step = STEP_WAIT_TEAMS;
			result = 0;
		}
	}
	return result;
}

// Step 3: waits until the teams of the user are known, if they had to be asked for.
// @retail 0x3abce5
HRESULT c_client::storage_upload_wait_teams(s_files_task *task)
{
	HRESULT result = 0;
	if (task->teams_task != 0)
	{
		result = task_continue(task->teams_task);
		if (result == 0 || FAILED(result))
			goto done;
		result = 0;
	}
	task->step = STEP_START_CABINET;
done:
	return result;
}

// Step 5: starts the signature file again, this time for the real hashes.
// @retail 0x3abd12
HRESULT c_client::storage_upload_start_signatures(s_files_task *task)
{
	HRESULT result = 0;
	strcpy(task->path, task->directory);
	strcat(task->path, "contentmeta.xbx");
	if (XcsCreateSignatureFile(task->path, task->directory) && XcsSetSignatureFileInformationEx(task->title_id, 0, 0, 0, 0x80000000, task->path, 0))
		task->step = STEP_NEXT_FILE;
	else
		result = LAST_ERROR();
	return result;
}

// Step 7: a block of the file is read: puts it behind the output, starts to write all whole sectors and to read the next block.
// @retail 0x3abdc0
HRESULT c_client::storage_upload_block_read(s_files_task *task)
{
	dword size;
	byte *data;
	HRESULT result = task_continue(&task->read);
	if (result == 0 || FAILED(result))
		goto done;
	result = file_transfer_get_result(&task->read, &size, &data);
	if (FAILED(result))
		goto done;
	function_2d6f8a(&task->file_sha, data, size);
	task->folder_size += size;
	s_block *block = (s_block *)&task->output[task->output_used];
	block->checksum = 0;
	block->size = (word)size;
	block->packed_size = (word)size;
	memcpy(block->data, data, size);
	task->file_position.value += size;
	size += 8;
	task->folders[task->folder].block_count++;
	function_2d6f8a(&task->folder_sha, block, size);
	task->output_used += size;
	file_transfer_init(task->write.file, task->output, task->output_used & ~0x1ff, task->write_position, task->event, &task->write);
	result = file_transfer_start(&task->write, 0);
	if (SUCCEEDED(result))
	{
		if (task->file_position.value < task->file_size)
		{
			file_transfer_init(task->read.file, task->input, 0x8000, task->file_position, task->event, &task->read);
			result = file_transfer_start(&task->read, 1);
			if (FAILED(result))
				goto done;
		}
		task->flags |= FILES_WAIT;
		task->step = STEP_WRITE;
		result = 0;
	}
done:
	return result;
}

// Step 8: the sectors are written: moves the rest to the front and goes on with the next block, or with the end of the file.
// @retail 0x3abf4c
HRESULT c_client::storage_upload_block_written(s_files_task *task)
{
	dword size;
	byte *data;
	HRESULT result = task_continue(&task->write);
	if (result != 0 && SUCCEEDED(result))
	{
		result = file_transfer_get_result(&task->write, &size, &data);
		if (SUCCEEDED(result))
		{
			task->output_used -= size;
			memmove(task->output, task->output + size, task->output_used);
			task->write_position.value += size;
			task->packed_size += size;
			task->written += size;
			if (task->file_position.value >= task->file_size)
				task->step = STEP_END_FILE;
			else
				task->step = STEP_READ;
			result = 0;
		}
	}
	return result;
}

// Step 9: closes the file and enters its hash into the signature file.
// @retail 0x3ac002
HRESULT c_client::storage_upload_end_file(s_files_task *task)
{
	HRESULT result = 0;
	byte hash[0x14];
	CloseHandle(task->read.file);
	task->read.file = (void *)-1;
	function_2d6f84(&task->file_sha, hash);
	const char *name = task->names + task->names_offset;
	dword length = strlen(name);
	if (!XcsRegisterSignatureWithData(-1, 1, hash, sizeof(hash), name + strlen(task->directory), 0, task->file_size, task->input, task->file_size))
		result = LAST_ERROR();
	else
	{
		task->file_index++;
		task->names_offset += length + 1;
		task->step = STEP_NEXT_FILE;
	}
	return result;
}

// Step 10: the last sector of the files is written.
// @retail 0x3ac0cd
HRESULT c_client::storage_upload_last_written(s_files_task *task)
{
	dword size;
	byte *data;
	HRESULT result = task_continue(&task->write);
	if (result != 0 && SUCCEEDED(result))
	{
		result = file_transfer_get_result(&task->write, &size, &data);
		if (SUCCEEDED(result))
		{
			task->write_position.value += task->output_used;
			task->packed_size += task->output_used;
			task->written += task->output_used;
			task->step = STEP_ADD_SIGNATURES;
			result = 0;
		}
	}
	return result;
}

// Step 11: finishes the signature file and copies it into the first folder of the cabinet.
// @retail 0x3ac130
HRESULT c_client::storage_upload_add_signatures(s_files_task *task)
{
	HRESULT result;
	void *file = (void *)-1;
	int64 size;
	dword from, to, count;
	if (!DuplicateHandle(0, g_signature_file_handle, 0, &file, 0, 0, 2))
	{
		result = LAST_ERROR();
		goto close;
	}
	if (!XcsWriteSignatureFile())
	{
		result = LAST_ERROR();
		goto done;
	}
	if (!GetFileSizeEx(file, &size))
	{
		result = LAST_ERROR();
		goto close;
	}
	function_2d6f90(&task->folder_sha);
	from = 0;
	to = task->folders[0].offset;
	do
	{
		s_overlapped overlapped;
		memset(&overlapped, 0, sizeof(overlapped));
		overlapped.offset = from;
		overlapped.offset_high = 0;
		if (!ReadFile(file, task->output + 8, 0x8000, &count, &overlapped))
		{
			result = LAST_ERROR();
			goto done;
		}
		from += count;
		s_block *block = (s_block *)task->output;
		block->checksum = 0;
		block->packed_size = (word)count;
		block->size = (word)count;
		count += 8;
		function_2d6f8a(&task->folder_sha, block, count);
		memset(&overlapped, 0, sizeof(overlapped));
		overlapped.offset = to;
		overlapped.offset_high = 0;
		if (!WriteFile(task->cabinet_file, block, count, &count, &overlapped))
		{
			result = LAST_ERROR();
			goto done;
		}
		to += count;
	}
	while (from < size);
	function_2d6f84(&task->folder_sha, task->folders[0].hash);
	memset(task->folders[0].unknown_1c, 0, sizeof(task->folders[0].unknown_1c));
	task->step = STEP_END_CABINET;
	result = 0;
done:
close:
	if (file != (void *)-1)
		CloseHandle(file);
	return result;
}

// Step 12: fills in the hashes, signs the head of the cabinet, writes head and folders, and cuts the file to its size.
// @retail 0x3ac2d0
HRESULT c_client::storage_upload_end_cabinet(s_files_task *task)
{
	task->cabinet.size = task->packed_size;
	HRESULT result = cabinet_fill_file_list(task);
	if (FAILED(result))
		return result;
	function_2d6f84(&task->files_sha, task->cabinet.files_hash);
	memset(task->cabinet.unknown_58, 0, sizeof(task->cabinet.unknown_58));
	function_2d6f90(&task->files_sha);
	function_2d6f8a(&task->files_sha, task->folders, task->folder_count * sizeof(s_folder));
	function_2d6f84(&task->files_sha, task->cabinet.folders_hash);
	memset(task->cabinet.unknown_3c, 0, sizeof(task->cabinet.unknown_3c));
	s_large position;
	position.low = 0;
	position.high = 0;
	if (!SetFilePointerEx(task->cabinet_file, position, &position, 0))
		return LAST_ERROR();
	byte *head = task->output;
	memcpy(head, &task->cabinet, sizeof(s_cabinet));
	head += sizeof(s_cabinet);
	dword count = 0x20;
	memset(head, 0, 0x120);
	head += 0x20;
	void *signature = XCalculateSignatureBegin(8);
	if (signature == (void *)-1)
		return LAST_ERROR();
	XCalculateSignatureUpdate(signature, task->output, 0x7c);
	XCalculateSignatureEnd(signature, head);
	count = XCalculateSignatureGetSize(8);
	function_2d6f90(&task->files_sha);
	function_2d6f8a(&task->files_sha, head, count);
	function_2d6f84(&task->files_sha, task->names);
	if (!WriteFile(task->cabinet_file, task->output, 0x180, &count, 0))
		return LAST_ERROR();
	if (!WriteFile(task->cabinet_file, task->folders, task->folder_count * sizeof(s_folder), &count, 0))
		return LAST_ERROR();
	CloseHandle(task->cabinet_file);
	task->cabinet_file = (void *)-1;
	result = file_set_size(task->write.file, task->packed_size);
	if (SUCCEEDED(result))
	{
		task->written += task->folders[1].offset;
		task->step = STEP_SEND;
	}
	return result;
}

// Step 13: starts the web request that sends the cabinet.
// @retail 0x3ac4a2
HRESULT c_client::storage_upload_send(s_files_task *task)
{
	s_upload *upload = &task->upload;
	upload->buffer = task->output;
	upload->buffer_size = sizeof(task->output);
	task_init(upload);
	upload->task.event = task->event;
	upload->task.result = 0;
	upload->final = 0;
	upload->flags = 0;
	upload->file = task->write.file;
	upload->size = (long)task->cabinet.size;
	upload->sent = 0;
	upload->timeout = 60000;
	upload->method = 0;
	HRESULT result = web_request_begin_call(15, 0, upload, upload->size, &upload->delay, &upload->call_number);
	if (SUCCEEDED(result))
	{
		upload->flags |= 0x10000;
		if (upload->delay > 60000)
			upload->delay = 60000;
		task_init(&upload->wait);
		upload->wait.run = CLIENT_METHOD(web_request_file_run);
		upload->wait.event = task->event;
		upload->wait.state = 0;
		s_stream *stream = &upload->stream;
		stream->more = CLIENT_METHOD(web_request_has_more);
		stream->received = CLIENT_METHOD(web_request_no_callback);
		stream->notify = CLIENT_METHOD(web_request_read_block);
		stream->close = 0;
		stream->before = 0;
		stream->block = &upload->wait;
		stream->after = 0;
		dword size = sizeof(task->input);
		result = storage_put_upload_head(task, 0, 0, task->input, &size);
		if (SUCCEEDED(result))
		{
			if (task->name.facility == FACILITY_TEAM)
			{
				dword left = sizeof(task->input) - size;
				result = storage_add_teams(FACILITY_TEAM, task->user, task->input + size, &left, task->event, &task->teams_task);
				if (FAILED(result))
					return result;
				size += left;
			}
			result = web_request_start("/stfd/writefile.ashx", 0, 0, task->input, size, upload);
			if (SUCCEEDED(result))
			{
				task->flags |= FILES_WAIT;
				task->step = STEP_SENDING;
			}
		}
	}
	return result;
}

// Step 14: waits until the cabinet is sent.
// @retail 0x3ac62b
HRESULT c_client::storage_upload_sending(s_files_task *task)
{
	HRESULT result = task_continue(&task->upload);
	if (result != 0)
	{
		if (SUCCEEDED(result))
		{
			task->step = STEP_WAIT_AFTER;
			result = 0;
		}
	}
	else
		task->flags |= FILES_WAIT;
	return result;
}

// Step 15: runs the task that came with the name to follow the transfer, if there is one.
// @retail 0x3ac658
HRESULT c_client::storage_upload_wait_after(s_files_task *task)
{
	HRESULT result = 0;
	if (task->name.after != 0)
	{
		result = task_continue((void *)task->name.after);
		if (result == 0 || FAILED(result))
			goto done;
		result = 0;
	}
	task->step = STEP_CLEAN_UP;
done:
	return result;
}

__forceinline void close_file(void **file)
{
	if (*file != (void *)-1 && *file != 0)
	{
		CloseHandle(*file);
		*file = (void *)-1;
	}
}

// Step 16, and after an error: closes everything and deletes the cabinet and the signature file.
// @retail 0x3ac682
HRESULT c_client::storage_upload_clean_up(s_files_task *task)
{
	web_request_shut_down(&task->upload);
	function_36d1d7();
	close_file(&task->read.file);
	close_file(&task->write.file);
	close_file(&task->cabinet_file);
	strcpy(task->path, task->directory);
	strcat(task->path, "contentmeta.xbx");
	DeleteFileA(task->path);
	strcpy(task->path, task->directory);
	strcat(task->path, "$.$$$");
	DeleteFileA(task->path);
	if (task->name.before != 0)
	{
		task_close((void *)task->name.before);
		task->name.before = 0;
	}
	if (task->name.after != 0)
	{
		task_close((void *)task->name.after);
		task->name.after = 0;
	}
	if (task->name_task != 0)
	{
		task_close(task->name_task);
		task->name_task = 0;
	}
	if (task->teams_task != 0)
	{
		task_close(task->teams_task);
		task->teams_task = 0;
	}
	task->step = STEP_DONE;
	return 0;
}

// Does the next step of the task. Unless a read or write is under way, it sets the event itself, so that the caller comes back
// at once.
// @retail 0x3ac7cb
HRESULT c_client::storage_upload_step(s_files_task *task)
{
	HRESULT result;
	if (task->step < STEP_DONE)
		result = (this->*g_online_storage_upload_steps[task->step])(task);
	else if (task->step != STEP_DONE)
		result = E_FAIL;
	if (FAILED(result))
	{
		storage_upload_clean_up(task);
		task->result = result;
		task->step = STEP_DONE;
	}
	if (task->event != 0 && !(task->flags & FILES_WAIT))
		function_2d61cb(task->event);
	else
		task->flags &= ~FILES_WAIT;
	if (task->step == STEP_DONE)
	{
		result = task->result;
		if (SUCCEEDED(result))
			result = ONLINE_DONE;
	}
	return result;
}

// Ends the task and frees it.
// @retail 0x3ac847
void c_client::storage_upload_close(s_files_task *task)
{
	storage_upload_clean_up(task);
	task->state = 5;
	if (task->upload.pooled)
		heap_free(task);
	else
		memory_free_untagged(task);
}

// Fills in a new task: checks the name of the file and copies it with the tasks that come with it.
// @retail 0x3ac879
HRESULT c_client::storage_upload_init(s_files_task *task, dword title_id, long user, s_file_name *name, const char *directory, dword flags, void *event)
{
	HRESULT result;
	byte service[0xc];
	dword size;
	dword length = strlen(directory);
	memset(task, 0, 0x21f58);
	task_init(task);
	task->step = STEP_LIST;
	task->cabinet_file = (void *)-1;
	task->event = event;
	task->title_id = title_id;
	task->user = user;
	task->flags = flags;
	task->run = &c_client::storage_upload_step;
	task->cleanup = &c_client::storage_upload_close;
	task->state = 1;
	result = service_get_info(15, service);
	if (SUCCEEDED(result))
	{
		if (FAILED(storage_check_facility(name->facility)))
			result = STORAGE_BAD_FACILITY;
		else
		{
			result = online_storage_get_name_size(name, &size);
			if (SUCCEEDED(result))
			{
				memcpy(&task->name, name, size);
				task->name.data_size = name->data_size;
				task->name.data = task->extra;
				if (name->data_size != 0)
				{
					if (name->data != 0)
						memcpy(task->extra, name->data, name->data_size);
					else
						task->name.data_size = 0;
				}
				task->name.owner = task;
				if (name->before != 0)
				{
					if (name->data == 0 || name->before < name->data || name->before >= name->data + name->data_size)
					{
						result = STORAGE_BAD_NAME;
						goto done;
					}
					task->name.before = task->name.data + (name->before - name->data);
				}
				if (name->after != 0)
				{
					if (name->data == 0)
						result = STORAGE_BAD_NAME;
					else if (name->after < name->data || name->after >= name->data + name->data_size)
					{
						result = STORAGE_BAD_NAME;
						goto done;
					}
					else
						task->name.after = task->name.data + (name->after - name->data);
				}
				if (FAILED(result))
					goto done;
				strcpy(task->directory, directory);
				if (directory[length - 1] != '\\')
					strcat(task->directory, "\\");
				task->result = 0;
			}
		}
	}
done:
	return result;
}

// Starts to send all files of a folder as one cabinet.
// @retail 0x3aca10
HRESULT c_client::storage_upload_folder_start(long facility, dword user, const wchar *name, qword time, const char *directory, dword flags, void *event, void **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_user *users = logon_get_users();
	if (users == 0 || users[user].id == 0)
		return ONLINE_NO_USER;
	if (user >= 4)
		return ONLINE_BAD_USER_INDEX;
	HRESULT result;
	long pooled = (flags >> 30) & 1;      // from the heap of the library itself
	dword size = 0x2210c;
	if (facility == FACILITY_TEAM)
		size = 0x22160;
	s_files_task *task = (s_files_task *)(pooled ? heap_allocate_cleared(size, 0x20ac) : memory_allocate_cleared(size, 0x20ac));
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->upload.pooled = pooled;
	char text[0x100];
	size = WideCharToMultiByte(0, 0, name, wcslen(name) + 1, text, sizeof(text), 0, 0);
	if (size == 0)
	{
		result = STORAGE_BAD_TEXT;
		goto failed;
	}
	s_file_name *file = (s_file_name *)task->extra;
	file->size = 0x198;
	result = storage_write_name(facility, 1, user, text, 0, 0, 0, 0, &time, 0, file->body, &file->size);
	if (FAILED(result))
		goto failed;
	file->size -= sizeof(s_upload_head);
	file->facility = facility;
	file->before = 0;
	file->after = 0;
	file->data_size = 0;
	file->data = 0;
	file->owner = 0;
	result = storage_upload_init(task, storage_title_id, user, file, directory, flags, event);
	if (FAILED(result))
		goto failed;
	task->upload.pooled = pooled;
	task_init(&task->file_found);
	task->file_found.event = event;
	task->file_found.run = &c_client::storage_upload_count_file;
	task->file_found.cleanup = 0;
	strcpy(task->path, task->directory);
	result = folder_walk_init(task->path, 0, 0x200, 0, 0, &task->file_found, event, &task->find);
	if (FAILED(result))
		goto failed;
	result = storage_lookup_start(name, 0, 1, event, &task->name_task);
	if (FAILED(result))
		goto failed;
	size = sizeof(task->input);
	result = storage_add_teams(facility, user, task->input, &size, event, &task->teams_task);
	if (FAILED(result))
		goto failed;
	char path[0x200];
	strcpy(path, directory);
	strcat(path, "\\contentmeta.xbx");
	if (XcsCreateSignatureFile(path, directory) && XcsSetSignatureFileInformationEx(storage_title_id, 0, 0, 0, 0x80000000, path, 0))
	{
		*out = task;
		goto done;
	}
	result = LAST_ERROR();
failed:
	if (task->name_task != 0)
		task_close(task->name_task);
	if (pooled)
		heap_free(task);
	else
		memory_free_untagged(task);
done:
	return result;
}
#pragma pack(pop)
