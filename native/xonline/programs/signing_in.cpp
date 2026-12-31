// The programs that sign in: they start the library, take accounts from the disk, and call the task of the logon until the console is logged on, or not.
// The made-up servers are in native/xonline/tests; what they answer differs from run to run. Begin with signing_in.
#include "made_up_service.h"
#include "network_functions.h"

static const dword k_services[] = { k_service_matches, k_service_stats, k_service_content, k_service_signatures };
static const dword k_service_places_used = sizeof(k_services) / sizeof(k_services[0]);

static void note_players()
{
	const s_user *users = XOnlineGetLogonUsers();
	if (users == 0)
		note("nobody is logged on");
	for (dword i = 0; users != 0 && i < k_most_users; i++)
		if (users[i].id != 0)
			note("player %u: %x, %s, result %x, flags %x", i, (dword)users[i].id, users[i].name, users[i].result, users[i].flags);
}

// Notes who is logged on, what the logon has brought for each service, and how the home router treats other consoles.
static void note_logon()
{
	note_players();
	for (dword id = 1; id < k_service_count; id++)
	{
		s_service_info info;
		memset(&info, 0, sizeof(info));
		HRESULT result = XOnlineGetServiceInfo(id, &info);
		if (result != k_online_service_not_wanted)
			note("service %u: %x, port %u", id, result, info.port);
	}
	note("XOnlineGetNatType: %u", XOnlineGetNatType());
}

// signing_in: signs in, out, and in again. The second time the account of the console and the tickets are on the disk.
void signing_in()
{
	start_with_accounts();
	for (long i = 0; i < 2; i++)
	{
		if (sign_in(1, k_services, k_service_places_used))
			note_logon();
		sign_out();
	}
	note_players();
	stop_all();
}

// Lets only the second one of two players stay, in the place that is given.
static void keep_second_player(dword place)
{
	s_user users[k_most_users];
	long results[k_most_users];
	s_logon_task *change;
	note_players();
	memset(users, 0, sizeof(users));
	users[place] = g_accounts[1];
	HRESULT result = XOnlineChangeLogonUsers(users, g_logon_event, &change);
	note("XOnlineChangeLogonUsers: %x", result);
	if (result == 0)
	{
		// a game calls both tasks. The one of the change says first that the new tickets are in use, then that all is done
		dword last = 0;
		while ((result = XOnlineTaskContinue(change)) == 0 || result == k_online_users_changing)
		{
			if (result != 0 && last == 0)
				note("the change: %x", last = result);
			XOnlineTaskContinue(g_logon);
			Sleep(20);
		}
		result = XOnlineChangeLogonUsersTaskGetResults(change, results);
		note("the change: %x, results %x", result, results[place]);
		close_task(change);
	}
	note_players();
}

// changing_players: two players sign in, then only the second one stays. At the end the server ends the connection.
void changing_players()
{
	start_with_accounts();
	if (sign_in(2, k_services, k_service_places_used))
	{
		HRESULT result;
		keep_second_player(1);
		note("the logon goes on: %x", run_task(g_logon, g_logon_event, 1));
		while ((result = XOnlineTaskContinue(g_logon)) == k_online_logged_on)
			Sleep(500);
		note("the end of it: %x, %x", result, XOnlineLogonTaskGetResults(g_logon));
	}
	sign_out();
	stop_all();
}

// changing_places: the second player takes the place of the first one, while the list of the messages for this player is still on its way.
void changing_places()
{
	static const dword k_message_services[] = { k_service_messages };
	start_with_accounts();
	if (sign_in(2, k_message_services, 1))
	{
		static s_message_summary list[k_most_messages];
		dword count = 0;
		add_task("the logon", g_logon, 0);
		play(10);                                      // the library asks for the list
		keep_second_player(0);
		play(300);
		HRESULT result = XOnlineMessageEnumerate(0, list, &count);
		note("the messages of player 0: %x, %u", result, count);
		for (dword i = 0; SUCCEEDED(result) && i < count; i++)
			note("message %u from %s", list[i].number, list[i].name);
	}
	sign_out();
	stop_all();
}

// guests: player two was here last, and so stands first in the list the next time. Then this player signs in together with a guest, who has no account and
// plays on that of player two. A guest alone is refused.
void guests()
{
	s_user players[k_most_users];
	start_with_accounts();
	list_accounts();
	memset(players, 0, sizeof(players));
	players[0] = g_accounts[1];
	sign_in_as(players, k_services, k_service_places_used);
	sign_out();

	list_accounts();
	players[1] = guest_of(&g_accounts[0]);
	players[0].id = 0;
	sign_in_as(players, k_services, k_service_places_used);
	CloseHandle(g_logon_event);
	players[0] = g_accounts[0];
	if (sign_in_as(players, k_services, k_service_places_used))
	{
		note_players();
		add_task("the logon", g_logon, 0);
		note("XOnlineNotificationSetState: %x", XOnlineNotificationSetState(0, k_friend_online | k_friend_joinable, 0, 0, 0));
		play(50);
	}
	sign_out();
	stop_all();
}

static void note_port()
{
	s_network_state state;
	network_get_state(&state);
	note("should the router pass on a port? %d", state.port_is_wanted);
}

// home_router: signs in with an address that the home router's network lends. Then the library asks the router to pass a port on to this console, beside
// the first steps of the logon. The second logon need not ask again.
void home_router()
{
	start_with_a_lease();
	start_client();
	put_accounts();
	note_port();
	for (long i = 0; i < 2; i++)
	{
		if (sign_in(1, k_services, k_service_places_used))
			note_logon();
		sign_out();
		note_port();
	}
	stop_all();
}
