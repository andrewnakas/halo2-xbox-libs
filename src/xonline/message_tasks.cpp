// Online library: the tasks that do the work of all requests that have to do with messages: making and freeing them, storing the files, sending, the
// answer. A new task is in the state k_task_finished. When it is started, one that carries a message (task->draft) with files goes through
// k_task_uploading, once for each file, then k_task_sent, then k_task_finished; one without files begins with k_task_sent.
//   message_task_send    starts a task of message_requests.cpp; messages_send (message_server.cpp) starts its own
//   messages_send_step   goes on with both: it is the run of a task of messages_send, and message_request_step calls it for the others
//   message_task_close   the end
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "message_small.cpp"
#include "layout_checks.h"

#pragma pack(push, 1)
struct s_send_reply
{
	dword type;
	byte unknown_04[0x20 - 4];    // 0x4: where a request has the rest of its s_message_head; nothing here looks at it
	HRESULT result;               // 0x20
	word count;                   // 0x24
	struct { qword id; HRESULT result; } users[1]; // 0x26: for each receiver
};
CHECK_SIZE(s_send_reply, 0x32);
#pragma pack(pop)

// Lets go of the message of a task: gives up the upload that runs, and frees the message if it was made by the library.
__forceinline void c_client::release_draft(s_message_task *task)
{
	if (task->draft != 0)
	{
		if (task->draft->upload_count > 0)
		{
			s_message_file *file = &task->draft->uploads[task->draft->upload_count - 1];
			if (file->task != 0)
			{
				task_close(file->task);
				file->task = 0;
			}
		}
		task->draft->task = 0;
		if (task->draft->flags & k_draft_of_library)
			messages_draft_free(task->draft);
		task->draft = 0;
	}
}

// Starts a request of message_task_new_carrier: first the storing of the last file if the message has any, else the request itself. Returns an
// error if that cannot be started; the task has to be closed then.
// @retail 0x3a90cb
HRESULT c_client::message_task_send(s_message_task *task)
{
	HRESULT result;
	s_draft *draft = task->draft;
	if (draft != 0 && draft->upload_count > 0)
	{
		s_message_file *file = &draft->uploads[draft->upload_count - 1];
		s_named_file *info;
		START_UPLOAD(result, task->user, draft, file, info, 0, task->event);
		if (SUCCEEDED(result))
			task->state = k_task_uploading;
	}
	else
	{
		byte *body = task->post.data + task->post.info_size;
		byte *reply = body + task->post.body_size;
		result = web_request_init(task->post.service, task->post.method, task->post.url, reply, task->post.reply_size, 0, 0, body,
			task->post.body_size, k_request_timeout, task->event, &task->request, 0, 0);
		if (SUCCEEDED(result))
		{
			task->request_open = 1;
			task->state = k_task_sent;
		}
	}
	return result;
}

// Returns the part of a task that belongs to its maker, in front of the request.
// @retail 0x3a91fc
s_request_info *c_client::message_task_get_info(s_message_task *task)
{
	return (s_request_info *)task->post.data;
}

// Returns the place of the user who has begun a task. It is also called with a message to send, and gives the flags of that: s_draft.flags
// is at the same place, and the linker has joined the two functions, which had the same code.
// @retail 0x3a9208
long c_client::message_task_get_user(s_message_task *task)
{
	return task->user;
}

// Gives the reply of the server. Returns an error if there is none or if the web server reports one.
// @retail 0x3a9212
HRESULT c_client::message_task_get_reply(s_message_task *task, dword **data, dword *size)
{
	dword status;
	HRESULT result = web_request_get_results(&task->request, (byte **)data, size, 0, 0, &status, 0);
	if (SUCCEEDED(result) && (*data == 0 || status != k_http_ok))
		result = k_online_bad_reply;
	return result;
}

