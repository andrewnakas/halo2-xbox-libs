// Online library: the requests of the title that make, change and list teams. The public entries at the end hand over to the
// teams_.._start methods, one for each request. All are built alike: check the user, make a service task, fill in an s_team_body, set the
// method. The request is sent with the first step of the task. A new team is different: its texts are checked by another server first
// (teams_create_step). The lists are read by teams_results.cpp.
// As in the original, a start that fails after the service task was made does not free it: only its body is freed (of a new team not even
// that, as long as create->task is not set), and nobody else has the address.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	dword __stdcall XGetLanguage();
}

#pragma pack(push, 4)
struct s_short_task : s_service_task { byte reply_data[0x124]; dword unknown_2c4; };   // when only the result counts

struct s_create_task : s_service_task // 0x960 bytes
{
	byte reply_data[0x134];       // 0x1a0
	s_team_properties team;       // 0x2d4: a copy; nothing here reads it
	word unknown_95a[3];
};

struct s_team_create              // 0x18 bytes: looks at the texts of a new team, then makes it
{
	HRESULT (c_client::*run)(s_team_create *);
	void (c_client::*cleanup)(s_team_create *);
	void *event;                  // 0x8
	dword state;                  // 0xc: CREATE_..
	s_name_task *names;           // 0x10: checks the texts
	s_service_task *task;         // 0x14: makes the team
};
#pragma pack(pop)

// s_team_create.state
#define CREATE_CHECK_TEXTS 0
#define CREATE_SEND        1

#define TEXTS_NOT_CHECKED 0x80157102     // of the check: the team is made without it

// methods of the service, see online_teams_request_method
#define METHOD_CHANGE    0
#define METHOD_LIST      1
#define METHOD_ANSWER    2
#define METHOD_RECRUIT   3
#define METHOD_FOR_REQUEST 4
#define METHOD_OTHER     5

// tags of the memory blocks
#define TAG_TEAM_BODY     0x84
#define TAG_CREATE_TASK   0x8086         // the request
#define TAG_DELETE        0x8088
#define TAG_SET_MEMBER    0x8089
#define TAG_REMOVE_MEMBER 0x808a
#define TAG_LIST_TEAMS    0x808b
#define TAG_LIST_MEMBERS  0x808c
#define TAG_CREATE        0x808d         // the task with both steps

// bytes of an s_team_body up to a field; s_team_body.size counts from the id on
#define BODY_UP_TO(field) ((dword)&((s_team_body *)0)->field)
#define SIZE_UP_TO(field) (BODY_UP_TO(field) - BODY_UP_TO(id))

extern const HRESULT g_online_teams_text_errors[4];    // for a refused name, description, motto, URL
extern s_service_name g_online_teams_service;

// Which method of the service a type of request belongs to; the limits for the rate of requests are kept by method.
// @retail 0x3ae379
long __stdcall online_teams_request_method(long type)
{
	switch (type)
	{
	case TEAMS_OF_USER:
	case TEAM_MEMBERS:
		return METHOD_LIST;
	case TEAM_CREATE:
	case TEAM_DELETE:
	case TEAM_REMOVE_MEMBER:
	case 0x40d:                       // nothing in the library sends it
	case TEAM_SET_MEMBER:
		return METHOD_CHANGE;
	case TEAM_RECRUIT:
		return METHOD_RECRUIT;
	case TEAM_ANSWER:
		return METHOD_ANSWER;
	case TEAMS_FOR_REQUEST:
		return METHOD_FOR_REQUEST;
	}
	return METHOD_OTHER;
}

// Run of all requests but the one that makes a team: at the end the result is the one in the answer, ONLINE_DONE if that is 0. The error of
// the request if it failed.
// @retail 0x3ae672
HRESULT c_client::teams_request_step(s_service_task *task)
{
	HRESULT result = service_task_run(task);
	if (result != 0 && SUCCEEDED(result))
	{
		result = ((s_team_reply *)task->reply)->result;
		if (result == 0)
			result = ONLINE_DONE;
	}
	return result;
}

// Frees the body of a request.
// @retail 0x3ae699
void c_client::teams_request_free_body(s_service_task *task)
{
	if (task->body != 0)
	{
		memory_free(task->body, TAG_TEAM_BODY);
		task->body = 0;
	}
}

// Clean-up: ends the creation of a team, with the check and the request, and frees it.
// @retail 0x3ae6bc
void c_client::teams_create_close(s_team_create *task)
{
	if (task->names != 0)
	{
		task_close(task->names);
		task->names = 0;
	}
	if (task->task != 0)
	{
		service_task_close(task->task);
		task->task = 0;
	}
	memory_free(task, TAG_CREATE);
}

