// Online library: installing of a package: the checks of its head, the callbacks of the request that brings it, other servers,
// unpacking, and the end. Begin in package_steps.cpp: package_init fills in the task, package_run does one step for each state
// k_package_state_... The steps are in both files, each with the number of its state.
//
// A package is a cabinet that comes with one download (s_install is the download with the package after it). While it is installed,
// cache.xcd in its folder keeps the front of the cabinet and how far the installation has come, for another attempt that asks only for the
// rest. For a stored folder, storage_download first tries to delete it. The package is the task that the download runs before the request, after each
// received part, and at the end:
//   before   0 waits for the server list or the request for a plain package. 1 looks for a cache file.
//            With a usable cache, 2 reads it, 15 checks the file list and 5 finds the first file of the unfinished folder.
//            If that is the rest of a file from the folder before, 5 opens it too. Then 7 waits before the request. After a partial reply
//            11 opens the file, or goes on with the one that 5 has opened.
//            Without a cache file, 6 checks for an installed package. If it finds one, 7 skips the request and goes to the end.
//            Otherwise 1 runs again. With k_package_fresh the package starts at 1 and skips both checks.
//            For a full download, 3 waits for deletion of the old folder. Plain packages keep the folder and skip 3.
//            Then 4 creates the cache file and 7 waits before the request.
//   blocks   8 saves the front of the cabinet in the cache file. 15 checks its file list. For a plain package 9 waits for the signature check.
//            10 selects each file and unpacks its blocks. 11 opens the file, with help from 14 if its folder is missing.
//            12 writes the bytes and returns to 10. 13 saves the number of each new cabinet folder.
//   end      16, 18, 17; only 18 and 17 if the package was installed already, only 17 if a plain one has not changed
// A step returns 0 if it wants to be called again, k_online_done if the download has to go on (with more bytes, or with the request), or an
// error, which ends the installation. State 7 can also return k_request_not_needed: then the download sends no request, and only the end
// follows. There are two kinds of packages: encrypted ones with a list of servers, and plain ones (k_package_plain) from the storage server.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	int __stdcall XFormatUtilityDrive();
	int __stdcall XInstallContentSignaturesEx(dword title_id, const char *source_path, const char *directory, dword flags);
	int __stdcall XInstallContentSignaturesWithFileName(dword title_id, const char *source_path, const char *target_path, dword flags);
}

#define k_http_partial 206
#define k_http_range_not_satisfiable 416
#define k_cabinet_flags 7                  // the bits of s_cabinet.flags that are looked at; the lower two are for one of several cabinets
#define k_server_no_package 1              // s_request.server_result: the server does not know the package
#define k_block_head_size 8                // s_package.checksum, packed_size, unpacked_size
#define k_path_room 0x104                  // for the path of the folder of a package
#define k_key_length_most 0x4000           // of a public key, as XcPKGetKeyLen gives it

// s_cabinet_folder.method: how the folder is packed, and the size of the window as a power of 2
#define PACKING(method) ((method) & 15)
#define k_packing_lzx 3                    // and k_packing_none
#define WINDOW_BITS(method) (((method) >> 8) & 0x1f)

// flags of XInstallContentSignatures..., which sign the head of a signature file with the key of this console
#define k_signatures_unsigned 1            // it comes from the server and is not signed so yet
#define k_signatures_complete 2            // all files of the folder are there

extern "C" dword __stdcall XcPKGetKeyLen_36d212(const void *key);

// Returns true if the signature of this digest was made with the private half of `key`, and the key is not too long.
__forceinline bool is_signed(const byte *signature, const void *key, const byte *digest)
{
	return (XcPKGetKeyLen_36d212(key) & 0x7fffffff) <= k_key_length_most && XcVerifyPKCS1Signature_36d20c(signature, key, digest);
}

// Checks the fixed fields in the head of the cabinet: signature, version, a set of one, sizes of the reserved parts in head and
// folders. Returns 0 or k_e_invalid_data, as do the next checks.
// @retail 0x3b1165
HRESULT c_client::package_check_head(const s_cabinet *head)
{
	bool bad = head->signature != k_cabinet_signature || head->version != k_cabinet_version || (head->flags & k_cabinet_flags) != k_cabinet_has_extra
		|| head->number != 0 || head->head_extra != k_head_extra || head->folder_extra != sizeof(s_digest);
	if (bad)
		return k_e_invalid_data;
	return 0;
}

