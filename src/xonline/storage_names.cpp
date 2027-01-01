// Online library: what all transfers with the storage server have in common. A file there has a name such as
// "//title.4d530064/t:4d530064/map.bin" (storage_make_path). For the server the name is packed into a record that also says who asks and
// what for (storage_write_name). It has four parts: s_storage_name, the text of the name, the "wish" (s_write_wish or s_read_wish: how the
// file is to be stored or read), and a head for the action (s_upload_head or s_read_head: the title and the file).
// Two functions are about the disk of the console: storage_get_folder and online_storage_remove_oldest.
// Begin with storage_block_start, which reads or writes one block of memory. Before its request can be sent two answers may be needed:
// which server has the file (storage_lookup.cpp), and the teams of the user if the file belongs to a team (teams_info.cpp).
// storage_file_request_run waits for both and completes the request; the downloads of packages use it too. Folders are sent by
// storage_upload.cpp.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

extern "C"
{
	wchar *__cdecl wcscat(wchar *, const wchar *);
	int __cdecl swprintf(wchar *, const wchar *, ...);
	int __stdcall XRemoveContent(const char *directory);
}

// s_storage_name.action has two more values that nothing in the library uses
#define k_action_3 3                       // only title and version follow
#define k_action_4 4                       // the same head as for reading

#define k_largest_upload 100000000         // bytes; goes into each name that is made for writing

#pragma pack(push, 1)
struct s_read_wish { dword zero[2]; word extra; }; // 0xa bytes: the wish for k_action_read; extra: bytes that belong to it, here 0
CHECK_SIZE(s_read_wish, 0xa);

struct s_read_head                // 0x19 bytes: the head for k_action_read
{
	dword title_id;               // 0x0
	dword title_version;          // 0x4
	byte user_country;            // 0x8: from the user's flags
	dword disk_size;              // 0x9: this and the next as in s_upload_head, but always 0
	dword size;                   // 0xd
	s_time time;                  // 0x11: of the copy that is here already; 0 = none
};
CHECK_SIZE(s_read_head, 0x19);
#pragma pack(pop)

extern const char *const g_online_storage_folders[6];      // the folder of each kind of storage, by k_facility_..; there is none with the number 0

// Checks that the lengths in the record of a name fit together: *size must be exactly that of s_storage_name, the text and the wish with its
// extra bytes; the head for the action must not be there. Returns k_storage_bad_name if not; then *size becomes the length by what the record
// says, as far as it was read. For an action other than reading and writing ERROR_NOT_SUPPORTED, which counts as a success; *size stays.
// @retail 0x3c7292
HRESULT __stdcall online_storage_check_name(const byte *name, dword *size)
{
	HRESULT result;
	dword length = sizeof(s_storage_name);
	if (*size < length)
		goto bad;
	length = ((s_storage_name *)name)->length + sizeof(s_storage_name);
	if (length > *size)
		goto bad;
	// the wish is behind the text, and says how many bytes come after it
	dword extra;
	switch (((s_storage_name *)name)->action)
	{
	case k_action_write:
		name += length;
		length += sizeof(s_write_wish);
		if (length > *size)
			goto bad;
		extra = ((s_write_wish *)name)->extra;
		break;
	case k_action_read:
		name += length;
		length += sizeof(s_read_wish);
		if (length > *size)
			goto bad;
		extra = ((s_read_wish *)name)->extra;
		break;
	default:
		return ERROR_NOT_SUPPORTED;
	}
	length += extra;
	if (length > *size)
		goto bad;
	if (length != *size)
		goto bad;
	result = 0;
	goto done;
bad:
	result = k_storage_bad_name;
done:
	*size = length;
	return result;
}

// Validates the embedded storage name and updates its byte count to the length parsed so far on a size mismatch.
// @retail 0x3c72f2
HRESULT __stdcall online_storage_check_file_name(s_file_name *name)
{
	return online_storage_check_name(name->body, &name->size);
}

// Copies the part of a path after the last slash. *size is the room in bytes and becomes the length with the zero; if that is not
// less than the room nothing is copied, and the result is 0 anyway. Returns k_storage_bad_text if there is no slash.
// @retail 0x3c7306
HRESULT __stdcall online_storage_last_part(const char *path, char *out, dword *size)
{
	dword length = strlen(path);
	const char *at = path + length - 1;
	while (at >= path)
	{
		if (*at == '/')
		{
			dword count = &path[length] - at;
			at++;
			if (count < *size)
				strcpy(out, at);
			*size = count;
			return 0;
		}
		at--;
	}
	return k_storage_bad_text;
}

