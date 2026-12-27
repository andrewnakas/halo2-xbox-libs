// Online library: reading files from the storage server, as a package that is installed or as a block of memory.
// @flags /O1 /Oi
#include "xonline_lib.h"

#define LIMITED_FOLDERS 20
#define PACKING_CABINET 0
#define PACKING_BLOCK 1                  // one block of memory
#define PLACE_GIVEN 12                   // the installer gets the path of the folder
#define TEAMS_SIZE 0x54                  // of a user's teams, behind the name of a team's file

#pragma pack(push, 4)
struct s_names                    // behind the installation
{
	char name[0x100];             // on the server
	char path[0x200];             // 0x100: of the folder on the disk
	s_file_request file_request;  // 0x300
};

struct s_storage_install : s_install // 0x2a2fc bytes: with the two tasks behind it
{
	s_limit_task limit_task;
	s_names names;
};
#pragma pack(pop)

#pragma pack(push, 1)
struct s_file_head                // 0x94 bytes: in front of a file
{
	byte unknown_00[8];
	s_time created;               // 0x8
	byte unknown_10[9];
	byte field_19;                // 0x19
	long packing;                 // 0x1a: PACKING_..
	byte unknown_1e[0x86 - 0x1e];
	s_time written;               // 0x86
	byte unknown_8e[6];
};
#pragma pack(pop)

// Runs before an installation: for storage of the first kind it removes the oldest folders until at most 20 are left.
// @retail 0x3c6ae3
HRESULT c_client::storage_limit_run(s_limit_task *task)
{
	switch (task->facility)
	{
	case FACILITY_LIMITED:
		HRESULT result = online_storage_remove_oldest(LIMITED_FOLDERS, 0);
		if (result == 1)
			return 0;
		if (FAILED(result))
			return result;
	}
	return ONLINE_DONE;
}

// Callback when the request of an installation is closed: cleans up the package.
// @retail 0x3c6b0b
void c_client::storage_download_close(s_install *task)
{
	package_close(task);
}

// Clean-up of the task that puts the request together: ends its two tasks.
// @retail 0x3c6b10
void c_client::storage_file_request_close(s_file_request *task)
{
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
}

// Callback when the head of the answer is read: the file must be one block of memory, not a cabinet.
// @retail 0x3c6b41
HRESULT c_client::storage_check_block_head(s_request *request)
{
	if (request->reply_used == 0 || request->reply_used != request->reply_size || ((s_file_head *)request->reply)->packing != PACKING_BLOCK)
		return STORAGE_WRONG_PACKING;
	return 0;
}

// the time of a package that is on the disk already
// @retail 0x3c6b6f
void __stdcall online_storage_get_folder_time(dword facility, const char *path, s_time *out)
{
	char copy[0x100];
	s_file_attributes attributes;
	if (facility >= 3 && facility <= 5)
	{
		dword length = strlen(path);
		if (length <= sizeof(copy))
		{
			strcpy(copy, path);
			if (length != 0 && copy[length - 1] == '\\')
				copy[length - 1] = 0;
			void *signatures = XLoadContentSignaturesEx(0, copy);
			if (signatures != 0)
			{
				XCloseContentSignatures(signatures);
				if (GetFileAttributesExA(copy, 0, &attributes))
				{
					*out = attributes.written;
					return;
				}
			}
		}
	}
	out->low = 0;
	out->high = 0;
}

