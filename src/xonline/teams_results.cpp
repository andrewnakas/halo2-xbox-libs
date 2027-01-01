// Online library: reading the lists of teams and members that teams_list_start and teams_list_members_start (teams_requests.cpp) have
// asked for. For each of the two lists the title first takes the ids of all (teams_get_list, teams_get_members), then the details of
// one (teams_get_details, teams_get_member_details). The first call also makes the index that the second one searches: without it
// nothing is found.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

extern "C"
{
	int __stdcall FileTimeToLocalFileTime(const void *, void *);
}

// s_team.flags, s_team_member.flags
#define k_team_recruits 1                       // a recruiting message of this team or member is here
#define k_team_invites 2                        // a game invitation of it is here
#define k_team_member_4 4                       // The game reads this as an outgoing clan invitation and k_team_recruits as an incoming one.

#pragma pack(push, 1)
struct s_team                     // 0x6a2 bytes, what the game reads
{
	s_user_id id;
	s_team_properties properties; // 0xc
	dword flags;                  // 0x692: k_team_..
	s_time created;               // 0x696
	dword members;                // 0x69e
};
CHECK_SIZE(s_team, 0x6a2);
#pragma pack(pop)

// Copies the ids of the teams of a user. Notes for each team whether the user who has asked for the list has a message in which it recruits
// or invites to a game. `teams` must have room for all, eight at most, which is not checked. Returns the error of the task, and then nothing
// is written, or that of the server, and then *count is 0.
// @retail 0x3ae3c2
HRESULT c_client::teams_get_list(s_team_list *list, dword *count, s_user_id *teams)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result = list->result;
	if (SUCCEEDED(result))
	{
		dword n = 0;
		dword i, j;
		result = list->reply_data.result;
		if (SUCCEEDED(result))
		{
			// the ids, and the index of the entries, whose length varies
			n = list->reply_data.count;
			memset(teams, 0, n * sizeof(s_user_id));
			s_team_entry *entry = (s_team_entry *)list->reply_data.entries;
			memset(list->index, 0, sizeof(list->index));
			for (i = 0; i < n; i++)
			{
				teams[i].id = entry->id;
				list->index[i].id = entry->id;
				list->index[i].entry = entry;
				entry = (s_team_entry *)((byte *)entry + entry->name_size + entry->description_size + entry->motto_size + entry->url_size
					+ entry->size + sizeof(s_team_entry) - sizeof(entry->data));
			}
		}
		*count = n;
		if (n > 0)
		{
			// mark the teams from which the user has a message
			long user = ((s_team_body *)list->body)->user;
			s_message *messages;
			dword message_count = 0;
			messages_get_list(user, &messages, &message_count);
			if (message_count > 0)
			{
				for (i = 0; i < n; i++)
				{
					for (j = 0; j < message_count; j++)
					{
						switch (messages[j].type)
						{
						case k_message_game_invite:
							if ((messages[j].flags & k_message_about_team) && teams[i].id == messages[j].context)
								list->index[i].flags |= k_team_invites;
							break;
						case k_message_team_recruit:
							if (teams[i].id == messages[j].context)
								list->index[i].flags |= k_team_recruits;
							break;
						}
					}
				}
			}
		}
	}
	return result;
}

// Copies the ids of the members of a team. Notes for each member whether the user who has asked for the list has a message in which the
// member recruits for a team or invites to a game. `members` must have room for all, 100 at most, which is not checked. Returns the same
// errors as for the teams.
// @retail 0x3ae52a
HRESULT c_client::teams_get_members(s_member_list *list, dword *count, s_user_id *members)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result = list->result;
	if (SUCCEEDED(result))
	{
		dword n = 0;
		dword i, j;
		result = list->reply_data.result;
		if (SUCCEEDED(result))
		{
			// the same steps as in teams_get_list
			n = list->reply_data.count;
			memset(members, 0, n * sizeof(s_user_id));
			s_member_entry *entry = (s_member_entry *)list->reply_data.entries;
			memset(list->index, 0, sizeof(list->index));
			for (i = 0; i < n; i++)
			{
				members[i].id = entry->id;
				list->index[i].id = entry->id;
				list->index[i].entry = entry;
				entry = (s_member_entry *)((byte *)entry + entry->name_size + entry->size + sizeof(s_member_entry) - sizeof(entry->data));
			}
		}
		*count = n;
		if (n > 0)
		{
			// mark the members from whom the user has a message
			long user = ((s_team_body *)list->body)->user;
			s_message *messages;
			dword message_count = 0;
			messages_get_list(user, &messages, &message_count);
			if (message_count > 0)
			{
				for (i = 0; i < n; i++)
				{
					for (j = 0; j < message_count; j++)
					{
						switch (messages[j].type)
						{
						case k_message_game_invite:
							if (members[i].id == messages[j].sender)
								list->index[i].flags |= k_team_invites;
							break;
						case k_message_team_recruit:
							if (members[i].id == messages[j].sender)
								list->index[i].flags |= k_team_recruits;
							break;
						}
					}
				}
			}
		}
	}
	return result;
}

