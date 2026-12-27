// Online library: sending the files of a folder to the storage server: the task packs them into a cabinet, signs it and sends it, one
// function for each step.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	int __stdcall FlushFileBuffers(void *);
	int __stdcall DuplicateHandle(void *, void *, void *, void **, dword, int, dword);
	int __stdcall SetFilePointerEx(void *, s_large, s_large *, dword);
	dword __stdcall XCalculateSignatureGetSize(dword flags);
	int __stdcall XcsCreateSignatureFile(const char *path, const char *directory);
	int __stdcall XcsWriteSignatureFile();
	int __stdcall XcsRegisterSignatureWithData(long, long, const void *hash, dword hash_size, const char *name, dword offset, dword size, const void *data, dword data_size);
	int __stdcall XcsSetSignatureFileInformationEx(dword title_id, long, long, long, dword flags, const char *path, long);
}

#define FILES_WAIT 0x80000000                 // the end of a read or write sets the event: the task must not set it itself

#pragma pack(push, 4)
struct s_block { dword checksum; word packed_size; word size; byte data[1]; };
#pragma pack(pop)

#pragma pack(push, 1)
struct s_upload_head              // 0x90 bytes, behind the name
{
	dword title_id;               // 0x0
	dword title_version;          // 0x4
	byte field_8;                 // 0x8: bits 8 to 15 of the user's flags
	byte field_9;                 // 0x9: always 0
	dword packing;                // 0xa: 0 a cabinet, 1 one block of memory
	byte hash[0x14];              // 0xe: of the signature of the cabinet
	byte unknown_22[100];
	dword disk_size;              // 0x86
	word field_8a;
	dword size;                   // 0x8c
};
#pragma pack(pop)

extern void *g_signature_file_handle;
extern files_callback const g_online_storage_upload_steps[17];

void function_36d1d7();

// the steps of the files task, in the order of the table online_storage_upload_steps
enum
{
	STEP_LIST, STEP_WAIT_BEFORE, STEP_FIND_SERVER, STEP_WAIT_TEAMS, STEP_START_CABINET, STEP_START_SIGNATURES,
	STEP_NEXT_FILE, STEP_READ, STEP_WRITE, STEP_END_FILE, STEP_LAST_WRITE, STEP_ADD_SIGNATURES, STEP_END_CABINET,
	STEP_SEND, STEP_SENDING, STEP_WAIT_AFTER, STEP_CLEAN_UP, STEP_DONE
};

__forceinline void close_file(void **file)
{
	if (*file != (void *)-1 && *file != 0)
	{
		CloseHandle(*file);
		*file = (void *)-1;
	}
}

// Writes the entry of one file into the list of a cabinet and adds it to the hash of that list.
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
	dword length = strlen(name) + 0x11;
	if (!WriteFile(task->cabinet_file, &file, length, &written, &overlapped))
		result = LAST_ERROR();
	else
	{
		function_2d6f8a(&task->files_sha, &file, length);
		task->entries_position.value += length;
	}
	return result;
}

// Fills the space between the list of files and the data of the first folder with zeros.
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
		function_2d6f8a(&task->files_sha, task->output, size);
		task->entries_position.value += size;
	}
	FlushFileBuffers(task->cabinet_file);
done:
	return result;
}

// Puts together what the server gets in front of the cabinet: the name, then title, sizes and the hash of the signature.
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
			return ONLINE_NO_USER;
		dword i;
		for (i = 0; i < 4; i++)
			if (memcmp((byte *)task + 0x48, &users[i].id, sizeof(qword)) == 0)                // the user in the name
				break;
		if (i == 4)
			return ONLINE_NO_USER;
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
			head->field_8 = ((byte *)&users[i].flags)[1];
			head->field_8a = 0;
			memcpy(head->hash, task->names, sizeof(head->hash));
			memset(head->unknown_22, 0, sizeof(head->unknown_22));
		}
		if (size > *out_size)
			result = E_BUFFER_TOO_SMALL;
	}
	*out_size = size;
	return result;
}

