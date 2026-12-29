// Online library: installing of a package: receiving the head, the cache file and how it is used again, writing the files, and the
// start of it all. Begin with package_init and package_run at the end of the file; the head of package.cpp says what a package is and in
// which order the steps come.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	dword __stdcall SetFilePointer(void *, long, long *, dword);
}

// CreateFile
#define k_generic_read_write 0xc0000000
#define k_share_read 1
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define OPEN_ALWAYS 4
#define k_file_direct 0x60000080               // FILE_FLAG_OVERLAPPED, FILE_FLAG_NO_BUFFERING, FILE_ATTRIBUTE_NORMAL
#define k_file_in_order 0x8000000              // FILE_FLAG_SEQUENTIAL_SCAN

#define k_front_most (k_folders_offset + k_most_folders * sizeof(s_cabinet_folder))   // of a package: up to the end of 100 folders
#define k_grow_step 0x200000                   // files grow in steps of 2 MB

extern install_callback const g_online_package_steps[k_package_state_done];       // the steps of the package, by its state

// Adds one to the value, in one step that no other thread can interrupt. Returns the new value.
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

// Starts to delete a folder with everything in it. `size` is the length of the path; `buffer` holds one name.
__forceinline HRESULT c_client::delete_folder(const char *path, dword size, void *buffer, dword buffer_size, void *event, s_folder_task *task)
{
	return folder_task_init(k_folder_delete, (char *)path, size, buffer_size, (char *)buffer, 0, 0, 0, event, task);
}

// Starts to make the folder for a file, whose name is the last part of the path.
__forceinline HRESULT c_client::make_folder(const char *path, dword size, void *event, s_folder_task *task)
{
	return folder_task_init(k_folder_make, (char *)path, size, 0, 0, k_make_without_last, 0, 0, event, task);
}

// Prepares to read the list of files, `size` bytes, out of the cache file, with the memory for unpacked bytes as the buffer.
__forceinline HRESULT c_client::start_file_list(s_package *package, dword size)
{
	return cabinet_files_start(package->file.file, package->head.files_offset, package->head.file_count, package->flags & k_package_plain ? k_list_plain : 0,
		package->key, sizeof(package->key), size, package->output, sizeof(package->output), &package->head.files_digest, package->event, &package->files);
}

// Callback when the request is closed: cleans up the package.
// @retail 0x3b201f
void c_client::package_close(s_install *task)
{
	package_clean_up(task);
}

// State 8: receives the front of the cabinet (head, list of folders, list of files), checks head and folders and writes all into the cache
// file; state 15 checks the list of files. The first time package->size is 0, later the size of the front. k_e_invalid_data if the sizes do
// not fit, else the errors of the checks and of the disk.
// @retail 0x3b2024
HRESULT c_client::package_receive_head(s_install *task)
{
	HRESULT result;
	s_package *package = &task->package;
	dword size;
	if (package->size == 0)
	{
		dword needed = k_front_most;
		if (task->total < needed)
			needed = (dword)task->total;
		if (task->used < needed)
			return k_online_done;
		result = package_take_head(task, task->buffer);
		if (FAILED(result))
			return result;
		if ((dword)task->total != package->head.size)
			return k_e_invalid_data;
		result = package_take_folders(task, task->buffer + k_folders_offset);
		if (FAILED(result))
			return result;
		if (package->size > task->total)
			return k_e_invalid_data;
		*(dword *)(task->buffer + k_progress_offset) = 0;
		result = file_set_size(package->file.file, WHOLE_SECTORS(package->size));
		if (FAILED(result))
			return result;
	}
	if (package->flags & k_package_writing)
	{
		s_transfer *file = &package->file;
		result = task_continue(file);
		if (result != 0)
		{
			package->flags &= ~k_package_writing;
			if (FAILED(result))
				return result;
			result = file_transfer_get_result(file, &size, 0);
			if (FAILED(result))
				return result;
			task->used -= package->block;
			memmove(task->buffer, task->buffer + package->block, task->used);
			size += package->position;
			package->position += package->block;
			if (size >= package->size)
			{
				result = package_begin_folder(package, 0);
				if (FAILED(result))
					return result;
				size = package->size - package->head.files_offset;
				result = start_file_list(package, size);
				if (FAILED(result))
					return result;
				package->file.file = k_invalid_handle;     // package->files has it now
				package->state = k_package_state_check_file_list;
				if (task->used != 0)
					return 0;
			}
			return k_online_done;
		}
	}
	if (!(package->flags & k_package_writing))
	{
		dword bytes;
		s_transfer *file = &package->file;
		if (package->position + task->used >= package->size)
		{
			package->block = package->size - package->position;
			bytes = WHOLE_SECTORS(package->block);
		}
		else
		{
			bytes = task->used & ~k_sector_mask;
			package->block = bytes;
		}
		file_transfer_init(file->file, task->buffer, bytes, at_position(package->position), package->event, file);
		result = file_transfer_start(file, k_file_write);
		if (FAILED(result))
			return result;
		package->flags |= k_package_writing;
	}
	return 0;
}

