// Online library: the teams of the users as they go along with other requests, such as those for files of a team or the registration for
// a round. What the server has said is kept in s_player.team until something changes. Begin with teams_pack_or_ask: it packs what is known
// (teams_pack_info), or makes the task that asks for the rest and then completes the request that waits (teams_ask_step). The requests
// of the title about teams stand in teams_requests.cpp, their results in teams_results.cpp.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

#pragma pack(push, 4)
// how the teams stand in a request: this, then an entry for each user
struct s_info_header { word type; word size; word count; };   // type: always 1; size: bytes from `count` on; count: users
CHECK_SIZE(s_info_header, 0x6);
struct s_info_entry { qword id; word count; word size; };     // of the user; `count` ids of teams and `size` bytes of data follow
CHECK_SIZE(s_info_entry, 0xc);
#pragma pack(pop)

#pragma pack(push, 1)
struct s_teams_answer             // the teams of a user, as the server gives them for this purpose
{
	dword type;                   // 0x0: k_teams_for_request_reply
	dword size;                   // 0x4
	dword user;                   // 0x8
	byte unknown_0c[0x20 - 0xc];
	HRESULT result;               // 0x20
	byte unknown_24[8];
	word count;                   // 0x2c
	word data_size;               // 0x2e; then the ids of the teams and the data
};
CHECK_SIZE(s_teams_answer, 0x30);
#pragma pack(pop)

#define k_tag_teams_task 0xa5
#define k_method_teams_for_request 4       // see online_teams_request_method
#define k_most_teams 8                     // of a user
#define k_most_data 8                      // bytes that are taken from an answer

// Closes the request of the task, so that the next one can be made.
__forceinline void close_request(c_client *client, s_teams_task *task)
{
	client->web_request_shut_down(&task->request);
	memset(&task->request, 0, sizeof(task->request));
	task->request_open = 0;
}

// True if place `i` is in the mask and a user is on there who is the owner of the account: a guest has no teams.
__forceinline long can_have_teams(c_client *client, dword mask, dword i)
{
	return client->online_users[i].id != 0 && !(client->online_users[i].flags & k_guest_number) && (mask & (1 << i));
}

// Marks what is known about the teams of a user as old, so that it is asked for again.
// @retail 0x3ae996
void c_client::teams_forget_info(long user)
{
	if (players[user].team != 0)
		players[user].team->valid = 0;
}

// Packs the teams of the users in the mask (a bit for each place) for a request; guests, empty places and users without a team are left out.
// *size is the room in bytes and becomes the size that is needed. k_online_teams_unknown if the teams of a user are not known: the user
// counts with the most that one can need then. k_online_wrong_size if the room is too small. E_OUTOFMEMORY, and *size is as before then.
// @retail 0x3ae9ae
HRESULT c_client::teams_pack_info(dword mask, byte *buffer, dword *size)
{
	HRESULT result = 0;
	byte *cursor = buffer;
	dword total;
	s_info_header *header;
	team_title.get(title_id);
	total = sizeof(s_info_header);
	if (*size < total)
		result = k_online_wrong_size;
	else
	{
		header = (s_info_header *)cursor;
		header->count = 0;
		header->type = 1;
		header->size = sizeof(header->count);
		cursor += sizeof(s_info_header);
	}
	for (dword i = 0; i < k_most_users; i++)
	{
		if (can_have_teams(this, mask, i))
		{
			s_team_info *info = players[i].team;
			if (info == 0)
			{
				s_team_info *fresh = (s_team_info *)memory_allocate_cleared(sizeof(s_team_info), k_team_tag);
				if (fresh == 0)
					return E_OUTOFMEMORY;
				players[i].team = fresh;
				total += k_teams_of_one_size;
				result = *size < total ? k_online_wrong_size : k_online_teams_unknown;
			}
			else if (info->valid)
			{
				if (info->count > 0)
				{
					word length = info->count * sizeof(qword) + info->size + sizeof(s_info_entry);
					total += length;
					if (total > *size)
						result = k_online_wrong_size;
					else
					{
						header->size += length;
						header->count++;
						((s_info_entry *)cursor)->id = online_users[i].id;
						((s_info_entry *)cursor)->count = info->count;
						((s_info_entry *)cursor)->size = info->size;
						cursor += sizeof(s_info_entry);
						memcpy(cursor, info->teams, info->count * sizeof(qword));
						cursor += info->count * sizeof(qword);
						memcpy(cursor, info->data, info->size);
						cursor += info->size;
					}
				}
			}
			else
			{
				total += k_teams_of_one_size;
				result = *size < total ? k_online_wrong_size : k_online_teams_unknown;
			}
		}
	}
	*size = total;
	return result;
}

// Hears of each new message for a user: after one that recruits for a team, what is known about the user's teams is old.
// @retail 0x3aeb54
void c_client::teams_message_arrived(long user, s_message *message)
{
	if (message->type == k_message_team_recruit)
		teams_forget_info(user);
}

// Clean-up: ends the task that asks for the teams, and frees it.
// @retail 0x3aeb6a
void c_client::teams_ask_close(s_teams_task *task)
{
	if (task->request_open)
	{
		close_request(this, task);
	}
	memory_free(task, k_tag_teams_task);
}

