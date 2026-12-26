// Online library: the question whether there is new content for a title (a file with earlier answers, the logon, the web
// request), and the installer of downloaded packages: checks of the signed cabinet head, its folders and hashes, other
// servers when one fails, unpacking the blocks, the small states of the installer, and its end.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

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
	byte folders_digest[0x1c];    // 0x28
	byte digest[0x1c];            // 0x44
};

struct s_cabinet_folder           // 0x24 bytes
{
	dword offset;
	word block_count;
	word method;                  // 0x6
	byte digest[0x1c];            // 0x8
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
	HRESULT result;               // 0x10
	byte unknown_14[0x150 - 0x14];
};

struct __single_inheritance c_client;
struct s_content_task;

struct s_content_query            // 0x15 bytes
{
	dword title_id;
	dword parental;               // 0x4
	dword flags;                  // 0x8
	qword time;                   // 0xc
	byte region;                  // 0x14
};

struct s_content_record           // 0x1c bytes: an earlier answer
{
	dword title_id;
	byte region;                  // 0x4
	dword unknown_8;
	qword time;                   // 0xc
	qword next;                   // 0x14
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
	dword file_state;             // 0x16c: 1 opening, 2 open, 5 writing, 6 written
	dword known;                  // 0x170
	long state;                   // 0x174
	HRESULT result;               // 0x178
	HRESULT next_result;          // 0x17c
	byte reply[0x100];            // 0x180
	s_content_query query;        // 0x280
};

struct s_package                  // 0x29d20 bytes
{
	void *run;
	void *cleanup;
	void *event;                  // 0x8
	dword field_c;                // 0xc: these four name the folder of the package
	dword field_10;
	dword field_14;
	dword field_18;
	char url[0x200];              // 0x1c
	byte key[16];                 // 0x21c
	byte public_key[0x350 - 0x22c];   // 0x22c
	long state;                   // 0x350
	dword size;                   // 0x354
	dword position;               // 0x358
	dword block;                  // 0x35c
	union
	{
		dword flags;              // 0x360
		struct { dword unknown_flags : 24; dword plain : 1; dword unknown_25 : 6; dword done : 1; };
	};
	dword folder_id;              // 0x364
	dword total;                  // 0x368
	dword field_36c;
	dword mirror_count;           // 0x370
	dword mirror;                 // 0x374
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
	byte hash[0x59c - 0x3fc];     // 0x3fc
	s_transfer file;              // 0x59c
	s_transfer copy;              // 0x5d0
	byte unknown_604[0x628 - 0x604];
	void *files;                  // 0x628
	byte unknown_62c[0x1068 - 0x62c];
	s_cabinet_folder folders[100];   // 0x1068
	byte input[0x10000];          // 0x1e78
	char path[0x200];             // 0x11e78
	byte unpacker[0x7994];        // 0x12078
	byte output[0x8200];          // 0x19a0c
	s_mirror mirrors[65];         // 0x21c0c
	byte unknown_29c04[0x29d14 - 0x29c04];
	void *close_task;             // 0x29d14
	void *delete_task;            // 0x29d18
	dword next_state;             // 0x29d1c
};

struct s_install                  // 0x29fc0 bytes: the transfer that brings the package, with the package
{
	void *run;
	void *cleanup;
	void *event;                  // 0x8
	dword unknown_0c;
	HRESULT result;               // 0x10
	byte unknown_14[0x30 - 0x14];
	dword service;                // 0x30
	dword address;                // 0x34
	word port;                    // 0x38
	word field_3a;
	byte unknown_3c[0xa8 - 0x3c];
	dword used;                   // 0xa8
	byte *head;                   // 0xac
	byte *data;                   // 0xb0
	dword data_size;              // 0xb4
	dword status;                 // 0xb8
	byte unknown_bc[0xd0 - 0xbc];
	qword total;                  // 0xd0
	qword wanted;                 // 0xd8
	byte unknown_e0[0xf0 - 0xe0];
	dword received;               // 0xf0
	byte phase : 2;               // 0xf4
	byte unknown_f5[3];
	byte *notes;                  // 0xf8
	dword notes_size;             // 0xfc
	dword notes_total;            // 0x100
	byte unknown_104[0x140 - 0x104];
	s_request request;            // 0x140
	s_package package;            // 0x290
	void *upload;                 // 0x29fb0
};

