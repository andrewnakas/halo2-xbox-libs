// Online library: the requests of the title that make, change and list teams. The public entries at the end hand over to the teams_.._start
// methods, one for each request. All are built alike: check the user, make a service task, fill in an s_team_body, set the method. The request
// is sent with the first step of the task. A new team is different: its texts are checked by another server first (teams_create_step). The
// lists are read by teams_results.cpp. As in the original a start that fails after the service task was made, as it does without a connection
// to the service, frees only the body and not the task, though nothing else has its address: the title loses 712 bytes or more each time. Of a
// new team neither is freed as long as create->task is not set; after that teams_create_close frees both.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

extern "C"
{
	int __stdcall XGetLanguage();
}

#pragma pack(push, 4)
struct s_short_task : s_service_task { byte reply_data[0x124]; dword pad_2c4; };   // when only the result counts
CHECK_SIZE(s_short_task, 0x2c8);

struct s_create_task : s_service_task // 0x960 bytes
{
	byte reply_data[0x134];       // 0x1a0
	s_team_properties team;       // 0x2d4: a copy; nothing here reads it
	word pad_95a[3];
};
CHECK_SIZE(s_create_task, 0x960);

struct s_team_create              // 0x18 bytes: looks at the texts of a new team, then makes it
{
	HRESULT (c_client::*run)(s_team_create *);
	void (c_client::*cleanup)(s_team_create *);
	void *event;                  // 0x8
	dword state;                  // 0xc: k_create_..
	s_text_check *text_check;     // 0x10: checks the texts
	s_service_task *task;         // 0x14: makes the team
};
CHECK_SIZE(s_team_create, 0x18);
#pragma pack(pop)

// s_team_create.state
#define k_create_check_texts 0
#define k_create_send        1

#define k_texts_not_checked 0x80157102     // an error of the check that does not stop the team from being made

// methods of the service, see online_teams_request_method
#define k_method_change    0
#define k_method_list      1
#define k_method_answer    2
#define k_method_recruit   3
#define k_method_for_request 4
#define k_method_other     5

// tags of the memory blocks
#define k_tag_team_body     0x84
#define k_tag_create_task   0x8086         // the request
#define k_tag_delete        0x8088
#define k_tag_set_member    0x8089
#define k_tag_remove_member 0x808a
#define k_tag_list_teams    0x808b
#define k_tag_list_members  0x808c
#define k_tag_create        0x808d         // the task with both steps

// Give how many bytes of an s_team_body are in front of a field, from its start and from the id on, as s_team_body.size counts.
#define BODY_UP_TO(field) ((dword)offsetof(s_team_body, field))
#define SIZE_UP_TO(field) (BODY_UP_TO(field) - BODY_UP_TO(id))

// For a text that the server does not allow: name, description, motto, URL.
extern const HRESULT g_online_teams_text_errors[4];
extern s_service_name g_online_teams_service;      // each request sets its method

// Returns the method of the service to which a type of request belongs; the limits for the rate of requests are kept by method.
// @retail 0x3ae379
long __stdcall online_teams_request_method(long type)
{
	switch (type)
	{
	case k_teams_of_user:
	case k_team_members:
		return k_method_list;
	case k_team_create:
	case k_team_delete:
	case k_team_remove_member:
	case 0x40d:                       // nothing in the library sends it
	case k_team_set_member:
		return k_method_change;
	case k_team_recruit:
		return k_method_recruit;
	case k_team_answer:
		return k_method_answer;
	case k_teams_for_request:
		return k_method_for_request;
	}
	return k_method_other;
}

// Returns the result in the answer of a service, k_online_done if that is 0. As long as the request runs or if it has failed, `result`, that
// of its run, is returned as it is. The answers to requests about teams and about watched players have their result at the same place.
__forceinline HRESULT result_in_reply(s_service_task *task, HRESULT result)
{
	if (result != 0 && SUCCEEDED(result))
	{
		result = ((s_team_reply *)task->reply)->result;
		if (result == 0)
			result = k_online_done;
	}
	return result;
}

// Runs a request to a service whose answer has its result at the place of s_team_reply.result: those about teams except the one that makes a
// team, and those that start and stop the watching of players (presence_list.cpp). Returns 0 while it waits; at the end the result in the answer,
// k_online_done if that is 0, or the error of the request if it failed.
// @retail 0x3ae672
HRESULT c_client::service_task_run_with_result(s_service_task *task)
{
	return result_in_reply(task, service_task_run(task));
}

// Frees the team request body and clears its pointer.
// @retail 0x3ae699
void c_client::teams_request_free_body(s_service_task *task)
{
	if (task->body != 0)
	{
		memory_free(task->body, k_tag_team_body);
		task->body = 0;
	}
}