// State 11: opens the target of the next entry, makes its folder if there is none (state 14 comes back to here), and sets the length of the
// file; one that has to grow by more than 2 MB only grows by so much, from the end of its last sector on. An entry that goes on with a file
// (k_file_continued) needs it open; E_FAIL if it is not. Else the errors of the system.
// @retail 0x3b22c5
HRESULT c_client::package_open_file(s_install *task)
{
	s_package *package = &task->package;
	HRESULT result;
	s_large present;
	if (!(package->entry->attributes & k_file_continued))
	{
		if (package->file.file != k_invalid_handle)
		{
			CloseHandle(package->file.file);
			package->file.file = k_invalid_handle;
		}
		dword place = package->place;
		dword size = sizeof(package->path);
		result = online_content_get_path(package->title_id, package->id, package->folder_path, package->entry_name, place, &size, package->path);
		if (FAILED(result))
			return result;
		package->file.file = CreateFileA(package->path, k_generic_read_write, k_share_read, 0, OPEN_ALWAYS, k_file_direct | k_file_in_order, 0);
		if (package->file.file == k_invalid_handle)
		{
			dword error = GetLastError();
			if (error == ERROR_PATH_NOT_FOUND)
			{
				result = make_folder(package->path, size, package->event, &package->folder_task);
				if (FAILED(result))
					return result;
				package->state = k_package_state_make_file_folder;
				return 0;
			}
			return HRESULT_FROM_WIN32(error);
		}
	}
	else if (package->file.file == k_invalid_handle)
		return E_FAIL;
	if (!GetFileSizeEx(package->file.file, &present))
		return HRESULT_FROM_WIN32(GetLastError());
	dword wanted = WHOLE_SECTORS(package->size);
	if ((int64)present.value < wanted && wanted - present.low > k_grow_step)
		wanted = WHOLE_SECTORS(present.low) + k_grow_step;
	result = file_set_size(package->file.file, wanted);
	if (FAILED(result))
		return result;
	package->allocated = wanted;
	package->state = k_package_state_unpack;
	return 0;
}

// State 12: writes the unpacked bytes, whole sectors as long as the file goes on; what is left moves to the front of `output`, for the next
// block to follow it (but see package_unpack). A complete file is cut to its length. If the next file begins in the same block, state 10
// comes back with the rest of it. Returns 0 or an error of the disk.
// @retail 0x3b2460
HRESULT c_client::package_write_file(s_install *task)
{
	s_package *package = &task->package;
	s_transfer *file = &package->file;
	HRESULT result;
	if (package->flags & k_package_writing)
	{
		dword written;
		result = task_continue(file);
		if (result == 0)
			return 0;
		package->flags &= ~k_package_writing;
		if (FAILED(result))
			return result;
		result = file_transfer_get_result(file, &written, 0);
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
				result = file_set_size(package->file.file, package->size);
				if (FAILED(result))
					return result;
			}
			package->entry = 0;
		}
		else
			package->unpacked_size = 0;
		package->state = k_package_state_unpack;
		return 0;
	}
	dword bytes = package->output_size;
	if (bytes >= package->size - package->position)
	{
		package->block = package->size - package->position;
		bytes = WHOLE_SECTORS(package->block);
	}
	else
	{
		bytes &= ~k_sector_mask;
		package->block = bytes;
	}
	if (package->allocated < package->position + bytes)
	{
		dword wanted = WHOLE_SECTORS(package->size);
		if (wanted - package->allocated > k_grow_step)
			wanted = package->allocated + k_grow_step;
		result = file_set_size(package->file.file, wanted);
		if (FAILED(result))
			return result;
		package->allocated = wanted;
	}
	file_transfer_init(file->file, package->output, bytes, at_position(package->position), package->event, file);
	result = file_transfer_start(file, k_file_write);
	if (FAILED(result))
		return result;
	package->flags |= k_package_writing;
	return 0;
}