// Checks the signature over the head and its digest with the public key from the list of servers. What is signed is a SHA-1 of the size as a
// dword and of the bytes.
// @retail 0x3b11a5
HRESULT c_client::package_check_signature(const s_package *package, const byte *head, const byte *signature)
{
	byte context[sizeof(s_sha)];
	byte digest[k_digest_size];
	const void *key = package->public_key;
	dword size = k_signed_head_size;
	XcSHAInit_2d6f90(context);
	XcSHAUpdate_2d6f8a(context, &size, sizeof(size));
	XcSHAUpdate_2d6f8a(context, head, size);
	XcSHAFinal_2d6f84(context, digest);
	if (!is_signed(signature, key, digest))
		return k_e_invalid_data;
	return 0;
}

// Takes the keys and the servers from the answer to the question for servers. Returns an error of the request or of the server, k_e_not_found if
// the server does not know the package, or the result of package_read_server_list.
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
		if (status != k_http_ok)
		{
			result = request->server_result;
			if (SUCCEEDED(result))
				result = k_e_service_specific_error;
		}
		else if (request->server_result == k_server_no_package)
			result = k_e_not_found;
		else
			result = package_read_server_list(task, data, size);
	}
	return result;
}

// Takes the head of an encrypted package: checks the signature, decrypts the head and checks its hash and its fields.
// @retail 0x3b1298
HRESULT c_client::package_take_signed_head(s_install *task, const byte *data)
{
	s_package *package = &task->package;
	HRESULT result = package_check_signature(package, data, data + k_signature_offset);
	if (FAILED(result))
		goto done;
	memcpy(&package->head, data, sizeof(package->head));
	result = content_hash_start(package->key, sizeof(package->key), sizeof(package->head), 0, (const s_digest *)(data + k_head_digest_offset), &package->hash);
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

// Copies the list of folders and checks its hash. package->size becomes the size of the front of the cabinet, up to the bytes of the first
// folder: that part is kept in the cache file. Returns 0 or an error of the check.
// @retail 0x3b132b
HRESULT c_client::package_take_folders(s_install *task, const byte *data)
{
	HRESULT result;
	dword size = task->package.head.folder_count * sizeof(s_cabinet_folder);
	if (task->package.head.folder_count > k_most_folders)
		goto bad;
	memcpy(task->package.folders, data, size);
	result = content_hash_start(task->package.key, sizeof(task->package.key), size, task->package.plain, &task->package.head.folders_digest,
		&task->package.hash);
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
		goto bad;
	result = 0;
	goto done;
bad:
	result = k_e_invalid_data;
done:
	return result;
}

// Prepares a folder of the cabinet: a fresh hash over its bytes and a fresh unpacker. Returns k_e_invalid_data if there is no such folder.
// @retail 0x3b13de
HRESULT c_client::package_begin_folder(s_package *package, dword index)
{
	s_cabinet_folder *folder = &package->folders[index];
	if (index >= package->head.folder_count)
		return k_e_invalid_data;
	memset(&package->checksum, 0, k_block_head_size);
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

// Gives up what an earlier attempt has left and starts the package over. The cache file stays open for state 1, which closes it. As in the
// original the handle of the cache file replaces that of a file that state 5 has opened, which then stays open; it does not come to that
// here, because storage_download, which alone starts packages, first deletes the cache file of an earlier attempt, and so nothing is
// resumed.
// @retail 0x3b148c
void c_client::package_start_over(s_package *package)
{
	package->size = 0;
	package->position = 0;
	package->entry = 0;
	if (package->files.file != 0 && package->files.file != INVALID_HANDLE_VALUE)
	{
		package->file.file = package->files.file;
		package->files.file = INVALID_HANDLE_VALUE;
	}
	package->flags &= ~k_package_resumed;
	package->state = k_package_state_start;
}

// Writes a request for the next server of the list and returns k_request_again, or returns `error` if there is none or the request cannot be
// written (callback when the request has failed). A resumed package asks for the rest only, if the server's file is not newer than the
// cache file.
// @retail 0x3b14d3
HRESULT c_client::package_try_next_server(HRESULT error, s_install *task)
{
	s_package *package = &task->package;
	s_mirror *mirror = package->mirrors;
	qword time;
	qword *range_time;
	qword range_start;
	dword i;
	// from where on the package is wanted
	if (package->flags & k_package_resumed)
	{
		if (!GetFileTime(package->files.file, 0, 0, &time))
		{
			HRESULT_FROM_WIN32(GetLastError());         // the value is lost: the first error is returned
			goto done;
		}
		range_time = &time;
		range_start = package->folders[package->folder].offset;
	}
	else
	{
		range_time = 0;
		range_start = 0;
	}
	// the next server whose address can be read
	i = package->next_mirror;
	mirror += i;
	for (; i < package->mirror_count; i++, mirror++)
	{
		const char *path;
		dword path_length;
		dword length = mirror->length;
		if (SUCCEEDED(web_url_find_path(mirror->url, mirror->length, &path, &path_length)) && path != mirror->url && path_length != 0)
		{
			memcpy(package->url, path, path_length);
			package->url[path_length] = 0;
			if (SUCCEEDED(web_url_read_address(mirror->url, length - path_length, &task->address.address, &task->address.port)))
			{
				task->address.service = 0;
				task->address.zero = 0;
				package->next_mirror = i + 1;
				task->data.size = task->buffer_size;
				task->status = 0;
				task->server_result = 0;
				if (FAILED(web_request_print_get(task->address.service, package->url, task->address.address, (char *)task->data.data,
					&task->data.size, 0, 0, (const s_time *)range_time, range_start, 0)))
					goto done;
				return k_request_again;
			}
		}
	}
	package->next_mirror = package->mirror_count;
done:
	return error;
}

// Decides by the HTTP status of the answer how the package goes on (callback when the head of the answer has arrived).
//   200   the whole package comes, and what was resumed is given up; or a plain package has not changed, and there is nothing to install
//   206   the rest comes, as asked for
//   416   there is no rest: everything was there already
//   else  the next server is tried
// Returns 0, k_request_again or k_e_bad_net_resp. As in the original the cache file of a plain package that has not changed is closed here, but
// its handle stays, so that package_clean_up closes it once more: if the game has opened another file in between, that one may have got the same
// handle and is closed instead.
// @retail 0x3b1657
HRESULT c_client::package_answered(s_install *task)
{
	HRESULT result = 0;
	s_package *package = &task->package;
	switch (task->status)
	{
	case k_http_ok:
		if ((package->flags & k_package_plain) && task->server_result == k_storage_not_changed)
		{
			task->package.flags |= k_package_done;
			if (package->file.file != INVALID_HANDLE_VALUE && package->file.file != 0)
				CloseHandle(package->file.file);
			task->done = task->reply_used;
			task->total = task->reply_size;
			package->state = k_package_state_delete_cache;
			task->server_result = 0;
		}
		else
		{
			package->state = k_package_state_receive_head;
			if (package->flags & k_package_resumed)
				package_start_over(package);
		}
		break;
	case k_http_partial:
	{
		qword total = task->package.total;
		if (total > task->total)
		{
			task->done = total - task->total;
			task->total = total;
		}
		break;
	}
	case k_http_range_not_satisfiable:
		package->flags |= k_package_done;
		package->state = k_package_state_finish;
		break;
	default:
		result = package_try_next_server(k_e_bad_net_resp, task);
		break;
	}
	return result;
}

// Returns 1 when the download can hand the received bytes to the package. The HTTP header and any separate reply must both be complete.
// @retail 0x3b177c
long c_client::package_head_is_through(s_install *task)
{
	return task->head_state == 0;
}

// Returns 1 as long as the package needs more of the download, then 0 (callback).
// @retail 0x3b1790
long c_client::package_wants_more(s_install *task)
{
	return !task->package.done;
}

// State 9: waits for the server's word on the signature of a plain package. An error of the request ends the installation. As in the
// original an answer that calls the signature of the package bad is not taken as an error: the state stays as it is, nothing is
// installed, and the download ends with k_e_timeout after 30 seconds.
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
			task->package.state = k_package_state_unpack;
			result = 0;
		}
	}
	return result;
}

