// The programs about messages between players. The first one lists those that wait, writes one with a text, a file and some values, and sends it to two
// players, one of whom is the player itself. So the message comes back like any other: a notice tells of it, its details are read, and the file is fetched.
// The player asks to delete the last message twice and message 1 once. The second one sends messages with a greeting that was spoken. Begin with messages.
#include "made_up_service.h"

static const dword k_services[] = { k_service_messages, k_service_storage };
#define KEY(type, id) ((word)((type) << 8 | (id)))
// What the message has: the text with its language has a fixed meaning, for which the library has a list of keys. The others are the game's own.
extern word g_online_message_keys_common[];
#define TEXT_KEY g_online_message_keys_common[3]
#define LANGUAGE_KEY g_online_message_keys_common[4]
static const word k_score = KEY(k_attribute_qword, 1), k_rank = KEY(k_attribute_word, 2), k_won = KEY(k_attribute_bool, 3), k_bytes = KEY(k_attribute_blob, 4),
	k_film = KEY(k_attribute_file, 5);
static const wchar k_greeting[] = { 'W', 'e', 'l', 'l', ' ', 'p', 'l', 'a', 'y', 'e', 'd', ' ', 0x263a, 0 };       // with a face that smiles
static byte g_film[3000];         // the file that goes along, see make_film; the greeting is the beginning of it
static byte g_buffer[4000];
static long g_last_number;        // of the message that a notice has told of last

static void make_film()
{
	for (dword i = 0; i < sizeof(g_film); i++)
		g_film[i] = (byte)(i * 7 >> 3);
}

// Notes the notices about messages that have come.
static void note_notices()
{
	s_notice notice;
	dword flags;
	while (XOnlineGetNotificationEx(0, &notice, &flags))
	{
		note("a notice: message %u of type %u, flags %x", notice.number, notice.type, notice.flags);
		g_last_number = notice.number;
	}
}

static void play_and_look(dword frames)
{
	for (; frames > 0; frames--)
	{
		play(1);
		note_notices();
	}
}

static void note_messages()
{
	static s_message_summary list[k_most_messages];
	dword count;
	HRESULT result = XOnlineMessageEnumerate(0, list, &count);
	note("XOnlineMessageEnumerate: %x, messages: %u", result, count);
	for (dword i = 0; i < count; i++)
	{
		note("message %u from %s, %x: type %u, flags %x, %u bytes, for %u minutes", list[i].number, list[i].name, (dword)list[i].sender, list[i].type,
			list[i].flags, list[i].size, list[i].minutes);
		note_bytes("its time", &list[i].time, sizeof(list[i].time));
	}
}

static void send_message()
{
	static const dword k_english = 1;
	static const qword k_points = 0x123456789LL;
	static const word k_second = 2;
	static const long k_yes = 1;
	static const byte k_some[] = { 1, 2, 3, 4, 5 };
	s_draft *draft;
	s_message_task *task = 0;
	s_user_id users[2] = { user(k_anna), user(k_player_one) };
	note("XOnlineMessageCreate: %x", XOnlineMessageCreate(k_message_from_title, 7, 0, 0, k_message_has_text, 600, &draft));
	note("a text: %x", XOnlineMessageSetProperty(draft, TEXT_KEY, sizeof(k_greeting), k_greeting, 0));
	note("its language: %x", XOnlineMessageSetProperty(draft, LANGUAGE_KEY, 4, &k_english, 0));
	note("a number: %x", XOnlineMessageSetProperty(draft, k_score, 8, &k_points, 0));
	note("a small one: %x", XOnlineMessageSetProperty(draft, k_rank, 2, &k_second, 0));
	note("yes or no: %x", XOnlineMessageSetProperty(draft, k_won, 4, &k_yes, 0));
	note("some bytes: %x", XOnlineMessageSetProperty(draft, k_bytes, sizeof(k_some), k_some, 0));
	note("a file: %x", XOnlineMessageSetProperty(draft, k_film, sizeof(g_film), g_film, 0));
	for (long tries = 0; tries < 3; tries++)           // a game tries again
	{
		HRESULT result = finish("XOnlineMessageSend", XOnlineMessageSend(0, draft, 2, users, g_logon_event, &task), &task);
		close_request(&task);
		if (SUCCEEDED(result))
			break;
	}
	note("XOnlineMessageDestroy: %x", XOnlineMessageDestroy(draft));
}

// Asks for one attribute of a message whose details are there.
static void note_attribute(s_message_task *task, const char *what, word key)
{
	byte value[64];
	dword size = 0, flags = 0;
	memset(value, 0, sizeof(value));
	HRESULT result = XOnlineMessageDetailsGetResultsProperty(task, key, sizeof(value), value, &size, &flags);
	note("%s: %x, size %u, flags %x", what, result, size, flags);
	note_bytes("it is", value, 32);
}

