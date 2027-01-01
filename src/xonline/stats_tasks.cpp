// Online library: statistics of the players: the tasks that write and read them. A player has a row on each board, and a row has columns
// (s_stats_row, s_stats_column). Begin with stats_write_start and stats_read_start: they pack the request; stats_step sends it and waits; the
// results are read by stats_results.cpp.
// After a write, the server may ask for a file. stats_prepare_file attaches a second task to the name of the file. storage_upload_init in
// storage_upload.cpp could copy this task into the upload's extra space, and the upload would run that copy after the files; but nothing in
// this library starts an upload with such a name. stats_commit_step reads the file sizes from the enclosing upload task and reports them to
// the statistics server.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

#define k_stats_commit_method 7              // of the service: a file is in place
#define k_most_references 20                 // users or teams that refer to a file
#define k_most_file_name 0x100                    // bytes of the name of a file, without a zero
#define k_write_reply_size 0x388             // bytes, for the answer after writing
#define k_name_characters 32                 // the most that there is room for in a column with the name of a player
#define k_most_text_bytes 0x300              // the same for a column with another text, in bytes of UTF-8

// kinds of the statistics task, see g_online_stats_page_indices
#define k_stats_write 0
#define k_stats_read  1
#define k_stats_after_task 4                 // goes out when another task has ended; nothing here starts one, so what it asks for is not known

// s_commit_task.state
#define k_commit_send 0
#define k_commit_wait 1
#define k_commit_told 2                      // one step more to say so
#define k_commit_over 3

// tags of the memory
#define k_memory_body       0x30
#define k_memory_reply      0x31
#define k_memory_stats_task 0x802f

#pragma pack(push, 1)
struct s_stats_packed_request { dword title_id; qword id; dword board; dword count; };   // a row; then `count` columns
CHECK_SIZE(s_stats_packed_request, 0x14);
#pragma pack(pop)

#pragma pack(push, 4)
struct s_stats_page { long service; const char *path; };
CHECK_SIZE(s_stats_page, 0x8);
#pragma pack(pop)

extern const s_stats_page g_online_stats_pages[8];       // the pages of the statistics servers; the place is also the number of the method
extern const dword g_online_stats_page_indices[6];           // which page a kind of task uses

// Gives the result of writing statistics, with the name of the file that has to follow, if one is wanted (public entry).
// @retail 0x3ab6a6
extern "C" HRESULT __stdcall XOnlineStatWriteGetResult(s_stats_task *task, void **file, void **references, dword *count)
{
	return g_online_client->stats_write_get_result(task, file, references, count);
}

// Prepares the sending of a file that the server wants with the statistics: keeps the name that it gave, for the task that will send the file,
// and prepares the task that tells the statistics server afterward that the file is there. The answer is the record of the name (s_storage_name
// and what follows it), a word with the number of references, and these: an s_user_id for each user or team that refers to the file. The size of
// the answer, the last parameter, is not looked at. The report has the title, the two sizes of the file, which stats_commit_step fills in, the
// name (only its text, not the record), and the references.
// Returns k_stats_file_wanted, k_storage_bad_name if there are too many references, or k_storage_bad_text if the name is too long.
// @retail 0x3ad01c
HRESULT c_client::stats_prepare_file(s_stats_task *task, const byte *answer, long)
{
	dword size = k_storage_name_most;
	online_storage_check_name(answer, &size);      // only for the size of the record, which it writes there; the result says nothing here
	s_commit_task *commit = &task->commit;
	memcpy(task->file_name.body, answer, size);
	task->file_name.size = size;
	task->file_name.facility = k_facility_limited;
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
	commit->state = k_commit_send;
	commit->report.title_id = title_id;
	commit->report.packed_size = 0;
	commit->report.disk_size = 0;
	commit->report.name_length = task->name_length;
	commit->report.count = *(word *)answer;
	answer += sizeof(word);
	if (commit->report.count > k_most_references)
		return k_storage_bad_name;
	if (commit->report.name_length > k_most_file_name)
		return k_storage_bad_text;
	strcpy(commit->report.name, task->text);
	size = commit->report.count * sizeof(s_user_id);
	memcpy(commit->report.name + commit->report.name_length, answer, size);
	commit->size = commit->report.name_length + size + sizeof(s_file_report) - sizeof(commit->report.name);
	return k_stats_file_wanted;
}

