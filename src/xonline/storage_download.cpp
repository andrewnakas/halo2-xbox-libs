// Online library: reading files from the storage server. There are two ways:
//   storage_download             brings a package, a cabinet that is not encrypted, and has it installed in a folder (package.cpp,
//                                package_steps.cpp)
//   storage_download_to_memory   brings one block of memory; storage_download_get_result copies it to the caller
// Both return a task that the title lets go on; the entries for the title are in storage_calls.cpp. The two forms are not
// interchangeable: a file of the other form gives k_storage_wrong_packing. The rest of the file are callbacks: package_check_plain_head,
// storage_limit_run and storage_download_close for the installation, storage_check_block_head for the block.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

#define k_limited_folders 20               // the most folders of k_facility_limited
#define k_storage_head_room 500               // bytes, for the head of a request or an answer
#define k_check_method 1                   // of k_service_signatures: checks a signature
#define k_check_timeout 10000              // ms, for this check
#define k_check_reply_size 0x817d          // bytes asked for; whether s_package.check_reply has that much room is not tested here

#define k_read_file_url "/stfd/readfile.ashx"

// tags of the memory blocks
#define k_tag_download 0x204c
#define k_tag_download_to_memory 0x20a9

#pragma pack(push, 4)
struct s_names                    // the names of a package, and the task that finds its server
{
	char name[k_storage_text_most]; // on the server
	char path[0x200];             // 0x100: of the folder on the disk
	s_file_request file_request;  // 0x300
};
CHECK_SIZE(s_names, 0x32c);

struct s_storage_install : s_install // 0x2a2fc bytes: with the two tasks after it
{
	s_limit_task limit_task;
	s_names names;
};
CHECK_SIZE(s_storage_install, 0x2a2fc);
#pragma pack(pop)

#pragma pack(push, 1)
struct s_file_head                // 0x94 bytes: what the server puts in front of a file
{
	byte unknown_00[8];           // nothing here looks at it
	s_time field_8;               // 0x8: the title gets this one and field_86; the game does not look at them
	byte unknown_10[9];           // nothing here looks at it
	byte field_19;                // 0x19: must be 0 for a package; it seems to be s_upload_head.field_9, which is in front of the packing, too
	long packing;                 // 0x1a: k_packing_..
	byte unknown_1e[0x86 - 0x1e]; // nothing here looks at it
	s_time field_86;              // 0x86: see field_8
	byte unknown_8e[6];           // nothing here looks at it
};
CHECK_SIZE(s_file_head, 0x94);
#pragma pack(pop)

// Runs before an installation of k_facility_limited: removes one of the oldest folders with each step until at most 20 are left, then returns
// k_online_done, as it does at once for the other kinds. A folder that cannot be removed keeps the task, and with it the installation,
// waiting: online_storage_remove_oldest does not report the error.
// @retail 0x3c6ae3
HRESULT c_client::storage_limit_run(s_limit_task *task)
{
	switch (task->facility)
	{
	case k_facility_limited:
		HRESULT result = online_storage_remove_oldest(k_limited_folders, 0);
		if (result == 1)              // there are still too many
			return 0;
		if (FAILED(result))
			return result;
	}
	return k_online_done;
}

// Cleans up the package (callback when the request of an installation is closed).
// @retail 0x3c6b0b
void c_client::storage_download_close(s_install *task)
{
	package_close(task);
}

// Ends the two tasks that complete a request (cleanup function of storage_file_request_run).
// @retail 0x3c6b10
void c_client::storage_file_request_close(s_file_request *task)
{
	close_task(this, (void **)&task->name_task);
	close_task(this, &task->teams_task);
}

// Checks that the file is one block of memory; else the request ends with k_storage_wrong_packing (callback when the head of the answer is
// read).
// @retail 0x3c6b41
HRESULT c_client::storage_check_block_head(s_request *request)
{
	if (request->reply_used == 0 || request->reply_used != request->reply_size || ((s_file_head *)request->reply)->packing != k_packing_block)
		return k_storage_wrong_packing;
	return 0;
}

