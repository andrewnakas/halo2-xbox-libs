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

struct s_block { dword checksum; word packed_size; word size; byte data[1]; };

struct s_cabinet_file { dword size; dword offset; word folder; word date; word time; word attributes; char name[0x200]; };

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

#pragma pack(push, 1)
struct s_upload_head              // 0x90 bytes, behind the name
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
#pragma pack(pop)

struct s_user { qword id; byte flags; byte guest; byte unknown_0a[0x70 - 0xa]; };

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	dword field_8;
	byte unknown_0c[0x1850 - 0xc];
	dword field_1850;

	HRESULT function_3ab8c8(s_files_task *task, byte kind, dword value, byte *out, dword *size);
	HRESULT function_3ab9f4(s_each *each);
	HRESULT function_3abb72(s_files_task *task);
	HRESULT function_3abc79(s_files_task *task);
	HRESULT function_3abca3(s_files_task *task);
	HRESULT function_3abce5(s_files_task *task);
	HRESULT function_3abd12(s_files_task *task);
	HRESULT function_3abdc0(s_files_task *task);
	HRESULT function_3abf4c(s_files_task *task);
	HRESULT function_3ac002(s_files_task *task);
	HRESULT function_3ac0cd(s_files_task *task);
	HRESULT function_3ac130(s_files_task *task);
	HRESULT function_3ac2d0(s_files_task *task);
	HRESULT function_3ac4a2(s_files_task *task);
	HRESULT function_3ac62b(s_files_task *task);
	HRESULT function_3ac658(s_files_task *task);
	HRESULT function_3ac682(s_files_task *task);
	HRESULT function_3ac7cb(s_files_task *task);
	void function_3ac847(s_files_task *task);
	HRESULT function_3ac879(s_files_task *task, dword title_id, long user, s_file_name *name, const char *directory, dword flags, void *event);
	HRESULT function_3aca10(long kind, dword user, const wchar *name, qword time, const char *directory, dword flags, void *event, void **out);

	s_user *function_3a0f6c();
	HRESULT function_3a38b7(long service, void *);
	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	void function_3b0670(void *task);
	HRESULT function_3b99e0(const char *url, long, long, const byte *body, dword size, s_upload *upload);
	HRESULT function_3ba7b3(dword, dword, dword, dword);
	HRESULT function_3c164b(long service, long, s_upload *upload, int64 size, dword *, dword *);
	void function_3c1f83(void *request);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d7(void *);
	void *function_3c20f9(dword size, dword tag);
	void function_3c210d(void *);
	HRESULT function_3c2195(s_transfer *transfer, long write);
	void function_3c21f5(void *file, void *data, dword size, s_large position, void *event, s_transfer *transfer);
	HRESULT function_3c224d(s_transfer *transfer, dword *size, byte **data);
	HRESULT function_3c6c13(dword, dword, dword, dword, dword, dword, dword);
	HRESULT function_3c6f4d(dword, dword, dword, dword, dword, dword, dword, dword);
	HRESULT function_3c70c5(dword, dword, dword, dword, dword, dword);
	HRESULT function_3c72f2(s_file_name *name);
	HRESULT function_3c737a(long kind);
	HRESULT function_3c7394(long kind, long, long user, const char *name, long, long, long, long, qword *time, long, byte *out, dword *size);
	HRESULT function_3c7761(void *task, void *out);
	HRESULT function_3c7955(long kind, long user, byte *out, dword *size, void *event, void **task);
	HRESULT function_3c79f2(dword, dword, dword, qword, dword, dword, dword);
	HRESULT function_3c817c(void *file, dword size);
	HRESULT function_3c8ab3(const wchar *name, long, long, void *event, void **task);
	HRESULT function_3c95f7(const char *path, long, dword, long, long, s_each *each, void *event, s_find *find);
};

extern c_client *data_48480c;
extern void *data_466d54;
extern files_callback const data_56b0f8[17];

