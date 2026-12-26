// Online library: sending one block of memory as a file, the progress of a transfer, the steps of the files task that start
// the cabinet and read the next file, and arbitration of matches: registration, its report and the messages they are built of.
// @flags /O1 /Oi
#include "xl.h"

typedef unsigned short wchar;

#pragma pack(push, 4)
union s_large { struct { dword low, high; }; qword value; };
struct s_find_data { dword attributes; dword created[2]; dword accessed[2]; dword written[2]; dword size_high; dword size; dword reserved[2]; char name[0x104]; char short_name[14]; };

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	unsigned int strlen(const char *);
	char *strcpy(char *, const char *);
	char *strcat(char *, const char *);
	unsigned int __cdecl wcslen(const wchar *);
	dword __stdcall GetLastError();
	void *__stdcall CreateFileA(const char *, dword, dword, void *, dword, dword, void *);
	int __stdcall CloseHandle(void *);
	int __stdcall GetFileSizeEx(void *, s_large *);
	int __stdcall GetDiskFreeSpaceExA(const char *, qword *, qword *, qword *);
	int __stdcall WideCharToMultiByte(dword, dword, const wchar *, int, char *, int, const char *, long *);
	void *__stdcall XCalculateSignatureBegin(dword flags);
	dword __stdcall XCalculateSignatureUpdate(void *, const void *, dword);
	dword __stdcall XCalculateSignatureEnd(void *, void *);
}

struct __single_inheritance c_client;
struct s_user;

struct s_task                     // the head of every task
{
	HRESULT (c_client::*run)(void *);
	void (c_client::*cleanup)(void *);
	void *event;                  // 0x8
	long state;                   // 0xc
};

