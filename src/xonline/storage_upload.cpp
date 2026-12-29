// Online library: sending the files of a folder to the storage server. The files are put into a cabinet, a file "$.$$$" in the same folder,
// which is signed and sent; nothing is compressed. Begin with storage_upload_folder_start; storage_upload_step then calls one function for
// each step, _step_list to _step_clean_up, and storage_upload_close ends the task. The functions stand in the order of the executable:
// steps 4 and 6 are at the end of the file.
//
// The cabinet: head and signature (0x180 bytes), the list of two folders, the list of files, zeros up to the first folder; the first
// folder is the signature file of the files, the second, from a whole sector on, the files one behind the other. The data of
// a folder are in blocks of up to 32 KB, each with a head of 8 bytes. The files are read and the blocks written without buffers of the
// system, so whole sectors at a time; everything else goes through a second handle.
//
// A step that has done its work sets task->step to the next one and returns 0; 0 also means that it still waits. An error ends the task, and
// storage_upload_step cleans up.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

extern "C"
{
	int __stdcall FlushFileBuffers(void *);
	int __stdcall DuplicateHandle(void *, void *, void *, void **, dword, int, dword);
	int __stdcall SetFilePointerEx(void *, s_large, s_large *, dword);
	dword __stdcall XCalculateSignatureGetSize(dword flags);
	int __stdcall XcsCreateSignatureFile(const char *path, const char *directory);
	int __stdcall XcsWriteSignatureFile();         // the signature files: src/xonlines/signature_file.cpp
	int __stdcall XcsRegisterSignatureWithData(long, long, const void *hash, dword hash_size, const char *name, dword offset, dword size, const void *data, dword data_size);
	int __stdcall XcsSetSignatureFileInformationEx(dword title_id, long, long, long, dword flags, const char *path, long);
}

#define k_files_wait 0x80000000                 // the end of a read or write sets the event: the task must not set it itself

#define k_cabinet_name "$.$$$"                  // of the file for the cabinet, in the folder that is sent
#define k_block_size 0x8000                     // bytes of a file in one block of the cabinet, and what is read at once
#define k_block_shift 15
#define BLOCKS_OF(size) (((size) + k_block_size - 1) >> k_block_shift)   // how many blocks so many bytes need
#define k_block_head 8                          // bytes in front of each block: s_block
#define k_entry_size 16                         // of a file in the list: s_cabinet_file, without the name

#define k_signature_with_logon_key 8            // the kind of signature
#define k_signature_of_part 1                   // for XcsRegisterSignatureWithData: of a part of a file
#define k_signature_is_signed 0x80000000        // for XcsSetSignatureFileInformationEx: the head of the file gets a signature

#define k_tag_upload_folder 0x20ac

// of the task, with the name behind it
#define k_task_size (sizeof(s_files_task) - sizeof(((s_files_task *)0)->extra) + sizeof(s_file_name) - sizeof(((s_file_name *)0)->body) + k_storage_name_most)

// of Win32
#define GENERIC_READ 0x80000000
#define GENERIC_WRITE 0x40000000
#define k_share_read 1
#define k_share_read_write 3
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define k_file_direct 0x60000000                // FILE_FLAG_OVERLAPPED, FILE_FLAG_NO_BUFFERING
#define k_duplicate_same_access 2

#pragma pack(push, 4)
struct s_block { dword checksum; word packed_size; word size; byte data[1]; };   // the checksum is always 0
CHECK_SIZE(s_block, 0xc);
#pragma pack(pop)

extern void *g_signature_file_handle;         // the signature file that is being written
extern files_callback const g_online_storage_upload_steps[17];

void signature_file_give_up();                       // gives up the signature file and all that was entered

// the steps of the files task, in the order of the table g_online_storage_upload_steps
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

// closes a file if it is open
__forceinline void close_file(void **file)
{
	if (*file != k_invalid_handle && *file != 0)
	{
		CloseHandle(*file);
		*file = k_invalid_handle;
	}
}

// Puts the path of a file in the folder that is sent into task->path.
__forceinline void set_path(s_files_task *task, const char *name)
{
	strcpy(task->path, task->directory);
	strcat(task->path, name);
}

// A step that waits for a task, if there is one: `next` follows when it has ended. 0, or the error of that task.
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

