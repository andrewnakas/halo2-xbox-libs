// Online library: names of files on the storage server: making and checking them, folders on the disk by kind, and the task that puts a
// request together.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	wchar *__cdecl wcscat(wchar *, const wchar *);
	int __cdecl swprintf(wchar *, const wchar *, ...);
	int __stdcall XRemoveContent(const char *path);
}

// whose storage a file belongs to, and where it goes on the disk (see online_storage_folders)
#define FACILITY_MESSAGE 2               // files of messages
#define FACILITY_TITLE 4
#define FACILITY_USER 5

// s_storage_name.action
#define ACTION_WRITE 1

#pragma pack(push, 1)
struct s_storage_name             // how a file is called: this, then the name, a wish, and what depends on the action
{
	word action;                  // 0x0: ACTION_..
	word version;                 // 0x2: 1
	dword service;                // 0x4
	long team;                    // 0x8: 1 if the file belongs to a team
	qword user_id;                // 0xc
	dword machine[2];             // 0x14: number of the console
	word length;                  // 0x1c: of the name
};

struct s_write_wish               // 0x16 bytes
{
	dword zero[2];
	s_time time;                  // 0x8
	dword largest_size;           // 0x10
	word extra;                   // 0x14: bytes that follow; here 0
};

struct s_read_wish { dword zero[2]; word extra; }; // 0xa bytes

struct s_write_head               // 0x90 bytes: what the server gets in front of a file
{
	dword title_id;               // 0x0
	dword title_version;          // 0x4
	byte field_8;                 // 0x8: bits 8 to 15 of the user's flags
	byte field_9;                 // 0x9: always 0
	dword packing;                // 0xa: 0 a cabinet, 1 one block of memory
	byte hash[0x14];              // 0xe: of the signature
	byte unknown_22[100];
	dword disk_size;              // 0x86
	word field_8a;
	dword size;                   // 0x8c
};

struct s_read_head                // 0x19 bytes: the same for a file that is read
{
	dword title_id;               // 0x0
	dword title_version;          // 0x4
	byte field_8;                 // 0x8: bits 8 to 15 of the user's flags
	dword field_9;
	dword field_d;
	s_time time;                  // 0x11: of the copy that is here already; 0 = none
};
#pragma pack(pop)

extern const char *const g_online_storage_folders[6];      // folders by kind

// Checks that the lengths in the record of a name fit together, and gives the size that it should have.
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
	dword extra;
	switch (((s_storage_name *)name)->action)
	{
	case ACTION_WRITE:
		name += length;
		length += sizeof(s_write_wish);
		if (length > *size)
		goto bad;
		extra = ((s_write_wish *)name)->extra;
		break;
	case ACTION_READ:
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
	{
bad:
		result = STORAGE_BAD_NAME;
	}
	else
		result = 0;
	*size = length;
	return result;
}

// The same for a record with its size in front.
// @retail 0x3c72f2
HRESULT __stdcall online_storage_check_file_name(s_file_name *name)
{
	return online_storage_check_name(name->body, &name->size);
}

// the part of a path behind the last slash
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
	return STORAGE_BAD_TEXT;
}

// The size of the record of a name with its head; an error above 0x198 bytes.
// @retail 0x3c7357
HRESULT __stdcall online_storage_get_name_size(s_file_name *name, dword *size)
{
	if (name->size > 0x198)
		return STORAGE_BAD_NAME;
	*size = name->size + 0x1c;
	return 0;
}

// An error if the kind of storage is not 1 to 5.
// @retail 0x3c737a
HRESULT c_client::storage_check_facility(dword facility)
{
	if (facility > 0 && facility <= FACILITY_USER)
		return 0;
	return STORAGE_BAD_FACILITY;
}