struct s_file_name                // the server name of a file
{
	long kind;                    // 0x0
	const byte *field_4;          // 0x4: both point into data
	const byte *field_8;          // 0x8
	dword data_size;              // 0xc
	const byte *data;             // 0x10
	void *owner;                  // 0x14
	dword size;                   // 0x18
	byte body[4];                 // 0x1c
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

struct s_find                     // the task that lists the files, 0x378 bytes
{
	s_task task;                  // 0x0
	byte unknown_10[4];
	const char *folder;           // 0x14: relative to the directory
	dword folder_length;          // 0x18
	byte unknown_1c[0x2c - 0x1c];
	s_find_data found;            // 0x2c
	byte unknown_16c[0x378 - 0x16c];
};

struct s_each { HRESULT (c_client::*run)(s_each *); void *cleanup; void *event; };

struct s_stream                   // how the request gets its body
{
	void (*read)();
	void (*rewind)();
	void (*close)();
	dword field_c;
	dword field_10;
	void *task;                   // 0x14
	dword field_18;
};

struct s_wait_task { void (*run)(); void *unknown_04; void *event; dword field_c; };

struct s_upload                   // the web request that sends a file, 0x150 bytes
{
	s_task task;                  // 0x0
	dword field_10;
	dword unknown_14;
	dword flags;                  // 0x18
	dword timeout;                // 0x1c
	dword unknown_20;
	dword field_24;
	dword field_28;
	dword field_2c;
	byte unknown_30[0x58 - 0x30];
	void *file;                   // 0x58
	byte unknown_5c[0xb0 - 0x5c];
	byte *buffer;                 // 0xb0
	dword buffer_size;            // 0xb4
	byte unknown_b8[0xd0 - 0xb8];
	qword head_size;              // 0xd0
	qword head_sent;              // 0xd8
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
	dword flags;                  // 0x18: 0x80000000 = the event is not to be set now
	long user;                    // 0x1c
	s_file_name name;             // 0x20
	byte unknown_40[0x58 - 0x40];
	word name_length;             // 0x58
	byte unknown_5a[0x1d4 - 0x5a];
	long step;                    // 0x1d4
	dword packed_size;            // 0x1d8
	dword total;                  // 0x1dc
	dword disk_size;              // 0x1e0
	dword unknown_1e4;
	dword signature_size;         // 0x1e8
	dword field_1ec;
	dword folder_count;           // 0x1f0
	dword file_count;             // 0x1f4
	dword unknown_1f8;
	dword folder;                 // 0x1fc
	dword file_index;             // 0x200
	dword names_offset;           // 0x204
	dword names_size;             // 0x208
	dword field_20c;
	dword folder_size;            // 0x210
	dword unknown_214;
	dword file_size;              // 0x218
	dword used;                   // 0x21c
	s_large done;                 // 0x220
	s_large files_position;       // 0x228
	s_large position;             // 0x230
	void *file;                   // 0x238
	s_cabinet cabinet;            // 0x23c
	s_folder folders[100];        // 0x29c
	s_find find;                  // 0x10ac
	s_each each;                  // 0x1424
	s_sha file_sha;               // 0x1430
	s_sha folder_sha;             // 0x14a4
	s_sha files_sha;              // 0x1518
	s_transfer read;              // 0x158c
	s_transfer write;             // 0x15c0
	byte input[0x8000];           // 0x15f4
	byte output[0x8400];          // 0x95f4
	char names[0x10000];          // 0x119f4
	char directory[0x200];        // 0x219f4
	char path[0x204];             // 0x21bf4
	s_upload upload;              // 0x21df8
	void *name_task;              // 0x21f48
	void *rights_task;            // 0x21f4c
	byte unknown_21f50[8];
	byte extra[4];                // 0x21f58
};


struct s_block_task               // a transfer that sends one block, 0x1314 bytes (0x1368 for a team)
{
	s_upload upload;              // 0x0
	byte wait[0x17c - 0x150];     // 0x150
	byte body[0x1000];            // 0x17c
	byte name[0x198];             // 0x117c
};

#pragma pack(push, 2)
struct s_name_query               // 0x418 bytes
{
	void (*run)();
	void (*cleanup)();
	void *event;                  // 0x8
	dword field_c;
	dword unknown_10;
	dword size;                   // 0x14
	dword title_id;               // 0x18
	dword field_1c, field_20;
	word name_length;             // 0x24
	word count;                   // 0x26
	char name[0x418 - 0x28];      // 0x28, then the ids
};
#pragma pack(pop)

struct s_name_task
{
	byte unknown_000[8];
	void *event;                  // 0x8
	byte unknown_00c[0x188 - 0xc];
	s_name_query query;           // 0x188
	dword field_5a0;
	dword field_5a4;
	s_name_query *body;           // 0x5a8
	dword body_size;              // 0x5ac
	s_name_query *reply;          // 0x5b0
	dword field_5b4;
	dword name_size;              // 0x5b8
	byte name[0x1c];              // 0x5bc
	word name_length;             // 0x5d8
	char text[2];                 // 0x5da
};

struct s_user_id { qword id; dword flags; };

struct s_address { dword field_0; dword field_4; dword address; word port; word unknown_0e; };

struct s_request                  // the web request inside a task
{
	byte unknown_00[0xc];
	HRESULT result;
	byte unknown_10[8];
	dword address_0;              // 0x18
	byte unknown_1c[0x30 - 0x1c];
	dword address_4[3];           // 0x30
	byte unknown_3c[0xb8 - 0x3c];
	dword status;                 // 0xb8
	byte unknown_bc[0x150 - 0xbc];
};

struct s_match_task
{
	HRESULT (c_client::*run)(s_match_task *);
	void (c_client::*cleanup)(s_match_task *);
	void *event;                  // 0x8
	long state;                   // 0xc
	s_request request;            // 0x10
	long request_open;            // 0x160
	long datagram_open;           // 0x164
	void *billing;                // 0x168
	dword small_size;             // 0x16c
	word *flags;                  // 0x170
	word small_flags;             // 0x174
	word unknown_176;
	byte data[4];                 // 0x178
};
typedef HRESULT (c_client::*match_callback)(s_match_task *);

struct s_session { qword id; qword nonce; };

struct s_machine { byte unknown_00[0x24]; };

struct s_group                    // machines and users that are gone, or suspicious
{
	const char *text;             // 0x0
	byte machine_count;           // 0x4
	const s_machine *machines;    // 0x8
	byte user_count;              // 0xc
	const s_user_id *users;       // 0x10
};

struct s_groups
{
	byte machine_count;           // 0x0
	const s_machine *machines;    // 0x4
	const s_group *group_8;
	const s_group *group_c;
	const s_group *group_10;
};

#pragma pack(push, 1)
struct s_match_body
{
	word version;                 // 0x0
	word flags;                   // 0x2
	dword title_id;               // 0x4
	qword id;                     // 0x8
	qword nonce;                  // 0x10
	union
	{
		word seconds;             // 0x18
		byte data[2];
	};
	byte billing[1];              // 0x1a
};

struct s_match_entry { qword id; byte unknown_8; byte user_count; };
struct s_match_user { qword id; dword flags; };
#pragma pack(pop)

struct s_user { qword id; dword flags; byte unknown_0c[0x70 - 0xc]; };

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4

	HRESULT function_3acd01(long kind, dword user, const wchar *name, qword time, const void *data, dword size, dword flags, void *event, void **out);
	HRESULT function_3acec8(void *task, dword *percent, qword *out_done, qword *out_total);
	HRESULT function_3ad01c(s_name_task *task, const byte *name, long);
	HRESULT function_3ad1b1(s_files_task *task);
	HRESULT function_3ad491(s_files_task *task);
	int function_3ad6ed(const s_group *group);
	HRESULT function_3ad723(s_address *address, qword id);
	void function_3ad75c(s_match_task *task);
	HRESULT function_3ad7c0(s_match_task *task);
	HRESULT function_3ad8da(s_match_task *task);
	HRESULT function_3ad95a(s_match_task *task);
	HRESULT function_3adac5(qword *id);
	byte *function_3adaea(byte count, const s_machine *machines, byte *out);
	byte *function_3adb18(const s_group *group, byte *out);
	HRESULT function_3adbb2(dword body_size, dword reply_size, match_callback run, void *event, s_match_task **out, void **body, void **reply);
	HRESULT function_3adc57(const s_session *session, word seconds, dword flags, void *event, s_match_task **out);
	HRESULT function_3adde5(const s_session *session, word seconds, void *event, s_match_task **out);
	HRESULT function_3adf1f(const s_session *session, dword count, const void *items, const s_groups *groups, dword data_size, const void *data, dword flags, void *event, s_match_task **out);

