// Online library: the question whether there is new content for the running title. Begin with content_start; content_run then does the
// work, and content_end is the clean-up. A cache file has earlier answers, so that the server is not asked too often; no function of this
// library stores one there.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

extern "C"
{
	dword __stdcall XGetGameRegion();
	dword __stdcall XGetParentalControlSetting();
}

// Results of the task; both are successes
#define k_content_is_new 0x153101
#define k_content_nothing_new 0x153102
#define k_content_query_size 0x15              // s_content_query without the padding
#define k_content_task_tag 0x8044
#define k_content_timeout 10000                // ms
#define k_content_method 1                     // of k_service_content
#define k_first_content_time 0x1c16d689bbd8600 // 2001-11-15 00:01: without an earlier answer everything after this is new

// Of XGetGameRegion, and the country that stands for each region when that of the console is not known
#define k_region_japan 2
#define k_region_rest 4                        // neither America nor Japan
#define k_country_of_america 0x67
#define k_country_of_japan 0x35
#define k_country_of_rest 0x23

// s_content_task.state
#define k_content_read_record 0                // when the file is open, looks for an earlier answer
#define k_content_wait_logon 1
#define k_content_send 2
#define k_content_wait_reply 3
#define k_content_wait_file 4                  // until the file is written
#define k_content_done 5
#define k_content_no_account 6

#pragma pack(push, 4)
struct s_content_record           // 0x1c bytes: an earlier answer
{
	dword title_id;
	byte country;                 // 0x4
	dword reserved_8;             // 0x8: set_record_key clears the entire record
	qword since;                  // 0xc: what the next question starts from
	qword not_before;             // 0x14: no question before this time
};
CHECK_SIZE(s_content_record, 0x1c);
#pragma pack(pop)

// Makes `record` the key of the earlier answer to this question: its title and country.
__forceinline void set_record_key(s_content_record *record, const s_content_task *task)
{
	memset(record, 0, sizeof(*record));
	record->title_id = task->query.title_id;
	record->country = task->query.country;
}

// Looks up the earlier answer in the file, waits for the logon, asks the server whether there is new content (run function of the task). When
// there is, the earlier answer is removed from the file. Returns 0 while it goes on, then k_content_is_new, k_content_nothing_new (also
// without a question if the earlier answer forbids one now, or if no user has an account here), or an error of the file, the logon or the
// request.
// @retail 0x3b0ca0
HRESULT c_client::content_run(s_content_task *task)
{
	HRESULT result;
	if (task->state == k_content_no_account)
	{
		result = k_content_nothing_new;
		goto done;
	}
	// lets the file and the logon go on
	if (task->file_state == k_cache_opening || task->file_state == k_cache_saving)
	{
		result = task_continue(task->file_task);
		if (result == k_online_done)
		{
			if (task->file_state == k_cache_opening)
				task->file_state = k_cache_open;
			else if (task->file_state == k_cache_saving)
				task->file_state = k_cache_saved;
		}
		if (FAILED(result))
			goto done;
	}
	if (task->logon != 0 && task->state >= k_content_wait_logon && task->state <= k_content_wait_reply)
	{
		result = task_continue(task->logon);
		if (result == k_online_logged_on)
		{
			if (task->state == k_content_wait_logon)
				task->state = k_content_send;
		}
		else if (FAILED(result))
			goto done;
	}
	{
		// the question itself, step by step
		long again;
		s_content_record record;
		s_query query;
		do
		{
			again = 0;
			switch (task->state)
			{
			case k_content_read_record:
				// when the file is open: the earlier answer. It may forbid a new question for now; else it says from what time on content is new
				if (task->file_state != k_cache_open)
					break;
				set_record_key(&record, task);
				memset(&query, 0, sizeof(query));
				query.key = &record;
				result = cache_find(task->file, &query);
				if (FAILED(result))
					goto done;
				if (query.found != 0)
				{
					qword now;
					GetSystemTimeAsFileTime(&now);
					if (record.not_before > now)
					{
						result = k_content_nothing_new;
						goto done;
					}
					task->query.since = record.since;
					task->has_record = 1;
				}
				else
					task->query.since = k_first_content_time;
				task->state = task->logon == 0 ? k_content_send : k_content_wait_logon;
				again = 1;
				break;
			case k_content_send:
				// sends the question
				result = web_request_init(k_service_content, k_content_method, "/xbos/ContentAvailable.ashx", task->reply, sizeof(task->reply),
					0, 0, (const byte *)&task->query, k_content_query_size, k_content_timeout, task->event, &task->request, 0, 0);
				if (FAILED(result))
					goto done;
				task->state = k_content_wait_reply;
				break;
			case k_content_wait_reply:
				// waits for the answer. If there is new content, the earlier answer has to leave the file first
				result = task_continue(&task->request);
				if (result == 0)
					break;
				if (result != k_content_is_new)
					goto done;
				if (!task->has_record)
					goto done;
				memset(&query, 0, sizeof(query));
				task->kept_result = k_content_is_new;
				set_record_key(&record, task);
				query.key = &record;
				cache_remove(task->file, &query);
				result = cache_save(task->file, task->file_task);
				if (FAILED(result))
					goto done;
				task->file_state = k_cache_saving;
				task->state = k_content_wait_file;
				break;
			case k_content_wait_file:
				// waits until the file is written, then gives the result that was kept meanwhile
				if (task->file_state == k_cache_saved)
					task->result = task->kept_result;
				break;
			}
		}
		while (again);
	}
	result = task->result;
done:               // Only a nonzero result ends the task, including an early error.
	if (result != 0)
	{
		task->result = result;
		task->state = k_content_done;
	}
	return result;
}

