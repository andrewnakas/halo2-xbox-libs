// Online library: storage server: the entries for the title, sending a block of memory, and the progress of a transfer.
// Each entry hands over to the method that it names: names in storage_names.cpp, downloads in storage_download.cpp, folders in
// storage_upload.cpp. A block is sent by storage_upload_memory_start, which lets storage_block_start (storage_names.cpp) do the work.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

#pragma pack(push, 4)
struct s_block_task               // a transfer that sends one block, 0x1314 bytes; for a team the room for the teams of the user follows
{
	s_request upload;             // 0x0
	s_file_request file_request;  // 0x150: the task that finds the server and adds the teams of the user
	byte buffer[0x1000];          // 0x17c: of the request: head and body go through it part by part
	byte name[k_storage_name_most]; // 0x117c: the record of the name
};
CHECK_SIZE(s_block_task, 0x1314);
#pragma pack(pop)

#define k_tag_upload_from_memory 0x20a8
#define k_signature_of_block 4             // the kind of signature

// Public entry: makes the name of a file on the storage server; the size is in characters.
// @retail 0x3ab6b1
HRESULT __stdcall XOnlineStorageCreateServerPath(long facility, qword user_id, qword team_id, const wchar *name, wchar *path, dword *size)
{
	return g_online_client->storage_make_path(facility, user_id, team_id, name, path, size);
}

// Public entry: brings a stored package into a folder.
// @retail 0x3ab6db
HRESULT __stdcall XOnlineStorageDownload(dword facility, dword user, const wchar *name, const char *directory, dword flags, void *event, s_install **out)
{
	return g_online_client->storage_download(facility, user, name, directory, flags, event, out);
}

// Public entry: brings a stored block into memory.
// @retail 0x3ab6ea
HRESULT __stdcall XOnlineStorageDownloadToMemory(dword facility, dword user, const wchar *name, void *buffer, dword size, dword flags, void *event, s_file_task **out)
{
	return g_online_client->storage_download_to_memory(facility, user, name, buffer, size, flags, event, out);
}

// Public entry: copies what has come of a block into the memory that was named at the start, and gives its size and times.
// @retail 0x3ab6f9
HRESULT __stdcall XOnlineStorageDownloadToMemoryGetResults(s_file_task *task, void **data, dword *size, dword *total, s_time *out_8, s_time *out_86)
{
	return g_online_client->storage_download_get_result(task, data, size, total, out_8, out_86);
}

// Starts to send a block of memory as a file; its signature goes with the name. The title must keep the block until the task is over.
// k_storage_bad_text if the name cannot be converted, E_FAIL if there can be no signature, or the error of a step. Whether there is memory
// for the task is not checked, as in the original.
// @retail 0x3acd01
HRESULT c_client::storage_upload_memory_start(long facility, dword user, const wchar *name, qword time, const void *data, dword size, dword flags, void *event, void **out)
{
	HRESULT result;
	long team = facility == k_facility_team;
	if (this == 0)
		return k_online_not_started;
	long pooled = (flags >> k_storage_from_own_heap) & 1;
	dword length = sizeof(s_block_task);
	if (team)
		length = sizeof(s_block_task) + k_teams_of_one_size;
	s_block_task *task = (s_block_task *)(pooled ? heap_allocate_cleared(length, k_tag_upload_from_memory) : memory_allocate_cleared(length, k_tag_upload_from_memory));
	byte *volatile body;                 // volatile only for the compiler
	byte *next = task->buffer;
	body = next;
	byte *name_body = next + sizeof(task->buffer);
	task->upload.pooled = pooled;
	result = service_get_info(k_service_storage, (s_service_info *)&task->upload.address);
	if (FAILED(result))
		goto failed;
	char text[0x100];
	length = WideCharToMultiByte(0, 0, name, wcslen(name) + 1, text, sizeof(text), 0, 0);
	if (length == 0)
	{
		result = k_storage_bad_text;
		goto failed;
	}
	byte hash[k_sha1_size];
	memset(hash, 0, sizeof(hash));
	void *signature = XCalculateSignatureBegin(k_signature_of_block);
	if (signature != k_invalid_handle)
	{
		XCalculateSignatureUpdate(signature, data, size);
		XCalculateSignatureEnd(signature, hash);
		length = k_storage_name_most;
		result = storage_write_name(facility, k_action_write, user, text, 0, k_packing_block, size, size, (const s_time *)&time, hash, name_body, &length);
		if (FAILED(result))
			goto failed;
		dword space = k_storage_name_most;
		if (team)
			space += k_teams_of_one_size;
		s_file_request *file_request = &task->file_request;
		result = storage_block_start(facility, user, (s_file_task *)task, name, (char *)name_body, length, space, 0, "/stfd/writefile.ashx", body, sizeof(task->buffer), data, size, flags, k_long_timeout, event, file_request, &c_client::storage_file_request_run, &c_client::storage_block_close, 0);
		if (FAILED(result))
			goto failed;
		*out = task;
		goto done;
	}
	else
		result = E_FAIL;
failed:
	if (pooled)
		heap_free(task);
	else
		memory_free_untagged(task);
done:
	return result;
}