	HRESULT function_3a38b7(long service, void *);
	HRESULT function_3ab708(s_files_task *task, dword offset, const char *name, dword size, word folder, word attributes);
	HRESULT function_3ac7cb(s_files_task *task);
	HRESULT function_3aca10(long kind, dword user, const wchar *name, qword time, const char *directory, dword flags, void *event, void **out);
	HRESULT function_3afd37(long, void *event, s_request *, byte *out, dword *size, void **task);
	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	void function_3b0670(void *task);
	HRESULT function_3b9174(void *task);
	HRESULT function_3b93a3(void *task, dword *percent, qword *done, qword *total);
	HRESULT function_3b99cd(void *task);
	HRESULT function_3b9cc5(void *task, dword *percent, qword *done, qword *total);
	HRESULT function_3b9d63(s_request *, void *data, dword *size, qword *, qword *, dword *status, long);
	HRESULT function_3ba40f(long, long, const char *url, void *reply, dword reply_size, long, long, void *request, dword request_size, dword timeout, void *event, s_request *, const s_address *, void *billing);
	HRESULT function_3bad83(const char *name, dword count, const void *items, dword *size, dword *);
	HRESULT function_3badc9(dword title_id, dword count, const void *items, byte *out, dword size);
	dword function_3cf9a6();
	HRESULT function_3c1515(dword service, const char *path, dword address, void *out, dword *size, const char *headers, dword headers_size, qword content, dword flags);
	void function_3c1f83(void *request);
	void *function_3c209b(dword size, dword tag);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
	void function_3c20d7(void *);
	void *function_3c20f9(dword size, dword tag);
	void function_3c210d(void *);
	HRESULT function_3c2195(s_transfer *transfer, long write);
	void function_3c21f5(void *file, void *data, dword size, s_large position, void *event, s_transfer *transfer);
	HRESULT function_3c65f4(s_request *, void *, dword *);
	HRESULT function_3c6669(long, const void *body, dword size, void *reply, dword reply_size, long tries, dword timeout, void *event, s_request *, const s_address *, long);
	void function_3c6891(s_request *, long);
	HRESULT function_3c690d(s_request *);
	HRESULT function_3c7292(const byte *name, dword *size);
	HRESULT function_3c7394(long kind, long, long user, const char *name, long, long, dword, dword, qword *time, const byte *hash, byte *out, dword *size);
	HRESULT function_3c7b28(long kind, long user, void *task, const wchar *name, const byte *file, dword file_size, dword space, long, const char *url, byte *body, dword body_size, const void *data, dword size, dword flags, dword timeout, void *event, void *wait, void (*)(), void (*)(), long);
};

extern c_client *data_48480c;
extern const char *data_465480, *data_465484, *data_465488;

void __stdcall function_2d6f84(s_sha *sha, void *hash);
void __stdcall function_2d6f8a(s_sha *sha, const void *data, dword size);
void __stdcall function_2d6f90(s_sha *sha);
HRESULT __stdcall function_3ab708(s_files_task *task, dword offset, const char *name, dword size, word folder, word attributes);
void function_3bb3f8();
void function_3bb495();
void function_3c77a3();
void function_3c791a();
long __stdcall function_3cd0c0(void *out, dword size);
long __stdcall function_3cd11a(const s_machine *machine, void *id);

#define LAST_ERROR() HRESULT_FROM_WIN32(GetLastError())