// State 3: when the old folder is deleted, begins to make the folder for the cache file.
// @retail 0x3b260d
HRESULT c_client::package_old_deleted(s_install *task)
{
	s_package *package = &task->package;
	HRESULT result = task_continue(&package->folder_task);
	if (result == 0 || FAILED(result))
		return result;
	{
		dword size = sizeof(package->path);
		result = online_content_get_path(package->title_id, package->id, package->folder_path, k_cache_file, package->place, &size, package->path);
		if (SUCCEEDED(result))
		{
			result = make_folder(package->path, size, package->event, &package->folder_task);
			if (SUCCEEDED(result))
			{
				package->next_state = k_package_state_receive_head;
				package->state = k_package_state_make_folder;
			}
		}
	}
	return result;
}

// State 4: when the folder is made, creates the cache file.
// @retail 0x3b26ac
HRESULT c_client::package_create_cache(s_install *task)
{
	s_package *package = &task->package;
	HRESULT result = task_continue(&package->folder_task);
	if (result == 0 || FAILED(result))
		goto done;
	result = 0;
	package->file.file = CreateFileA(package->path, k_generic_read_write, k_share_read, 0, CREATE_ALWAYS, k_file_direct, 0);
	if (package->file.file == k_invalid_handle)
	{
		result = HRESULT_FROM_WIN32(GetLastError());
		goto done;
	}
	package->next_state = k_package_state_receive_head;
	package->state = k_package_state_wait;
done:
	return result;
}

// State 1: looks for the cache file of an earlier attempt and begins to read its front; with k_package_fresh it does not look. If there is no
// such file, state 6 sees first whether the package is installed, and comes back to here if not. Then the whole package is needed: this
// writes the request for it and begins to delete the old folder. For a plain package the caller has written the request, and the old folder
// stays; this begins to make the folder, if there is none.
// @retail 0x3b2731
HRESULT c_client::package_look_for_cache(s_install *task)
{
	s_package *package = &task->package;
	s_transfer *file = &package->file;
	dword size = sizeof(package->path);
	s_large present;
	HRESULT result = online_content_get_path(package->title_id, package->id, package->folder_path, k_cache_file,
		package->place, &size, package->path);
	if (FAILED(result))
		goto done;

	// the cache file of an earlier attempt
	if (!(package->flags & k_package_fresh))
	{
		if (file->file != 0 && file->file != k_invalid_handle)     // state 1 again: package_start_over has given the cache file up
			goto next;
		file->file = CreateFileA(package->path, k_generic_read_write, k_share_read, 0, OPEN_EXISTING, k_file_direct | k_file_in_order, 0);
		if (file->file != k_invalid_handle)
		{
			if (GetFileSizeEx(file->file, &present))
			{
				if (present.low > k_folders_offset)
				{
					package->size = k_front_most;
					if (present.low < k_front_most)
						package->size = present.low;
					file_transfer_init(file->file, package->output, WHOLE_SECTORS(package->size), at_position(0), package->event, file);
					result = file_transfer_start(file, k_file_read);
					if (FAILED(result))
						goto done;
					package->flags |= k_package_resumed;
					package->state = k_package_state_read_cache;
				}
				goto next;
			}
		}
		else
		{
			dword error = GetLastError();
			if ((error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) && !(package->flags & k_package_not_installed))
			{
				package->state = k_package_state_check_installed;
				goto done;
			}
		}
	}
	package->flags &= ~k_package_resumed;
	result = 0;

	// there is none that can be used: the whole package
next:
	if (!(package->flags & k_package_resumed))
	{
		if (file->file != k_invalid_handle)
		{
			CloseHandle(file->file);
			file->file = k_invalid_handle;
		}
		if (!(package->flags & k_package_plain))
		{
			task->data.size = task->buffer_size;
			task->data.data = task->buffer;
			result = web_request_print_get(task->address.service, package->url, task->address.address, (char *)task->buffer, &task->data.size, 0, 0, 0, 0, 0);
			if (FAILED(result))
				goto done;
			size = sizeof(package->path);
			result = online_content_get_folder(package->title_id, package->id, package->folder_path,
				package->place, &size, package->path);
			if (FAILED(result))
				goto done;
			result = delete_folder(package->path, size, package->output, sizeof(package->path), package->event, &package->folder_task);
			if (FAILED(result))
				goto done;
			package->state = k_package_state_delete_old;
		}
		else
		{
			size = sizeof(package->path);
			result = online_content_get_path(package->title_id, package->id, package->folder_path, k_cache_file,
				package->place, &size, package->path);
			if (FAILED(result))
				goto done;
			result = make_folder(package->path, size, package->event, &package->folder_task);
			if (FAILED(result))
				goto done;
			package->next_state = k_package_state_receive_head;
			package->state = k_package_state_make_folder;
		}
	}
done:
	return result;
}