void function_36d1d7();
HRESULT __stdcall function_3c7357(s_file_name *name, dword *size);
void __stdcall function_2d61cb(void *event);
void __stdcall function_2d6f84(s_sha *sha, void *hash);
void __stdcall function_2d6f8a(s_sha *sha, const void *data, dword size);
void __stdcall function_2d6f90(s_sha *sha);
void function_3b9b4f();
void function_3b9b7b();
void function_3b9c7e();
void function_3ba635();

#define LAST_ERROR() HRESULT_FROM_WIN32(GetLastError())

HRESULT __stdcall function_3ab6a6(dword a, dword b, dword c, dword d)
{
	return data_48480c->function_3ba7b3(a, b, c, d);
}

HRESULT __stdcall function_3ab6b1(dword a, dword b, dword c, qword d, dword e, dword f, dword g)
{
	return data_48480c->function_3c79f2(a, b, c, d, e, f, g);
}

HRESULT __stdcall function_3ab6db(dword a, dword b, dword c, dword d, dword e, dword f, dword g)
{
	return data_48480c->function_3c6c13(a, b, c, d, e, f, g);
}

HRESULT __stdcall function_3ab6ea(dword a, dword b, dword c, dword d, dword e, dword f, dword g, dword h)
{
	return data_48480c->function_3c6f4d(a, b, c, d, e, f, g, h);
}

HRESULT __stdcall function_3ab6f9(dword a, dword b, dword c, dword d, dword e, dword f)
{
	return data_48480c->function_3c70c5(a, b, c, d, e, f);
}

HRESULT __stdcall function_3ab708(s_files_task *task, dword offset, const char *name, dword size, word folder, word attributes)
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
	overlapped.offset_high = task->files_position.high;
	overlapped.offset = task->files_position.low;
	dword length = strlen(name) + 0x11;
	if (!WriteFile(task->file, &file, length, &written, &overlapped))
		result = LAST_ERROR();
	else
	{
		function_2d6f8a(&task->files_sha, &file, length);
		task->files_position.value += length;
	}
	return result;
}

HRESULT __stdcall function_3ab7ff(s_files_task *task)
{
	HRESULT result = 0;
	dword size = task->folders[0].offset - task->files_position.low;
	dword written;
	if (size != 0)
	{
		memset(task->output, 0, size);
		s_overlapped overlapped;
		memset(&overlapped, 0, sizeof(overlapped));
		overlapped.offset_high = task->files_position.high;
		overlapped.offset = task->files_position.low;
		if (!WriteFile(task->file, task->output, size, &written, &overlapped))
		{
			result = LAST_ERROR();
			goto done;
		}
		function_2d6f8a(&task->files_sha, task->output, size);
		task->files_position.value += size;
	}
	FlushFileBuffers(task->file);
done:
	return result;
}

HRESULT c_client::function_3ab8c8(s_files_task *task, byte kind, dword value, byte *out, dword *out_size)
{
	dword size = 0;
	HRESULT result = function_3c72f2(&task->name);
	if (SUCCEEDED(result))
	{
		size = task->name.size;
		if (size <= *out_size)
		{
			memcpy(out, task->name.body, size);
			out += task->name.size;
		}
		s_user *users = function_3a0f6c();
		if (users == 0)
			return 0x80150003;
		dword i;
		for (i = 0; i < 4; i++)
			if (memcmp((byte *)task + 0x48, &users[i].id, sizeof(qword)) == 0)
				break;
		if (i == 4)
			return 0x80150003;
		size += sizeof(s_upload_head);
		if (size <= *out_size)
		{
			s_upload_head *head = (s_upload_head *)out;
			head->title_id = task->title_id;
			head->field_4 = field_8;
			head->kind = kind;
			head->field_a = value;
			head->disk_size = task->disk_size;
			head->size = task->cabinet.size;
			head->guest = users[i].guest;
			head->field_8a = 0;
			memcpy(head->hash, task->names, sizeof(head->hash));
			memset(head->unknown_22, 0, sizeof(head->unknown_22));
		}
		if (size > *out_size)
			result = 0x8007007a;
	}
	*out_size = size;
	return result;
}