// Run: asks for the teams of one user after the other. Then it adds them to the request that waits for them, if there is one, and writes the
// head of that request again for the new length; as in the original nobody hears of it if the head does not fit into the buffer any more.
// 0 while a request runs, k_online_done at the end. k_online_bad_reply if an answer cannot be used, k_online_unexpected if the head of the
// waiting request has no path, else the error of the server, of the request or of teams_pack_info.
// @retail 0x3af833
HRESULT c_client::teams_ask_step(s_teams_task *task)
{
	HRESULT result;
	dword size;
	byte *data;
	dword status;

	// the answer for one user
	if (task->request_open)
	{
		result = task_continue(&task->request);
		if (result == 0 || FAILED(result))
			return result;
		result = web_request_get_results(&task->request, &data, &size, 0, 0, &status, 0);
		if (FAILED(result))
			return result;
		s_teams_answer *reply = (s_teams_answer *)data;
		if (data == 0 || status != k_http_ok || size < sizeof(s_teams_answer))
			return k_online_bad_reply;
		size -= sizeof(s_teams_answer);
		if (reply->type != k_teams_for_request_reply || reply->user > 4)     // 4 is one too many, as in the original
			return k_online_bad_reply;
		result = reply->result;
		if (FAILED(result))
			return result;
		if (reply->count > k_most_teams || reply->count * sizeof(qword) > size)
			return k_online_bad_reply;
		size -= reply->count * sizeof(qword);
		if (reply->data_size > k_most_data || reply->data_size > size)
			return k_online_bad_reply;
		size -= reply->data_size;
		data += sizeof(s_teams_answer);
		s_team_info *info = players[reply->user].team;
		info->count = reply->count;
		memcpy(info->teams, data, reply->count * sizeof(qword));
		data += reply->count * sizeof(qword);
		info->size = reply->data_size;
		memcpy(info->data, data, reply->data_size);
		data += reply->data_size;
		info->valid = 1;
		close_request(this, task);
	}

	// the request for the next user whose teams are not known
	for (dword i = 0; i < k_most_users; i++)
	{
		if (can_have_teams(this, task->mask, i) && !players[i].team->valid)
		{
			task->body.type = k_teams_for_request;
			task->body.size = sizeof(task->body.id) + sizeof(task->body.title_id);
			task->body.user = i;
			network_poll_logon(task->body.online_id, 0);
			task->body.id = online_users[i].id;
			task->body.title_id = team_title.get(title_id);
			result = web_request_init(k_service_teams, k_method_teams_for_request, "/xpnfront/xteams.srf", task->reply, sizeof(task->reply), 0, 0, (const byte *)&task->body, sizeof(task->body), k_request_timeout, task->event, &task->request, 0, 0);
			if (FAILED(result))
				return result;
			task->request_open = 1;
			return 0;
		}
	}

	// all are known: the request that waits for them
	s_request *target = task->target;
	if (target == 0)
		return k_online_done;
	else
	{
		// The body of the request is still in the caller's memory: transfer.data. It must have room for the teams.
		char url[0x100];
		dword size = k_teams_of_all_size;
		dword body_size = target->transfer.size;
		byte *body = (byte *)target->transfer.data;
		result = teams_pack_info(task->mask, body + body_size, &size);
		if (FAILED(result))
			return result;
		body_size += size;
		target->transfer.size = body_size;
		target->size = body_size;
		target->data.size = target->buffer_size;
		// takes the path from the first line of the old head: what stands between the first two spaces
		char *to = url;
		const char *from = (const char *)target->buffer;
		while (*from != ' ')
		{
			if (*from == 0 || *from == '\n' || *from == '\r')
			{
				result = k_online_unexpected;
				goto done;
			}
			from++;
		}
		from++;
		while (*from != ' ')
		{
			if (*from == 0 || *from == '\n' || *from == '\r')
			{
				result = k_online_unexpected;
				goto done;
			}
			*to = *from;
			from++;
			to++;
		}
		*to = 0;
		web_request_print_post(target->address.service, url, target->address.address, (char *)target->buffer, &target->data.size, 0, 0, target->size, target->flags);
	}
	result = k_online_done;
done:
	return result;
}

// Makes the task that asks for the teams of the users in the mask; it does nothing before its first step. `target` is the request that
// waits for the teams: they go behind its body, which must have the room. With 0 the teams are only noted, and teams_pack_info finds them
// afterwards. The parameters without a name are the place for the teams and its size, which are not used. The caller must have called
// teams_pack_info before, which makes the memory for what is known. E_OUTOFMEMORY; `*out` is not touched then.
// @retail 0x3afcc9
HRESULT c_client::teams_ask_start(dword mask, void *event, s_request *target, byte *, dword, s_teams_task **out)
{
	HRESULT result = 0;
	s_teams_task *task = (s_teams_task *)memory_allocate(sizeof(s_teams_task), k_tag_teams_task);
	if (task == 0)
		result = E_OUTOFMEMORY;
	else
	{
		task_init(task);
		task->event = event;
		task->mask = mask;
		task->run = &c_client::teams_ask_step;
		task->cleanup = &c_client::teams_ask_close;
		memset(&task->request, 0, sizeof(task->request));
		task->target = target;
		task->request_open = 0;
		*out = task;
	}
	return result;
}

// Packs the teams of the users for a request, or makes the task that asks for them first. In that case *size becomes 0 and *task is set:
// `target` has to wait for it. If there is no memory for the task *size is 0, too, but *task is not touched, as it is not when nothing has
// to be asked for. The errors are those of teams_pack_info and teams_ask_start.
// @retail 0x3afd37
HRESULT c_client::teams_pack_or_ask(dword mask, void *event, s_request *target, byte *out, dword *size, s_teams_task **task)
{
	dword capacity = *size;
	HRESULT result = teams_pack_info(mask, out, size);
	if (FAILED(result) && result == k_online_teams_unknown)
	{
		*size = 0;
		result = teams_ask_start(mask, event, target, out, capacity, task);
	}
	return result;
}