// Gives the size in bytes of an s_file_name with its record. Returns k_storage_bad_name if the record is larger than any that is made here.
// @retail 0x3c7357
HRESULT __stdcall online_storage_get_name_size(s_file_name *name, dword *size)
{
	if (name->size > k_storage_name_most)
		return k_storage_bad_name;
	*size = name->size + sizeof(s_file_name) - sizeof(name->body);
	return 0;
}

// Returns 0 if this is one of the five kinds of storage (k_facility_..), else k_storage_bad_facility.
// @retail 0x3c737a
HRESULT c_client::storage_check_facility(dword facility)
{
	if (facility > 0 && facility <= k_facility_user)
		return 0;
	return k_storage_bad_facility;
}

// Makes the record that tells the server which file is meant, who asks from which console, and what is to be done; after it is the
// head for this action. For k_action_write `disk_size` is what the file takes on the disk, `data_size` what will be sent, both in bytes, `time`
// the time that the caller gave and `hash` the signature, or 0. For k_action_read the sizes are 0, and `time` is that of the copy that is
// here already, or 0. *size is the room in bytes and becomes the size needed. Too little room gives k_e_insufficient_buffer. If the first
// part fits, a missing list gives k_online_no_user and an index out of range gives k_online_no_such_user. Both leave *size alone.
// @retail 0x3c7394
HRESULT c_client::storage_write_name(long facility, word action, dword user, const char *name, byte reserved_9, dword packing, dword disk_size,
	dword data_size, const s_time *time, const byte *hash, byte *out, dword *size)
{
	HRESULT result = 0;
	s_user *users;
	byte user_country;
	long team = 0;
	dword length = strlen(name);
	if (facility == k_facility_team)
		team = 1;

	// each of the four parts is only written if it fits, but always counted: who asks and what for
	if (*size >= sizeof(s_storage_name))
	{
		s_storage_name *head = (s_storage_name *)out;
		head->action = action;
		head->version = 1;
		head->service = k_service_storage;
		head->team = team;
		console_get_id(head->machine);
		users = logon_get_users();
		if (users == 0)
			return k_online_no_user;
		if (user >= k_most_users)
			return k_online_no_such_user;
		head->user_id = users[user].id;
		user_country = (byte)users[user].country;
		head->length = (word)length;
	}

	// the text of the name
	dword total = length + sizeof(s_storage_name);
	s_buffer text = { length, out + sizeof(s_storage_name) };
	if (total <= *size)
		memcpy(text.data, name, text.size);

	// the wish
	if (action == k_action_write)
	{
		s_write_wish *write = (s_write_wish *)(out + total);
		total += sizeof(s_write_wish);
		if (total <= *size)
		{
			memset(write->zero, 0, sizeof(write->zero));
			write->time = *time;
			write->extra = 0;
			write->largest_size = k_largest_upload;
		}
	}
	else
	{
		s_read_wish *read = (s_read_wish *)(out + total);
		total += sizeof(s_read_wish);
		if (total <= *size)
		{
			memset(read->zero, 0, sizeof(read->zero));
			read->extra = 0;
		}
	}

	// the head for the action
	switch (action)
	{
	case k_action_write:
		{
			s_upload_head *head = (s_upload_head *)(out + total);
			total += sizeof(s_upload_head);
			if (total <= *size)
			{
				head->title_id = storage_title_id;
				head->title_version = title_version;
				head->reserved_9 = reserved_9;
				head->packing = packing;
				head->disk_size = disk_size;
				head->size = data_size;
				head->user_country = (byte)users[user].country;
				head->reserved_8a = 0;
				if (hash != 0)
					memcpy(head->hash, hash, sizeof(head->hash));
				else
					memset(head->hash, 0, sizeof(head->hash));
				memset(head->reserved_22, 0, sizeof(head->reserved_22));
			}
		}
		break;
	case k_action_read:
	case k_action_4:
		{
			s_read_head *head = (s_read_head *)(out + total);
			total += sizeof(s_read_head);
			if (total <= *size)
			{
				head->title_id = storage_title_id;
				head->title_version = title_version;
				head->user_country = user_country;
				head->disk_size = disk_size;     // these two are always 0 here
				head->size = data_size;
				if (time != 0)
					head->time = *time;
				else
					memset(&head->time, 0, sizeof(head->time));
			}
		}
		break;
	case k_action_3:
		{
			dword *head = (dword *)(out + total);
			total += 2 * sizeof(dword);
			if (total <= *size)
			{
				head[0] = storage_title_id;
				head[1] = title_version;
			}
		}
		break;
	}
	if (total > *size)
		result = k_e_insufficient_buffer;
	*size = total;
	return result;
}

