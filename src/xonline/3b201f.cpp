// Online library: the installer of downloaded packages. A package is a cabinet that arrives over a transfer or stands on the
// disk; one function per state of the installer. Behind it: the list of recently used ids and the packing of
// statistics requests and answers.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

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
	byte digest[0x1c];            // 0x44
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
	dword field_c;                // 0xc: these four name the folder of the package
	dword field_10;
	dword field_14;
	dword field_18;
	char url[0x200];              // 0x1c
	byte key[16];                 // 0x21c
	byte unknown_22c[0x350 - 0x22c];
	long state;                   // 0x350
	dword size;                   // 0x354
	dword position;               // 0x358
	dword block;                  // 0x35c
	dword flags;                  // 0x360
	dword folder_id;              // 0x364
	dword field_368[4];
	s_cabinet head;               // 0x378
	dword folder;                 // 0x3d8
	dword folder_position;        // 0x3dc
	s_cabinet_file *entry;        // 0x3e0
	const char *entry_name;       // 0x3e4
	void *entry_data;             // 0x3e8
	dword allocated;              // 0x3ec
	dword checksum;               // 0x3f0
	word packed_size;             // 0x3f4
	word unpacked_size;           // 0x3f6
	dword left;                   // 0x3f8
	byte unknown_3fc[0x59c - 0x3fc];
	s_transfer file;              // 0x59c
	s_transfer copy;              // 0x5d0
	byte unknown_604[0x628 - 0x604];
	byte files[0x102c - 0x628];   // 0x628
	s_transfer target;            // 0x102c
	byte unknown_1060[8];
	s_cabinet_folder folders[100];   // 0x1068
	byte input[0x10000];          // 0x1e78
	char path[0x200];             // 0x11e78
	byte unpacker[0x7994];        // 0x12078
	byte output[0x8200];          // 0x19a0c
	byte unpacker_memory[0x8108]; // 0x21c0c
	dword field_29d14;
	dword field_29d18;
	dword next_state;             // 0x29d1c
	void *field_29d20;
	byte unknown_29d24[0xc];
};

struct s_install                  // 0x29fc0 bytes: the transfer that brings the package, with the package
{
	void *run;
	void *cleanup;
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword field_10;
	byte unknown_14[0x1c - 0x14];
	dword field_1c;
	dword time;                   // 0x20
	dword field_24;
	dword field_28;
	byte unknown_2c[4];
	dword service;                // 0x30
	dword port;                   // 0x34
	byte unknown_38[0xa8 - 0x38];
	dword used;                   // 0xa8
	byte *field_ac;
	byte *data;                   // 0xb0
	dword data_size;              // 0xb4
	byte unknown_b8[0xd0 - 0xb8];
	qword total;                  // 0xd0
	qword field_d8;
	qword field_e0;
	byte unknown_e8[8];
	dword received;               // 0xf0
	byte unknown_f4[0x104 - 0xf4];
	install_callback callbacks[6];   // 0x104
	void *callback_data[3];       // 0x11c
	byte unknown_128[0x290 - 0x128];
	s_package package;            // 0x290
};

struct s_statistic                // 0x10 bytes
{
	dword id;                     // bits 20-23: its type
	dword wanted;
	union
	{
		qword value;
		struct { const wchar *text; dword size; };
	};
};

struct s_column { dword type; dword size; };

struct s_answer_row               // the row of a view: offsets of the values
{
	byte unknown_00[0x50];
	dword count;                  // 0x50
	dword offsets[1];             // 0x54
};

struct s_answer
{
	byte unknown_00[0x14];
	dword field_14;
	dword field_18;
	dword field_1c[4];
	byte *data;                   // 0x2c
	dword status;                 // 0x30
	dword row_count;              // 0x34
	dword total;                  // 0x38
	byte **rows;                  // 0x3c
	byte *body;                   // 0x40
};