HRESULT c_client::function_3ab9f4(s_each *each)
{
	s_files_task *task = (s_files_task *)((byte *)each - 0x1424);
	s_find *find = (s_find *)((byte *)each - 0x378);
	byte hash[0x14] = { 0 };
	dword length = find->folder_length + strlen(find->found.name);
	if (length + task->names_offset >= 0x10000)
		return 0x80070044;
	strcpy(task->names + task->names_offset, find->folder);
	strcpy(&task->names[task->names_offset + find->folder_length], find->found.name);
	const char *name = task->names + task->names_offset + strlen(task->directory);
	if (_stricmp(name, "contentmeta.xbx") != 0 && _stricmp(name, "$.$$$") != 0)
	{
		task->unknown_1e4 += find->found.size;
		task->disk_size += (find->found.size + 0x3fff) & ~0x3fff;
		task->packed_size += find->found.size + ((find->found.size + 0x7fff) >> 15) * 8;
		if (!XcsRegisterSignatureWithData(-1, 1, hash, sizeof(hash), name, 0, find->found.size, hash, find->found.size))
			return LAST_ERROR();
		task->names_offset += length + 1;
		task->field_20c += strlen(name) + 1;
		task->file_count++;
	}
	return 0x1500f0;
}

HRESULT c_client::function_3abb72(s_files_task *task)
{
	HRESULT result = function_3b065b(&task->find);
	if (result != 0 && SUCCEEDED(result))
	{
		if (task->file_count == 0)
			result = 0x8015c004;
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
					task->disk_size += (information.size + 0x3fff) & ~0x3fff;
					if (task->packed_size > *(dword *)((byte *)task + task->name_length + 0x6a))
					{
						result = 0x8015c003;
						goto done;
					}
					task->step = 1;
					result = 0;
				}
				else
				{
					result = LAST_ERROR();
					if (SUCCEEDED(result))
						result = 0x80004005;
				}
			}
			else
			{
				result = LAST_ERROR();
				if (SUCCEEDED(result))
					result = 0x80004005;
			}
			function_36d1d7();
			DeleteFileA(task->path);
		}
	}
done:
	return result;
}

HRESULT c_client::function_3abc79(s_files_task *task)
{
	HRESULT result = 0;
	if (task->name.field_4 != 0)
	{
		result = function_3b065b((void *)task->name.field_4);
		if (result == 0 || FAILED(result))
			goto done;
		result = 0;
	}
	task->step = 2;
done:
	return result;
}

HRESULT c_client::function_3abca3(s_files_task *task)
{
	HRESULT result = function_3b065b(task->name_task);
	if (result != 0 && SUCCEEDED(result))
	{
		result = function_3c7761(task->name_task, task->upload.unknown_30);
		if (SUCCEEDED(result))
		{
			task->step = 3;
			result = 0;
		}
	}
	return result;
}

HRESULT c_client::function_3abce5(s_files_task *task)
{
	HRESULT result = 0;
	if (task->rights_task != 0)
	{
		result = function_3b065b(task->rights_task);
		if (result == 0 || FAILED(result))
			goto done;
		result = 0;
	}
	task->step = 4;
done:
	return result;
}

HRESULT c_client::function_3abd12(s_files_task *task)
{
	HRESULT result = 0;
	strcpy(task->path, task->directory);
	strcat(task->path, "contentmeta.xbx");
	if (XcsCreateSignatureFile(task->path, task->directory) && XcsSetSignatureFileInformationEx(task->title_id, 0, 0, 0, 0x80000000, task->path, 0))
		task->step = 6;
	else
		result = LAST_ERROR();
	return result;
}