// Starts to bring a stored package into a folder. The server gets the time of the copy that is there already.
// @retail 0x3c6c13
HRESULT c_client::storage_download(long facility, dword user, const wchar *name, const char *folder, dword, void *event, s_install **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result;
	dword length;
	dword space;
	s_time time;
	s_storage_install *task = (s_storage_install *)memory_allocate_cleared(sizeof(s_storage_install), 0x204c);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto failed;
	}
	{
		s_limit_task *wait = &task->limit_task;
		task_init(wait);
		wait->event = event;
		wait->run = &c_client::storage_limit_run;
		wait->cleanup = 0;
		wait->facility = facility;
		result = package_init(task, 0, storage_title_id, 0, 0, PLACE_GIVEN, PACKAGE_PLAIN, 30000, (dword)wait, 0, event);
		if (FAILED(result))
			goto failed;
		task->download.close = (download_step)&c_client::storage_download_close;
		result = service_get_info(SERVICE_STORAGE, (s_service_info *)&task->address);
		if (FAILED(result))
			goto failed;
		s_names *names = (s_names *)(wait + 1);
		s_file_request *file_request = &names->file_request;
		char *path = names->path;
		length = WideCharToMultiByte(0, 0, name, wcslen(name) + 1, names->name, sizeof(names->name), 0, 0);
		if (length == 0)
			goto bad_name;
		task->package.id = (long)names->name;
		if (folder != 0)
			length = strlen(folder);
		else
			length = 0;
		if (length >= sizeof(names->path))
		{
bad_name:
			result = STORAGE_BAD_TEXT;
			goto failed;
		}
		if (folder != 0 && length != 0)
		{
			strcpy(path, folder);
			char *end = path + length;
			if (end[-1] != '\\')
				*(word *)end = '\\';
		}
		else
		{
			length = sizeof(names->path);
			result = storage_get_folder(facility, names->name, path, &length);
			if (FAILED(result))
				goto failed;
		}
		task->package.folder_path = path;
		strcpy((char *)task->package.output, path);
		strcat((char *)task->package.output, "cache.xcd");
		DeleteFileA((char *)task->package.output);
		online_storage_get_folder_time(facility, path, &time);
		result = storage_lookup_start(name, 0, 1, event, &file_request->name_task);
		if (FAILED(result))
			goto failed;
		length = sizeof(task->package.output);
		char *output = (char *)task->package.output;
		result = storage_write_name(facility, ACTION_READ, user, names->name, 0, 0, 0, 0, &time, 0, (byte *)output, &length);
		if (FAILED(result))
			goto failed;
		space = sizeof(task->package.output) - length;
		if (SUCCEEDED(storage_add_teams(facility, user, (char *)(task->package.output + length), &space, event, &file_request->teams_task)))
			length += space;
		task_init(file_request);
		space = sizeof(task->package.output) - length;
		file_request->event = event;
		file_request->user = user;
		file_request->body = output;
		file_request->run = &c_client::storage_file_request_run;
		file_request->cleanup = &c_client::storage_file_request_close;
		file_request->request = (s_request *)task;
		const char *url = "/stfd/readfile.ashx";
		file_request->url = url;
		file_request->size = length;
		file_request->space = space;
		task->file_request = file_request;
		s_large position;
		position.low = 0;
		position.high = 0;
		result = web_download_start(url, 0, 0, output, length, 0, position.value, task);
		if (FAILED(result))
			goto failed;
		task->flag_bytes[2] |= REQUEST_FILLS_REPLY_BIT;
		task->reply_used = 0;
		task->reply = (byte *)output;
		task->reply_size = sizeof(s_file_head);
		*out = task;
		goto done;
	}
failed:
	if (task->file_request != 0)
		task_close(task->file_request);
	memory_free_untagged(task);
done:
	return result;
}