// Starts to read the next block of the file that is open, or its first one. The error of the transfer if it cannot start.
__forceinline HRESULT read_block(c_client *client, s_files_task *task)
{
	client->file_transfer_init(task->read.file, task->input, k_block_size, task->file_position, task->event, &task->read);
	return client->file_transfer_start(&task->read, k_file_read);
}

// Writes the entry of one file into the list of a cabinet and adds it to the hash of that list. The error of the system if it fails.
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
	s_overlapped overlapped;
	memset(&overlapped, 0, sizeof(overlapped));
	overlapped.offset_high = task->entries_position.high;
	overlapped.offset = task->entries_position.low;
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

// Fills the space between the list of files and the data of the first folder with zeros; they belong to the hash of the list. The error of
// the system if it fails.
// @retail 0x3ab7ff
HRESULT __stdcall cabinet_fill_file_list(s_files_task *task)
{
	HRESULT result = 0;
	dword size = task->folders[0].offset - task->entries_position.low;
	dword written;
	if (size != 0)
	{
		memset(task->output, 0, size);
		s_overlapped overlapped;
		memset(&overlapped, 0, sizeof(overlapped));
		overlapped.offset_high = task->entries_position.high;
		overlapped.offset = task->entries_position.low;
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
// room in bytes and becomes the size that is needed; k_e_buffer_too_small if that is more. k_storage_bad_name if the name is damaged,
// and *out_size becomes 0 then; k_online_no_user if the user in it is not logged on any more, and *out_size stays.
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
			head->user_flags = users[i].flag_bytes[1];
			head->field_8a = 0;
			memcpy(head->hash, task->names, sizeof(head->hash));      // storage_upload_end_cabinet has put it there
			memset(head->unknown_22, 0, sizeof(head->unknown_22));
		}
		if (size > *out_size)
			result = k_e_buffer_too_small;
	}
	*out_size = size;
	return result;
}

// Called for each file that is found: keeps its path, adds up the sizes and enters it into the signature file with an empty hash, so that
// the size of that file becomes known. Leaves out the signature file and the cabinet of an earlier attempt. k_online_done when the file
// is entered or left out; k_e_too_many_names if the paths are more than 64 KB, or the error of the system.
// @retail 0x3ab9f4
HRESULT c_client::storage_upload_count_file(s_file_callback *callback)
{
	s_files_task *task = (s_files_task *)((byte *)callback - (dword)&((s_files_task *)0)->file_found);     // the callback is s_files_task.file_found,
	s_walk_task *find = &task->find;
	byte hash[k_sha1_size] = { 0 };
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
		if (!XcsRegisterSignatureWithData(-1, k_signature_of_part, hash, sizeof(hash), name, 0, find->found.size, hash, find->found.size))
			return LAST_ERROR();
		task->names_offset += length + 1;
		task->relative_names_size += strlen(name) + 1;
		task->file_count++;
	}
	return k_online_done;
}

// Step 0: goes through the files of the folder. At the end it writes the signature file once to learn its size and deletes it again. The
// files with the heads of their blocks, without the signature file and the front of the cabinet, may not be larger than the limit in the
// record of the name. k_storage_no_files, k_storage_too_large, or the error of the system.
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

// Step 2: waits until the address of the server is known. The error of the look-up if it is not found.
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

// Step 3: waits until the teams of the user are known, if they had to be asked for. The error of that task if they cannot be had.
// @retail 0x3abce5
HRESULT c_client::storage_upload_wait_teams(s_files_task *task)
{
	return wait_for(this, task, task->teams_task, _step_start_cabinet);
}

// Step 5: starts the signature file again, this time for the real hashes. The error of the system if that fails.
// @retail 0x3abd12
HRESULT c_client::storage_upload_start_signatures(s_files_task *task)
{
	HRESULT result = 0;
	set_path(task, k_signature_file);
	if (XcsCreateSignatureFile(task->path, task->directory) && XcsSetSignatureFileInformationEx(task->title_id, 0, 0, 0, k_signature_is_signed, task->path, 0))
		task->step = _step_next_file;
	else
		result = LAST_ERROR();
	return result;
}

