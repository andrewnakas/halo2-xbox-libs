// Three programs about calls that a game seldom makes: rare_calls reads back what it has put into a message to send, asks where the library keeps
// content of each kind, and starts the online dashboard; next_program starts another program; too_early calls the library before it is started.
#include "made_up_service.h"
#include "console_records.h"
#include <xboxkrnl/xboxkrnl.h>

static const dword k_services[] = { k_service_messages, k_service_storage };
#define KEY(type, id) ((word)((type) << 8 | (id)))

// ---- a message to send

static void read_back(s_draft *draft, const char *what, word key, dword room)
{
	byte value[64];
	dword size = 0, flags = 0;
	memset(value, 0, sizeof(value));
	HRESULT result = g_online.messages_draft_get(draft, key, room, value, &size, &flags);
	note("%s: %x, size %u, flags %x", what, result, size, flags);
	note_bytes("it is", value, 32);
}

// Puts an attribute of each type into a message, with so little room at first that the message has to grow, and reads all of them back.
static void message_to_send()
{
	static const wchar k_greeting[] = { 'W', 'e', 'l', 'l', ' ', 'p', 'l', 'a', 'y', 'e', 'd', 0 };
	static const byte k_some[] = { 1, 2, 3, 4, 5 };
	static const dword k_number = 0x12345678;
	static const qword k_long_number = 0x123456789abcdefLL;
	static const long k_yes = 1;
	static byte large[4000];
	s_draft *draft;
	note("XOnlineMessageCreate: %x", XOnlineMessageCreate(k_message_from_title, 12, 8, 0, k_message_has_text, 600, &draft));
	note("a small number: %x", XOnlineMessageSetProperty(draft, KEY(k_attribute_byte, 1), 1, &k_number, 0));
	note("a longer one: %x", XOnlineMessageSetProperty(draft, KEY(k_attribute_word, 2), 2, &k_number, 0));
	note("a long one: %x", XOnlineMessageSetProperty(draft, KEY(k_attribute_dword, 3), 4, &k_number, 0));
	note("the longest: %x", XOnlineMessageSetProperty(draft, KEY(k_attribute_qword, 4), 8, &k_long_number, 0));
	note("a text: %x", XOnlineMessageSetProperty(draft, KEY(k_attribute_text, 5), sizeof(k_greeting), k_greeting, 0));
	note("some bytes: %x", XOnlineMessageSetProperty(draft, KEY(k_attribute_blob, 6), sizeof(k_some), k_some, 0));
	note("yes or no: %x", XOnlineMessageSetProperty(draft, KEY(k_attribute_bool, 7), 4, &k_yes, 0));
	note("nothing: %x", XOnlineMessageSetProperty(draft, KEY(k_attribute_nothing, 8), 0, 0, 0));
	note("a file in memory: %x", XOnlineMessageSetProperty(draft, KEY(k_attribute_file, 9), 20, k_some, 0));
	note("a file on the disk: %x", XOnlineMessageSetProperty(draft, KEY(k_attribute_file, 10), 0, "t:\\film.bik", k_file_is_path));
	note("too many bytes: %x", XOnlineMessageSetProperty(draft, KEY(k_attribute_blob, 11), sizeof(large), large, 0));
	read_back(draft, "the small number", KEY(k_attribute_byte, 1), 64);
	read_back(draft, "the longer one", KEY(k_attribute_word, 2), 64);
	read_back(draft, "the long one", KEY(k_attribute_dword, 3), 64);
	read_back(draft, "the longest", KEY(k_attribute_qword, 4), 64);
	read_back(draft, "the text", KEY(k_attribute_text, 5), 64);
	read_back(draft, "the bytes", KEY(k_attribute_blob, 6), 64);
	read_back(draft, "yes or no", KEY(k_attribute_bool, 7), 64);
	read_back(draft, "nothing", KEY(k_attribute_nothing, 8), 64);
	read_back(draft, "the path of the file", KEY(k_attribute_file, 10), 64);
	read_back(draft, "too little room", KEY(k_attribute_qword, 4), 4);
	read_back(draft, "another type", KEY(k_attribute_dword, 4), 64);
	read_back(draft, "one that is not there", KEY(k_attribute_dword, 12), 64);
	note("XOnlineMessageDestroy: %x", XOnlineMessageDestroy(draft));
}

// ---- where content is