struct s_account;
struct s_user { byte unknown_00[0x70]; };
struct s_machine { byte unknown_00[0x6c]; byte region; byte unknown_6d[3]; };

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
	long content_busy;            // 0x139c
	long installs;                // 0x13a0

	long function_3b0c03();
	HRESULT function_3b0ca0(s_content_task *task);
	void function_3b0f54(s_content_task *task);
	HRESULT function_3b0fbe(dword flags, void *event, s_content_task **out);
	HRESULT function_3b1165(const s_cabinet *head);
	HRESULT function_3b11a5(const s_package *package, const byte *head, const byte *signature);
	HRESULT function_3b1229(s_install *task);
	HRESULT function_3b1298(s_install *task, const byte *data);
	HRESULT function_3b132b(s_install *task, const byte *data);
	HRESULT function_3b13de(s_package *package, dword folder);
	void function_3b148c(s_package *package);
	HRESULT function_3b14d3(HRESULT error, s_install *task);
	HRESULT function_3b1657(s_install *task);
	long function_3b177c(s_install *task);
	long function_3b1790(s_install *task);
	HRESULT function_3b17a5(s_install *task);
	HRESULT function_3b17f6(s_install *task);
	HRESULT function_3b1bf7(s_install *task);
	HRESULT function_3b1c1e(s_install *task);
	HRESULT function_3b1c78(s_install *task);
	HRESULT function_3b1cba(s_install *task);
	HRESULT function_3b1d61(s_install *task);
	HRESULT function_3b1e0f(s_install *task);
	HRESULT function_3b1ea9(s_install *task);
	HRESULT function_3b1ed6(s_install *task);
	HRESULT function_3b1f63(s_install *task, const byte *data);
	void function_3b1f84(s_install *task);

	long function_3a0fa8();
	HRESULT function_3a4fd5(s_user *users, dword *services, long service_count, void *event, void **out);
	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	HRESULT function_3b0670(void *task);
	void function_3b06e4(s_account *account, const qword *vector);
	HRESULT function_3b0a87(s_user *users, dword *count);
	HRESULT function_3b9d63(s_request *, byte **data, dword *size, qword *, qword *, dword *status, long);
	HRESULT function_3ba40f(long, long, const char *url, void *reply, dword reply_size, long, long, void *request, dword request_size, dword timeout, void *event, s_request *, long, long);
	void function_3bf685(void *file);
	HRESULT function_3c0452(void *file, void *task);
	HRESULT function_3c048b(void *file, s_record_query *query);
	HRESULT function_3c0540(void *file, s_record_query *query);
	HRESULT function_3c0ff8(long, long, void *event, long, void **file, void **task);
	HRESULT function_3c133c(dword service, const char *url, dword address, byte *data, dword *used, long, long, qword *time, qword offset, long);
	HRESULT function_3c17a8(const char *url, dword length, const char **path, dword *path_length);
	HRESULT function_3c17e0(const char *url, dword length, dword *address, word *port);
	void function_3c1f83(s_request *);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
	HRESULT function_3c71b6(s_install *task, const byte *data);
	HRESULT function_3c8296(s_install *task, byte *data, dword size);
	HRESULT function_3c96ab(const byte *key, dword key_size, dword size, dword plain, const byte *digest, void *hash);
	HRESULT function_3c9760(void *hash, const void *data, dword size);
	HRESULT function_3c97bf(void *hash);
	void function_3c98fd(void *unpacker);
	bool function_3c997f(void *unpacker, dword unpacked_size, const byte *data, dword packed_size, byte *out, dword *written);
	HRESULT function_3c99e5(s_request *, HRESULT **results, dword *count);
	HRESULT function_3c9b5b(void *file, dword offset, word count, dword flags, const byte *key, dword key_size, dword size, void *buffer, dword buffer_size, const byte *digest, void *event, void *files);
	HRESULT function_3c9be7(void *files);
	void function_3c9c81(void *files);
	HRESULT function_3c9c9e(void *files, dword *, s_cabinet_file **entry, const char **name, void **data);
	HRESULT function_3c9ea1(void *files);
};

extern const qword data_56ae28;

