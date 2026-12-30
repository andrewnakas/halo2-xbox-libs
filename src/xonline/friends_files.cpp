// Online library: friends: the files with the lists, and the accepted invitation that is kept for another title. All of them are
// cache files (cache_tasks.cpp).
//   friends_save_invitation, friends_get_accepted_invitation   write and read the invitation; both wait for the disk
//   friends_file_open, _close, _release                        for the tasks that use the file with the lists of friends. Only one
//                                                              task has it open at a time; after open and close it runs friends_file_task
//                                                              until that is done, and at the end it calls release
//   blocked_file_open, _close, _release                        the same for the file with the lists of blocked users
// If the writing cannot begin, cache_save_and_close has closed the file and freed the cache. Only friends_file_close and blocked_file_close
// take note of that and forget the file in any case; for the others see cache_save_and_close.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "friends_small.cpp"
#include "layout_checks.h"

#define k_fifteen_minutes 9000000000           // in units of 100 ns

#pragma pack(push, 4)
struct s_accepted_record          // 0x120 bytes: an accepted invitation, kept for the title that is started because of it
{
	dword title_id;               // the key
	dword pad_04;
	qword user_id;                // 0x8: who accepted
	s_friend sender;              // 0x10
	word pad_66;
	int64 time;                   // 0x68: when it was accepted, as a time of the kernel
	s_user_id users[k_most_users];   // 0x70: everybody on this console
	byte unknown_a0[0x120 - 0xa0];   // 0xa0: stays 0; nothing uses it
};
CHECK_SIZE(s_accepted_record, 0x120);

struct s_accepted                 // 0x9c bytes: the same for the title
{
	s_friend sender;
	word pad_56;
	qword user_id;                // 0x58
	dword unknown_60;             // 0x60: stays 0; nothing here sets it
	int64 time;                   // 0x64
	s_user_id users[k_most_users];   // 0x6c
};
CHECK_SIZE(s_accepted, 0x9c);
#pragma pack(pop)

// Opens the file with the accepted invitations and waits for that, for the two functions below; `event` is made for it. Goes to `done` if
// that fails, with E_FAIL if there is no event.
#define OPEN_INVITATIONS() \
	event = CreateEventA(0, 0, 0, 0); \
	if (event == 0) \
	{ \
		result = E_FAIL; \
		goto done; \
	} \
	result = cache_open(k_cache_kind_invitation, 0, event, k_from_title, &file, &task); \
	if (FAILED(result)) \
		goto done; \
	RUN_TO_END(task); \
	if (FAILED(result)) \
		goto done

// Ends the use of the file, for the two functions below: the task goes first, since it looks at the cache.
#define CLOSE_INVITATIONS() \
	if (task != 0) \
		task_close(task); \
	if (file != 0) \
		cache_close(file); \
	if (event != 0) \
		CloseHandle(event)

// Gets the invitation that a user has accepted in another title, if it is for this title and less than 15 minutes old, and removes it from the
// file, also if it is too old. Returns 0, or 1 if there is none, or an error if the file cannot be read or written. `out` is all zero then, or
// complete if the invitation was read and only the rest has failed; without a client it stays as it was. Waits for the disk.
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
	OPEN_INVITATIONS();
	// the one for this title, which is copied if it is not too old and removed in any case
	memset(&query, 0, sizeof(query));
	query.key = &record;
	memset(&record, 0, sizeof(record));
	record.title_id = title_id;
	result = cache_find(file, &query);
	if (FAILED(result))
		goto done;
	RUN_TO_END(task);
	if (FAILED(result))
		goto done;
	if (record.sender.title_id == title_id)
	{
		GetSystemTimeAsFileTime(&now);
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
	RUN_TO_END(task);
	if (FAILED(result))
		goto done;
	result = cache_save_and_close(file, task);
	if (FAILED(result))
		goto done;
	file = 0;
	RUN_TO_END(task);
	if (FAILED(result))
		goto done;
	result = !found;
done:
	CLOSE_INVITATIONS();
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
	GetSystemTimeAsFileTime(&record.time);
	for (dword i = 0; i < k_most_users; i++)
		record.users[i] = online_users[i].user_id;
	OPEN_INVITATIONS();
	result = cache_store(file, task, &record, 0, k_save_now);
	if (FAILED(result))
		goto done;
	RUN_TO_END(task);
	if (FAILED(result))
		goto done;
	result = cache_save_and_close(file, task);
	if (FAILED(result))
		goto done;
	file = 0;
	RUN_TO_END(task);
done:
	CLOSE_INVITATIONS();
	return result;
}

// Closes a file that this task has opened (`is_open`), and waits for that; or frees only the task of the file if the file is closed already. If
// the writing fails here, the file is deleted. It declares `result`.
#define RELEASE_FILE(is_open, file, file_task, kind) \
	HRESULT result = 0; \
	if (is_open) \
	{ \
		is_open = 0; \
		if (file != 0 && file_task != 0) \
		{ \
			result = cache_save_and_close(file, file_task); \
			if (SUCCEEDED(result)) \
			{ \
				file = 0; \
				RUN_TO_END(file_task); \
			} \
		} \
		if (file != 0) \
		{ \
			cache_close(file); \
			file = 0; \
		} \
		if (file_task != 0) \
		{ \
			task_close(file_task); \
			file_task = 0; \
		} \
		if (FAILED(result)) \
			cache_delete(kind); \
	}

// Opens the file of the friends for a task. Returns 0 if it is being opened now or the task has it already, k_file_in_use if another task has
// it open, else an error.
// @retail 0x3b4fbf
HRESULT c_client::friends_file_open(s_friends_task *task)
{
	if (task->friends_open)
		return 0;
	if (friends_file == 0)
	{
		HRESULT result = cache_open(k_cache_kind_friends, 0, task->event, k_from_own_heap, &friends_file, &friends_file_task);
		if (FAILED(result))
			return result;
		task->friends_open = 1;
		return 0;
	}
	return k_file_in_use;
}

// Begins to write and close the file, if this task has opened it; else nothing happens and the result is 0. As in the original the file
// counts as free from here on, though the writing has only begun: another task that opens it now overwrites friends_file_task, for which
// this one still waits.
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

// Closes the file and waits for that, or frees only the task if the file is closed already. If the writing fails here, the file is
// deleted. Nothing happens if this task has not opened it.
// @retail 0x3b5027
void c_client::friends_file_release(s_friends_task *task)
{
	RELEASE_FILE(task->friends_open, friends_file, friends_file_task, k_cache_kind_friends);
}

// Opens the file of the blocked users for a task. Returns 0 if it is being opened now or the task has it already, k_file_in_use if another
// task has it open, else an error.
// @retail 0x3b50bb
HRESULT c_client::blocked_file_open(s_friends_task *task)
{
	if (task->blocked_open)
		return 0;
	if (blocked_file == 0)
	{
		HRESULT result = cache_open(k_cache_kind_blocked, 0, task->event, k_from_own_heap, &blocked_file, &blocked_file_task);
		if (FAILED(result))
			return result;
		task->blocked_open = 1;
		return 0;
	}
	return k_file_in_use;
}

// Begins to write and close the file, if this task has opened it; else nothing happens and the result is 0. The file counts as free from
// here on, see friends_file_close.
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

// Closes the file and waits for that, or frees only the task if the file is closed already. If the writing fails here, the file is
// deleted. Nothing happens if this task has not opened it.
// @retail 0x3b5123
void c_client::blocked_file_release(s_friends_task *task)
{
	RELEASE_FILE(task->blocked_open, blocked_file, blocked_file_task, k_cache_kind_blocked);
}