// Called for each file that is found: keeps its path, adds up the sizes and enters it into the signature file with an empty
// hash, so that the size of that file becomes known.
// @retail 0x3ab9f4
HRESULT c_client::storage_upload_count_file(s_file_callback *callback)
{
	s_files_task *task = (s_files_task *)((byte *)callback - 0x1424);
	s_walk_task *find = (s_walk_task *)((byte *)callback - 0x378);
	byte hash[0x14] = { 0 };
	dword length = find->length + strlen(find->found.name);
	if (length + task->names_offset >= 0x10000)
		return E_TOO_MANY_NAMES;
	strcpy(task->names + task->names_offset, find->path);
	strcpy(&task->names[task->names_offset + find->length], find->found.name);
	const char *name = task->names + task->names_offset + strlen(task->directory);
	if (_stricmp(name, "contentmeta.xbx") != 0 && _stricmp(name, "$.$$$") != 0)
	{
		task->files_size += find->found.size;
		task->disk_size += (find->found.size + CLUSTER_MASK) & ~CLUSTER_MASK;
		task->packed_size += find->found.size + ((find->found.size + 0x7fff) >> 15) * 8;
		if (!XcsRegisterSignatureWithData(-1, 1, hash, sizeof(hash), name, 0, find->found.size, hash, find->found.size))
			return LAST_ERROR();
		task->names_offset += length + 1;
		task->relative_names_size += strlen(name) + 1;
		task->file_count++;
	}
	return ONLINE_DONE;
}

// Step 0: goes through the files of the folder. At the end it writes the signature file once to learn its size, and checks the
// size of all against the limit.
// @retail 0x3abb72
HRESULT c_client::storage_upload_list_files(s_files_task *task)
{
	HRESULT result = task_continue(&task->find);
	if (result != 0 && SUCCEEDED(result))
	{
		if (task->file_count == 0)
			result = STORAGE_NO_FILES;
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
					task->disk_size += (information.size + CLUSTER_MASK) & ~CLUSTER_MASK;
					if (task->packed_size > *(dword *)((byte *)task + task->name_length + 0x6a))   // the largest size, behind the text of the name
					{
						result = STORAGE_TOO_LARGE;
						goto done;
					}
					task->step = STEP_WAIT_BEFORE;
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
			function_36d1d7();
			DeleteFileA(task->path);
		}
	}
done:
	return result;
}

// Step 1: waits for the task that came with the name to run first, if there is one.
// @retail 0x3abc79
HRESULT c_client::storage_upload_wait_before(s_files_task *task)
{
	HRESULT result = 0;
	if (task->name.before != 0)
	{
		result = task_continue((void *)task->name.before);
		if (result == 0 || FAILED(result))
			goto done;
		result = 0;
	}
	task->step = STEP_FIND_SERVER;
done:
	return result;
}

// Step 2: waits until the address of the server is known.
// @retail 0x3abca3
HRESULT c_client::storage_upload_find_server(s_files_task *task)
{
	HRESULT result = task_continue(task->name_task);
	if (result != 0 && SUCCEEDED(result))
	{
		result = storage_get_server(task->name_task, &task->upload.address);
		if (SUCCEEDED(result))
		{
			task->step = STEP_WAIT_TEAMS;
			result = 0;
		}
	}
	return result;
}

// Step 3: waits until the teams of the user are known, if they had to be asked for.
// @retail 0x3abce5
HRESULT c_client::storage_upload_wait_teams(s_files_task *task)
{
	HRESULT result = 0;
	if (task->teams_task != 0)
	{
		result = task_continue(task->teams_task);
		if (result == 0 || FAILED(result))
			goto done;
		result = 0;
	}
	task->step = STEP_START_CABINET;
done:
	return result;
}

// Step 5: starts the signature file again, this time for the real hashes.
// @retail 0x3abd12
HRESULT c_client::storage_upload_start_signatures(s_files_task *task)
{
	HRESULT result = 0;
	strcpy(task->path, task->directory);
	strcat(task->path, "contentmeta.xbx");
	if (XcsCreateSignatureFile(task->path, task->directory) && XcsSetSignatureFileInformationEx(task->title_id, 0, 0, 0, 0x80000000, task->path, 0))
		task->step = STEP_NEXT_FILE;
	else
		result = LAST_ERROR();
	return result;
}