void __stdcall function_2d6f84(void *context, byte *digest);                       // XcSHAFinal
void __stdcall function_2d6f8a(void *context, const void *data, dword size);       // XcSHAUpdate
void __stdcall function_2d6f90(void *context);                                     // XcSHAInit
bool __stdcall function_36d20c(const byte *signature, const void *key, const byte *digest);   // XcVerifyPKCS1Signature
dword __stdcall function_36d212(const void *key);                                  // XcPKGetKeyLen
void __stdcall function_3303f3(qword *);
HRESULT __stdcall function_3c7d1d(dword, dword, dword, dword folder, dword, dword *size, char *path);
HRESULT __stdcall function_3c7ef2(dword, dword, dword, dword folder, const char *name, dword, dword *size, char *path);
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

long c_client::function_3b0c03()
{
	byte data[0x1ec];
	if (get_settings(settings, (domain[0] == 'VRSG' ? 12 : 0) + 1, data, sizeof(data)) == 0)
		memset(data, 0, sizeof(data));
	memcpy(data, &machine, sizeof(machine));
	function_3b06e4((s_account *)data, &data_56ae28);
	return set_settings(settings, (domain[0] == 'VRSG' ? 12 : 0) + 1, data, sizeof(data)) != 0;
}

HRESULT c_client::function_3b0ca0(s_content_task *task)
{
	HRESULT result;
	if (task->state == 6)
		goto nothing;
	if (task->file_state == 1 || task->file_state == 5)
	{
		result = function_3b065b(task->file_task);
		if (result == 0x1500f0)
		{
			if (task->file_state == 1)
				task->file_state = 2;
			else if (task->file_state == 5)
				task->file_state = 6;
		}
		if (FAILED(result))
			goto finished;
	}
	if (task->logon != 0 && task->state >= 1 && task->state <= 3)
	{
		result = function_3b065b(task->logon);
		if (result == 0x1510f0)
		{
			if (task->state == 1)
				task->state = 2;
		}
		else if (FAILED(result))
			goto finished;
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
			case 0:
				if (task->file_state != 2)
					break;
				memset(&record, 0, sizeof(record));
				record.title_id = task->query.title_id;
				record.region = task->query.region;
				memset(&query, 0, sizeof(query));
				query.record = &record;
				result = function_3c048b(task->file, &query);
				if (FAILED(result))
					goto finished;
				if (query.found != 0)
				{
					qword now;
					function_3303f3(&now);
					if (record.next > now)
						goto nothing;
					task->query.time = record.time;
					task->known = 1;
				}
				else
					task->query.time = 0x1c16d689bbd8600;
				task->state = task->logon == 0 ? 2 : 1;
				again = 1;
				break;
			case 2:
				result = function_3ba40f(4, 1, "/xbos/ContentAvailable.ashx", task->reply, sizeof(task->reply), 0, 0, &task->query, 0x15, 10000, task->event, &task->request, 0, 0);
				if (FAILED(result))
					goto done;
				task->state = 3;
				break;
			case 3:
				result = function_3b065b(&task->request);
				if (result == 0)
					break;
				if (result != 0x153101)
					goto done;
				if (!task->known)
					goto finished;
				memset(&query, 0, sizeof(query));
				task->next_result = 0x153101;
				memset(&record, 0, sizeof(record));
				record.title_id = task->query.title_id;
				record.region = task->query.region;
				query.record = &record;
				function_3c0540(task->file, &query);
				result = function_3c0452(task->file, task->file_task);
				if (FAILED(result))
					goto finished;
				task->file_state = 5;
				task->state = 4;
				break;
			case 4:
				if (task->file_state == 6)
					task->result = task->next_result;
				break;
			}
		}
		while (again);
	}
	result = task->result;
done:
	if (result != 0)
	{
finished:
		task->result = result;
		task->state = 5;
	}
	return result;
nothing:
	result = 0x153102;
	goto finished;
}

void c_client::function_3b0f54(s_content_task *task)
{
	if (task != 0)
	{
		if (task->file_task != 0)
			function_3b0670(task->file_task);
		if (task->file != 0)
			function_3bf685(task->file);
		if (task->logon != 0)
			function_3b0670(task->logon);
		function_3c1f83(&task->request);
		if (content_task == task)
			content_task = 0;
		function_3c20d2(task, 0x8044);
	}
}

