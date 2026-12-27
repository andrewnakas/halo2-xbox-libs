// Online library: small functions of the messages that message_tasks.cpp, message_list.cpp and message_server.cpp include: in retail these
// are one source, and the callers depend on having seen these bodies.
// @flags /O1 /Oi
#include "xonline_lib.h"

// Makes a task in one block with the data of its maker, the request and the reply. The library's own tasks come from its own
// heap.
// @retail 0x3a9299
HRESULT c_client::message_task_new(void *internal, dword info_size, dword body_size, dword reply_size, long user, message_task_step run, message_task_cleanup cleanup, void *event, s_message_task **task, void **info, void **body, void **reply)
{
	*task = (s_message_task *)(internal != 0 ? heap_allocate(info_size + body_size + reply_size + 0x17c, TAG_MESSAGE_TASK) : memory_allocate(info_size + body_size + reply_size + 0x17c, TAG_MESSAGE_TASK));
	if (*task == 0)
		return E_OUTOFMEMORY;
	(*task)->internal = internal;
	task_init(*task);
	(*task)->run = run;
	(*task)->cleanup = cleanup;
	(*task)->event = event;
	(*task)->state = TASK_FINISHED;
	(*task)->user = user;
	(*task)->next = 0;
	memset(&(*task)->request, 0, sizeof(s_request));
	(*task)->request_open = 0;
	(*task)->draft = 0;
	(*task)->total_size = 0;
	*info = (*task)->data;
	*body = (byte *)*info + info_size;
	*reply = (byte *)*body + body_size;
	return 0;
}

// True if the message is from this title or is wanted all the same. Says whether it is from one of the other titles that the
// title has named.
// @retail 0x3a9e39
long c_client::messages_is_for_us(s_message *message, long *listed)
{
	*listed = 0;
	if (message->title_id == title_id)
		return 1;
	for (dword i = 0; i < title_count; i++)
	{
		if (titles[i] == message->title_id)
		{
			*listed = 1;
			return 1;
		}
	}
	dword flags = 0;
	if (message->flags & MESSAGE_FOR_ANY_TITLE)
		flags = WANTED_BY_ANY_TITLE;
	return messages_is_wanted(message->type, flags);
}

// Makes a task and fills in the head of its request.
// @retail 0x3a9e99
HRESULT c_client::message_task_new_request(void *internal, dword type, dword body_size, dword reply_size, long user, message_task_step run, void *event, s_message_task **task, s_message_head **body, void **reply)
{
	void *info;
	HRESULT result = message_task_new(internal, 0, body_size, reply_size, user, run, &c_client::message_task_close, event, task, (void **)body, &info, reply);
	if (SUCCEEDED(result))
	{
		(*body)->type = type;
		(*body)->size = body_size - 0x20;
		(*body)->sequence = sequence++;
		network_poll_logon((*body)->address, 0);
	}
	return result;
}