// Makes the record that tells the server which file is meant, who asks from which console, and what is to be done.
// @retail 0x3c7394
HRESULT c_client::storage_write_name(long facility, word action, dword user, const char *name, byte field_9, dword packing, dword first, dword second, const s_time *time, const byte *hash, byte *out, dword *size)
{
	HRESULT result = 0;
	s_user *users;
	byte user_flags;
	long team = 0;
	dword length = strlen(name);
	if (facility == FACILITY_TEAM)
		team = 1;
	if (*size >= sizeof(s_storage_name))
	{
		s_storage_name *head = (s_storage_name *)out;
		head->action = action;
		head->version = 1;
		head->service = SERVICE_STORAGE;
		head->team = team;
		console_get_id(head->machine);
		users = logon_get_users();
		if (users == 0)
			return ONLINE_NO_USER;
		if (user >= 4)
			return ONLINE_NO_SUCH_USER;
		head->user_id = users[user].id;
		user_flags = users[user].flag_bytes[1];
		head->length = (word)length;
	}
	dword total = length + sizeof(s_storage_name);
	byte *const &text = out + sizeof(s_storage_name);     // a reference only for the compiler
	if (total <= *size)
		memcpy(text, name, length);
	if (action == ACTION_WRITE)
	{
		s_write_wish *write = (s_write_wish *)(out + total);
		total += sizeof(s_write_wish);
		if (total <= *size)
		{
			memset(write->zero, 0, sizeof(write->zero));
			write->time = *time;
			write->extra = 0;
			write->largest_size = 100000000;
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
	switch (action)
	{
	case ACTION_WRITE:
		{
			s_write_head *head = (s_write_head *)(out + total);
			total += sizeof(s_write_head);
			if (total <= *size)
			{
				head->title_id = storage_title_id;
				head->title_version = title_version;
				head->field_9 = field_9;
				head->packing = packing;
				head->disk_size = first;
				head->size = second;
				head->field_8 = users[user].flag_bytes[1];
				head->field_8a = 0;
				if (hash != 0)
					memcpy(head->hash, hash, sizeof(head->hash));
				else
					memset(head->hash, 0, sizeof(head->hash));
				memset(head->unknown_22, 0, sizeof(head->unknown_22));
			}
		}
		break;
	case ACTION_READ:
	case 4:
		{
			s_read_head *head = (s_read_head *)(out + total);
			total += sizeof(s_read_head);
			if (total <= *size)
			{
				head->title_id = storage_title_id;
				head->title_version = title_version;
				head->field_8 = user_flags;
				head->field_9 = first;
				head->field_d = second;
				if (time != 0)
					head->time = *time;
				else
					memset(&head->time, 0, sizeof(head->time));
			}
		}
		break;
	case 3:
		{
			dword *head = (dword *)(out + total);
			total += 8;
			if (total <= *size)
			{
				head[0] = storage_title_id;
				head[1] = title_version;
			}
		}
		break;
	}
	if (total > *size)
		result = E_BUFFER_TOO_SMALL;
	*size = total;
	return result;
}

// The folder on the disk for a stored file: that of its kind of storage, then the last part of the name.
// @retail 0x3c75b1
HRESULT c_client::storage_get_folder(dword facility, const char *name, char *out, dword *size)
{
	HRESULT result = storage_check_facility(facility);
	if (FAILED(result))
		return result;
	if (facility > 0 && facility <= FACILITY_USER)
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
				result = E_BUFFER_TOO_SMALL;
			else
				*(word *)(out + length - 1) = '\\';
			*size = length;
		}
		else
			*size = length;
		return result;
	}
	return STORAGE_BAD_FACILITY;
}