// Ends the creation of a team, with the check and the request, and frees it (cleanup function of the task).
// @retail 0x3ae6bc
void c_client::teams_create_close(s_team_create *task)
{
	if (task->text_check != 0)
	{
		task_close(task->text_check);
		task->text_check = 0;
	}
	if (task->task != 0)
	{
		service_task_close(task->task);
		task->task = 0;
	}
	memory_free(task, k_tag_create);
}

// Waits for the check of the four texts, then for the request that makes the team (run function of the task). Returns 0 while it waits,
// k_online_done when the team is made. The first refused text gives the error for that text; else the error of the check, of the request or in
// the answer. If the texts could not be checked (k_texts_not_checked) the request goes out anyway.
// @retail 0x3ae6fa
HRESULT c_client::teams_create_step(s_team_create *task)
{
	HRESULT result = 0;
	switch (task->state)
	{
	case k_create_check_texts:
		result = task_continue(task->text_check);
		if (FAILED(result) && result != k_texts_not_checked)
			break;
		if (result == 0)
			break;
		{
			HRESULT results[4];
			if (text_check_get_results(task->text_check, 4, results) == k_check_refused)
				for (dword i = 0; i < 4; i++)
					if (FAILED(results[i]))
						return g_online_teams_text_errors[i];
		}
		task_close(task->text_check);
		result = 0;
		task->text_check = 0;
		task->state = k_create_send;
		break;
	case k_create_send:
		result = result_in_reply(task->task, task_continue(task->task));
		break;
	}
	return result;
}

// Checks the lengths of the texts and the data of a new team. Returns E_INVALIDARG if one is too long. The fields are arrays, so their
// addresses are never 0. The first parameter, the name of the caller, is not used.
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