static void places_of_content()
{
	const dword k_places = 13;
	const qword k_id = 0x0123456789abcdefLL;
	static const dword k_rooms[] = { 0x100, 4 };
	for (dword place = 0; place < k_places; place++)
		for (dword room : k_rooms)
		{
			char path[0x100] = "";
			dword size = room;
			HRESULT result = online_content_get_folder(g_online.title_id, k_id, "u:\\given\\", place, &size, path);
			note("place %u with room for %u: %x, %u, '%s'", place, room, result, size, path);
		}
}

// ---- other programs

dword __stdcall online_launch_image(const char *path, s_launch_data *data, dword flags, dword type);           // src/xonline/title_launch.cpp

static s_launch_data g_data;       // for the program that comes next

void rare_calls()
{
	const dword k_reason_logon = 8;                    // k_launch_with_logon in title_launch.cpp: the dashboard is to go on with the logon
	if (start_signed_in(k_services, 2))
	{
		message_to_send();
		places_of_content();
		memset(&g_data, 0x11, sizeof(g_data));
		g_data.type = k_reason_logon;
		online_launch_image(0, &g_data, 0, 0);
	}
}

// next_program: tries three paths, then starts the program on drive Y with the flag for that drive.
void next_program()
{
	static const char *const k_paths[] = { "u:\\other.xbe", "y:\\other.xbe", "t:\\other.xbe" };
	start_with_accounts();
	for (const char *path : k_paths)
		note("%s: %u", path, online_launch_image(path, 0, 0, LDT_TITLE));
	memset(&g_data, 0x11, sizeof(g_data));
	online_launch_image("y:\\other.xbe", &g_data, k_launch_drive_y, LDT_TITLE);
}

// ---- too early