// removes the oldest package when there are too many; 1 = there are more
// @retail 0x3c7640
HRESULT __stdcall online_storage_remove_oldest(dword limit, long)
{
	HRESULT result = 0;
	dword count = 0;
	s_find_data oldest;
	s_find_data found;
	char path[0x200];
	oldest.created.low = 0xffffffff;
	oldest.created.high = 0xffffffff;
	void *handle = FindFirstFileA("t:\\$y\\*.*", &found);
	if (handle != (void *)-1)
	{
		do
		{
			if (found.attributes & FILE_IS_FOLDER)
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

// The address of the server that a look-up has found, as an address of the storage service.
// @retail 0x3c7761
HRESULT c_client::storage_get_server(void *task, s_service_address *out)
{
	s_server_address server;
	HRESULT result = storage_lookup_get_result((s_lookup_task *)task, &server);
	if (SUCCEEDED(result))
	{
		out->port = server.port;
		out->zero = 0;
		out->service = SERVICE_STORAGE;
		result = storage_open_server(server.address, &out->address);
	}
	return result;
}

// Runs before the request: waits for the address of the server and for the teams of the user, then writes the request with them
// once more.
// @retail 0x3c77a3
HRESULT c_client::storage_file_request_run(s_file_request *task)
{
	HRESULT result = 0;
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
			result = web_request_print_post(request->address.service, task->url, request->address.address, (char *)request->buffer, &(request->data.size = request->buffer_size), 0, 0, length, request->flags);
			if (FAILED(result))
				goto done;
			memcpy(request->buffer + request->data.size, task->body, task->size + added);
			request->data.size += task->size + added;
			if (request->data.size > request->buffer_size)
			{
				result = E_BUFFER_TOO_SMALL;
				goto done;
			}
		}
	}
	if (task->name_task == 0 && task->teams_task == 0)
		result = ONLINE_DONE;
done:
	return result;
}

// Callback when the request for a block is closed: ends the two tasks.
// @retail 0x3c791a
void c_client::storage_block_close(s_file_task *task)
{
	close_task(this, (void **)&task->file_request.name_task);
	close_task(this, &task->file_request.teams_task);
}

// Puts the teams of the user behind the name of a team's file. If they are not known a task is made that asks for them, and the
// result says so.
// @retail 0x3c7955
HRESULT c_client::storage_add_teams(long facility, dword user, char *out, dword *size, void *event, void **task)
{
	HRESULT result = 0;
	dword space = *size;
	*task = 0;
	if (facility == FACILITY_TEAM)
	{
		result = teams_pack_info(1 << user, (byte *)out, size);
		if (result == ONLINE_TEAMS_UNKNOWN)
		{
			result = teams_ask_start(1 << user, event, 0, (byte *)out, space, (s_teams_task **)task);
			if (SUCCEEDED(result))
				result = ONLINE_TEAMS_UNKNOWN;
			else
				goto failed;
		}
		else if (FAILED(result))
			goto failed;
		else if (*size > space)
		{
			result = E_BUFFER_TOO_SMALL;
failed:
			if (*task != 0)
			{
				task_close(*task);
				*task = 0;
			}
		}
		else
			result = 0;
	}
	else
		*size = 0;
	return result;
}

// Makes the name of a file on the server for a team, the title or a user.
// @retail 0x3c79f2
HRESULT c_client::storage_make_path(long facility, qword user_id, qword team_id, const wchar *name, wchar *out, dword *size)
{
	HRESULT result = 0;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	const wchar *format;
	dword length;
	switch (facility)
	{
	case FACILITY_TEAM:
		format = L"//tteam.%08x/u:%016I64x/%08x/%016I64x/";
		length = wcslen(format) + 24;
		if (out != 0 && length < *size)
			swprintf(out, format, storage_title_id, team_id, storage_title_id, user_id);
		break;
	case FACILITY_TITLE:
		format = L"//title.%08x/t:%08x/";
		length = wcslen(format) + 8;
		if (out != 0 && length < *size)
			swprintf(out, format, storage_title_id, storage_title_id);
		break;
	case FACILITY_USER:
		format = L"//tuser.%08x/u:%016I64x/%08x/";
		length = wcslen(format) + 16;
		if (out != 0 && length < *size)
			swprintf(out, format, storage_title_id, user_id, storage_title_id);
		break;
	case FACILITY_LIMITED:
		result = STORAGE_BAD_FACILITY;
		goto done;
	case FACILITY_MESSAGE:
		result = STORAGE_BAD_FACILITY;
		goto done;
	default:
		result = STORAGE_BAD_FACILITY;
		goto done;
	}
	length += wcslen(name) + 1;
	if (length <= *size)
	{
		if (out != 0)
			wcscat(out, name);
	}
	else
		result = E_BUFFER_TOO_SMALL;
	*size = length;
done:
	return result;
}

// Starts a request that reads or writes one block of memory. It waits for the server's address and the teams first.
// @retail 0x3c7b28
HRESULT c_client::storage_block_start(long facility, dword user, s_file_task *task, const wchar *name, char *name_body, dword name_size, dword space, dword reply_size, const char *url, byte *buffer, dword buffer_size, const void *data, dword size, dword flags, dword timeout, void *event, s_file_request *file_request, HRESULT (c_client::*run)(s_file_request *), void (c_client::*close)(s_file_task *), request_step received)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result;
	dword length;
	s_request *request = &task->request;
	task_init(request);
	request->method = -1;
	request->event = event;
	request->buffer = buffer;
	request->buffer_size = buffer_size;
	request->timeout = timeout;
	request->wait.run = &c_client::web_request_block_ready;
	request->wait.state = 0;
	request->result = 0;
	request->sent = 0;
	request->done = 0;
	request->total = 0;
	request->delay = 0;
	if (reply_size > 0)
	{
		request->flag_bytes[2] |= REQUEST_FILLS_REPLY_BIT;
		request->reply = (byte *)name_body;
		request->reply_used = 0;
		request->reply_size = reply_size;
	}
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
	task_init(&request->wait);
	request->wait.event = event;
	request->wait.run = &c_client::web_request_block_ready;
	request->wait.state = 0;
	s_upload_calls *stream = &request->stream;
	stream->more = &c_client::web_request_has_more;
	stream->received = received != 0 ? received : &c_client::web_request_no_callback;
	stream->close = (request_step)close;
	stream->block = &request->wait;
	stream->notify = &c_client::web_request_copy_block;
	stream->before = (s_task *)file_request;
	stream->after = 0;
	result = storage_lookup_start(name, 0, 1, event, &file_request->name_task);
	if (FAILED(result))
		goto failed;
	result = storage_add_teams(facility, user, name_body + name_size, &space, event, &file_request->teams_task);
	if (SUCCEEDED(result))
		length = *(volatile dword *)&name_size + space;     // volatile only for the compiler
	else if (result == ONLINE_TEAMS_UNKNOWN)
		length = name_size;
	else
		goto failed;
	request->transfer.data = (void *)data;
	request->transfer.size = size;
	request->size = size;
	result = web_request_start(url, 0, 0, name_body, length, request);
	if (FAILED(result))
	{
failed:
		if (file_request->name_task != 0)
			task_close(file_request->name_task);
		if (file_request->teams_task != 0)
			task_close(file_request->teams_task);
	}
	return result;
}
