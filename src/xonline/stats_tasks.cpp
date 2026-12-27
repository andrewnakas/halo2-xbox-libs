// Online library: statistics of the players: the tasks that write, read, and report a file that is in place.
// @flags /O1 /Oi
#include "xonline_lib.h"

#define STATS_COMMIT_METHOD 7              // their method for a file that is in place

// kinds of the statistics task, see g_online_stats_page_indices
#define STATS_WRITE 0
#define STATS_READ  1
#define STATS_POST  4                      // the only kind that may wait for another task; nothing here starts one

// tags of the memory
#define MEMORY_BODY       0x30
#define MEMORY_REPLY      0x31
#define MEMORY_STATS_TASK 0x802f

#pragma pack(push, 1)
struct s_stats_packed_request { dword title_id; qword id; dword board; dword count; };
#pragma pack(pop)

#pragma pack(push, 4)
struct s_sent_files               // the task that has sent the files, from its 0x1c0 on (s_files_task); it holds the other
{
	byte unknown_00[0x18];
	dword packed_size;            // 0x18
	dword unknown_1c;
	dword disk_size;              // 0x20
	byte unknown_24[0x21d98 - 0x24];
	s_commit_task task;           // 0x21d98
};

struct s_stats_page { long service; const char *path; };
#pragma pack(pop)

extern const s_stats_page g_online_stats_pages[8];       // the pages of the statistics servers
extern const dword g_online_stats_page_indices[6];           // which page a kind of task uses

// Public entry: the result of writing statistics, with the file that has to follow, if one is wanted.
// @retail 0x3ab6a6
HRESULT __stdcall XOnlineStatWriteGetResult(s_stats_task *task, void **files, void **references, dword *count)
{
	return g_online_client->stats_write_get_result(task, files, references, count);
}

// The server took the statistics and wants a file: keeps the name it gave, and prepares the task that reports to the server
// when the file is there.
// @retail 0x3ad01c
HRESULT c_client::stats_prepare_file(s_stats_task *task, const byte *answer, long)
{
	dword size = 0x198;
	online_storage_check_name(answer, &size);
	s_commit_task *commit = &task->commit;
	memcpy(task->file_name.body, answer, size);
	task->file_name.size = size;
	task->file_name.facility = 1;
	task->file_name.data = (const byte *)commit;
	task->file_name.data_size = sizeof(s_commit_task);
	task->file_name.before = 0;
	task->file_name.after = (const byte *)commit;
	task->file_name.owner = 0;
	task_init(commit);
	answer += size;
	commit->run = &c_client::stats_commit_step;
	commit->cleanup = &c_client::stats_commit_close;
	commit->event = task->event;
	commit->state = 0;
	commit->report.title_id = title_id;
	commit->report.packed_size = 0;
	commit->report.disk_size = 0;
	commit->report.name_length = task->name_length;
	commit->report.count = *(word *)answer;
	answer += 2;
	if (commit->report.count > 20)
		return STORAGE_BAD_NAME;
	if (commit->report.name_length > 0x100)
		return STORAGE_BAD_TEXT;
	strcpy(commit->report.name, task->text);
	size = commit->report.count * sizeof(s_user_id);
	memcpy(commit->report.name + commit->report.name_length, answer, size);
	commit->size = commit->report.name_length + size + 0x10;
	return STATS_FILE_WANTED;
}

