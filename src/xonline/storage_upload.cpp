// Online library: sending the files of a folder to the storage server. The files are put into a cabinet, a file "$.$$$" in the same folder,
// which is signed and sent; nothing is compressed. Begin with storage_upload_folder_start; storage_upload_step then calls one function for
// each step, STEP_LIST to STEP_CLEAN_UP, and storage_upload_close ends the task. The functions stand in the order of the executable:
// steps 4 and 6 are at the end of the file.
//
// The cabinet: head and signature (0x180 bytes), the list of two folders, the list of files, zeros up to the first folder; the first
// folder is the signature file of the files, the second, from a whole sector on, the files one behind the other. The data of
// a folder are in blocks of up to 32 KB, each with a head of 8 bytes. The files are read and the blocks written without buffers of the
// system, so whole sectors at a time; everything else goes through a second handle.
//
// A step returns 0 when the task has to go on; an error ends the task, and storage_upload_step cleans up.
// @flags /O1 /Oi
#include "xonline_lib.h"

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

#define FILES_WAIT 0x80000000                 // the end of a read or write sets the event: the task must not set it itself

#define STORAGE_FROM_OWN_HEAP 30              // number of the bit in the caller's flags: the memory is from the heap of the library

#define CABINET_NAME "$.$$$"                  // of the file for the cabinet, in the folder that is sent
#define CABINET_VERSION 0x103                 // 1.3
#define CABINET_HAS_RESERVED 4                // s_cabinet.flags
#define BLOCK_SIZE 0x8000                     // bytes of a file in one block of the cabinet, and what is read at once
#define BLOCK_SHIFT 15
#define BLOCK_HEAD 8                          // bytes in front of each block: s_block
#define ENTRY_SIZE 16                         // of a file in the list: s_cabinet_file, without the name

#define SIGNATURE_WITH_LOGON_KEY 8            // the kind of signature
#define SIGNATURE_OF_PART 1                   // for XcsRegisterSignatureWithData: of a part of a file
#define SIGNATURE_IS_SIGNED 0x80000000        // for XcsSetSignatureFileInformationEx: the head of the file gets a signature

#define TAG_UPLOAD_FOLDER 0x20ac

// of the task, with the name behind it
#define TASK_SIZE (sizeof(s_files_task) - sizeof(((s_files_task *)0)->extra) + sizeof(s_file_name) - 4 + STORAGE_NAME_MOST)

// of Win32
#define GENERIC_READ 0x80000000
#define GENERIC_WRITE 0x40000000
#define SHARE_READ 1
#define SHARE_READ_WRITE 3
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define FILE_DIRECT 0x60000000                // FILE_FLAG_OVERLAPPED, FILE_FLAG_NO_BUFFERING
#define DUPLICATE_SAME_ACCESS 2

#pragma pack(push, 4)
struct s_block { dword checksum; word packed_size; word size; byte data[1]; };   // the checksum is always 0
#pragma pack(pop)

extern void *g_signature_file_handle;         // the signature file that is being written
extern files_callback const g_online_storage_upload_steps[17];

void signature_file_give_up();                       // gives up the signature file and all that was entered

// the steps of the files task, in the order of the table g_online_storage_upload_steps
enum
{
	STEP_LIST,                    // lists the files, adds up their sizes
	STEP_WAIT_BEFORE,
	STEP_FIND_SERVER,
	STEP_WAIT_TEAMS,
	STEP_START_CABINET,           // makes the file for the cabinet
	STEP_START_SIGNATURES,
	STEP_NEXT_FILE,               // for each file these four, READ and WRITE once for each block
	STEP_READ,
	STEP_WRITE,
	STEP_END_FILE,
	STEP_LAST_WRITE,
	STEP_ADD_SIGNATURES,
	STEP_END_CABINET,             // writes the head
	STEP_SEND,
	STEP_SENDING,
	STEP_WAIT_AFTER,
	STEP_CLEAN_UP,
	STEP_DONE
};

// s_files_task.state; only set
#define FILES_STARTED 1
#define FILES_CLOSED 5

// closes a file if it is open
__forceinline void close_file(void **file)
{
	if (*file != INVALID_HANDLE && *file != 0)
	{
		CloseHandle(*file);
		*file = INVALID_HANDLE;
	}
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
	dword length = strlen(name) + ENTRY_SIZE + 1;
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
// room in bytes and becomes the size that is needed; E_BUFFER_TOO_SMALL if that is more. STORAGE_BAD_NAME if the name is damaged,
// ONLINE_NO_USER if the user in it is not logged on any more.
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
			if (memcmp(&((s_storage_name *)task->name.body)->user_id, &users[i].id, sizeof(qword)) == 0)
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
			head->user_flags = users[i].flag_bytes[1];
			head->field_8a = 0;
			memcpy(head->hash, task->names, sizeof(head->hash));      // storage_upload_end_cabinet has put it there
			memset(head->unknown_22, 0, sizeof(head->unknown_22));
		}
		if (size > *out_size)
			result = E_BUFFER_TOO_SMALL;
	}
	*out_size = size;
	return result;
}