// How far a transfer is: percent, bytes that are done, bytes in all; each only if it is asked for. The method in `run` tells the kind of
// the task: a package that comes, a folder that is sent, or one block, sent or read. A folder counts twice: written to the cabinet, then
// sent. 0 percent if the bytes in all are 0; while the server has not said the size of its answer, the size of the buffer counts for it.
// E_INVALIDARG for any other task, else what the request says about itself.
// @retail 0x3acec8
HRESULT c_client::storage_get_progress(void *task, dword *percent, qword *out_done, qword *out_total)
{
	HRESULT result;
	qword done, total;
	if (this == 0)
		return k_online_not_started;
	s_files_task *files = (s_files_task *)task;
	s_request *upload = (s_request *)task;
	if (files->run == (files_callback)&c_client::web_download_run)
		result = web_download_get_progress((s_web_request *)task, percent, &done, &total);
	else if (files->run == &c_client::storage_upload_step)
	{
		result = web_request_get_progress(&files->upload, percent, &done, &total);
		done += files->written;
		total = (long)(files->cabinet.size * 2);   // it is written once and sent once
		if (percent != 0)
		{
			if (total == 0)
				*percent = 0;
			else
			{
				*percent = (dword)(done * 100 / total);
				if (*percent > 100)
					*percent = 100;
			}
		}
	}
	else if (files->run == (files_callback)&c_client::web_request_run)
	{
		// what is sent, and what is received
		result = web_request_get_progress((s_request *)task, percent, &done, &total);
		done += upload->done;
		total += upload->total;
		if (percent != 0)
		{
			if (total == 0)
				*percent = 0;
			else
				*percent = (dword)(done * 100 / total);
		}
	}
	else
	{
		result = E_INVALIDARG;
		goto done;
	}
	if (out_done != 0)
		*out_done = done;
	if (out_total != 0)
		*out_total = total;
done:
	return result;
}

// Public entry: sends the files of a folder.
// @retail 0x3ad149
HRESULT __stdcall XOnlineStorageUploadByServerPath(long facility, dword user, const wchar *name, qword time, const char *directory, dword flags, void *event, void **out)
{
	return g_online_client->storage_upload_folder_start(facility, user, name, time, directory, flags, event, out);
}

// Public entry: sends a block of memory.
// @retail 0x3ad176
HRESULT __stdcall XOnlineStorageUploadFromMemory(long facility, dword user, const wchar *name, qword time, const void *data, dword size, dword flags, void *event, void **out)
{
	return g_online_client->storage_upload_memory_start(facility, user, name, time, data, size, flags, event, out);
}

// Public entry: how far a transfer is.
// @retail 0x3ad1a6
HRESULT __stdcall XOnlineStorageGetProgress(void *task, dword *percent, qword *done, qword *total)
{
	return g_online_client->storage_get_progress(task, percent, done, total);
}