// Step of a statistics task: sends the request the first time, then waits for the answer. If the server wants a file, the task
// that reports the file is prepared.
// @retail 0x3bb26c
HRESULT c_client::stats_step(s_stats_task *task)
{
	byte *data = 0;
	HRESULT result;
	if (task->start != 0)
	{
		dword index = g_online_stats_page_indices[task->kind];
		result = web_request_init(g_online_stats_pages[index].service, index, g_online_stats_pages[index].path, task->reply, task->reply_size, 0, 0, task->body, task->body_size, REQUEST_TIMEOUT, task->event, &task->request, 0, (s_task *)(task->kind == STATS_POST ? task->before : 0));
		task->start = 0;
		if (SUCCEEDED(result))
			task->request_open = 1;
		return result;
	}
	if (task->request_open == 0)
		return ONLINE_DONE;
	result = task_continue(&task->request);
	if (result != 0)
	{
		task->result = result;
		if (SUCCEEDED(result))
		{
			dword size, status;
			qword done, total;
			result = web_request_get_results(&task->request, &data, &size, &done, &total, &status, 0);
			if (SUCCEEDED(result))
			{
				if (data != 0 && status == 200)
				{
					if (result == STATS_FILE_WANTED)
						result = stats_prepare_file(task, data, size);
				}
				else
					result = ONLINE_BAD_REPLY;
			}
		}
	}
	return result;
}

// Ends a statistics task and frees its memory, with the task it was to wait for.
// @retail 0x3bb374
void c_client::stats_close(s_stats_task *task)
{
	if (task->request_open != 0)
	{
		web_request_shut_down(&task->request);
		task->request_open = 0;
	}
	if (task->kind == STATS_POST && task->before != 0)
	{
		task_close(task->before);
		task->before = 0;
	}
	if (task->body != 0)
	{
		memory_free(task->body, MEMORY_BODY);
		task->body = 0;
	}
	if (task->reply != 0)
	{
		memory_free(task->reply, MEMORY_REPLY);
		task->reply = 0;
	}
	memory_free(task, MEMORY_STATS_TASK);
}

// Runs after a file of the statistics is sent: tells the statistics server the sizes of the file and waits for the answer.
// @retail 0x3bb3f8
HRESULT c_client::stats_commit_step(s_commit_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case 0:
		{
			s_sent_files *files = (s_sent_files *)((byte *)task - 0x21d98);
			task->report.packed_size = files->packed_size;
			task->report.disk_size = files->disk_size;
			dword reply_size = task->size + 0x100;
			result = web_request_send(SERVICE_STATS, STATS_COMMIT_METHOD, "/xstats/xstatscommitatt.ashx", 0, &reply_size, 0, 0, (const byte *)&task->report, task->size, REQUEST_TIMEOUT, task->event, 1, &task->request);
			if (SUCCEEDED(result))
				task->state = 1;
		}
		break;
	case 1:
		result = task_continue(task->request);
		if (result != 0 && SUCCEEDED(result))
		{
			task->state = 2;
			result = 0;
		}
		break;
	case 2:                          // told; one step more to say so
		task->state = 3;
		result = ONLINE_DONE;
		break;
	case 3:
		result = E_FAIL;
		break;
	default:
		result = E_FAIL;
		break;
	}
	return result;
}

// Ends the request that reports a file.
// @retail 0x3bb495
void c_client::stats_commit_close(s_commit_task *task)
{
	if (task->request != 0)
	{
		task_close(task->request);
		task->request = 0;
	}
}