// Step 7: a block of the file is read: puts it behind the output, starts to write all whole sectors and to read the next block.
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
	function_2d6f8a(&task->file_sha, data, size);
	task->folder_size += size;
	s_block *block = (s_block *)&task->output[task->output_used];
	block->checksum = 0;
	block->size = (word)size;
	block->packed_size = (word)size;
	memcpy(block->data, data, size);
	task->file_position.value += size;
	size += 8;
	task->folders[task->folder].block_count++;
	function_2d6f8a(&task->folder_sha, block, size);
	task->output_used += size;
	file_transfer_init(task->write.file, task->output, task->output_used & ~0x1ff, task->write_position, task->event, &task->write);
	result = file_transfer_start(&task->write, 0);
	if (SUCCEEDED(result))
	{
		if (task->file_position.value < task->file_size)
		{
			file_transfer_init(task->read.file, task->input, 0x8000, task->file_position, task->event, &task->read);
			result = file_transfer_start(&task->read, 1);
			if (FAILED(result))
				goto done;
		}
		task->flags |= FILES_WAIT;
		task->step = STEP_WRITE;
		result = 0;
	}
done:
	return result;
}

// Step 8: the sectors are written: moves the rest to the front and goes on with the next block, or with the end of the file.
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
				task->step = STEP_END_FILE;
			else
				task->step = STEP_READ;
			result = 0;
		}
	}
	return result;
}

// Step 9: closes the file and enters its hash into the signature file.
// @retail 0x3ac002
HRESULT c_client::storage_upload_end_file(s_files_task *task)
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
		task->step = STEP_NEXT_FILE;
	}
	return result;
}

// Step 10: the last sector of the files is written.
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
			task->step = STEP_ADD_SIGNATURES;
			result = 0;
		}
	}
	return result;
}

// Step 11: finishes the signature file and copies it into the first folder of the cabinet.
// @retail 0x3ac130
HRESULT c_client::storage_upload_add_signatures(s_files_task *task)
{
	HRESULT result;
	void *file = (void *)-1;
	s_large size;
	dword from, to, count;
	if (!DuplicateHandle(0, g_signature_file_handle, 0, &file, 0, 0, 2))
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
		if (!WriteFile(task->cabinet_file, block, count, &count, &overlapped))
		{
			result = LAST_ERROR();
			goto done;
		}
		to += count;
	}
	while (from < (int64)size.value);
	function_2d6f84(&task->folder_sha, task->folders[0].digest.hash);
	memset(task->folders[0].digest.nonce, 0, sizeof(task->folders[0].digest.nonce));
	task->step = STEP_END_CABINET;
	result = 0;
done:
close:
	if (file != (void *)-1)
		CloseHandle(file);
	return result;
}

// Step 12: fills in the hashes, signs the head of the cabinet, writes head and folders, and cuts the file to its size.
// @retail 0x3ac2d0
HRESULT c_client::storage_upload_end_cabinet(s_files_task *task)
{
	task->cabinet.size = task->packed_size;
	HRESULT result = cabinet_fill_file_list(task);
	if (FAILED(result))
		return result;
	function_2d6f84(&task->files_sha, task->cabinet.files_digest.hash);
	memset(task->cabinet.files_digest.nonce, 0, sizeof(task->cabinet.files_digest.nonce));
	function_2d6f90(&task->files_sha);
	function_2d6f8a(&task->files_sha, task->folders, task->folder_count * sizeof(s_cabinet_folder));
	function_2d6f84(&task->files_sha, task->cabinet.folders_digest.hash);
	memset(task->cabinet.folders_digest.nonce, 0, sizeof(task->cabinet.folders_digest.nonce));
	s_large position;
	position.low = 0;
	position.high = 0;
	if (!SetFilePointerEx(task->cabinet_file, position, &position, 0))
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
	if (!WriteFile(task->cabinet_file, task->output, 0x180, &count, 0))
		return LAST_ERROR();
	if (!WriteFile(task->cabinet_file, task->folders, task->folder_count * sizeof(s_cabinet_folder), &count, 0))
		return LAST_ERROR();
	CloseHandle(task->cabinet_file);
	task->cabinet_file = (void *)-1;
	result = file_set_size(task->write.file, task->packed_size);
	if (SUCCEEDED(result))
	{
		task->written += task->folders[1].offset;
		task->step = STEP_SEND;
	}
	return result;
}