// Run: waits for the check of the four texts, then for the request that makes the team. ONLINE_DONE when it is made. A refused text gives
// the error for that text; else the error of the check, of the request or in the answer.
// @retail 0x3ae6fa
HRESULT c_client::teams_create_step(s_team_create *task)
{
	HRESULT result = 0;
	switch (task->state)
	{
	case CREATE_CHECK_TEXTS:
		result = task_continue(task->names);
		if (FAILED(result) && result != TEXTS_NOT_CHECKED)
			break;
		if (result == 0)
			break;
		{
			HRESULT results[4];
			if (text_check_get_results(task->names, 4, results) == 1)     // at least one was refused
				for (dword i = 0; i < 4; i++)
					if (FAILED(results[i]))
						return g_online_teams_text_errors[i];
		}
		task_close(task->names);
		result = 0;
		task->names = 0;
		task->state = CREATE_SEND;
		break;
	case CREATE_SEND:
		result = task_continue(task->task);
		if (result != 0 && SUCCEEDED(result))
		{
			result = ((s_team_reply *)task->task->reply)->result;
			if (result == 0)
				result = ONLINE_DONE;
		}
		break;
	}
	return result;
}

// Checks the lengths of the texts and the data of a new team: E_INVALIDARG if one is too long. The fields are arrays, so their addresses
// are never 0.
// @retail 0x3ae79c
HRESULT c_client::teams_check_properties(const char *, const s_team_properties *team)
{
	HRESULT result = 0;
	if (team == 0 || wcslen(team->name) + 1 > sizeof(team->name) / sizeof(wchar)
		|| team->description == 0 || wcslen(team->description) + 1 > sizeof(team->description) / sizeof(wchar)
		|| team->motto == 0 || wcslen(team->motto) + 1 > sizeof(team->motto) / sizeof(wchar)
		|| team->url == 0 || wcslen(team->url) + 1 > sizeof(team->url) / sizeof(wchar)
		|| team->size > sizeof(team->data) || (team->size > 0 && team->data == 0))
		result = E_INVALIDARG;
	return result;
}