// Writes the path of the folder on the disk for a stored file: that of its kind of storage, then the last part of the name and a backslash.
// *size is the room in bytes and becomes the length without the zero. Returns k_e_insufficient_buffer if that is more than the room,
// k_storage_bad_facility, or k_storage_bad_text if the name has no slash; *size says nothing then. As in the original a length equal to the room
// counts as fitting: the name is then left out and the zero is one byte after the room; the only caller has room for 512 bytes, which no name
// can fill.
// @retail 0x3c75b1
HRESULT c_client::storage_get_folder(dword facility, const char *name, char *out, dword *size)
{
	HRESULT result = storage_check_facility(facility);
	if (FAILED(result))
		return result;
	if (facility > 0 && facility <= k_facility_user)       // as in the original: always true after storage_check_facility
	{
		const char *folder = g_online_storage_folders[facility];
		dword length = strlen(folder);
		dword left;
		if (length >= *size)
			left = 0;
		else
		{
			left = *size - length;
			const char *from = folder;
			char *to = out;
			char c;
			do
			{
				c = *from++;
				*to++ = c;
			}
			while (c != 0);
		}
		result = online_storage_last_part(name, out + length, &left);
		length += left;
		if (SUCCEEDED(result))
		{
			if (length > *size)
				result = k_e_insufficient_buffer;
			else
				*(word *)(out + length - 1) = '\\';
			*size = length;
		}
		else
			*size = length;
		return result;
	}
	return k_storage_bad_facility;
}

// Removes the oldest folder of k_facility_limited, by the time it was made, if there are more than `limit`. Only one with each call: returns 1
// if there are still too many, else 0, also if there is nothing to look through. As in the original the error is overwritten if the folder
// cannot be removed: the result is 1, too, so storage_limit_run tries again and again, until the download that waits for it ends with
// k_e_timeout.
// @retail 0x3c7640
HRESULT __stdcall online_storage_remove_oldest(dword limit, long)
{
	HRESULT result = 0;
	dword count = 0;
	s_find_data oldest;
	s_find_data found;
	char path[0x200];
	oldest.created.low = 0xffffffff;            // later than any
	oldest.created.high = 0xffffffff;
	void *handle = FindFirstFileA("t:\\$y\\*.*", &found);
	if (handle != (void *)-1)
	{
		do
		{
			if (found.attributes & k_file_is_folder)
			{
				count++;
				if (CompareFileTime(&found.created, &oldest.created) < 0)
					oldest = found;
			}
		}
		while (FindNextFileA(handle, &found));
		CloseHandle(handle);
		if (count > limit)
		{
			strcpy(path, "t:\\$y\\");
			strcat(path, oldest.name);
			if (!XRemoveContent(path))
				result = LAST_ERROR();
			else
				count--;
			if (count > limit)
				result = 1;
		}
	}
	return result;
}

// Gets the server address from the lookup task and asks the network to convert it for the storage service.
// Returns the lookup error if the lookup fails. Otherwise it returns the result of the network conversion.
// @retail 0x3c7761
HRESULT c_client::storage_get_server(void *task, s_service_address *out)
{
	s_server_address server;
	HRESULT result = storage_lookup_get_result((s_lookup_task *)task, &server);
	if (SUCCEEDED(result))
	{
		out->port = server.port;
		out->zero = 0;
		out->service = k_service_storage;
		result = storage_open_server(server.address, &out->address);
	}
	return result;
}