// Gives the time when the folder of a package on the disk was last written. The time is 0 if there is no folder, if its signatures cannot be
// loaded, or for the files of statistics and messages. As in the original the limit for the path is one too high: 256 characters are let
// through, one more than `copy` can hold with its zero.
// @retail 0x3c6b6f
void __stdcall online_storage_get_folder_time(dword facility, const char *path, s_time *out)
{
	char copy[0x100];
	s_file_attributes attributes;
	if (facility >= k_facility_team && facility <= k_facility_user)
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

// Starts to bring a stored package into a folder: `folder`, or without it the usual one for this kind of storage and name. The server gets the
// time of the copy that is there already, so that it can answer that nothing has changed. Three tasks work together, all in one block
// of memory: limit_task makes room, file_request finds the server and adds the teams, the download brings and installs the package.
//
// Returns k_storage_bad_text if the name cannot be converted or the path is too long, E_OUTOFMEMORY, or the error of a step; then nothing
// runs.
//
// The caller's flags are not used. As in the original the clean-up after an error does not test whether there is a task: without
// memory for it, the four bytes at 0x29fb0, which are code of the game, are taken for task->file_request, a task that has to be ended.
// As in the original an error between package_init and web_download_start frees the task without package_clean_up, and the event that
// package_init has made for a caller without one stays open. As in the original a folder of 511 characters without a backslash at its
// end is one too long for `path`: what follows it overwrites the zero at its end.
// @retail 0x3c6c13
HRESULT c_client::storage_download(long facility, dword user, const wchar *name, const char *folder, dword, void *event, s_install **out)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result;
	dword length;
	dword space;
	s_time time;
	s_storage_install *task = (s_storage_install *)memory_allocate_cleared(sizeof(s_storage_install), k_tag_download);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto failed;
	}
	{
		// the installer, and the task that makes room first
		s_limit_task *wait = &task->limit_task;
		task_init(wait);
		wait->event = event;
		wait->run = &c_client::storage_limit_run;
		wait->cleanup = 0;
		wait->facility = facility;
		result = package_init(task, 0, storage_title_id, 0, 0, k_place_given, k_package_plain, k_request_timeout, wait, 0, event);
		if (FAILED(result))
			goto failed;
		task->download.close = (download_step)&c_client::storage_download_close;
		result = service_get_info(k_service_storage, (s_service_info *)&task->address);
		if (FAILED(result))
			goto failed;

		// the name on the server and the folder on the disk
		s_names *names = (s_names *)(wait + 1);
		s_file_request *file_request = &names->file_request;
		char *path = names->path;
		length = WideCharToMultiByte(0, 0, name, wcslen(name) + 1, names->name, sizeof(names->name), 0, 0);
		if (length == 0)
		{
			result = k_storage_bad_text;
			goto failed;
		}
		task->package.id = (long)LOWER_HALF(names->name);    // as in the original, though nothing asks for the id where the folder is given
		if (folder != 0)
			length = strlen(folder);
		else
			length = 0;
		if (length >= sizeof(names->path))
		{
			result = k_storage_bad_text;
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
		strcat((char *)task->package.output, k_cache_file);
		DeleteFileA((char *)task->package.output);
		online_storage_get_folder_time(facility, path, &time);

		// the task that finds the server and adds the teams, and the body of the request
		result = storage_lookup_start(name, k_lookup_with_cache, k_from_own_heap, event, &file_request->name_task);
		if (FAILED(result))
			goto failed;
		length = sizeof(task->package.output);         // from here on the buffer holds the name and the teams
		char *output = (char *)task->package.output;
		result = storage_write_name(facility, k_action_read, user, names->name, 0, 0, 0, 0, &time, 0, (byte *)output, &length);
		if (FAILED(result))
			goto failed;
		space = sizeof(task->package.output) - length;
		if (SUCCEEDED(storage_add_teams(facility, user, (char *)(task->package.output + length), &space, event, &file_request->teams_task)))
			length += space;                           // else they are asked for first, or, after another error, left out
		task_init(file_request);
		space = sizeof(task->package.output) - length;
		file_request->event = event;
		file_request->user = user;
		file_request->body = output;
		file_request->run = &c_client::storage_file_request_run;
		file_request->cleanup = &c_client::storage_file_request_close;
		file_request->request = (s_request *)task;
		const char *url = k_read_file_url;
		file_request->url = url;
		file_request->size = length;
		// as in the original only what is left of the buffer, though storage_file_request_run takes the size of the name off once
		// more; there is room enough anyway
		file_request->space = space;
		task->file_request = file_request;

		// the download, from the first byte on; the head that the server puts in front of the file goes over the body of the request
		s_large position;
		position.low = 0;
		position.high = 0;
		result = web_download_start(url, 0, 0, output, length, 0, position.value, task);
		if (FAILED(result))
			goto failed;
		task->flag_bytes[2] |= k_request_fills_reply_bit;
		task->reply_used = 0;
		task->reply = (byte *)output;
		task->reply_size = sizeof(s_file_head);
		*out = task;
		goto done;
	}
failed:
	if (task->file_request != 0)          // as in the original still 0 if storage_write_name has failed: the look-up is not ended then
		task_close(task->file_request);
	memory_free_untagged(task);
done:
	return result;
}