// Installs the content signatures, which the first folder has brought, so that the system can check the other files. `path` is room for a path.
// Returns false after an error, which goes into `result`.
__forceinline bool install_signatures(s_package *package, char *path, HRESULT &result)
{
	dword length = k_path_room;
	close_if_open(&package->file.file);
	length = k_path_room;
	result = online_content_get_folder(package->title_id, package->id, package->folder_path, package->place, &length, path);
	if (FAILED(result))
		return 0;
	if (!XInstallContentSignaturesEx(package->title_id, 0, path, k_signatures_unsigned))
		goto not_installed;
	if (package->flags & k_package_utility_drive)
	{
		length = 0x200;          // more than `path` has, see package_unpack
		result = online_content_get_path(package->title_id, package->id, package->folder_path, "target.xbx", package->place, &length, path);
		if (FAILED(result))
			return 0;
		if (!XInstallContentSignaturesWithFileName(package->title_id, 0, path, k_signatures_unsigned | k_signatures_complete))
			goto not_installed;
	}
	return 1;
not_installed:
	HRESULT error = HRESULT_FROM_WIN32(GetLastError());
	result = error;
	return 0;
}

// Ends the package after its last file: checks the hash of its last folder and closes the file. The result, k_online_done or an
// error, goes into `result`.
__forceinline void end_files(c_client *client, s_package *package, HRESULT &result)
{
	result = client->content_hash_check(&package->hash);
	if (FAILED(result))
		return;
	result = client->cabinet_files_end(&package->files);
	if (FAILED(result))
		return;
	package->flags |= k_package_done;
	close_if_open(&package->file.file);
	package->state = k_package_state_finish;
	result = k_online_done;
}