// Ends the question for new content in any state and frees its task (cleanup function of the task).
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
		memory_free(task, k_content_task_tag);
	}
}

// Starts the question whether there is new content for this title; only one can run at a time (else k_online_busy). If no logon is complete
// the console logs on alone, without users; but if accounts_list finds no user's account the task ends at its first run. `flags` go to the
// server. The other errors are k_online_not_started, k_online_no_memory, and those of the logon and of the file; *out is 0 then, only
// k_online_not_started leaves it alone.
// @retail 0x3b0fbe
HRESULT c_client::content_start(dword flags, void *event, s_content_task **out)
{
	HRESULT result;
	if (this == 0)
		return k_online_not_started;
	*out = 0;
	s_content_task *task = (s_content_task *)memory_allocate_cleared(sizeof(s_content_task), k_content_task_tag);
	if (task == 0)
		return k_online_no_memory;
	// only one such task at a time
	if (set_if_empty((void *volatile *)&content_task, task) != 0)
	{
		memory_free(task, k_content_task_tag);
		return k_online_busy;
	}
	content_started = 1;
	// the task
	task_init(task);
	task->run = &c_client::content_run;
	task->cleanup = &c_client::content_end;
	task->event = event;
	task->state = k_content_read_record;
	task->result = 0;
	// the question: the country is the one saved for this console, or else follows from the console's region
	byte country = this->country;
	if (country == 0)
	{
		dword game_region = XGetGameRegion();
		if (game_region & k_region_rest)
			country = k_country_of_rest;
		else
			country = game_region & k_region_japan ? k_country_of_japan : k_country_of_america;
	}
	task->query.title_id = title_id;
	task->query.country = country;
	task->query.parental_control = XGetParentalControlSetting();
	task->query.flags = flags;
	// a logon of the console alone if there is none
	if (!logon_is_complete())
	{
		s_user accounts[k_most_accounts];
		s_user users[k_most_users];
		dword service = k_service_content;
		dword count;
		if (FAILED(accounts_list(accounts, &count)) || count == 0)
			task->state = k_content_no_account;
		if (task->state != k_content_no_account)
		{
			memset(users, 0, sizeof(users));
			result = logon_start(users, &service, 1, task->event, (s_logon_task **)&task->logon);
			if (FAILED(result))
				goto opened;
		}
	}
	// the file with the last answer
	result = cache_open(k_cache_kind_content, 0, event, k_from_title, &task->file, &task->file_task);
opened:
	if (SUCCEEDED(result))
	{
		task->file_state = k_cache_opening;
		*out = task;
		result = 0;
	}
	else
	{
		content_end(task);
		*out = 0;
	}
	return result;
}