HRESULT c_client::function_3abdc0(s_files_task *task)
{
	dword size;
	byte *data;
	HRESULT result = function_3b065b(&task->read);
	if (result == 0 || FAILED(result))
		goto done;
	result = function_3c224d(&task->read, &size, &data);
	if (FAILED(result))
		goto done;
	function_2d6f8a(&task->file_sha, data, size);
	task->folder_size += size;
	s_block *block = (s_block *)&task->output[task->used];
	block->checksum = 0;
	block->size = (word)size;
	block->packed_size = (word)size;
	memcpy(block->data, data, size);
	task->done.value += size;
	size += 8;
	task->folders[task->folder].block_count++;
	function_2d6f8a(&task->folder_sha, block, size);
	task->used += size;
	function_3c21f5(task->write.file, task->output, task->used & ~0x1ff, task->position, task->event, &task->write);
	result = function_3c2195(&task->write, 0);
	if (SUCCEEDED(result))
	{
		if (task->done.value < task->file_size)
		{
			function_3c21f5(task->read.file, task->input, 0x8000, task->done, task->event, &task->read);
			result = function_3c2195(&task->read, 1);
			if (FAILED(result))
				goto done;
		}
		task->flags |= 0x80000000;
		task->step = 8;
		result = 0;
	}
done:
	return result;
}

HRESULT c_client::function_3abf4c(s_files_task *task)
{
	dword size;
	byte *data;
	HRESULT result = function_3b065b(&task->write);
	if (result != 0 && SUCCEEDED(result))
	{
		result = function_3c224d(&task->write, &size, &data);
		if (SUCCEEDED(result))
		{
			task->used -= size;
			memmove(task->output, task->output + size, task->used);
			task->position.value += size;
			task->packed_size += size;
			task->total += size;
			if (task->done.value >= task->file_size)
				task->step = 9;
			else
				task->step = 7;
			result = 0;
		}
	}
	return result;
}

HRESULT c_client::function_3ac002(s_files_task *task)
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
		task->step = 6;
	}
	return result;
}

HRESULT c_client::function_3ac0cd(s_files_task *task)
{
	dword size;
	byte *data;
	HRESULT result = function_3b065b(&task->write);
	if (result != 0 && SUCCEEDED(result))
	{
		result = function_3c224d(&task->write, &size, &data);
		if (SUCCEEDED(result))
		{
			task->position.value += task->used;
			task->packed_size += task->used;
			task->total += task->used;
			task->step = 11;
			result = 0;
		}
	}
	return result;
}

HRESULT c_client::function_3ac130(s_files_task *task)
{
	HRESULT result;
	void *file = (void *)-1;
	int64 size;
	dword from, to, count;
	if (!DuplicateHandle(0, data_466d54, 0, &file, 0, 0, 2))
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
		if (!WriteFile(task->file, block, count, &count, &overlapped))
		{
			result = LAST_ERROR();
			goto done;
		}
		to += count;
	}
	while (from < size);
	function_2d6f84(&task->folder_sha, task->folders[0].hash);
	memset(task->folders[0].unknown_1c, 0, sizeof(task->folders[0].unknown_1c));
	task->step = 12;
	result = 0;
done:
close:
	if (file != (void *)-1)
		CloseHandle(file);
	return result;
}

HRESULT c_client::function_3ac2d0(s_files_task *task)
{
	task->cabinet.size = task->packed_size;
	HRESULT result = function_3ab7ff(task);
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
	if (!SetFilePointerEx(task->file, position, &position, 0))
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
	if (!WriteFile(task->file, task->output, 0x180, &count, 0))
		return LAST_ERROR();
	if (!WriteFile(task->file, task->folders, task->folder_count * sizeof(s_folder), &count, 0))
		return LAST_ERROR();
	CloseHandle(task->file);
	task->file = (void *)-1;
	result = function_3c817c(task->write.file, task->packed_size);
	if (SUCCEEDED(result))
	{
		task->total += task->folders[1].offset;
		task->step = 13;
	}
	return result;
}

