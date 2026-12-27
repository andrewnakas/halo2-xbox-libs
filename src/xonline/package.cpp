// Online library: installing of a package: the checks of its head, the callbacks of the request that brings it, other servers,
// unpacking, and the end. A package is a cabinet; while it is installed, cache.xcd in its folder keeps the head and how far the
// installation has come.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	int __stdcall XFormatUtilityDrive();
	int __stdcall XInstallContentSignaturesEx(dword, dword, const char *path, dword flags);
	int __stdcall XInstallContentSignaturesWithFileName(dword, dword, const char *path, dword flags);
}

#define HTTP_PARTIAL 206
#define HTTP_RANGE_NOT_SATISFIABLE 416
#define CABINET_VERSION 0x103

bool __stdcall function_36d20c(const byte *signature, const void *key, const byte *digest);   // XcVerifyPKCS1Signature
dword __stdcall function_36d212(const void *key);                                  // XcPKGetKeyLen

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

__forceinline bool is_signed(const byte *signature, const void *key, const byte *digest)
{
	return (function_36d212(key) & 0x7fffffff) <= 0x4000 && function_36d20c(signature, key, digest);
}

// Checks the fixed fields in the head of the cabinet: signature, version, a set of one, sizes of the reserved parts.
// @retail 0x3b1165
HRESULT c_client::package_check_head(const s_cabinet *head)
{
	bool bad = head->signature != 'FCSM' || head->version != CABINET_VERSION || (head->flags & 7) != 4 || head->number != 0
		|| head->head_extra != 0x158 || head->folder_extra != 0x1c;
	if (bad)
		return E_INVALID_DATA;
	return 0;
}

// Checks the signature over the first 0x7c bytes of the head with the public key from the list of servers.
// @retail 0x3b11a5
HRESULT c_client::package_check_signature(const s_package *package, const byte *head, const byte *signature)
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
		return E_INVALID_DATA;
	return 0;
}

// The answer to the question for servers has arrived: takes the keys and the servers from it.
// @retail 0x3b1229
HRESULT c_client::package_take_servers(s_install *task)
{
	dword status = 0;
	s_request *request = &task->request;
	byte *data;
	dword size;
	qword total;
	HRESULT result = web_request_get_results(request, &data, &size, 0, &total, &status, 0);
	if (SUCCEEDED(result))
	{
		if (status != HTTP_OK)
		{
			result = request->server_result;
			if (SUCCEEDED(result))
				result = E_SERVICE_ERROR;
		}
		else if (request->server_result == 1)
			result = E_NOT_FOUND;
		else
			result = package_read_server_list(task, data, size);
	}
	return result;
}

// Head of an encrypted package: checks the signature, decrypts the head and checks its hash and its fields.
// @retail 0x3b1298
HRESULT c_client::package_take_signed_head(s_install *task, const byte *data)
{
	s_package *package = &task->package;
	HRESULT result = package_check_signature(package, data, data + 0x80);
	if (FAILED(result))
		goto done;
	memcpy(&package->head, data, sizeof(package->head));
	result = content_hash_start(package->key, sizeof(package->key), sizeof(package->head), 0, (const s_digest *)(data + 0x60), &package->hash);
	if (FAILED(result))
		goto done;
	result = content_hash_add(&package->hash, (byte *)&package->head, sizeof(package->head));
	if (FAILED(result))
		goto done;
	result = content_hash_check(&package->hash);
	if (FAILED(result))
		goto done;
	result = package_check_head(&package->head);
	if (FAILED(result))
		goto done;
	return 0;
done:
	return result;
}

// Copies the list of folders and checks its hash. Up to the first folder reaches what is kept in the cache file.
// @retail 0x3b132b
HRESULT c_client::package_take_folders(s_install *task, const byte *data)
{
	HRESULT result;
	dword size = task->package.head.folder_count * sizeof(s_cabinet_folder);
	if (task->package.head.folder_count > 100)
		goto bad;
	memcpy(task->package.folders, data, size);
	result = content_hash_start(task->package.key, sizeof(task->package.key), size, task->package.plain, &task->package.head.folders_digest, &task->package.hash);
	if (FAILED(result))
		goto done;
	result = content_hash_add(&task->package.hash, (byte *)task->package.folders, size);
	if (FAILED(result))
		goto done;
	result = content_hash_check(&task->package.hash);
	if (FAILED(result))
		goto done;
	task->package.size = task->package.folders[0].offset;
	if (task->package.size < task->package.head.files_offset)
bad:
		result = E_INVALID_DATA;
	else
		result = 0;
done:
	return result;
}

