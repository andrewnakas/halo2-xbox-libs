// Online library: sending the files of a folder to the storage server. The files are put into a cabinet, a file "$.$$$" in the same folder,
// which is signed and sent; nothing is compressed. Begin with storage_upload_folder_start; storage_upload_step then calls one function for
// each step, _step_list to _step_clean_up, and storage_upload_close ends the task. The functions are in the order of the executable:
// steps 4 and 6 are at the end of the file.
//
// The cabinet: head and signature (0x180 bytes), the list of two folders, the list of files, zeros up to the first folder; the first
// folder is the signature file of the files, the second, from a whole sector on, the files one after the other. The data of
// a folder are in blocks of up to 32 KB, each with a head of 8 bytes. The files are read and the blocks written without buffers of the
// system, so whole sectors at a time; everything else goes through a second handle.
//
// A step that has done its work sets task->step to the next one and returns 0; 0 also means that it still waits. An error ends the task, and
// storage_upload_step cleans up.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"
#include "signatures.h"

extern "C"
{
	int __stdcall DuplicateHandle(void *, void *, void *, void **, dword, int, dword);
	int __stdcall SetFilePointerEx(void *, s_large, s_large *, dword);
	dword __stdcall XCalculateSignatureGetSize(dword kind);
}

#define k_files_wait 0x80000000                 // the end of a read or write, or the web request, sets the event: the task must not do it itself

#define k_cabinet_name "$.$$$"                  // of the file for the cabinet, in the folder that is sent
#define k_block_shift 15                        // of k_cabinet_block_size
#define BLOCKS_OF(size) (((size) + k_cabinet_block_size - 1) >> k_block_shift)   // how many blocks a number of bytes needs
#define k_block_head 8                          // bytes in front of each block: s_block
#define k_entry_size 16                         // of a file in the list: s_cabinet_file, without the name

#define k_upload_method 0                       // of k_service_storage

#define k_tag_upload_folder 0x20ac

// of the task, with the name after it
#define k_task_size (sizeof(s_files_task) - sizeof(((s_files_task *)0)->extra) + sizeof(s_file_name) - sizeof(((s_file_name *)0)->body) + k_storage_name_most)

#define DUPLICATE_SAME_ACCESS 2                 // of Win32

#pragma pack(push, 4)
struct s_block { dword checksum; word packed_size; word size; byte data[1]; };   // the checksum is always 0
CHECK_SIZE(s_block, 0xc);
#pragma pack(pop)

extern files_callback const g_online_storage_upload_steps[17];

void signature_file_give_up();                       // gives up the signature file and all that was entered

// The steps of the files task, in the order of the table g_online_storage_upload_steps.
enum e_step
{
	_step_list,                    // lists the files, adds up their sizes
	_step_wait_before,
	_step_find_server,
	_step_wait_teams,
	_step_start_cabinet,           // makes the file for the cabinet
	_step_start_signatures,
	_step_next_file,               // for each file this and the next three; reading and writing once for each block
	_step_read,
	_step_write,
	_step_end_file,
	_step_last_write,
	_step_add_signatures,
	_step_end_cabinet,             // writes the head
	_step_send,
	_step_sending,
	_step_wait_after,
	_step_clean_up,
	_step_done
};

// s_files_task.state; only set
#define k_files_started 1
#define k_files_closed 5

// Closes a file if it is open.
__forceinline void close_file(void **file)
{
	if (*file != INVALID_HANDLE_VALUE && *file != 0)
	{
		CloseHandle(*file);
		*file = INVALID_HANDLE_VALUE;
	}
}

// Puts the path of a file in the folder that is sent into task->path.
__forceinline void set_path(s_files_task *task, const char *name)
{
	strcpy(task->path, task->directory);
	strcat(task->path, name);
}

// Waits for a task, if there is one, and goes on with the step `next` when it has ended. Returns 0, or the error of that task.
__forceinline HRESULT wait_for(c_client *client, s_files_task *task, void *other, long next)
{
	HRESULT result = 0;
	if (other != 0)
	{
		result = client->task_continue(other);
		if (result == 0 || FAILED(result))
			goto done;
		result = 0;
	}
	task->step = next;
done:
	return result;
}

// Starts to read the next block of the file that is open, or its first one. Returns the error of the transfer if it cannot start.
__forceinline HRESULT read_block(c_client *client, s_files_task *task)
{
	client->file_transfer_init(task->read.file, task->input, k_cabinet_block_size, task->file_position, task->event, &task->read);
	return client->file_transfer_start(&task->read, k_file_read);
}

// Declares `overlapped` for a write at the end of what is there of the list of files, for the next two functions. After the write both add the
// bytes to the hash of the list and move the end; an inline function for all of it gives other code.
#define AT_END_OF_LIST(overlapped) \
	s_overlapped overlapped; \
	memset(&overlapped, 0, sizeof(overlapped)); \
	overlapped.offset_high = task->entries_position.high; \
	overlapped.offset = task->entries_position.low