HRESULT c_client::function_3ac4a2(s_files_task *task)
{
	s_upload *upload = &task->upload;
	upload->buffer = task->output;
	upload->buffer_size = sizeof(task->output);
	function_3b064a(upload);
	upload->task.event = task->event;
	upload->task.state = 0;
	upload->field_10 = 0;
	upload->flags = 0;
	upload->file = task->write.file;
	upload->size = (long)task->cabinet.size;
	upload->sent = 0;
	upload->timeout = 60000;
	upload->field_24 = 0;
	HRESULT result = function_3c164b(15, 0, upload, upload->size, &upload->field_28, &upload->field_2c);
	if (SUCCEEDED(result))
	{
		upload->flags |= 0x10000;
		if (upload->field_28 > 60000)
			upload->field_28 = 60000;
		function_3b064a(&upload->wait);
		upload->wait.run = function_3b9c7e;
		upload->wait.event = task->event;
		upload->wait.field_c = 0;
		s_stream *stream = &upload->stream;
		stream->read = function_3b9b4f;
		stream->rewind = function_3b9b7b;
		stream->close = function_3ba635;
		stream->field_c = 0;
		stream->field_10 = 0;
		stream->task = &upload->wait;
		stream->field_18 = 0;
		dword size = sizeof(task->input);
		result = function_3ab8c8(task, 0, 0, task->input, &size);
		if (SUCCEEDED(result))
		{
			if (task->name.kind == 3)
			{
				dword left = sizeof(task->input) - size;
				result = function_3c7955(3, task->user, task->input + size, &left, task->event, &task->rights_task);
				if (FAILED(result))
					return result;
				size += left;
			}
			result = function_3b99e0("/stfd/writefile.ashx", 0, 0, task->input, size, upload);
			if (SUCCEEDED(result))
			{
				task->flags |= 0x80000000;
				task->step = 14;
			}
		}
	}
	return result;
}

HRESULT c_client::function_3ac62b(s_files_task *task)
{
	HRESULT result = function_3b065b(&task->upload);
	if (result != 0)
	{
		if (SUCCEEDED(result))
		{
			task->step = 15;
			result = 0;
		}
	}
	else
		task->flags |= 0x80000000;
	return result;
}