// State 10: makes the next bytes of a file ready in `output`, and state 12 writes them. If the last file is complete it first takes the next
// entry of the list of files; a new file is opened by state 11, which comes back to here. Then it unpacks the next block of the cabinet,
// unless bytes of the last one are left that belong to the new file.
//
// At the end of a folder of the cabinet its hash is checked, and state 13 notes that the next one begins. The first folder has the file with
// the content signatures: after it they are installed, so that the system can check the other files.
//
// Returns k_online_done if a block is not complete in the buffer, and at the end of the package.
//
// State 12 may leave less than a sector for the block that follows. What LZX unpacks goes after these bytes. As in the original a block that is
// not packed goes to the front of `output` and overwrites what state 12 has left there for it, and the number of these bytes is added anyway,
// so that the file comes out damaged; the cabinets of storage_upload.cpp leave no such bytes, because each file there begins with a new block
// of 32 KB. As in the original the path of the second signature file may be longer than the room for it, 0x200 bytes instead of 0x104; but that
// file is only written with k_package_utility_drive, which nothing sets.
// @retail 0x3b17f6
HRESULT c_client::package_unpack(s_install *task)
{
	HRESULT result = 0;
	s_package *package = &task->package;
	dword size;
	// Only for the compiler it also takes the number of the entry, which is not needed, and at the end the size of the window
	dword folder;
	const byte *data;
	char path[k_path_room];

	// the next file; without one the package is complete
	if (package->entry == 0)
	{
		result = cabinet_files_next(&package->files, &folder, &package->entry, &package->entry_name, &package->entry_name_length);
		if (FAILED(result))
			goto done;
		if (result == ERROR_IO_PENDING)
		{
			result = 0;
			goto done;
		}
		if (result == ERROR_NO_MORE_ITEMS)
		{
			end_files(this, package, result);
			goto done;
		}
		dword entry_size = package->entry->size;
		if (package->entry->attributes & k_file_continued)
		{
			package->size += entry_size;
			package->flags |= k_package_continued;
		}
		else
		{
			package->position = 0;
			package->size = entry_size;
			package->state = k_package_state_open_file;
		}

		// Check the old folder before starting a new one. When leaving the first folder, install the content signatures.
		// The utility drive also needs a complete signature file named target.xbx.
		folder = package->entry->folder;
		if (folder != package->folder)
		{
			result = content_hash_check(&package->hash);
			if (FAILED(result))
				goto done;
			if (package->folder == 0)
			{
				if (!install_signatures(package, path, result))
					goto done;
			}
			result = package_begin_folder(package, folder);
			if (FAILED(result))
				goto done;
			package->state = k_package_state_save_progress;
			goto done;
		}
		if (package->state != k_package_state_unpack)
			goto done;
	}

	// the head of the next block, if the last one is used up
	data = task->buffer;
	size = task->used;
	if (package->unpacked_size == 0)
	{
		if (size < k_block_head_size)
		{
			result = k_online_done;
			goto done;
		}
		result = content_hash_add(&package->hash, (byte *)data, k_block_head_size);
		if (FAILED(result))
			goto done;
		*(qword *)&package->checksum = *(const qword *)data;      // all three fields of the head
		size -= k_block_head_size;
		data += k_block_head_size;
		package->output_size = 0;
	}

	// its bytes, if they are all here
	if (package->output_size == 0)
	{
		if (size >= package->packed_size)
		{
			result = content_hash_add(&package->hash, (byte *)data, package->packed_size);
			if (FAILED(result))
				goto done;
			dword method = package->folders[package->folder].method;
			switch (PACKING(method))
			{
			case k_packing_none:
				memcpy(package->output, data, package->packed_size);
				package->output_size = package->packed_size;
				break;
			default:
				result = k_e_invalid_data;
				goto done;
			case k_packing_lzx:
				folder = 1 << WINDOW_BITS(method);             // here the size of the window
				if (folder > k_unpack_window || !lzx_unpack(&package->unpacker, package->unpacked_size, data, package->packed_size,
					package->output + package->block, &package->output_size) || package->unpacked_size != package->output_size)
				{
					result = k_e_invalid_data;
					goto done;
				}
				break;
			}
			// Count the bytes left from the previous block, less than one sector. They still precede the LZX output.
			// Consume the packed bytes and leave the rest of the download in the input buffer for the next block.
			package->output_size += package->block;
			package->block = 0;
			package->unpacked_size = (word)package->output_size;
			data += package->packed_size;
			size -= package->packed_size;
		}
		else
		{
			result = k_online_done;
			goto move;
		}
	}
	package->state = k_package_state_write_file;
move:
	task->used = size;
	memmove(task->buffer, data, size);
done:
	return result;
}

