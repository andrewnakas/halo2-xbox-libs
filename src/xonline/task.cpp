// Online library: the head of a task and the calls through its two pointers. A file of its own: the callers do not see these functions.
// @flags /O1 /Oi
#include "xonline_lib.h"

// Clears the head of a task.
// @retail 0x3b064a
void c_client::task_init(void *task)
{
	memset(task, 0, sizeof(s_task) - sizeof(long));   // all but the state
}

// Does nothing.
// @retail 0x3b0658
void c_client::task_no_op(long)
{
}

// Lets a task do its next step: 0 while it runs, an error or a success code at the end.
// @retail 0x3b065b
HRESULT c_client::task_continue(void *task)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	return (this->*((s_task *)task)->run)((s_task *)task);
}

// Ends a task and frees what it has.
// @retail 0x3b0670
HRESULT c_client::task_close(void *task)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	(this->*((s_task *)task)->cleanup)((s_task *)task);
	return 0;
}