HRESULT c_client::function_3ac658(s_files_task *task)
{
	HRESULT result = 0;
	if (task->name.field_8 != 0)
	{
		result = function_3b065b((void *)task->name.field_8);
		if (result == 0 || FAILED(result))
			goto done;
		result = 0;
	}
	task->step = 16;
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

HRESULT c_client::function_3ac682(s_files_task *task)
{
	function_3c1f83(&task->upload);
	function_36d1d7();
	close_file(&task->read.file);
	close_file(&task->write.file);
	close_file(&task->file);
	strcpy(task->path, task->directory);
	strcat(task->path, "contentmeta.xbx");
	DeleteFileA(task->path);
	strcpy(task->path, task->directory);
	strcat(task->path, "$.$$$");
	DeleteFileA(task->path);
	if (task->name.field_4 != 0)
	{
		function_3b0670((void *)task->name.field_4);
		task->name.field_4 = 0;
	}
	if (task->name.field_8 != 0)
	{
		function_3b0670((void *)task->name.field_8);
		task->name.field_8 = 0;
	}
	if (task->name_task != 0)
	{
		function_3b0670(task->name_task);
		task->name_task = 0;
	}
	if (task->rights_task != 0)
	{
		function_3b0670(task->rights_task);
		task->rights_task = 0;
	}
	task->step = 17;
	return 0;
}

HRESULT c_client::function_3ac7cb(s_files_task *task)
{
	HRESULT result;
	if (task->step < 17)
		result = (this->*data_56b0f8[task->step])(task);
	else if (task->step != 17)
		result = 0x80004005;
	if (FAILED(result))
	{
		function_3ac682(task);
		task->result = result;
		task->step = 17;
	}
	if (task->event != 0 && !(task->flags & 0x80000000))
		function_2d61cb(task->event);
	else
		task->flags &= ~0x80000000;
	if (task->step == 17)
	{
		result = task->result;
		if (SUCCEEDED(result))
			result = 0x1500f0;
	}
	return result;
}

void c_client::function_3ac847(s_files_task *task)
{
	function_3ac682(task);
	task->state = 5;
	if (task->upload.pooled)
		function_3c210d(task);
	else
		function_3c20d7(task);
}

HRESULT c_client::function_3ac879(s_files_task *task, dword title_id, long user, s_file_name *name, const char *directory, dword flags, void *event)
{
	HRESULT result;
	byte service[0xc];
	dword size;
	dword length = strlen(directory);
	memset(task, 0, 0x21f58);
	function_3b064a(task);
	task->step = 0;
	task->file = (void *)-1;
	task->event = event;
	task->title_id = title_id;
	task->user = user;
	task->flags = flags;
	task->run = &c_client::function_3ac7cb;
	task->cleanup = &c_client::function_3ac847;
	task->state = 1;
	result = function_3a38b7(15, service);
	if (SUCCEEDED(result))
	{
		if (FAILED(function_3c737a(name->kind)))
			result = 0x8015c009;
		else
		{
			result = function_3c7357(name, &size);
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
				if (name->field_4 != 0)
				{
					if (name->data == 0 || name->field_4 < name->data || name->field_4 >= name->data + name->data_size)
					{
						result = 0x8015c005;
						goto done;
					}
					task->name.field_4 = task->name.data + (name->field_4 - name->data);
				}
				if (name->field_8 != 0)
				{
					if (name->data == 0)
						result = 0x8015c005;
					else if (name->field_8 < name->data || name->field_8 >= name->data + name->data_size)
					{
						result = 0x8015c005;
						goto done;
					}
					else
						task->name.field_8 = task->name.data + (name->field_8 - name->data);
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

HRESULT c_client::function_3aca10(long kind, dword user, const wchar *name, qword time, const char *directory, dword flags, void *event, void **out)
{
	if (this == 0)
		return 0x80150005;
	s_user *users = function_3a0f6c();
	if (users == 0 || users[user].id == 0)
		return 0x80150003;
	if (user >= 4)
		return 0x80151006;
	HRESULT result;
	long pooled = (flags >> 30) & 1;
	dword size = 0x2210c;
	if (kind == 3)
		size = 0x22160;
	s_files_task *task = (s_files_task *)(pooled ? function_3c20f9(size, 0x20ac) : function_3c20a0(size, 0x20ac));
	if (task == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	task->upload.pooled = pooled;
	char text[0x100];
	size = WideCharToMultiByte(0, 0, name, wcslen(name) + 1, text, sizeof(text), 0, 0);
	if (size == 0)
	{
		result = 0x8015c008;
		goto failed;
	}
	s_file_name *file = (s_file_name *)task->extra;
	file->size = 0x198;
	result = function_3c7394(kind, 1, user, text, 0, 0, 0, 0, &time, 0, file->body, &file->size);
	if (FAILED(result))
		goto failed;
	file->size -= sizeof(s_upload_head);
	file->kind = kind;
	file->field_4 = 0;
	file->field_8 = 0;
	file->data_size = 0;
	file->data = 0;
	file->owner = 0;
	result = function_3ac879(task, field_1850, user, file, directory, flags, event);
	if (FAILED(result))
		goto failed;
	task->upload.pooled = pooled;
	function_3b064a(&task->each);
	task->each.event = event;
	task->each.run = &c_client::function_3ab9f4;
	task->each.cleanup = 0;
	strcpy(task->path, task->directory);
	result = function_3c95f7(task->path, 0, 0x200, 0, 0, &task->each, event, &task->find);
	if (FAILED(result))
		goto failed;
	result = function_3c8ab3(name, 0, 1, event, &task->name_task);
	if (FAILED(result))
		goto failed;
	size = sizeof(task->input);
	result = function_3c7955(kind, user, task->input, &size, event, &task->rights_task);
	if (FAILED(result))
		goto failed;
	char path[0x200];
	strcpy(path, directory);
	strcat(path, "\\contentmeta.xbx");
	if (XcsCreateSignatureFile(path, directory) && XcsSetSignatureFileInformationEx(field_1850, 0, 0, 0, 0x80000000, path, 0))
	{
		*out = task;
		goto done;
	}
	result = LAST_ERROR();
failed:
	if (task->name_task != 0)
		function_3b0670(task->name_task);
	if (pooled)
		function_3c210d(task);
	else
		function_3c20d7(task);
done:
	return result;
}
#pragma pack(pop)
