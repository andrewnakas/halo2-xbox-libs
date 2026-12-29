// Online library: friends: the files with the lists, and the accepted invitation that is kept for another title. All of them are
// cache files (cache_tasks.cpp).
//   friends_save_invitation, friends_get_accepted_invitation   write and read the invitation; both wait for the disk
//   friends_file_open, _close, _release                        for the tasks that use the file with the lists of friends. Only one
//                                                              task has it at a time; after open and close it runs friends_file_task
//                                                              until that is done, and at the end it calls release
//   blocked_file_open, _close, _release                        the same for the file with the lists of blocked users
// If a file cannot be written cache_save_and_close closes it. As in the original the functions here do not know that and close it again.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "friends_small.cpp"
#include "layout_checks.h"

#define k_fifteen_minutes 9000000000           // in units of 100 ns

#pragma pack(push, 4)
struct s_accepted_record          // 0x120 bytes: an accepted invitation, kept for the title that is started because of it
{
	dword title_id;               // the key
	dword unknown_04;
	qword user_id;                // 0x8: who accepted
	s_friend sender;              // 0x10
	word unknown_66;
	int64 time;                   // 0x68: when it was accepted, as a time of the kernel
	s_user_id users[4];           // 0x70: everybody on this console
	byte unknown_a0[0x120 - 0xa0];
};
CHECK_SIZE(s_accepted_record, 0x120);

struct s_accepted                 // 0x9c bytes: the same for the title
{
	s_friend sender;
	word unknown_56;
	qword user_id;                // 0x58
	dword unknown_60;
	int64 time;                   // 0x64
	s_user_id users[4];           // 0x6c
};
CHECK_SIZE(s_accepted, 0x9c);
#pragma pack(pop)

// Gets the invitation that a user has accepted in another title, if it is for this title and less than 15 minutes old, and removes it from the
// file, also if it is too old. Returns 0, or 1 if there is none, or an error if the file cannot be read or written; `out` is all zero then,
// or complete if only the writing failed. Waits for the disk.
// @retail 0x3b49ce
HRESULT c_client::friends_get_accepted_invitation(s_accepted *out)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result;
	void *event;
	c_cache *file = 0;
	c_cache_task *task = 0;
	long found = 0;
	s_query query;
	s_accepted_record record;
	int64 now;
	memset(out, 0, sizeof(s_accepted));
	event = CreateEventA(0, 0, 0, 0);
	if (event == 0)
	{
		result = E_FAIL;
		goto done;
	}
	result = cache_open(k_cache_kind_invitation, 0, event, 0, &file, &task);
	if (FAILED(result))
		goto done;
	do
		result = task_continue(task);
	while (result == 0);
	if (FAILED(result))
		goto done;
	memset(&query, 0, sizeof(query));
	query.key = &record;
	memset(&record, 0, sizeof(record));
	record.title_id = title_id;
	result = cache_find(file, &query);
	if (FAILED(result))
		goto done;
	do
		result = task_continue(task);
	while (result == 0);
	if (FAILED(result))
		goto done;
	if (record.sender.title_id == title_id)
	{
		get_system_time_3303f3(&now);
		if (query.found && (qword)(now - record.time) < k_fifteen_minutes)
		{
			memcpy(&out->sender, &record.sender, sizeof(s_friend));
			out->user_id = record.user_id;
			out->time = record.time;
			memcpy(out->users, record.users, sizeof(record.users));
			found = 1;
		}
		result = cache_remove(file, &query);
		if (FAILED(result))
			goto done;
	}
	do
		result = task_continue(task);
	while (result == 0);
	if (FAILED(result))
		goto done;
	result = cache_save_and_close(file, task);
	if (FAILED(result))
		goto done;
	file = 0;
	do
		result = task_continue(task);
	while (result == 0);
	if (FAILED(result))
		goto done;
	result = !found;
done:
	if (task != 0)
		task_close(task);
	if (file != 0)
		cache_close(file);
	if (event != 0)
		CloseHandle(event);
	return result;
}