// Prepares a folder of the cabinet: a fresh hash over its bytes and a fresh unpacker.
// @retail 0x3b13de
HRESULT c_client::package_begin_folder(s_package *package, dword index)
{
	s_cabinet_folder *folder = &package->folders[index];
	if (index >= package->head.folder_count)
		return E_INVALID_DATA;
	memset(&package->checksum, 0, 8);
	package->output_size = 0;
	package->block = 0;
	dword size = (index == package->head.folder_count - 1 ? package->head.size : folder[1].offset) - folder->offset;
	HRESULT result = content_hash_start(package->key, sizeof(package->key), size, package->plain, &folder->digest, &package->hash);
	if (FAILED(result))
		return result;
	lzx_reset(&package->unpacker);
	package->folder = index;
	package->folder_position = 0;
	return 0;
}

// Gives up what an earlier attempt has left and begins the package anew.
// @retail 0x3b148c
void c_client::package_start_over(s_package *package)
{
	package->size = 0;
	package->position = 0;
	package->entry = 0;
	if (package->files.file != 0 && package->files.file != (void *)-1)
	{
		package->file.file = package->files.file;
		package->files.file = (void *)-1;
	}
	package->flags &= ~PACKAGE_RESUMED;
	package->state = PACKAGE_STATE_START;
}

// Callback when the request has failed: writes a request for the next server of the list, or returns the error if there is
// none. A resumed package asks for the rest only.
// @retail 0x3b14d3
HRESULT c_client::package_try_next_server(HRESULT error, s_install *task)
{
	s_mirror *mirror = task->package.mirrors;
	qword time;
	qword *range_time;
	qword range_start;
	dword i;
	if (task->package.flags & PACKAGE_RESUMED)
	{
		if (!GetFileTime(task->package.files.file, 0, 0, &time))
		{
			HRESULT_FROM_WIN32(GetLastError());         // the value is lost: the first error is returned
			goto done;
		}
		range_time = &time;
		range_start = task->package.folders[task->package.folder].offset;
	}
	else
	{
		range_time = 0;
		range_start = 0;
	}
	i = task->package.next_mirror;
	mirror += i;
	for (; i < task->package.mirror_count; i++, mirror++)
	{
		const char *path;
		dword path_length;
		dword length = mirror->length;
		if (SUCCEEDED(web_url_find_path(mirror->url, mirror->length, &path, &path_length)) && path != mirror->url && path_length != 0)
		{
			memcpy(task->package.url, path, path_length);
			task->package.url[path_length] = 0;
			if (SUCCEEDED(web_url_read_address(mirror->url, length - path_length, &task->address.address, &task->address.port)))
			{
				task->address.service = 0;
				task->address.zero = 0;
				dword *next = &task->package.next_mirror;     // the two pointers are only for the compiler
				*next = i + 1;
				dword *request_size = &task->data.size;
				task->data.size = task->buffer_size;
				task->status = 0;
				task->server_result = 0;
				if (FAILED(web_request_print_get(task->address.service, task->package.url, task->address.address, (char *)task->data.data, request_size, 0, 0, (const s_time *)range_time, range_start, 0)))
					goto done;
				return REQUEST_AGAIN;
			}
		}
	}
	task->package.next_mirror = task->package.mirror_count;
done:
	return error;
}