// Frees a task: gives up the upload that runs, lets go of the message, closes the web request. What the request has brought is gone
// then, too.
// @retail 0x3a936e
void c_client::message_task_close(s_message_task *task)
{
	release_draft(task);
	if (task->request_open)
	{
		web_request_shut_down(&task->request);
		task->request_open = 0;
	}
	if (task->internal != 0)
		heap_free(task);
	else
		memory_free(task, k_message_task_tag);
}

// Waits for the answer to a deletion. Returns 0 while it waits, then k_online_done or an error at each call: k_online_bad_reply if the answer is
// missing or wrong, or what the server says. After an error the list is read again, because the message is gone here.
// @retail 0x3a9407
HRESULT c_client::messages_delete_step(s_message_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case k_task_sent:
		result = task_continue(&task->request);
		if (result == 0)
			break;
		if (SUCCEEDED(result))
		{
			dword *data;
			dword size;
			qword received, total;
			dword status;
			result = web_request_get_results(&task->request, (byte **)&data, &size, &received, &total, &status, 0);
			if (SUCCEEDED(result))
			{
				if (data != 0 && status == k_http_ok && size >= k_message_head + sizeof(HRESULT) && *data == k_reply_deleted)
				{
					result = data[k_reply_result_at];
					if (SUCCEEDED(result))
						result = k_online_done;
				}
				else
					result = k_online_bad_reply;
			}
		}
		task->request.result = result;
		task->state = k_task_finished;
		if (FAILED(result))
			players[task->user].flags |= k_player_read_messages;
		break;
	case k_task_finished:
		result = task->request.result;
		break;
	}
	return result;
}

