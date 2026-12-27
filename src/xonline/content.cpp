// Online library: the question whether there is new content for the running title. Begin with content_start; content_run then does the
// work, and content_end is the clean-up. A cache file has earlier answers, so that the server is not asked too often; no function of this
// library stores one there.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	dword __stdcall XGetGameRegion();
	dword __stdcall XGetParentalControlSetting();
}

// Results of the task; both are successes
#define CONTENT_IS_NEW 0x153101
#define CONTENT_NOTHING_NEW 0x153102
#define CONTENT_FILE 5                       // number of the file with the earlier answers
#define CONTENT_QUERY_SIZE 0x15              // s_content_query without the padding
#define CONTENT_TASK_TAG 0x8044
#define CONTENT_TIMEOUT 10000                // ms
#define CONTENT_METHOD 1                     // of SERVICE_CONTENT
#define FIRST_CONTENT_TIME 0x1c16d689bbd8600 // 2001-11-15 00:01: without an earlier answer everything after this is new

// Of XGetGameRegion, and the country that stands for each region when that of the console is not known
#define REGION_JAPAN 2
#define REGION_REST 4                        // neither America nor Japan
#define COUNTRY_OF_AMERICA 0x67
#define COUNTRY_OF_JAPAN 0x35
#define COUNTRY_OF_REST 0x23

// s_content_task.state
#define CONTENT_READ_RECORD 0                // when the file is open, looks for an earlier answer
#define CONTENT_WAIT_LOGON 1
#define CONTENT_SEND 2
#define CONTENT_WAIT_REPLY 3
#define CONTENT_WAIT_FILE 4                  // until the file is written
#define CONTENT_DONE 5
#define CONTENT_NO_ACCOUNT 6

// s_content_task.file_state
#define RECORDS_OPENING 1
#define RECORDS_OPEN 2
#define RECORDS_WRITING 5
#define RECORDS_WRITTEN 6

#pragma pack(push, 4)
struct s_content_record           // 0x1c bytes: an earlier answer
{
	dword title_id;
	byte country;                 // 0x4
	dword unknown_8;
	qword since;                  // 0xc: what the next question starts from
	qword not_before;             // 0x14: no question before this time
};
#pragma pack(pop)

// Puts the value there if the place is 0, in one step that no other thread can interrupt. Returns what was there before.
inline void *claim(void *volatile *place, void *value)
{
	__asm
	{
		mov eax, 0
		mov ecx, place
		mov edx, value
		cmpxchg [ecx], edx
	}
}

// Run: looks up the earlier answer in the file, waits for the logon, asks the server whether there is new content. When there is, the
// earlier answer is removed from the file. Returns 0 while it goes on, then CONTENT_IS_NEW, CONTENT_NOTHING_NEW (also without a question
// if the earlier answer forbids one now, or if the console has no account), or an error of the file, the logon or the request.
// @retail 0x3b0ca0
HRESULT c_client::content_run(s_content_task *task)
{
	HRESULT result;
	if (task->state == CONTENT_NO_ACCOUNT)
	{
		result = CONTENT_NOTHING_NEW;
		goto done;
	}
	if (task->file_state == RECORDS_OPENING || task->file_state == RECORDS_WRITING)
	{
		result = task_continue(task->file_task);
		if (result == ONLINE_DONE)
		{
			if (task->file_state == RECORDS_OPENING)
				task->file_state = RECORDS_OPEN;
			else if (task->file_state == RECORDS_WRITING)
				task->file_state = RECORDS_WRITTEN;
		}
		if (FAILED(result))
			goto done;
	}
	if (task->logon != 0 && task->state >= CONTENT_WAIT_LOGON && task->state <= CONTENT_WAIT_REPLY)
	{
		result = task_continue(task->logon);
		if (result == ONLINE_LOGGED_ON)
		{
			if (task->state == CONTENT_WAIT_LOGON)
				task->state = CONTENT_SEND;
		}
		else if (FAILED(result))
			goto done;
	}
	{
		long again;
		s_content_record record;
		s_query query;
		do
		{
			again = 0;
			switch (task->state)
			{
			case CONTENT_READ_RECORD:
				if (task->file_state != RECORDS_OPEN)
					break;
				memset(&record, 0, sizeof(record));
				record.title_id = task->query.title_id;
				record.country = task->query.country;
				memset(&query, 0, sizeof(query));
				query.key = &record;
				result = cache_find(task->file, &query);
				if (FAILED(result))
					goto done;
				if (query.found != 0)
				{
					qword now;
					get_system_time_3303f3(&now);
					if (record.not_before > now)
					{
						result = CONTENT_NOTHING_NEW;
						goto done;
					}
					task->query.since = record.since;
					task->has_record = 1;
				}
				else
					task->query.since = FIRST_CONTENT_TIME;
				task->state = task->logon == 0 ? CONTENT_SEND : CONTENT_WAIT_LOGON;
				again = 1;
				break;
			case CONTENT_SEND:
				result = web_request_init(SERVICE_CONTENT, CONTENT_METHOD, "/xbos/ContentAvailable.ashx", task->reply, sizeof(task->reply), 0, 0, (const byte *)&task->query, CONTENT_QUERY_SIZE, CONTENT_TIMEOUT, task->event, &task->request, 0, 0);
				if (FAILED(result))
					goto done;
				task->state = CONTENT_WAIT_REPLY;
				break;
			case CONTENT_WAIT_REPLY:
				result = task_continue(&task->request);
				if (result == 0)
					break;
				if (result != CONTENT_IS_NEW)
					goto done;
				if (!task->has_record)
					goto done;
				memset(&query, 0, sizeof(query));
				task->kept_result = CONTENT_IS_NEW;
				memset(&record, 0, sizeof(record));
				record.title_id = task->query.title_id;
				record.country = task->query.country;
				query.key = &record;
				cache_remove(task->file, &query);
				result = cache_save(task->file, task->file_task);
				if (FAILED(result))
					goto done;
				task->file_state = RECORDS_WRITING;
				task->state = CONTENT_WAIT_FILE;
				break;
			case CONTENT_WAIT_FILE:
				if (task->file_state == RECORDS_WRITTEN)
					task->result = task->kept_result;
				break;
			}
		}
		while (again);
	}
	result = task->result;
done:
	if (result != 0)
	{
		task->result = result;
		task->state = CONTENT_DONE;
	}
	return result;
}

