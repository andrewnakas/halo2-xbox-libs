// Online library: the tasks behind all requests that have to do with messages: making and freeing them, storing the files, sending, the
// answer. A task that carries a message (task->draft) goes through k_task_uploading, once for each file, then k_task_sent, then
// k_task_finished; one without files begins with k_task_sent.
//   message_task_send    starts a task of message_requests.cpp; messages_send (message_server.cpp) starts its own
//   messages_send_step   the run of both
//   message_task_close   the end
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "message_small.cpp"
#include "layout_checks.h"

#pragma pack(push, 1)
struct s_send_reply
{
	dword type;
	byte unknown_04[0x20 - 4];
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

// Starts a request of message_task_new_carrier: first the storing of the last file if the message has any, else the request itself. An
// error if that cannot be started; the task has to be closed then.
// @retail 0x3a90cb
HRESULT c_client::message_task_send(s_message_task *task)
{
	HRESULT result;
	s_draft *draft = task->draft;
	if (draft != 0 && draft->upload_count > 0)
	{
		wchar name[0x100];
		qword time;
		s_message_file *file = &draft->uploads[draft->upload_count - 1];
		s_named_file *info = (s_named_file *)(draft->data + draft->attributes.items[file->attribute].attribute.offset);
		MultiByteToWideChar(0, 0, info->name, -1, name, 0x100);
		online_message_file_end(draft->minutes, (int64 *)&time);
		if (info->size == 0)
			result = storage_upload_folder_start(k_file_of_message, task->user, name, time, file->path, 0, task->event, &file->task);
		else
			result = storage_upload_memory_start(k_file_of_message, task->user, name, time, file->data, info->size, 0, task->event, &file->task);
		if (SUCCEEDED(result))
			task->state = k_task_uploading;
	}
	else
	{
		byte *body = task->post.data + task->post.info_size;
		byte *reply = body + task->post.body_size;
		result = web_request_init(task->post.service, task->post.method, task->post.url, reply, task->post.reply_size, 0, 0, body, task->post.body_size, k_request_timeout, task->event, &task->request, 0, 0);
		if (SUCCEEDED(result))
		{
			task->request_open = 1;
			task->state = k_task_sent;
		}
	}
	return result;
}

// The part of a task that belongs to its maker, in front of the request.
// @retail 0x3a91fc
s_request_info *c_client::message_task_get_info(s_message_task *task)
{
	return (s_request_info *)task->post.data;
}

// The place of the user who has begun a task. It is also called with a message to send, and gives the flags of that: s_draft.flags stands at
// the same place, and the linker has joined the two functions, which had the same code.
// @retail 0x3a9208
long c_client::message_task_get_user(s_message_task *task)
{
	return task->user;
}

// The reply of the server; an error if there is none or if the web server reports one.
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
		memory_free(task, k_tag_message_task);
}

// Waits for the answer to a deletion. 0 while it waits, then k_online_done or an error at each call: k_online_bad_reply if the answer is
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

// Stores the files of a message one after the other, the last one first, then sends the request and checks the reply. Also the run of
// the requests that carry a message to another service, but their reply is left to the caller (message_request_step).
// 0 while it works, then the same result at each call: k_online_done, k_messages_not_to_all, k_online_bad_reply if the
// answer is missing or wrong (a result of 0 for a receiver is wrong, too), or the error of an upload, of the request or of the server.
// At the end the task lets go of the message.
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
	case k_task_sent:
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
	case k_task_uploading:
		{
			s_message_file *file = &task->draft->uploads[task->draft->upload_count - 1];
			result = task_continue(file->task);
			if (result != 0)
			{
				qword uploaded;
				s_message_attribute *attribute = &task->draft->attributes.items[file->attribute].attribute;
				s_named_file *info = (s_named_file *)(task->draft->data + attribute->offset);
				if (info->size == 0)
				{
					// A folder: its size is known only now and goes into the request, which has a copy of the attributes. The place is
					// computed as for a request of messages_send in both cases; in the requests to other services, which are built
					// differently, it is the wrong one: a mistake of the original
					s_send_request *body;
					if (task->run != &c_client::messages_send_step)
						body = (s_send_request *)(task->post.data + task->post.info_size);
					else
						body = (s_send_request *)task->data;
					s_attributes *attributes = (s_attributes *)&body->users[body->user_count];
					info = (s_named_file *)((byte *)&attributes->items[attributes->count] + attribute->offset);
					uploaded = 0;
					storage_get_progress(file->task, 0, 0, &uploaded);
					info->size = (dword)uploaded;
					task->total_size += uploaded;
				}
				else
					uploaded = info->size;
				task_close(file->task);
				file->task = 0;
				if (FAILED(result))
					goto finished;
				task->draft->uploaded += uploaded;
				task->draft->upload_count--;
				if (task->draft->upload_count > 0)   // the next file
				{
					qword time;
					wchar name[0x100];
					file--;
					info = (s_named_file *)(task->draft->data + task->draft->attributes.items[file->attribute].attribute.offset);
					MultiByteToWideChar(0, 0, info->name, -1, name, 0x100);
					online_message_file_end(task->draft->minutes, (int64 *)&time);
					if (info->size == 0)
						result = storage_upload_folder_start(k_file_of_message, task->user, name, time, file->path, 1 << k_storage_from_own_heap, task->event, &file->task);
					else
						result = storage_upload_memory_start(k_file_of_message, task->user, name, time, file->data, info->size, 1 << k_storage_from_own_heap, task->event, &file->task);
					if (FAILED(result))
						goto finished;
					goto running;
				}
				{
					// all files are stored: the request itself, for the message service or, from s_post, for another one
					long service, method;
					const char *url;
					byte *body = task->data;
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
					result = web_request_init(service, method, url, reply, reply_size, 0, 0, body, body_size, k_request_timeout, task->event, &task->request, 0, 0);
					if (FAILED(result))
					{
finished:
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

// Always 0. It is called before a message is sent, with the name of the public function and the receivers.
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

// The same as message_task_close, for requests that carry a message.
// @retail 0x3a9e2f
void c_client::message_task_close_carrier(s_message_task *task)
{
	message_task_close(task);
}

// The same as messages_send_step, for requests that carry a message. As task->run is another function then, that one does not look into
// the reply.
// @retail 0x3a9e34
HRESULT c_client::message_task_step_carrier(s_message_task *task)
{
	return messages_send_step(task);
}