// Callback when the head of the answer has arrived: decides by the HTTP status how the package goes on.
// @retail 0x3b1657
HRESULT c_client::package_answered(s_install *task)
{
	HRESULT result = 0;
	s_package *package = &task->package;
	switch (task->status)
	{
	case HTTP_OK:
		if ((package->flags & PACKAGE_PLAIN) && task->server_result == STORAGE_NOT_CHANGED)
		{
			task->package.flags |= PACKAGE_DONE;
			if (package->file.file != (void *)-1 && package->file.file != 0)
				CloseHandle(package->file.file);
			task->done = task->reply_used;
			task->total = task->reply_size;
			package->state = PACKAGE_STATE_DELETE_CACHE;
			task->server_result = 0;
		}
		else
		{
			package->state = PACKAGE_STATE_RECEIVE_HEAD;
			if (package->flags & PACKAGE_RESUMED)
				package_start_over(package);
		}
		break;
	case HTTP_PARTIAL:
	{
		qword total = task->package.total;
		if (total > task->total)
		{
			task->done = total - task->total;
			task->total = total;
		}
		break;
	}
	case HTTP_RANGE_NOT_SATISFIABLE:
		package->flags |= PACKAGE_DONE;
		package->state = PACKAGE_STATE_FINISH;
		break;
	default:
		result = package_try_next_server(E_BAD_NET_REPLY, task);
		break;
	}
	return result;
}

// Callback: true when the head of the answer is through, so that a received part can be handed to the package.
// @retail 0x3b177c
long c_client::package_head_is_through(s_install *task)
{
	return task->head_state == 0;
}

// Callback: true until the package is complete.
// @retail 0x3b1790
long c_client::package_wants_more(s_install *task)
{
	return !task->package.done;
}

// State 9: waits for the server's word on the signature of a plain package.
// @retail 0x3b17a5
HRESULT c_client::package_wait_signature(s_install *task)
{
	HRESULT result = task_continue(&task->request);
	if (result != 0)
	{
		HRESULT *results;
		dword count;
		result = package_get_signature_results(&task->request, &results, &count);
		if (SUCCEEDED(result) && count == 1 && SUCCEEDED(results[0]))
		{
			task->package.state = PACKAGE_STATE_UNPACK;
			result = 0;
		}
	}
	return result;
}

// State 10: takes the next entry of the list of files, or unpacks the next block. At the end of a folder its hash is checked;
// after the first folder the content signatures are installed.
// @retail 0x3b17f6
HRESULT c_client::package_unpack(s_install *task)
{
	HRESULT result = 0;
	s_package *package = &task->package;
	dword size;
	dword folder;
	const byte *data;
	char path[0x104];
	if (package->entry == 0)
	{
		result = cabinet_files_next(&package->files, &folder, &package->entry, &package->entry_name, (dword *)&package->entry_data);
		if (FAILED(result))
			goto done;
		if (result == ERROR_IO_PENDING)
		{
			result = 0;
			goto done;
		}
		if (result == ERROR_NO_MORE_ITEMS)
		{
			result = content_hash_check(&package->hash);
			if (FAILED(result))
				goto done;
			result = cabinet_files_end(&package->files);
			if (FAILED(result))
				goto done;
			package->flags |= PACKAGE_DONE;
			if (package->file.file != (void *)-1)
			{
				CloseHandle(package->file.file);
				package->file.file = (void *)-1;
			}
			package->state = PACKAGE_STATE_FINISH;
			result = ONLINE_DONE;
			goto done;
		}
		dword entry_size = package->entry->size;
		if (package->entry->attributes & FILE_CONTINUED)
		{
			package->size += entry_size;
			package->flags |= PACKAGE_CONTINUED;
		}
		else
		{
			package->position = 0;
			package->size = entry_size;
			package->state = PACKAGE_STATE_OPEN_FILE;
		}
		folder = package->entry->folder;
		if (folder != package->folder)
		{
			result = content_hash_check(&package->hash);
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
				result = online_content_get_folder(package->title_id, package->id, package->folder_path, package->place, &length, path);
				if (FAILED(result))
					goto done;
				if (!XInstallContentSignaturesEx(package->title_id, 0, path, 1))
					goto not_installed;
				if (package->flags & PACKAGE_UTILITY_DRIVE)
				{
					length = 0x200;
					result = online_content_get_path(package->title_id, package->id, package->folder_path, "target.xbx", package->place, &length, path);
					if (FAILED(result))
						goto done;
					if (!XInstallContentSignaturesWithFileName(package->title_id, 0, path, 3))
					{
not_installed:
						HRESULT error = HRESULT_FROM_WIN32(GetLastError());
						result = error;
						goto done;
					}
				}
			}
			result = package_begin_folder(package, folder);
			if (FAILED(result))
				goto done;
			package->state = PACKAGE_STATE_SAVE_PROGRESS;
			goto done;
		}
		if (package->state != PACKAGE_STATE_UNPACK)
			goto done;
	}
	data = task->buffer;
	size = task->used;
	if (package->unpacked_size == 0)
	{
		if (size < 8)
		{
			result = ONLINE_DONE;
			goto done;
		}
		result = content_hash_add(&package->hash, (byte *)data, 8);
		if (FAILED(result))
			goto done;
		*(qword *)&package->checksum = *(const qword *)data;
		size -= 8;
		data += 8;
		package->output_size = 0;
	}
	if (package->output_size == 0)
	{
		if (size >= package->packed_size)
		{
			result = content_hash_add(&package->hash, (byte *)data, package->packed_size);
			if (FAILED(result))
				goto done;
			dword method = package->folders[package->folder].method;
			switch (method & 15)
		{
		case 0:                                        // not packed
			memcpy(package->output, data, package->packed_size);
			package->output_size = package->packed_size;
			break;
		default:
			result = E_INVALID_DATA;
			goto done;
		case 3:                                        // LZX
			folder = 1 << ((method >> 8) & 0x1f);          // here the size of the window
			if (folder > 0x8000 || !lzx_unpack(&package->unpacker, package->unpacked_size, data, package->packed_size, package->output + package->block, &package->output_size) || package->unpacked_size != package->output_size)
			{
				result = E_INVALID_DATA;
				goto done;
			}
			break;
		}
		package->output_size += package->block;
			package->block = 0;
			package->unpacked_size = (word)package->output_size;
			data += package->packed_size;
			size -= package->packed_size;
		}
		else
		{
			result = ONLINE_DONE;
			goto move;
		}
	}
	package->state = PACKAGE_STATE_WRITE_FILE;
