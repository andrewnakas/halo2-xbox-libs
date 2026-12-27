// Online library: teams. Reading the replies of the two team lists (teams of a user, members of a team), creating a team with
// its texts checked first, deleting it, changing and removing members, and the packed message with the team data of the users.
// @flags /O1 /Oi
#include "xl.h"

typedef unsigned short wchar;

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	unsigned int __cdecl wcslen(const wchar *);
	wchar *__cdecl wcscpy(wchar *, const wchar *);
	int __stdcall FileTimeToLocalFileTime(const void *, void *);
	dword __stdcall XGetLanguage();
}

#pragma pack(push, 4)
struct s_user_id { qword id; dword flags; };

struct s_user                     // 0x70 bytes, four per console
{
	qword id;
	union
	{
		dword flags;              // 0x8: low two bits: guest number
		struct { dword guest : 2; dword flag_2 : 14; dword no_teams : 1; dword flag_17 : 15; };
	};
	byte unknown_0c[0x70 - 0xc];
};

struct s_message                  // 0x34 bytes: a message between users
{
	qword sender;                 // 0x0
	qword team;                   // 0x8
	byte unknown_10[8];
	dword flags;                  // 0x18
	byte unknown_1c[0x24 - 0x1c];
	byte type;                    // 0x24: MESSAGE_..
	byte unknown_25[0x34 - 0x25];
};

struct s_member_properties { dword privileges; word length; byte data[2]; };

#pragma pack(push, 1)
struct s_time { dword low, high; };

struct s_team_properties          // 0x686 bytes: the texts of a team
{
	wchar name[0x10];             // 0x0
	wchar description[0x100];     // 0x20
	wchar motto[0x100];           // 0x220
	wchar url[0x100];             // 0x420
	word size;                    // 0x620: of data
	byte data[0x64];              // 0x622
};

struct s_team                     // 0x6a2 bytes, what the game reads
{
	s_user_id id;
	s_team_properties properties; // 0xc
	dword flags;                  // 0x692: TEAM_..
	s_time created;               // 0x696
	dword members;                // 0x69e
};

struct s_team_entry               // one team in the reply of the server
{
	qword id;
	dword members;                // 0x8
	word name_size;               // 0xc
	word description_size;        // 0xe
	word motto_size;              // 0x10
	word url_size;                // 0x12
	word size;                    // 0x14: of the data
	s_time created;               // 0x16
	byte data[1];                 // 0x1e: the texts and the data, one behind the other
};

struct s_team_member              // 0x92 bytes, what the game reads
{
	s_user_id id;
	char name[0x10];              // 0xc
	dword privileges;             // 0x1c
	word size;                    // 0x20
	byte data[0x64];              // 0x22
	dword flags;                  // 0x86: TEAM_..
	s_time joined;                // 0x8a
};

struct s_member_entry             // one member in the reply of the server
{
	qword id;
	byte name_size;               // 0x8
	dword field_9;                // 0x9
	dword privileges;             // 0xd
	word size;                    // 0x11
	s_time joined;                // 0x13
	byte data[1];                 // 0x1b
};

struct s_team_reply               // the teams of a user
{
	byte unknown_00[0x20];
	HRESULT result;               // 0x20
	dword count;                  // 0x24
	byte entries[0x3fa8 - 0x28];  // 0x28
};

struct s_member_reply             // the members of a team
{
	byte unknown_00[0x20];
	HRESULT result;               // 0x20
	byte unknown_24[8];
	word count;                   // 0x2c
	byte entries[0x3bc6 - 0x2e];  // 0x2e
};
#pragma pack(pop)