static void read_message(long number)
{
	s_message_task *task = 0;
	s_file_task *file = 0;
	if (FAILED(finish("XOnlineMessageDetails", XOnlineMessageDetails(0, number, 0, 0, g_logon_event, &task), &task)))
	{
		close_request(&task);
		return;
	}
	note_attribute(task, "the text", TEXT_KEY);
	note_attribute(task, "the language", LANGUAGE_KEY);
	note_attribute(task, "the number", k_score);
	note_attribute(task, "the small one", k_rank);
	note_attribute(task, "yes or no", k_won);
	note_attribute(task, "the bytes", k_bytes);
	note_attribute(task, "the file", k_film);
	note_attribute(task, "one that is not there", KEY(k_attribute_dword, 9));
	if (finish("XOnlineMessageDownloadAttachmentToMemory", XOnlineMessageDownloadAttachmentToMemory(task, k_film, g_buffer, sizeof(g_buffer), g_logon_event,
		&file), &file) == k_online_done)
	{
		void *data;
		dword size, total;
		note("its results: %x", XOnlineMessageDownloadAttachmentToMemoryGetResults(file, &data, &size, &total));
		note("%u of %u bytes, as they were sent: %d", size, total, memcmp(g_buffer, g_film, sizeof(g_film)) == 0);
	}
	close_request(&file);
	close_request(&task);
}

void messages()
{
	make_film();
	if (start_signed_in(k_services, 2))
	{
		note_messages();
		play_and_look(50);
		note_messages();
		send_message();
		play_and_look(100);
		note_messages();
		for (long i = 0; i < 2; i++)
			read_message(g_last_number);
		note("XOnlineMessageDelete: %x", XOnlineMessageDelete(0, g_last_number, 0));
		note("XOnlineMessageDelete, once more: %x", XOnlineMessageDelete(0, g_last_number, 0));
		note("XOnlineMessageDelete, with a block: %x", XOnlineMessageDelete(0, 1, 1));
		note_messages();
		play_and_look(500);
		note_messages();
	}
	stop_signed_in();
}

static const word k_greeting_form = KEY(k_attribute_word, k_id_file_word), k_greeting_length = KEY(k_attribute_dword, k_id_file_number);

// A message with a greeting that the player has spoken, and with a picture.
static s_draft *with_a_greeting(byte type)
{
	static const word k_form = 1;
	static const dword k_milliseconds = 1500;
	s_draft *draft;
	note("XOnlineMessageCreate: %x", XOnlineMessageCreate(type, 5, 0, 0, k_message_has_file, 600, &draft));
	note("the greeting: %x", XOnlineMessageSetProperty(draft, k_key_file, 1000, g_film, 0));
	note("its form: %x", XOnlineMessageSetProperty(draft, k_greeting_form, sizeof(k_form), &k_form, 0));
	note("its length: %x", XOnlineMessageSetProperty(draft, k_greeting_length, sizeof(k_milliseconds), &k_milliseconds, 0));
	note("the picture: %x", XOnlineMessageSetProperty(draft, k_film, sizeof(g_film), g_film, 0));
	return draft;
}

// Runs the task that sends a message to its end, then lets go of both.
static void finish_with_a_greeting(const char *what, HRESULT started, s_draft *draft, s_message_task *task)
{
	finish(what, started, &task);
	close_request(&task);
	note("XOnlineMessageDestroy: %x", XOnlineMessageDestroy(draft));
}

// spoken_messages: the player sends itself a message and checks the downloaded greeting. Then the same goes along when the player asks somebody
// to become a friend, and invites two others. The two files are stored before the request itself goes out.
void spoken_messages()
{
	const qword k_session = 0x1122334455667788LL;
	s_user_id self[1] = { user(k_player_one) }, both[2] = { user(k_anna), user(k_boris) };
	s_message_task *task = 0;
	s_file_task *file = 0;
	make_film();
	if (start_signed_in(k_services, 2))
	{
		s_draft *draft = with_a_greeting(k_message_from_title);
		HRESULT result = XOnlineMessageSend(0, draft, 1, self, g_logon_event, &task);
		finish_with_a_greeting("XOnlineMessageSend", result, draft, task);
		play_and_look(100);
		finish("XOnlineMessageDetails", XOnlineMessageDetails(0, g_last_number, 0, 0, g_logon_event, &task), &task);
		note_attribute(task, "its form", k_greeting_form);
		note_attribute(task, "its length", k_greeting_length);
		if (finish("XOnlineMessageDownloadAttachmentToMemory", XOnlineMessageDownloadAttachmentToMemory(task, k_key_file, g_buffer, sizeof(g_buffer),
			g_logon_event, &file), &file) == k_online_done)
		{
			void *data;
			dword size, total;
			note("its results: %x", XOnlineMessageDownloadAttachmentToMemoryGetResults(file, &data, &size, &total));
			note("%u of %u bytes, as it was spoken: %d", size, total, memcmp(data, g_film, 1000) == 0);
		}
		close_request(&file);
		close_request(&task);

		begin_friends(0);
		draft = with_a_greeting(k_message_friend_request);
		result = XOnlineFriendsRequestEx(0, user(k_carla), draft, g_logon_event, &task);
		finish_with_a_greeting("XOnlineFriendsRequestEx", result, draft, task);
		draft = with_a_greeting(k_message_game_invite);
		result = XOnlineGameInviteSend(0, 2, both, k_session, 0, draft, g_logon_event, &task);
		finish_with_a_greeting("XOnlineGameInviteSend", result, draft, task);
		draft = with_a_greeting(k_message_friend_request);       // the player closes this request at once
		note("XOnlineFriendsRequestEx: %x", XOnlineFriendsRequestEx(0, user(k_dora), draft, g_logon_event, &task));
		close_request(&task);
		note("XOnlineMessageDestroy: %x", XOnlineMessageDestroy(draft));
		end_friends();
	}
	stop_signed_in();
}