HRESULT c_client::function_3b0fbe(dword flags, void *event, s_content_task **out)
{
	HRESULT result;
	if (this == 0)
		return 0x80150005;
	*out = 0;
	s_content_task *task = (s_content_task *)function_3c20a0(sizeof(s_content_task), 0x8044);
	if (task == 0)
		return 0x80150008;
	if (claim((void *volatile *)&content_task, task) != 0)
	{
		function_3c20d2(task, 0x8044);
		return 0x80150009;
	}
	content_busy = 1;
	function_3b064a(task);
	task->run = &c_client::function_3b0ca0;
	task->cleanup = &c_client::function_3b0f54;
	task->event = event;
	task->state = 0;
	task->result = 0;
	byte region = machine.region;
	if (region == 0)
	{
		dword game = XGetGameRegion();
		if (game & 4)
			region = 0x23;
		else
			region = game & 2 ? 0x35 : 0x67;
	}
	task->query.title_id = title_id;
	task->query.region = region;
	task->query.parental = XGetParentalControlSetting();
	task->query.flags = flags;
	if (!function_3a0fa8())
	{
		s_user accounts[16];
		s_user users[4];
		dword service = 4;
		dword count;
		if (FAILED(function_3b0a87(accounts, &count)) || count == 0)
			task->state = 6;
		if (task->state != 6)
		{
			memset(users, 0, sizeof(users));
			result = function_3a4fd5(users, &service, 1, task->event, &task->logon);
			if (FAILED(result))
				goto failed;
		}
	}
	result = function_3c0ff8(5, 0, event, 0, &task->file, &task->file_task);
	if (SUCCEEDED(result))
	{
		task->file_state = 1;
		*out = task;
		result = 0;
	}
	else
	{
failed:
		function_3b0f54(task);
		*out = 0;
	}
	return result;
}

HRESULT c_client::function_3b1165(const s_cabinet *head)
{
	bool bad = head->signature != 'FCSM' || head->version != 0x103 || (head->flags & 7) != 4 || head->number != 0
		|| head->head_extra != 0x158 || head->folder_extra != 0x1c;
	if (bad)
		return 0x8007000d;
	return 0;
}

__forceinline bool is_signed(const byte *signature, const void *key, const byte *digest)
{
	return (function_36d212(key) & 0x7fffffff) <= 0x4000 && function_36d20c(signature, key, digest);
}

HRESULT c_client::function_3b11a5(const s_package *package, const byte *head, const byte *signature)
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
		return 0x8007000d;
	return 0;
}

HRESULT c_client::function_3b1229(s_install *task)
{
	dword status = 0;
	s_request *request = &task->request;
	byte *data;
	dword size;
	qword total;
	HRESULT result = function_3b9d63(request, &data, &size, 0, &total, &status, 0);
	if (SUCCEEDED(result))
	{
		if (status != 200)
		{
			result = request->result;
			if (SUCCEEDED(result))
				result = 0x8007042a;
		}
		else if (request->result == 1)
			result = 0x80070490;
		else
			result = function_3c8296(task, data, size);
	}
	return result;
}

HRESULT c_client::function_3b1298(s_install *task, const byte *data)
{
	s_package *package = &task->package;
	HRESULT result = function_3b11a5(package, data, data + 0x80);
	if (FAILED(result))
		goto done;
	memcpy(&package->head, data, sizeof(package->head));
	result = function_3c96ab(package->key, sizeof(package->key), sizeof(package->head), 0, data + 0x60, package->hash);
	if (FAILED(result))
		goto done;
	result = function_3c9760(package->hash, &package->head, sizeof(package->head));
	if (FAILED(result))
		goto done;
	result = function_3c97bf(package->hash);
	if (FAILED(result))
		goto done;
	result = function_3b1165(&package->head);
	if (FAILED(result))
		goto done;
	return 0;
done:
	return result;
}

HRESULT c_client::function_3b132b(s_install *task, const byte *data)
{
	HRESULT result;
	dword size = task->package.head.folder_count * sizeof(s_cabinet_folder);
	if (task->package.head.folder_count > 100)
		goto bad;
	memcpy(task->package.folders, data, size);
	result = function_3c96ab(task->package.key, sizeof(task->package.key), size, task->package.plain, task->package.head.folders_digest, task->package.hash);
	if (FAILED(result))
		goto done;
	result = function_3c9760(task->package.hash, task->package.folders, size);
	if (FAILED(result))
		goto done;
	result = function_3c97bf(task->package.hash);
	if (FAILED(result))
		goto done;
	task->package.size = task->package.folders[0].offset;
	if (task->package.size < task->package.head.files_offset)
bad:
		result = 0x8007000d;
	else
		result = 0;
done:
	return result;
}