// Runs before the request of a block or a package: waits for the address of the server and, if they had to be asked for, for the teams of the
// user. Returns 0 while it waits, k_online_done when both are there. In the second case the request was written without the teams
// (storage_block_start, storage_download): they are put after the name, and head and body are written once more for the new length. A failure
// ends the request, but as in the original not one of network_address_for_server: its errors are above 0, and the request goes on without the
// address. Returns k_e_insufficient_buffer if head, name and teams are more than its buffer. As in the original the length of name and teams is
// tested only after they were copied into the buffer.
// @retail 0x3c77a3
HRESULT c_client::storage_file_request_run(s_file_request *task)
{
	HRESULT result = 0;
	// the address of the server
	if (task->name_task != 0)
	{
		result = task_continue(task->name_task);
		if (result != 0)
		{
			if (FAILED(result))
				goto done;
			result = storage_get_server(task->name_task, &task->request->address);
			if (FAILED(result))
				goto done;
			task_close(task->name_task);
			task->name_task = 0;
		}
	}
	// the teams: they go after the name, and head and body into the buffer once more
	if (task->teams_task != 0)
	{
		result = task_continue(task->teams_task);
		if (result != 0)
		{
			if (FAILED(result))
				goto done;
			s_request *request = task->request;
			dword added = task->space - task->size;
			result = teams_pack_info(1 << task->user, (byte *)(task->body + task->size), &added);
			if (FAILED(result))
				goto done;
			task_close(task->teams_task);
			task->teams_task = 0;
			qword length = request->size + task->size + added;
			result = web_request_print_post(request->address.service, task->url, request->address.address, (char *)request->buffer,
				&(request->data.size = request->buffer_size), 0, 0, length, request->flags);
			if (FAILED(result))
				goto done;
			memcpy(request->buffer + request->data.size, task->body, task->size + added);
			request->data.size += task->size + added;
			if (request->data.size > request->buffer_size)
			{
				result = k_e_insufficient_buffer;
				goto done;
			}
		}
	}
	if (task->name_task == 0 && task->teams_task == 0)
		result = k_online_done;
done:
	return result;
}

// Closes any remaining server and team lookups when a block transfer ends.
// @retail 0x3c791a
void c_client::storage_block_close(s_file_task *task)
{
	close_task(this, (void **)&task->file_request.name_task);
	close_task(this, &task->file_request.teams_task);
}

// Writes the user's teams at `out` for a team file. For other files it sets *size to 0.
// *size gives the room in bytes and receives the number of bytes needed; it stays as it is if teams_pack_info has no memory. If the teams are
// unknown, that count allows k_teams_of_one_size bytes for the user. The function starts a task to get the teams and returns
// k_online_teams_unknown.
// The caller must wait for *task before packing the teams again. On any other failure *task is 0.
// @retail 0x3c7955
HRESULT c_client::storage_add_teams(long facility, dword user, char *out, dword *size, void *event, void **task)
{
	HRESULT result = 0;
	dword space = *size;
	*task = 0;
	if (facility == k_facility_team)
	{
		result = teams_pack_info(1 << user, (byte *)out, size);
		if (result == k_online_teams_unknown)
		{
			result = teams_ask_start(1 << user, event, 0, (byte *)out, space, (s_teams_task **)task);
			if (SUCCEEDED(result))
				result = k_online_teams_unknown;
			else
				goto failed;
		}
		else if (FAILED(result))
			goto failed;
		else if (*size > space)
		{
			result = k_e_insufficient_buffer;
			goto failed;
		}
		else
			result = 0;
	}
	else
		*size = 0;
	goto done;
failed:
	if (*task != 0)
	{
		task_close(*task);
		*task = 0;
	}
done:
	return result;
}

// Makes the name of a file on the server for a team, the title or a user; other kinds give k_storage_bad_facility. *size is the room in
// characters and becomes the length with the zero. Returns k_e_insufficient_buffer if that is more. `out` may be 0 to learn the length; the result
// is the same.
// @retail 0x3c79f2
HRESULT c_client::storage_make_path(long facility, qword user_id, qword team_id, const wchar *name, wchar *out, dword *size)
{
	HRESULT result = 0;
	if (this == 0)
		return k_online_not_started;
	const wchar *format;
	dword length;
	// the front part, which depends on the kind
	switch (facility)
	{
	case k_facility_team:
		format = (const wchar *)L"//tteam.%08x/u:%016I64x/%08x/%016I64x/";
		length = wcslen(format) + 24;         // %08x becomes 4 characters longer, %016I64x 8
		if (out != 0 && length < *size)
			swprintf(out, format, storage_title_id, team_id, storage_title_id, user_id);
		break;
	case k_facility_title:
		format = (const wchar *)L"//title.%08x/t:%08x/";
		length = wcslen(format) + 8;
		if (out != 0 && length < *size)
			swprintf(out, format, storage_title_id, storage_title_id);
		break;
	case k_facility_user:
		format = (const wchar *)L"//tuser.%08x/u:%016I64x/%08x/";
		length = wcslen(format) + 16;
		if (out != 0 && length < *size)
			swprintf(out, format, storage_title_id, user_id, storage_title_id);
		break;
	case k_facility_limited:
		result = k_storage_bad_facility;
		goto done;
	case k_facility_message:
		result = k_storage_bad_facility;
		goto done;
	default:
		result = k_storage_bad_facility;
		goto done;
	}
	// and the name
	length += wcslen(name) + 1;
	if (length <= *size)
	{
		if (out != 0)
			wcscat(out, name);
	}
	else
		result = k_e_insufficient_buffer;
	*size = length;
done:
	return result;
}