// State 14: waits until the folder for the next file is made; then state 11 tries once more to open the file.
// @retail 0x3b1bf7
HRESULT c_client::package_file_folder_made(s_install *task)
{
	HRESULT result = task_continue(&task->package.folder_task);
	if (result != 0 && SUCCEEDED(result))
	{
		result = 0;
		task->package.state = k_package_state_open_file;
	}
	return result;
}

// State 0: waits for the list of servers, or until the request for a plain package is put together.
// @retail 0x3b1c1e
HRESULT c_client::package_wait_servers(s_install *task)
{
	HRESULT result = task_continue(task->package.flags & k_package_plain ? task->file_request : &task->request);
	if (result == 0 || FAILED(result))
		return result;
	if (!(task->package.flags & k_package_plain))
	{
		result = package_take_servers(task);
		if (FAILED(result))
			return result;
	}
	else
		result = 0;
	task->package.state = k_package_state_start;
	return result;
}

// State 7: waits for wait_task, if there is one, then goes on with next_state. Returns k_online_done, so that the request is sent, or
// k_request_not_needed if the package is installed already: then only the last states follow. Returns 0 while it waits, or the error of the
// task.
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
	return task->package.next_state != k_package_state_wait_end ? k_online_done : k_request_not_needed;
}

// State 6 checks whether the package is already installed when there is no cache file. Loading the content signatures counts as proof.
// A plain package never counts as installed. If installation is needed, this step formats the utility drive when k_package_utility_drive
// is set and returns to state 1.
// @retail 0x3b1cba
HRESULT c_client::package_check_installed(s_install *task)
{
	void *signatures = 0;
	if (!task->package.plain)
	{
		dword size = sizeof(task->package.output);
		char *path = (char *)task->package.output;
		if (SUCCEEDED(online_content_get_folder(task->package.title_id, task->package.id, task->package.folder_path, task->package.place, &size, path)))
		{
			path[--size] = 0;           // without the last backslash
			signatures = XLoadContentSignaturesEx(0, path);
		}
	}
	if (signatures == 0)
	{
		task->package.flags |= k_package_not_installed;
		task->package.state = k_package_state_start;
		if (task->package.flags & k_package_utility_drive)
			XFormatUtilityDrive();
	}
	else
	{
		XCloseContentSignatures(signatures);
		task->package.next_state = k_package_state_wait_end;
		task->package.state = k_package_state_wait;
	}
	return 0;
}