// Copies a team from the answer of the server into the form for the title. Always returns 0; the sizes are not checked.
// @retail 0x3ae821
HRESULT c_client::teams_unpack_team(const s_team_entry *entry, s_team *team)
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
	// only here the time becomes a local one, not for a member
	FileTimeToLocalFileTime(&entry->created, &team->created);
	team->members = entry->members;
	return 0;
}

// Copies a member from the answer of the server into the form for the title. Always returns 0; the sizes are not checked.
// @retail 0x3ae913
HRESULT c_client::teams_unpack_member(const s_member_entry *entry, s_team_member *member)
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

// Copies the team IDs and builds the index that XOnlineTeamGetDetails needs (public entry).
// @retail 0x3aeba5
extern "C" HRESULT __stdcall XOnlineTeamEnumerateGetResults(s_team_list *list, dword *count, s_user_id *teams)
{
	return g_online_client->teams_get_list(list, count, teams);
}

// Copies the member IDs and builds the index that XOnlineTeamMemberGetDetails needs (public entry).
// @retail 0x3aebb0
extern "C" HRESULT __stdcall XOnlineTeamMembersEnumerateGetResults(s_member_list *list, dword *count, s_user_id *members)
{
	return g_online_client->teams_get_members(list, count, members);
}

// Copies one team of a list. Returns E_FAIL if it is not in the index, or the error of the task.
// @retail 0x3af5bc
HRESULT c_client::teams_get_details(s_team_list *list, s_user_id id, s_team *team)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result = list->result;
	if (SUCCEEDED(result))
	{
		dword count = list->reply_data.count;
		result = E_FAIL;
		for (dword i = 0; i < count; i++)
		{
			if (list->index[i].id == id.id)
			{
				result = teams_unpack_team(list->index[i].entry, team);
				team->flags = list->index[i].flags;
				break;
			}
		}
	}
	return result;
}

// Copies one member of a list. Returns E_FAIL if the id is not in the index, or the error of the task.
// @retail 0x3af799
HRESULT c_client::teams_get_member_details(s_member_list *list, s_user_id id, s_team_member *member)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result = list->result;
	if (SUCCEEDED(result))
	{
		dword count = list->reply_data.count;
		result = E_FAIL;
		for (dword i = 0; i < count; i++)
		{
			if (list->index[i].id == id.id)
			{
				result = teams_unpack_member(list->index[i].entry, member);
				member->flags = list->index[i].flags;
				if (list->index[i].entry->suppress_member_flag_4 == 0)
					member->flags |= k_team_member_4;
				break;
			}
		}
	}
	return result;
}

// Copies a team's details or returns E_FAIL if its ID is absent from the index built by XOnlineTeamEnumerateGetResults.
// @retail 0x3afc50
extern "C" HRESULT __stdcall XOnlineTeamGetDetails(s_team_list *list, s_user_id id, s_team *team)
{
	return g_online_client->teams_get_details(list, id, team);
}

// Copies a member's details or returns E_FAIL if the member is missing from the index built by the enumeration results call.
// @retail 0x3afca3
extern "C" HRESULT __stdcall XOnlineTeamMemberGetDetails(s_member_list *list, s_user_id id, s_team_member *member)
{
	return g_online_client->teams_get_member_details(list, id, member);
}
