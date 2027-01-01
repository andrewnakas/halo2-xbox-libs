// Online library: what the title calls. Each entry hands over to the method of the client with the same work, where the sentence says
// more; XOnlineStartup and XOnlineCleanup, which make and free the client, are in client.cpp. Without a client nearly all of them
// return k_online_not_started.
// A title calls XOnlineStartup, XOnlineGetUsers and XOnlineLogon, then XOnlineTaskContinue again and again until the logon is complete; then the
// other services may be used. Whatever returns a task in `out` has to be driven by XOnlineTaskContinue and ended by XOnlineTaskClose.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{

// Lets a task do its next step and returns its result: 0 as long as it is not finished, below 0 an error, else mostly k_online_done. Some
// go on after another result and have to be called further on: the logon after k_online_logged_on, a change of users after
// k_online_users_changing, the task for the list of a player's friends after k_online_news, and the tasks that send messages about friends
// or keep the lists of blocked players after k_online_idle.
// @retail 0x3a0620
HRESULT __stdcall XOnlineTaskContinue(void *task)
{
	return g_online_client->task_continue(task);
}

// Runs cleanup even for unfinished tasks, leaving the cleanup routine to decide whether to free the task.
// @retail 0x3a062b
HRESULT __stdcall XOnlineTaskClose(void *task)
{
	return g_online_client->task_close(task);
}

// Lists the accounts on the hard disk and on the memory units; `users` has room for 16.
// @retail 0x3a0636
HRESULT __stdcall XOnlineGetUsers(s_user *users, dword *count)
{
	return g_online_client->accounts_list(users, count);
}

// Starts the logon of up to four users to a list of services. `in_users` has four places, those without a user are 0.
// @retail 0x3a0641
HRESULT __stdcall XOnlineLogon(s_user *in_users, dword *in_services, long in_count, void *event, s_logon_task **out)
{
	return g_online_client->logon_start(in_users, in_services, in_count, event, out);
}

// Returns the result of the logon: 0 while it runs, k_online_logged_on while the title is logged on, else the error.
// @retail 0x3a0650
HRESULT __stdcall XOnlineLogonTaskGetResults(s_logon_task *task)
{
	return g_online_client->logon_get_result(task);
}

// Starts a change of the users who are logged on; `in_users` are the new four.
// @retail 0x3a065b
HRESULT __stdcall XOnlineChangeLogonUsers(s_user *in_users, void *event, s_logon_task **out)
{
	return g_online_client->logon_change_start(in_users, event, out);
}

// Returns the result of the change: 0 or k_online_users_changing while it runs, then k_online_users_changed or an error. `results` gets the four
// results of the users; it may be 0.
// @retail 0x3a0666
HRESULT __stdcall XOnlineChangeLogonUsersTaskGetResults(s_logon_task *task, long *results)
{
	return g_online_client->logon_change_get_results(task, results);
}

// Returns the four places of the users who are logged on, 0 as long as no logon is complete. They stay when the connection is lost, until the
// task of the logon is closed.
// @retail 0x3a0671
s_user *__stdcall XOnlineGetLogonUsers()
{
	return g_online_client->logon_get_users();
}

// Returns the result that a service has in the logon, and gives its address.
// @retail 0x3a067c
HRESULT __stdcall XOnlineGetServiceInfo(dword id, s_service_info *info)
{
	return g_online_client->service_get_info(id, info);
}

// Writes the users and services of the logon into a record for the title that is started next. A logon that still runs is enough; its users are
// those who want to log on.
// @retail 0x3a0687
HRESULT __stdcall XOnlineSaveLogonState(s_logon_record *record)
{
	return g_online_client->logon_save(record);
}

// Leaves the title and starts its update program. Returns k_online_not_started without a client or 0 if the launch fails.
// `number` is passed on to the program. Its meaning is not visible here.
// @retail 0x3a0692
HRESULT __stdcall XOnlineTitleUpdate(dword number)
{
	return g_online_client->title_update_start(number);
}

// Starts a task that asks whether there is new content for the title. In the end XOnlineTaskContinue returns k_content_is_new or
// k_content_nothing_new (content.cpp), or an error. The second also comes without a question to the server: if no user has an account here,
// or if an earlier answer forbids a new question for now.
// @retail 0x3a069d
HRESULT __stdcall XOnlineOfferingIsNewContentAvailable(dword flags, void *event, s_content_task **out)
{
	return g_online_client->content_start(flags, event, out);
}

// Starts to make a session for a game, with its free and taken places and its attributes, see match_session_create.
// @retail 0x3a06a8
HRESULT __stdcall XOnlineMatchSessionCreate(dword public_filled, dword public_open, dword private_filled, dword private_open, dword count,
	s_query_attribute *attributes, void *event, s_match_task **out)
{
	return g_online_client->match_session_create(public_filled, public_open, private_filled, private_open, count, attributes, event, out);
}