struct c_client
{
	byte unknown_0000[0x13a0];
	long installs;                // 0x13a0
	byte unknown_13a4[0x1b7c - 0x13a4];
	qword recent_ids[4];        // 0x1b7c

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
	HRESULT function_3b2e89(s_install *task, dword a, dword b, dword c, dword d, dword e, dword flags, dword f, dword g, dword h, void *event);
	HRESULT function_3b303d(qword id, long add);
	HRESULT function_3b30b6(qword id);
	HRESULT function_3b314c(s_answer *answer, qword *out, xuid_t *);
	HRESULT function_3b317e(s_answer *answer, byte ***rows, dword *count);
	HRESULT function_3b31f8(s_answer_row *row, long, const s_column *columns, byte *out);
	HRESULT function_3b32f9(dword rows, dword count, const s_column *columns);
	dword function_3b3356(long wanted_only, dword count, const s_statistic *statistics);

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
	__forceinline HRESULT copy_file(const char *path, dword size, void *buffer, dword buffer_size, void *event, s_transfer *transfer)
	{
		return function_3c91f1(1, path, size, buffer_size, buffer, 0, 0, 0, event, transfer);
	}
	__forceinline HRESULT make_folder(const char *path, dword size, void *event, s_transfer *transfer)
	{
		return function_3c91f1(0, path, size, 0, 0, 1, 0, 0, event, transfer);
	}
	__forceinline HRESULT unpack_first(s_package *package, dword size)
	{
		return function_3c9b5b(package->file.file, package->head.files_offset, package->head.file_count, package->flags & 0x1000000 ? 4 : 0,
			package->key, 0x10, size, package->output, 0x8200, package->head.digest, package->event, package->files);
	}
	void function_3c991f(void *memory, dword size, void *unpacker);
	HRESULT function_3c9b5b(void *file, dword offset, word count, dword flags, const byte *key, dword key_size, dword size, void *buffer, dword buffer_size, const byte *digest, void *event, void *files);
	HRESULT function_3c9c9e(void *files, dword *, s_cabinet_file **entry, const char **name, void **data);
};

dword __stdcall function_3314b0();
HRESULT __stdcall function_3c7d1d(dword, dword, dword, dword folder, dword, dword *size, char *path);
HRESULT __stdcall function_3c7ef2(dword, dword, dword, dword folder, const char *name, dword, dword *size, char *path);

extern install_callback const data_56b508[19];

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
		dword needed = 0xf90;
		if (task->total < needed)
			needed = (dword)task->total;
		if (task->received < needed)
		return 0x1500f0;
		result = function_3b1f63(task, task->data);
		if (FAILED(result))
			return result;
		if ((dword)task->total != package->head.size)
		return 0x8007000d;
		result = function_3b132b(task, task->data + 0x180);
		if (FAILED(result))
			return result;
		if (package->size > task->total)
		return 0x8007000d;
		*(dword *)(task->data + 0x7c) = 0;
		result = function_3c817c(package->file.file, (package->size + 0x1ff) & ~0x1ff);
		if (FAILED(result))
			return result;
	}
	if (package->flags & 2)
	{
		s_transfer *file = &package->file;
		result = function_3b065b(file);
		if (result != 0)
		{
			package->flags &= ~2;
			if (FAILED(result))
				return result;
			result = function_3c224d(file, &size, 0);
			if (FAILED(result))
				return result;
			task->received -= package->block;
			memmove(task->data, task->data + package->block, task->received);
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
				package->state = 15;
				if (task->received != 0)
					return 0;
			}
			return 0x1500f0;
		}
	}
	if (!(package->flags & 2))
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
		function_3c21f5(file->file, task->data, bytes, at_position(package->position), package->event, file);
		result = function_3c2195(file, 0);
		if (FAILED(result))
			return result;
		package->flags |= 2;
	}
	return 0;
}