HRESULT c_client::function_3acd01(long kind, dword user, const wchar *name, qword time, const void *data, dword size, dword flags, void *event, void **out)
{
	HRESULT result;
	long team = kind == 3;
	if (this == 0)
		return 0x80150005;
	long pooled = (flags >> 30) & 1;
	dword length = 0x1314;
	if (team)
		length = 0x1368;
	s_block_task *task = (s_block_task *)(pooled ? function_3c20f9(length, 0x20a8) : function_3c20a0(length, 0x20a8));
	byte *volatile body;
	byte *next = task->body;
	body = next;
	byte *file = next + 0x1000;
	task->upload.pooled = pooled;
	result = function_3a38b7(15, task->upload.unknown_30);
	if (FAILED(result))
		goto failed;
	char text[0x100];
	length = WideCharToMultiByte(0, 0, name, wcslen(name) + 1, text, sizeof(text), 0, 0);
	if (length == 0)
	{
		result = 0x8015c008;
		goto failed;
	}
	byte hash[0x14];
	memset(hash, 0, sizeof(hash));
	void *signature = XCalculateSignatureBegin(4);
	if (signature != (void *)-1)
	{
		XCalculateSignatureUpdate(signature, data, size);
		XCalculateSignatureEnd(signature, hash);
		length = 0x198;
		result = function_3c7394(kind, 1, user, text, 0, 1, size, size, &time, hash, file, &length);
		if (FAILED(result))
			goto failed;
		dword space = 0x198;
		if (team)
			space += 0x54;
		void *wait = task->wait;
		result = function_3c7b28(kind, user, task, name, file, length, space, 0, "/stfd/writefile.ashx", body, 0x1000, data, size, flags, 60000, event, wait, function_3c77a3, function_3c791a, 0);
		if (FAILED(result))
			goto failed;
		*out = task;
		goto done;
	}
	else
		result = 0x80004005;
failed:
	if (pooled)
		function_3c210d(task);
	else
		function_3c20d7(task);
done:
	return result;
}

HRESULT c_client::function_3acec8(void *task, dword *percent, qword *out_done, qword *out_total)
{
	HRESULT result;
	qword done, total;
	if (this == 0)
		return 0x80150005;
	s_files_task *files = (s_files_task *)task;
	s_upload *upload = (s_upload *)task;
	if (files->run == (files_callback)&c_client::function_3b9174)
		result = function_3b93a3(task, percent, &done, &total);
	else if (files->run == &c_client::function_3ac7cb)
	{
		result = function_3b9cc5(&files->upload, percent, &done, &total);
		done += files->total;
		total = (long)(files->cabinet.size * 2);
		if (percent != 0)
		{
			if (total == 0)
				*percent = 0;
			else
			{
				*percent = (dword)(done * 100 / total);
				if (*percent > 100)
					*percent = 100;
			}
		}
	}
	else if (files->run == (files_callback)&c_client::function_3b99cd)
	{
		result = function_3b9cc5(task, percent, &done, &total);
		done += upload->head_sent;
		total += upload->head_size;
		if (percent != 0)
		{
			if (total == 0)
				*percent = 0;
			else
				*percent = (dword)(done * 100 / total);
		}
	}
	else
	{
		result = 0x80070057;
		goto done;
	}
	if (out_done != 0)
		*out_done = done;
	if (out_total != 0)
		*out_total = total;
done:
	return result;
}

HRESULT c_client::function_3ad01c(s_name_task *task, const byte *name, long)
{
	dword size = 0x198;
	function_3c7292(name, &size);
	s_name_query *query = &task->query;
	memcpy(task->name, name, size);
	task->name_size = size;
	task->field_5a0 = 1;
	task->reply = query;
	task->body_size = sizeof(s_name_query);
	task->field_5a4 = 0;
	task->body = query;
	task->field_5b4 = 0;
	function_3b064a(query);
	name += size;
	query->run = function_3bb3f8;
	query->cleanup = function_3bb495;
	query->event = task->event;
	query->field_c = 0;
	query->title_id = title_id;
	query->field_1c = 0;
	query->field_20 = 0;
	query->name_length = task->name_length;
	query->count = *(word *)name;
	name += 2;
	if (query->count > 20)
		return 0x8015c005;
	if (query->name_length > 0x100)
		return 0x8015c008;
	strcpy(query->name, task->text);
	size = query->count * sizeof(s_user_id);
	memcpy(query->name + query->name_length, name, size);
	query->size = query->name_length + size + 0x10;
	return 0x159203;
}

HRESULT __stdcall function_3ad149(long kind, dword user, const wchar *name, qword time, const char *directory, dword flags, void *event, void **out)
{
	return data_48480c->function_3aca10(kind, user, name, time, directory, flags, event, out);
}

HRESULT __stdcall function_3ad176(long kind, dword user, const wchar *name, qword time, const void *data, dword size, dword flags, void *event, void **out)
{
	return data_48480c->function_3acd01(kind, user, name, time, data, size, flags, event, out);
}

HRESULT __stdcall function_3ad1a6(void *task, dword *percent, qword *done, qword *total)
{
	return data_48480c->function_3acec8(task, percent, done, total);
}