struct s_team_body                // the requests
{
	dword type;                   // 0x0: TEAM_CREATE..
	dword size;                   // 0x4: of the part behind the online id
	long user;                    // 0x8
	byte online_id[0x14];         // 0xc: of the console, from the network stack
	qword id;                     // 0x20: of the user
	dword title_id;               // 0x28
	union
	{
		struct                    // a new team
		{
			dword member_limit;   // 0x2c
			word name_size;       // 0x30
			word description_size;
			word motto_size;
			word url_size;
			word data_size;       // 0x38
			word owner_data_size; // 0x3a: of the member data of the user who makes it
			byte data[1];         // 0x3c
		};
		struct
		{
			qword team;           // 0x2c
			qword member;         // 0x34
			dword privileges;     // 0x3c
			word member_data_size;   // 0x40
			byte member_data[2];  // 0x42
		};
		struct { dword field_2c; qword owner; };
		struct { qword unknown_2c; dword field_34; };
	};
};

struct __single_inheritance c_client;
struct s_task;
struct s_team_create;
struct s_name_task;
struct s_context;
typedef HRESULT (c_client::*task_callback)(s_task *);
typedef void (c_client::*task_release)(s_task *);

struct s_task                     // a request to the presence server; the size of the reply differs
{
	task_callback run;            // 0x0
	byte unknown_04[0x168 - 4];
	HRESULT result;               // 0x168
	s_team_body *body;            // 0x16c
	dword body_size;              // 0x170
	s_team_reply *reply;          // 0x174
	dword reply_size;             // 0x178
	dword unknown_17c;
	dword tag;                    // 0x180
	byte unknown_184[0x198 - 0x184];
	task_release release;         // 0x198
	dword unknown_19c;
};

struct s_short_task : s_task { byte reply_data[0x124]; dword unknown_2c4; };

struct s_create_task : s_task     // 0x960 bytes
{
	byte reply_data[0x134];       // 0x1a0
	s_team_properties team;       // 0x2d4
	word unknown_95a[3];
};

struct s_team_index { qword id; dword flags; s_team_entry *entry; };
struct s_member_index { qword id; dword flags; s_member_entry *entry; };

struct s_team_list : s_task       // 0x41c8 bytes
{
	s_team_reply reply_data;      // 0x1a0
	s_team_index index[8];        // 0x4148
};

struct s_member_list : s_task     // 0x43a8 bytes
{
	s_member_reply reply_data;    // 0x1a0
	s_member_index index[100];    // 0x3d68
};

struct s_team_create              // 0x18 bytes: looks at the texts of a new team, then makes it
{
	HRESULT (c_client::*run)(s_team_create *);
	void (c_client::*cleanup)(s_team_create *);
	void *event;                  // 0x8
	dword state;                  // 0xc
	s_name_task *names;           // 0x10
	s_task *task;                 // 0x14
};

struct s_team_info                // 0x58 bytes: the teams of a user, as they are sent along with requests
{
	dword valid;
	word count;                   // 0x4
	qword teams[8];               // 0x8
	word size;                    // 0x48
	byte data[14];                // 0x4a
};

struct s_info_header { word type; word size; word count; };
struct s_info_entry { qword id; word count; word size; };

struct s_request { byte unknown_00[0x150]; };

struct s_teams_task               // 0x310 bytes: asks for the teams of the users
{
	void *run;
	void *cleanup;
	void *event;                  // 0x8
	dword mask;                   // 0xc: a bit for each user
	s_request request;            // 0x10
	dword request_open;           // 0x160
	byte unknown_164[0x310 - 0x164];
};

struct s_user_state               // 0x48 bytes
{
	byte unknown_00[0x3c];
	s_team_info *info;            // 0x3c
	byte unknown_40[8];
};

struct s_service_name { const char *service; dword method; dword path; dword unknown_0c[2]; };   // the number of the service, not a text

struct c_title                    // which title the teams belong to
{
	dword value;

