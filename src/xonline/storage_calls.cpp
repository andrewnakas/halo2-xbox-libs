// Online library: storage server: the entries for the title, sending a block of memory, and the progress of a transfer.
// Each entry hands over to the method that it names: names in storage_names.cpp, downloads in storage_download.cpp, folders in
// storage_upload.cpp. A block is sent by storage_upload_memory_start, which lets storage_block_start (storage_names.cpp) do the work.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "signatures.h"
#include "layout_checks.h"

#pragma pack(push, 4)
struct s_block_request : s_file_request   // finds the server and adds the teams of the user
{
	byte buffer[0x1000];          // 0x2c: head and body of the request go through it part by part
};

struct s_block_task               // a transfer that sends one block. The record of the name follows, for a team with room for the user's teams
{
	s_request upload;             // 0x0
	s_block_request file_request; // 0x150
};
CHECK_SIZE(s_block_task, 0x117c);
#pragma pack(pop)

#define k_tag_upload_from_memory 0x20a8

// Makes the name of a file on the storage server; the size is in characters (public entry).
// @retail 0x3ab6b1
extern "C" HRESULT __stdcall XOnlineStorageCreateServerPath(long facility, qword user_id, qword team_id, const wchar *name, wchar *path, dword *size)
{
	return g_online_client->storage_make_path(facility, user_id, team_id, name, path, size);
}

// Starts installing a stored package in the specified folder or the default folder for its storage type.
// @retail 0x3ab6db
extern "C" HRESULT __stdcall XOnlineStorageDownload(dword facility, dword user, const wchar *name, const char *directory, dword flags,
	void *event, s_install **out)
{
	return g_online_client->storage_download(facility, user, name, directory, flags, event, out);
}

// Starts a block download, leaving the copy into the caller's buffer to XOnlineStorageDownloadToMemoryGetResults.
// @retail 0x3ab6ea
extern "C" HRESULT __stdcall XOnlineStorageDownloadToMemory(dword facility, dword user, const wchar *name, void *buffer, dword size, dword flags,
	void *event, s_file_task **out)
{
	return g_online_client->storage_download_to_memory(facility, user, name, buffer, size, flags, event, out);
}

// Copies the downloaded block and returns its size and two values from the file header.
// @retail 0x3ab6f9
extern "C" HRESULT __stdcall XOnlineStorageDownloadToMemoryGetResults(s_file_task *task, void **data, dword *size, dword *total,
	s_time *first_detail, s_time *second_detail)
{
	return g_online_client->storage_download_get_result(task, data, size, total, first_detail, second_detail);
}

// Starts to send a block of memory as a file; its signature goes with the name. The title must keep the block until the task has ended.
// Returns k_storage_bad_text if the name cannot be converted, E_FAIL if there can be no signature, or the error of a step. As in the
// original it is not tested whether there is memory for the task: without it the first write goes to an address near 0.
// @retail 0x3acd01
HRESULT c_client::storage_upload_memory_start(long facility, dword user, const wchar *name, qword time, const void *data, dword size,
	dword flags, void *event, void **out)
{
	HRESULT result;
	long team = facility == k_facility_team;
	if (this == 0)
		return k_online_not_started;
	// the task, with room for the name
	long pooled = (flags >> k_storage_from_own_heap) & 1;
	dword length = sizeof(s_block_task) + k_storage_name_most;
	if (team)
		length += k_teams_of_one_size;
	s_block_task *task = (s_block_task *)allocate(pooled, length, k_tag_upload_from_memory);
	s_block_request *file_request = &task->file_request;
	byte *transfer_buffer = file_request->buffer;
	byte *name_body = transfer_buffer + sizeof(file_request->buffer);
	task->upload.pooled = pooled;
	// where the server is, and the name as 8-bit text (code page 0, the one of the kernel)
	result = service_get_info(k_service_storage, (s_service_info *)&task->upload.address);
	if (FAILED(result))
		goto failed;
	char text[k_storage_text_most];
	length = WideCharToMultiByte(0, 0, name, wcslen(name) + 1, text, sizeof(text), 0, 0);
	if (length == 0)
	{
		result = k_storage_bad_text;
		goto failed;
	}
	// the signature of the block, which goes with the name
	byte hash[k_digest_size];
	memset(hash, 0, sizeof(hash));
	void *signature;
	signature = XCalculateSignatureBegin(k_signature_storage_block);
	if (signature != INVALID_HANDLE_VALUE)
	{
		XCalculateSignatureUpdate(signature, data, size);
		XCalculateSignatureEnd(signature, hash);
		length = k_storage_name_most;
		result = storage_write_name(facility, k_action_write, user, text, 0, k_packing_block, size, size, (const s_time *)&time, hash, name_body, &length);
		if (FAILED(result))
			goto failed;
		// start the request
		dword space = k_storage_name_most;
		if (team)
			space += k_teams_of_one_size;
		result = storage_block_start(facility, user, (s_file_task *)task, name, (char *)name_body, length, space, 0, "/stfd/writefile.ashx",
			transfer_buffer, sizeof(file_request->buffer), data, size, flags, k_long_timeout, event, file_request,
			&c_client::storage_file_request_run, &c_client::storage_block_close, 0);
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

// Gets how far a transfer is: percent, bytes that are done, bytes in all; each only if it is asked for. The method in `run` tells the
// kind of the task: a package that comes, a folder that is sent, or one block, sent or read. A folder counts twice: written to the
// cabinet, then sent. Of a block the bytes of the answer count, too, once the server has said how many they are. 0 percent if the bytes in all
// are 0. Returns 0, E_INVALIDARG for any other task, or k_online_not_started without the client.
// @retail 0x3acec8
HRESULT c_client::storage_get_progress(void *task, dword *percent, qword *out_done, qword *out_total)
{
	HRESULT result;
	qword done, total;
	if (this == 0)
		return k_online_not_started;
	s_files_task *files = (s_files_task *)task;
	s_request *request = (s_request *)task;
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
		result = web_request_get_progress(request, percent, &done, &total);
		done += request->done;
		total += request->total;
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

// Uploads the files in a folder as one cabinet, using the supplied server path.
// @retail 0x3ad149
extern "C" HRESULT __stdcall XOnlineStorageUploadByServerPath(long facility, dword user, const wchar *name, qword time,
	const char *directory, dword flags,
	void *event, void **out)
{
	return g_online_client->storage_upload_folder_start(facility, user, name, time, directory, flags, event, out);
}

// Starts uploading a memory block that the caller must keep until the task ends.
// @retail 0x3ad176
extern "C" HRESULT __stdcall XOnlineStorageUploadFromMemory(long facility, dword user, const wchar *name, qword time, const void *data, dword size,
	dword flags, void *event, void **out)
{
	return g_online_client->storage_upload_memory_start(facility, user, name, time, data, size, flags, event, out);
}

// Reports transferred and total bytes and percent complete, counting a folder once for packing and again for sending.
// @retail 0x3ad1a6
extern "C" HRESULT __stdcall XOnlineStorageGetProgress(void *task, dword *percent, qword *done, qword *total)
{
	return g_online_client->storage_get_progress(task, percent, done, total);
}