// Starts to read a stored block into memory.
// @retail 0x3c6f4d
HRESULT c_client::storage_download_to_memory(long facility, dword user, const wchar *name, void *buffer, dword size, dword flags, void *event, s_file_task **out)
{
	long team = facility == FACILITY_TEAM;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result;
	char text[0x100];
	dword length = size + 0x510;
	if (team)
		length += TEAMS_SIZE;
	s_file_task *task = (s_file_task *)memory_allocate_cleared(length, 0x20a9);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	{
		s_memory_request *file_request = (s_memory_request *)&task->file_request;
		file_request->out = buffer;
		file_request->out_size = size;
		buffer = file_request->buffer;
		size += 0x1f4;
		char *body = (char *)buffer + size;
		result = service_get_info(SERVICE_STORAGE, (s_service_info *)&task->request.address);
		if (FAILED(result))
			goto failed;
		length = WideCharToMultiByte(0, 0, name, wcslen(name) + 1, text, sizeof(text), 0, 0);
		if (length == 0)
		{
			result = STORAGE_BAD_TEXT;
			goto failed;
		}
		length = 0x198;
		result = storage_write_name(facility, ACTION_READ, user, text, 0, 0, 0, 0, 0, 0, (byte *)body, &length);
		if (FAILED(result))
			goto failed;
		dword space = 0x198;
		if (team)
			space += TEAMS_SIZE;
		result = storage_block_start(facility, user, task, name, body, length, space, sizeof(s_file_head), "/stfd/readfile.ashx", (byte *)buffer, size, 0, 0, flags, 60000, event, file_request, &c_client::storage_file_request_run, &c_client::storage_block_close, &c_client::storage_check_block_head);
		if (FAILED(result))
		{
failed:
			memory_free_untagged(task);
		}
		else
			*out = task;
	}
done:
	return result;
}

// Copies what has arrived into the caller's memory; an error if the block is larger. Also gives its size and times.
// @retail 0x3c70c5
HRESULT c_client::storage_download_get_result(s_file_task *task, void **data, dword *size, dword *total, s_time *created, s_time *written)
{
	HRESULT result = 0;
	if (FAILED(task->request.result))
	{
		result = task->request.result;
		goto done;
	}
	if (task->request.reply_used >= task->request.reply_size)
	{
		s_file_head *head = (s_file_head *)task->request.reply;
		if (head->packing != PACKING_BLOCK)
		{
			result = STORAGE_WRONG_PACKING;
			goto done;
		}
		if (created != 0)
			*created = head->created;
		if (written != 0)
			*written = head->written;
	}
	else
	{
		if (created != 0)
		{
			created->low = 0;
			created->high = 0;
		}
		if (written != 0)
		{
			written->low = 0;
			written->high = 0;
		}
	}
	dword whole = (dword)task->request.total;
	dword copied = (dword)task->request.done;
	if (copied > task->file_request.out_size)
		copied = task->file_request.out_size;
	memcpy(task->file_request.out, task->request.buffer, copied);
	if (data != 0)
		*data = task->file_request.out;
	if (size != 0)
		*size = copied;
	if (total != 0)
		*total = whole;
	result = whole > copied ? E_BUFFER_TOO_SMALL : result;
done:
	return result;
}

// Head of a package that is not encrypted: keeps it and asks a server whether its signature is good.
// @retail 0x3c71b6
HRESULT c_client::package_check_plain_head(s_install *task, const byte *data)
{
	HRESULT result;
	s_sha sha;
	if (task->reply_used != 0 && task->reply != 0)
	{
		s_file_head *head = (s_file_head *)task->reply;
		if (task->reply_used != task->reply_size || head->packing != PACKING_CABINET || head->field_19 != 0)
		{
			result = STORAGE_WRONG_PACKING;
			goto done;
		}
	}
	{
		s_signature_check *check = &task->package.check;
		function_2d6f90(&sha);
		function_2d6f8a(&sha, data, 0x7c);
		function_2d6f84(&sha, check->digest);
		memcpy(check->signature, data + 0x80, sizeof(check->signature));
	}
	result = web_request_init(SERVICE_SIGNATURES, 1, "/xsig/VerifySignature.ashx", task->package.check_reply, 0x817d, 0, 0, (const byte *)&task->package.check, sizeof(task->package.check), 10000, task->event, &task->request, 0, 0);
	if (FAILED(result))
		goto done;
	result = package_check_head(&(task->package.head = *(const s_cabinet *)data));
	if (FAILED(result))
		goto done;
	return 0;
done:
	return result;
}