// Keeps an accepted invitation in a file for the title that it is for, in place of an earlier one for the same title. Returns a
// success code of the last step or an error; E_FAIL if there is no event. Waits for the disk.
// @retail 0x3b4cf9
HRESULT c_client::friends_save_invitation(long player, const s_friend *sender)
{
	HRESULT result;
	void *event;
	c_cache *file = 0;
	c_cache_task *task = 0;
	s_accepted_record record;
	memset(&record, 0, sizeof(record));
	record.title_id = sender->title_id;
	record.user_id = players[player].user_id;
	record.sender = *sender;
	get_system_time_3303f3(&record.time);
	for (dword i = 0; i < 4; i++)
		record.users[i] = online_users[i].user_id;
	event = CreateEventA(0, 0, 0, 0);
	if (event == 0)
	{
		result = E_FAIL;
		goto done;
	}
	result = cache_open(k_cache_kind_invitation, 0, event, 0, &file, &task);
	if (FAILED(result))
		goto done;
	do
		result = task_continue(task);
	while (result == 0);
	if (FAILED(result))
		goto done;
	result = cache_store(file, task, &record, 0, 1);
	if (FAILED(result))
		goto done;
	do
		result = task_continue(task);
	while (result == 0);
	if (FAILED(result))
		goto done;
	result = cache_save_and_close(file, task);
	if (FAILED(result))
		goto done;
	file = 0;
	do
		result = task_continue(task);
	while (result == 0);
done:
	if (task != 0)
		task_close(task);
	if (file != 0)
		cache_close(file);
	if (event != 0)
		CloseHandle(event);
	return result;
}

// Opens the file of the friends for a task. 0 if it is being opened now or the task has it already, k_file_in_use if another task has it
// open, else an error.
// @retail 0x3b4fbf
HRESULT c_client::friends_file_open(s_friends_task *task)
{
	if (task->friends_open)
		return 0;
	if (friends_file == 0)
	{
		HRESULT result = cache_open(k_cache_kind_friends, 0, task->event, 1, &friends_file, &friends_file_task);
		if (FAILED(result))
			return result;
		task->friends_open = 1;
		return 0;
	}
	return k_file_in_use;
}

// Begins to write and close the file, if this task has opened it; else nothing happens and the result is 0.
// @retail 0x3b5001
HRESULT c_client::friends_file_close(s_friends_task *task)
{
	HRESULT result = 0;
	if (task->friends_open)
	{
		result = cache_save_and_close(friends_file, friends_file_task);
		friends_file = 0;
	}
	return result;
}

// Closes the file and waits for that, or frees only the task if the file is closed already. A file that cannot be written is
// deleted. Nothing happens if this task has not opened it.
// @retail 0x3b5027
void c_client::friends_file_release(s_friends_task *task)
{
	HRESULT result = 0;
	if (task->friends_open)
	{
		task->friends_open = 0;
		if (friends_file != 0 && friends_file_task != 0)
		{
			result = cache_save_and_close(friends_file, friends_file_task);
			if (SUCCEEDED(result))
			{
				friends_file = 0;
				do
					result = task_continue(friends_file_task);
				while (result == 0);
			}
		}
		if (friends_file != 0)
		{
			cache_close(friends_file);
			friends_file = 0;
		}
		if (friends_file_task != 0)
		{
			task_close(friends_file_task);
			friends_file_task = 0;
		}
		if (FAILED(result))
			cache_delete(k_cache_kind_friends);
	}
}

// Opens the file of the blocked users for a task. 0 if it is being opened now or the task has it already, k_file_in_use if another task has it
// open, else an error.
// @retail 0x3b50bb
HRESULT c_client::blocked_file_open(s_friends_task *task)
{
	if (task->blocked_open)
		return 0;
	if (blocked_file == 0)
	{
		HRESULT result = cache_open(k_cache_kind_blocked, 0, task->event, 1, &blocked_file, &blocked_file_task);
		if (FAILED(result))
			return result;
		task->blocked_open = 1;
		return 0;
	}
	return k_file_in_use;
}

// Begins to write and close the file, if this task has opened it; else nothing happens and the result is 0.
// @retail 0x3b50fd
HRESULT c_client::blocked_file_close(s_friends_task *task)
{
	HRESULT result = 0;
	if (task->blocked_open)
	{
		result = cache_save_and_close(blocked_file, blocked_file_task);
		blocked_file = 0;
	}
	return result;
}

// Closes the file and waits for that, or frees only the task if the file is closed already. A file that cannot be written is
// deleted. Nothing happens if this task has not opened it.
// @retail 0x3b5123
void c_client::blocked_file_release(s_friends_task *task)
{
	HRESULT result = 0;
	if (task->blocked_open)
	{
		task->blocked_open = 0;
		if (blocked_file != 0 && blocked_file_task != 0)
		{
			result = cache_save_and_close(blocked_file, blocked_file_task);
			if (SUCCEEDED(result))
			{
				blocked_file = 0;
				do
					result = task_continue(blocked_file_task);
				while (result == 0);
			}
		}
		if (blocked_file != 0)
		{
			cache_close(blocked_file);
			blocked_file = 0;
		}
		if (blocked_file_task != 0)
		{
			task_close(blocked_file_task);
			blocked_file_task = 0;
		}
		if (FAILED(result))
			cache_delete(k_cache_kind_blocked);
	}
}