// Step 7: when a block of the file is read: puts it with its head behind the output, starts to write all whole sectors and to read the next
// block at the same time. The error of the transfer if one fails.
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
	XcSHAUpdate_2d6f8a(&task->file_sha, data, size);
	task->folder_size += size;
	s_block *block = (s_block *)&task->output[task->output_used];
	block->checksum = 0;
	block->size = (word)size;
	block->packed_size = (word)size;
	memcpy(block->data, data, size);
	task->file_position.value += size;
	size += k_block_head;
	task->folders[task->folder].block_count++;
	XcSHAUpdate_2d6f8a(&task->folder_sha, block, size);
	task->output_used += size;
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

// Step 8: when the sectors are written: moves the rest to the front and goes on with the next block, or with the end of the file. The error
// of the transfer if it failed.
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

// Step 9: closes the file and enters its hash into the signature file. The error of the system if that fails.
// @retail 0x3ac002
HRESULT c_client::storage_upload_end_file(s_files_task *task)
{
	HRESULT result = 0;
	byte hash[k_sha1_size];
	CloseHandle(task->read.file);
	task->read.file = k_invalid_handle;
	XcSHAFinal_2d6f84(&task->file_sha, hash);
	const char *name = task->names + task->names_offset;
	dword length = strlen(name);
	if (!XcsRegisterSignatureWithData(-1, k_signature_of_part, hash, sizeof(hash), name + strlen(task->directory), 0, task->file_size, task->input, task->file_size))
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
// step 12 cuts off. The error of the transfer if it failed.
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

// Step 11: finishes the signature file and copies it into the first folder of the cabinet. Writing it closes it, so a second handle is
// taken first. The error of the system if something fails.
// @retail 0x3ac130
HRESULT c_client::storage_upload_add_signatures(s_files_task *task)
{
	HRESULT result;
	void *file = k_invalid_handle;
	s_large size;
	dword from, to, count;
	if (!DuplicateHandle(0, g_signature_file_handle, 0, &file, 0, 0, k_duplicate_same_access))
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
	XcSHAInit_2d6f90(&task->folder_sha);
	from = 0;
	to = task->folders[0].offset;
	do
	{
		s_overlapped overlapped;
		memset(&overlapped, 0, sizeof(overlapped));
		overlapped.offset = from;
		overlapped.offset_high = 0;
		if (!ReadFile(file, task->output + k_block_head, k_block_size, &count, &overlapped))
		{
			result = LAST_ERROR();
			goto done;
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
			goto done;
		}
		to += count;
	}
	while (from < (int64)size.value);
	XcSHAFinal_2d6f84(&task->folder_sha, task->folders[0].digest.hash);
	memset(task->folders[0].digest.nonce, 0, sizeof(task->folders[0].digest.nonce));
	task->step = _step_end_cabinet;
	result = 0;
done:
close:
	if (file != k_invalid_handle)
		CloseHandle(file);
	return result;
}

// Step 12: fills in the hashes, signs the head of the cabinet, writes head and folders, and cuts the file to its size. The SHA-1 of the
// signature is kept in `names`, which is free by now, for the head of the request. The error of the system if something fails.
// @retail 0x3ac2d0
HRESULT c_client::storage_upload_end_cabinet(s_files_task *task)
{
	task->cabinet.size = task->packed_size;

	// the hashes of the two lists
	HRESULT result = cabinet_fill_file_list(task);
	if (FAILED(result))
		return result;
	XcSHAFinal_2d6f84(&task->files_sha, task->cabinet.files_digest.hash);
	memset(task->cabinet.files_digest.nonce, 0, sizeof(task->cabinet.files_digest.nonce));
	XcSHAInit_2d6f90(&task->files_sha);
	XcSHAUpdate_2d6f8a(&task->files_sha, task->folders, task->folder_count * sizeof(s_cabinet_folder));
	XcSHAFinal_2d6f84(&task->files_sha, task->cabinet.folders_digest.hash);
	memset(task->cabinet.folders_digest.nonce, 0, sizeof(task->cabinet.folders_digest.nonce));

	// the head with its signature
	s_large position;
	position.low = 0;
	position.high = 0;
	if (!SetFilePointerEx(task->cabinet_file, position, &position, 0))
		return LAST_ERROR();
	byte *head = task->output;
	memcpy(head, &task->cabinet, sizeof(s_cabinet));
	head += sizeof(s_cabinet);
	dword count = k_signature_offset - sizeof(s_cabinet);   // nothing reads this value, as in the original
	memset(head, 0, k_folders_offset - sizeof(s_cabinet));
	head += k_signature_offset - sizeof(s_cabinet);
	void *signature = XCalculateSignatureBegin(k_signature_with_logon_key);
	if (signature == k_invalid_handle)
		return LAST_ERROR();
	XCalculateSignatureUpdate(signature, task->output, k_signed_head_size);
	XCalculateSignatureEnd(signature, head);
	count = XCalculateSignatureGetSize(k_signature_with_logon_key);
	XcSHAInit_2d6f90(&task->files_sha);
	XcSHAUpdate_2d6f8a(&task->files_sha, head, count);
	XcSHAFinal_2d6f84(&task->files_sha, task->names);

	if (!WriteFile(task->cabinet_file, task->output, k_folders_offset, &count, 0))
		return LAST_ERROR();
	if (!WriteFile(task->cabinet_file, task->folders, task->folder_count * sizeof(s_cabinet_folder), &count, 0))
		return LAST_ERROR();
	CloseHandle(task->cabinet_file);
	task->cabinet_file = k_invalid_handle;
	result = file_set_size(task->write.file, task->packed_size);
	if (SUCCEEDED(result))
	{
		task->written += task->folders[1].offset;
		task->step = _step_send;
	}
	return result;
}

// Step 13: starts the web request that sends the cabinet. The error of the request, of its head or of the teams if it cannot start.
// @retail 0x3ac4a2
HRESULT c_client::storage_upload_send(s_files_task *task)
{
	s_request *upload = &task->upload;
	upload->buffer = task->output;
	upload->buffer_size = sizeof(task->output);
	task_init(upload);
	upload->event = task->event;
	upload->result = 0;
	upload->server_result = 0;
	upload->flags = 0;
	upload->transfer.file = task->write.file;
	upload->size = (long)task->cabinet.size;
	upload->sent = 0;
	upload->timeout = k_long_timeout;
	upload->method = 0;
	HRESULT result = web_request_begin_call(k_service_storage, 0, upload, upload->size, &upload->delay, &upload->number);
	if (SUCCEEDED(result))
	{
		upload->flags |= k_request_counted;
		if (upload->delay > k_long_timeout)
			upload->delay = k_long_timeout;
		task_init(&upload->wait);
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

// Step 14: waits until the cabinet is sent. The error of the request if it failed.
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

// Step 16, and after an error: closes everything and deletes the cabinet and the signature file. Always 0.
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

// Run: does the next step of the task. If the task has an event it sets it, so that the caller comes back at once, unless the step has set
// k_files_wait: then a read, a write or the web request will set it. 0 as long as there are steps, k_online_done at the end. After an error it
// cleans up and returns the error, with each further call again.
// @retail 0x3ac7cb
HRESULT c_client::storage_upload_step(s_files_task *task)
{
	HRESULT result;                      // not set if the task is over, as in the original: the executable takes the address of the task, no error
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

// Clean-up: ends the task at any time and frees it.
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

// Fills in a new task: checks the name of the file and copies it with the tasks that come with it. These stand in `data` of the name, and
// `before` and `after` must point into it. k_storage_bad_facility or k_storage_bad_name if something of that is wrong, or the error of the
// service. `directory` must not be empty and may have 510 characters; that is not checked.
// @retail 0x3ac879
HRESULT c_client::storage_upload_init(s_files_task *task, dword title_id, long user, s_file_name *name, const char *directory, dword flags, void *event)
{
	HRESULT result;
	s_service_info service;
	dword size;
	dword length = strlen(directory);
	memset(task, 0, sizeof(s_files_task) - sizeof(task->extra));       // `name` may stand in the rest
	task_init(task);
	task->step = _step_list;
	task->cabinet_file = k_invalid_handle;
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

// Starts to send all files of a folder as one cabinet. `time` goes to the server with the name. k_online_no_user or k_online_no_such_user
// without a user, E_OUTOFMEMORY, k_storage_bad_text if the name cannot be converted, or the error of a step; then nothing runs. If the
// teams of the user are not known the start fails with k_online_teams_unknown, though the task that asks for them has been made: it is not
// ended, as in the original. Neither is a signature file given up that was begun before the error. `directory` must not be empty and may have
// 495 characters, so that the name of the signature file still fits behind it; both are not checked.
// @retail 0x3aca10
HRESULT c_client::storage_upload_folder_start(long facility, dword user, const wchar *name, qword time, const char *directory, dword flags, void *event, void **out)
{
	if (this == 0)
		return k_online_not_started;
	s_user *users = logon_get_users();
	if (users == 0 || users[user].id == 0)
		return k_online_no_user;
	if (user >= k_most_users)                        // too late, as in the original: the user is read above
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
	char text[0x100];
	size = WideCharToMultiByte(0, 0, name, wcslen(name) + 1, text, sizeof(text), 0, 0);
	if (size == 0)
	{
		result = k_storage_bad_text;
		goto failed;
	}
	s_file_name *file = (s_file_name *)task->extra;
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
	result = storage_lookup_start(name, 0, 1, event, &task->name_task);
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
	if (XcsCreateSignatureFile(path, directory) && XcsSetSignatureFileInformationEx(storage_title_id, 0, 0, 0, k_signature_is_signed, path, 0))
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

// Step 4: works out where everything goes in the cabinet, creates the file for it, checks the free space of drive T and enters the signature
// file as the first file. The room for the signature file ends at a whole sector, where the files begin. k_e_disk_full or the error of the
// system. As in the original, if the entry cannot be written the file is closed here and by storage_upload_clean_up once more.
// @retail 0x3ad1b1
HRESULT c_client::storage_upload_start_cabinet(s_files_task *task)
{
	HRESULT result;
	task->file_count++;                  // the signature file
	s_cabinet *cabinet = &task->cabinet;
	task->folder_count = 2;              // the signature file, the files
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
	task->folders[0].method = 0;
	task->folders[1].offset = task->write_position.low;
	task->folder_size = 0;
	task->output_used = 0;
	task->folders[1].block_count = 0;
	task->folders[1].method = 0;
	cabinet->size = task->packed_size + task->write_position.low;
	task->packed_size = task->folders[1].offset;          // from here on it counts what the cabinet has so far
	task->entries_position.value = cabinet->files_offset;
	task->names_size = task->names_offset;
	task->names_offset = 0;

	// the first handle writes the blocks of the files in whole sectors, the second one everything else
	set_path(task, k_cabinet_name);
	qword available, unused;
	void *file = CreateFileA(task->path, GENERIC_READ | GENERIC_WRITE, k_share_read_write, 0, CREATE_ALWAYS, k_file_direct, 0);
	if (file == k_invalid_handle)
	{
		result = LAST_ERROR();
		goto done;
	}
	task->cabinet_file = CreateFileA(task->path, GENERIC_WRITE, k_share_read_write, 0, OPEN_EXISTING, 0, 0);
	if (task->cabinet_file == k_invalid_handle)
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
	{
failed:
		CloseHandle(file);
	}
	else
		task->step = _step_start_signatures;
done:
	return result;
}

// Step 6: opens the next file, writes its entry and starts to read. After the last one it finishes the folder and writes what is left, with
// what stands behind it in the buffer up to a whole sector; step 12 cuts the file. k_e_file_invalid for a file of 4 GB and more, or the
// error of the system. As in the original, if the entry or the first read fails the file is closed here and by storage_upload_clean_up once
// more. Another oddity of the original: if nothing is left in the buffer it goes on with step 12 at once, so step 11 is left out, and
// with it the folder of the signatures.
// @retail 0x3ad491
HRESULT c_client::storage_upload_next_file(s_files_task *task)
{
	HRESULT result = 0;
	void *file = k_invalid_handle;
	if (task->file_index < task->file_count && task->names_offset < task->names_size)
	{
		s_large size;
		const char *name = task->names + task->names_offset;
		file = CreateFileA(name, GENERIC_READ, k_share_read, 0, OPEN_EXISTING, k_file_direct, 0);
		if (file == k_invalid_handle)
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
			result = k_e_file_invalid;
			goto failed;
		}
		task->file_size = size.low;
		task->file_position.value = 0;
		task->read.file = file;
		XcSHAInit_2d6f90(&task->file_sha);
		result = ::cabinet_write_file_entry(task, task->folder_size, task->names + task->names_offset + strlen(task->directory), task->file_size, (word)task->folder, 0);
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
	if (file != k_invalid_handle)
		CloseHandle(file);
done:
	return result;
}