// Stores the files of a message one after the other, the last one first, then sends the request and checks the reply. The requests to other
// services go through here, too, but of their reply it only checks that there is one with the status k_http_ok; the caller, message_request_step,
// reads it.
// Returns 0 while it works, then the same result at each call: k_online_done, k_messages_not_to_all if a receiver got an error,
// k_online_bad_reply if the answer is missing or wrong (a result of 0 for a receiver is wrong, too), or the error of an upload, of the request
// or of the server. At the end the task lets go of the message.
// @retail 0x3a94b5
HRESULT c_client::messages_send_step(s_message_task *task)
{
	HRESULT result;
	dword size;
	s_send_reply *data;
	dword status;
	qword total, received;
	switch (task->state)
	{
	case k_task_sent:        // the files are stored, and the request is under way
		result = task_continue(&task->request);
		if (result == 0)
			goto done;
		if (FAILED(result))
			goto finished;
		result = web_request_get_results(&task->request, (byte **)&data, &size, &received, &total, &status, 0);
		if (FAILED(result))
			goto finished;
		if (data != 0 && status == k_http_ok)
		{
			if (task->run != &c_client::messages_send_step)   // a request to another service
				goto finished;
			// the result of the server, then one for each receiver
			if (size >= k_send_reply_head && data->type == k_reply_message_sent && size >= data->count * k_send_reply_entry + k_send_reply_head)
			{
				result = data->result;
				if (FAILED(result))
					goto finished;
				if (data->count >= 1)
				{
					word failed = 0;
					for (word i = 0; i < data->count; i++)
					{
						if (data->users[i].result & 0x80000000)   // an error
							failed++;
						else if (data->users[i].result == 0)
							goto bad;
					}
					if (failed > 0)
						result = k_messages_not_to_all;
					else
						result = k_online_done;
					goto finished;
				}
			}
		}
bad:
		result = k_online_bad_reply;
		goto finished;
	case k_task_uploading:   // the last of `uploads` is being stored; when it is there, comes the one in front of it or the request
		{
			s_message_file *file;
			file = &task->draft->uploads[task->draft->upload_count - 1];
			result = task_continue(file->task);
			if (result != 0)
			{
				qword progress_total;        // what the upload counts as in task->total_size and draft->uploaded
				s_message_attribute *attribute;
				s_named_file *info;
				attribute = &task->draft->attributes.items[file->attribute].attribute;
				info = (s_named_file *)(task->draft->data + attribute->offset);
				if (info->size == 0)
				{
					// A folder: its size is known only now and goes into the request, which has a copy of the attributes. It is the total
					// of the progress, which counts the packed folder twice: once for writing it and once for sending it. As in the
					// original the place for the size of a folder is computed as in a request of messages_send, though the requests of
					// message_requests.cpp are built differently: there the size goes to a wrong place, and the receiver gets a folder of
					// size 0, which counts as damaged (the game sends no folders)
					s_send_request *body;
					if (task->run != &c_client::messages_send_step)
						body = (s_send_request *)(task->post.data + task->post.info_size);
					else
						body = (s_send_request *)task->data;
					s_attributes *attributes = (s_attributes *)&body->users[body->user_count];
					info = (s_named_file *)((byte *)&attributes->items[attributes->count] + attribute->offset);
					progress_total = 0;
					storage_get_progress(file->task, 0, 0, &progress_total);
					info->size = (dword)progress_total;
					task->total_size += progress_total;
				}
				else
					progress_total = info->size;
				task_close(file->task);
				file->task = 0;
				if (FAILED(result))
					goto finished;

				// the file is stored
				task->draft->uploaded += progress_total;
				task->draft->upload_count--;
				if (task->draft->upload_count > 0)   // the next file
				{
					file--;
					START_UPLOAD(result, task->user, task->draft, file, info, 1 << k_storage_from_own_heap, task->event);
					if (FAILED(result))
						goto finished;
					goto running;
				}
				{
					// all files are stored: the request itself, for the message service or, from s_post, for another one
					long service, method;
					const char *url;
					byte *body;
					body = task->data;
					dword body_size, reply_size;
					byte *reply;
					if (task->run == &c_client::messages_send_step)
					{
						s_send_request *send = (s_send_request *)body;
						service = k_service_messages;
						method = k_message_method_send;
						url = k_message_path;
						body_size = send->attributes_size + send->user_count * sizeof(qword) + k_send_request_head;
						reply = body + body_size;
						reply_size = send->user_count * k_send_reply_entry + k_send_reply_head + k_answer_room;
					}
					else
					{
						s_post *post = (s_post *)body;
						service = post->service;
						method = post->method;
						url = post->url;
						body = post->data + post->info_size;
						body_size = post->body_size;
						reply_size = post->reply_size;
						reply = body + body_size;
					}
					result = web_request_init(service, method, url, reply, reply_size, 0, 0, body, body_size, k_request_timeout, task->event,
						&task->request, 0, 0);
					if (FAILED(result))
					{
finished:                                                      // the end in all cases, well or not
						release_draft(task);
						task->request.result = result;
						task->state = k_task_finished;
						return result;
					}
					else
					{
						task->request_open = 1;
						task->state = k_task_sent;
running:
						result = 0;
					}
				}
			}
			break;
		}
	case k_task_finished:
		result = task->request.result;
		break;
	}
done:
	return result;
}

// Always returns 0. It is called before a message is sent, with the name of the public function and the receivers; for one who is given by name
// both `count` and `users` are 0.
// @retail 0x3a987c
HRESULT c_client::messages_check_nothing(const char *name, long user, s_draft *draft, dword count, const s_user_id *users)
{
	return 0;
}

// Notes the new place at the console of the user whose task this is. `old_user` is not used.
// @retail 0x3a9d57
void c_client::message_task_set_user(s_message_task *task, long old_user, long user)
{
	task->user = user;
}

// Does the same as message_task_close, for the requests to other services (message_requests.cpp).
// @retail 0x3a9e2f
void c_client::message_task_close_carrier(s_message_task *task)
{
	message_task_close(task);
}

// Stores the files of a message and sends its request to another service (message_requests.cpp). Returns 0 while it works, then k_online_done or
// an error. It is messages_send_step that does this; as task->run is another function here, it only checks that a reply has come with the
// status k_http_ok, and the caller has to look at the content.
// @retail 0x3a9e34
HRESULT c_client::message_task_step_carrier(s_message_task *task)
{
	return messages_send_step(task);
}