	dword get(dword title_id)
	{
		if (value == 0)
			value = title_id;
		return value;
	}
};

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_08[0xd0 - 8];
	s_user *users;                // 0xd0
	byte unknown_d4[0x13a8 - 0xd4];
	s_user_state states[4];       // 0x13a8
	byte unknown_14c8[0x1854 - 0x14c8];
	c_title team_title;           // 0x1854

	HRESULT function_3ae345(long id, long change_count, long changes, long groups, long flags, long event, long out);
	HRESULT function_3ae3c2(s_team_list *list, dword *count, s_user_id *teams);
	HRESULT function_3ae52a(s_member_list *list, dword *count, s_user_id *members);
	HRESULT function_3ae672(s_task *task);
	void function_3ae699(s_task *task);
	void function_3ae6bc(s_team_create *task);
	HRESULT function_3ae6fa(s_team_create *task);
	HRESULT function_3ae79c(const char *name, const s_team_properties *team);
	HRESULT function_3ae821(const s_team_entry *entry, s_team *team);
	HRESULT function_3ae913(const s_member_entry *entry, s_team_member *member);
	void function_3ae996(long user);
	HRESULT function_3ae9ae(dword mask, byte *buffer, dword *size);
	void function_3aeb54(long user, s_message *message);
	void function_3aeb6a(s_teams_task *task);
	HRESULT function_3aebbb(long user, s_team_properties *team, s_member_properties *properties, dword member_limit, void *event, s_team_create **out);
	HRESULT function_3aefe2(long user, s_user_id team, void *event, s_task **out);
	HRESULT function_3af139(long user, s_user_id team, s_user_id member, s_member_properties *properties, void *event, s_task **out);
	HRESULT function_3af2d3(long user, s_user_id team, s_user_id member, void *event, s_task **out);
	HRESULT function_3af467(long user, s_user_id owner, void *event, s_task **out);
	HRESULT function_3af5bc(s_team_list *list, s_user_id id, s_team *team);
	HRESULT function_3af63f(long user, s_user_id team, dword flags, void *event, s_task **out);

	s_user *function_3a0f6c();
	HRESULT function_3a596e(s_name_task *task, long, HRESULT *results);
	HRESULT function_3a5b82(word count, const wchar **names, word language, void *event, s_name_task **out);
	HRESULT function_3a5e69(const char *name, long user);
	void function_3a8ea5(long user, s_message **messages, dword *count);
	HRESULT function_3adc57(long, long, long, long, long);
	HRESULT function_3adde5(long, long, long, long);
	HRESULT function_3adf1f(long, long, long, long, long, long, long, long, long);
	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	void function_3b0670(void *task);
	void function_3c1f83(s_request *);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
	void function_3c64d5(s_task *task, HRESULT);
	HRESULT function_3c64e3(s_task *task);
	void function_3c65ae(s_task *task);
	void function_3c661e(s_task *task, s_service_name *service, void *event);
	dword function_3cfd65(void *online_id, long);
};

extern c_client *data_48480c;
extern const HRESULT data_465490[4];
extern s_service_name data_56b1f0;

#define ONLINE_DONE              0x1500f0     // the task is finished
#define ONLINE_NO_ROOM           0x80150001   // the buffer is too small
#define ONLINE_NOT_STARTED       0x80150005   // the library is not started
#define ONLINE_TEAMS_UNKNOWN     0x80152102   // the teams of the users have to be asked for first
#define ONLINE_TEAMS_FORBIDDEN   0x80154005   // the account has the flag no_teams
#define E_FAIL                   0x80004005
#define E_OUTOFMEMORY            0x8007000e
#define E_INVALIDARG             0x80070057

// the types of the requests
#define TEAMS_OF_USER 0x408
#define TEAM_MEMBERS 0x409
#define TEAM_CREATE 0x40a
#define TEAM_DELETE 0x40b
#define TEAM_REMOVE_MEMBER 0x40c
#define TEAM_SET_MEMBER 0x40e
#define TEAM_RECRUIT 0x40f                    // sent by the messages
#define TEAM_ANSWER 0x410                     // the same
#define TEAMS_FOR_REQUEST 0x411               // sent by teams_ask_step

#define MESSAGE_GAME_INVITE 3
#define MESSAGE_TEAM_RECRUIT 4
#define MESSAGE_HAS_TEAM 0x40                 // a flag of messages: the field team is filled in
#define TEAM_RECRUITS 1                       // a recruiting message of this team or member is here
#define TEAM_INVITES 2                        // a game invitation of it is here