// Writes the entry of one file into the list of a cabinet and adds it to the hash of that list. Returns the error of the system if it fails.
// @retail 0x3ab708
HRESULT __stdcall cabinet_write_file_entry(s_files_task *task, dword offset, const char *name, dword size, word folder, word attributes)
{
	HRESULT result = 0;
	struct : s_cabinet_file { char name[0x200]; } file;
	dword written;
	file.size = size;
	file.offset = offset;
	file.folder = folder;
	file.date = 0;
	file.time = 0;
	file.attributes = attributes;
	strcpy(file.name, name);
	AT_END_OF_LIST(overlapped);
	dword length = strlen(name) + k_entry_size + 1;
	if (!WriteFile(task->cabinet_file, &file, length, &written, &overlapped))
		result = LAST_ERROR();
	else
	{
		XcSHAUpdate_2d6f8a(&task->files_sha, &file, length);
		task->entries_position.value += length;
	}
	return result;
}

// Fills the space between the list of files and the data of the first folder with zeros; they belong to the hash of the list. Returns the
// error of the system if they cannot be written; the result of FlushFileBuffers after that is not looked at.
// @retail 0x3ab7ff
HRESULT __stdcall cabinet_fill_file_list(s_files_task *task)
{
	HRESULT result = 0;
	dword size = task->folders[0].offset - task->entries_position.low;
	dword written;
	if (size != 0)
	{
		memset(task->output, 0, size);
		AT_END_OF_LIST(overlapped);
		if (!WriteFile(task->cabinet_file, task->output, size, &written, &overlapped))
		{
			result = LAST_ERROR();
			goto done;
		}
		XcSHAUpdate_2d6f8a(&task->files_sha, task->output, size);
		task->entries_position.value += size;
	}
	FlushFileBuffers(task->cabinet_file);
done:
	return result;
}

// Puts together what the server gets in front of the cabinet: the name, then title, sizes and the hash of the signature. *out_size is the
// room in bytes and becomes the size that is needed. Returns k_e_insufficient_buffer if that is more. Returns k_storage_bad_name if the name is
// damaged, and *out_size becomes 0 then; k_online_no_user if the user in it is not logged on anymore, and *out_size stays.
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
			return k_online_no_user;
		dword i;
		for (i = 0; i < k_most_users; i++)
			if (memcmp(&((s_storage_name *)task->name.body)->user_id, &users[i].id, sizeof(qword)) == 0)
				break;
		if (i == k_most_users)
			return k_online_no_user;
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
			head->user_country = (byte)users[i].country;
			head->field_8a = 0;
			memcpy(head->hash, task->names, sizeof(head->hash));      // storage_upload_end_cabinet has put it there
			memset(head->field_22, 0, sizeof(head->field_22));
		}
		if (size > *out_size)
			result = k_e_insufficient_buffer;
	}
	*out_size = size;
	return result;
}

// Takes a file that was found (a callback): keeps its path, adds up the sizes and enters it into the signature file with an empty hash, so
// that the size of that file becomes known. Leaves out the signature file and the cabinet of an earlier attempt. Returns k_online_done when
// the file is entered or left out; k_e_too_many_names if the paths are more than 64 KB, or the error of the system.
// @retail 0x3ab9f4
HRESULT c_client::storage_upload_count_file(s_file_callback *callback)
{
	s_files_task *task = (s_files_task *)((byte *)callback - offsetof(s_files_task, file_found));     // the callback is this member of the task
	s_walk_task *find = &task->find;
	byte hash[k_digest_size] = { 0 };
	dword length = find->length + strlen(find->found.name);
	if (length + task->names_offset >= sizeof(task->names))
		return k_e_too_many_names;
	strcpy(task->names + task->names_offset, find->path);
	strcpy(&task->names[task->names_offset + find->length], find->found.name);
	const char *name = task->names + task->names_offset + strlen(task->directory);
	if (_stricmp(name, k_signature_file) != 0 && _stricmp(name, k_cabinet_name) != 0)
	{
		task->files_size += find->found.size;
		task->disk_size += WHOLE_CLUSTERS(find->found.size);
		task->packed_size += find->found.size + BLOCKS_OF(find->found.size) * k_block_head;
		if (!XcsRegisterSignatureWithData(k_number_later, k_signature_of_part, hash, sizeof(hash), name, 0, find->found.size, hash, find->found.size))
			return LAST_ERROR();
		task->names_offset += length + 1;
		task->relative_names_size += strlen(name) + 1;
		task->file_count++;
	}
	return k_online_done;
}

