// The program about small questions to the service: a search with a question of the game's own, the names of games, and feedback about other players.
#include "made_up_service.h"

struct s_feedback_text;
struct s_feedback_task;
const dword k_service_searches = 13;                   // k_service_query in src/xonline/query.cpp
static const dword k_services[] = { k_service_searches, k_service_texts, k_service_feedback };

// Looks for something by a number, a text and some bytes. Each row of the answer has a number, a text and bytes, too.
static void search()
{
	static const byte k_bytes[] = { 1, 2, 3, 4, 5 };
	static const s_query_column k_columns[3] = { { k_query_number | 1, 0 }, { k_query_text | 2, 12 }, { k_query_bytes | 3, 6 } };
	s_query_attribute attributes[4];
	s_search_task *task = 0;
	byte found[256];
	memset(attributes, 0, sizeof(attributes));
	attributes[0].id = k_query_number | 1;
	attributes[0].value = 77;
	attributes[1].id = k_query_text | 2;
	attributes[1].text = k_foreign_text;
	attributes[2].id = k_query_bytes | 3;
	attributes[2].data = k_bytes;
	attributes[2].size = sizeof(k_bytes);
	attributes[3].id = k_query_null | 4;               // does not go out
	finish("XOnlineQuerySearch", XOnlineQuerySearch(1, 2, 3, 4, 3, k_columns, 4, attributes, g_logon_event, &task), &task);
	for (dword size = 10; ; )                          // the first time with too little room
	{
		dword total = 0, rows = 0;
		HRESULT result = XOnlineQuerySearchGetResults(task, &total, &rows, &size, found);
		note("XOnlineQuerySearchGetResults: %x, %u of %u rows, %u bytes", result, rows, total, size);
		if (size > sizeof(found) || rows == 0 && result != 0x8007007a)
			break;
		if (rows != 0)
		{
			note_bytes("the first row", found, 40);
			note_bytes("the second row", found + 40, 40);
			break;
		}
	}
	close_request(&task);
}

// Asks for the names of three games until they are there. The first question for a name only notes that it is wanted.
static void ask_for_names()
{
	static const dword k_titles[] = { 0x12345678, 0x11112222, 0x12349999 };
	wchar name[40];
	for (long i = 0; i < 2; i++)
	{
		for (long j = 0; j < 3; j++)
		{
			note("XOnlineFriendsGetTitleName: %x", XOnlineFriendsGetTitleName(k_titles[j], 1, 40, name));
			note_bytes("the name", name, lstrlenW(name) * sizeof(wchar));
		}
		play(200);
	}
	for (long j = 0; j < 3; j++)
		note("%x is this game: %d, is of the same publisher: %d", k_titles[j], XOnlineTitleIdIsSameTitle(k_titles[j]), XOnlineTitleIdIsSamePublisher(k_titles[j]));
}

static void send_feedback(dword about, dword kind, const wchar *text)
{
	s_feedback_task *task = 0;
	finish("XOnlineFeedbackSend", XOnlineFeedbackSend(0, user(about), kind, (const s_feedback_text *)&text, g_logon_event, &task), &task);
	close_request(&task);
}

// Asks twice, gives feedback, and asks for the names of games. Then the library begins anew, and has the names from the disk.
void questions()
{
	if (start_signed_in(k_services, 3))
	{
		search();
		search();
		begin_friends(0);                              // the task of the friends also looks for the names
		ask_for_names();
		send_feedback(k_anna, 2, k_foreign_text);
		send_feedback(k_anna, 2, k_foreign_text);      // the library does not send the same once more
		send_feedback(k_anna, 3, 0);
		end_friends();
		sign_out();
		stop_client();
		start_client();
		if (sign_in(1, k_services, 3))
		{
			add_task("the logon", g_logon, 0);
			begin_friends(0);
			ask_for_names();
			end_friends();
		}
	}
	stop_signed_in();
}