// State 15: reads the list of files once to check its hash, then sets it to its beginning. If the list is damaged, the package starts over.
// @retail 0x3b1d61
HRESULT c_client::package_check_file_list(s_install *task)
{
	s_package *package = &task->package;
	dword size;
	HRESULT result = cabinet_files_check(&package->files);
	if (FAILED(result))
		goto started;
	if (result != 0)
		return 0;
	size = package->size - package->head.files_offset;
	result = cabinet_files_start(package->files.file, package->head.files_offset, package->head.file_count, package->flags & k_package_plain ? k_list_plain : 0,
		package->key, sizeof(package->key), size, 0, 0, &package->head.files_digest, package->event, &package->files);
started:
	if (SUCCEEDED(result))
	{
		if (package->flags & k_package_resumed)
			package->state = k_package_state_find_file;
		else
			package->state = package->flags & k_package_plain ? k_package_state_wait_signature : k_package_state_unpack;
	}
	else
		package_start_over(package);
	return 0;
}

// State 16: marks the content signatures as complete and closes the cache file.
// @retail 0x3b1e0f
HRESULT c_client::package_finish(s_install *task)
{
	char *path = (char *)task->package.output;
	dword size = sizeof(task->package.output);
	HRESULT result = online_content_get_folder(task->package.title_id, task->package.id, task->package.folder_path, task->package.place, &size, path);
	if (SUCCEEDED(result))
	{
		if (!XInstallContentSignaturesEx(task->package.title_id, 0, path, k_signatures_complete))
			result = HRESULT_FROM_WIN32(GetLastError());
		else
		{
			file_close(&task->package.files.file);
			result = 0;
			task->package.state = k_package_state_wait_end;
		}
	}
	return result;
}

// State 18: waits for end_task, if there is one: a task that has to end before the package may end. Goes on with state 17 then. Returns the
// error of that task if it fails, else 0.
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
	task->package.state = k_package_state_delete_cache;
done:
	return result;
}

// State 17: deletes the cache file. No error if there is none.
// @retail 0x3b1ed6
HRESULT c_client::package_delete_cache(s_install *task)
{
	file_close(&task->package.files.file);
	dword size = sizeof(task->package.path);
	HRESULT result = online_content_get_path(task->package.title_id, task->package.id, task->package.folder_path, k_cache_file,
		task->package.place, &size, task->package.path);
	if (SUCCEEDED(result))
	{
		if (!DeleteFileA(task->package.path))
		{
			dword error = GetLastError();
			if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
				return HRESULT_FROM_WIN32(error);
		}
		task->package.state = k_package_state_done;
		result = 0;
	}
	return result;
}

// Checks and takes the head. The signature of a plain package is checked by a server (state 9 waits for that), that of an encrypted one here.
// @retail 0x3b1f63
HRESULT c_client::package_take_head(s_install *task, const byte *data)
{
	if (task->package.plain)
		return package_check_plain_head(task, data);
	return package_take_signed_head(task, data);
}

// Closes the files and requests of the package and clears it. The memory belongs to the task around it. As in the original the folder task is
// cleared without its clean-up: if a folder is just being deleted, the search in it stays open; only an encrypted package deletes a folder,
// and nothing here starts one.
// @retail 0x3b1f84
void c_client::package_clean_up(s_install *task)
{
	s_package *package = &task->package;
	close_if_open(&package->file.file);
	file_close(&package->files.file);
	web_request_shut_down(&task->request);
	if (package->flags & k_package_counted)
	{
		package->flags &= ~k_package_counted;
		decrement(&install_count);
	}
	if (task->file_request != 0)
	{
		task_close(task->file_request);
		task->file_request = 0;
	}
	memset(package, 0, sizeof(*package));
}