// Clean-up of the question for new content, in any state.
// @retail 0x3b0f54
void c_client::content_end(s_content_task *task)
{
	if (task != 0)
	{
		if (task->file_task != 0)
			task_close(task->file_task);
		if (task->file != 0)
			cache_close(task->file);
		if (task->logon != 0)
			task_close(task->logon);
		web_request_shut_down(&task->request);
		if (content_task == task)
			content_task = 0;
		memory_free(task, CONTENT_TASK_TAG);
	}
}

// Starts the question whether there is new content for this title; only one can run at a time (else ONLINE_BUSY). It logs on by itself if
// nobody is logged on, and ends at the first run if the console has no account. `flags` go to the server. The other errors are
// ONLINE_NOT_STARTED, ONLINE_NO_MEMORY, and those of the logon and of the file; *out is then 0.
// @retail 0x3b0fbe
HRESULT c_client::content_start(dword flags, void *event, s_content_task **out)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	*out = 0;
	s_content_task *task = (s_content_task *)memory_allocate_cleared(sizeof(s_content_task), CONTENT_TASK_TAG);
	if (task == 0)
		return ONLINE_NO_MEMORY;
	if (claim((void *volatile *)&content_task, task) != 0)
	{
		memory_free(task, CONTENT_TASK_TAG);
		return ONLINE_BUSY;
	}
	content_started = 1;
	task_init(task);
	task->run = &c_client::content_run;
	task->cleanup = &c_client::content_end;
	task->event = event;
	task->state = CONTENT_READ_RECORD;
	task->result = 0;
	byte country = this->country;
	if (country == 0)
	{
		dword game_region = XGetGameRegion();
		if (game_region & REGION_REST)
			country = COUNTRY_OF_REST;
		else
			country = game_region & REGION_JAPAN ? COUNTRY_OF_JAPAN : COUNTRY_OF_AMERICA;
	}
	task->query.title_id = title_id;
	task->query.country = country;
	task->query.parental_control = XGetParentalControlSetting();
	task->query.flags = flags;
	if (!logon_is_complete())
	{
		s_user accounts[16];
		s_user users[4];
		dword service = SERVICE_CONTENT;
		dword count;
		if (FAILED(accounts_list(accounts, &count)) || count == 0)
			task->state = CONTENT_NO_ACCOUNT;
		if (task->state != CONTENT_NO_ACCOUNT)
		{
			memset(users, 0, sizeof(users));
			result = logon_start(users, &service, 1, task->event, (s_logon_task **)&task->logon);
			if (FAILED(result))
				goto failed;
		}
	}
	result = cache_open(CONTENT_FILE, 0, event, 0, &task->file, &task->file_task);
	if (SUCCEEDED(result))
	{
		task->file_state = RECORDS_OPENING;
		*out = task;
		result = 0;
	}
	else
	{
failed:
		content_end(task);
		*out = 0;
	}
	return result;
}