// Called for each file that is found: keeps its path, adds up the sizes and enters it into the signature file with an empty hash, so that
// the size of that file becomes known. Leaves out the signature file and the cabinet of an earlier attempt. ONLINE_DONE when the file
// is entered; E_TOO_MANY_NAMES if the paths are more than 64 KB, or the error of the system.
// @retail 0x3ab9f4
HRESULT c_client::storage_upload_count_file(s_file_callback *callback)
{
	s_files_task *task = (s_files_task *)((byte *)callback - 0x1424);     // the callback is s_files_task.file_found,
	s_walk_task *find = (s_walk_task *)((byte *)callback - 0x378);        // the walk stands in front of it
	byte hash[0x14] = { 0 };
	dword length = find->length + strlen(find->found.name);
	if (length + task->names_offset >= sizeof(task->names))
		return E_TOO_MANY_NAMES;
	strcpy(task->names + task->names_offset, find->path);
	strcpy(&task->names[task->names_offset + find->length], find->found.name);
	const char *name = task->names + task->names_offset + strlen(task->directory);
	if (_stricmp(name, SIGNATURE_FILE) != 0 && _stricmp(name, CABINET_NAME) != 0)
	{
		task->files_size += find->found.size;
		task->disk_size += (find->found.size + CLUSTER_MASK) & ~CLUSTER_MASK;
		task->packed_size += find->found.size + ((find->found.size + BLOCK_SIZE - 1) >> BLOCK_SHIFT) * BLOCK_HEAD;
		if (!XcsRegisterSignatureWithData(-1, SIGNATURE_OF_PART, hash, sizeof(hash), name, 0, find->found.size, hash, find->found.size))
			return LAST_ERROR();
		task->names_offset += length + 1;
		task->relative_names_size += strlen(name) + 1;
		task->file_count++;
	}
	return ONLINE_DONE;
}

// Step 0: goes through the files of the folder. At the end it writes the signature file once to learn its size, deletes it again, and
// checks the size of all against the limit in the name. STORAGE_NO_FILES, STORAGE_TOO_LARGE, or the error of the system.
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
			strcat(task->path, SIGNATURE_FILE);
			if (XcsWriteSignatureFile())
			{
				if (GetFileAttributesExA(task->path, 0, &information))
				{
					task->signature_size = information.size;
					task->disk_size += (information.size + CLUSTER_MASK) & ~CLUSTER_MASK;
					// the wish stands behind the text of the name
					if (task->packed_size > ((s_write_wish *)(task->name.body + sizeof(s_storage_name) + task->name_length))->largest_size)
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
			task->step = STEP_WAIT_TEAMS;
			result = 0;
		}
	}
	return result;
}

// Step 3: waits until the teams of the user are known, if they had to be asked for. The error of that task if they cannot be had.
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