// Puts one of the four texts of a new team, with its zero, into the request and into the copy that the task keeps.
#define PUT_TEXT(text) \
	body->text##_size = (word)text##_size; \
	body->size += (word)text##_size; \
	memcpy(data, team->text, (word)text##_size); \
	wcscpy(task->team.text, team->text); \
	data += (word)text##_size

// Starts to make a team: prepares the request and has the texts checked first. `properties` are those of the user as its first member, who
// becomes its owner: they must be there, and only their data go into the request, not the privileges. `member_limit` is the most members.
// Returns k_online_teams_forbidden if the account may have no teams, E_INVALIDARG if a text or the data is too long or there is no `team`,
// E_FAIL without a connection to the service, E_OUTOFMEMORY, k_online_not_started, or the error of logon_check_user or of the check.
// @retail 0x3aebbb
HRESULT c_client::teams_create_start(long user, s_team_properties *team, s_member_properties *properties, dword member_limit, void *event, s_team_create **out)
{
	if (this == 0)
		return k_online_not_started;
	s_user *creator;
	s_team_create *create = 0;
	s_create_task *task;
	s_team_body *body;
	dword name_size, description_size, motto_size, url_size;
	byte *data;
	const wchar *texts[4];
	HRESULT result = logon_check_user("XOnlineTeamCreate", user);
	if (FAILED(result))
		goto done;
	// may this user have a team, and are its texts good?
	creator = &logon_get_users()[user];
	if (creator->no_teams)
	{
		result = k_online_teams_forbidden;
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

	// the task for both steps, and the service task that makes the team
	create = (s_team_create *)memory_allocate_cleared(sizeof(s_team_create), k_tag_create);
	if (create == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task_init(create);
	create->run = &c_client::teams_create_step;
	create->cleanup = &c_client::teams_create_close;
	task = (s_create_task *)memory_allocate_cleared(sizeof(s_create_task), k_tag_create_task);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	service_task_init(task, &g_online_teams_service, event);
	task->close = &c_client::teams_request_free_body;
	task->tag = k_tag_create_task;

	// its request: the head, then the four texts, the data of the team and those of the owner. The sizes are in bytes, with the zero
	name_size = wcslen(team->name) * 2 + 2;
	description_size = wcslen(team->description) * 2 + 2;
	motto_size = wcslen(team->motto) * 2 + 2;
	url_size = wcslen(team->url) * 2 + 2;
	task->body_size = BODY_UP_TO(data) + (word)name_size + team->size + properties->length + (word)description_size + (word)motto_size + (word)url_size;
	body = (s_team_body *)memory_allocate_cleared(task->body_size, k_tag_team_body);
	task->body = body;
	if (body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	if (network_poll_logon(body->online_id, 0) != k_connection_on)
	{
		result = E_FAIL;
		goto done;
	}
	body->user = user;
	body->type = k_team_create;
	body->size = SIZE_UP_TO(data);
	body->id = creator->id;
	body->title_id = team_title.get(title_id);
	service_task_set_method(task, online_teams_request_method(body->type));
	data = body->data;
	PUT_TEXT(name);
	PUT_TEXT(description);
	PUT_TEXT(motto);
	PUT_TEXT(url);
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

	// the check of the texts comes first
	create->state = k_create_check_texts;
	create->task = task;
	texts[0] = team->name;
	texts[1] = team->description;
	texts[2] = team->motto;
	texts[3] = team->url;
	result = text_check_start(4, texts, (word)XGetLanguage(), event, &create->text_check);
	if (FAILED(result))
		goto done;
	teams_forget_info(user);
	*out = create;
done:               // An error at either step closes any task already created.
	if (FAILED(result) && create != 0)
		teams_create_close(create);
	return result;
}

// Sets up the new `task` of a request for service_task_run_with_result, and makes its `body` of `size` bytes with the online id of this console
// in it. Goes to `done` with E_OUTOFMEMORY if one of the two is 0, and with E_FAIL without a connection to the service.
#define PREPARE_REQUEST(task, body, task_tag, size) \
	if (task == 0) \
		goto no_memory; \
	service_task_init(task, &g_online_teams_service, event); \
	task->run = &c_client::service_task_run_with_result; \
	task->close = &c_client::teams_request_free_body; \
	task->tag = task_tag; \
	task->body_size = size; \
	body = (s_team_body *)memory_allocate_cleared(task->body_size, k_tag_team_body); \
	task->body = body; \
	if (body == 0) \
	{ \
no_memory: \
		result = E_OUTOFMEMORY; \
		goto done; \
	} \
	if (network_poll_logon(body->online_id, 0) != k_connection_on) \
	{ \
		result = E_FAIL; \
		goto done; \
	}

// Starts to delete a team and marks the user's team information as out of date. Returns k_online_not_started without a client,
// E_FAIL without a connection to the service, E_OUTOFMEMORY, or the error of logon_check_user.
// @retail 0x3aefe2
HRESULT c_client::teams_delete_start(long user, s_user_id team, void *event, s_service_task **out)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result = logon_check_user("XOnlineTeamDelete", user);
	if (SUCCEEDED(result))
	{
		s_user *users = logon_get_users();
		s_team_body *body;
		s_short_task *task = (s_short_task *)memory_allocate_cleared(sizeof(s_short_task), k_tag_delete);
		PREPARE_REQUEST(task, body, k_tag_delete, BODY_UP_TO(member));
		// the request, its method, and the place for the answer; the functions below are built in the same way
		body->type = k_team_delete;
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

// Requests a change to a team member's privileges and optional data, returning k_online_not_started without a client.
// @retail 0x3af139
HRESULT c_client::teams_set_member_start(long user, s_user_id team, s_user_id member, s_member_properties *properties, void *event, s_service_task **out)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result = logon_check_user("XOnlineTeamMemberSetProperties", user);
	if (SUCCEEDED(result))
	{
		s_user *users = logon_get_users();
		s_team_body *body;
		s_short_task *task = (s_short_task *)memory_allocate_cleared(sizeof(s_short_task), k_tag_set_member);
		PREPARE_REQUEST(task, body, k_tag_set_member, properties->length + BODY_UP_TO(member_data));
		body->type = k_team_set_member;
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

// Starts to remove a member. If that is a user of this console, what is known about the teams of that user is old then. Returns the same errors
// as teams_delete_start.
// @retail 0x3af2d3
HRESULT c_client::teams_remove_member_start(long user, s_user_id team, s_user_id member, void *event, s_service_task **out)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result = logon_check_user("XOnlineTeamMemberRemove", user);
	if (SUCCEEDED(result))
	{
		s_user *users = logon_get_users();
		s_team_body *body;
		s_short_task *task = (s_short_task *)memory_allocate_cleared(sizeof(s_short_task), k_tag_remove_member);
		PREPARE_REQUEST(task, body, k_tag_remove_member, BODY_UP_TO(privileges));
		body->type = k_team_remove_member;
		body->size = SIZE_UP_TO(privileges);
		body->user = user;
		body->id = users[user].id;
		body->team = team.id;
		body->member = member.id;
		body->title_id = team_title.get(title_id);
		service_task_set_method(task, online_teams_request_method(body->type));
		task->reply = (s_team_reply *)task->reply_data;
		task->reply_size = sizeof(task->reply_data);
		// is the member a user of this console? Guests of an account have its id and differ only in their number
		for (dword i = 0; i < k_most_users; i++)
		{
			if (online_users[i].id == member.id && !((online_users[i].flags ^ member.flags) & k_guest_number_mask))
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

// Puts into a request the users whose teams are to be listed.
__forceinline void set_owners(s_team_body *body, const s_user_id *owners, dword count)
{
	body->owner_count = count;
	for (dword i = 0; i < count; i++)
		body->owners[i] = owners[i].id;
}

// Requests a player's team list, allowing the caller to look up another player.
// Returns k_online_not_started without a client. The result is an s_team_list for teams_get_list.
// @retail 0x3af467
HRESULT c_client::teams_list_start(long user, s_user_id owner, void *event, s_service_task **out)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result = logon_check_user("XOnlineTeamEnumerateByUserXUID", user);
	if (SUCCEEDED(result))
	{
		s_user *users = logon_get_users();
		s_team_body *body;
		s_team_list *task = (s_team_list *)memory_allocate_cleared(sizeof(s_team_list), k_tag_list_teams);
		if (task == 0)
			goto no_memory;
		task->body_size = BODY_UP_TO(owners[1]);
		task->body = (s_team_body *)memory_allocate_cleared(task->body_size, k_tag_team_body);
		if (task->body == 0)
			goto no_memory;
		service_task_init(task, &g_online_teams_service, event);
		task->run = &c_client::service_task_run_with_result;
		task->close = &c_client::teams_request_free_body;
		task->tag = k_tag_list_teams;
		body = (s_team_body *)task->body;
		if (network_poll_logon(body->online_id, 0) != k_connection_on)
		{
			result = E_FAIL;
			goto done;
		}
		body->type = k_teams_of_user;
		body->size = SIZE_UP_TO(owners[1]);
		body->user = user;
		body->id = users[user].id;
		body->title_id = team_title.get(title_id);
		set_owners(body, &owner, 1);
		service_task_set_method(task, online_teams_request_method(body->type));
		task->reply = &task->reply_data;
		task->reply_size = sizeof(task->reply_data);
		*out = task;
	goto done;
no_memory:
	result = E_OUTOFMEMORY;
done:
		if (FAILED(result) && task != 0)
			teams_request_free_body(task);
	}
	return result;
}

// Starts to list the members of a team. The task is an s_member_list, for teams_get_members. What the lowest bit of `flags` asks for is not
// known (the game sets it); the others are not used. Returns the same errors as teams_delete_start.
// @retail 0x3af63f
HRESULT c_client::teams_list_members_start(long user, s_user_id team, dword flags, void *event, s_service_task **out)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result = logon_check_user("XOnlineTeamMembersEnumerate", user);
	if (SUCCEEDED(result))
	{
		s_user *users = logon_get_users();
		s_team_body *body;
		s_member_list *task = (s_member_list *)memory_allocate_cleared(sizeof(s_member_list), k_tag_list_members);
		PREPARE_REQUEST(task, body, k_tag_list_members, BODY_UP_TO(list_flags) + sizeof(dword));
		body->team = team.id;
		body->type = k_team_members;
		body->size = SIZE_UP_TO(list_flags) + sizeof(dword);
		body->user = user;
		body->id = users[user].id;
		body->title_id = team_title.get(title_id);
		body->list_flags = flags & 1;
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

// Starts checking the proposed team's text before requesting creation with the caller as owner.
// @retail 0x3afb80
extern "C" HRESULT __stdcall XOnlineTeamCreate(long user, s_team_properties *team, s_member_properties *properties, long member_limit,
	void *event, s_team_create **out)
{
	return g_online_client->teams_create_start(user, team, properties, member_limit, event, out);
}

// Requests deletion of a team and marks the user's cached team information stale.
// @retail 0x3afb8f
extern "C" HRESULT __stdcall XOnlineTeamDelete(long user, s_user_id team, void *event, s_service_task **out)
{
	return g_online_client->teams_delete_start(user, team, event, out);
}

// Requests a change to a team member's privileges and optional data, returning k_online_not_started without a client.
// @retail 0x3afbb9
extern "C" HRESULT __stdcall XOnlineTeamMemberSetProperties(long user, s_user_id team, s_user_id member, s_member_properties *properties, void *event,
	s_service_task **out)
{
	return g_online_client->teams_set_member_start(user, team, member, properties, event, out);
}

// Requests removal of a member and marks a local member's cached team information stale.
// @retail 0x3afbf1
extern "C" HRESULT __stdcall XOnlineTeamMemberRemove(long user, s_user_id team, s_user_id member, void *event, s_service_task **out)
{
	return g_online_client->teams_remove_member_start(user, team, member, event, out);
}

// Requests a user's team list, allowing the caller to name another player.
// @retail 0x3afc26
extern "C" HRESULT __stdcall XOnlineTeamEnumerateByUserXUID(long user, s_user_id owner, void *event, s_service_task **out)
{
	return g_online_client->teams_list_start(user, owner, event, out);
}

// Requests the team's member list, passing only the low bit of the supplied flags.
// @retail 0x3afc76
extern "C" HRESULT __stdcall XOnlineTeamMembersEnumerate(long user, s_user_id team, dword flags, void *event, s_service_task **out)
{
	return g_online_client->teams_list_members_start(user, team, flags, event, out);
}