// State 2: checks head and folders in the cache file and writes the request for the rest, from the folder that was not finished. If anything
// is wrong the package starts over with state 1. Always 0.
// @retail 0x3b2a0a
HRESULT c_client::package_resume(s_install *task)
{
	byte *data = 0;
	s_package *package = &task->package;
	dword size;
	dword folder;
	qword time;
	HRESULT result = task_continue(&package->file);
	if (result == 0)
		goto done;
	if (FAILED(result))
		goto failed;
	result = file_transfer_get_result(&package->file, &size, (void **)&data);
	if (FAILED(result))
		goto failed;
	result = package_take_head(task, data);
	if (FAILED(result))
		goto failed;
	result = package_take_folders(task, data + k_folders_offset);
	if (FAILED(result))
		goto failed;
	folder = *(dword *)(data + k_progress_offset);
	if (folder >= package->head.folder_count || folder >= k_most_folders)
		goto failed;
	result = package_begin_folder(package, folder);
	if (FAILED(result))
		goto failed;
	if (!GetFileTime(package->file.file, 0, 0, &time))
	{
		result = HRESULT_FROM_WIN32(GetLastError());
		goto failed;
	}
	size = package->size - package->head.files_offset;
	result = start_file_list(package, size);
	if (FAILED(result))
		goto failed;
	package->file.file = k_invalid_handle;                  // package->files has it now
	task->data.size = task->buffer_size;
	task->data.data = task->buffer;
	result = web_request_print_get(task->address.service, package->url, task->address.address, (char *)task->buffer, &task->data.size, 0, 0, (const s_time *)&time, at_position(package->folders[folder].offset).value, 0);
	if (FAILED(result))
		goto failed;
	package->state = k_package_state_check_file_list;
	goto done;
failed:
	package_start_over(package);
	result = 0;
done:
	return result;
}

// State 5: a resumed package looks in the list of files for the first one of its folder. If that is a part of a file, opens the file, which
// must be there, and goes to the place of the part. If anything is wrong the package starts over with state 1. Always 0.
// @retail 0x3b2b92
HRESULT c_client::package_find_file(s_install *task)
{
	s_package *package = &task->package;
	dword unused;
	HRESULT result = cabinet_files_next(&package->files, &unused, &package->entry, &package->entry_name, &package->entry_name_length);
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
	if (package->entry->attributes & k_file_continued)
	{
		dword offset = package->entry->time << 16 | package->entry->date;     // the place in the file
		dword size = sizeof(package->path);
		if (FAILED(online_content_get_path(package->title_id, package->id, package->folder_path, package->entry_name, package->place, &size, package->path)))
			goto failed;
		package->file.file = CreateFileA(package->path, k_generic_read_write, k_share_read, 0, OPEN_EXISTING, k_file_direct | k_file_in_order, 0);
		if (package->file.file == k_invalid_handle)
			goto failed;
		if (SetFilePointer(package->file.file, offset, 0, 0) == -1)
			goto failed;
		package->size += offset;
		package->position += offset;
	}
	package->next_state = k_package_state_open_file;
	package->state = k_package_state_wait;
	return 0;
failed:
	package_start_over(package);
	return 0;
}