HRESULT c_client::function_3ad1b1(s_files_task *task)
{
	HRESULT result;
	task->file_count++;
	s_cabinet *cabinet = &task->cabinet;
	task->folder_count = 2;
	cabinet->signature = 'FCSM';
	cabinet->reserved_4 = 0;
	cabinet->reserved_c = 0;
	cabinet->files_offset = task->folder_count * sizeof(s_folder) + 0x180;
	cabinet->reserved_14 = 0;
	cabinet->version = 0x103;
	cabinet->folder_count = (word)task->folder_count;
	cabinet->file_count = (word)task->file_count;
	cabinet->flags = 4;
	cabinet->set = 0;
	cabinet->index = 0;
	cabinet->reserve = 0x158;
	cabinet->folder_reserve = 0x1c;
	cabinet->data_reserve = 0;
	task->position.low = (task->field_20c + task->file_count * 16 + cabinet->files_offset + 0x20f) & ~0x1ff;
	dword blocks = (task->signature_size + 0x7fff) >> 15;
	task->field_1ec = task->signature_size + blocks * 8;
	dword rounded = (task->field_1ec + 0x1ff) & ~0x1ff;
	task->folders[0].offset = task->position.low - task->field_1ec + rounded;
	task->folders[0].block_count = (word)blocks;
	task->folder = 1;
	task->file_index = 1;
	task->position.low += rounded;
	task->position.high = 0;
	task->folders[0].compression = 0;
	task->folders[1].offset = task->position.low;
	task->folder_size = 0;
	task->used = 0;
	task->folders[1].block_count = 0;
	task->folders[1].compression = 0;
	cabinet->size = task->packed_size + task->position.low;
	task->packed_size = task->folders[1].offset;
	task->files_position.value = cabinet->files_offset;
	task->names_size = task->names_offset;
	task->names_offset = 0;
	strcpy(task->path, task->directory);
	strcat(task->path, "$.$$$");
	qword available, unused;
	void *file = CreateFileA(task->path, 0xc0000000, 3, 0, 2, 0x60000000, 0);
	if (file == (void *)-1)
	{
		result = LAST_ERROR();
		goto done;
	}
	task->file = CreateFileA(task->path, 0x40000000, 3, 0, 3, 0, 0);
	if (task->file == (void *)-1)
	{
		result = LAST_ERROR();
		goto failed;
	}
	if (!GetDiskFreeSpaceExA("T:\\", &available, &unused, 0))
	{
		result = LAST_ERROR();
		goto failed;
	}
	if (available < (qword)(long)task->cabinet.size)
	{
		result = 0x80070070;
		goto failed;
	}
	task->write.file = file;
	function_2d6f90(&task->folder_sha);
	function_2d6f90(&task->files_sha);
	result = ::function_3ab708(task, 0, "contentmeta.xbx", task->signature_size, 0, 0);
	if (FAILED(result))
	{
failed:
		CloseHandle(file);
	}
	else
		task->step = 5;
done:
	return result;
}

HRESULT c_client::function_3ad491(s_files_task *task)
{
	HRESULT result = 0;
	void *file = (void *)-1;
	if (task->file_index < task->file_count && task->names_offset < task->names_size)
	{
		s_large size;
		const char *name = task->names + task->names_offset;
		file = CreateFileA(name, 0x80000000, 1, 0, 3, 0x60000000, 0);
		if (file == (void *)-1)
		{
			result = LAST_ERROR();
			goto done;
		}
		if (!GetFileSizeEx(file, &size))
		{
			result = LAST_ERROR();
			goto failed;
		}
		if (size.high > 0)
		{
			result = 0x800703ee;
			goto failed;
		}
		task->file_size = size.low;
		task->done.value = 0;
		task->read.file = file;
		function_2d6f90(&task->file_sha);
		result = ::function_3ab708(task, task->folder_size, task->names + task->names_offset + strlen(task->directory), task->file_size, (word)task->folder, 0);
		if (FAILED(result))
			goto failed;
		function_3c21f5(task->read.file, task->input, 0x8000, task->done, task->event, &task->read);
		result = function_3c2195(&task->read, 1);
		if (FAILED(result))
			goto failed;
		task->flags |= 0x80000000;
		task->step = 7;
		goto done;
	}
	else
	{
		function_2d6f84(&task->folder_sha, task->folders[task->folder].hash);
		memset(task->folders[task->folder].unknown_1c, 0, sizeof(task->folders[0].unknown_1c));
		task->folder++;
		if (task->used != 0)
		{
			function_3c21f5(task->write.file, task->output, (task->used + 0x1ff) & ~0x1ff, task->position, task->event, &task->write);
			result = function_3c2195(&task->write, 0);
			if (FAILED(result))
				goto failed;
			task->flags |= 0x80000000;
			task->step = 10;
		}
		else
			task->step = 12;
		goto done;
	}
failed:
	if (file != (void *)-1)
		CloseHandle(file);
done:
	return result;
}

int c_client::function_3ad6ed(const s_group *group)
{
	int length;
	if (group->text != 0)
	{
		length = strlen(group->text);
		if (length > 0x100)
			return 0;
	}
	else
		length = 0;
	return length + (group->user_count + group->machine_count) * 8 + 3;
}

HRESULT c_client::function_3ad723(s_address *address, qword id)
{
	memset(address, 0, sizeof(*address));
	HRESULT result = function_3a38b7(16, &address->field_4);
	if (SUCCEEDED(result))
	{
		address->port += (word)(id % 120);
		result = 0;
	}
	return result;
}

