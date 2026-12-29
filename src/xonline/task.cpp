// Online library: the head of a task and the calls through its two pointers. Every task of the library begins with an s_task; whoever
// makes one calls task_init and enters `run` and `cleanup` (a few parts of larger tasks, which nobody closes, have no `cleanup`). The title
// drives it by XOnlineTaskContinue, other tasks by task_continue.
// A file of its own: the callers do not see these functions.
// @flags /O1 /Oi
#include "xonline_lib.h"

// Clears the head of a task, all but its state.
// @retail 0x3b064a
void c_client::task_init(void *task)
{
	memset(task, 0, sizeof(s_task) - sizeof(long));
}

// Does nothing. Only web_request_get_results calls it.
// @retail 0x3b0658
void c_client::task_no_op(long)
{
}

// Lets a task do its next step. Returns what its `run` returns: 0 while it runs, an error, or a success above 0. That mostly means the end,
// but not for all tasks (see the results in xonline_lib.h). k_online_not_started without a client.
// @retail 0x3b065b
HRESULT c_client::task_continue(void *task)
{
	if (this == 0)
		return k_online_not_started;
	return (this->*((s_task *)task)->run)((s_task *)task);
}

// Ends a task, whether it is finished or not: calls its `cleanup`, which also frees it, unless the task is a part of another record. Returns 0,
// or k_online_not_started without a client.
// @retail 0x3b0670
HRESULT c_client::task_close(void *task)
{
	if (this == 0)
		return k_online_not_started;
	(this->*((s_task *)task)->cleanup)((s_task *)task);
	return 0;
}