// State 13: writes the number of the folder that begins now into the cache file: reads its first sector, changes it and writes it back.
// Returns 0, an error of the disk, or k_e_invalid_data if less than a sector could be read.
// @retail 0x3b2cbb
HRESULT c_client::package_save_progress(s_install *task)
{
	s_package *package = &task->package;
	HRESULT result;
	s_transfer *target = &package->files.transfer;
	byte *data = (byte *)package->path;                 // has room for a sector
	dword size;
	if (package->flags & k_package_reading)
	{
		result = task_continue(target);
		if (result == 0)
			return 0;
		package->flags &= ~k_package_reading;
		if (FAILED(result))
			return result;
		result = file_transfer_get_result(target, &size, (void **)&data);
		if (FAILED(result))
			return result;
		if (size != k_sector_size)
			return k_e_invalid_data;
		*(dword *)(data + k_progress_offset) = package->folder;
		file_transfer_init(target->file, data, k_sector_size, at_position(0), package->event, target);
		result = file_transfer_start(target, k_file_write);
		if (FAILED(result))
			return result;
		package->flags |= k_package_writing;
	}
	else if (package->flags & k_package_writing)
	{
		result = task_continue(target);
		if (result == 0)
			return 0;
		package->flags &= ~k_package_writing;
		if (FAILED(result))
			return result;
		result = file_transfer_get_result(target, &size, (void **)&data);
		if (FAILED(result))
			return result;
		if (package->flags & k_package_continued)
		{
			package->state = k_package_state_unpack;
			package->flags &= ~k_package_continued;
		}
		else
			package->state = k_package_state_open_file;
	}
	else
	{
		file_transfer_init(target->file, data, k_sector_size, at_position(0), package->event, target);
		result = file_transfer_start(target, k_file_read);
		if (FAILED(result))
			return result;
		package->flags |= k_package_reading;
	}
	return 0;
}

// Run of the package: does the step for its state. After an error the package is cleaned up and stays at the end. Returns what the step
// returns; at the end the result of the download, or k_online_done if that is good.
// @retail 0x3b2e12
HRESULT c_client::package_run(s_package *package)
{
	HRESULT result = 0;
	s_install *task = (s_install *)((byte *)package - (dword)&((s_install *)0)->package);   // the download that has this package
	long state = task->package.state;
	if (task->package.state < k_package_state_done)
		result = (this->*g_online_package_steps[state])(task);
	else if (task->package.state != k_package_state_done)
		result = E_FAIL;
	if (FAILED(result))
	{
		package_clean_up(task);
		task->result = result;
		task->package.state = k_package_state_done;
	}
	if (task->package.state == k_package_state_done)
	{
		result = task->result;
		if (SUCCEEDED(result))
			result = k_online_done;
	}
	if (state != task->package.state)
		task->started = GetTickCount();
	return result;
}

// Prepares a package and the download that brings it; the caller starts it with web_download_start. The download runs the package before it
// starts, after each received part and at the end. `place`, the title and the id of the package, in two halves, name its folder (see
// online_content_get_folder); with k_place_given the caller sets package.folder_path afterwards. `flags` are k_package_.., `timeout` is in ms.
// wait_task and end_task are addresses of tasks, or 0: the package waits for the first before the request, for the second before the end.
// Returns 0 or the error of web_request_make_event.
// @retail 0x3b2e89
HRESULT c_client::package_init(s_install *task, dword method, dword title_id, dword id_low, dword id_high, dword place, dword flags, dword timeout, dword wait_task, dword end_task, void *event)
{
	HRESULT result;
	memset(task, 0, sizeof(s_install));
	s_package *package = &task->package;
	task_init(task);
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
	result = web_request_make_event(task, &event);
	if (FAILED(result))
	{
		package_clean_up(task);
		goto done;
	}
	task_init(package);
	package->event = event;
	package->title_id = title_id;
	package->id_low = id_low;
	package->id_high = id_high;
	package->place = place;
	package->run = &c_client::package_run;
	package->state = k_package_state_wait_servers;
	package->next_state = k_package_state_done;
	package->total = 0;
	package->needed_clusters = 0;
	package->mirror_count = 0;
	package->next_mirror = 0;
	package->flags = flags;
	package->wait_task = (void *)wait_task;
	package->end_task = (void *)end_task;
	if (flags & k_package_fresh)
		package->state = k_package_state_start;
	task->download.failed = (HRESULT (c_client::*)(HRESULT, s_web_request *))&c_client::package_try_next_server;
	task->download.answered = (download_step)&c_client::package_answered;
	task->download.full = (download_step)&c_client::package_head_is_through;
	task->download.more = (download_step)&c_client::package_wants_more;
	task->download.notify = 0;
	task->download.close = (download_step)&c_client::package_close;
	task->download.before = (s_task *)package;
	task->download.block = (s_task *)package;
	task->download.after = (s_task *)package;
	lzx_init(package->window, k_unpack_window, &package->unpacker);
	if (!(package->flags & k_package_counted))
	{
		increment(&install_count);
		package->flags |= k_package_counted;
	}
done:
	return result;
}