void c_client::function_3ad75c(s_match_task *task)
{
	if (task->request_open)
	{
		function_3c1f83(&task->request);
		task->request_open = 0;
	}
	if (task->datagram_open)
	{
		function_3c6891(&task->request, 1);
		task->datagram_open = 0;
	}
	if (task->billing != 0)
	{
		function_3b0670(task->billing);
		task->billing = 0;
	}
	function_3c20d2(task, 0x9b);
}

HRESULT c_client::function_3ad7c0(s_match_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case 0:
		result = function_3b065b(&task->request);
		if (result == 0)
			return 0;
		if (SUCCEEDED(result))
		{
			byte *data;
			dword size;
			qword start, end;
			dword status;
			result = function_3b9d63(&task->request, &data, &size, &start, &end, &status, 0);
			if (SUCCEEDED(result))
			{
				if (data == 0 || status != 200 || size < 2)
					goto bad;
				word count = *(word *)data;
				if (count == 0 || count > 0xff)
					goto bad;
				byte *next = data + 2;
				dword left = size - 2;
				for (word i = 0; i < count; i++)
				{
					if (left < sizeof(s_match_entry))
						goto bad;
					s_match_entry *entry = (s_match_entry *)next;
					if (entry->id == 0)
						goto bad;
					if (entry->user_count == 0 || entry->user_count > 4)
						goto bad;
					left -= sizeof(s_match_entry);
					next += sizeof(s_match_entry);
					if (left < entry->user_count * sizeof(s_match_user))
						goto bad;
					for (byte j = 0; j < entry->user_count; j++)
					{
						if (((s_match_user *)next)->id == 0)
							goto bad;
						left -= sizeof(s_match_user);
						next += sizeof(s_match_user);
					}
				}
				result = 0x1500f0;
				goto finished;
bad:
				result = 0x80150007;
			}
		}
finished:
		task->request.result = result;
		task->state = 1;
		break;
	case 1:
		result = task->request.result;
		break;
	default:
		result = 0x80004005;
		break;
	}
	return result;
}

HRESULT c_client::function_3ad8da(s_match_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case 0:
		result = function_3c690d(&task->request);
		if (result == 0)
			break;
		if (FAILED(result))
		{
			if (result == 0x8007274c)
				result = 0x8015b101;
		}
		else
		{
			byte *data;
			dword size;
			function_3c65f4(&task->request, &data, &size);
			result = 0x1500f0;
		}
		function_3c6891(&task->request, 1);
		task->datagram_open = 0;
		task->request.result = result;
		task->state = 1;
		return result;
	case 1:
		result = task->request.result;
		break;
	default:
		result = 0x80004005;
		break;
	}
	return result;
}

HRESULT c_client::function_3ad95a(s_match_task *task)
{
	HRESULT result;
	byte *data;
	dword length;
	switch (task->state)
	{
	case 0:
		if (task->request_open)
		{
			dword size;
			qword start, end;
			dword status;
			result = function_3b065b(&task->request);
			if (result == 0)
				break;
			if (SUCCEEDED(result))
				result = function_3b9d63(&task->request, &data, &size, &start, &end, &status, 0);
			else
				status = task->request.status;
			if (FAILED(result) && status == 0)
			{
				struct { dword field_0; dword field_4[3]; } address;
				address.field_0 = task->request.address_0;
				memcpy(address.field_4, task->request.address_4, sizeof(address.field_4));
				function_3c1f83(&task->request);
				task->request_open = 0;
				memset(&task->request, 0, sizeof(task->request));
				*task->flags = task->small_flags;
				byte *body = task->data;
				byte *reply = body + task->small_size;
				result = function_3c6669(2, body, task->small_size, reply, 0x3ac8, 3, 1000, task->event, &task->request, (s_address *)&address, 0);
				if (SUCCEEDED(result))
				{
					task->datagram_open = 1;
					result = 0;
					break;
				}
			}
		}
		else
		{
			result = function_3c690d(&task->request);
			if (result == 0)
				break;
			if (FAILED(result))
			{
				if (result == 0x8007274c)
					result = 0x8015b101;
			}
			else
				result = function_3c65f4(&task->request, &data, &length);
		}
		if (task->datagram_open)
		{
			function_3c6891(&task->request, 1);
			task->datagram_open = 0;
		}
		task->request.result = result;
		task->state = 1;
		return result;
	case 1:
		result = task->request.result;
		break;
	default:
		result = 0x80004005;
		break;
	}
	return result;
}

HRESULT c_client::function_3adac5(qword *id)
{
	if (this == 0)
		return 0x80150005;
	do
		function_3cd0c0(id, sizeof(*id));
	while (*id == 0);
	return 0;
}

byte *c_client::function_3adaea(byte count, const s_machine *machines, byte *out)
{
	const s_machine *machine = machines;
	for (byte i = 0; i < count; i++)
	{
		function_3cd11a(machine, out);
		out += sizeof(qword);
		machine++;
	}
	return out;
}

