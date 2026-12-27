// Online library: what the title calls. Each entry hands over to the method of the client with the same work, where the sentence says
// more; XOnlineStartup and XOnlineCleanup, which make and free the client, stand in client.cpp. Without a client nearly all of them
// return k_online_not_started.
// A title calls XOnlineStartup, XOnlineGetUsers and XOnlineLogon, then XOnlineTaskContinue again and again until the logon stands; then the
// other services may be used. Whatever returns a task in `out` has to be driven by XOnlineTaskContinue and ended by XOnlineTaskClose.
// @flags /O1 /Oi
#include "xonline_lib.h"

// Lets a task do its next step. Returns 0 as long as it is not finished, then its result.
// @retail 0x3a0620
HRESULT __stdcall XOnlineTaskContinue(void *task)
{
	return g_online_client->task_continue(task);
}

// Ends a task, also one that is not finished, and frees it.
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

// The result of the logon: 0 while it runs, k_online_logged_on as long as it stands.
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

// The result of the change, and one for each user.
// @retail 0x3a0666
HRESULT __stdcall XOnlineChangeLogonUsersTaskGetResults(s_logon_task *task, long *results)
{
	return g_online_client->logon_change_get_results(task, results);
}

// The four places of the users who are logged on, 0 if there is no logon.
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

// Writes down who is logged on, for the next title.
// @retail 0x3a0687
HRESULT __stdcall XOnlineSaveLogonState(s_logon_record *record)
{
	return g_online_client->logon_save(record);
}

// Leaves the title and starts its update program. Returns 0 if that fails. `number` is passed on to the program; what it means is not
// visible here.
// @retail 0x3a0692
HRESULT __stdcall online_launch_update(dword number)
{
	return g_online_client->title_update_start(number);
}

// Starts to ask whether there is new content for the title.
// @retail 0x3a069d
HRESULT __stdcall XOnlineOfferingIsNewContentAvailable(dword flags, void *event, s_content_task **out)
{
	return g_online_client->content_start(flags, event, out);
}

// @retail 0x3a06a8
HRESULT __stdcall XOnlineMatchSessionCreate(dword public_filled, dword public_open, dword private_filled, dword private_open, dword count, s_query_attribute *attributes, void *event, s_match_task **out)
{
	return g_online_client->match_session_create(public_filled, public_open, private_filled, private_open, count, attributes, event, out);
}

// @retail 0x3a06b7
HRESULT __stdcall XOnlineMatchSessionUpdate(qword session, dword public_filled, dword public_open, dword private_filled, dword private_open, dword count, s_query_attribute *attributes, void *event, s_match_task **out)
{
	return g_online_client->match_session_update(session, public_filled, public_open, private_filled, private_open, count, attributes, event, out);
}

// @retail 0x3a06e7
HRESULT __stdcall XOnlineMatchSessionGetInfo(s_match_task *task, qword *session, xuid_t *key)
{
	return g_online_client->match_session_get_info(task, session, key);
}

// @retail 0x3a06f2
HRESULT __stdcall XOnlineMatchSessionDelete(qword session, void *event, s_match_task **out)
{
	return g_online_client->match_session_delete(session, event, out);
}

// @retail 0x3a0710
HRESULT __stdcall XOnlineMatchSessionFindFromID(qword session, void *event, s_match_task **out)
{
	return g_online_client->match_session_find(session, event, out);
}

// @retail 0x3a072e
HRESULT __stdcall XOnlineMatchSearch(dword query, dword row_count, dword count, const s_query_attribute *attributes, dword answer_limit, void *event, s_match_task **out)
{
	return g_online_client->match_search_start(query, row_count, count, attributes, answer_limit, event, out);
}

// @retail 0x3a073d
HRESULT __stdcall XOnlineMatchSearchGetResults(s_match_task *task, byte ***rows, dword *count)
{
	return g_online_client->match_search_get_results(task, rows, count);
}

// @retail 0x3a0748
HRESULT __stdcall XOnlineMatchSearchParse(s_match_row *row, long size, const s_query_column *columns, byte *out)
{
	return g_online_client->match_search_parse(row, size, columns, out);
}

// @retail 0x3a0753
HRESULT __stdcall XOnlineMatchSearchResultsLen(dword rows, dword count, const s_query_column *columns)
{
	return g_online_client->match_search_results_length(rows, count, columns);
}

// True for the number of the running title.
// @retail 0x3a075e
HRESULT __stdcall XOnlineTitleIdIsSameTitle(dword other)
{
	return g_online_client->title_is_same(other);
}

// True if the upper half of a title's number is that of the running title.
// @retail 0x3a0769
HRESULT __stdcall online_title_id_is_same_publisher(dword other)
{
	return g_online_client->title_is_same_publisher(other);
}