// Starts to make a team: prepares the request and has the texts checked first. `properties` are those of the user as its first member, who
// becomes its owner; `member_limit` is the most members. ONLINE_TEAMS_FORBIDDEN if the account may have no teams, E_INVALIDARG if a text is
// too long, E_FAIL without a connection to the service, E_OUTOFMEMORY, or the error of logon_check_user or of the check.
// @retail 0x3aebbb
HRESULT c_client::teams_create_start(long user, s_team_properties *team, s_member_properties *properties, dword member_limit, void *event, s_team_create **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_user *its;
	s_team_create *create = 0;
	s_create_task *task;
	s_team_body *body;
	dword name_size, description_size, motto_size, url_size;
	byte *data;
	const wchar *names[4];
	HRESULT result = logon_check_user("XOnlineTeamCreate", user);
	if (FAILED(result))
		goto done;
	its = &logon_get_users()[user];
	if (its->no_teams)
	{
		result = ONLINE_TEAMS_FORBIDDEN;
		goto done;
	}
	if (team == 0)
	{
		result = E_INVALIDARG;
		goto done;
	}
	result = teams_check_properties("XOnlineTeamCreate", team);
	if (FAILED(result))
		goto done;

	create = (s_team_create *)memory_allocate_cleared(sizeof(s_team_create), TAG_CREATE);
	if (create == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task_init(create);
	create->run = &c_client::teams_create_step;
	create->cleanup = &c_client::teams_create_close;
	task = (s_create_task *)memory_allocate_cleared(sizeof(s_create_task), TAG_CREATE_TASK);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	service_task_init(task, &g_online_teams_service, event);
	task->close = &c_client::teams_request_free_body;
	task->tag = TAG_CREATE_TASK;
	// sizes in bytes, with the zero
	name_size = wcslen(team->name) * 2 + 2;
	description_size = wcslen(team->description) * 2 + 2;
	motto_size = wcslen(team->motto) * 2 + 2;
	url_size = wcslen(team->url) * 2 + 2;
	task->body_size = BODY_UP_TO(data) + (word)name_size + team->size + properties->length + (word)description_size + (word)motto_size + (word)url_size;
	body = (s_team_body *)memory_allocate_cleared(task->body_size, TAG_TEAM_BODY);
	task->body = body;
	if (body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	if (network_poll_logon(body->online_id, 0) != GATEWAY_ON)
	{
		result = E_FAIL;
		goto done;
	}
	body->user = user;
	body->type = TEAM_CREATE;
	body->size = SIZE_UP_TO(data);
	body->id = its->id;
	body->title_id = team_title.get(title_id);
	service_task_set_method(task, online_teams_request_method(body->type));
	data = body->data;
	body->name_size = (word)name_size;
	body->size += (word)name_size;
	memcpy(data, team->name, (word)name_size);
	wcscpy(task->team.name, team->name);
	data += (word)name_size;
	body->description_size = (word)description_size;
	body->size += (word)description_size;
	memcpy(data, team->description, (word)description_size);
	wcscpy(task->team.description, team->description);
	data += (word)description_size;
	body->motto_size = (word)motto_size;
	body->size += (word)motto_size;
	memcpy(data, team->motto, (word)motto_size);
	wcscpy(task->team.motto, team->motto);
	data += (word)motto_size;
	body->url_size = (word)url_size;
	body->size += (word)url_size;
	memcpy(data, team->url, (word)url_size);
	wcscpy(task->team.url, team->url);
	data += (word)url_size;
	task->team.size = team->size;
	if (team->size > 0)
	{
		body->data_size = team->size;
		body->size += team->size;
		memcpy(data, team->data, team->size);
		memcpy(task->team.data, team->data, team->size);
		data += team->size;
	}
	body->member_limit = member_limit;
	if (properties->length > 0)
	{
		body->owner_data_size = properties->length;
		body->size += properties->length;
		memcpy(data, properties->data, properties->length);
	}
	task->reply_size = sizeof(task->reply_data);
	task->reply = (s_team_reply *)task->reply_data;
	create->state = CREATE_CHECK_TEXTS;
	create->task = task;
	names[0] = team->name;
	names[1] = team->description;
	names[2] = team->motto;
	names[3] = team->url;
	result = text_check_start(4, names, (word)XGetLanguage(), event, &create->names);
	if (FAILED(result))
		goto done;
	teams_forget_info(user);
	*out = create;
done:
	if (FAILED(result) && create != 0)
		teams_create_close(create);
	return result;
}

// Starts to delete a team. What is known about the teams of the user is old then. E_FAIL without a connection to the service, E_OUTOFMEMORY, or
// the error of logon_check_user.
// @retail 0x3aefe2
HRESULT c_client::teams_delete_start(long user, s_user_id team, void *event, s_service_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = logon_check_user("XOnlineTeamDelete", user);
	if (SUCCEEDED(result))
	{
		s_user *users = logon_get_users();
		s_team_body *body;
		s_short_task *task = (s_short_task *)memory_allocate_cleared(sizeof(s_short_task), TAG_DELETE);
		if (task == 0)
			goto no_memory;
		service_task_init(task, &g_online_teams_service, event);
		task->run = &c_client::teams_request_step;
		task->close = &c_client::teams_request_free_body;
		task->tag = TAG_DELETE;
		task->body_size = BODY_UP_TO(member);
		body = (s_team_body *)memory_allocate_cleared(task->body_size, TAG_TEAM_BODY);
		task->body = body;
		if (body == 0)
		{
no_memory:
			result = E_OUTOFMEMORY;
			goto done;
		}
		if (network_poll_logon(body->online_id, 0) != GATEWAY_ON)
		{
			result = E_FAIL;
			goto done;
		}
		body->type = TEAM_DELETE;
		body->size = SIZE_UP_TO(member);
		body->user = user;
		body->id = users[user].id;
		body->team = team.id;
		body->title_id = team_title.get(title_id);
		service_task_set_method(task, online_teams_request_method(body->type));
		task->reply = (s_team_reply *)task->reply_data;
		task->reply_size = sizeof(task->reply_data);
		teams_forget_info(user);
		*out = task;
done:
		if (FAILED(result) && task != 0)
			teams_request_free_body(task);
	}
	return result;
}

// Starts to change the privileges and the data of a member. The errors as for teams_delete_start.
// @retail 0x3af139
HRESULT c_client::teams_set_member_start(long user, s_user_id team, s_user_id member, s_member_properties *properties, void *event, s_service_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = logon_check_user("XOnlineTeamMemberSetProperties", user);
	if (SUCCEEDED(result))
	{
		s_user *users = logon_get_users();
		s_team_body *body;
		s_short_task *task = (s_short_task *)memory_allocate_cleared(sizeof(s_short_task), TAG_SET_MEMBER);
		if (task == 0)
			goto no_memory;
		service_task_init(task, &g_online_teams_service, event);
		task->run = &c_client::teams_request_step;
		task->close = &c_client::teams_request_free_body;
		task->tag = TAG_SET_MEMBER;
		task->body_size = properties->length + BODY_UP_TO(member_data);
		body = (s_team_body *)memory_allocate_cleared(task->body_size, TAG_TEAM_BODY);
		task->body = body;
		if (body == 0)
		{
no_memory:
			result = E_OUTOFMEMORY;
			goto done;
		}
		if (network_poll_logon(body->online_id, 0) != GATEWAY_ON)
		{
			result = E_FAIL;
			goto done;
		}
		body->type = TEAM_SET_MEMBER;
		body->size = SIZE_UP_TO(member_data);
		body->user = user;
		body->id = users[user].id;
		body->team = team.id;
		body->member = member.id;
		body->privileges = properties->privileges;
		body->title_id = team_title.get(title_id);
		service_task_set_method(task, online_teams_request_method(body->type));
		if (properties->length > 0)
		{
			body->member_data_size = properties->length;
			body->size += properties->length;
			memcpy(body->member_data, properties->data, properties->length);
		}
		task->reply = (s_team_reply *)task->reply_data;
		task->reply_size = sizeof(task->reply_data);
		*out = task;
done:
		if (FAILED(result) && task != 0)
			teams_request_free_body(task);
	}
	return result;
}

// Starts to remove a member. If it is a user of this console, what is known about his teams is old then. The errors as for
// teams_delete_start.
// @retail 0x3af2d3
HRESULT c_client::teams_remove_member_start(long user, s_user_id team, s_user_id member, void *event, s_service_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = logon_check_user("XOnlineTeamMemberRemove", user);
	if (SUCCEEDED(result))
	{
		s_user *its = logon_get_users();
		s_team_body *body;
		s_short_task *task = (s_short_task *)memory_allocate_cleared(sizeof(s_short_task), TAG_REMOVE_MEMBER);
		if (task == 0)
			goto no_memory;
		service_task_init(task, &g_online_teams_service, event);
		task->run = &c_client::teams_request_step;
		task->close = &c_client::teams_request_free_body;
		task->tag = TAG_REMOVE_MEMBER;
		task->body_size = BODY_UP_TO(privileges);
		body = (s_team_body *)memory_allocate_cleared(task->body_size, TAG_TEAM_BODY);
		task->body = body;
		if (body == 0)
		{
no_memory:
			result = E_OUTOFMEMORY;
			goto done;
		}
		if (network_poll_logon(body->online_id, 0) != GATEWAY_ON)
		{
			result = E_FAIL;
			goto done;
		}
		body->type = TEAM_REMOVE_MEMBER;
		body->size = SIZE_UP_TO(privileges);
		body->user = user;
		body->id = its[user].id;
		body->team = team.id;
		body->member = member.id;
		body->title_id = team_title.get(title_id);
		service_task_set_method(task, online_teams_request_method(body->type));
		task->reply = (s_team_reply *)task->reply_data;
		task->reply_size = sizeof(task->reply_data);
		for (dword i = 0; i < 4; i++)
		{
			if (online_users[i].id == member.id && !((online_users[i].flags ^ member.flags) & GUEST_NUMBER))
			{
				teams_forget_info(i);
				break;
			}
		}
		*out = task;
done:
		if (FAILED(result) && task != 0)
			teams_request_free_body(task);
	}
	return result;
}

// Starts to list the teams of a user, who need not be the one that asks. The task is an s_team_list, for teams_get_list. The errors as for
// teams_delete_start.
// @retail 0x3af467
HRESULT c_client::teams_list_start(long user, s_user_id owner, void *event, s_service_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = logon_check_user("XOnlineTeamEnumerateByUserXUID", user);
	if (SUCCEEDED(result))
	{
		s_user *users = logon_get_users();
		s_team_body *body;
		s_team_list *task = (s_team_list *)memory_allocate_cleared(sizeof(s_team_list), TAG_LIST_TEAMS);
		if (task == 0)
			goto no_memory;
		task->body_size = BODY_UP_TO(owner) + sizeof(qword);
		task->body = (s_team_body *)memory_allocate_cleared(task->body_size, TAG_TEAM_BODY);
		if (task->body == 0)
		{
no_memory:
			result = E_OUTOFMEMORY;
			goto done;
		}
		service_task_init(task, &g_online_teams_service, event);
		task->run = &c_client::teams_request_step;
		task->close = &c_client::teams_request_free_body;
		task->tag = TAG_LIST_TEAMS;
		body = (s_team_body *)task->body;
		if (network_poll_logon(body->online_id, 0) != GATEWAY_ON)
		{
			result = E_FAIL;
			goto done;
		}
		body->type = TEAMS_OF_USER;
		body->size = SIZE_UP_TO(owner) + sizeof(qword);
		body->user = user;
		body->id = users[user].id;
		body->title_id = team_title.get(title_id);
		body->field_2c = 1;
		qword *its_owner = &body->owner;
		*its_owner = owner.id;
		service_task_set_method(task, online_teams_request_method(body->type));
		task->reply = &task->reply_data;
		task->reply_size = sizeof(task->reply_data);
		*out = task;
done:
		if (FAILED(result) && task != 0)
			teams_request_free_body(task);
	}
	return result;
}

// Starts to list the members of a team. The task is an s_member_list, for teams_get_members. What the lowest bit of `flags` asks for is not
// known; the others are not used. The errors as for teams_delete_start.
// @retail 0x3af63f
HRESULT c_client::teams_list_members_start(long user, s_user_id team, dword flags, void *event, s_service_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = logon_check_user("XOnlineTeamMembersEnumerate", user);
	if (SUCCEEDED(result))
	{
		s_user *users = logon_get_users();
		s_team_body *body;
		s_member_list *task = (s_member_list *)memory_allocate_cleared(sizeof(s_member_list), TAG_LIST_MEMBERS);
		if (task == 0)
			goto no_memory;
		service_task_init(task, &g_online_teams_service, event);
		task->run = &c_client::teams_request_step;
		task->close = &c_client::teams_request_free_body;
		task->tag = TAG_LIST_MEMBERS;
		task->body_size = BODY_UP_TO(field_34) + sizeof(dword);
		body = (s_team_body *)memory_allocate_cleared(task->body_size, TAG_TEAM_BODY);
		task->body = body;
		if (body == 0)
		{
no_memory:
			result = E_OUTOFMEMORY;
			goto done;
		}
		if (network_poll_logon(body->online_id, 0) != GATEWAY_ON)
		{
			result = E_FAIL;
			goto done;
		}
		body->team = team.id;
		body->type = TEAM_MEMBERS;
		body->size = SIZE_UP_TO(field_34) + sizeof(dword);
		body->user = user;
		body->id = users[user].id;
		body->title_id = team_title.get(title_id);
		body->field_34 = flags & 1;
		service_task_set_method(task, online_teams_request_method(body->type));
		task->reply = (s_team_reply *)&task->reply_data;
		task->reply_size = sizeof(task->reply_data);
		*out = task;
done:
		if (FAILED(result) && task != 0)
			teams_request_free_body(task);
	}
	return result;
}

// Public entry: makes a team.
// @retail 0x3afb80
HRESULT __stdcall XOnlineTeamCreate(long user, s_team_properties *team, s_member_properties *properties, long member_limit, void *event, s_team_create **out) { return g_online_client->teams_create_start(user, team, properties, member_limit, event, out); }

// Public entry: deletes a team.
// @retail 0x3afb8f
HRESULT __stdcall XOnlineTeamDelete(long user, s_user_id team, void *event, s_service_task **out) { return g_online_client->teams_delete_start(user, team, event, out); }

// Public entry: changes a member.
// @retail 0x3afbb9
HRESULT __stdcall XOnlineTeamMemberSetProperties(long user, s_user_id team, s_user_id member, s_member_properties *properties, void *event, s_service_task **out) { return g_online_client->teams_set_member_start(user, team, member, properties, event, out); }

// Public entry: removes a member.
// @retail 0x3afbf1
HRESULT __stdcall XOnlineTeamMemberRemove(long user, s_user_id team, s_user_id member, void *event, s_service_task **out) { return g_online_client->teams_remove_member_start(user, team, member, event, out); }

// Public entry: lists the teams of a user.
// @retail 0x3afc26
HRESULT __stdcall XOnlineTeamEnumerateByUserXUID(long user, s_user_id owner, void *event, s_service_task **out) { return g_online_client->teams_list_start(user, owner, event, out); }

// Public entry: lists the members of a team.
// @retail 0x3afc76
HRESULT __stdcall XOnlineTeamMembersEnumerate(long user, s_user_id team, dword flags, void *event, s_service_task **out) { return g_online_client->teams_list_members_start(user, team, flags, event, out); }