byte *c_client::function_3adb18(const s_group *group, byte *out)
{
	byte *length = out++;
	if (group->text != 0)
	{
		*length = (byte)strlen(group->text);
		memcpy(out, group->text, *length);
		out += *length;
	}
	else
		*length = 0;
	*out++ = group->machine_count;
	out = function_3adaea(group->machine_count, group->machines, out);
	*out++ = group->user_count;
	for (byte i = 0; i < group->user_count; i++)
	{
		*(qword *)out = group->users[i].id;
		out += sizeof(qword);
	}
	return out;
}

HRESULT c_client::function_3adbb2(dword body_size, dword reply_size, match_callback run, void *event, s_match_task **out, void **body, void **reply)
{
	*out = (s_match_task *)function_3c209b(body_size + reply_size + 0x178, 0x9b);
	if (*out == 0)
		return 0x8007000e;
	function_3b064a(*out);
	(*out)->run = run;
	(*out)->cleanup = &c_client::function_3ad75c;
	(*out)->event = event;
	(*out)->state = 1;
	memset(&(*out)->request, 0, sizeof(s_request));
	(*out)->request_open = 0;
	(*out)->datagram_open = 0;
	(*out)->billing = 0;
	*body = (*out)->data;
	*reply = (byte *)*body + body_size;
	return 0;
}

HRESULT __stdcall function_3adc4c(qword *id)
{
	return data_48480c->function_3adac5(id);
}

HRESULT c_client::function_3adc57(const s_session *session, word seconds, dword flags, void *event, s_match_task **out)
{
	if (this == 0)
		return 0x80150005;
	*out = 0;
	s_match_task *task = 0;
	void *reply;
	dword left;
	s_address address;
	s_match_body *body;
	dword size = 0x1a;
	dword billing = flags & 0x10;
	if (billing)
		size = 0x170;
	HRESULT result = function_3ad723(&address, session->id);
	if (SUCCEEDED(result))
	{
		result = function_3adbb2(size, 0x3ac8, &c_client::function_3ad7c0, event, &task, (void **)&body, &reply);
		if (SUCCEEDED(result))
		{
			body->version = 1;
			body->flags = 0;
			if (flags & 1)
				body->flags |= 1;
			if (flags & 2)
				body->flags |= 0x21;
			if (flags & 4)
				body->flags |= 2;
			if (flags & 8)
				body->flags |= 4;
			if (billing)
				body->flags |= 8;
			if (flags & 0x20)
				body->flags |= 0x10;
			body->title_id = title_id;
			body->id = session->id;
			body->nonce = session->nonce;
			body->seconds = seconds;
			size = 0x1a;
			if (billing)
			{
				left = 0x156;
				result = function_3afd37(15, event, &task->request, body->billing, &left, &task->billing);
				if (FAILED(result))
					goto done;
				size = left + 0x1a;
			}
			result = function_3ba40f(16, 0, data_465480, reply, 0x3ac8, 0, 0, body, size, 30000, task->event, &task->request, &address, task->billing);
			if (SUCCEEDED(result))
			{
				task->request_open = 1;
				task->state = 0;
				*out = task;
				task = 0;
			}
		}
done:
		if (task != 0)
			function_3ad75c(task);
	}
	return result;
}

// a 64-bit value from its halves
static __forceinline qword large(dword low, dword high)
{
	s_large value;
	value.low = low;
	value.high = high;
	return value.value;
}

HRESULT c_client::function_3adde5(const s_session *session, word seconds, void *event, s_match_task **out)
{
	if (this == 0)
		return 0x80150005;
	s_match_task *task = 0;
	byte *start;
	void *reply;
	s_address address;
	HRESULT result = function_3ad723(&address, session->id);
	if (SUCCEEDED(result))
	{
		dword size = 0x11a;
		result = function_3adbb2(size, 0x100, &c_client::function_3ad8da, event, &task, (void **)&start, &reply);
		if (SUCCEEDED(result))
		{
			result = function_3c1515(16, data_465484, address.address, start, &size, 0, 0, large(0x1a, 0), address.field_0);
			if (SUCCEEDED(result))
			{
				s_match_body *body = (s_match_body *)(start + size);
				body->flags = 0;
				body->version = 1;
				body->title_id = title_id;
				body->id = session->id;
				body->nonce = session->nonce;
				body->seconds = seconds;
				size += 0x1a;
				result = function_3c6669(1, start, size, reply, 0x100, 3, 1000, task->event, &task->request, &address, 0);
				if (SUCCEEDED(result))
				{
					task->datagram_open = 1;
					task->state = 0;
					*out = task;
					task = 0;
				}
			}
		}
		if (task != 0)
			function_3ad75c(task);
	}
	return result;
}