HRESULT c_client::function_3b22c5(s_install *task)
{
	s_package *package = &task->package;
	HRESULT result;
	s_large present;
	if (!(package->entry->attributes & 0x8000))
	{
		if (package->file.file != (void *)-1)
		{
			CloseHandle(package->file.file);
			package->file.file = (void *)-1;
		}
		dword version = package->field_18;
		dword size = 0x200;
		result = function_3c7ef2(package->field_c, package->field_10, package->field_14, package->folder_id, package->entry_name, version, &size, package->path);
		if (FAILED(result))
			return result;
		package->file.file = CreateFileA(package->path, 0xc0000000, 1, 0, 4, 0x68000080, 0);
		if (package->file.file == (void *)-1)
		{
			dword error = GetLastError();
			if (error == 3)
			{
				result = make_folder(package->path, size, package->event, &package->copy);
				if (FAILED(result))
					return result;
				package->state = 14;
				return 0;
			}
			return HRESULT_FROM_WIN32(error);
		}
	}
	else if (package->file.file == (void *)-1)
		return 0x80004005;
	if (!GetFileSizeEx(package->file.file, &present))
		return HRESULT_FROM_WIN32(GetLastError());
	dword wanted = (package->size + 0x1ff) & ~0x1ff;
	if (present.value < wanted && wanted - present.low > 0x200000)
		wanted = ((present.low + 0x1ff) & ~0x1ff) + 0x200000;
	result = function_3c817c(package->file.file, wanted);
	if (FAILED(result))
		return result;
	package->allocated = wanted;
	package->state = 10;
	return 0;
}

HRESULT c_client::function_3b2460(s_install *task)
{
	s_package *package = &task->package;
	s_transfer *file = &package->file;
	HRESULT result;
	if (package->flags & 2)
	{
		dword written;
		result = function_3b065b(file);
		if (result == 0)
			return 0;
		package->flags &= ~2;
		if (FAILED(result))
			return result;
		result = function_3c224d(file, &written, 0);
		if (FAILED(result))
			return result;
		package->left -= package->block;
		package->folder_position += package->block;
		package->unpacked_size = (word)package->left;
		memmove(package->output, package->output + package->block, package->left);
		package->block = package->left;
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
		package->state = 10;
		return 0;
	}
	dword bytes = package->left;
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
		if (wanted - package->allocated > 0x200000)
			wanted = package->allocated + 0x200000;
		result = function_3c817c(package->file.file, wanted);
		if (FAILED(result))
			return result;
		package->allocated = wanted;
	}
	function_3c21f5(file->file, package->output, bytes, at_position(package->position), package->event, file);
	result = function_3c2195(file, 0);
	if (FAILED(result))
		return result;
	package->flags |= 2;
	return 0;
}

HRESULT c_client::function_3b260d(s_install *task)
{
	s_package *package = &task->package;
	HRESULT result = function_3b065b(&package->copy);
	if (result == 0 || FAILED(result))
		return result;
	{
		dword size = 0x200;
		result = function_3c7ef2(package->field_c, package->field_10, package->field_14, package->folder_id, "cache.xcd", package->field_18, &size, package->path);
		if (SUCCEEDED(result))
		{
			result = make_folder(package->path, size, package->event, &package->copy);
			if (SUCCEEDED(result))
			{
				package->next_state = 8;
				package->state = 4;
			}
		}
	}
	return result;
}

HRESULT c_client::function_3b26ac(s_install *task)
{
	s_package *package = &task->package;
	HRESULT result = function_3b065b(&package->copy);
	if (result == 0 || FAILED(result))
		goto done;
	result = 0;
	package->file.file = CreateFileA(package->path, 0xc0000000, 1, 0, 2, 0x60000080, 0);
	if (package->file.file == (void *)-1)
	{
		result = HRESULT_FROM_WIN32(GetLastError());
		goto done;
	}
	package->next_state = 8;
	package->state = 7;
done:
	return result;
}