HRESULT c_client::function_3b13de(s_package *package, dword index)
{
	s_cabinet_folder *folder = &package->folders[index];
	if (index >= package->head.folder_count)
		return 0x8007000d;
	memset(&package->checksum, 0, 8);
	package->left = 0;
	package->block = 0;
	dword size = (index == package->head.folder_count - 1 ? package->head.size : folder[1].offset) - folder->offset;
	HRESULT result = function_3c96ab(package->key, sizeof(package->key), size, package->plain, folder->digest, package->hash);
	if (FAILED(result))
		return result;
	function_3c98fd(package->unpacker);
	package->folder = index;
	package->folder_position = 0;
	return 0;
}

void c_client::function_3b148c(s_package *package)
{
	package->size = 0;
	package->position = 0;
	package->entry = 0;
	if (package->files != 0 && package->files != (void *)-1)
	{
		package->file.file = package->files;
		package->files = (void *)-1;
	}
	package->flags &= ~0x40000000;
	package->state = 1;
}

HRESULT c_client::function_3b14d3(HRESULT error, s_install *task)
{
	s_mirror *mirror = task->package.mirrors;
	qword time;
	qword *start;
	qword offset;
	dword i;
	if (task->package.flags & 0x40000000)
	{
		if (!GetFileTime(task->package.files, 0, 0, &time))
		{
			HRESULT_FROM_WIN32(GetLastError());
			goto done;
		}
		start = &time;
		offset = task->package.folders[task->package.folder].offset;
	}
	else
	{
		start = 0;
		offset = 0;
	}
	i = task->package.mirror;
	mirror += i;
	for (; i < task->package.mirror_count; i++, mirror++)
	{
		const char *path;
		dword path_length;
		dword length = mirror->length;
		if (SUCCEEDED(function_3c17a8(mirror->url, length, &path, &path_length)) && path != mirror->url && path_length != 0)
		{
			memcpy(task->package.url, path, path_length);
			task->package.url[path_length] = 0;
			if (SUCCEEDED(function_3c17e0(mirror->url, length - path_length, &task->address, &task->port)))
			{
				task->service = 0;
				task->field_3a = 0;
				task->package.mirror = i + 1;
				dword *used = &task->used;
				*used = task->data_size;
				task->status = 0;
				task->result = 0;
				if (FAILED(function_3c133c(task->service, task->package.url, task->address, task->head, used, 0, 0, start, offset, 0)))
					goto done;
				return 0x15fffe;
			}
		}
	}
	task->package.mirror = task->package.mirror_count;
done:
	return error;
}

HRESULT c_client::function_3b1657(s_install *task)
{
	HRESULT result = 0;
	s_package *package = &task->package;
	switch (task->status)
	{
	case 200:
		if ((package->flags & 0x1000000) && task->result == 0x15c013)
		{
			task->package.flags |= 0x80000000;
			if (package->file.file != (void *)-1 && package->file.file != 0)
				CloseHandle(package->file.file);
			task->wanted = task->notes_size;
			task->total = task->notes_total;
			package->state = 17;
			task->result = 0;
		}
		else
		{
			package->state = 8;
			if (package->flags & 0x40000000)
				function_3b148c(package);
		}
		break;
	case 206:
	{
		qword total = task->package.total;
		if (total > task->total)
		{
			task->wanted = total - task->total;
			task->total = total;
		}
		break;
	}
	case 416:
		package->flags |= 0x80000000;
		package->state = 16;
		break;
	default:
		result = function_3b14d3(0x8007003a, task);
		break;
	}
	return result;
}

long c_client::function_3b177c(s_install *task)
{
	return task->phase == 0;
}

long c_client::function_3b1790(s_install *task)
{
	return !task->package.done;
}

HRESULT c_client::function_3b17a5(s_install *task)
{
	HRESULT result = function_3b065b(&task->request);
	if (result != 0)
	{
		HRESULT *results;
		dword count;
		result = function_3c99e5(&task->request, &results, &count);
		if (SUCCEEDED(result) && count == 1 && SUCCEEDED(results[0]))
		{
			task->package.state = 10;
			result = 0;
		}
	}
	return result;
}