move:
	task->used = size;
	memmove(task->buffer, data, size);
done:
	return result;
}

// State 14: the folder of the next file is made; opens the file again.
// @retail 0x3b1bf7
HRESULT c_client::package_file_folder_made(s_install *task)
{
	HRESULT result = task_continue(&task->package.folder_task);
	if (result != 0 && SUCCEEDED(result))
	{
		result = 0;
		task->package.state = PACKAGE_STATE_OPEN_FILE;
	}
	return result;
}

// State 0: waits for the list of servers, or until the request for a plain package is put together.
// @retail 0x3b1c1e
HRESULT c_client::package_wait_servers(s_install *task)
{
	HRESULT result = task_continue(task->package.flags & PACKAGE_PLAIN ? task->file_request : &task->request);
	if (result == 0 || FAILED(result))
		return result;
	if (!(task->package.flags & PACKAGE_PLAIN))
	{
		result = package_take_servers(task);
		if (FAILED(result))
			return result;
	}
	else
		result = 0;
	task->package.state = PACKAGE_STATE_START;
	return result;
}

// State 7: waits for the other task, if there is one, then goes on with the next state. No request is sent if nothing is left
// to do.
// @retail 0x3b1c78
HRESULT c_client::package_wait(s_install *task)
{
	if (task->package.wait_task != 0)
	{
		HRESULT result = task_continue(task->package.wait_task);
		if (result == 0 || FAILED(result))
			return result;
	}
	task->package.state = task->package.next_state;
	return task->package.next_state != PACKAGE_STATE_WAIT_END ? ONLINE_DONE : REQUEST_NOT_NEEDED;
}

// State 6: there is no cache file. If the content signatures can be loaded the package is installed already; otherwise begins
// to install it.
// @retail 0x3b1cba
HRESULT c_client::package_check_installed(s_install *task)
{
	void *signatures = 0;
	if (!task->package.plain)
	{
		dword size = 0x8200;
		char *path = (char *)task->package.output;
		if (SUCCEEDED(online_content_get_folder(task->package.title_id, task->package.id, task->package.folder_path, task->package.place, &size, path)))
		{
			path[--size] = 0;
			signatures = XLoadContentSignaturesEx(0, path);
		}
	}
	if (signatures == 0)
	{
		task->package.flags |= PACKAGE_NOT_INSTALLED;
		task->package.state = PACKAGE_STATE_START;
		if (task->package.flags & PACKAGE_UTILITY_DRIVE)
			XFormatUtilityDrive();
	}
	else
	{
		XCloseContentSignatures(signatures);
		task->package.next_state = PACKAGE_STATE_WAIT_END;
		task->package.state = PACKAGE_STATE_WAIT;
	}
	return 0;
}