HRESULT __stdcall function_3ae32b(long id, long seconds, long flags, long event, long out) { return data_48480c->function_3adc57(id, seconds, flags, event, out); }
HRESULT __stdcall function_3ae33a(long id, long seconds, long event, long out) { return data_48480c->function_3adde5(id, seconds, event, out); }

HRESULT c_client::function_3ae345(long id, long change_count, long changes, long groups, long flags, long event, long out)
{
	return function_3adf1f(id, change_count, changes, groups, 0, 0, flags, event, out);
}

HRESULT __stdcall function_3ae36a(long id, long change_count, long changes, long groups, long flags, long event, long out)
{
	return data_48480c->function_3ae345(id, change_count, changes, groups, flags, event, out);
}

long __stdcall function_3ae379(long type)
{
	switch (type)
	{
	case TEAMS_OF_USER:
	case TEAM_MEMBERS:
		return 1;
	case TEAM_CREATE:
	case TEAM_DELETE:
	case TEAM_REMOVE_MEMBER:
	case 0x40d:
	case TEAM_SET_MEMBER:
		return 0;
	case TEAM_RECRUIT:
		return 3;
	case TEAM_ANSWER:
		return 2;
	case TEAMS_FOR_REQUEST:
		return 4;
	}
	return 5;
}

HRESULT c_client::function_3ae3c2(s_team_list *list, dword *count, s_user_id *teams)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = list->result;
	if (SUCCEEDED(result))
	{
		dword n = 0;
		dword i, j;
		result = list->reply_data.result;
		if (SUCCEEDED(result))
		{
			n = list->reply_data.count;
			memset(teams, 0, n * sizeof(s_user_id));
			s_team_entry *entry = (s_team_entry *)list->reply_data.entries;
			memset(list->index, 0, sizeof(list->index));
			for (i = 0; i < n; i++)
			{
				teams[i].id = entry->id;
				list->index[i].id = entry->id;
				list->index[i].entry = entry;
				entry = (s_team_entry *)((byte *)entry + entry->name_size + entry->description_size + entry->motto_size + entry->url_size + entry->size + 0x1e);
			}
		}
		*count = n;
		if (n > 0)
		{
			long user = list->body->user;
			s_message *messages;
			dword message_count = 0;
			function_3a8ea5(user, &messages, &message_count);
			if (message_count > 0)
			{
				for (i = 0; i < n; i++)
				{
					for (j = 0; j < message_count; j++)
					{
						switch (messages[j].type)
						{
						case MESSAGE_GAME_INVITE:
							if ((messages[j].flags & MESSAGE_HAS_TEAM) && teams[i].id == messages[j].team)
								list->index[i].flags |= TEAM_INVITES;
							break;
						case MESSAGE_TEAM_RECRUIT:
							if (teams[i].id == messages[j].team)
								list->index[i].flags |= TEAM_RECRUITS;
							break;
						}
					}
				}
			}
		}
	}
	return result;
}

HRESULT c_client::function_3ae52a(s_member_list *list, dword *count, s_user_id *members)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = list->result;
	if (SUCCEEDED(result))
	{
		dword n = 0;
		dword i, j;
		result = list->reply_data.result;
		if (SUCCEEDED(result))
		{
			n = list->reply_data.count;
			memset(members, 0, n * sizeof(s_user_id));
			s_member_entry *entry = (s_member_entry *)list->reply_data.entries;
			memset(list->index, 0, sizeof(list->index));
			for (i = 0; i < n; i++)
			{
				members[i].id = entry->id;
				list->index[i].id = entry->id;
				list->index[i].entry = entry;
				entry = (s_member_entry *)((byte *)entry + entry->name_size + entry->size + 0x1b);
			}
		}
		*count = n;
		if (n > 0)
		{
			long user = list->body->user;
			s_message *messages;
			dword message_count = 0;
			function_3a8ea5(user, &messages, &message_count);
			if (message_count > 0)
			{
				for (i = 0; i < n; i++)
				{
					for (j = 0; j < message_count; j++)
					{
						switch (messages[j].type)
						{
						case MESSAGE_GAME_INVITE:
							if (members[i].id == messages[j].sender)
								list->index[i].flags |= TEAM_INVITES;
							break;
						case MESSAGE_TEAM_RECRUIT:
							if (members[i].id == messages[j].sender)
								list->index[i].flags |= TEAM_RECRUITS;
							break;
						}
					}
				}
			}
		}
	}
	return result;
}