// Starts to send new numbers and changed attributes of a session of this console, see match_session_update.
// @retail 0x3a06b7
HRESULT __stdcall XOnlineMatchSessionUpdate(qword session, dword public_filled, dword public_open, dword private_filled, dword private_open,
	dword count, s_query_attribute *attributes, void *event, s_match_task **out)
{
	return g_online_client->match_session_update(session, public_filled, public_open, private_filled, private_open, count, attributes, event, out);
}

// Copies the id and the key of a session that was made. The task has to be done; that is not checked. `key` needs room for 16 bytes, more than
// an xuid_t has.
// @retail 0x3a06e7
HRESULT __stdcall XOnlineMatchSessionGetInfo(s_match_task *task, qword *session, xuid_t *key)
{
	return g_online_client->match_session_get_info(task, session, key);
}

// Starts to tell the server that a session of this console has ended.
// @retail 0x3a06f2
HRESULT __stdcall XOnlineMatchSessionDelete(qword session, void *event, s_match_task **out)
{
	return g_online_client->match_session_delete(session, event, out);
}

// Starts to look for a session by its id. The task is that of a search with one row.
// @retail 0x3a0710
HRESULT __stdcall XOnlineMatchSessionFindFromID(qword session, void *event, s_match_task **out)
{
	return g_online_client->match_session_find(session, event, out);
}

// Starts a search for sessions with one of the title's questions, by its number.
// @retail 0x3a072e
HRESULT __stdcall XOnlineMatchSearch(dword query, dword row_count, dword count, const s_query_attribute *attributes, dword answer_limit,
	void *event, s_match_task **out)
{
	return g_online_client->match_search_start(query, row_count, count, attributes, answer_limit, event, out);
}

// Gives the rows that a search for sessions has found, and their number. Rows and list belong to the task and are gone when it is closed.
// @retail 0x3a073d
HRESULT __stdcall XOnlineMatchSearchGetResults(s_match_task *task, byte ***rows, dword *count)
{
	return g_online_client->match_search_get_results(task, rows, count);
}

// Copies the attributes of a session that was found into a record of the title, in the order of the columns. The size of a column with a text
// counts bytes here. Whether a value fits into its column is not checked.
// @retail 0x3a0748
HRESULT __stdcall XOnlineMatchSearchParse(s_match_row *row, long unused_size, const s_query_column *columns, byte *out)
{
	return g_online_client->match_search_parse(row, unused_size, columns, out);
}

// Estimates the bytes to reserve for a search answer. Text column sizes count characters here and bytes in XOnlineMatchSearchParse.
// The estimate allows two bytes per character. A UTF-8 character can take more.
// @retail 0x3a0753
long __stdcall XOnlineMatchSearchResultsLen(dword rows, dword count, const s_query_column *columns)
{
	return g_online_client->match_search_results_length(rows, count, columns);
}

// Returns true for the number of the running title.
// @retail 0x3a075e
long __stdcall XOnlineTitleIdIsSameTitle(dword other)
{
	return g_online_client->title_is_same(other);
}

// Returns true if the upper half of a title's number is that of the running title.
// @retail 0x3a0769
long __stdcall XOnlineTitleIdIsSamePublisher(dword other)
{
	return g_online_client->title_is_same_publisher(other);
}

// Sets what others see of a user: the state (k_friend_..), the session of the game and `size` bytes of the title's own data.
// @retail 0x3a0774
HRESULT __stdcall XOnlineNotificationSetState(long player, dword state, qword session, dword size, const void *data)
{
	return g_online_client->notification_set_state(player, state, session, size, data);
}

// Takes the next notice for a user out of the queue, see notification_get. Returns 1 if it has given one. Returns 0 without a client,
// with an empty queue or while waiting for the list of messages.
// @retail 0x3a0798
long __stdcall XOnlineGetNotificationEx(long player, s_notice *out, dword *flags)
{
	return g_online_client->notification_get(player, out, flags);
}

// Makes the task without which most functions about friends return k_friends_not_started.
// @retail 0x3a07a3
HRESULT __stdcall XOnlineFriendsStartup(void *event, s_friends_task **out)
{
	return g_online_client->friends_start(event, out);
}

// Makes the task that keeps the list of friends of one player up to date.
// @retail 0x3a07ae
HRESULT __stdcall XOnlineFriendsEnumerate(long player, void *event, s_friends_task **out)
{
	return g_online_client->friends_enumerate_start(player, event, out);
}

// Asks to end a player's friends enumeration, which must keep running until the list is saved.
// @retail 0x3a07b9
HRESULT __stdcall XOnlineFriendsEnumerateFinish(s_friends_task *task)
{
	return g_online_client->friends_enumerate_finish(task);
}

// Copies up to `count` friends of a player and returns how many were copied; 0 also if no friends task runs.
// @retail 0x3a07c4
long __stdcall XOnlineFriendsGetLatest(long player, dword count, s_friend *friends)
{
	return g_online_client->friends_get_latest(player, count, friends);
}