// State 15: reads the list of files once to check its hash, then sets it to its beginning.
// @retail 0x3b1d61
HRESULT c_client::package_check_file_list(s_install *task)
{
	s_package *package = &task->package;
	dword size;
	HRESULT result = cabinet_files_check(&package->files);
	if (FAILED(result))
		goto failed;
	if (result != 0)
		goto done;
	size = package->size - package->head.files_offset;
	result = cabinet_files_start(package->files.file, package->head.files_offset, package->head.file_count, package->flags & PACKAGE_PLAIN ? 4 : 0,
		package->key, sizeof(package->key), size, 0, 0, &package->head.files_digest, package->event, &package->files);
	if (SUCCEEDED(result))
	{
		if (package->flags & PACKAGE_RESUMED)
			package->state = PACKAGE_STATE_FIND_FILE;
		else
			package->state = package->flags & PACKAGE_PLAIN ? PACKAGE_STATE_WAIT_SIGNATURE : PACKAGE_STATE_UNPACK;
	}
	else
	{
failed:
		package_start_over(package);
	}
done:
	return 0;
}

// State 16: marks the content signatures as complete and closes the cache file.
// @retail 0x3b1e0f
HRESULT c_client::package_finish(s_install *task)
{
	char *path = (char *)task->package.output;
	dword size = 0x8200;
	HRESULT result = online_content_get_folder(task->package.title_id, task->package.id, task->package.folder_path, task->package.place, &size, path);
	if (SUCCEEDED(result))
	{
		if (!XInstallContentSignaturesEx(task->package.title_id, 0, path, 2))
			result = HRESULT_FROM_WIN32(GetLastError());
		else
		{
			file_close((void **)&task->package.files);
			result = 0;
			task->package.state = PACKAGE_STATE_WAIT_END;
		}
	}
	return result;
}

// State 18: waits for the task that has to end before the package may end.
// @retail 0x3b1ea9
HRESULT c_client::package_wait_end(s_install *task)
{
	HRESULT result = 0;
	if (task->package.end_task != 0)
	{
		result = task_continue(task->package.end_task);
		if (result == 0 || FAILED(result))
			goto done;
		result = 0;
	}
	task->package.state = PACKAGE_STATE_DELETE_CACHE;
done:
	return result;
}

// State 17: deletes the cache file.
// @retail 0x3b1ed6
HRESULT c_client::package_delete_cache(s_install *task)
{
	file_close((void **)&task->package.files);
	dword size = 0x200;
	HRESULT result = online_content_get_path(task->package.title_id, task->package.id, task->package.folder_path, "cache.xcd", task->package.place, &size, task->package.path);
	if (SUCCEEDED(result))
	{
		if (!DeleteFileA(task->package.path))
		{
			dword error = GetLastError();
			if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
				return HRESULT_FROM_WIN32(error);
		}
		task->package.state = PACKAGE_STATE_DONE;
		result = 0;
	}
	return result;
}

// Checks and takes the head: a plain package is checked by a server, an encrypted one here.
// @retail 0x3b1f63
HRESULT c_client::package_take_head(s_install *task, const byte *data)
{
	if (task->package.plain)
		return package_check_plain_head(task, data);
	return package_take_signed_head(task, data);
}

// Closes the files and requests of the package and clears it.
// @retail 0x3b1f84
void c_client::package_clean_up(s_install *task)
{
	s_package *package = &task->package;
	if (package->file.file != (void *)-1)
	{
		CloseHandle(package->file.file);
		package->file.file = (void *)-1;
	}
	file_close((void **)&package->files);
	web_request_shut_down(&task->request);
	if (package->flags & PACKAGE_COUNTED)
	{
		package->flags &= ~PACKAGE_COUNTED;
		decrement(&install_count);
	}
	if (task->file_request != 0)
	{
		task_close(task->file_request);
		task->file_request = 0;
	}
	memset(package, 0, sizeof(*package));
}