// Sends the request the first time, then waits for the answer (run function of a statistics task). If the server wants a file, the task that
// reports the file is prepared. At the end the result of the server, mostly k_online_done or k_stats_file_wanted, or the error of the request.
// If the request has none, the error is k_online_bad_reply if there is no buffer with an answer or if the status is not 200, or that of
// stats_prepare_file. As in the original only one call returns the error if the request cannot be started: each further one returns
// k_online_done, and stats_write_get_result gives 0, which is no error. That function gives task->result, which is the result of the request
// alone: it does not have the errors that are found in the answer here.
// @retail 0x3bb26c
HRESULT c_client::stats_step(s_stats_task *task)
{
	byte *data = 0;
	HRESULT result;
	if (task->start != 0)
	{
		dword index = g_online_stats_page_indices[task->kind];
		result = web_request_init(g_online_stats_pages[index].service, index, g_online_stats_pages[index].path, task->reply, task->reply_size,
			0, 0, task->body, task->body_size, k_request_timeout, task->event, &task->request, 0,
			(s_task *)(task->kind == k_stats_after_task ? task->before : 0));
		task->start = 0;
		if (SUCCEEDED(result))
			task->request_open = 1;
		return result;
	}
	if (task->request_open == 0)
		return k_online_done;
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
				if (data != 0 && status == k_http_ok)
				{
					if (result == k_stats_file_wanted)
						result = stats_prepare_file(task, data, size);
				}
				else
					result = k_online_bad_reply;
			}
		}
	}
	return result;
}

// Ends a statistics task and frees its memory, with the task it was to wait for (cleanup function of the task).
// @retail 0x3bb374
void c_client::stats_close(s_stats_task *task)
{
	if (task->request_open != 0)
	{
		web_request_shut_down(&task->request);
		task->request_open = 0;
	}
	if (task->kind == k_stats_after_task && task->before != 0)
	{
		task_close(task->before);
		task->before = 0;
	}
	if (task->body != 0)
	{
		memory_free(task->body, k_memory_body);
		task->body = 0;
	}
	if (task->reply != 0)
	{
		memory_free(task->reply, k_memory_reply);
		task->reply = 0;
	}
	memory_free(task, k_memory_stats_task);
}

// Runs after a file of the statistics is sent: tells the statistics server the sizes of the file and waits for the answer. Returns k_online_done
// at the end, the error of the request, or E_FAIL if it is called once more.
// @retail 0x3bb3f8
HRESULT c_client::stats_commit_step(s_commit_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case k_commit_send:
		{
			// the task that has sent the files: it has its copy of this one in `extra`
			s_files_task *files = (s_files_task *)((byte *)task - offsetof(s_files_task, extra));
			task->report.packed_size = files->packed_size;
			task->report.disk_size = files->disk_size;
			dword reply_size = task->size + k_answer_room;
			result = web_request_send(k_service_stats, k_stats_commit_method, "/xstats/xstatscommitatt.ashx", 0, &reply_size, 0, 0,
				(const byte *)&task->report, task->size, k_request_timeout, task->event, k_from_own_heap, &task->request);
			if (SUCCEEDED(result))
				task->state = k_commit_wait;
		}
		break;
	case k_commit_wait:
		result = task_continue(task->request);
		if (result != 0 && SUCCEEDED(result))
		{
			task->state = k_commit_told;
			result = 0;
		}
		break;
	case k_commit_told:
		task->state = k_commit_over;
		result = k_online_done;
		break;
	case k_commit_over:
		result = E_FAIL;
		break;
	default:
		result = E_FAIL;
		break;
	}
	return result;
}

// Ends the request that reports a file (cleanup function of the task). The memory belongs to another task.
// @retail 0x3bb495
void c_client::stats_commit_close(s_commit_task *task)
{
	if (task->request != 0)
	{
		task_close(task->request);
		task->request = 0;
	}
}