// Step 13: starts the web request that sends the cabinet.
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
	upload->timeout = 60000;
	upload->method = 0;
	HRESULT result = web_request_begin_call(15, 0, upload, upload->size, &upload->delay, &upload->number);
	if (SUCCEEDED(result))
	{
		upload->flags |= 0x10000;
		if (upload->delay > 60000)
			upload->delay = 60000;
		task_init(&upload->wait);
		upload->wait.run = &c_client::web_request_file_run;
		upload->wait.event = task->event;
		upload->wait.state = 0;
		s_upload_calls *stream = &upload->stream;
		stream->more = &c_client::web_request_has_more;
		stream->received = &c_client::web_request_no_callback;
		stream->notify = &c_client::web_request_read_block;
		stream->close = 0;
		stream->before = 0;
		stream->block = &upload->wait;
		stream->after = 0;
		dword size = sizeof(task->input);
		result = storage_put_upload_head(task, 0, 0, task->input, &size);
		if (SUCCEEDED(result))
		{
			if (task->name.facility == FACILITY_TEAM)
			{
				dword left = sizeof(task->input) - size;
				result = storage_add_teams(FACILITY_TEAM, task->user, (char *)task->input + size, &left, task->event, &task->teams_task);
				if (FAILED(result))
					return result;
				size += left;
			}
			result = web_request_start("/stfd/writefile.ashx", 0, 0, task->input, size, upload);
			if (SUCCEEDED(result))
			{
				task->flags |= FILES_WAIT;
				task->step = STEP_SENDING;
			}
		}
	}
	return result;
}

// Step 14: waits until the cabinet is sent.
// @retail 0x3ac62b
HRESULT c_client::storage_upload_sending(s_files_task *task)
{
	HRESULT result = task_continue(&task->upload);
	if (result != 0)
	{
		if (SUCCEEDED(result))
		{
			task->step = STEP_WAIT_AFTER;
			result = 0;
		}
	}
	else
		task->flags |= FILES_WAIT;
	return result;
}

// Step 15: runs the task that came with the name to follow the transfer, if there is one.
// @retail 0x3ac658
HRESULT c_client::storage_upload_wait_after(s_files_task *task)
{
	HRESULT result = 0;
	if (task->name.after != 0)
	{
		result = task_continue((void *)task->name.after);
		if (result == 0 || FAILED(result))
			goto done;
		result = 0;
	}
	task->step = STEP_CLEAN_UP;
done:
	return result;
}

// Step 16, and after an error: closes everything and deletes the cabinet and the signature file.
// @retail 0x3ac682
HRESULT c_client::storage_upload_clean_up(s_files_task *task)
{
	web_request_shut_down(&task->upload);
	function_36d1d7();
	close_file(&task->read.file);
	close_file(&task->write.file);
	close_file(&task->cabinet_file);
	strcpy(task->path, task->directory);
	strcat(task->path, "contentmeta.xbx");
	DeleteFileA(task->path);
	strcpy(task->path, task->directory);
	strcat(task->path, "$.$$$");
	DeleteFileA(task->path);
	if (task->name.before != 0)
	{
		task_close((void *)task->name.before);
		task->name.before = 0;
	}
	if (task->name.after != 0)
	{
		task_close((void *)task->name.after);
		task->name.after = 0;
	}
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
	task->step = STEP_DONE;
	return 0;
}

// Does the next step of the task. Unless a read or write is under way, it sets the event itself, so that the caller comes back
// at once.
// @retail 0x3ac7cb
HRESULT c_client::storage_upload_step(s_files_task *task)
{
	HRESULT result;
	if (task->step < STEP_DONE)
		result = (this->*g_online_storage_upload_steps[task->step])(task);
	else if (task->step != STEP_DONE)
		result = E_FAIL;
	if (FAILED(result))
	{
		storage_upload_clean_up(task);
		task->result = result;
		task->step = STEP_DONE;
	}
	if (task->event != 0 && !(task->flags & FILES_WAIT))
		function_2d61cb(task->event);
	else
		task->flags &= ~FILES_WAIT;
	if (task->step == STEP_DONE)
	{
		result = task->result;
		if (SUCCEEDED(result))
			result = ONLINE_DONE;
	}
	return result;
}