HRESULT c_client::function_3b2731(s_install *task)
{
	s_package *package = &task->package;
	s_transfer *file = &package->file;
	dword size = 0x200;
	s_large present;
	HRESULT result = function_3c7ef2(package->field_c, package->field_10, package->field_14, package->folder_id, "cache.xcd",
		package->field_18, &size, package->path);
	if (FAILED(result))
		goto done;
	if (!(package->flags & 0x8000000))
	{
		if (file->file != 0 && file->file != (void *)-1)
			goto next;
		file->file = CreateFileA(package->path, 0xc0000000, 1, 0, 3, 0x68000080, 0);
		if (file->file != (void *)-1)
		{
			if (GetFileSizeEx(file->file, &present))
			{
				if (present.low > 0x180)
				{
					package->size = 0xf90;
					if (present.low < 0xf90)
						package->size = present.low;
					function_3c21f5(file->file, package->output, (package->size + 0x1ff) & ~0x1ff, at_position(0), package->event, file);
					result = function_3c2195(file, 1);
					if (FAILED(result))
						goto done;
					package->flags |= 0x40000000;
					package->state = 2;
				}
				goto next;
			}
		}
		else
		{
			dword error = GetLastError();
			if ((error == 2 || error == 3) && !(package->flags & 0x10000000))
			{
				package->state = 6;
				goto done;
			}
		}
	}
	package->flags &= ~0x40000000;
	result = 0;
next:
	if (!(package->flags & 0x40000000))
	{
		if (file->file != (void *)-1)
		{
			CloseHandle(file->file);
			file->file = (void *)-1;
		}
		if (!(package->flags & 0x1000000))
		{
			task->used = task->data_size;
			task->field_ac = task->data;
			result = function_3c133c(task->service, package->url, task->port, task->data, &task->used, 0, 0, 0, 0, 0);
			if (FAILED(result))
				goto done;
			size = 0x200;
			result = function_3c7d1d(package->field_c, package->field_10, package->field_14, package->folder_id,
				package->field_18, &size, package->path);
			if (FAILED(result))
				goto done;
			result = copy_file(package->path, size, package->output, 0x200, package->event, &package->copy);
			if (FAILED(result))
				goto done;
			package->state = 3;
		}
		else
		{
			size = 0x200;
			result = function_3c7ef2(package->field_c, package->field_10, package->field_14, package->folder_id, "cache.xcd",
				package->field_18, &size, package->path);
			if (FAILED(result))
				goto done;
			result = make_folder(package->path, size, package->event, &package->copy);
			if (FAILED(result))
				goto done;
			package->next_state = 8;
			package->state = 4;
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
	result = function_3b132b(task, data + 0x180);
	if (FAILED(result))
		goto failed;
	folder = *(dword *)(data + 0x7c);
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
	task->used = task->data_size;
	task->field_ac = task->data;
	result = function_3c133c(task->service, package->url, task->port, task->data, &task->used, 0, 0, &time, at_position(package->folders[folder].offset).value, 0);
	if (FAILED(result))
		goto failed;
	package->state = 15;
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
	if (result == 0x3e5)
		return 0;
	if (result == 0x103)
		goto failed;
	if (package->entry->folder != package->folder)
		return 0;
	package->size = package->entry->size;
	package->position = 0;
	if (package->entry->attributes & 0x8000)
	{
		dword offset = package->entry->time << 16 | package->entry->date;
		dword size = 0x200;
		if (FAILED(function_3c7ef2(package->field_c, package->field_10, package->field_14, package->folder_id, package->entry_name, package->field_18, &size, package->path)))
			goto failed;
		package->file.file = CreateFileA(package->path, 0xc0000000, 1, 0, 3, 0x68000080, 0);
		if (package->file.file == (void *)-1)
			goto failed;
		if (SetFilePointer(package->file.file, offset, 0, 0) == -1)
			goto failed;
		package->size += offset;
		package->position += offset;
	}
	package->next_state = 11;
	package->state = 7;
	return 0;
failed:
	function_3b148c(package);
	return 0;
}

HRESULT c_client::function_3b2cbb(s_install *task)
{
	s_package *package = &task->package;
	HRESULT result;
	s_transfer *target = &package->target;
	byte *data = (byte *)package->path;
	dword size;
	if (package->flags & 1)
	{
		result = function_3b065b(target);
		if (result == 0)
			return 0;
		package->flags &= ~1;
		if (FAILED(result))
			return result;
		result = function_3c224d(target, &size, &data);
		if (FAILED(result))
			return result;
		if (size != 0x200)
			return 0x8007000d;
		*(dword *)(data + 0x7c) = package->folder;
		function_3c21f5(target->file, data, 0x200, at_position(0), package->event, target);
		result = function_3c2195(target, 0);
		if (FAILED(result))
			return result;
		package->flags |= 2;
	}
	else if (package->flags & 2)
	{
		result = function_3b065b(target);
		if (result == 0)
			return 0;
		package->flags &= ~2;
		if (FAILED(result))
			return result;
		result = function_3c224d(target, &size, &data);
		if (FAILED(result))
			return result;
		if (package->flags & 0x20000000)
		{
			package->state = 10;
			package->flags &= ~0x20000000;
		}
		else
			package->state = 11;
	}
	else
	{
		function_3c21f5(target->file, data, 0x200, at_position(0), package->event, target);
		result = function_3c2195(target, 1);
		if (FAILED(result))
			return result;
		package->flags |= 1;
	}
	return 0;
}

HRESULT c_client::function_3b2e12(s_package *package)
{
	HRESULT result = 0;
	s_install *task = (s_install *)((byte *)package - 0x290);
	long state = task->package.state;
	if (task->package.state < 19)
		result = (this->*data_56b508[state])(task);
	else if (task->package.state != 19)
		result = 0x80004005;
	if (FAILED(result))
	{
		function_3b1f84(task);
		task->result = result;
		task->package.state = 19;
	}
	if (task->package.state == 19)
	{
		result = task->result;
		if (SUCCEEDED(result))
			result = 0x1500f0;
	}
	if (state != task->package.state)
		task->time = function_3314b0();
	return result;
}

HRESULT c_client::function_3b2e89(s_install *task, dword a, dword b, dword c, dword d, dword e, dword flags, dword f, dword g, dword h, void *event)
{
	HRESULT result;
	memset(task, 0, sizeof(s_install));
	s_package *package = &task->package;
	function_3b064a(task);
	task->event = event;
	task->data = package->input;
	task->data_size = sizeof(package->input);
	task->result = 0;
	task->field_1c = f;
	task->field_e0 = 0;
	task->field_d8 = 0;
	task->total = 0;
	task->field_28 = 0;
	task->field_24 = a;
	result = function_3c1d7f(task, &event);
	if (FAILED(result))
	{
		function_3b1f84(task);
		goto done;
	}
	function_3b064a(package);
	package->event = event;
	package->field_c = b;
	package->field_10 = c;
	package->field_14 = d;
	package->field_18 = e;
	package->run = &c_client::function_3b2e12;
	package->state = 0;
	package->next_state = 19;
	package->field_368[0] = 0;
	package->field_368[1] = 0;
	package->field_368[2] = 0;
	package->field_368[3] = 0;
	package->flags = flags;
	package->field_29d14 = g;
	package->field_29d18 = h;
	if (flags & 0x8000000)
		package->state = 1;
	task->callbacks[0] = &c_client::function_3b14d3;
	task->callbacks[1] = &c_client::function_3b1657;
	task->callbacks[2] = &c_client::function_3b177c;
	task->callbacks[3] = &c_client::function_3b1790;
	task->callbacks[4] = 0;
	task->callbacks[5] = (install_callback)&c_client::function_3b201f;
	task->callback_data[0] = package;
	task->callback_data[1] = package;
	task->callback_data[2] = package;
	function_3c991f(package->unpacker_memory, 0x8000, package->unpacker);
	if (!(package->flags & 0x2000000))
	{
		increment(&installs);
		package->flags |= 0x2000000;
	}
done:
	return result;
}

HRESULT c_client::function_3b303d(qword id, long add)
{
	for (dword i = 0; i < 4; i++)
	{
		if (recent_ids[i] != 0 && memcmp(&id, &recent_ids[i], sizeof(id)) == 0)
		{
			memmove(&recent_ids[1], recent_ids, i * sizeof(id));
			recent_ids[0] = id;
			return 0;
		}
	}
	if (!add)
		return 0x80155100;
	memmove(&recent_ids[1], recent_ids, 3 * sizeof(id));
	recent_ids[0] = id;
	return 0;
}

HRESULT c_client::function_3b30b6(qword id)
{
	byte none[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	for (dword i = 0; i < 4; i++)
	{
		if (recent_ids[i] != 0 && memcmp(&id, &recent_ids[i], sizeof(id)) == 0)
		{
			memmove(&recent_ids[i], &recent_ids[i + 1], (3 - i) * sizeof(id));
			recent_ids[3] = *(qword *)none;
			return 0;
		}
	}
	return 0x80155100;
}

HRESULT c_client::function_3b314c(s_answer *answer, qword *out, xuid_t *user)
{
	if (this == 0)
		return 0x80150005;
	((dword *)out)[0] = answer->field_14;
	((dword *)out)[1] = answer->field_18;
	struct s_four { dword a[4]; };
	*(s_four *)user = *(s_four *)answer->field_1c;
	return 0;
}

HRESULT c_client::function_3b317e(s_answer *answer, byte ***rows, dword *count)
{
	if (this == 0)
		return 0x80150005;
	HRESULT result = 0;
	*count = 0;
	if (answer->status != 200)
		result = 0x8015511e;
	else
	{
		byte *body = answer->body;
		byte *row = body + 12;
		byte *end = answer->data + (dword)body;
		for (dword i = 0; i < answer->row_count; i++)
		{
			if (row + 0x54 > end)
				break;
			byte *next = row + *(dword *)row;
			if (next <= end)
			{
				answer->rows[i] = row;
				(*count)++;
			}
			row = next;
		}
		*rows = answer->rows;
		answer->total = *count;
	}
	return result;
}

HRESULT c_client::function_3b31f8(s_answer_row *row, long, const s_column *columns, byte *out)
{
	if (this == 0)
		return 0x80150005;
	byte *to = out;
	for (dword i = 0; i < row->count; i++)
	{
		const byte *value = (byte *)row + row->offsets[i];
		switch (*(dword *)value)
		{
		case 0:
			((dword *)to)[0] = *(dword *)(value + 4);
			((dword *)to)[1] = *(dword *)(value + 8);
			to += 8;
			break;
		case 0x100000:
		{
			const char *text = (const char *)value + 6;
			MultiByteToWideChar(65001, 0, text, *(word *)(value + 4), (wchar *)to, MultiByteToWideChar(65001, 0, text, *(word *)(value + 4), 0, 0));
			to += columns[i].size;
			break;
		}
		case 0x200000:
			*(word *)to = *(word *)(value + 4);
			to += 2;
			memcpy(to, value + 6, *(word *)(value + 4));
			to += columns[i].size;
			break;
		case 0xf00000:
			if (columns[i].type == 0x200000)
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
		return 0x80150005;
	dword size = 0x54;
	for (dword i = 0; i < count; i++)
	{
		size += 8;
		switch (columns[i].type)
		{
		case 0:
			size += 8;
			break;
		case 0x100000:
			size += columns[i].size * 2 + 2;
			break;
		case 0x200000:
			size += columns[i].size + 2;
			break;
		}
	}
	return size * rows + 0x5c;
}

dword c_client::function_3b3356(long wanted_only, dword count, const s_statistic *statistics)
{
	dword size = 0;
	for (dword i = 0; i < count; i++)
	{
		if (wanted_only && !statistics[i].wanted)
			continue;
		size += 8;
		switch (statistics[i].id & 0xf00000)
		{
		case 0:
			size += 8;
			break;
		case 0x100000:
			size += WideCharToMultiByte(65001, 0, statistics[i].text, lstrlenW(statistics[i].text) + 1, 0, 0, 0, 0) + 2;
			break;
		case 0x200000:
			size += statistics[i].size + 2;
			break;
		}
	}
	return size;
}
