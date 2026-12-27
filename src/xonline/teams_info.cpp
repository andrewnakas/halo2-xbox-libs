// Online library: teams: what is known about the teams of the users, asking for it, and adding it to other requests.
// @flags /O1 /Oi
#include "xonline_lib.h"

#pragma pack(push, 4)
struct s_info_header { word type; word size; word count; };
struct s_info_entry { qword id; word count; word size; };
#pragma pack(pop)

#pragma pack(push, 1)
struct s_teams_answer             // the teams of a user
{
	dword type;                   // 0x0
	dword size;                   // 0x4
	dword user;                   // 0x8
	byte unknown_0c[0x20 - 0xc];
	HRESULT result;               // 0x20
	byte unknown_24[8];
	word count;                   // 0x2c
	word data_size;               // 0x2e; then the numbers of the teams and the data
};
#pragma pack(pop)

// Marks what is known about the teams of a user as old.
// @retail 0x3ae996
void c_client::teams_forget_info(long user)
{
	if (players[user].team != 0)
		players[user].team->valid = 0;
}

// Packs the teams of the users in the mask for a request. If those of a user are not known, the result says so and the size is
// an upper limit.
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
		header->size = 2;
		cursor += sizeof(s_info_header);
	}
	for (dword i = 0; i < 4; i++)
	{
		if (online_users[i].id != 0 && !(online_users[i].flags & 3) && (mask & (1 << i)))
		{
			s_team_info *info = players[i].team;
			if (info == 0)
			{
				s_team_info *fresh = (s_team_info *)memory_allocate_cleared(sizeof(s_team_info), 0x80a6);
				if (fresh == 0)
					return E_OUTOFMEMORY;
				players[i].team = fresh;
				total += 0x54;
				result = *size < total ? ONLINE_WRONG_SIZE : ONLINE_TEAMS_UNKNOWN;
			}
			else if (info->valid)
			{
				if (info->count > 0)
				{
					word length = info->count * 8 + info->size + 12;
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
				total += 0x54;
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

// Ends the task that asks for the teams, and frees it.
// @retail 0x3aeb6a
void c_client::teams_ask_close(s_teams_task *task)
{
	if (task->request_open)
	{
		web_request_shut_down(&task->request);
		memset(&task->request, 0, sizeof(task->request));
		task->request_open = 0;
	}
	memory_free(task, 0xa5);
}

// Asks for the teams of one user after the other. Then it adds them to the request that waits for them, and writes the head of
// that request again for the new length.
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
		if (data == 0 || status != 200 || size < sizeof(s_teams_answer))
			return ONLINE_BAD_REPLY;
		size -= sizeof(s_teams_answer);
		if (reply->type != TEAMS_FOR_REQUEST_REPLY || reply->user > 4)
			return ONLINE_BAD_REPLY;
		result = reply->result;
		if (FAILED(result))
			return result;
		if (reply->count > 8 || reply->count * 8u > size)
			return ONLINE_BAD_REPLY;
		size -= reply->count * 8;
		if (reply->data_size > 8 || reply->data_size > size)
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
		if (online_users[i].id != 0 && !(online_users[i].flags & 3) && (task->mask & (1 << i)) && !players[i].team->valid)
		{
			task->body.type = TEAMS_FOR_REQUEST;
			task->body.size = 0xc;
			task->body.user = i;
			network_poll_logon(task->body.online_id, 0);
			task->body.id = online_users[i].id;
			task->body.title_id = team_title.get(title_id);
			result = web_request_init(0x13, 4, "/xpnfront/xteams.srf", task->reply, sizeof(task->reply), 0, 0, (const byte *)&task->body, sizeof(task->body), 30000, task->event, &task->request, 0, 0);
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
		char url[0x100];
		dword size = 0x156;
		dword body_size = target->transfer.size;
		byte *body = (byte *)target->transfer.data;
		result = teams_pack_info(task->mask, body + body_size, &size);
		if (FAILED(result))
			return result;
		body_size += size;
		target->transfer.size = body_size;
		target->size = body_size;
		target->data.size = target->buffer_size;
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

// Makes the task that asks for the teams of the users in the mask; a request may wait for it.
// @retail 0x3afcc9
HRESULT c_client::teams_ask_start(dword mask, void *event, s_request *target, byte *, dword, s_teams_task **out)
{
	HRESULT result = 0;
	s_teams_task *task = (s_teams_task *)memory_allocate(sizeof(s_teams_task), 0xa5);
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

// Packs the teams of the users for a request, or makes the task that asks for them first.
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