// Makes a statistics task with memory for the request and the answer, sizes in bytes. The request is sent with its first step, for which the
// event is set. Returns E_OUTOFMEMORY without memory.
// @retail 0x3bb4af
HRESULT c_client::stats_create_task(dword kind, dword body_size, dword reply_size, void *event, s_stats_task **out)
{
	HRESULT result = 0;
	s_stats_task *task = (s_stats_task *)memory_allocate_cleared(sizeof(s_stats_task), k_memory_stats_task);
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
	task->body = (byte *)memory_allocate_cleared(body_size, k_memory_body);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->reply = (byte *)memory_allocate_cleared(reply_size, k_memory_reply);
	if (task->reply == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->start = 1;
	if (event != 0)
		SetEvent(event);
	*out = task;
	task = 0;
done:
	if (task != 0)
		stats_close(task);
	return result;
}

// Starts to write columns: packs title, player, board and columns of each row into the request. Only two types of columns are right:
// numbers, and the name of the player as text. The write uses the full name length without checking it against the space reserved
// for the column. Returns E_OUTOFMEMORY without memory.
// @retail 0x3bb567
HRESULT c_client::stats_write_start(dword count, s_stats_row *rows, void *event, s_stats_task **out)
{
	HRESULT result;
	if (this == 0)
		return k_online_not_started;
	dword size = 0;
	s_stats_task *task = 0;
	dword i, j;
	s_stats_row *row;
	for (dword k = 0; k < count; k++)
	{
		size += sizeof(s_stats_packed_request);
		for (dword l = 0; l < rows[k].count; l++)
			size += g_online_stats_type_sizes[rows[k].columns[l].type] + sizeof(s_stats_packed_column);
	}
	result = stats_create_task(k_stats_write, size, k_write_reply_size, event, &task);
	if (FAILED(result))
		goto done;
	dword at;
	at = 0;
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
			if (column->id == k_column_id_name)
			{
				if (column->type == _column_text)
				{
					dword length = wcslen(column->text) * sizeof(wchar);
					task->body[at++] = (byte)length;
					memcpy(task->body + at, column->text, length);
					at += length;
				}
			}
			else
			{
				// right for numbers only: of a text it would send the pointer and what is after it
				memcpy(task->body + at, &column->value, g_online_stats_type_sizes[column->type]);
				at += g_online_stats_type_sizes[column->type];
			}
		}
	}
	task->reply_size = k_write_reply_size;
	task->body_size = at;
	*out = task;
	task = 0;
done:
	if (task != 0)                      // never: only stats_create_task can fail, and it gives no task then
		task_close(task);
	return result;
}

// Starts to read columns: packs what is asked for, and works out how large the answer can become. Returns E_OUTOFMEMORY without memory.
// @retail 0x3bb741
HRESULT c_client::stats_read_start(dword count, s_stats_row *rows, void *event, s_stats_task **out)
{
	HRESULT result;
	if (this == 0)
		return k_online_not_started;
	s_stats_task *task = 0;
	dword columns = 0;
	dword i, j;
	// how large the request gets
	for (i = 0; i < count; i++)
		columns += rows[i].count;
	dword size = count * sizeof(s_stats_packed_request) + columns * sizeof(word);
	// and how large the answer can become
	dword reply_size = k_answer_room;
	for (i = 0; i < count; i++)
	{
		reply_size += sizeof(s_stats_packed_row);
		for (j = 0; j < rows[i].count; j++)
		{
			word id = rows[i].columns[j].id;
			if (id == k_column_id_name)
				reply_size += sizeof(s_stats_packed_column) + sizeof(byte) + k_name_characters * sizeof(wchar);
			else if (id == k_column_id_text)
				reply_size += sizeof(s_stats_packed_column) + sizeof(word) + k_most_text_bytes;
			else
				reply_size += sizeof(s_stats_packed_column) + sizeof(qword);
		}
	}
	result = stats_create_task(k_stats_read, size, reply_size, event, &task);
	if (FAILED(result))
		goto done;
	// the request; nothing reads row_count, stats_read_get_result gets the number from its caller
	task->row_count = count;
	dword at;
	at = 0;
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
			at += sizeof(word);
		}
	}
	task->reply_size = reply_size;
	task->body_size = at;
	*out = task;
	task = 0;
done:
	if (task != 0)                      // never: only stats_create_task can fail, and it gives no task then
		task_close(task);
	return result;
}
