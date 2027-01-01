// The program about the arbitration: a server collects what each console says about the end of a round. The console makes a number for the round, registers
// for it, asks for more time, and reports: once only changes of statistics, of every kind there is, then the consoles and users without statistics.
#include "made_up_service.h"
#include "network_functions.h"

// The records that a game gives to XOnlineArbitrationReport; the library has them only in stats_changes.cpp and arbitration.cpp. A change is of one kind, and
// all numbers behind that are named after the kind that uses them.
#pragma pack(push, 4)
struct s_round { qword session, round; };
struct s_change_value { long type; dword pad_4; union { dword value; qword value64; const wchar *text; }; dword unknown_10[2]; };
struct s_change
{
	word kind;
	dword pad_4;
	union
	{
		struct { dword count; s_change_value *values; } list;
		struct { s_user_id user; dword board, condition, count; s_stats_column *columns; } user;
		struct { s_user_id users[4]; dword board, condition, count; s_stats_column *columns; } team;
		struct { s_user_id first, second; dword board, condition; qword values[3]; } pair;
		struct { s_user_id first[4], second[4]; dword board, condition; qword values[3]; } teams;
		struct { s_user_id user; dword board; byte test; dword pad_1c; s_stats_column column; } user_test;
		struct { s_user_id users[4]; dword board; byte test; s_stats_column column; } team_test;
	};
};
struct s_reported_group { const char *text; byte machine_count; const s_console_address *machines; byte user_count; const s_user_id *users; };
struct s_reported { byte machine_count; const s_console_address *machines; const s_reported_group *groups[3]; };
#pragma pack(pop)
CHECK_SIZE(s_change, 0x88);
CHECK_SIZE(s_change_value, 0x18);

struct s_arbitration_task;
static const dword k_services[] = { k_service_arbitration };
static const qword k_session = 0x1234567801020304LL;
static const qword k_one_and_a_half = 0x3ff8000000000000LL;          // as a double
static const long k_all_flags = 0x2f;                  // of XOnlineArbitrationRegister, but for 0x10, for which teams.cpp has a run
static const dword k_with_changes = 1;                 // a flag of XOnlineArbitrationReport
static s_round g_round;
static s_arbitration_task *g_task;                     // of the present request
#define ROUND ((const s_round_id *)&g_round)

static void set(s_stats_column *column, word id, long type, qword value)
{
	memset(column, 0, sizeof(*column));
	column->id = id;
	column->type = type;
	column->value64 = value;
}

enum { k_change_count = 7, k_value_count = 8 };
static s_change g_changes[k_change_count];
static s_change_value g_values[k_value_count];
static s_stats_column g_columns[4];

// Fills in one change of each kind: a player, a team, two players, two teams, a test of either, and one with a list of values of all types.
static void make_changes()
{
	memset(g_changes, 0, sizeof(g_changes));
	set(&g_columns[0], 1, _column_dword, 77);
	set(&g_columns[1], 2, _column_qword, 0x1234567801020304LL);
	set(&g_columns[2], 3, _column_double, k_one_and_a_half);
	set(&g_columns[3], 4, _column_empty, 0);

	g_changes[0].kind = 0x8001;
	g_changes[0].user.user = user(k_player_one);
	g_changes[0].user.board = 1;
	g_changes[0].user.condition = 5;                   // counts only if the fifth change, a test, is good
	g_changes[0].user.count = 4;
	g_changes[0].user.columns = g_columns;

	g_changes[1].kind = 0x8002;                        // the members of a team go out in rising order
	g_changes[1].team.users[0] = user(k_boris);
	g_changes[1].team.users[1] = user(k_player_one);
	g_changes[1].team.users[2] = user(k_anna);
	g_changes[1].team.board = 2;
	g_changes[1].team.count = 1;
	g_changes[1].team.columns = g_columns;

	g_changes[2].kind = 0x8005;
	g_changes[2].pair.first = user(k_player_one);
	g_changes[2].pair.second = user(k_anna);
	g_changes[2].pair.board = 3;
	g_changes[2].pair.values[0] = k_one_and_a_half;

	g_changes[3].kind = 0x8006;
	g_changes[3].teams.first[0] = user(k_anna);
	g_changes[3].teams.first[1] = user(k_player_one);
	g_changes[3].teams.second[0] = user(k_boris);
	g_changes[3].teams.board = 4;
	g_changes[3].teams.values[2] = k_one_and_a_half;

	g_changes[4].kind = 0x8007;
	g_changes[4].user_test.user = user(k_player_one);
	g_changes[4].user_test.board = 1;
	g_changes[4].user_test.test = 4;
	g_changes[4].user_test.column = g_columns[0];

	g_changes[5].kind = 0x8008;
	g_changes[5].team_test.users[0] = user(k_anna);
	g_changes[5].team_test.board = 2;
	g_changes[5].team_test.test = 6;
	g_changes[5].team_test.column = g_columns[1];

	memset(g_values, 0, sizeof(g_values));
	for (long i = 0; i < k_value_count; i++)           // nothing, 8 bits, 16, 32, 64, a double, a text, a user
	{
		g_values[i].type = i;
		g_values[i].value64 = i == 5 ? k_one_and_a_half : k_player_one;
	}
	g_values[6].text = k_foreign_text;
	g_changes[6].kind = 9;
	g_changes[6].list.count = k_value_count;
	g_changes[6].list.values = g_values;
}

// Asks for something until it works, at most three times, as a game would.
#define TRY(what, call) \
	for (long tries = 0; tries < 3 && finish(what, call, &g_task) != k_online_done; tries++) \
		close_request(&g_task); \
	close_request(&g_task)

void rounds()
{
	if (start_signed_in(k_services, 1))
	{
		g_round.session = k_session;
		note("XOnlineArbitrationCreateRoundID: %x", XOnlineArbitrationCreateRoundID(&g_round.round));
		note_bytes("the round", &g_round, sizeof(g_round));
		TRY("XOnlineArbitrationRegister", XOnlineArbitrationRegister(ROUND, 600, k_all_flags, g_logon_event, &g_task));
		TRY("XOnlineArbitrationExtendRound", XOnlineArbitrationExtendRound(ROUND, 120, g_logon_event, &g_task));

		make_changes();
		TRY("XOnlineArbitrationReport", XOnlineArbitrationReport(ROUND, k_change_count, g_changes, 0, k_with_changes, g_logon_event, &g_task));

		s_console_address own;
		s_user_id users[2] = { user(k_player_one), user(k_anna) };
		XNetGetTitleXnAddr(&own);
		s_reported_group left = { "left before the end", 1, &own, 1, &users[1] }, stayed = { 0, 0, 0, 2, users };
		s_reported reported = { 1, &own, { &left, 0, &stayed } };
		TRY("XOnlineArbitrationReport", XOnlineArbitrationReport(ROUND, 0, 0, (const s_groups *)&reported, 0, g_logon_event, &g_task));
	}
	stop_signed_in();
}