// too_early: calls the functions of the library before XOnlineStartup. Each says that the library is not started, or that there is nothing.
void too_early()
{
	const s_user_id nobody = { 0, 0 };
	#define CALL(name, arguments) note(#name ": %x", (dword)(size_t)name arguments)
	CALL(XOnlineCleanup, ());
	CALL(XOnlineTaskContinue, (0));
	CALL(XOnlineTaskClose, (0));
	CALL(XOnlineGetUsers, (0, 0));
	CALL(XOnlineLogon, (0, 0, 0, 0, 0));
	CALL(XOnlineLogonTaskGetResults, (0));
	CALL(XOnlineGetLogonUsers, ());
	CALL(XOnlineGetServiceInfo, (0, 0));
	CALL(XOnlineChangeLogonUsers, (0, 0, 0));
	CALL(XOnlineChangeLogonUsersTaskGetResults, (0, 0));
	CALL(XOnlineSaveLogonState, (0));
	CALL(XOnlineGetNatType, ());
	CALL(XOnlineFriendsStartup, (0, 0));
	CALL(XOnlineFriendsEnumerate, (0, 0, 0));
	CALL(XOnlineFriendsEnumerateFinish, (0));
	CALL(XOnlineFriendsGetLatest, (0, 0, 0));
	CALL(XOnlineFriendsRequestEx, (0, nobody, 0, 0, 0));
	CALL(XOnlineFriendsRequestByNameEx, (0, 0, 0, 0, 0));
	CALL(XOnlineFriendsAnswerRequest, (0, 0, 0));
	CALL(XOnlineFriendsRemove, (0, 0));
	CALL(XOnlineNotificationSetState, (0, 0, 0, 0, 0));
	CALL(XOnlineGameInviteSend, (0, 0, 0, 0, 0, 0, 0, 0));
	CALL(XOnlineFriendsRevokeGameInvite, (0, 0, 0, 0));
	CALL(XOnlineFriendsAnswerGameInvite, (0, 0, 0));
	CALL(XOnlineFriendsJoinGame, (0, 0));
	CALL(XOnlineFriendsGetAcceptedGameInvite, (0));
	CALL(XOnlineGameInviteAnswer, (0, 0, 0, 0, 0));
	CALL(XOnlineMutelistStartup, (0, 0));
	CALL(XOnlineMutelistGet, (0, 0, 0, 0, 0, 0));
	CALL(XOnlineMutelistAdd, (0, nobody));
	CALL(XOnlineMutelistRemove, (0, nobody));
	CALL(XOnlinePresenceInit, (0, 0, 0));
	CALL(XOnlinePresenceAdd, (0, 0, 0, 0));
	CALL(XOnlinePresenceClear, (0));
	CALL(XOnlinePresenceSubmit, (0));
	CALL(XOnlinePresenceGetLatest, (0, 0, 0, 0));
	CALL(XOnlineMatchSessionCreate, (0, 0, 0, 0, 0, 0, 0, 0));
	CALL(XOnlineMatchSessionUpdate, (0, 0, 0, 0, 0, 0, 0, 0, 0));
	CALL(XOnlineMatchSessionGetInfo, (0, 0, 0));
	CALL(XOnlineMatchSessionDelete, (0, 0, 0));
	CALL(XOnlineMatchSessionFindFromID, (0, 0, 0));
	CALL(XOnlineMatchSearch, (0, 0, 0, 0, 0, 0, 0));
	CALL(XOnlineMatchSearchGetResults, (0, 0, 0));
	CALL(XOnlineMatchSearchParse, (0, 0, 0, 0));
	CALL(XOnlineMatchSearchResultsLen, (0, 0, 0));
	CALL(XOnlineStatWrite, (0, 0, 0, 0));
	CALL(XOnlineStatWriteGetResult, (0, 0, 0, 0));
	CALL(XOnlineStatRead, (0, 0, 0, 0));
	CALL(XOnlineStatReadGetResult, (0, 0, 0, 0, 0));
	CALL(XOnlineArbitrationCreateRoundID, (0));
	CALL(XOnlineArbitrationRegister, (0, 0, 0, 0, 0));
	CALL(XOnlineArbitrationExtendRound, (0, 0, 0, 0));
	CALL(XOnlineArbitrationReport, (0, 0, 0, 0, 0, 0, 0));
	CALL(XOnlineStorageCreateServerPath, (0, 0, 0, 0, 0, 0));
	CALL(XOnlineStorageUploadFromMemory, (0, 0, 0, 0, 0, 0, 0, 0, 0));
	CALL(XOnlineStorageUploadByServerPath, (0, 0, 0, 0, 0, 0, 0, 0));
	CALL(XOnlineStorageDownloadToMemory, (0, 0, 0, 0, 0, 0, 0, 0));
	CALL(XOnlineStorageDownload, (0, 0, 0, 0, 0, 0, 0));
	CALL(XOnlineStorageGetProgress, (0, 0, 0, 0));
	CALL(XOnlineGetNotificationEx, (0, 0, 0));
	CALL(XOnlineMessageEnumerate, (0, 0, 0));
	CALL(XOnlineMessageCreate, (0, 0, 0, 0, 0, 0, 0));
	CALL(XOnlineMessageSetProperty, (0, 0, 0, 0, 0));
	CALL(XOnlineMessageSend, (0, 0, 0, 0, 0, 0));
	CALL(XOnlineMessageDestroy, (0));
	CALL(XOnlineMessageDetails, (0, 0, 0, 0, 0, 0));
	CALL(XOnlineMessageDetailsGetResultsProperty, (0, 0, 0, 0, 0, 0));
	CALL(XOnlineMessageDownloadAttachmentToMemory, (0, 0, 0, 0, 0, 0));
	CALL(XOnlineMessageDelete, (0, 0, 0));
	CALL(XOnlineTeamCreate, (0, 0, 0, 0, 0, 0));
	CALL(XOnlineTeamDelete, (0, nobody, 0, 0));
	CALL(XOnlineTeamMemberSetProperties, (0, nobody, nobody, 0, 0, 0));
	CALL(XOnlineTeamMemberRemove, (0, nobody, nobody, 0, 0));
	CALL(XOnlineTeamEnumerateByUserXUID, (0, nobody, 0, 0));
	CALL(XOnlineTeamMembersEnumerate, (0, nobody, 0, 0, 0));
	CALL(XOnlineTeamEnumerateGetResults, (0, 0, 0));
	CALL(XOnlineTeamMembersEnumerateGetResults, (0, 0, 0));
	CALL(XOnlineTeamGetDetails, (0, nobody, 0));
	CALL(XOnlineTeamMemberGetDetails, (0, nobody, 0));
	CALL(XOnlineTeamMemberRecruit, (0, nobody, nobody, 0, 0, 0, 0));
	CALL(XOnlineTeamMemberRecruitByName, (0, nobody, 0, 0, 0, 0, 0));
	CALL(XOnlineTeamMemberAnswerRecruit, (0, nobody, 0, 0, 0));
	CALL(XOnlineQuerySearch, (0, 0, 0, 0, 0, 0, 0, 0, 0, 0));
	CALL(XOnlineQuerySearchGetResults, (0, 0, 0, 0, 0));
	CALL(XOnlineFriendsGetTitleName, (0, 0, 0, 0));
	CALL(XOnlineFeedbackSend, (0, nobody, 0, 0, 0, 0));
	CALL(XOnlineOfferingIsNewContentAvailable, (0, 0, 0));
	CALL(XOnlineTitleUpdate, (0));
	#undef CALL
}