// Step 5: starts the signature file again, this time for the real hashes. The error of the system if that fails.
// @retail 0x3abd12
HRESULT c_client::storage_upload_start_signatures(s_files_task *task)
{
	HRESULT result = 0;
	strcpy(task->path, task->directory);
	strcat(task->path, SIGNATURE_FILE);
	if (XcsCreateSignatureFile(task->path, task->directory) && XcsSetSignatureFileInformationEx(task->title_id, 0, 0, 0, SIGNATURE_IS_SIGNED, task->path, 0))
		task->step = STEP_NEXT_FILE;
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
	size += BLOCK_HEAD;
	task->folders[task->folder].block_count++;
	XcSHAUpdate_2d6f8a(&task->folder_sha, block, size);
	task->output_used += size;
	file_transfer_init(task->write.file, task->output, task->output_used & ~SECTOR_MASK, task->write_position, task->event, &task->write);
	result = file_transfer_start(&task->write, 0);
	if (SUCCEEDED(result))
	{
		if (task->file_position.value < task->file_size)
		{
			file_transfer_init(task->read.file, task->input, BLOCK_SIZE, task->file_position, task->event, &task->read);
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
				task->step = STEP_END_FILE;
			else
				task->step = STEP_READ;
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
	byte hash[0x14];
	CloseHandle(task->read.file);
	task->read.file = INVALID_HANDLE;
	XcSHAFinal_2d6f84(&task->file_sha, hash);
	const char *name = task->names + task->names_offset;
	dword length = strlen(name);
	if (!XcsRegisterSignatureWithData(-1, SIGNATURE_OF_PART, hash, sizeof(hash), name + strlen(task->directory), 0, task->file_size, task->input, task->file_size))
		result = LAST_ERROR();
	else
	{
		task->file_index++;
		task->names_offset += length + 1;
		task->step = STEP_NEXT_FILE;
	}
	return result;
}

// Step 10: when the last sector of the files is written. The error of the transfer if it failed.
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

// Step 11: finishes the signature file and copies it into the first folder of the cabinet. Writing it closes it, so a second handle is
// taken first. The error of the system if something fails.
// @retail 0x3ac130
HRESULT c_client::storage_upload_add_signatures(s_files_task *task)
{
	HRESULT result;
	void *file = INVALID_HANDLE;
	s_large size;
	dword from, to, count;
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
	XcSHAInit_2d6f90(&task->folder_sha);
	from = 0;
	to = task->folders[0].offset;
	do
	{
		s_overlapped overlapped;
		memset(&overlapped, 0, sizeof(overlapped));
		overlapped.offset = from;
		overlapped.offset_high = 0;
		if (!ReadFile(file, task->output + BLOCK_HEAD, BLOCK_SIZE, &count, &overlapped))
		{
			result = LAST_ERROR();
			goto done;
		}
		from += count;
		s_block *block = (s_block *)task->output;
		block->checksum = 0;
		block->packed_size = (word)count;
		block->size = (word)count;
		count += BLOCK_HEAD;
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
	task->step = STEP_END_CABINET;
	result = 0;
done:
close:
	if (file != INVALID_HANDLE)
		CloseHandle(file);
	return result;
}

// Step 12: fills in the hashes, signs the head of the cabinet, writes head and folders, and cuts the file to its size. The SHA-1 of the
// signature is kept in `names`, which is free by now, for the head of the request. The error of the system if something fails.
// @retail 0x3ac2d0
HRESULT c_client::storage_upload_end_cabinet(s_files_task *task)
{
	task->cabinet.size = task->packed_size;
	HRESULT result = cabinet_fill_file_list(task);
	if (FAILED(result))
		return result;
	XcSHAFinal_2d6f84(&task->files_sha, task->cabinet.files_digest.hash);
	memset(task->cabinet.files_digest.nonce, 0, sizeof(task->cabinet.files_digest.nonce));
	XcSHAInit_2d6f90(&task->files_sha);
	XcSHAUpdate_2d6f8a(&task->files_sha, task->folders, task->folder_count * sizeof(s_cabinet_folder));
	XcSHAFinal_2d6f84(&task->files_sha, task->cabinet.folders_digest.hash);
	memset(task->cabinet.folders_digest.nonce, 0, sizeof(task->cabinet.folders_digest.nonce));
	s_large position;
	position.low = 0;
	position.high = 0;
	if (!SetFilePointerEx(task->cabinet_file, position, &position, 0))
		return LAST_ERROR();
	byte *head = task->output;
	memcpy(head, &task->cabinet, sizeof(s_cabinet));
	head += sizeof(s_cabinet);
	dword count = SIGNATURE_OFFSET - sizeof(s_cabinet);
	memset(head, 0, FOLDERS_OFFSET - sizeof(s_cabinet));
	head += SIGNATURE_OFFSET - sizeof(s_cabinet);
	void *signature = XCalculateSignatureBegin(SIGNATURE_WITH_LOGON_KEY);
	if (signature == INVALID_HANDLE)
		return LAST_ERROR();
	XCalculateSignatureUpdate(signature, task->output, SIGNED_HEAD_SIZE);
	XCalculateSignatureEnd(signature, head);
	count = XCalculateSignatureGetSize(SIGNATURE_WITH_LOGON_KEY);
	XcSHAInit_2d6f90(&task->files_sha);
	XcSHAUpdate_2d6f8a(&task->files_sha, head, count);
	XcSHAFinal_2d6f84(&task->files_sha, task->names);
	if (!WriteFile(task->cabinet_file, task->output, FOLDERS_OFFSET, &count, 0))
		return LAST_ERROR();
	if (!WriteFile(task->cabinet_file, task->folders, task->folder_count * sizeof(s_cabinet_folder), &count, 0))
		return LAST_ERROR();
	CloseHandle(task->cabinet_file);
	task->cabinet_file = INVALID_HANDLE;
	result = file_set_size(task->write.file, task->packed_size);
	if (SUCCEEDED(result))
	{
		task->written += task->folders[1].offset;
		task->step = STEP_SEND;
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
	upload->timeout = LONG_TIMEOUT;
	upload->method = 0;
	HRESULT result = web_request_begin_call(SERVICE_STORAGE, 0, upload, upload->size, &upload->delay, &upload->number);
	if (SUCCEEDED(result))
	{
		upload->flags |= REQUEST_COUNTED;
		if (upload->delay > LONG_TIMEOUT)
			upload->delay = LONG_TIMEOUT;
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
		result = storage_put_upload_head(task, 0, PACKING_CABINET, task->input, &size);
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

// Step 14: waits until the cabinet is sent. The error of the request if it failed.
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

// Step 15: lets the task run that came with the name to follow the transfer, if there is one. Its error is that of all.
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

// Step 16, and after an error: closes everything and deletes the cabinet and the signature file. Always 0.
// @retail 0x3ac682
HRESULT c_client::storage_upload_clean_up(s_files_task *task)
{
	web_request_shut_down(&task->upload);
	signature_file_give_up();
	close_file(&task->read.file);
	close_file(&task->write.file);
	close_file(&task->cabinet_file);
	strcpy(task->path, task->directory);
	strcat(task->path, SIGNATURE_FILE);
	DeleteFileA(task->path);
	strcpy(task->path, task->directory);
	strcat(task->path, CABINET_NAME);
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

// Run: does the next step of the task. Unless a read or write is under way, it sets the event itself, so that the caller comes back at once.
// 0 as long as there are steps, ONLINE_DONE at the end. After an error it cleans up and returns the error, with each further call again.
// @retail 0x3ac7cb
HRESULT c_client::storage_upload_step(s_files_task *task)
{
	HRESULT result;                      // has no value here if the task is over, as in the original; it is set again below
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
		SetEvent(task->event);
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

// Clean-up: ends the task at any time and frees it.
// @retail 0x3ac847
void c_client::storage_upload_close(s_files_task *task)
{
	storage_upload_clean_up(task);
	task->state = FILES_CLOSED;
	if (task->upload.pooled)
		heap_free(task);
	else
		memory_free_untagged(task);
}

// Fills in a new task: checks the name of the file and copies it with the tasks that come with it. These stand in `data` of the name, and
// `before` and `after` must point into it. STORAGE_BAD_FACILITY or STORAGE_BAD_NAME if something of that is wrong, or the error of the
// service.
// @retail 0x3ac879
HRESULT c_client::storage_upload_init(s_files_task *task, dword title_id, long user, s_file_name *name, const char *directory, dword flags, void *event)
{
	HRESULT result;
	s_service_info service;
	dword size;
	dword length = strlen(directory);
	memset(task, 0, sizeof(s_files_task) - sizeof(task->extra));       // `name` may stand in the rest
	task_init(task);
	task->step = STEP_LIST;
	task->cabinet_file = INVALID_HANDLE;
	task->event = event;
	task->title_id = title_id;
	task->user = user;
	task->flags = flags;
	task->run = &c_client::storage_upload_step;
	task->cleanup = &c_client::storage_upload_close;
	task->state = FILES_STARTED;
	result = service_get_info(SERVICE_STORAGE, &service);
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

// Starts to send all files of a folder as one cabinet. `time` goes to the server with the name. ONLINE_NO_USER or ONLINE_NO_SUCH_USER
// without a user, E_OUTOFMEMORY, STORAGE_BAD_TEXT if the name cannot be converted, or the error of a step; then nothing runs. If the
// teams of the user are not known the start fails with ONLINE_TEAMS_UNKNOWN, though the task that asks for them has been made: it is not
// ended, as in the original.
// @retail 0x3aca10
HRESULT c_client::storage_upload_folder_start(long facility, dword user, const wchar *name, qword time, const char *directory, dword flags, void *event, void **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_user *users = logon_get_users();
	if (users == 0 || users[user].id == 0)
		return ONLINE_NO_USER;
	if (user >= 4)                        // too late, as in the original: the user is read above
		return ONLINE_NO_SUCH_USER;
	HRESULT result;
	long pooled = (flags >> STORAGE_FROM_OWN_HEAP) & 1;
	dword size = TASK_SIZE;
	if (facility == FACILITY_TEAM)
		size = TASK_SIZE + TEAMS_OF_ONE_SIZE;
	s_files_task *task = (s_files_task *)(pooled ? heap_allocate_cleared(size, TAG_UPLOAD_FOLDER) : memory_allocate_cleared(size, TAG_UPLOAD_FOLDER));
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
	file->size = STORAGE_NAME_MOST;
	result = storage_write_name(facility, ACTION_WRITE, user, text, 0, PACKING_CABINET, 0, 0, (const s_time *)&time, 0, file->body, &file->size);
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
	char path[0x200];
	strcpy(path, directory);
	strcat(path, "\\" SIGNATURE_FILE);
	if (XcsCreateSignatureFile(path, directory) && XcsSetSignatureFileInformationEx(storage_title_id, 0, 0, 0, SIGNATURE_IS_SIGNED, path, 0))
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
// file as the first file. The room for the signature file ends at a whole sector, where the files begin. E_DISK_FULL or the error of the
// system.
// @retail 0x3ad1b1
HRESULT c_client::storage_upload_start_cabinet(s_files_task *task)
{
	HRESULT result;
	task->file_count++;                  // the signature file
	s_cabinet *cabinet = &task->cabinet;
	task->folder_count = 2;              // the signature file, the files
	cabinet->signature = 'FCSM';
	cabinet->reserved_4 = 0;
	cabinet->reserved_c = 0;
	cabinet->files_offset = task->folder_count * sizeof(s_cabinet_folder) + FOLDERS_OFFSET;
	cabinet->reserved_14 = 0;
	cabinet->version = CABINET_VERSION;
	cabinet->folder_count = (word)task->folder_count;
	cabinet->file_count = (word)task->file_count;
	cabinet->flags = CABINET_HAS_RESERVED;
	cabinet->set = 0;
	cabinet->number = 0;
	cabinet->head_extra = 0x158;         // from 0x28 to the list of folders
	cabinet->folder_extra = sizeof(s_digest);
	cabinet->block_extra = 0;
	task->write_position.low = (task->relative_names_size + task->file_count * ENTRY_SIZE + cabinet->files_offset + sizeof(SIGNATURE_FILE) + SECTOR_MASK) & ~SECTOR_MASK;
	dword blocks = (task->signature_size + BLOCK_SIZE - 1) >> BLOCK_SHIFT;
	task->packed_signature_size = task->signature_size + blocks * BLOCK_HEAD;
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
	task->packed_size = task->folders[1].offset;
	task->entries_position.value = cabinet->files_offset;
	task->names_size = task->names_offset;
	task->names_offset = 0;
	strcpy(task->path, task->directory);
	strcat(task->path, CABINET_NAME);
	qword available, unused;
	void *file = CreateFileA(task->path, GENERIC_READ | GENERIC_WRITE, SHARE_READ_WRITE, 0, CREATE_ALWAYS, FILE_DIRECT, 0);
	if (file == INVALID_HANDLE)
	{
		result = LAST_ERROR();
		goto done;
	}
	task->cabinet_file = CreateFileA(task->path, GENERIC_WRITE, SHARE_READ_WRITE, 0, OPEN_EXISTING, 0, 0);
	if (task->cabinet_file == INVALID_HANDLE)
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
	XcSHAInit_2d6f90(&task->folder_sha);
	XcSHAInit_2d6f90(&task->files_sha);
	result = ::cabinet_write_file_entry(task, 0, SIGNATURE_FILE, task->signature_size, 0, 0);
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

// Step 6: opens the next file, writes its entry and starts to read. After the last one it finishes the folder and writes what is left, with
// what stands behind it in the buffer up to a whole sector; step 12 cuts the file. E_FILE_INVALID for a file of 4 GB and more, or the
// error of the system.
// @retail 0x3ad491
HRESULT c_client::storage_upload_next_file(s_files_task *task)
{
	HRESULT result = 0;
	void *file = INVALID_HANDLE;
	if (task->file_index < task->file_count && task->names_offset < task->names_size)
	{
		s_large size;
		const char *name = task->names + task->names_offset;
		file = CreateFileA(name, GENERIC_READ, SHARE_READ, 0, OPEN_EXISTING, FILE_DIRECT, 0);
		if (file == INVALID_HANDLE)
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
		XcSHAInit_2d6f90(&task->file_sha);
		result = ::cabinet_write_file_entry(task, task->folder_size, task->names + task->names_offset + strlen(task->directory), task->file_size, (word)task->folder, 0);
		if (FAILED(result))
			goto failed;
		file_transfer_init(task->read.file, task->input, BLOCK_SIZE, task->file_position, task->event, &task->read);
		result = file_transfer_start(&task->read, 1);
		if (FAILED(result))
			goto failed;
		task->flags |= FILES_WAIT;
		task->step = STEP_READ;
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
	if (file != INVALID_HANDLE)
		CloseHandle(file);
done:
	return result;
}