HRESULT c_client::function_3adf1f(const s_session *session, dword count, const void *items, const s_groups *groups, dword data_size, const void *data, dword flags, void *event, s_match_task **out)
{
	if (this == 0)
		return 0x80150005;
	HRESULT result;
	dword head_size;
	s_match_body *body;
	byte *next;
	s_match_task *task = 0;
	dword limit = function_3cf9a6() - 0x100;
	*out = 0;
	long full = 0;
	dword all_flags = 0;
	dword small_flags = 0;
	if (flags & 2)
	{
		all_flags = 0x8000;
		small_flags = 0x8000;
	}
	if (flags & 1)
	{
		all_flags |= 0x4000;
		small_flags |= 0x4000;
	}
	dword size = 0x18;
	dword small_size = 0x18;
	dword part;
	if (groups != 0)
	{
		if (groups->machine_count > 0)
		{
			all_flags |= 0x3000;
			small_flags |= 0x2000;
			size += groups->machine_count * 8 + 1;
		}
		if (groups->group_8 != 0)
		{
			part = function_3ad6ed(groups->group_8);
			size += part;
			all_flags |= 0x800;
			if (!full && part + small_size <= limit)
			{
				small_flags |= 0x800;
				small_size += part;
			}
			else
				full = 1;
		}
		if (groups->group_c != 0)
		{
			part = function_3ad6ed(groups->group_c);
			size += part;
			all_flags |= 0x400;
			if (!full && part + small_size <= limit)
			{
				small_flags |= 0x400;
				small_size += part;
			}
			else
				full = 1;
		}
		if (groups->group_10 != 0)
		{
			part = function_3ad6ed(groups->group_10);
			size += part;
			all_flags |= 0x200;
			if (!full && part + small_size <= limit)
			{
				small_flags |= 0x200;
				small_size += part;
			}
			else
				full = 1;
		}
	}
	dword items_size, unused;
	if (count > 0)
	{
		result = function_3bad83("XOnlineArbitrationReport", count, items, &items_size, &unused);
		if (FAILED(result))
			goto done;
		all_flags |= 0x100;
		part = items_size + 4;
		if (data_size > 0)
		{
			all_flags |= 0x80;
			part += data_size + 4;
		}
		size += part;
		if (!full && part + small_size <= limit)
		{
			small_flags |= all_flags & 0x180;
			small_size += part;
		}
	}
	else
	{
		items_size = 0;
		if (data_size > 0)
		{
			part = data_size + 4;
			size += part;
			all_flags |= 0x80;
			if (!full && part + small_size <= limit)
			{
				small_flags |= 0x80;
				small_size += part;
			}
		}
	}
	s_address address;
	result = function_3ad723(&address, session->id);
	if (FAILED(result))
		goto done;
	byte *start;
	void *reply;
	result = function_3adbb2(size + 0x100, 0x3ac8, &c_client::function_3ad95a, event, &task, (void **)&start, &reply);
	if (FAILED(result))
		goto done;
	task->request.status = 0;
	head_size = 0x100;
	result = function_3c1515(16, data_465488, address.address, start, &head_size, 0, 0, small_size, address.field_0);
	if (FAILED(result))
		goto done;
	body = (s_match_body *)(start + head_size);
	body->version = 1;
	body->flags = (word)all_flags;
	body->title_id = title_id;
	body->id = session->id;
	body->nonce = session->nonce;
	task->small_size = head_size + small_size;
	task->flags = &body->flags;
	task->small_flags = (word)small_flags;
	next = body->data;
	if (groups != 0)
	{
		if (groups->machine_count > 0)
		{
			*next++ = groups->machine_count;
			next = function_3adaea(groups->machine_count, groups->machines, next);
		}
		if (groups->group_8 != 0)
			next = function_3adb18(groups->group_8, next);
		if (groups->group_c != 0)
			next = function_3adb18(groups->group_c, next);
		if (groups->group_10 != 0)
			next = function_3adb18(groups->group_10, next);
	}
	if (count > 0)
	{
		*(dword *)next = items_size;
		next += 4;
		function_3badc9(title_id, count, items, next, items_size);
		next += items_size;
	}
	if (data_size > 0)
	{
		*(dword *)next = data_size;
		next += 4;
		memcpy(next, data, data_size);
	}
	result = function_3ba40f(16, 2, data_465488, reply, 0x3ac8, 0, 0, body, size, 30000, task->event, &task->request, &address, 0);
	if (FAILED(result))
	{
		memset(&task->request, 0, sizeof(task->request));
		*task->flags = task->small_flags;
		result = function_3c6669(2, start, task->small_size, reply, 0x3ac8, 3, 1000, task->event, &task->request, &address, 0);
		if (FAILED(result))
			goto done;
		task->datagram_open = 1;
	}
	else
		task->request_open = 1;
	task->state = 0;
	*out = task;
	task = 0;
done:
	if (task != 0)
		function_3ad75c(task);
	return result;
}
#pragma pack(pop)