HRESULT c_client::function_3b17f6(s_install *task)
{
	HRESULT result = 0;
	s_package *package = &task->package;
	dword size;
	dword folder;
	const byte *data;
	char path[0x104];
	if (package->entry == 0)
	{
		result = function_3c9c9e(&package->files, &folder, &package->entry, &package->entry_name, &package->entry_data);
		if (FAILED(result))
			goto done;
		if (result == 0x3e5)
		{
			result = 0;
			goto done;
		}
		if (result == 0x103)
		{
			result = function_3c97bf(package->hash);
			if (FAILED(result))
				goto done;
			result = function_3c9be7(&package->files);
			if (FAILED(result))
				goto done;
			package->flags |= 0x80000000;
			if (package->file.file != (void *)-1)
			{
				CloseHandle(package->file.file);
				package->file.file = (void *)-1;
			}
			package->state = 16;
			result = 0x1500f0;
			goto done;
		}
		dword entry_size = package->entry->size;
		if (package->entry->attributes & 0x8000)
		{
			package->size += entry_size;
			package->flags |= 0x20000000;
		}
		else
		{
			package->position = 0;
			package->size = entry_size;
			package->state = 11;
		}
		folder = package->entry->folder;
		if (folder != package->folder)
		{
			result = function_3c97bf(package->hash);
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
				result = function_3c7d1d(package->field_c, package->field_10, package->field_14, package->folder_id, package->field_18, &length, path);
				if (FAILED(result))
					goto done;
				if (!XInstallContentSignaturesEx(package->field_c, 0, path, 1))
					goto not_installed;
				if (package->flags & 0x4000000)
				{
					length = 0x200;
					result = function_3c7ef2(package->field_c, package->field_10, package->field_14, package->folder_id, "target.xbx", package->field_18, &length, path);
					if (FAILED(result))
						goto done;
					if (!XInstallContentSignaturesWithFileName(package->field_c, 0, path, 3))
					{
not_installed:
						result = HRESULT_FROM_WIN32(GetLastError());
						goto done;
					}
				}
			}
			result = function_3b13de(package, folder);
			if (FAILED(result))
				goto done;
			package->state = 13;
			goto done;
		}
		if (package->state != 10)
			goto done;
	}
	data = task->data;
	size = task->received;
	if (package->unpacked_size == 0)
	{
		if (size < 8)
		{
			result = 0x1500f0;
			goto done;
		}
		result = function_3c9760(package->hash, data, 8);
		if (FAILED(result))
			goto done;
		*(qword *)&package->checksum = *(const qword *)data;
		size -= 8;
		data += 8;
		package->left = 0;
	}
	if (package->left == 0)
	{
		if (size < package->packed_size)
		{
			result = 0x1500f0;
			goto move;
		}
		result = function_3c9760(package->hash, data, package->packed_size);
		if (FAILED(result))
			goto done;
		dword method = package->folders[package->folder].method;
		switch (method & 15)
		{
		case 0:
			memcpy(package->output, data, package->packed_size);
			package->left = package->packed_size;
			break;
		case 3:
		{
			dword window = 1 << ((method >> 8) & 0x1f);
			if (window > 0x8000)
			{
				result = 0x8007000d;
				goto done;
			}
			if (!function_3c997f(package->unpacker, package->unpacked_size, data, package->packed_size, package->output + package->block, &package->left))
			{
				result = 0x8007000d;
				goto done;
			}
			if (package->unpacked_size != package->left)
			{
				result = 0x8007000d;
				goto done;
			}
			break;
		}
		default:
			result = 0x8007000d;
			goto done;
		}
		package->left += package->block;
		package->block = 0;
		package->unpacked_size = (word)package->left;
		data += package->packed_size;
		size -= package->packed_size;
	}
	package->state = 12;
move:
	task->received = size;
	memmove(task->data, data, size);
done:
	return result;
}

HRESULT c_client::function_3b1bf7(s_install *task)
{
	HRESULT result = function_3b065b(&task->package.copy);
	if (result != 0 && SUCCEEDED(result))
	{
		result = 0;
		task->package.state = 11;
	}
	return result;
}

HRESULT c_client::function_3b1c1e(s_install *task)
{
	HRESULT result = function_3b065b(task->package.flags & 0x1000000 ? task->upload : &task->request);
	if (result == 0 || FAILED(result))
		return result;
	if (!(task->package.flags & 0x1000000))
	{
		result = function_3b1229(task);
		if (FAILED(result))
			return result;
	}
	else
		result = 0;
	task->package.state = 1;
	return result;
}

