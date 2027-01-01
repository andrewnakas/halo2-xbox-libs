// The program about teams. The player makes a team, once with a text that the server does not allow, asks two others to join, and looks at the lists of the
// teams and of the members. A round is registered with the teams of the player. Then Anna gets new rights and the player removes Carla.
// The player accepts another team's invitation and deletes the first team. Begin with teams.
#include "made_up_service.h"

// The record of a team as the game gets it; the library has it only in teams_results.cpp.
#pragma pack(push, 1)
struct s_team_of_the_game { s_user_id id; s_team_properties properties; dword flags; s_time created; dword members; };
#pragma pack(pop)
CHECK_SIZE(s_team_of_the_game, 0x6a2);

struct s_team;
struct s_team_create;
struct s_round_id;
static const dword k_services[] = { k_service_teams, k_service_texts, k_service_messages, k_service_arbitration };
const long k_with_teams = 0x10;                        // a flag of XOnlineArbitrationRegister
const long k_yes = 1;
static void *g_task;              // of the present request
#define TASK(kind) ((kind **)&g_task)

static void copy_text(wchar *to, const char *from)
{
	while ((*to++ = (byte)*from++) != 0)
		;
}

static void make_team(const char *motto)
{
	static s_team_properties team;
	s_member_properties owner = { 0xff, 2, { 7, 8 } };
	memset(&team, 0, sizeof(team));
	copy_text(team.name, "the reds");
	copy_text(team.description, "for all who like red");
	copy_text(team.motto, motto);
	copy_text(team.url, "reds.example");
	team.size = 5;
	memcpy(team.data, "colors", 5);
	finish("XOnlineTeamCreate", XOnlineTeamCreate(0, &team, &owner, 16, g_logon_event, TASK(s_team_create)), &g_task);
	close_request(&g_task);
}

// Each text of a team as long as it may be, and one letter longer, and as much data as there may be, and a byte more. The requests are closed at once, so that
// none of these teams comes to the server.
static void try_lengths()
{
	static s_team_properties team;
	s_member_properties owner = { 0xff, 0, { 0 } };
	wchar *const texts[] = { team.name, team.description, team.motto, team.url };
	for (dword i = 0; i < 5; i++)
		for (dword more = 0; more < 2; more++)
		{
			memset(&team, 0, sizeof(team));
			dword longest = i == 0 ? sizeof(team.name) / sizeof(wchar) - 1 : sizeof(team.motto) / sizeof(wchar) - 1;
			if (i < 4)
				for (dword at = 0; at < longest + more; at++)
					texts[i][at] = 'x';
			else
				team.size = (word)(sizeof(team.data) + more);
			note("text %u with %u more: %x", i, more, XOnlineTeamCreate(0, &team, &owner, 16, g_logon_event, TASK(s_team_create)));
			close_request(&g_task);
		}
}

// Lists the teams of the player and notes each. Returns the last one.
static s_user_id note_teams()
{
	static s_team_of_the_game team;
	s_user_id teams[8], last = { 0, 0 };
	dword count = 0;
	if (SUCCEEDED(finish("XOnlineTeamEnumerateByUserXUID", XOnlineTeamEnumerateByUserXUID(0, user(k_player_one), g_logon_event, TASK(s_service_task)), &g_task)))
	{
		note("XOnlineTeamEnumerateGetResults: %x", XOnlineTeamEnumerateGetResults((s_team_list *)g_task, &count, teams));
		note("teams: %u", count);
	}
	for (dword i = 0; i < count; i++)
	{
		last = teams[i];
		note("XOnlineTeamGetDetails: %x", XOnlineTeamGetDetails((s_team_list *)g_task, teams[i], (s_team *)&team));
		note("team %x has %u members, flags %x", (dword)team.id.id, team.members, team.flags);
		note_digest("all of it", &team, sizeof(team));
		note_bytes("its name", team.properties.name, sizeof(team.properties.name));
	}
	close_request(&g_task);
	return last;
}

static void note_members(s_user_id team)
{
	s_user_id members[16];
	dword count = 0;
	if (SUCCEEDED(finish("XOnlineTeamMembersEnumerate", XOnlineTeamMembersEnumerate(0, team, 1, g_logon_event, TASK(s_service_task)), &g_task)))
	{
		note("XOnlineTeamMembersEnumerateGetResults: %x", XOnlineTeamMembersEnumerateGetResults((s_member_list *)g_task, &count, members));
		note("members: %u", count);
	}
	for (dword i = 0; i < count; i++)
	{
		s_team_member member;
		note("XOnlineTeamMemberGetDetails: %x", XOnlineTeamMemberGetDetails((s_member_list *)g_task, members[i], &member));
		note("%s, %x: rights %x, flags %x", member.name, (dword)member.id.id, member.privileges, member.flags);
		note_bytes("the data", member.data, member.size);
	}
	close_request(&g_task);
}

// A request that has no more than a result.
#define REQUEST(what, call) \
	finish(what, call, &g_task); \
	close_request(&g_task)

// Signs in with player one and a guest of this player. A guest has no teams.
static bool start_with_a_guest()
{
	s_user players[k_most_users];
	start_with_accounts();
	list_accounts();
	memset(players, 0, sizeof(players));
	players[0] = g_accounts[0];
	players[1] = guest_of(&g_accounts[0]);
	bool good = sign_in_as(players, k_services, 4);
	if (good)
		add_task("the logon", g_logon, 0);
	return good;
}

void teams()
{
	if (start_with_a_guest())
	{
		s_member_properties rights = { 3, 2, { 1, 2 } };
		static const qword k_round[2] = { 0x1234567801020304LL, 5 };
		play(100);                                     // allow time for the messages to arrive
		try_lengths();
		make_team("a forbidden word");
		make_team("always forward");
		s_user_id team = note_teams();
		REQUEST("XOnlineTeamMemberRecruit", XOnlineTeamMemberRecruit(0, team, user(k_anna), &rights, 0, g_logon_event, TASK(s_message_task)));
		REQUEST("XOnlineTeamMemberRecruitByName", XOnlineTeamMemberRecruitByName(0, team, "carla", &rights, 0, g_logon_event, TASK(s_message_task)));
		note_members(team);
		REQUEST("XOnlineArbitrationRegister", XOnlineArbitrationRegister((const s_round_id *)k_round, 600, k_with_teams, g_logon_event, TASK(s_arbitration_task)));
		rights.privileges = 0x11;
		REQUEST("XOnlineTeamMemberSetProperties", XOnlineTeamMemberSetProperties(0, team, user(k_anna), &rights, g_logon_event, TASK(s_service_task)));
		REQUEST("XOnlineTeamMemberRemove", XOnlineTeamMemberRemove(0, team, user(k_carla), g_logon_event, TASK(s_service_task)));
		note_members(team);
		REQUEST("XOnlineTeamMemberAnswerRecruit", XOnlineTeamMemberAnswerRecruit(0, user(0x9001), k_yes, g_logon_event, TASK(s_message_task)));
		REQUEST("the same to a team that has not asked", XOnlineTeamMemberAnswerRecruit(0, user(0x9999), k_yes, g_logon_event, TASK(s_message_task)));
		REQUEST("XOnlineTeamDelete", XOnlineTeamDelete(0, team, g_logon_event, TASK(s_service_task)));
		note_teams();
	}
	stop_signed_in();
}
