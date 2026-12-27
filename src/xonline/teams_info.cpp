// Online library: the teams of the users as they go along with other requests, such as those for files of a team or the registration for
// a round. What the server has said is kept in s_player.team until something changes. Begin with teams_pack_or_ask: it packs what is known
// (teams_pack_info), or makes the task that asks for the rest and then completes the request that waits (teams_ask_step). The requests
// of the title about teams stand in teams_requests.cpp, their results in teams_results.cpp.
// @flags /O1 /Oi
#include "xonline_lib.h"

#pragma pack(push, 4)
// how the teams stand in a request: this, then an entry for each user
struct s_info_header { word type; word size; word count; };   // type: always 1; size: bytes from `count` on; count: users
struct s_info_entry { qword id; word count; word size; };     // of the user; `count` numbers of teams and `size` bytes of data follow
#pragma pack(pop)

#pragma pack(push, 1)
struct s_teams_answer             // the teams of a user, as the server gives them for this purpose
{
	dword type;                   // 0x0: TEAMS_FOR_REQUEST_REPLY
	dword size;                   // 0x4
	dword user;                   // 0x8
	byte unknown_0c[0x20 - 0xc];
	HRESULT result;               // 0x20
	byte unknown_24[8];
	word count;                   // 0x2c
	word data_size;               // 0x2e; then the numbers of the teams and the data
};
#pragma pack(pop)

#define TAG_TEAMS_TASK 0xa5
#define METHOD_TEAMS_FOR_REQUEST 4       // see online_teams_request_method
#define MOST_TEAMS 8                     // of a user
#define MOST_DATA 8                      // bytes that are taken from an answer

// Marks what is known about the teams of a user as old, so that it is asked for again.
// @retail 0x3ae996
void c_client::teams_forget_info(long user)
{
	if (players[user].team != 0)
		players[user].team->valid = 0;
}

// Packs the teams of the users in the mask (a bit for each place) for a request; guests and empty places are left out. *size is the room in
// bytes and becomes the size that is needed. ONLINE_TEAMS_UNKNOWN if those of a user are not known: then he counts with the most he
// can need. ONLINE_WRONG_SIZE if the room is too small, E_OUTOFMEMORY.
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
		result = ONLINE_WRONG_SIZE;
	else
	{
		header = (s_info_header *)cursor;
		header->count = 0;
		header->type = 1;
		header->size = sizeof(header->count);
		cursor += sizeof(s_info_header);
	}
	for (dword i = 0; i < 4; i++)
	{
		if (online_users[i].id != 0 && !(online_users[i].flags & GUEST_NUMBER) && (mask & (1 << i)))
		{
			s_team_info *info = players[i].team;
			if (info == 0)
			{
				s_team_info *fresh = (s_team_info *)memory_allocate_cleared(sizeof(s_team_info), TEAM_TAG);
				if (fresh == 0)
					return E_OUTOFMEMORY;
				players[i].team = fresh;
				total += TEAMS_OF_ONE_SIZE;
				result = *size < total ? ONLINE_WRONG_SIZE : ONLINE_TEAMS_UNKNOWN;
			}
			else if (info->valid)
			{
				if (info->count > 0)
				{
					word length = info->count * sizeof(qword) + info->size + sizeof(s_info_entry);
					total += length;
					if (total > *size)
						result = ONLINE_WRONG_SIZE;
					else
					{
						header->size += length;
						header->count++;
						((s_info_entry *)cursor)->id = online_users[i].id;
						((s_info_entry *)cursor)->count = info->count;
						((s_info_entry *)cursor)->size = info->size;
						cursor += sizeof(s_info_entry);
						memcpy(cursor, info->teams, info->count * 8);
						cursor += info->count * 8;
						memcpy(cursor, info->data, info->size);
						cursor += info->size;
					}
				}
			}
			else
			{
				total += TEAMS_OF_ONE_SIZE;
				result = *size < total ? ONLINE_WRONG_SIZE : ONLINE_TEAMS_UNKNOWN;
			}
		}
	}
	*size = total;
	return result;
}

// A recruiting message for a user has come: what is known about his teams is old.
// @retail 0x3aeb54
void c_client::teams_message_arrived(long user, s_message *message)
{
	if (message->type == MESSAGE_TEAM_RECRUIT)
		teams_forget_info(user);
}

// Clean-up: ends the task that asks for the teams, and frees it.
// @retail 0x3aeb6a
void c_client::teams_ask_close(s_teams_task *task)
{
	if (task->request_open)
	{
		web_request_shut_down(&task->request);
		memset(&task->request, 0, sizeof(task->request));
		task->request_open = 0;
	}
	memory_free(task, TAG_TEAMS_TASK);
}