HRESULT c_client::function_3ae672(s_task *task)
{
	HRESULT result = function_3c64e3(task);
	if (result != 0 && SUCCEEDED(result))
	{
		result = task->reply->result;
		if (result == 0)
			result = ONLINE_DONE;
	}
	return result;
}

void c_client::function_3ae699(s_task *task)
{
	if (task->body != 0)
	{
		function_3c20d2(task->body, 0x84);
		task->body = 0;
	}
}

void c_client::function_3ae6bc(s_team_create *task)
{
	if (task->names != 0)
	{
		function_3b0670(task->names);
		task->names = 0;
	}
	if (task->task != 0)
	{
		function_3c65ae(task->task);
		task->task = 0;
	}
	function_3c20d2(task, 0x808d);
}

HRESULT c_client::function_3ae6fa(s_team_create *task)
{
	HRESULT result = 0;
	switch (task->state)
	{
	case 0:
		result = function_3b065b(task->names);
		if (FAILED(result) && result != 0x80157102)     // after this failure the team is made without the check
			break;
		if (result == 0)
			break;
		{
			HRESULT results[4];
			if (function_3a596e(task->names, 4, results) == 1)
				for (dword i = 0; i < 4; i++)
					if (FAILED(results[i]))
						return data_465490[i];
		}
		function_3b0670(task->names);
		result = 0;
		task->names = 0;
		task->state = 1;
		break;
	case 1:
		result = function_3b065b(task->task);
		if (result != 0 && SUCCEEDED(result))
		{
			result = task->task->reply->result;
			if (result == 0)
				result = ONLINE_DONE;
		}
		break;
	}
	return result;
}

HRESULT c_client::function_3ae79c(const char *, const s_team_properties *team)
{
	HRESULT result = 0;
	if (team == 0 || wcslen(team->name) + 1 > 0x10
		|| team->description == 0 || wcslen(team->description) + 1 > 0x100
		|| team->motto == 0 || wcslen(team->motto) + 1 > 0x100
		|| team->url == 0 || wcslen(team->url) + 1 > 0x100
		|| team->size > 0x64 || (team->size > 0 && team->data == 0))
		result = E_INVALIDARG;
	return result;
}

HRESULT c_client::function_3ae821(const s_team_entry *entry, s_team *team)
{
	memset(team, 0, sizeof(*team));
	team->id.id = entry->id;
	const byte *data = entry->data;
	memcpy(team->properties.name, data, entry->name_size);
	data += entry->name_size;
	memcpy(team->properties.description, data, entry->description_size);
	data += entry->description_size;
	memcpy(team->properties.motto, data, entry->motto_size);
	data += entry->motto_size;
	memcpy(team->properties.url, data, entry->url_size);
	data += entry->url_size;
	team->properties.size = entry->size;
	memcpy(team->properties.data, data, entry->size);
	FileTimeToLocalFileTime(&entry->created, &team->created);
	team->members = entry->members;
	return 0;
}

HRESULT c_client::function_3ae913(const s_member_entry *entry, s_team_member *member)
{
	memset(member, 0, sizeof(*member));
	member->id.id = entry->id;
	const byte *data = entry->data;
	memcpy(member->name, data, entry->name_size);
	data += entry->name_size;
	member->privileges = entry->privileges;
	member->size = entry->size;
	memcpy(member->data, data, entry->size);
	member->joined = entry->joined;
	return 0;
}

void c_client::function_3ae996(long user)
{
	if (states[user].info != 0)
		states[user].info->valid = 0;
}

