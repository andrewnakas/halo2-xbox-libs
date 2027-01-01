// The public functions of the online library (src/xonline): all 93 that a title can call, by subject. docs/NATIVE_ONLINE.md shows for each subject what
// goes over the cable. What a function does stands above its definition: 45 are in api.cpp. Look for the rest under the subject.
//
// Calls that start a task usually put it in `out`. Other calls use `out` for results or a message draft. `event` is set when it is worth calling the task again; it
// may be 0, because a title calls its tasks in each frame anyway. `player` is the place of a player who is signed in, 0 to 3.
#pragma once
#include "xonline_lib.h"


extern "C"
{
	// ---- The start and the end, and what every request needs
	HRESULT __stdcall XOnlineStartup(dword *heap_size);
	HRESULT __stdcall XOnlineCleanup();
	HRESULT __stdcall XOnlineTaskContinue(void *task);
	HRESULT __stdcall XOnlineTaskClose(void *task);

	// ---- Signing in
	HRESULT __stdcall XOnlineGetUsers(s_user *users, dword *count);
	HRESULT __stdcall XOnlineLogon(s_user *players, dword *services, long service_count, void *event, s_logon_task **out);
	HRESULT __stdcall XOnlineLogonTaskGetResults(s_logon_task *task);
	s_user *__stdcall XOnlineGetLogonUsers();
	HRESULT __stdcall XOnlineGetServiceInfo(dword id, s_service_info *info);
	HRESULT __stdcall XOnlineChangeLogonUsers(s_user *players, void *event, s_logon_task **out);
	HRESULT __stdcall XOnlineChangeLogonUsersTaskGetResults(s_logon_task *task, long *results);
	HRESULT __stdcall XOnlineSaveLogonState(s_logon_record *record);
	long __stdcall XOnlineGetNatType();

	// ---- Friends, and what the players do
	HRESULT __stdcall XOnlineFriendsStartup(void *event, s_friends_task **out);
	HRESULT __stdcall XOnlineFriendsEnumerate(long player, void *event, s_friends_task **out);
	HRESULT __stdcall XOnlineFriendsEnumerateFinish(s_friends_task *task);
	long __stdcall XOnlineFriendsGetLatest(long player, dword count, s_friend *friends);
	HRESULT __stdcall XOnlineFriendsRequestEx(long player, s_user_id target, s_draft *draft, void *event, s_message_task **out);
	HRESULT __stdcall XOnlineFriendsRequestByNameEx(long player, const char *name, s_draft *draft, void *event, s_message_task **out);
	HRESULT __stdcall XOnlineFriendsAnswerRequest(long player, const s_user_id *who, long answer);
	HRESULT __stdcall XOnlineFriendsRemove(long player, const s_user_id *who);
	HRESULT __stdcall XOnlineNotificationSetState(long player, dword state, qword session, dword size, const void *data);

	// ---- Invitations
	HRESULT __stdcall XOnlineGameInviteSend(long player, dword count, s_user_id *users, qword session, dword flags, s_draft *draft, void *event,
		s_message_task **out);
	HRESULT __stdcall XOnlineFriendsRevokeGameInvite(long player, qword session, dword count, const s_friend *friends);
	HRESULT __stdcall XOnlineFriendsAnswerGameInvite(long player, s_friend_entry *who, long answer);
	HRESULT __stdcall XOnlineFriendsJoinGame(long player, s_friend_entry *who);
	HRESULT __stdcall XOnlineFriendsGetAcceptedGameInvite(s_accepted *out);
	HRESULT __stdcall XOnlineGameInviteAnswer(long player, s_game_invite *invite, long answer, void *event, s_message_task **out);

	// ---- Blocked users, and players that the title watches
	HRESULT __stdcall XOnlineMutelistStartup(void *event, s_friends_task **out);
	HRESULT __stdcall XOnlineMutelistGet(long player, long unused, void *event, s_friends_task **out, void *blocked, dword *count);
	HRESULT __stdcall XOnlineMutelistAdd(long player, s_user_id who);
	HRESULT __stdcall XOnlineMutelistRemove(long player, s_user_id who);
	HRESULT __stdcall XOnlinePresenceInit(long player, void *event, c_peer_list **out);
	HRESULT __stdcall XOnlinePresenceAdd(c_peer_list *list, dword order, dword count, s_user_id *users);
	HRESULT __stdcall XOnlinePresenceClear(c_peer_list *list);
	HRESULT __stdcall XOnlinePresenceSubmit(c_peer_list *list);
	HRESULT __stdcall XOnlinePresenceGetLatest(c_peer_list *list, dword order, dword count, s_peer_data *peers);

	// ---- Matches
	HRESULT __stdcall XOnlineMatchSessionCreate(dword public_filled, dword public_open, dword private_filled, dword private_open, dword count,
		s_query_attribute *attributes, void *event, s_match_task **out);
	HRESULT __stdcall XOnlineMatchSessionUpdate(qword session, dword public_filled, dword public_open, dword private_filled, dword private_open,
		dword count, s_query_attribute *attributes, void *event, s_match_task **out);
	HRESULT __stdcall XOnlineMatchSessionGetInfo(s_match_task *task, qword *session, xuid_t *key);
	HRESULT __stdcall XOnlineMatchSessionDelete(qword session, void *event, s_match_task **out);
	HRESULT __stdcall XOnlineMatchSessionFindFromID(qword session, void *event, s_match_task **out);
	HRESULT __stdcall XOnlineMatchSearch(dword query, dword row_count, dword count, const s_query_attribute *attributes, dword answer_limit,
		void *event, s_match_task **out);
	HRESULT __stdcall XOnlineMatchSearchGetResults(s_match_task *task, byte ***rows, dword *count);
	HRESULT __stdcall XOnlineMatchSearchParse(s_match_row *row, long unused_size, const s_query_column *columns, byte *out);
	long __stdcall XOnlineMatchSearchResultsLen(dword rows, dword count, const s_query_column *columns);

	// ---- Statistics
	HRESULT __stdcall XOnlineStatWrite(dword count, s_stats_row *rows, void *event, s_stats_task **out);
	HRESULT __stdcall XOnlineStatWriteGetResult(s_stats_task *task, void **file, void **references, dword *count);
	HRESULT __stdcall XOnlineStatRead(dword count, s_stats_row *rows, void *event, s_stats_task **out);
	HRESULT __stdcall XOnlineStatReadGetResult(s_stats_task *task, dword count, s_stats_row *rows, dword texts_size, byte *texts);

	// ---- Rounds and their arbitration
	HRESULT __stdcall XOnlineArbitrationCreateRoundID(qword *round);
	HRESULT __stdcall XOnlineArbitrationRegister(const s_round_id *id, word seconds, long flags, void *event, s_arbitration_task **out);
	HRESULT __stdcall XOnlineArbitrationExtendRound(const s_round_id *id, word seconds, void *event, s_arbitration_task **out);
	HRESULT __stdcall XOnlineArbitrationReport(const s_round_id *id, dword change_count, const void *changes, const s_groups *groups, dword flags,
		void *event, s_arbitration_task **out);

	// ---- Stored files
	HRESULT __stdcall XOnlineStorageCreateServerPath(long facility, qword user_id, qword team_id, const wchar *name, wchar *path, dword *size);
	HRESULT __stdcall XOnlineStorageUploadFromMemory(long facility, dword user, const wchar *name, qword time, const void *data, dword size,
		dword flags, void *event, void **out);
	HRESULT __stdcall XOnlineStorageUploadByServerPath(long facility, dword user, const wchar *name, qword time, const char *directory, dword flags,
		void *event, void **out);
	HRESULT __stdcall XOnlineStorageDownloadToMemory(dword facility, dword user, const wchar *name, void *buffer, dword size, dword flags, void *event,
		s_file_task **out);
	HRESULT __stdcall XOnlineStorageDownloadToMemoryGetResults(s_file_task *task, void **data, dword *size, dword *total, s_time *first_detail,
		s_time *second_detail);
	HRESULT __stdcall XOnlineStorageDownload(dword facility, dword user, const wchar *name, const char *directory, dword flags, void *event,
		s_install **out);
	HRESULT __stdcall XOnlineStorageGetProgress(void *task, dword *percent, qword *done, qword *total);

	// ---- Messages
	long __stdcall XOnlineGetNotificationEx(long player, s_notice *out, dword *flags);
	HRESULT __stdcall XOnlineMessageEnumerate(long player, s_message_summary *out, dword *count);
	HRESULT __stdcall XOnlineMessageCreate(byte type, word limit, word capacity, qword context, dword flags, word minutes, s_draft **out);
	HRESULT __stdcall XOnlineMessageSetProperty(s_draft *draft, word key, dword size, const void *value, dword flags);
	HRESULT __stdcall XOnlineMessageSend(long player, s_draft *draft, dword count, const s_user_id *users, void *event, s_message_task **out);
	HRESULT __stdcall XOnlineMessageDestroy(s_draft *draft);
	HRESULT __stdcall XOnlineMessageDetails(long player, long number, dword set, dword clear, void *event, s_message_task **out);
	HRESULT __stdcall XOnlineMessageDetailsGetResultsProperty(s_message_task *task, word key, dword size, void *value, dword *value_size,
		dword *value_flags);
	HRESULT __stdcall XOnlineMessageDownloadAttachmentToMemory(s_message_task *task, word key, void *buffer, dword size, void *event,
		s_file_task **out);
	HRESULT __stdcall XOnlineMessageDownloadAttachmentToMemoryGetResults(s_file_task *task, void **data, dword *size, dword *total);
	HRESULT __stdcall XOnlineMessageDelete(long player, long number, long block);

	// ---- Teams
	HRESULT __stdcall XOnlineTeamCreate(long player, s_team_properties *team, s_member_properties *properties, long member_limit, void *event,
		s_team_create **out);
	HRESULT __stdcall XOnlineTeamDelete(long player, s_user_id team, void *event, s_service_task **out);
	HRESULT __stdcall XOnlineTeamMemberSetProperties(long player, s_user_id team, s_user_id member, s_member_properties *properties, void *event,
		s_service_task **out);
	HRESULT __stdcall XOnlineTeamMemberRemove(long player, s_user_id team, s_user_id member, void *event, s_service_task **out);
	HRESULT __stdcall XOnlineTeamEnumerateByUserXUID(long player, s_user_id owner, void *event, s_service_task **out);
	HRESULT __stdcall XOnlineTeamMembersEnumerate(long player, s_user_id team, dword flags, void *event, s_service_task **out);
	HRESULT __stdcall XOnlineTeamEnumerateGetResults(s_team_list *list, dword *count, s_user_id *teams);
	HRESULT __stdcall XOnlineTeamMembersEnumerateGetResults(s_member_list *list, dword *count, s_user_id *members);
	HRESULT __stdcall XOnlineTeamGetDetails(s_team_list *list, s_user_id id, s_team *team);
	HRESULT __stdcall XOnlineTeamMemberGetDetails(s_member_list *list, s_user_id id, s_team_member *member);
	HRESULT __stdcall XOnlineTeamMemberRecruit(long player, s_user_id team, s_user_id target, s_member_properties *properties, s_draft *draft,
		void *event, s_message_task **out);
	HRESULT __stdcall XOnlineTeamMemberRecruitByName(long player, s_user_id team, const char *name, s_member_properties *properties, s_draft *draft,
		void *event, s_message_task **out);
	HRESULT __stdcall XOnlineTeamMemberAnswerRecruit(long player, s_user_id team, long answer, void *event, s_message_task **out);

	// ---- Searches, names of titles, feedback, new content
	HRESULT __stdcall XOnlineQuerySearch(dword field_4, dword field_8, dword field_c, dword rows, dword column_count, const s_query_column *columns,
		dword count, const s_query_attribute *attributes, void *event, s_search_task **out);  // The first three arguments go into s_search_body unchanged.
	HRESULT __stdcall XOnlineQuerySearchGetResults(s_search_task *task, dword *total, dword *rows, dword *size, byte *out);
	HRESULT __stdcall XOnlineFriendsGetTitleName(dword title_id, dword language, dword size, wchar *out);
	long __stdcall XOnlineTitleIdIsSameTitle(dword other);
	long __stdcall XOnlineTitleIdIsSamePublisher(dword other);
	HRESULT __stdcall XOnlineFeedbackSend(long player, s_user_id about, dword kind, const s_feedback_text *text, void *event, s_feedback_task **out);
	HRESULT __stdcall XOnlineOfferingIsNewContentAvailable(dword flags, void *event, s_content_task **out);
	HRESULT __stdcall XOnlineTitleUpdate(dword number);
}