// Run: asks for the teams of one user after the other. Then it adds them to the request that waits for them, if there is one, and writes the
// head of that request again for the new length. ONLINE_DONE at the end. ONLINE_BAD_REPLY if an answer cannot be used, ONLINE_UNEXPECTED if
// the head of the waiting request has no path, else the error of the server or of the request.
// @retail 0x3af833
HRESULT c_client::teams_ask_step(s_teams_task *task)
{
	HRESULT result;
	dword size;
	byte *data;
	dword status;
	if (task->request_open)
	{
		result = task_continue(&task->request);
		if (result == 0 || FAILED(result))
			return result;
		result = web_request_get_results(&task->request, &data, &size, 0, 0, &status, 0);
		if (FAILED(result))
			return result;
		s_teams_answer *reply = (s_teams_answer *)data;
		if (data == 0 || status != HTTP_OK || size < sizeof(s_teams_answer))
			return ONLINE_BAD_REPLY;
		size -= sizeof(s_teams_answer);
		if (reply->type != TEAMS_FOR_REQUEST_REPLY || reply->user > 4)     // 4 is one too many, as in the original
			return ONLINE_BAD_REPLY;
		result = reply->result;
		if (FAILED(result))
			return result;
		if (reply->count > MOST_TEAMS || reply->count * 8u > size)
			return ONLINE_BAD_REPLY;
		size -= reply->count * 8;
		if (reply->data_size > MOST_DATA || reply->data_size > size)
			return ONLINE_BAD_REPLY;
		size -= reply->data_size;
		data += sizeof(s_teams_answer);
		s_team_info *info = players[reply->user].team;
		info->count = reply->count;
		memcpy(info->teams, data, reply->count * 8);
		data += reply->count * 8;
		info->size = reply->data_size;
		memcpy(info->data, data, reply->data_size);
		data += reply->data_size;
		info->valid = 1;
		web_request_shut_down(&task->request);
		memset(&task->request, 0, sizeof(task->request));
		task->request_open = 0;
	}
	for (dword i = 0; i < 4; i++)
	{
		if (online_users[i].id != 0 && !(online_users[i].flags & GUEST_NUMBER) && (task->mask & (1 << i)) && !players[i].team->valid)
		{
			task->body.type = TEAMS_FOR_REQUEST;
			task->body.size = sizeof(task->body.id) + sizeof(task->body.title_id);
			task->body.user = i;
			network_poll_logon(task->body.online_id, 0);
			task->body.id = online_users[i].id;
			task->body.title_id = team_title.get(title_id);
			result = web_request_init(SERVICE_TEAMS, METHOD_TEAMS_FOR_REQUEST, "/xpnfront/xteams.srf", task->reply, sizeof(task->reply), 0, 0, (const byte *)&task->body, sizeof(task->body), REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
			if (FAILED(result))
				return result;
			task->request_open = 1;
			return 0;
		}
	}
	s_request *target = task->target;
	if (target == 0)
		return ONLINE_DONE;
	else
	{
		// The body of the request is still in the caller's memory: transfer.data. It must have room for the teams.
		char url[0x100];
		dword size = TEAMS_OF_ALL_SIZE;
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
				result = ONLINE_UNEXPECTED;
				goto done;
			}
			from++;
		}
		from++;
		while (*from != ' ')
		{
			if (*from == 0 || *from == '\n' || *from == '\r')
			{
				result = ONLINE_UNEXPECTED;
				goto done;
			}
			*to = *from;
			from++;
			to++;
		}
		*to = 0;
		web_request_print_post(target->address.service, url, target->address.address, (char *)target->buffer, &target->data.size, 0, 0, target->size, target->flags);
	}
	result = ONLINE_DONE;
done:
	return result;
}

// Makes the task that asks for the teams of the users in the mask; it does nothing before its first step. `target` is the request that
// waits for the teams, or 0. The caller must have called teams_pack_info before, which makes the memory for what is known. E_OUTOFMEMORY.
// @retail 0x3afcc9
HRESULT c_client::teams_ask_start(dword mask, void *event, s_request *target, byte *, dword, s_teams_task **out)
{
	HRESULT result = 0;
	s_teams_task *task = (s_teams_task *)memory_allocate(sizeof(s_teams_task), TAG_TEAMS_TASK);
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
// `target` has to wait for it. *task is not touched otherwise. The errors are those of teams_pack_info and teams_ask_start.
// @retail 0x3afd37
HRESULT c_client::teams_pack_or_ask(dword mask, void *event, s_request *target, byte *out, dword *size, s_teams_task **task)
{
	dword capacity = *size;
	HRESULT result = teams_pack_info(mask, out, size);
	if (FAILED(result) && result == ONLINE_TEAMS_UNKNOWN)
	{
		*size = 0;
		result = teams_ask_start(mask, event, target, out, capacity, task);
	}
	return result;
}