HRESULT c_client::function_3ae9ae(dword mask, byte *buffer, dword *size)
{
	HRESULT result = 0;
	byte *cursor = buffer;
	dword total;
	s_info_header *header;
	team_title.get(title_id);
	total = sizeof(s_info_header);
	if (*size < total)
		result = ONLINE_NO_ROOM;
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
		if (users[i].id != 0 && !(users[i].flags & 3) && (mask & (1 << i)))
		{
			s_team_info *info = states[i].info;
			if (info == 0)
			{
				s_team_info *fresh = (s_team_info *)function_3c20a0(sizeof(s_team_info), 0x80a6);
				if (fresh == 0)
					return E_OUTOFMEMORY;
				states[i].info = fresh;
				total += 0x54;
				result = *size < total ? ONLINE_NO_ROOM : ONLINE_TEAMS_UNKNOWN;
			}
			else if (info->valid)
			{
				if (info->count > 0)
				{
					word length = info->count * 8 + info->size + 12;
					total += length;
					if (total > *size)
						result = ONLINE_NO_ROOM;
					else
					{
						header->size += length;
						header->count++;
						((s_info_entry *)cursor)->id = users[i].id;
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
				result = *size < total ? ONLINE_NO_ROOM : ONLINE_TEAMS_UNKNOWN;
			}
		}
	}
	*size = total;
	return result;
}

void c_client::function_3aeb54(long user, s_message *message)
{
	if (message->type == MESSAGE_TEAM_RECRUIT)
		function_3ae996(user);
}

void c_client::function_3aeb6a(s_teams_task *task)
{
	if (task->request_open)
	{
		function_3c1f83(&task->request);
		memset(&task->request, 0, sizeof(task->request));
		task->request_open = 0;
	}
	function_3c20d2(task, 0xa5);
}

HRESULT __stdcall function_3aeba5(s_team_list *list, dword *count, s_user_id *teams) { return data_48480c->function_3ae3c2(list, count, teams); }
HRESULT __stdcall function_3aebb0(s_member_list *list, dword *count, s_user_id *members) { return data_48480c->function_3ae52a(list, count, members); }

HRESULT c_client::function_3aebbb(long user, s_team_properties *team, s_member_properties *properties, dword member_limit, void *event, s_team_create **out)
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
	HRESULT result = function_3a5e69("XOnlineTeamCreate", user);
	if (FAILED(result))
		goto done;
	its = &function_3a0f6c()[user];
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
	result = function_3ae79c("XOnlineTeamCreate", team);
	if (FAILED(result))
		goto done;

	create = (s_team_create *)function_3c20a0(sizeof(s_team_create), 0x808d);
	if (create == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	function_3b064a(create);
	create->run = &c_client::function_3ae6fa;
	create->cleanup = &c_client::function_3ae6bc;
	task = (s_create_task *)function_3c20a0(sizeof(s_create_task), 0x8086);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	function_3c661e(task, &data_56b1f0, event);
	task->release = &c_client::function_3ae699;
	task->tag = 0x8086;
	name_size = wcslen(team->name) * 2 + 2;
	description_size = wcslen(team->description) * 2 + 2;
	motto_size = wcslen(team->motto) * 2 + 2;
	url_size = wcslen(team->url) * 2 + 2;
	task->body_size = 0x3c + (word)name_size + team->size + properties->length + (word)description_size + (word)motto_size + (word)url_size;
	body = (s_team_body *)function_3c20a0(task->body_size, 0x84);
	task->body = body;
	if (body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	if (function_3cfd65(body->online_id, 0) != 6)
	{
		result = E_FAIL;
		goto done;
	}
	body->user = user;
	body->type = TEAM_CREATE;
	body->size = 0x1c;
	body->id = its->id;
	body->title_id = team_title.get(title_id);
	function_3c64d5(task, function_3ae379(body->type));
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
	create->state = 0;
	create->task = task;
	names[0] = team->name;
	names[1] = team->description;
	names[2] = team->motto;
	names[3] = team->url;
	result = function_3a5b82(4, names, (word)XGetLanguage(), event, &create->names);
	if (FAILED(result))
		goto done;
	function_3ae996(user);
	*out = create;
done:
	if (FAILED(result) && create != 0)
		function_3ae6bc(create);
	return result;
}

HRESULT c_client::function_3aefe2(long user, s_user_id team, void *event, s_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = function_3a5e69("XOnlineTeamDelete", user);
	if (SUCCEEDED(result))
	{
		s_user *users = function_3a0f6c();
		s_team_body *body;
		s_short_task *task = (s_short_task *)function_3c20a0(sizeof(s_short_task), 0x8088);
		if (task == 0)
			goto no_memory;
		function_3c661e(task, &data_56b1f0, event);
		task->run = &c_client::function_3ae672;
		task->release = &c_client::function_3ae699;
		task->tag = 0x8088;
		task->body_size = 0x34;
		body = (s_team_body *)function_3c20a0(task->body_size, 0x84);
		task->body = body;
		if (body == 0)
		{
no_memory:
			result = E_OUTOFMEMORY;
			goto done;
		}
		if (function_3cfd65(body->online_id, 0) != 6)
		{
			result = E_FAIL;
			goto done;
		}
		body->type = TEAM_DELETE;
		body->size = 0x14;
		body->user = user;
		body->id = users[user].id;
		body->team = team.id;
		body->title_id = team_title.get(title_id);
		function_3c64d5(task, function_3ae379(body->type));
		task->reply = (s_team_reply *)task->reply_data;
		task->reply_size = sizeof(task->reply_data);
		function_3ae996(user);
		*out = task;
done:
		if (FAILED(result) && task != 0)
			function_3ae699(task);
	}
	return result;
}

HRESULT c_client::function_3af139(long user, s_user_id team, s_user_id member, s_member_properties *properties, void *event, s_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = function_3a5e69("XOnlineTeamMemberSetProperties", user);
	if (SUCCEEDED(result))
	{
		s_user *users = function_3a0f6c();
		s_team_body *body;
		s_short_task *task = (s_short_task *)function_3c20a0(sizeof(s_short_task), 0x8089);
		if (task == 0)
			goto no_memory;
		function_3c661e(task, &data_56b1f0, event);
		task->run = &c_client::function_3ae672;
		task->release = &c_client::function_3ae699;
		task->tag = 0x8089;
		task->body_size = properties->length + 0x42;
		body = (s_team_body *)function_3c20a0(task->body_size, 0x84);
		task->body = body;
		if (body == 0)
		{
no_memory:
			result = E_OUTOFMEMORY;
			goto done;
		}
		if (function_3cfd65(body->online_id, 0) != 6)
		{
			result = E_FAIL;
			goto done;
		}
		body->type = TEAM_SET_MEMBER;
		body->size = 0x22;
		body->user = user;
		body->id = users[user].id;
		body->team = team.id;
		body->member = member.id;
		body->privileges = properties->privileges;
		body->title_id = team_title.get(title_id);
		function_3c64d5(task, function_3ae379(body->type));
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
			function_3ae699(task);
	}
	return result;
}

HRESULT c_client::function_3af2d3(long user, s_user_id team, s_user_id member, void *event, s_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = function_3a5e69("XOnlineTeamMemberRemove", user);
	if (SUCCEEDED(result))
	{
		s_user *its = function_3a0f6c();
		s_team_body *body;
		s_short_task *task = (s_short_task *)function_3c20a0(sizeof(s_short_task), 0x808a);
		if (task == 0)
			goto no_memory;
		function_3c661e(task, &data_56b1f0, event);
		task->run = &c_client::function_3ae672;
		task->release = &c_client::function_3ae699;
		task->tag = 0x808a;
		task->body_size = 0x3c;
		body = (s_team_body *)function_3c20a0(task->body_size, 0x84);
		task->body = body;
		if (body == 0)
		{
no_memory:
			result = E_OUTOFMEMORY;
			goto done;
		}
		if (function_3cfd65(body->online_id, 0) != 6)
		{
			result = E_FAIL;
			goto done;
		}
		body->type = TEAM_REMOVE_MEMBER;
		body->size = 0x1c;
		body->user = user;
		body->id = its[user].id;
		body->team = team.id;
		body->member = member.id;
		body->title_id = team_title.get(title_id);
		function_3c64d5(task, function_3ae379(body->type));
		task->reply = (s_team_reply *)task->reply_data;
		task->reply_size = sizeof(task->reply_data);
		for (dword i = 0; i < 4; i++)
		{
			if (users[i].id == member.id && !((users[i].flags ^ member.flags) & 3))
			{
				function_3ae996(i);
				break;
			}
		}
		*out = task;
done:
		if (FAILED(result) && task != 0)
			function_3ae699(task);
	}
	return result;
}

HRESULT c_client::function_3af467(long user, s_user_id owner, void *event, s_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = function_3a5e69("XOnlineTeamEnumerateByUserXUID", user);
	if (SUCCEEDED(result))
	{
		s_user *users = function_3a0f6c();
		s_team_body *body;
		s_team_list *task = (s_team_list *)function_3c20a0(sizeof(s_team_list), 0x808b);
		if (task == 0)
			goto no_memory;
		task->body_size = 0x38;
		task->body = (s_team_body *)function_3c20a0(task->body_size, 0x84);
		if (task->body == 0)
		{
no_memory:
			result = E_OUTOFMEMORY;
			goto done;
		}
		function_3c661e(task, &data_56b1f0, event);
		task->run = &c_client::function_3ae672;
		task->release = &c_client::function_3ae699;
		task->tag = 0x808b;
		body = task->body;
		if (function_3cfd65(body->online_id, 0) != 6)
		{
			result = E_FAIL;
			goto done;
		}
		body->type = TEAMS_OF_USER;
		body->size = 0x18;
		body->user = user;
		body->id = users[user].id;
		body->title_id = team_title.get(title_id);
		body->field_2c = 1;
		qword *its_owner = &body->owner;
		*its_owner = owner.id;
		function_3c64d5(task, function_3ae379(body->type));
		task->reply = &task->reply_data;
		task->reply_size = sizeof(task->reply_data);
		*out = task;
done:
		if (FAILED(result) && task != 0)
			function_3ae699(task);
	}
	return result;
}

HRESULT c_client::function_3af5bc(s_team_list *list, s_user_id id, s_team *team)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = list->result;
	if (SUCCEEDED(result))
	{
		dword count = list->reply_data.count;
		result = E_FAIL;
		for (dword i = 0; i < count; i++)
		{
			if (list->index[i].id == id.id)
			{
				result = function_3ae821(list->index[i].entry, team);
				team->flags = list->index[i].flags;
				break;
			}
		}
	}
	return result;
}

HRESULT c_client::function_3af63f(long user, s_user_id team, dword flags, void *event, s_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = function_3a5e69("XOnlineTeamMembersEnumerate", user);
	if (SUCCEEDED(result))
	{
		s_user *users = function_3a0f6c();
		s_team_body *body;
		s_member_list *task = (s_member_list *)function_3c20a0(sizeof(s_member_list), 0x808c);
		if (task == 0)
			goto no_memory;
		function_3c661e(task, &data_56b1f0, event);
		task->run = &c_client::function_3ae672;
		task->release = &c_client::function_3ae699;
		task->tag = 0x808c;
		task->body_size = 0x38;
		body = (s_team_body *)function_3c20a0(task->body_size, 0x84);
		task->body = body;
		if (body == 0)
		{
no_memory:
			result = E_OUTOFMEMORY;
			goto done;
		}
		if (function_3cfd65(body->online_id, 0) != 6)
		{
			result = E_FAIL;
			goto done;
		}
		body->team = team.id;
		body->type = TEAM_MEMBERS;
		body->size = 0x18;
		body->user = user;
		body->id = users[user].id;
		body->title_id = team_title.get(title_id);
		body->field_34 = flags & 1;
		function_3c64d5(task, function_3ae379(body->type));
		task->reply = (s_team_reply *)&task->reply_data;
		task->reply_size = sizeof(task->reply_data);
		*out = task;
done:
		if (FAILED(result) && task != 0)
			function_3ae699(task);
	}
	return result;
}