HRESULT c_client::function_3b1c78(s_install *task)
{
	if (task->package.close_task != 0)
	{
		HRESULT result = function_3b065b(task->package.close_task);
		if (result == 0 || FAILED(result))
			return result;
	}
	task->package.state = task->package.next_state;
	return task->package.next_state != 18 ? 0x1500f0 : 0x15ffff;
}

HRESULT c_client::function_3b1cba(s_install *task)
{
	void *signatures = 0;
	if (!task->package.plain)
	{
		dword size = 0x8200;
		char *path = (char *)task->package.output;
		if (SUCCEEDED(function_3c7d1d(task->package.field_c, task->package.field_10, task->package.field_14, task->package.folder_id, task->package.field_18, &size, path)))
		{
			path[--size] = 0;
			signatures = XLoadContentSignaturesEx(0, path);
		}
	}
	if (signatures == 0)
	{
		task->package.flags |= 0x10000000;
		task->package.state = 1;
		if (task->package.flags & 0x4000000)
			XFormatUtilityDrive();
	}
	else
	{
		XCloseContentSignatures(signatures);
		task->package.next_state = 18;
		task->package.state = 7;
	}
	return 0;
}

HRESULT c_client::function_3b1d61(s_install *task)
{
	s_package *package = &task->package;
	dword size;
	HRESULT result = function_3c9ea1(&package->files);
	if (FAILED(result))
		goto failed;
	if (result != 0)
		goto done;
	size = package->size - package->head.files_offset;
	result = function_3c9b5b(package->files, package->head.files_offset, package->head.file_count, package->flags & 0x1000000 ? 4 : 0,
		package->key, sizeof(package->key), size, 0, 0, package->head.digest, package->event, &package->files);
	if (SUCCEEDED(result))
	{
		if (package->flags & 0x40000000)
			package->state = 5;
		else
			package->state = package->flags & 0x1000000 ? 9 : 10;
	}
	else
	{
failed:
		function_3b148c(package);
	}
done:
	return 0;
}

HRESULT c_client::function_3b1e0f(s_install *task)
{
	char *path = (char *)task->package.output;
	dword size = 0x8200;
	HRESULT result = function_3c7d1d(task->package.field_c, task->package.field_10, task->package.field_14, task->package.folder_id, task->package.field_18, &size, path);
	if (SUCCEEDED(result))
	{
		if (!XInstallContentSignaturesEx(task->package.field_c, 0, path, 2))
			result = HRESULT_FROM_WIN32(GetLastError());
		else
		{
			function_3c9c81(&task->package.files);
			result = 0;
			task->package.state = 18;
		}
	}
	return result;
}

HRESULT c_client::function_3b1ea9(s_install *task)
{
	HRESULT result = 0;
	if (task->package.delete_task != 0)
	{
		result = function_3b065b(task->package.delete_task);
		if (result == 0 || FAILED(result))
			goto done;
		result = 0;
	}
	task->package.state = 17;
done:
	return result;
}

HRESULT c_client::function_3b1ed6(s_install *task)
{
	function_3c9c81(&task->package.files);
	dword size = 0x200;
	HRESULT result = function_3c7ef2(task->package.field_c, task->package.field_10, task->package.field_14, task->package.folder_id, "cache.xcd", task->package.field_18, &size, task->package.path);
	if (SUCCEEDED(result))
	{
		if (!DeleteFileA(task->package.path))
		{
			dword error = GetLastError();
			if (error != 2 && error != 3)
				return HRESULT_FROM_WIN32(error);
		}
		task->package.state = 19;
		result = 0;
	}
	return result;
}

HRESULT c_client::function_3b1f63(s_install *task, const byte *data)
{
	if (task->package.plain)
		return function_3c71b6(task, data);
	return function_3b1298(task, data);
}

void c_client::function_3b1f84(s_install *task)
{
	s_package *package = &task->package;
	if (package->file.file != (void *)-1)
	{
		CloseHandle(package->file.file);
		package->file.file = (void *)-1;
	}
	function_3c9c81(&package->files);
	function_3c1f83(&task->request);
	if (package->flags & 0x2000000)
	{
		package->flags &= ~0x2000000;
		decrement(&installs);
	}
	if (task->upload != 0)
	{
		function_3b0670(task->upload);
		task->upload = 0;
	}
	memset(package, 0, sizeof(*package));
}