// Ends the task and frees it.
// @retail 0x3ac847
void c_client::storage_upload_close(s_files_task *task)
{
	storage_upload_clean_up(task);
	task->state = 5;
	if (task->upload.pooled)
		heap_free(task);
	else
		memory_free_untagged(task);
}

// Fills in a new task: checks the name of the file and copies it with the tasks that come with it.
// @retail 0x3ac879
HRESULT c_client::storage_upload_init(s_files_task *task, dword title_id, long user, s_file_name *name, const char *directory, dword flags, void *event)
{
	HRESULT result;
	s_service_info service;
	dword size;
	dword length = strlen(directory);
	memset(task, 0, 0x21f58);
	task_init(task);
	task->step = STEP_LIST;
	task->cabinet_file = (void *)-1;
	task->event = event;
	task->title_id = title_id;
	task->user = user;
	task->flags = flags;
	task->run = &c_client::storage_upload_step;
	task->cleanup = &c_client::storage_upload_close;
	task->state = 1;
	result = service_get_info(15, &service);
	if (SUCCEEDED(result))
	{
		if (FAILED(storage_check_facility(name->facility)))
			result = STORAGE_BAD_FACILITY;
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
						result = STORAGE_BAD_NAME;
						goto done;
					}
					task->name.before = task->name.data + (name->before - name->data);
				}
				if (name->after != 0)
				{
					if (name->data == 0)
						result = STORAGE_BAD_NAME;
					else if (name->after < name->data || name->after >= name->data + name->data_size)
					{
						result = STORAGE_BAD_NAME;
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

// Starts to send all files of a folder as one cabinet.
// @retail 0x3aca10
HRESULT c_client::storage_upload_folder_start(long facility, dword user, const wchar *name, qword time, const char *directory, dword flags, void *event, void **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_user *users = logon_get_users();
	if (users == 0 || users[user].id == 0)
		return ONLINE_NO_USER;
	if (user >= 4)
		return ONLINE_NO_SUCH_USER;
	HRESULT result;
	long pooled = (flags >> 30) & 1;      // from the heap of the library itself
	dword size = 0x2210c;
	if (facility == FACILITY_TEAM)
		size = 0x22160;
	s_files_task *task = (s_files_task *)(pooled ? heap_allocate_cleared(size, 0x20ac) : memory_allocate_cleared(size, 0x20ac));
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->upload.pooled = pooled;
	char text[0x100];
	size = WideCharToMultiByte(0, 0, name, wcslen(name) + 1, text, sizeof(text), 0, 0);
	if (size == 0)
	{
		result = STORAGE_BAD_TEXT;
		goto failed;
	}
	s_file_name *file = (s_file_name *)task->extra;
	file->size = 0x198;
	result = storage_write_name(facility, 1, user, text, 0, 0, 0, 0, (const s_time *)&time, 0, file->body, &file->size);
	if (FAILED(result))
		goto failed;
	file->size -= sizeof(s_upload_head);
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
	task_init(&task->file_found);
	task->file_found.event = event;
	task->file_found.run = &c_client::storage_upload_count_file;
	task->file_found.cleanup = 0;
	strcpy(task->path, task->directory);
	result = folder_walk_init(task->path, 0, 0x200, 0, 0, &task->file_found, event, &task->find);
	if (FAILED(result))
		goto failed;
	result = storage_lookup_start(name, 0, 1, event, &task->name_task);
	if (FAILED(result))
		goto failed;
	size = sizeof(task->input);
	result = storage_add_teams(facility, user, (char *)task->input, &size, event, &task->teams_task);
	if (FAILED(result))
		goto failed;
	char path[0x200];
	strcpy(path, directory);
	strcat(path, "\\contentmeta.xbx");
	if (XcsCreateSignatureFile(path, directory) && XcsSetSignatureFileInformationEx(storage_title_id, 0, 0, 0, 0x80000000, path, 0))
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

// Step 4: works out where everything goes in the cabinet, creates the file for it and checks the free space of the drive.
// @retail 0x3ad1b1
HRESULT c_client::storage_upload_start_cabinet(s_files_task *task)
{
	HRESULT result;
	task->file_count++;
	s_cabinet *cabinet = &task->cabinet;
	task->folder_count = 2;
	cabinet->signature = 'FCSM';
	cabinet->reserved_4 = 0;
	cabinet->reserved_c = 0;
	cabinet->files_offset = task->folder_count * sizeof(s_cabinet_folder) + 0x180;
	cabinet->reserved_14 = 0;
	cabinet->version = 0x103;
	cabinet->folder_count = (word)task->folder_count;
	cabinet->file_count = (word)task->file_count;
	cabinet->flags = 4;
	cabinet->set = 0;
	cabinet->number = 0;
	cabinet->head_extra = 0x158;
	cabinet->folder_extra = 0x1c;
	cabinet->block_extra = 0;
	task->write_position.low = (task->relative_names_size + task->file_count * 16 + cabinet->files_offset + 0x20f) & ~0x1ff;
	dword blocks = (task->signature_size + 0x7fff) >> 15;
	task->packed_signature_size = task->signature_size + blocks * 8;
	dword rounded = (task->packed_signature_size + 0x1ff) & ~0x1ff;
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
	task->packed_size = task->folders[1].offset;
	task->entries_position.value = cabinet->files_offset;
	task->names_size = task->names_offset;
	task->names_offset = 0;
	strcpy(task->path, task->directory);
	strcat(task->path, "$.$$$");
	qword available, unused;
	void *file = CreateFileA(task->path, 0xc0000000, 3, 0, 2, 0x60000000, 0);
	if (file == (void *)-1)
	{
		result = LAST_ERROR();
		goto done;
	}
	task->cabinet_file = CreateFileA(task->path, 0x40000000, 3, 0, 3, 0, 0);
	if (task->cabinet_file == (void *)-1)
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
		result = E_DISK_FULL;
		goto failed;
	}
	task->write.file = file;
	function_2d6f90(&task->folder_sha);
	function_2d6f90(&task->files_sha);
	result = ::cabinet_write_file_entry(task, 0, "contentmeta.xbx", task->signature_size, 0, 0);
	if (FAILED(result))
	{
failed:
		CloseHandle(file);
	}
	else
		task->step = STEP_START_SIGNATURES;
done:
	return result;
}

// Step 6: opens the next file, writes its entry and starts to read. After the last one it finishes the folder and writes what
// is left.
// @retail 0x3ad491
HRESULT c_client::storage_upload_next_file(s_files_task *task)
{
	HRESULT result = 0;
	void *file = (void *)-1;
	if (task->file_index < task->file_count && task->names_offset < task->names_size)
	{
		s_large size;
		const char *name = task->names + task->names_offset;
		file = CreateFileA(name, 0x80000000, 1, 0, 3, 0x60000000, 0);
		if (file == (void *)-1)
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
			result = E_FILE_INVALID;
			goto failed;
		}
		task->file_size = size.low;
		task->file_position.value = 0;
		task->read.file = file;
		function_2d6f90(&task->file_sha);
		result = ::cabinet_write_file_entry(task, task->folder_size, task->names + task->names_offset + strlen(task->directory), task->file_size, (word)task->folder, 0);
		if (FAILED(result))
			goto failed;
		file_transfer_init(task->read.file, task->input, 0x8000, task->file_position, task->event, &task->read);
		result = file_transfer_start(&task->read, 1);
		if (FAILED(result))
			goto failed;
		task->flags |= FILES_WAIT;
		task->step = STEP_READ;
		goto done;
	}
	else
	{
		function_2d6f84(&task->folder_sha, task->folders[task->folder].digest.hash);
		memset(task->folders[task->folder].digest.nonce, 0, sizeof(task->folders[0].digest.nonce));
		task->folder++;
		if (task->output_used != 0)
		{
			file_transfer_init(task->write.file, task->output, (task->output_used + 0x1ff) & ~0x1ff, task->write_position, task->event, &task->write);
			result = file_transfer_start(&task->write, 0);
			if (FAILED(result))
				goto failed;
			task->flags |= FILES_WAIT;
			task->step = STEP_LAST_WRITE;
		}
		else
			task->step = STEP_END_CABINET;
		goto done;
	}
failed:
	if (file != (void *)-1)
		CloseHandle(file);
done:
	return result;
}