// Sets what others see of a user: his state, his game and some data of the title.
// @retail 0x3a0774
HRESULT __stdcall XOnlineNotificationSetState(long player, dword state, qword session, long size, long data)
{
	return g_online_client->notification_set_state(player, state, session, size, data);
}

// @retail 0x3a0798
HRESULT __stdcall XOnlineGetNotificationEx(long player, long out, long flags)
{
	return g_online_client->notification_get(player, out, flags);
}

// @retail 0x3a07a3
HRESULT __stdcall XOnlineFriendsStartup(void *event, s_friends_task **out)
{
	return g_online_client->friends_start(event, out);
}

// @retail 0x3a07ae
HRESULT __stdcall XOnlineFriendsEnumerate(long player, void *event, s_friends_task **out)
{
	return g_online_client->friends_enumerate_start(player, event, out);
}

// @retail 0x3a07b9
HRESULT __stdcall XOnlineFriendsEnumerateFinish(s_friends_task *task)
{
	return g_online_client->friends_enumerate_finish(task);
}

// @retail 0x3a07c4
HRESULT __stdcall XOnlineFriendsGetLatest(long player, dword count, s_friend *friends)
{
	return g_online_client->friends_get_latest(player, count, friends);
}

// @retail 0x3a07cf
HRESULT __stdcall XOnlineFriendsGetTitleName(long title_id, long language, long size, long out)
{
	return g_online_client->friends_get_title_name(title_id, language, size, out);
}

// @retail 0x3a07da
HRESULT __stdcall XOnlineFriendsRemove(long player, const s_user_id *who)
{
	return g_online_client->friends_remove(player, who);
}

// Takes invitations to a game back, from `count` friends, or from all with 0. Sending them is XOnlineGameInviteSend.
// @retail 0x3a07e5
HRESULT __stdcall XOnlineFriendsCancelGameInvite(long player, qword session, dword count, const s_friend *friends)
{
	return g_online_client->friends_withdraw_invitations(player, session, count, friends);
}

// @retail 0x3a0806
HRESULT __stdcall XOnlineFriendsAnswerRequest(long player, const s_user_id *who, long answer)
{
	return g_online_client->friends_answer_request(player, who, answer);
}

// @retail 0x3a0811
HRESULT __stdcall XOnlineFriendsAnswerGameInvite(long player, s_friend_entry *who, long answer)
{
	return g_online_client->friends_answer_invitation(player, who, answer);
}

// @retail 0x3a081c
HRESULT __stdcall XOnlineFriendsJoinGame(long player, s_friend_entry *who)
{
	return g_online_client->friends_join_game(player, who);
}

// @retail 0x3a0827
HRESULT __stdcall XOnlineFriendsGetAcceptedGameInvite(s_accepted *out)
{
	return g_online_client->friends_get_accepted_invitation(out);
}

// @retail 0x3a0832
HRESULT __stdcall XOnlineMutelistGet(long player, long unused, void *event, s_friends_task **out, void *blocked, dword *count)
{
	return g_online_client->blocked_get_start(player, unused, event, out, blocked, count);
}

// @retail 0x3a0841
HRESULT __stdcall XOnlineMutelistStartup(void *event, s_friends_task **out)
{
	return g_online_client->blocked_start(event, out);
}

// @retail 0x3a084c
HRESULT __stdcall XOnlineMutelistAdd(long player, s_user_id who)
{
	return g_online_client->blocked_block_user(player, who);
}

// @retail 0x3a086e
HRESULT __stdcall XOnlineMutelistRemove(long player, s_user_id who)
{
	return g_online_client->blocked_unblock_user(player, who);
}

// @retail 0x3a0890
HRESULT __stdcall XOnlineFeedbackSend(long player, s_user_id about, dword kind, const s_feedback_text *text, void *event, s_feedback_task **out)
{
	return g_online_client->feedback_send(player, about, kind, text, event, out);
}

// @retail 0x3a08c0
HRESULT __stdcall XOnlineStatWrite(dword count, s_stats_row *rows, void *event, s_stats_task **out)
{
	return g_online_client->stats_write_start(count, rows, event, out);
}

// @retail 0x3a08cb
HRESULT __stdcall XOnlineStatRead(dword count, s_stats_row *rows, void *event, s_stats_task **out)
{
	return g_online_client->stats_read_start(count, rows, event, out);
}

// @retail 0x3a08d6
HRESULT __stdcall XOnlineStatReadGetResult(s_stats_task *task, dword count, s_stats_row *rows, dword texts_size, byte *texts)
{
	return g_online_client->stats_read_get_result(task, count, rows, texts_size, texts);
}

// @retail 0x3a11ae
long __stdcall XOnlineGetNatType()
{
	return g_online_client->router_get_type();
}