// Starts to read a stored block into the caller's memory, `size` bytes. The answer first goes into a buffer after the task, which is as
// large and has room for the head of the answer besides; storage_download_get_result copies it. Returns E_OUTOFMEMORY, k_storage_bad_text if
// the name cannot be converted, or the error of a step.
// @retail 0x3c6f4d
HRESULT c_client::storage_download_to_memory(long facility, dword user, const wchar *name, void *buffer, dword size, dword flags, void *event,
	s_file_task **out)
{
	long team = facility == k_facility_team;
	if (this == 0)
		return k_online_not_started;
	HRESULT result;
	char text[k_storage_text_most];
	// `length`, `buffer` and `size` are used again for other things only for the compiler: `length` is here the size of the task, then that of
	// the text, then that of the name; `buffer` and `size` are from the first step on the place for the answer
	dword length = size + sizeof(s_file_task) - sizeof(((s_file_task *)0)->file_request.buffer) + k_storage_head_room + k_storage_name_most;
	if (team)
		length += k_teams_of_one_size;
	s_file_task *task = (s_file_task *)memory_allocate_cleared(length, k_tag_download_to_memory);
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
		size += k_storage_head_room;
		char *body = (char *)buffer + size;
		result = service_get_info(k_service_storage, (s_service_info *)&task->request.address);
		if (FAILED(result))
			goto started;
		length = WideCharToMultiByte(0, 0, name, wcslen(name) + 1, text, sizeof(text), 0, 0);
		if (length == 0)
		{
			result = k_storage_bad_text;
			goto started;
		}
		length = k_storage_name_most;
		result = storage_write_name(facility, k_action_read, user, text, 0, 0, 0, 0, 0, 0, (byte *)body, &length);
		if (FAILED(result))
			goto started;
		dword space;
		space = k_storage_name_most;
		if (team)
			space += k_teams_of_one_size;
		result = storage_block_start(facility, user, task, name,
			body, length, space, sizeof(s_file_head),                     // the name of the file, its size, the room for it, the head of the answer
			k_read_file_url,
			(byte *)buffer, size,                                         // where the answer goes
			0, 0,                                                         // no data of a file to send
			flags, k_long_timeout, event, file_request,
			&c_client::storage_file_request_run, &c_client::storage_block_close, &c_client::storage_check_block_head);
started:
		if (FAILED(result))
			memory_free_untagged(task);
		else
			*out = task;
	}
done:
	return result;
}

// Copies what has arrived into the memory that was named at the start. Gives its address, how many bytes were copied, the size of the whole
// block, and two values of 8 bytes from its head (0 as long as the whole head has not come); each of them only if it is asked for.
// Returns k_e_insufficient_buffer if the block is larger than what was copied, because the memory is too small or not all has come yet. After a
// failed request its error, and k_storage_wrong_packing if a package was found instead of a block; then nothing is copied.
// @retail 0x3c70c5
HRESULT c_client::storage_download_get_result(s_file_task *task, void **data, dword *size, dword *total, s_time *out_8, s_time *out_86)
{
	HRESULT result = 0;
	if (FAILED(task->request.result))
	{
		result = task->request.result;
		goto done;
	}
	// the head of the file, if it has come
	if (task->request.reply_used >= task->request.reply_size)
	{
		s_file_head *head = (s_file_head *)task->request.reply;
		if (head->packing != k_packing_block)
		{
			result = k_storage_wrong_packing;
			goto done;
		}
		if (out_8 != 0)
			*out_8 = head->field_8;
		if (out_86 != 0)
			*out_86 = head->field_86;
	}
	else
	{
		if (out_8 != 0)
		{
			out_8->low = 0;
			out_8->high = 0;
		}
		if (out_86 != 0)
		{
			out_86->low = 0;
			out_86->high = 0;
		}
	}
	// the bytes
	dword whole;
	dword copied;
	whole = (dword)task->request.total;
	copied = (dword)task->request.done;
	if (copied > task->file_request.out_size)
		copied = task->file_request.out_size;
	memcpy(task->file_request.out, task->request.buffer, copied);
	if (data != 0)
		*data = task->file_request.out;
	if (size != 0)
		*size = copied;
	if (total != 0)
		*total = whole;
	result = whole > copied ? k_e_insufficient_buffer : result;
done:
	return result;
}

// Starts a signature check for an unencrypted package, saves the cabinet header from `data` and checks its fixed fields.
// The server receives the SHA-1 of the signed part and the signature. package_wait_signature waits for the reply in task->request.
//
// The storage server puts its own header, s_file_head, before the package. If present, this header must be complete, identify a cabinet
// and have zero at offset 0x19. Otherwise the function returns k_storage_wrong_packing. It returns k_e_invalid_data for a bad fixed field,
// the request error if the signature check fails to start, or 0 on success.
// @retail 0x3c71b6
HRESULT c_client::package_check_plain_head(s_install *task, const byte *data)
{
	HRESULT result;
	s_sha sha;
	if (task->reply_used != 0 && task->reply != 0)
	{
		s_file_head *head = (s_file_head *)task->reply;
		if (task->reply_used != task->reply_size || head->packing != k_packing_cabinet || head->field_19 != 0)
		{
			result = k_storage_wrong_packing;
			goto done;
		}
	}
	{
		s_signature_check *check = &task->package.check;
		XcSHAInit_2d6f90(&sha);
		XcSHAUpdate_2d6f8a(&sha, data, k_signed_head_size);
		XcSHAFinal_2d6f84(&sha, check->digest);
		memcpy(check->signature, data + k_signature_offset, sizeof(check->signature));
	}
	result = web_request_init(k_service_signatures, k_check_method, "/xsig/VerifySignature.ashx", task->package.check_reply, k_check_reply_size,
		0, 0, (const byte *)&task->package.check, sizeof(task->package.check), k_check_timeout, task->event, &task->request, 0, 0);
	if (FAILED(result))
		goto done;
	result = package_check_head(&(task->package.head = *(const s_cabinet *)data));
	if (FAILED(result))
		goto done;
	return 0;
done:
	return result;
}