// Starts a request that reads or writes one block of memory. The caller has the memory: `name_body` holds the record of the name
// (`name_size` bytes) and has room for `space` bytes, `buffer` is for head and body of the request and for the answer. A block to send is
// `data`; of a block to read the first `reply_size` bytes of the answer go to `name_body`, which is free again by then. `run` waits for the
// server's address and the teams before anything is sent, `close` is called at the end, `received` (or 0) when the head of the answer is
// there. `flags` is not used here. If the start fails the two tasks are ended; the caller frees the memory. As in the original the teams
// that are known at once may take all of `space`, though they are written after the name. The callers have room for the longest record of a
// name and k_teams_of_one_size bytes.
// @retail 0x3c7b28
HRESULT c_client::storage_block_start(long facility, dword user, s_file_task *task, const wchar *name, char *name_body, dword name_size,
	dword space, dword reply_size, const char *url, byte *buffer, dword buffer_size, const void *data, dword size, dword flags, dword timeout,
	void *event, s_file_request *file_request, HRESULT (c_client::*run)(s_file_request *), void (c_client::*close)(s_file_task *),
	request_step received)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result;
	s_request *request = &task->request;
	// the request with its answer
	task_init(request);
	request->method = k_no_method;
	request->event = event;
	request->buffer = buffer;
	request->buffer_size = buffer_size;
	request->timeout = timeout;
	request->wait.run = &c_client::web_request_block_ready;
	request->wait.state = k_part_comes;
	request->result = 0;
	request->sent = 0;
	request->done = 0;
	request->total = 0;
	request->delay = 0;
	if (reply_size > 0)
	{
		request->flag_bytes[2] |= k_request_fills_reply_bit;
		request->reply = (byte *)name_body;
		request->reply_used = 0;
		request->reply_size = reply_size;
	}
	// the task that finds the server and adds the teams before anything is sent
	task_init(file_request);
	file_request->event = event;
	file_request->run = run;
	file_request->user = user;
	file_request->url = url;
	file_request->body = name_body;
	file_request->size = name_size;
	file_request->space = space;
	file_request->cleanup = 0;
	file_request->request = request;
	// the parts of the body, and what is called at each stage. This task_init clears the `run` that was set above, but not the `state`: both
	// are set once more here
	task_init(&request->wait);
	request->wait.event = event;
	request->wait.run = &c_client::web_request_block_ready;
	request->wait.state = k_part_comes;
	s_upload_calls *stream = &request->stream;
	stream->more = &c_client::web_request_has_more;
	stream->received = received != 0 ? received : &c_client::web_request_no_callback;
	stream->close = (request_step)close;
	stream->block = &request->wait;
	stream->notify = &c_client::web_request_copy_block;
	stream->before = (s_task *)file_request;
	stream->after = 0;
	// starts all three: the look-up, the teams, the request
	result = storage_lookup_start(name, k_lookup_with_cache, k_from_own_heap, event, &file_request->name_task);
	if (FAILED(result))
		goto failed;
	result = storage_add_teams(facility, user, name_body + name_size, &space, event, &file_request->teams_task);
	if (SUCCEEDED(result))
		name_size += space;      // what is sent: the name with the teams after it
	else if (result != k_online_teams_unknown)
		goto failed;
	request->transfer.data = (void *)data;
	request->transfer.size = size;
	request->size = size;
	result = web_request_start(url, 0, 0, name_body, name_size, request);
	if (FAILED(result))
		goto failed;
	goto done;
failed:             // If any start fails, close the lookup and team tasks that got this far.
	if (file_request->name_task != 0)
		task_close(file_request->name_task);
	if (file_request->teams_task != 0)
		task_close(file_request->teams_task);
done:               // A successful start leaves both tasks with the request.
	return result;
}