// Step 0: goes through the files of the folder. At the end it writes the signature file once to learn its size and deletes it again. The
// files with the heads of their blocks, without the signature file and the front of the cabinet, may not be larger than the limit in the
// record of the name. Returns k_storage_no_files, k_storage_too_large, or the error of the system.
// @retail 0x3abb72
HRESULT c_client::storage_upload_list_files(s_files_task *task)
{
	HRESULT result = task_continue(&task->find);
	if (result != 0 && SUCCEEDED(result))
	{
		if (task->file_count == 0)
			result = k_storage_no_files;
		else
		{
			s_file_attributes information;
			set_path(task, k_signature_file);
			if (XcsWriteSignatureFile())
			{
				if (GetFileAttributesExA(task->path, 0, &information))
				{
					task->signature_size = information.size;
					task->disk_size += WHOLE_CLUSTERS(information.size);
					// the record of the name: head, text, then the s_write_wish with the limit
					if (task->packed_size > ((s_write_wish *)(task->name.body + sizeof(s_storage_name) + task->name_length))->largest_size)
					{
						result = k_storage_too_large;     // the signature file is deleted by storage_upload_clean_up then
						goto done;
					}
					task->step = _step_wait_before;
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
			signature_file_give_up();
			DeleteFileA(task->path);
		}
	}
done:
	return result;
}

// Step 1: lets the task run that came with the name to go first, if there is one. Its error ends all.
// @retail 0x3abc79
HRESULT c_client::storage_upload_wait_before(s_files_task *task)
{
	return wait_for(this, task, (void *)task->name.before, _step_find_server);
}

// Step 2: waits until the server is found, and takes its address. Returns the error of the look-up if it is not found. As in the original an
// error of network_address_for_server does not count here, because it is above 0: the upload goes on without the address.
// @retail 0x3abca3
HRESULT c_client::storage_upload_find_server(s_files_task *task)
{
	HRESULT result = task_continue(task->name_task);
	if (result != 0 && SUCCEEDED(result))
	{
		result = storage_get_server(task->name_task, &task->upload.address);
		if (SUCCEEDED(result))
		{
			task->step = _step_wait_teams;
			result = 0;
		}
	}
	return result;
}

// Step 3: waits until the teams of the user are known, if there is a task that asks for them; else it goes on at once. Returns the error of that
// task if they cannot be had. There is never one here: storage_upload_folder_start gives up if the teams have to be asked for.
// @retail 0x3abce5
HRESULT c_client::storage_upload_wait_teams(s_files_task *task)
{
	return wait_for(this, task, task->teams_task, _step_start_cabinet);
}

// Step 5: starts the signature file again, this time for the real hashes. Returns the error of the system if that fails.
// @retail 0x3abd12
HRESULT c_client::storage_upload_start_signatures(s_files_task *task)
{
	HRESULT result = 0;
	set_path(task, k_signature_file);
	if (XcsCreateSignatureFile(task->path, task->directory) && XcsSetSignatureFileInformationEx(task->title_id, 0, 0, 0, k_content_has_options, task->path, 0))
		task->step = _step_next_file;
	else
		result = LAST_ERROR();
	return result;
}

// Step 7: when a block of the file is read: puts it with its head after the output, starts to write all whole sectors and to read the next
// block at the same time. Returns the error of the transfer if one fails.
// @retail 0x3abdc0
HRESULT c_client::storage_upload_block_read(s_files_task *task)
{
	dword size;
	byte *data;
	HRESULT result = task_continue(&task->read);
	if (result == 0 || FAILED(result))
		goto done;
	result = file_transfer_get_result(&task->read, &size, (void **)&data);
	if (FAILED(result))
		goto done;
	// the block after what is left in the output, with its head. The hash of the file has only the data, that of the folder the head as well
	XcSHAUpdate_2d6f8a(&task->file_sha, data, size);
	task->folder_size += size;
	s_block *block;
	block = (s_block *)&task->output[task->output_used];
	block->checksum = 0;
	block->size = (word)size;
	block->packed_size = (word)size;
	memcpy(block->data, data, size);
	task->file_position.value += size;
	size += k_block_head;
	task->folders[task->folder].block_count++;
	XcSHAUpdate_2d6f8a(&task->folder_sha, block, size);
	task->output_used += size;
	// writes the whole sectors, and reads the next block meanwhile
	file_transfer_init(task->write.file, task->output, task->output_used & ~k_sector_mask, task->write_position, task->event, &task->write);
	result = file_transfer_start(&task->write, k_file_write);
	if (SUCCEEDED(result))
	{
		if (task->file_position.value < task->file_size)
		{
			result = read_block(this, task);
			if (FAILED(result))
				goto done;
		}
		task->flags |= k_files_wait;
		task->step = _step_write;
		result = 0;
	}
done:
	return result;
}

// Step 8: when the sectors are written: moves the rest to the front and goes on with the next block, or with the end of the file. Returns the
// error of the transfer if it failed.
// @retail 0x3abf4c
HRESULT c_client::storage_upload_block_written(s_files_task *task)
{
	dword size;
	byte *data;
	HRESULT result = task_continue(&task->write);
	if (result != 0 && SUCCEEDED(result))
	{
		result = file_transfer_get_result(&task->write, &size, (void **)&data);
		if (SUCCEEDED(result))
		{
			task->output_used -= size;
			memmove(task->output, task->output + size, task->output_used);
			task->write_position.value += size;
			task->packed_size += size;
			task->written += size;
			if (task->file_position.value >= task->file_size)
				task->step = _step_end_file;
			else
				task->step = _step_read;
			result = 0;
		}
	}
	return result;
}

// Step 9: closes the file and enters its hash into the signature file. Returns the error of the system if that fails.
// @retail 0x3ac002
HRESULT c_client::storage_upload_end_file(s_files_task *task)
{
	HRESULT result = 0;
	byte hash[k_digest_size];
	CloseHandle(task->read.file);
	task->read.file = INVALID_HANDLE_VALUE;
	XcSHAFinal_2d6f84(&task->file_sha, hash);
	const char *name = task->names + task->names_offset;
	dword length = strlen(name);
	if (!XcsRegisterSignatureWithData(k_number_later, k_signature_of_part, hash, sizeof(hash), name + strlen(task->directory), 0,
		task->file_size, task->input, task->file_size))
		result = LAST_ERROR();
	else
	{
		task->file_index++;
		task->names_offset += length + 1;
		task->step = _step_next_file;
	}
	return result;
}

// Step 10: when the last sectors of the files are written: counts what is used of them, not what was written to fill the last sector, which
// step 12 cuts off. Returns the error of the transfer if it failed.
// @retail 0x3ac0cd
HRESULT c_client::storage_upload_last_written(s_files_task *task)
{
	dword size;
	byte *data;
	HRESULT result = task_continue(&task->write);
	if (result != 0 && SUCCEEDED(result))
	{
		result = file_transfer_get_result(&task->write, &size, (void **)&data);
		if (SUCCEEDED(result))
		{
			task->write_position.value += task->output_used;
			task->packed_size += task->output_used;
			task->written += task->output_used;
			task->step = _step_add_signatures;
			result = 0;
		}
	}
	return result;
}

// Copies the signature file into the first folder of the cabinet block by block, each with its head, and notes the digest of the folder. Returns
// false after an error, which goes into `result`.
__forceinline bool copy_signature_file(s_files_task *&task, void *&file, s_large &size, dword &from, dword &to, dword &count, HRESULT &result)
{
	XcSHAInit_2d6f90(&task->folder_sha);
	from = 0;
	to = task->folders[0].offset;
	do
	{
		s_overlapped overlapped;
		memset(&overlapped, 0, sizeof(overlapped));
		overlapped.offset = from;
		overlapped.offset_high = 0;
		if (!ReadFile(file, task->output + k_block_head, k_cabinet_block_size, &count, &overlapped))
		{
			result = LAST_ERROR();
			return 0;
		}
		from += count;
		s_block *block = (s_block *)task->output;
		block->checksum = 0;
		block->packed_size = (word)count;
		block->size = (word)count;
		count += k_block_head;
		XcSHAUpdate_2d6f8a(&task->folder_sha, block, count);
		memset(&overlapped, 0, sizeof(overlapped));
		overlapped.offset = to;
		overlapped.offset_high = 0;
		if (!WriteFile(task->cabinet_file, block, count, &count, &overlapped))
		{
			result = LAST_ERROR();
			return 0;
		}
		to += count;
	}
	while (from < (int64)size.value);
	XcSHAFinal_2d6f84(&task->folder_sha, task->folders[0].digest.hash);
	memset(task->folders[0].digest.nonce, 0, sizeof(task->folders[0].digest.nonce));
	return 1;
}

// Step 11: finishes the signature file and copies it into the first folder of the cabinet. Writing it closes it, so a second handle is
// taken first. Returns the error of the system if something fails.
// @retail 0x3ac130
HRESULT c_client::storage_upload_add_signatures(s_files_task *task)
{
	HRESULT result;
	void *file = INVALID_HANDLE_VALUE;
	s_large size;
	dword from, to, count;
	// finishes the signature file
	if (!DuplicateHandle(0, g_signature_file_handle, 0, &file, 0, 0, DUPLICATE_SAME_ACCESS))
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
	// copies it block by block, each with its head
	if (!copy_signature_file(task, file, size, from, to, count, result))
		goto done;
	task->step = _step_end_cabinet;
	result = 0;
done:
close:                              // two labels only for the compiler
	if (file != INVALID_HANDLE_VALUE)
		CloseHandle(file);
	return result;
}

// Fills in the hashes of the list of files and of the list of folders.
__forceinline void set_digests_of_lists(s_files_task *task)
{
	XcSHAFinal_2d6f84(&task->files_sha, task->cabinet.files_digest.hash);
	memset(task->cabinet.files_digest.nonce, 0, sizeof(task->cabinet.files_digest.nonce));
	XcSHAInit_2d6f90(&task->files_sha);
	XcSHAUpdate_2d6f8a(&task->files_sha, task->folders, task->folder_count * sizeof(s_cabinet_folder));
	XcSHAFinal_2d6f84(&task->files_sha, task->cabinet.folders_digest.hash);
	memset(task->cabinet.folders_digest.nonce, 0, sizeof(task->cabinet.folders_digest.nonce));
}

// Puts the head of the cabinet into the output, signs it, and keeps the SHA-1 of the signature in `names`. Returns false if the signing
// cannot begin. `count` is a variable of the caller only for the compiler.
__forceinline bool sign_cabinet_head(s_files_task *task, dword &count)
{
	byte *head = task->output;
	memcpy(head, &task->cabinet, sizeof(s_cabinet));
	head += sizeof(s_cabinet);
	count = k_signature_offset - sizeof(s_cabinet);   // nothing reads this value, see below
	memset(head, 0, k_folders_offset - sizeof(s_cabinet));
	head += k_signature_offset - sizeof(s_cabinet);
	void *signature = XCalculateSignatureBegin(k_signature_online);
	if (signature == INVALID_HANDLE_VALUE)
		return 0;
	XCalculateSignatureUpdate(signature, task->output, k_signed_head_size);
	XCalculateSignatureEnd(signature, head);
	count = XCalculateSignatureGetSize(k_signature_online);
	XcSHAInit_2d6f90(&task->files_sha);
	XcSHAUpdate_2d6f8a(&task->files_sha, head, count);
	XcSHAFinal_2d6f84(&task->files_sha, task->names);
	return 1;
}

// Step 12: fills in the hashes, signs the head of the cabinet, writes head and folders, and cuts the file to its size. The SHA-1 of the
// signature is kept in `names`, which is free by now, for the head of the request. Returns the error of the system if something fails. As in
// the original it is not noticed if XCalculateSignatureUpdate or XCalculateSignatureEnd fails: the cabinet then goes out with a signature that
// is wrong or all 0. As in the original `count` first gets the size of the zeros in front of the signature, which nothing reads.
// @retail 0x3ac2d0
HRESULT c_client::storage_upload_end_cabinet(s_files_task *task)
{
	task->cabinet.size = task->packed_size;

	// the list of files is complete now: the hashes of the two lists
	HRESULT result = cabinet_fill_file_list(task);
	if (FAILED(result))
		return result;
	set_digests_of_lists(task);

	// the head with its signature
	s_large position;
	position.low = 0;
	position.high = 0;
	if (!SetFilePointerEx(task->cabinet_file, position, &position, 0))
		return LAST_ERROR();
	dword count;
	if (!sign_cabinet_head(task, count))
		return LAST_ERROR();

	if (!WriteFile(task->cabinet_file, task->output, k_folders_offset, &count, 0))
		return LAST_ERROR();
	if (!WriteFile(task->cabinet_file, task->folders, task->folder_count * sizeof(s_cabinet_folder), &count, 0))
		return LAST_ERROR();
	CloseHandle(task->cabinet_file);
	task->cabinet_file = INVALID_HANDLE_VALUE;
	result = file_set_size(task->write.file, task->packed_size);
	if (SUCCEEDED(result))
	{
		task->written += task->folders[1].offset;
		task->step = _step_send;
	}
	return result;
}

// Sets what the request calls while it sends: the next block of its body is read from the file.
__forceinline void set_body_from_file(c_client *client, s_files_task *task, s_request *upload)
{
	client->task_init(&upload->wait);
	upload->wait.run = &c_client::web_request_file_run;
	upload->wait.event = task->event;
	upload->wait.state = k_part_comes;
	s_upload_calls *stream = &upload->stream;
	stream->more = &c_client::web_request_has_more;
	stream->received = &c_client::web_request_no_callback;
	stream->notify = &c_client::web_request_read_block;
	stream->close = 0;
	stream->before = 0;
	stream->block = &upload->wait;
	stream->after = 0;
}

// Fills in the request that sends the cabinet: its buffer is the output of the task, and the file of the cabinet is the last part of its body.
__forceinline void fill_upload_request(c_client *client, s_files_task *task, s_request *upload)
{
	upload->buffer = task->output;
	upload->buffer_size = sizeof(task->output);
	client->task_init(upload);
	upload->event = task->event;
	upload->result = 0;
	upload->server_result = 0;
	upload->flags = 0;
	upload->transfer.file = task->write.file;
	upload->size = (long)task->cabinet.size;
	upload->sent = 0;
	upload->timeout = k_long_timeout;
	upload->method = k_upload_method;
}

// Step 13: starts the web request that sends the cabinet. Returns the error of the request, of its head or of the teams if it cannot start.
// @retail 0x3ac4a2
HRESULT c_client::storage_upload_send(s_files_task *task)
{
	s_request *upload = &task->upload;
	fill_upload_request(this, task, upload);
	HRESULT result = web_request_begin_call(k_service_storage, k_upload_method, upload, upload->size, &upload->delay, &upload->number);
	if (SUCCEEDED(result))
	{
		upload->flags |= k_request_counted;
		if (upload->delay > k_long_timeout)
			upload->delay = k_long_timeout;
		set_body_from_file(this, task, upload);
		// what goes in front of the cabinet: the head, and for a file of a team the teams of the user
		dword size = sizeof(task->input);
		result = storage_put_upload_head(task, 0, k_packing_cabinet, task->input, &size);
		if (SUCCEEDED(result))
		{
			if (task->name.facility == k_facility_team)
			{
				dword left = sizeof(task->input) - size;
				result = storage_add_teams(k_facility_team, task->user, (char *)task->input + size, &left, task->event, &task->teams_task);
				if (FAILED(result))
					return result;
				size += left;
			}
			result = web_request_start("/stfd/writefile.ashx", 0, 0, task->input, size, upload);
			if (SUCCEEDED(result))
			{
				task->flags |= k_files_wait;
				task->step = _step_sending;
			}
		}
	}
	return result;
}

// Step 14: waits until the cabinet is sent. Returns the error of the request if it failed.
// @retail 0x3ac62b
HRESULT c_client::storage_upload_sending(s_files_task *task)
{
	HRESULT result = task_continue(&task->upload);
	if (result != 0)
	{
		if (SUCCEEDED(result))
		{
			task->step = _step_wait_after;
			result = 0;
		}
	}
	else
		task->flags |= k_files_wait;
	return result;
}

// Step 15: lets the task run that came with the name to follow the transfer, if there is one. Its error is that of all.
// @retail 0x3ac658
HRESULT c_client::storage_upload_wait_after(s_files_task *task)
{
	return wait_for(this, task, (void *)task->name.after, _step_clean_up);
}

// Step 16, and after an error or when the task is closed: ends the request, gives up the signature file, closes the files and the other tasks,
// and deletes the cabinet and the signature file. Always returns 0. As in the original the searches of task->find stay open if the walk
// through the folder has not come to its end. As in the original some files are closed twice, and what the game has opened in between may have
// got the same handle and is closed instead: the cabinet in every upload that gets to step 13, because the web request that sends it has
// closed it already, and the file that step 4 or 6 has just opened if the step fails then.
// @retail 0x3ac682
HRESULT c_client::storage_upload_clean_up(s_files_task *task)
{
	web_request_shut_down(&task->upload);
	signature_file_give_up();
	close_file(&task->read.file);
	close_file(&task->write.file);
	close_file(&task->cabinet_file);
	set_path(task, k_signature_file);
	DeleteFileA(task->path);
	set_path(task, k_cabinet_name);
	DeleteFileA(task->path);
	close_task(this, (void **)&task->name.before);
	close_task(this, (void **)&task->name.after);
	close_task(this, (void **)&task->name_task);
	close_task(this, (void **)&task->teams_task);
	task->step = _step_done;
	return 0;
}

// Does the next step of the task (run function of the task). If the task has an event it sets it, so that the caller comes back at once,
// unless the step has set k_files_wait: then a read, a write or the web request will set it. Returns 0 as long as there are steps,
// k_online_done at the end. After an error it cleans up and returns the error, with each further call again.
// @retail 0x3ac7cb
HRESULT c_client::storage_upload_step(s_files_task *task)
{
	// as in the original `result` has no value if the task has ended: what stands there is the address of the task, which would
	// only count as an error from 0x80000000 on
	HRESULT result;
	if (task->step < _step_done)
		result = (this->*g_online_storage_upload_steps[task->step])(task);
	else if (task->step != _step_done)
		result = E_FAIL;
	if (FAILED(result))
	{
		storage_upload_clean_up(task);
		task->result = result;
		task->step = _step_done;
	}
	if (task->event != 0 && !(task->flags & k_files_wait))
		SetEvent(task->event);
	else
		task->flags &= ~k_files_wait;
	if (task->step == _step_done)
	{
		result = task->result;
		if (SUCCEEDED(result))
			result = k_online_done;
	}
	return result;
}

// Ends the task at any time and frees it (cleanup function of the task).
// @retail 0x3ac847
void c_client::storage_upload_close(s_files_task *task)
{
	storage_upload_clean_up(task);
	task->state = k_files_closed;
	if (task->upload.pooled)
		heap_free(task);
	else
		memory_free_untagged(task);
}

// Fills in a new task: copies the name of the file with the tasks that come with it. Of the name only the facility and the sizes are checked;
// storage_put_upload_head looks at the rest. `before` and `after` are 0 or point to a task in `data` of the name. The only caller here gives 0
// for both, so that the steps 1 and 15 have nothing to wait for; stats_prepare_file makes a name with a task.
// Returns k_storage_bad_facility or k_storage_bad_name if something of that is wrong, or the error of the service. `directory` must not be empty
// and may have 510 characters; that is not checked.
// @retail 0x3ac879
HRESULT c_client::storage_upload_init(s_files_task *task, dword title_id, long user, s_file_name *name, const char *directory, dword flags, void *event)
{
	HRESULT result;
	s_service_info service;
	dword size;
	dword length = strlen(directory);
	memset(task, 0, sizeof(s_files_task) - sizeof(task->extra));       // `name` may be in the rest
	task_init(task);
	task->step = _step_list;
	task->cabinet_file = INVALID_HANDLE_VALUE;
	task->event = event;
	task->title_id = title_id;
	task->user = user;
	task->flags = flags;
	task->run = &c_client::storage_upload_step;
	task->cleanup = &c_client::storage_upload_close;
	task->state = k_files_started;
	result = service_get_info(k_service_storage, &service);
	if (SUCCEEDED(result))
	{
		if (FAILED(storage_check_facility(name->facility)))
			result = k_storage_bad_facility;
		else
		{
			result = online_storage_get_name_size(name, &size);
			if (SUCCEEDED(result))
			{
				// the name; its data moves into the task, and the pointers into it move along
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
						result = k_storage_bad_name;
						goto done;
					}
					task->name.before = task->name.data + (name->before - name->data);
				}
				if (name->after != 0)
				{
					if (name->data == 0)
						result = k_storage_bad_name;
					else if (name->after < name->data || name->after >= name->data + name->data_size)
					{
						result = k_storage_bad_name;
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

// Starts to send all files of a folder as one cabinet. `time` goes to the server with the name. Returns k_online_not_started without a client,
// k_online_no_user or k_online_no_such_user without a user, E_OUTOFMEMORY, k_storage_bad_text if the name cannot be converted, or the error of a
// step; then nothing runs. As in the original a file for a team can be sent only if the teams of the user are known already: if not, the start
// fails with k_online_teams_unknown, and the task that it has made to ask for them is neither run nor freed. A signature file that was begun
// before the error is not given up either. `directory` must not be empty and may have 495 characters, so that the name of the signature file
// still fits after it; both are not checked.
// @retail 0x3aca10
HRESULT c_client::storage_upload_folder_start(long facility, dword user, const wchar *name, qword time, const char *directory, dword flags,
	void *event, void **out)
{
	if (this == 0)
		return k_online_not_started;
	s_user *users = logon_get_users();
	if (users == 0 || users[user].id == 0)
		return k_online_no_user;
	if (user >= k_most_users)                        // as in the original too late: users[user] is read above
		return k_online_no_such_user;
	HRESULT result;
	long pooled = (flags >> k_storage_from_own_heap) & 1;
	dword size = k_task_size;
	if (facility == k_facility_team)
		size = k_task_size + k_teams_of_one_size;
	s_files_task *task = (s_files_task *)(pooled ? heap_allocate_cleared(size, k_tag_upload_folder) : memory_allocate_cleared(size, k_tag_upload_folder));
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->upload.pooled = pooled;

	// the record of the name, for now in the rest of the task
	char text[k_storage_text_most];
	size = WideCharToMultiByte(0, 0, name, wcslen(name) + 1, text, sizeof(text), 0, 0);
	if (size == 0)
	{
		result = k_storage_bad_text;
		goto failed;
	}
	s_file_name *file;
	file = (s_file_name *)task->extra;
	file->size = k_storage_name_most;
	result = storage_write_name(facility, k_action_write, user, text, 0, k_packing_cabinet, 0, 0, (const s_time *)&time, 0, file->body, &file->size);
	if (FAILED(result))
		goto failed;
	file->size -= sizeof(s_upload_head);                  // the head follows in storage_upload_send, when the sizes are known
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

	// the tasks that the first steps wait for: the walk through the folder, the server, the teams
	task_init(&task->file_found);
	task->file_found.event = event;
	task->file_found.run = &c_client::storage_upload_count_file;
	task->file_found.cleanup = 0;
	strcpy(task->path, task->directory);
	result = folder_walk_init(task->path, 0, sizeof(task->directory), 0, 0, &task->file_found, event, &task->find);
	if (FAILED(result))
		goto failed;
	result = storage_lookup_start(name, k_lookup_with_cache, k_from_own_heap, event, &task->name_task);
	if (FAILED(result))
		goto failed;
	size = sizeof(task->input);
	result = storage_add_teams(facility, user, (char *)task->input, &size, event, &task->teams_task);
	if (FAILED(result))
		goto failed;

	// the signature file that is only written to learn its size
	char path[0x200];
	strcpy(path, directory);
	strcat(path, "\\" k_signature_file);
	if (XcsCreateSignatureFile(path, directory) && XcsSetSignatureFileInformationEx(storage_title_id, 0, 0, 0, k_content_has_options, path, 0))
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

// Fills in the head of the cabinet, but for its size and the hashes.
__forceinline void fill_cabinet_head(s_files_task *task, s_cabinet *cabinet)
{
	cabinet->signature = k_cabinet_signature;
	cabinet->reserved_4 = 0;
	cabinet->reserved_c = 0;
	cabinet->files_offset = task->folder_count * sizeof(s_cabinet_folder) + k_folders_offset;
	cabinet->reserved_14 = 0;
	cabinet->version = k_cabinet_version;
	cabinet->folder_count = (word)task->folder_count;
	cabinet->file_count = (word)task->file_count;
	cabinet->flags = k_cabinet_has_extra;
	cabinet->set = 0;
	cabinet->number = 0;
	cabinet->head_extra = k_head_extra;
	cabinet->folder_extra = sizeof(s_digest);
	cabinet->block_extra = 0;
}

// Works out the places of the lists, of the signature file and of the files in the cabinet, and sets the counters of the task to its start.
__forceinline void lay_out_cabinet(s_files_task *task, s_cabinet *cabinet)
{
	// Where everything goes: the lists, with zeros up to a whole sector and more, then the blocks of the signature file, which end where the
	// next whole sector begins, and there the files
	task->write_position.low = WHOLE_SECTORS(task->relative_names_size + task->file_count * k_entry_size + cabinet->files_offset + sizeof(k_signature_file));
	dword blocks = BLOCKS_OF(task->signature_size);
	task->packed_signature_size = task->signature_size + blocks * k_block_head;
	dword rounded = WHOLE_SECTORS(task->packed_signature_size);
	task->folders[0].offset = task->write_position.low - task->packed_signature_size + rounded;
	task->folders[0].block_count = (word)blocks;
	task->folder = 1;
	task->file_index = 1;
	task->write_position.low += rounded;
	task->write_position.high = 0;
	task->folders[0].method = k_packing_none;
	task->folders[1].offset = task->write_position.low;
	task->folder_size = 0;
	task->output_used = 0;
	task->folders[1].block_count = 0;
	task->folders[1].method = k_packing_none;
	cabinet->size = task->packed_size + task->write_position.low;
	task->packed_size = task->folders[1].offset;          // from here on it counts what the cabinet has so far
	task->entries_position.value = cabinet->files_offset;
	task->names_size = task->names_offset;
	task->names_offset = 0;
}

// Step 4: works out where everything goes in the cabinet, creates the file for it, checks the free space of drive T and enters the signature
// file as the first file. The room for the signature file ends at a whole sector, where the files begin. Returns k_e_disk_full or the error of
// the system. If the entry cannot be written the file is closed here and by storage_upload_clean_up once more.
// @retail 0x3ad1b1
HRESULT c_client::storage_upload_start_cabinet(s_files_task *task)
{
	HRESULT result;
	task->file_count++;                  // the signature file
	s_cabinet *cabinet = &task->cabinet;
	task->folder_count = 2;              // the signature file, the files
	fill_cabinet_head(task, cabinet);

	lay_out_cabinet(task, cabinet);

	// the first handle writes the blocks of the files in whole sectors, the second one everything else
	set_path(task, k_cabinet_name);
	qword available, unused;
	void *file = CreateFileA(task->path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, CREATE_ALWAYS,
		FILE_FLAG_OVERLAPPED | FILE_FLAG_NO_BUFFERING, 0);
	if (file == INVALID_HANDLE_VALUE)
	{
		result = LAST_ERROR();
		goto done;
	}
	task->cabinet_file = CreateFileA(task->path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
	if (task->cabinet_file == INVALID_HANDLE_VALUE)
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
		result = k_e_disk_full;
		goto failed;
	}
	task->write.file = file;
	XcSHAInit_2d6f90(&task->folder_sha);
	XcSHAInit_2d6f90(&task->files_sha);
	result = ::cabinet_write_file_entry(task, 0, k_signature_file, task->signature_size, 0, 0);
	if (FAILED(result))
		goto failed;
	task->step = _step_start_signatures;
	goto done;
failed:
	CloseHandle(file);
done:
	return result;
}

// Opens the next file, which must be less than 4 GB, for reading from its start. Returns false after an error, which goes into `result`; the
// file may be open then.
__forceinline bool open_next_file(s_files_task *task, void *&file, HRESULT &result)
{
	s_large size;
	const char *name = task->names + task->names_offset;
	file = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_FLAG_OVERLAPPED | FILE_FLAG_NO_BUFFERING, 0);
	if (file == INVALID_HANDLE_VALUE)
	{
		result = LAST_ERROR();
		return 0;
	}
	if (!GetFileSizeEx(file, &size))
	{
		result = LAST_ERROR();
		return 0;
	}
	if (size.high > 0)
	{
		result = k_e_file_invalid;
		return 0;
	}
	task->file_size = size.low;
	task->file_position.value = 0;
	task->read.file = file;
	return 1;
}

// Step 6: opens the next file, writes its entry and starts to read. After the last one it finishes the folder and writes what is left, with
// what is after it in the buffer up to a whole sector; step 12 cuts the file. Returns k_e_file_invalid for a file of 4 GB and more, or the
// error of the system. If the entry or the first read fails the file is closed here and by storage_upload_clean_up once more. As in the
// original step 11, which puts the signatures of the files into the cabinet, is left out if nothing is left in the buffer, that is if all
// files with the 8 bytes in front of each block end at a whole sector (512 bytes): the cabinet is sent anyway, but its installation fails.
// @retail 0x3ad491
HRESULT c_client::storage_upload_next_file(s_files_task *task)
{
	HRESULT result = 0;
	void *file = INVALID_HANDLE_VALUE;
	if (task->file_index < task->file_count && task->names_offset < task->names_size)
	{
		// open the file, less than 4 GB
		if (!open_next_file(task, file, result))
			goto failed;
		// its entry in the cabinet, and the first block of it
		XcSHAInit_2d6f90(&task->file_sha);
		result = ::cabinet_write_file_entry(task, task->folder_size, task->names + task->names_offset + strlen(task->directory),
			task->file_size, (word)task->folder, 0);
		if (FAILED(result))
			goto failed;
		result = read_block(this, task);
		if (FAILED(result))
			goto failed;
		task->flags |= k_files_wait;
		task->step = _step_read;
		goto done;
	}
	else
	{
		// after the last file: the digest of the folder, and what is left in the buffer
		XcSHAFinal_2d6f84(&task->folder_sha, task->folders[task->folder].digest.hash);
		memset(task->folders[task->folder].digest.nonce, 0, sizeof(task->folders[0].digest.nonce));
		task->folder++;
		if (task->output_used != 0)
		{
			file_transfer_init(task->write.file, task->output, WHOLE_SECTORS(task->output_used), task->write_position, task->event, &task->write);
			result = file_transfer_start(&task->write, k_file_write);
			if (FAILED(result))
				goto failed;
			task->flags |= k_files_wait;
			task->step = _step_last_write;
		}
		else
			task->step = _step_end_cabinet;
		goto done;
	}
failed:
	if (file != INVALID_HANDLE_VALUE)
		CloseHandle(file);
done:
	return result;
}