// Copies the name of a title that a friend plays; `size` is the room at `out`, at least one character. The text is empty as long as the name
// is not known; that is no error.
// @retail 0x3a07cf
HRESULT __stdcall XOnlineFriendsGetTitleName(dword title_id, dword language, dword size, wchar *out)
{
	return g_online_client->friends_get_title_name(title_id, language, size, out);
}

// Tells the server that a friend is removed. Returns 1 if the list of the player is kept (XOnlineFriendsEnumerate) and `who` is not in it.
// @retail 0x3a07da
HRESULT __stdcall XOnlineFriendsRemove(long player, const s_user_id *who)
{
	return g_online_client->friends_remove(player, who);
}

// Takes invitations to a game back, from `count` friends, or from all with 0. Sending them is XOnlineGameInviteSend.
// @retail 0x3a07e5
HRESULT __stdcall XOnlineFriendsRevokeGameInvite(long player, qword session, dword count, const s_friend *friends)
{
	return g_online_client->friends_withdraw_invitations(player, session, count, friends);
}

// Answers a friend request: yes, no, or no and never again, see friends_answer_request.
// @retail 0x3a0806
HRESULT __stdcall XOnlineFriendsAnswerRequest(long player, const s_user_id *who, long answer)
{
	return g_online_client->friends_answer_request(player, who, answer);
}

// Answers the invitation of a friend to a game: k_invite_no, k_invite_yes, or k_invite_remove, which removes the friend.
// @retail 0x3a0811
HRESULT __stdcall XOnlineFriendsAnswerGameInvite(long player, s_friend_entry *who, long answer)
{
	return g_online_client->friends_answer_invitation(player, who, answer);
}

// Keeps the invitation of a friend who plays another title in a file, for when that title is started.
// @retail 0x3a081c
HRESULT __stdcall XOnlineFriendsJoinGame(long player, s_friend_entry *who)
{
	return g_online_client->friends_join_game(player, who);
}

// Takes the invitation that a user has accepted in another title out of its file, and gives it if it is for this title and less than 15 minutes
// old. Returns 0, 1 if there is none, or an error. Waits for the disk.
// @retail 0x3a0827
HRESULT __stdcall XOnlineFriendsGetAcceptedGameInvite(s_accepted *out)
{
	return g_online_client->friends_get_accepted_invitation(out);
}

// Makes the task that reads the blocked users of a player. `blocked` has room for 250 records of 16 bytes; it and `count` are filled in while the
// task runs.
// @retail 0x3a0832
HRESULT __stdcall XOnlineMutelistGet(long player, long unused, void *event, s_friends_task **out, void *blocked, dword *count)
{
	return g_online_client->blocked_get_start(player, unused, event, out, blocked, count);
}

// Makes the task that keeps the blocked users in the file. Without it nobody can be blocked.
// @retail 0x3a0841
HRESULT __stdcall XOnlineMutelistStartup(void *event, s_friends_task **out)
{
	return g_online_client->blocked_start(event, out);
}

// Queues the change to the player's blocked list before telling the server. The change stays queued if sending fails.
// @retail 0x3a084c
HRESULT __stdcall XOnlineMutelistAdd(long player, s_user_id who)
{
	return g_online_client->blocked_block_user(player, who);
}

// Queues removal from the player's blocked list and keeps the change even if the server request fails to send.
// @retail 0x3a086e
HRESULT __stdcall XOnlineMutelistRemove(long player, s_user_id who)
{
	return g_online_client->blocked_unblock_user(player, who);
}

// Sends feedback about a user, with a text or without one.
// @retail 0x3a0890
HRESULT __stdcall XOnlineFeedbackSend(long player, s_user_id about, dword kind, const s_feedback_text *text, void *event, s_feedback_task **out)
{
	return g_online_client->feedback_send(player, about, kind, text, event, out);
}

// Starts to write statistics: a row for each player and board, whose columns are numbers or the name of the player.
// @retail 0x3a08c0
HRESULT __stdcall XOnlineStatWrite(dword count, s_stats_row *rows, void *event, s_stats_task **out)
{
	return g_online_client->stats_write_start(count, rows, event, out);
}

// Starts to read statistics: the columns that each row of `rows` names for its player and board. XOnlineStatReadGetResult copies them when the
// task is done.
// @retail 0x3a08cb
HRESULT __stdcall XOnlineStatRead(dword count, s_stats_row *rows, void *event, s_stats_task **out)
{
	return g_online_client->stats_read_start(count, rows, event, out);
}

// Copies the statistics that were read into the title's rows, which must name the same players and boards as the question, and their texts into
// its buffer of `texts_size` bytes.
// @retail 0x3a08d6
HRESULT __stdcall XOnlineStatReadGetResult(s_stats_task *task, dword count, s_stats_row *rows, dword texts_size, byte *texts)
{
	return g_online_client->stats_read_get_result(task, count, rows, texts_size, texts);
}

// Returns how the home router treats other consoles, k_nat_... (client.cpp). Returns k_nat_open as long as that is not known, and without a
// client.
// @retail 0x3a11ae
long __stdcall XOnlineGetNatType()
{
	return g_online_client->router_get_type();
}

}