// Makes a statistics task with memory for the request and the answer. The request is sent with its first step.
// @retail 0x3bb4af
HRESULT c_client::stats_create_task(dword kind, dword body_size, dword reply_size, void *event, s_stats_task **out)
{
	HRESULT result = 0;
	s_stats_task *task = (s_stats_task *)memory_allocate_cleared(sizeof(s_stats_task), MEMORY_STATS_TASK);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->kind = kind;
	task_init(task);
	task->run = &c_client::stats_step;
	task->cleanup = &c_client::stats_close;
	task->event = event;
	task->body = (byte *)memory_allocate_cleared(body_size, MEMORY_BODY);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->reply = (byte *)memory_allocate_cleared(reply_size, MEMORY_REPLY);
	if (task->reply == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->start = 1;
	if (event != 0)
		function_2d61cb(event);
	*out = task;
	task = 0;
done:
	if (task != 0)
		stats_close(task);
	return result;
}

// Starts to write columns: packs title, player, board and columns of each row into the request.
// @retail 0x3bb567
HRESULT c_client::stats_write_start(dword count, s_stats_row *rows, void *event, s_stats_task **out)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	dword size = 0;
	s_stats_task *task = 0;
	dword i, j;
	s_stats_row *row;
	for (dword k = 0; k < count; k++)
	{
		size += sizeof(s_stats_packed_request);
		for (dword l = 0; l < rows[k].count; l++)
			size += g_online_stats_type_sizes[rows[k].columns[l].type] + 3;
	}
	result = stats_create_task(STATS_WRITE, size, 0x388, event, &task);
	if (FAILED(result))
		goto done;
	dword at = 0;
	row = rows;
	for (i = 0; i < count; i++, row++)
	{
		s_stats_packed_request *request = (s_stats_packed_request *)(task->body + at);
		request->title_id = title_id;
		request->id = row->id;
		logon_has_user(request->id);        // the answer is not used
		request->board = row->board;
		request->count = row->count;
		at += sizeof(s_stats_packed_request);
		for (j = 0; j < row->count; j++)
		{
			s_stats_packed_column *packed = (s_stats_packed_column *)(task->body + at);
			packed->id = row->columns[j].id;
			packed->type = (byte)row->columns[j].type;
			at += sizeof(s_stats_packed_column);
			s_stats_column *column = &row->columns[j];
			if (column->id == COLUMN_ID_NAME)
			{
				if (column->type == COLUMN_TEXT)
				{
					dword length = wcslen(column->text) * 2;
					task->body[at++] = (byte)length;
					memcpy(task->body + at, column->text, length);
					at += length;
				}
			}
			else
			{
				// right for numbers only: of a text it would send the pointer and what is behind it
				memcpy(task->body + at, &column->value, g_online_stats_type_sizes[column->type]);
				at += g_online_stats_type_sizes[column->type];
			}
		}
	}
	task->reply_size = 0x388;
	task->body_size = at;
	*out = task;
	task = 0;
done:
	if (task != 0)
		task_close(task);
	return result;
}

// Starts to read columns: packs what is asked for, and works out how large the answer can become.
// @retail 0x3bb741
HRESULT c_client::stats_read_start(dword count, s_stats_row *rows, void *event, s_stats_task **out)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_stats_task *task = 0;
	dword columns = 0;
	dword i, j;
	for (i = 0; i < count; i++)
		columns += rows[i].count;
	dword size = (columns + count * 10) * 2;
	dword reply_size = 0x100;
	for (i = 0; i < count; i++)
	{
		reply_size += sizeof(s_stats_packed_row);
		for (j = 0; j < rows[i].count; j++)
		{
			word id = rows[i].columns[j].id;
			if (id == COLUMN_ID_NAME)
				reply_size += 0x44;       // head, length, 32 wide characters
			else if (id == COLUMN_ID_TEXT)
				reply_size += 0x305;      // head, length as a word, text
			else
				reply_size += 11;         // head, 8 bytes at most
		}
	}
	result = stats_create_task(STATS_READ, size, reply_size, event, &task);
	if (FAILED(result))
		goto done;
	task->row_count = count;
	dword at = 0;
	for (i = 0; i < count; i++)
	{
		s_stats_packed_request *request = (s_stats_packed_request *)(task->body + at);
		request->title_id = title_id;
		request->id = rows[i].id;
		request->board = rows[i].board;
		request->count = rows[i].count;
		at += sizeof(s_stats_packed_request);
		for (j = 0; j < rows[i].count; j++)
		{
			*(word *)(task->body + at) = rows[i].columns[j].id;
			at += 2;
		}
	}
	task->reply_size = reply_size;
	task->body_size = at;
	*out = task;
	task = 0;
done:
	if (task != 0)
		task_close(task);
	return result;
}
