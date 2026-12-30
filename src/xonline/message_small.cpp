// Online library: what the three sources for messages share: which messages a title may see, the memory of a task, a new request, the start of
// an upload, and the sizes of requests and replies. Begin reading with message_server.cpp. That file, message_tasks.cpp and message_list.cpp
// include this one: in the original they were one source, and the callers depend on having seen these bodies.
// @flags /O1 /Oi
#include "xonline_lib.h"

#define k_message_task_head offsetof(s_message_task, data)     // bytes of an s_message_task in front of its data
#define k_of_library 1                         // for `internal`: the library itself has begun the task

// sizes of the requests with their heads
#define k_list_request 0x28                    // up to user_id
#define k_one_request 0x2c                     // up to number
#define k_delete_request 0x30                  // up to set
#define k_details_request 0x34                 // up to clear
#define k_send_request_head 0x4e               // then 8 for each receiver, then the attributes

// sizes of the replies; the buffers have k_answer_room more
#define k_list_reply_head 0x26                 // then the messages
#define k_one_reply_head 0x58                  // with the message; then its attributes
#define k_send_reply_head 0x26                 // then k_send_reply_entry for each receiver
#define k_send_reply_entry 12

// Starts uploading a file or folder under its assigned name on the server. online_message_file_end calculates how long the server
// keeps it and supplies the expiration time for the upload. `info` points to the file description. A size of 0 means a folder.
#define START_UPLOAD(result, user, draft, file, info, flags, event) \
{ \
	wchar name[k_wide_file_name]; \
	qword expiry; \
	info = (s_named_file *)((draft)->data + (draft)->attributes.items[(file)->attribute].attribute.offset); \
	MultiByteToWideChar(0, 0, info->name, -1, name, k_wide_file_name); \
	online_message_file_end((draft)->minutes, (int64 *)&expiry); \
	if (info->size == 0) \
		result = storage_upload_folder_start(k_facility_message, user, name, expiry, (file)->path, flags, event, &(file)->task); \
	else \
		result = storage_upload_memory_start(k_facility_message, user, name, expiry, (file)->data, info->size, flags, event, &(file)->task); \
}

// Makes a task in one block with the data of its maker, the request and the reply; `info`, `body` and `reply` point at these parts
// then, and nothing but the task's own fields is filled in. The library's own tasks come from its own heap. The task starts in the
// state k_task_finished: the caller sends the request and sets another. Returns E_OUTOFMEMORY without memory; `*task` is 0 then.
// @retail 0x3a9299
HRESULT c_client::message_task_new(long internal, dword info_size, dword body_size, dword reply_size, long user, message_task_step run,
	message_task_cleanup cleanup, void *event, s_message_task **task, void **info, void **body, void **reply)
{
	*task = (s_message_task *)(internal != 0 ? heap_allocate(info_size + body_size + reply_size + k_message_task_head, k_message_task_tag)
		: memory_allocate(info_size + body_size + reply_size + k_message_task_head, k_message_task_tag));
	if (*task == 0)
		return E_OUTOFMEMORY;
	(*task)->internal = internal;
	task_init(*task);
	(*task)->run = run;
	(*task)->cleanup = cleanup;
	(*task)->event = event;
	(*task)->state = k_task_finished;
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

// Returns true if the title may see a message: it is from this title, from one of the other titles that this one has named (`*listed` is
// 1 only then), or messages_is_wanted says so for its type.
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
	if (message->flags & k_message_for_any_title)
		flags = k_wanted_by_any_title;
	return messages_is_wanted(message->type, flags);
}

// Makes a task and fills in the head of its request (k_request_..). `body_size` counts the head. Returns E_OUTOFMEMORY without memory.
// @retail 0x3a9e99
HRESULT c_client::message_task_new_request(long internal, dword type, dword body_size, dword reply_size, long user, message_task_step run,
	void *event, s_message_task **task, s_message_head **body, void **reply)
{
	void *same_place;                // the maker has 0 bytes of its own, so its part begins where the request does
	HRESULT result = message_task_new(internal, 0, body_size, reply_size, user, run, &c_client::message_task_close, event, task, (void **)body,
		&same_place, reply);
	if (SUCCEEDED(result))
	{
		(*body)->type = type;
		(*body)->size = body_size - k_message_head;
		(*body)->sequence = sequence++;
		network_poll_logon((*body)->online_id, 0);
	}
	return result;
}
