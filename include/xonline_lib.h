// The online library, the client of the online service: logon, friends, messages, teams, matches, statistics, downloads. Used by every file of
// src/xonline.
// The ASN.1 coder with the Kerberos messages has xonline_asn1.h besides, the cache files have xonline_cache.h.
//
// Begin with s_task and c_client below: more than half the functions are methods of the one c_client, and nearly all work is done by tasks.
// Then read src/xonline/api.cpp, the functions that the title calls, and task.cpp, which lets a task go on. logon_start.cpp and
// logon.cpp log on, which comes before nearly everything else; web_request.cpp brings most requests of the other parts to the
// servers.
//
// Words that all comments use:
//   the title          the game that runs
//   a task             a record that stands for work under way. It begins with two pointers to methods: `run` and `cleanup`
//   run, a step        whoever has started a task calls its `run` again and again (task_continue), and each call does one step, mostly without
//                      waiting; a few steps run a small task of their own to its end. 0 = not finished, call again; below 0 = it has failed;
//                      k_online_done = it has ended well. Other positive results are listed below or in files such as content.cpp and
//                      storage_lookup.cpp. Some signal news from a task that goes on, such as k_online_logged_on from the logon,
//                      which has to be called further on to notice a lost connection
//   clean-up           `cleanup` ends a task at any time and frees it, or only what it has open if the task is part of another record
//                      (task_close). Some parts of larger tasks have no `cleanup`; the larger task ends them itself
//   the event          of a task: is set when calling `run` again can achieve something. An event of the kernel, mostly from the caller; the
//                      logon and the web requests make one themselves if they get none
//   to start           to make or fill in a task, and mostly to do its first step. What is wrong at once is the result of the start
//   a service          a server of the online service, by its number k_service_.. (network_values.h)
//   a method           one kind of call of a service, mostly a page of its own. The table of limits says how often each may be called
//   a request          a POST to a service, with the answer in memory (web_request.cpp). A download is a request whose answer goes
//                      to another task part by part (web_download.cpp); a datagram is a request in one packet
//   the head, the body of a request or an answer: the lines of HTTP, and what comes after them
//   the reply          the memory for an answer
//   a callback         a method that a request calls when it has come to a certain place
//   a ticket           of Kerberos: what the servers accept as a proof of who asks
//   a user             one of up to four players at this console who are logged on. A guest is a user with the account of another
//   a peer             a player whose state the title watches
//   news               what the server tells without being asked for each piece
//   the secure         the encrypted channel to the servers, which the network library keeps for the whole logon (network_poll_logon)
//   connection
//   the home router    the device that connects the player's own network to the internet
//   a cache file       a file of the hard disk with records of one kind, such as old answers of a server (xonline_cache.h)
//   a package          a cabinet with files that is brought and installed. The folders of a cabinet are parts that are packed for
//                      themselves; they have nothing to do with the folders of the disk
//   pooled             the memory is from the library's own heap, not from the title. These blocks have no use for their tags
//   times              s_time, qword and int64 are times of the kernel, in 100 ns since 1601; a dword counts milliseconds since the
//                      start of the console, and time-outs are milliseconds. Only s_message.time counts seconds, since 2003
#pragma once
#include "xl.h"
#include "short_addresses.h"
#include "atomic_numbers.h"
#include "win32_values.h"
#include "win32_functions.h"
#include "overlapped.h"
#include "kernel_functions.h"
#include "network_values.h"
#include "network_records.h"
#include "network_functions.h"
#include "console_records.h"

typedef unsigned short wchar;

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	// @symbol _memmove 0x320890
	void *memmove(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	unsigned int strlen(const char *);
	char *strcpy(char *, const char *);
	char *strcat(char *, const char *);
	char *__cdecl strncpy(char *, const char *, size_t);
	// @symbol _strchr 0x3219f0
	char *__cdecl strchr(const char *, int);
	int __cdecl _stricmp(const char *, const char *);
	int __cdecl _strnicmp(const char *, const char *, size_t);
	size_t __cdecl wcslen(const wchar *);
	wchar *__cdecl wcscpy(wchar *, const wchar *);
	wchar *__cdecl wcsncpy(wchar *, const wchar *, size_t);
	unsigned short __cdecl _byteswap_ushort(unsigned short);
	char *__stdcall lstrcpynA(char *, const char *, int);
	int __stdcall lstrlenW(const wchar *);
	int __stdcall MultiByteToWideChar(dword, dword, const char *, int, wchar *, int);
	int __stdcall WideCharToMultiByte(dword, dword, const wchar *, int, char *, int, const char *, int *);
	int __stdcall GetFileSizeEx(void *, union s_large *);
	void __stdcall GetSystemTimeAsFileTime(void *file_time);        // the time now, see "times" above
	int __stdcall GetFileTime(void *, qword *, qword *, qword *);
	int __stdcall GetFileAttributesExA(const char *, int, void *);
	void *__stdcall FindFirstFileA(const char *, struct s_find_data *);
	int __stdcall FindNextFileA(void *, struct s_find_data *);
	int __stdcall GetDiskFreeSpaceExA(const char *, qword *, qword *, qword *);
	void __stdcall XCloseContentSignatures(void *);
	void *__stdcall XLoadContentSignaturesEx(dword title_id, const char *directory);   // 0 = this title
	void *__stdcall XCalculateSignatureBegin(dword kind);                 // INVALID_HANDLE_VALUE on failure
	dword __stdcall XCalculateSignatureUpdate(void *, const void *, dword);
	dword __stdcall XCalculateSignatureEnd(void *, void *);
	__declspec(dllimport) extern byte XboxHDKey[k_key_size];
}

// a function of the C runtime
extern "C" int __cdecl atoi(const char *);

// results of the tasks and of the public functions: 0 = good, or the task goes on; below 0x80000000 a success
#define k_online_done               0x1500f0    // the task has ended well
#define k_online_news               0x1500f1    // there is something new for the title; the task goes on
#define k_online_idle               0x1500f2    // nothing to do for now; the task goes on
#define k_online_logged_on          0x1510f0    // of the logon task: the logon is complete
#define k_online_users_changing     0x1513f0    // the new tickets are in use, the server is told about the users
#define k_online_users_changed      0x1513f1    // the change of the users has ended
#define k_stats_file_wanted         0x159203    // the statistics are written, a file has to follow
#define k_online_wrong_size         0x80150001  // a buffer, a list or an answer is too small, or sizes in it do not fit
#define k_online_not_logged_on      0x80150002
#define k_online_no_user            0x80150003  // nobody is logged on there
#define k_online_bad_guest          0x80150004  // a guest where none is allowed, or one whose host is missing
#define k_online_not_started        0x80150005  // the library is not started
#define k_online_unexpected         0x80150007  // an answer or a head that cannot be read; at the logon also a socket that cannot be had
#define k_online_no_memory          0x80150008
#define k_online_busy               0x80150009  // there is one already, or it is not finished
#define k_online_bad_reply          0x8015000a  // the server sent something else
#define k_online_not_written        0x8015000b  // the account of the console could not be written to the disk
#define k_online_wrong_type         0x8015000c  // the attribute has another type
#define k_online_too_often          0x80150011  // the time between two calls of the method is not over
#define k_online_replaced           0x80150012  // a later request has taken the place of this one
#define k_online_no_cable           0x80151000
#define k_online_cannot_log_on      0x80151001  // what the caller sees of the details 0x801519xx
#define k_online_presence_refused   0x80151003  // the presence server answered 0x80152001
#define k_online_connection_lost    0x80151004
#define k_online_closed_by_server   0x80151005  // the connection was lost with reason 2
#define k_online_no_such_user       0x80151006  // user unknown, or wrong key; or more than the four users
#define k_online_service_not_wanted 0x80151100  // the logon did not ask for this service
#define k_online_change_failed      0x80151300  // change of the users
#define k_online_teams_unknown      0x80152102  // the teams of the users have to be asked for first
#define k_online_teams_forbidden    0x80154005  // the account has the flag no_teams

// results of the logon
#define k_logon_details          0x80151900  // the group of the following ones, which the title does not see,
#define k_logon_details_mask     0xffffff00  // and the bits that say so
#define k_logon_no_address       0x80151901  // no complete network address
#define k_logon_name_not_found   0x80151903
#define k_logon_name_timeout     0x80151904
#define k_logon_console_refused  0x80151905  // unknown to the servers, or without an identity
#define k_logon_account_failed   0x80151906  // the account of the console
#define k_logon_account_timeout  0x80151907
#define k_logon_ticket_failed    0x80151908  // the ticket for users and console
#define k_logon_ticket_timeout   0x80151909
#define k_logon_services_failed  0x8015190a  // the tickets of the services
#define k_logon_services_timeout 0x8015190b
#define k_logon_account_outdated 0x8015190c  // the servers want the console to get a new account
#define k_logon_connection_failed 0x8015190e
#define k_logon_presence_failed  0x8015190f
#define k_logon_timeout          0x80151911
#define k_logon_console_failed   0x80151914  // the last request, the one for the console itself
#define k_logon_ticket_refused   0x80151915  // the ticket is revoked, expired or damaged
#define k_logon_not_saved        0x80151916  // only the saved ticket was wanted, and there is none that is still good

// results of the search for the home router, and of the request to forward a port
#define k_router_error_not_found  0x80151917  // no router answered
#define k_router_error_bad_answer 0x80151918  // or it refuses
#define k_router_error_no_network 0x80151919  // sending or receiving failed
#define k_router_error_port_taken 0x8015191a  // another device has the port

// results: friends
#define k_friends_list_full     0x80152002  // 100 friends
#define k_friends_own_request   0x80152004  // it is the user's own request, which only the other one can answer
#define k_friends_no_buffers    0x80152006  // the network has no memory: given to the title in place of k_e_no_buffers
#define k_friends_known_already 0x80152007  // a friend already, or a request is open
#define k_friends_no_such_user  0x80152008  // not in the list of friends, or the service knows nobody of that name
#define k_friends_own_name      0x8015200a  // a user wants to be a friend of the same user, or to block that one
#define k_friends_same_title    0x8015200b  // the friend plays this title: nothing to keep for another one
#define k_friends_not_started   0x8015200c  // the task for friends or for blocked users does not run

// results: teams, check of texts
#define k_teams_not_recruited 0x8015210b    // there is no recruiting message of this team
#define k_check_refused       1             // a success of the check: the server has answered and refuses at least one of the texts

// results: matches
#define k_match_no_such_session 0x80155100  // not one of this console's sessions
#define k_match_failed          0x8015511e  // the server did not answer with status 200

// results: messages
#define k_messages_incomplete   0x155a01    // a success: not everything has come from the server yet
#define k_messages_not_to_all   1           // a success of a sent message: at least one receiver did not get it
#define k_messages_not_found    0x80155a01
#define k_messages_is_file      0x80155a02  // the attribute has to be downloaded
#define k_messages_no_attribute 0x80155a03  // the message has none with this key
#define k_messages_no_details   0x80155a05  // the message has no attributes
#define k_messages_too_large    0x80155a08  // more than 4 KB of attributes

// results: files on the storage server
#define k_storage_not_changed   0x15c013    // the installer then keeps what is there
#define k_storage_too_large     0x8015c003  // more than the limit in the name
#define k_storage_no_files      0x8015c004  // the folder has no files
#define k_storage_bad_name      0x8015c005  // the record of the name is damaged
#define k_storage_bad_text      0x8015c008  // the text of the name cannot be converted, is too long, or has no slash
#define k_storage_bad_facility  0x8015c009
#define k_storage_wrong_packing 0x8015c00e  // the file is not packed as expected, in one block or as a cabinet, or its head is wrong

// errors of Win32 that only this library uses; the others are in win32_values.h
#define ERROR_NOT_READY         21
#define ERROR_BAD_LENGTH        24
#define ERROR_BAD_NETPATH       53
#define ERROR_BAD_NET_RESP      58
#define ERROR_TOO_MANY_NAMES    68
#define ERROR_DIR_NOT_EMPTY     145
#define ERROR_MORE_DATA         234
#define ERROR_NO_MORE_ITEMS     259                 // also as the result of the list of files
#define ERROR_FILE_INVALID      1006
#define ERROR_SERVICE_SPECIFIC_ERROR 1066
#define ERROR_USER_EXISTS       1316
#define ERROR_NO_SUCH_USER      1317
#define ERROR_TIMEOUT           1460

// The same errors, and some of the sockets, as results. HRESULT_FROM_WIN32 makes these numbers when the program runs
#define k_e_invalid_data            (0x80070000 | ERROR_INVALID_DATA)
#define k_e_bad_length              (0x80070000 | ERROR_BAD_LENGTH)
#define k_e_bad_netpath             (0x80070000 | ERROR_BAD_NETPATH)
#define k_e_bad_net_resp            (0x80070000 | ERROR_BAD_NET_RESP)
#define k_e_too_many_names          (0x80070000 | ERROR_TOO_MANY_NAMES)
#define k_e_file_exists             (0x80070000 | ERROR_FILE_EXISTS)
#define k_e_disk_full               (0x80070000 | ERROR_DISK_FULL)
#define k_e_insufficient_buffer     (0x80070000 | ERROR_INSUFFICIENT_BUFFER)
#define k_e_more_data               (0x80070000 | ERROR_MORE_DATA)
#define k_e_file_invalid            (0x80070000 | ERROR_FILE_INVALID)
#define k_e_service_specific_error  (0x80070000 | ERROR_SERVICE_SPECIFIC_ERROR)
#define k_e_not_found               (0x80070000 | ERROR_NOT_FOUND)
#define k_e_user_exists             (0x80070000 | ERROR_USER_EXISTS)
#define k_e_no_such_user            (0x80070000 | ERROR_NO_SUCH_USER)
#define k_e_timeout                 (0x80070000 | ERROR_TIMEOUT)
#define k_e_address_not_available   (0x80070000 | WSAEADDRNOTAVAIL)
#define k_e_connection_reset        (0x80070000 | WSAECONNRESET)     // the connection ended too early
#define k_e_no_buffers              (0x80070000 | WSAENOBUFS)
#define k_e_connection_timed_out    (0x80070000 | WSAETIMEDOUT)
#define k_not_accepted            ((long)0xc000006d)  // STATUS_LOGON_FAILURE: the answer is not to be trusted
#define k_not_built               ((long)0xc000009a)  // STATUS_INSUFFICIENT_RESOURCES: also when the coding of a message fails
#define LAST_ERROR()            HRESULT_FROM_WIN32(GetLastError())

// Lets a task run until one of its steps returns something else than 0, and waits as long, mostly for the disk. `result` gets that value.
#define RUN_TO_END(task) \
	do \
		result = task_continue(task); \
	while (result == 0)

// results of the callbacks and of the tasks that a request calls
#define k_request_part_ready 0x15fffd  // the buffer is full, or the last part of the answer is in it: the caller has to take it
#define k_request_again      0x15fffe  // a new request is in the buffer: connect once more
#define k_request_not_needed 0x15ffff  // everything is there already: no request

// error codes in the answers of the ticket servers (Kerberos, RFC 4120). ticket_decode_reply and services_ticket_decode_reply return them in
// the lower half of their result
#define SERVER_ERROR(result) ((result) & 0xffff)
#define KDC_ERR_C_PRINCIPAL_UNKNOWN 6
#define KDC_ERR_CLIENT_REVOKED      0x12
#define KDC_ERR_TGT_REVOKED         0x14
#define KDC_ERR_PREAUTH_FAILED      0x18
#define KDC_ERR_PREAUTH_REQUIRED    0x19
#define KRB_AP_ERR_BAD_INTEGRITY    0x1f
#define KRB_AP_ERR_TKT_EXPIRED      0x20
#define KRB_AP_ERR_SKEW             0x25  // our clock is wrong; the answer has set it

// the services by number, k_service_presence and so on, are in network_values.h
#define k_no_service         0xffffffff
#define k_texts_method       0   // the only method of k_service_texts that is used here
#define k_no_method          -1  // of a request that is not in the table of limits

// the services of a logon
#define k_service_places     16          // a logon can have this many
// s_services_ticket: up to 12 services are in ids. If there are more, the first 12 with a number below 0x100 are in short_ids, the others in
// long_ids; nothing checks that these are 4 at most
#define k_short_list_count   12
#define k_long_list_count    4
#define k_send_rate_bits     0xffffff00  // of s_services_ticket.send_limits
#define k_send_wait_bits     0xff
#define k_service_pending    1           // s_service.result: none yet; the next ticket is asked for it
#define k_service_error_1101 0x80151101  // a result of the presence service that a ticket can bring; what it means is not visible here

// the servers for presence, notices and teams: places in g_online_message_services, the first two also in g_online_presence_paths
#define k_presence_server     0
#define k_notification_server 1
#define k_teams_server        2

// requests to these servers
#define k_presence_fetch_news           8      // to the notification server
#define k_presence_remove_friend        0x3ed
#define k_presence_accept_friend        0x3ee
#define k_presence_refuse_friend        0x3ef
#define k_presence_block                0x3f0
#define k_presence_unblock              0x3f1
#define k_presence_withdraw_invitations 0x3f3
#define k_presence_answer_invitation    0x3f4
#define k_presence_leave                0x400  // to the presence server: a user is gone
#define k_presence_fetch_lists          0x401
#define k_presence_0407                 0x407
#define k_presence_watch_peers          0x412
#define k_presence_stop_watching        0x413
#define k_presence_ask_friend           0x416
#define k_presence_game_invite          0x417

// which method of the service these requests count as; each has its own limit of how often it may be called
#define k_presence_method_0407  0
#define k_presence_method_other 1
#define k_presence_method_news  2  // all requests to the notification server
#define k_presence_method_watch 3
#define k_presence_method_stop  4  // no longer to watch

// kinds of news that wait at the notification server; NEWS_BIT is the bit of a kind in what network_get_first_notice returns
#define k_news_list_0      0  // both are changes of the list of friends
#define k_news_list_1      1
#define k_news_states      2  // what friends do
#define k_news_invitations 3  // from friends
#define k_news_answers     4  // to the user's invitations
#define k_news_of_peers    6  // about watched players
#define NEWS_BIT(kind)   (1 << (kind))

// requests about teams
#define k_teams_of_user           0x408
#define k_team_members            0x409
#define k_team_create             0x40a
#define k_team_delete             0x40b
#define k_team_remove_member      0x40c
#define k_team_set_member         0x40e
#define k_team_recruit            0x40f  // this and the next are sent by message_requests.cpp, this one with a message
#define k_team_answer             0x410
#define k_teams_for_request       0x411  // for a request that carries them
#define k_teams_for_request_reply 0x45c

// room for the teams of the users that go along with a request, in bytes (teams_pack_info)
#define k_teams_of_one_size 0x54   // the most for one user: 12 of head, the ids of eight teams, 8 of data
#define k_teams_of_all_size (6 + k_most_users * k_teams_of_one_size)   // the most for all users, with the 6 bytes in front

// requests to the server for messages
#define k_message_method_other   0    // each has its own limit of how often it may be called
#define k_message_method_send    1
#define k_message_method_details 2
#define k_request_list           0xd
#define k_request_one            0xe  // one message without its attributes
#define k_request_details        0xf  // one with them; may change its flags
#define k_request_delete         0x10
#define k_request_send           0x11

// the replies to them, in the same order
#define k_reply_list             0x66
#define k_reply_one              0x67
#define k_reply_details          0x68
#define k_reply_deleted          0x69
#define k_reply_message_sent     0x6a

#define k_message_path           "/xpnfront/xmessaging.srf"  // the page for all of these requests

// the ticket servers: places in c_client.servers
#define k_server_for_accounts 0  // the account of a console
#define k_server_for_tickets  1  // the ticket for users and console
#define k_server_for_services 2  // the tickets for services
#define k_ticket_server_count 3

// how far a step of the logon is (the two-bit fields of s_logon_task)
#define k_logon_step_running 1
#define k_logon_step_done    2
#define k_logon_step_failed  3

// states of the logon
#define k_logon_address        1   // waits until the console has an address
#define k_logon_start_account  9
#define k_logon_account        10  // waits for the account of the console
#define k_logon_start_ticket   11
#define k_logon_ticket         12  // waits for the ticket for users and console
#define k_logon_start_services 13
#define k_logon_services       14  // waits for the tickets of the services
#define k_logon_take_services  15  // puts the new tickets into use
#define k_logon_connection     16  // waits for the secure connection
#define k_logon_presence       17  // waits for the presence server
#define k_logon_ask_key        19  // asks for the signing key
#define k_logon_key            20
#define k_logon_probe          21  // waits until the kind of router is known
#define k_logon_over           99  // logged on, or failed; the connection is watched

// whether a saved ticket was used
#define k_saved_not_wanted 0
#define k_saved_searched   1
#define k_saved_used       2
#define k_saved_missing    3

// states of the tasks that get tickets
#define k_ticket_search_file 2     // looks for a saved ticket
#define k_ticket_read_file   3     // it is being read
#define k_ticket_not_saved   4
#define k_ticket_ask         5
#define k_ticket_lookup      6     // waits for the address of the server
#define k_ticket_requests    7     // one request after the other: each user, then the console
#define k_ticket_answer      8     // waits for the answer, repeats the request
#define k_ticket_pause       0x12  // two seconds after a new account
#define k_ticket_done        99

#define k_ticket_message_size 0x5c0  // bytes: the most for a request to a ticket server, and for its answer
// Is more than half of the ticket's life over?
#define TICKET_IS_OLD(ticket, now) ((now) > (ticket)->start && ((ticket)->end - (ticket)->start) * 50 < ((now) - (ticket)->start) * 100)
#define k_ticket_capacity     1024   // bytes that a coded ticket may have
#define k_ticket_repetitions  2      // this many times a request is sent again because of an error in the answer
// requests that a ticket has room for: six tries in all (g_online_ticket_tries), at one address after the other, and these two repetitions
#define k_ticket_nonces       8

// what became of a request for a ticket (the three-bit fields)
#define k_request_sent         1
#define k_request_done         2
#define k_request_refused      3  // or a bad answer
#define k_request_not_sent     4
#define k_request_not_received 5
#define k_request_no_memory    6
#define k_request_timed_out    7

// bytes that a value takes in the stream of changes of the statistics, with the tag of one byte in front of it
#define k_size_empty  1            // the tag alone
#define k_size_byte   2
#define k_size_word   3            // also the number of a column
#define k_size_dword  5
#define k_size_qword  9
#define k_size_user   9
#define k_size_double 9
#define k_size_team   (4 * k_size_user)

// s_service_task.state
#define k_service_task_send     0  // the request goes out at the next step
#define k_service_task_wait     1  // for the answer
#define k_service_task_answered 2  // here a method of the task may look at the answer
#define k_service_task_done     3  // or not begun yet; the task can be used again

// states of the cache files of the client
#define k_cache_opening 1
#define k_cache_open    2
#define k_cache_storing 3  // a record is being stored
#define k_cache_stored  4
#define k_cache_saving  5  // the blocks in memory are being written: head, latest entry and table
#define k_cache_saved   6
#define k_cache_none    8  // not to be used

// cache_store: only the data is written at once in any case
#define k_save_later 0     // its entry in the table and the latest one change in memory; cache_save writes them
#define k_save_now   1     // they are written with it

// storage_lookup_start: whether the file with earlier answers is used. Nothing here asks for a look-up without it
#define k_lookup_with_cache 0

// where a function takes the memory for its task or request from
#define k_from_title    0  // memory_allocate, the title's own function
#define k_from_own_heap 1  // heap_allocate, the heap of the library; "pooled"

// kinds of cache files: the place in c_client.caches. Nothing here opens a file of the kinds 6, 9, 11 and 12
#define k_cache_kind_logons       0   // when each user was logged on last
#define k_cache_kind_tickets      1   // for users and console
#define k_cache_kind_services     2   // tickets for the services
#define k_cache_kind_friends      3   // the lists of friends
#define k_cache_kind_blocked      4   // the lists of blocked users
#define k_cache_kind_content      5   // answers to the question for new content
#define k_cache_kind_title_names  7
#define k_cache_kind_invitation   8   // an accepted invitation, for the title that is started because of it
#define k_cache_kind_server_names 10  // servers by their names
#define k_cache_kind_count        13

// sectors of the settings on the hard disk, for read_settings_sector
#define k_settings_machine       1      // the account of the console
#define k_settings_places        3      // which of the next ones have an account: s_account_place
#define k_settings_accounts      4      // the first of eight, one for each account
#define k_settings_sector_size   0x1ec  // bytes that a sector has for us
#define k_gsrv_settings_offset   12     // the domain GSRV has sectors of its own, so many after the others
#define SETTINGS_FIRST(client) ((client)->domain_letters[0] == k_domain_gsrv ? k_gsrv_settings_offset : 0)  // added to the numbers above

// state of the secure connection: result of network_poll_logon, whose other numbers are not needed here (k_logon_none and so on in xnet.h)
#define k_connection_lost 1
#define k_connection_on   6
#define k_close_reason_2 2  // why the server has closed it; what it means is not visible here

// c_client.user_marks
#define k_user_noted_by_presence 1  // the presence server has answered with an error or a note about this user
#define k_user_refused           2  // by the ticket servers

// s_player.flags
#define k_player_lists_fetched    1
#define k_player_new              2     // the states in the list of friends are of an earlier logon
#define k_player_invites_over     4     // the user's invitations were withdrawn while no friends task ran
#define k_player_friends_changed  8     // the title has to be told
#define k_player_busy             0x10  // the task of the user is not in its steady state
#define k_player_news_fetched     0x20  // the changes of the list that waited at the server have all been fetched once
#define k_player_read_messages    0x40  // the list of messages has to be read from the server
#define k_player_messages_loading 0x80  // the list, or details of it that a listener wants, are still to come

// s_friend.state, the same bits in s_peer_flags
#define k_friend_online              1
#define k_friend_hidden              4            // on, but wants to look as if not
#define k_friend_joinable            0x10         // others can join the game
#define k_friend_guests              0x60         // how many guests of this friend are on
#define k_friend_sent_invite         0x4000000    // the user has invited the friend
#define k_friend_invited_us          0x8000000    // an invitation of the friend is open
#define k_friend_accepted            0x10000000   // the friend's answer to the user's invitation
#define k_friend_refused             0x20000000
#define k_friend_asked_by_us         0x40000000   // friendship asked for by the user
#define k_friend_asks_us             0x80000000   // or by the other one
#define k_friend_our_invite_bits     0x34000000   // the user's invitation and its answer
#define k_friend_invite_bits         0x3c000000
#define k_friend_request_bits        0xc0000000   // friendship asked for, not agreed yet
#define k_friend_own_bits            0xfc000000   // kept here; the server sends the others with the friend's state

// The first part of the order of friends and of watched players, for friends_compare and online_compare_peers: compares two sets of the marks
// above, and leaves the function with `order` if they differ. In front are those who invite the user, then who has accepted an invitation, was
// invited and has not refused, asks to be a friend (at the top that mark would be the sign, so it is moved one place down), was asked.
#define COMPARE_MARKS(order, first, second) \
	if (first != second) \
	{ \
		order = (second & k_friend_invited_us) - (first & k_friend_invited_us); \
		if (order != 0) \
			return order; \
		order = (second & k_friend_accepted) - (first & k_friend_accepted); \
		if (order != 0) \
			return order; \
		order = ((second & k_friend_sent_invite) && !(second & k_friend_refused)) - ((first & k_friend_sent_invite) && !(first & k_friend_refused)); \
		if (order != 0) \
			return order; \
		order = ((second >> 1) & k_friend_asked_by_us) - ((first >> 1) & k_friend_asked_by_us); \
		if (order != 0) \
			return order; \
		order = (second & k_friend_asked_by_us) - (first & k_friend_asked_by_us); \
		if (order != 0) \
			return order; \
	}

// the version of a list of friends or of blocked users, if it is not a number of the server
#define k_list_no_version  0      // the list is not right: the next logon takes all of it from the server
#define k_list_not_changed -1     // during a logon: the server has the same list, so it need not be stored

// the version of a friend
#define k_friend_no_version   -1  // being removed, or known only from news about the state; is at the end of the list
#define k_friend_no_version_2 -2  // the same, but such an entry is sorted like the others; nothing here sets it

// answers to an invitation
#define k_invite_no     0
#define k_invite_yes    1
#define k_invite_remove 2  // takes the friend out of the list

// s_friends_task.kind
#define k_friends_task_request     0  // waits for one request; nothing makes it
#define k_friends_task_lists       1  // fetches the lists of all users after the logon
#define k_friends_task_sender      2  // owns the messages under way
#define k_friends_task_of_user     3  // keeps the list of one user up to date
#define k_friends_task_block_list  4  // brings changes of the lists of blocked users into the file
#define k_friends_task_get_blocked 5  // reads the list of blocked users for the title

// s_friends_task.state
#define k_friends_state_open       0   // the file has to be opened
#define k_friends_state_find       1   // when it is open the record is looked for
#define k_friends_state_found      2   // when the record is there it is used
#define k_friends_state_close      3   // waits until the file is closed
#define k_friends_state_reply      4   // waits for the lists from the server
#define k_friends_state_running    5   // takes news about friends
#define k_friends_state_stop       6   // the title wants to end the task: write the list into the file
#define k_friends_state_idle       7   // waits for a change of the blocked users
#define k_friends_state_save_open  8   // the file has to be opened for saving
#define k_friends_state_save       9
#define k_friends_state_saved      10  // when the list is stored: the next one, or the file is closed
#define k_friends_state_save_close 11
#define k_friends_state_done       12

// types of messages
#define k_message_from_title           1  // the text or the file of a title
#define k_message_friend_request       2
#define k_message_game_invite          3
#define k_message_team_recruit         4
#define k_message_competition_reminder 5
#define k_message_competition_request  6
#define k_message_type_7               7  // cannot be sent by a user

// flags of a message
#define k_message_has_file          4         // a file, a word and a number that come together
#define k_message_has_text          8         // a text and its language
#define k_message_about_team        0x40      // the context is a team
#define k_message_about_competition 0x80      // the context is a competition
#define k_message_of_listed_title   0x100     // of a summary: from another title that the title has named
#define k_message_details_wanted    0x200000  // set here: a listener waits for the attributes
#define k_message_for_any_title     0x800000  // a game invitation is wanted even if it comes from another title

// flags for messages_is_wanted
#define k_wanted_always           1
#define k_wanted_by_any_title     4
#define k_wanted_by_listed_titles 0x20

// types of attributes of a message; the type is the high byte of a key
#define k_attribute_nothing  1
#define k_attribute_byte     2
#define k_attribute_word     3
#define k_attribute_dword    4
#define k_attribute_qword    5
#define k_attribute_text     6   // UTF-8 on the way, wide characters for the title
#define k_attribute_qword_7  7   // handled like k_attribute_qword
#define k_attribute_blob     8   // a word for the size, then the bytes
#define k_attribute_file     9   // stored apart, the message has its size and its name
#define k_attribute_bool     10
#define k_attribute_dword_11 11  // handled like a dword

// the ids of attributes with a fixed meaning; the id is the low byte of a key
#define k_id_file                      0xc1
#define k_id_file_word                 0xc2
#define k_id_file_number               0xc3       // not 0
#define k_id_text                      0xc4
#define k_id_language                  0xc5
#define k_id_first_of_type             0x81       // of an invitation the session
#define k_key_file                     0x9c1      // k_attribute_file and k_id_file
#define k_attribute_session            0x581      // of an invitation: the session

// states of a message task
#define k_task_uploading 0  // the files go first
#define k_task_sent      1  // the request is under way
#define k_task_finished  2  // the result is in the request

// files of messages and of packages
#define k_file_is_path    2       // flag of a file: the title gives a path, not the bytes
#define k_file_is_folder  0x10    // FILE_ATTRIBUTE_DIRECTORY
#define k_file_name_size  0x44    // bytes of the name of a file on the server, with a 0 at the end
#define k_wide_file_name  0x100   // room for such a name in 16-bit characters
#define k_file_continued  0x8000  // attribute of a cabinet's file: a further part, date and time are its place

// attributes of a search: the type is in the id
#define k_query_number 0         // 8 bytes
#define k_query_text   0x100000  // UTF-8 on the line, 16-bit characters for the title
#define k_query_bytes  0x200000
#define k_query_null   0xf00000  // without a value
#define k_query_type   0xf00000  // the bits of the type

// columns of the statistics with a number of their own
#define k_column_id_text 0xfffb  // up to 0x300 bytes of text
#define k_column_id_name 0xfffd  // the name of the player, up to 32 characters

// s_package.state: the place in the table g_online_package_steps
#define k_package_state_wait_servers     0   // the list of servers, or the request of a plain package
#define k_package_state_start            1
#define k_package_state_read_cache       2   // the head of the cache file is read
#define k_package_state_delete_old       3   // the old folder is being deleted
#define k_package_state_make_folder      4   // the folder of the cache file is being made
#define k_package_state_find_file        5   // resumed: looks for the first file of the folder
#define k_package_state_check_installed  6
#define k_package_state_wait             7   // for wait_task, then next_state
#define k_package_state_receive_head     8
#define k_package_state_wait_signature   9   // the server's word on the signature
#define k_package_state_unpack           10
#define k_package_state_open_file        11
#define k_package_state_write_file       12
#define k_package_state_save_progress    13  // the number of the folder goes into the cache file
#define k_package_state_make_file_folder 14  // the folder of the next file is being made
#define k_package_state_check_file_list  15
#define k_package_state_finish           16  // marks the signature file as complete
#define k_package_state_delete_cache     17
#define k_package_state_wait_end         18  // for end_task
#define k_package_state_done             19

// s_package.flags
#define k_package_reading       1           // the cache file is read
#define k_package_writing       2
#define k_package_plain         0x1000000   // not encrypted; a server checks the signature
#define k_package_counted       0x2000000   // counted in install_count
#define k_package_utility_drive 0x4000000   // formats the utility drive first; has a second signature file, target.xbx
#define k_package_fresh         0x8000000   // no question for servers, no look for an earlier part
#define k_package_not_installed 0x10000000  // looked already: it is not installed
#define k_package_continued     0x20000000  // the next entry goes on with the open file
#define k_package_resumed       0x40000000  // the cache file of an earlier attempt is used
#define k_package_done          0x80000000  // nothing more to receive

// s_request.flags
#define k_request_own_event         1           // the event was made here
#define k_request_head_unsent       2           // the first block, with the head, is not sent yet
#define k_request_keeps_file        4           // the file is not closed at the end
#define k_request_fills_reply_bit   8           // k_request_fills_reply as a bit of flag_bytes[2]
#define k_request_counted           0x10000     // is in the list of calls of its method
#define k_request_replaced          0x20000     // a later call takes its place
#define k_request_fills_reply       0x80000     // the first bytes of the content go to a buffer of their own
#define k_request_shut_down_sending 0x100000    // tell the server that nothing more is sent, whatever its address is
#define k_request_part_full         0x200000    // cleared when the caller reads the results: the buffer is free again
#define k_request_by_parts          0x400000    // the answer is larger than the buffer and comes in parts
#define k_request_size_unknown      0x800000    // the answer ends with the connection
#define k_get_without_host          0x1000000   // the caller gives these lines
#define k_get_without_type          0x2000000
#define k_post_http_1_1             0x8000000   // else 1.0
#define k_post_without_type         0x10000000
#define k_request_event_comes       0x20000000  // a transfer has just begun: do not call the task again at once
#define k_request_plain_socket      0x40000000  // the socket gets k_option_plain: it may talk without protection
#define k_request_is_download       0x80000000  // the kind of request with web_download_run

// s_request.wait.state
#define k_part_comes 0   // the next part of the body is on its way
#define k_part_ready 1

// s_web_request.state of a download
#define k_download_wait_before 0
#define k_download_wait_delay  1
#define k_download_connect     2
#define k_download_send        3
#define k_download_receive     4
#define k_download_block       5  // the task for a block has the full buffer
#define k_download_wait_after  6
#define k_download_end         7
#define k_download_done        8

// s_web_request.head: how far the answer is
#define k_head_reading 1  // the lines of the head are being read
#define k_head_reply   2  // content goes to the reply
#define k_head_open    3  // the head, or the part of the content that goes elsewhere, is not through

// s_upload_calls.notify: what happens next
#define k_notify_before 0  // the task before the request is about to run
#define k_notify_block  1  // the task for a block
#define k_notify_after  2  // the task after the request

// tasks for folders (folder_tasks.cpp)
#define k_folder_make       0  // s_folder_task.kind
#define k_folder_delete     1  // with everything in it
#define k_folder_find       2  // nothing in the library asks for it
#define k_make_without_last 1  // flag: the last part of the path is the name of a file

// a package on the disk
#define k_place_given 12           // s_package.place: the caller gives the path of the folder
#define k_cache_file  "cache.xcd"  // in the folder of a package while it is installed: its head, and how far the installation has come

// storage: whose a file is; it also decides about the folder on the disk (g_online_storage_folders)
#define k_facility_limited 1  // files that belong to statistics; only 20 of their folders stay on the disk
#define k_facility_message 2  // files of messages
#define k_facility_team    3
#define k_facility_title   4
#define k_facility_user    5

// storage: what the record of a name is made for (s_storage_name.action)
#define k_action_write 1
#define k_action_read  2

// storage: how a file is packed
#define k_packing_cabinet 0  // a folder with files
#define k_packing_block   1  // one block of memory

// storage: sizes in bytes, names
#define k_storage_name_most 0x198              // the record of a name with the head for the server after it
#define k_storage_text_most 0x100              // the name as 8-bit text, with the zero
#define k_signature_file    "contentmeta.xbx"  // in each folder: the signatures of its files
#define k_storage_from_own_heap 30             // number of the bit in the flags of an upload: the memory is from the heap of the library

// sockets and network
#define k_http_ok            200
#define k_http_bad_request   400         // the first status that is an error
#define k_port_online        3074
#define k_calls_kept         8           // of each method of a service, see s_method
#define k_port_kerberos      0x5800      // 88 in network order
#define k_request_timeout    30000       // ms
#define k_long_timeout       60000       // ms: for files and for names

// the second argument of file_transfer_start and of socket_transfer_start
#define k_file_write     0
#define k_file_read      1
#define k_socket_receive 0
#define k_socket_send    1

// tags of the memory blocks
#define k_text_check_tag      0xa7
#define k_account_tag         0x2010
#define k_ticket_tag          0x2014
#define k_ticket_task_tag     0x2015
#define k_machine_task_tag    0x2016
#define k_console_task_tag    0x2017
#define k_services_ticket_tag 0x2018
#define k_services_task_tag   0x2019
#define k_client_tag          0x8001
#define k_logon_task_tag      0x801a
#define k_router_task_tag     0x8043
#define k_friends_task_tag    0x1f
#define k_friends_body_tag    0x20
#define k_message_task_tag    0x91
#define k_friends_list_tag    0x2033
#define k_block_list_tag      0x2034
#define k_open_request_tag    0x8021
#define k_message_list_tag    0x8092
#define k_team_tag            0x80a6

// sizes and limits
#define k_most_listeners 8       // to messages, see s_listener
#define k_most_notices   8       // that wait for the title in the ring of a player
#define k_most_users     4       // at one console
#define k_name_size      0x10    // bytes of the name of a user or a console
#define k_session_size   8       // bytes of the id of a session, the game that a player is in
#define k_message_head   0x20    // size of the head, which is not counted in the size of a message
#define k_most_accounts  16      // of a console: eight on the hard disk, and one on each of eight memory units
#define k_machine_and_country (sizeof(s_machine) + 4)   // bytes of a sector k_settings_machine: c_client.machine, and `country` after it
#define k_most_friends   100
#define k_most_blocked   250     // users in a list of blocked users
#define k_most_peers     1000    // players that a user can watch
#define k_sent_users     20      // about whom a user has sent feedback: this many are remembered
#define k_most_messages  125     // in the list of a user
#define k_answer_room    0x100   // for the head of an answer
#define k_most_details   0x1000  // bytes of the attributes of a message
#define k_most_files     16      // of a message
#define k_most_new       4       // new messages that are fetched one by one; if there are more, the list is read
#define k_newest         3       // this many messages have their number after a counter
#define k_counter_words  15      // dwords of all counters
#define k_most_teams     8       // of a user
#define k_known_sessions 4       // places in c_client.own_sessions
#define k_most_requested 4       // names of titles in one request
#define k_attributes_head 4      // of an s_attributes: count and used
#define ATTRIBUTE_LIST_SIZE(count) ((count) * sizeof(s_message_attribute) + k_attributes_head)   // bytes of an s_attributes; the data follow
#define k_size_field     2       // in front of the bytes of a text or a blob in the data of the attributes
#define k_sector_mask    (k_sector_size - 1)   // a file without buffers is read and written in whole sectors
#define WHOLE_SECTORS(size) (((size) + k_sector_mask) & ~k_sector_mask)   // rounded up
#define k_cluster_shift  14
#define CLUSTER_SIZE     (1 << k_cluster_shift)   // of the hard disk, 16 KB
#define k_cluster_mask   (CLUSTER_SIZE - 1)
#define WHOLE_CLUSTERS(size) (((size) + k_cluster_mask) & ~k_cluster_mask)   // rounded up
#define k_cabinet_block_size 0x8000   // bytes of a file in one block of a cabinet, and what is read at once
#define k_most_folders   100     // in a cabinet
#define k_most_folder_depth 128  // of a tree on the disk: s_walk_task.finds; nothing checks it

// other numbers
#define k_triple_des          1         // number of the cipher for XcKeyTable_36d1fa and XcBlockCryptCBC_36d1f4
#define k_triple_des_table    0x180     // bytes of the table that is made of its key

#define k_serial_size         12        // digits of the serial number of a console
#define k_hash_plain          1         // no key, no encryption: only SHA-1
#define k_hash_size_unknown   -1        // s_hash.size
#define k_list_plain          4         // flag of s_file_list that the caller may give: the list is not encrypted
#define k_unpack_window       0x8000    // bytes: the unpacker of a package reaches back this far
#define k_unpack_block_starts 1
#define k_unpack_in_block     2
#define k_guest_number_mask   3         // 0 = the owner of the account
#define k_length_symbols      249       // of the code for the lengths of long matches
#define k_literals            0x100     // symbols of the main code that are bytes; after them k_slot_symbols for each slot of distances:
#define k_slot_symbols        8         // seven lengths of a match, and one for all that are longer
#define k_main_symbols        (k_literals + 291 * k_slot_symbols)   // room for 291 slots; a window of k_unpack_window has far fewer
#define k_nothing_seen        0x100     // what `seen` in c_player_events begins with; the counters count in steps of 0x100
#define k_reply_result_at     8         // in dwords: a reply has its result right after the head
#define k_test_title          0x4d2     // keeps an accepted invitation even if it is for this title itself
#define k_draft_of_library    0x200000  // in a message to send: the task frees it
#define k_domain_gsrv         'VRSG'    // the text "GSRV" in memory; such an executable has its accounts in other places

#pragma pack(push, 4)
struct c_cache;
struct c_cache_task;
struct c_title_names;
struct s_arbitration_task;
struct s_files_task;
struct s_friends_task;
struct s_game_invite;
struct s_router_task;
struct s_install;
struct s_logon_task;
struct s_lookup_task;
struct s_message_task;
struct s_text_check;
struct s_peer_entry;
struct s_peer_task;
struct s_reply_copy;
struct s_request;
struct s_service_task;
struct s_stats_change;
struct s_stats_task;
struct s_task;
struct s_title_names_task;
struct s_web_request;

struct __single_inheritance c_client;
struct __single_inheritance c_peer_list;

// ---- numbers, places, times

struct s_user_id { qword id; dword flags; };                     // the low two bits of the flags: number of a guest, 0 = the owner of the account
struct s_time { dword low; dword high; };                       // a time of the kernel: 100 ns since 1601, in halves
union s_large { struct { dword low; dword high; }; qword value; };
#define k_sha1_context_size 0x74    // bytes
struct s_sha { dword state[k_sha1_context_size / 4]; };
struct s_digest { byte hash[k_digest_size]; dword nonce[2]; };    // of a part of a cabinet

struct s_file_attributes { dword attributes; s_time created; s_time accessed; s_time written; dword size_high; dword size; };   // of GetFileAttributesEx

struct s_find_data                // 0x140 bytes: a file that was found in a folder (WIN32_FIND_DATA)
{
	dword attributes;
	s_time created;               // 0x4
	s_time accessed;              // 0xc
	s_time written;               // 0x14
	dword size_high;              // 0x1c: upper 32 bits of the file length in bytes
	dword size;                   // 0x20: lower 32 bits
	dword reserved[2];
	char name[MAX_PATH];          // 0x2c
	char short_name[14];          // 0x130: the search returns an empty string
};

// ---- tasks: each begins with `run`, which is called again and again until the task is over, and with `cleanup`

typedef HRESULT (c_client::*task_step)(s_task *);
typedef void (c_client::*task_cleanup)(s_task *);
typedef HRESULT (c_client::*client_method)(void *);

struct s_task                     // the head of every task
{
	task_step run;                // one step. Zero means still running, a negative result means failure
	task_cleanup cleanup;         // 0x4: called even on early close. An embedded task may have none
	void *event;                  // 0x8: signaled when the caller should run another step, or 0
	union { long state; HRESULT result; };   // 0xc: task-specific storage. In s_request::wait the state is k_part_comes or k_part_ready
};

struct s_transfer                 // 0x34 bytes: an asynchronous read or write of a file
{
	HRESULT (c_client::*run)(s_transfer *);
	void (c_client::*cleanup)(s_transfer *);
	void *event;                  // 0x8: set at start as well as on completion if supplied
	HRESULT result;               // 0xc: 0 while waiting, then k_online_done or an error
	void *data;                   // 0x10
	dword size;                   // 0x14: bytes requested
	dword done;                   // 0x18: bytes transferred, which may be fewer
	void *file;                   // 0x1c
	s_overlapped overlapped;      // 0x20
};

struct s_socket_transfer          // 0x38 bytes: the same for a socket: sending, receiving or connecting
{
	HRESULT (c_client::*run)(s_socket_transfer *);
	void (c_client::*cleanup)(s_socket_transfer *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc: 0 while waiting, then k_online_done or an error
	long socket;                  // 0x10
	s_buffer *buffers;            // 0x14
	dword count;                  // 0x18: number of buffers
	dword done;                   // 0x1c: bytes transferred across the buffers
	dword flags;                  // 0x20: passed to the socket call. On completion see s_overlapped::flags
	s_overlapped overlapped;      // 0x24
};

struct s_query                    // a search in a cache file: what is wanted and what was found
{
	long found;                   // a match in the latest entry or the table. Test this before pending
	long pending;                 // 0x4: data still to read. With no output buffer even a match in memory can leave this set
	void *key;                    // 0x8: after a search the whole key of the entry
	dword data_size;              // 0xc: bytes the caller provides at data
	void *data;                   // 0x10
};

// ---- requests to a web server

typedef HRESULT (c_client::*request_step)(s_request *);
typedef HRESULT (c_client::*request_notify)(long what, s_request *, s_task *);
typedef HRESULT (c_client::*download_step)(s_web_request *);
typedef HRESULT (c_client::*download_notify)(long what, s_web_request *, s_task *);

struct s_service_address          // where a service is
{
	dword service;                // service number, or k_no_service for a direct address
	union
	{
		dword address;            // 0x4
		byte address_first;       // if it is 0 the sending side is shut down after the request
	};
	union { struct { word port; word zero; }; dword port_and_zero; };   // 0x8: port in host order. web_request_get_address swaps it for the socket
};

struct s_request_options { dword flags; s_service_address address; };   // k_request_ and k_post_ bits
struct s_server_address { dword address; word port; word pad_6; dword id; };

struct s_upload_calls             // where the body of a request comes from, and who is told
{
	request_step more;            // 0x0: 1 while there is something to send
	request_step received;        // 0x4: the head of the answer is read
	request_notify notify;        // 0x8: called with k_notify_before, k_notify_block or k_notify_after
	request_step close;           // 0xc: the request is closed
	s_task *before;               // 0x10: these three are tasks to wait for: before the start, before each block, at the end
	s_task *block;                // 0x14
	s_task *after;                // 0x18
};

struct s_download_calls           // who is asked and told about the progress of a download
{
	HRESULT (c_client::*failed)(HRESULT result, s_web_request *);   // 0x0: on connection failure, return k_request_again to try another server
	download_step answered;        // 0x4: the head of the answer is read
	download_step full;            // 0x8: true if the task for a block has to take the buffer now
	download_step more;            // 0xc: 1 while something is to be received
	download_notify notify;        // 0x10: called before the download, for each block and at the end
	download_step close;           // 0x14: is called at the end
	s_task *before;                // 0x18: these three are tasks to wait for: before the start, before each block, at the end
	s_task *block;                 // 0x1c
	s_task *after;                 // 0x20
};

struct s_web_request              // 0x140 bytes
{
	request_step run;
	request_step cleanup;         // 0x4
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	HRESULT server_result;        // 0x10: what the head of the answer names as an error (X-Err), else an error for a bad status or an answer
	                              // that is too short, or 0. Becomes the result at the end, unless the request itself has failed
	dword state;                  // 0x14: k_request_state_.. or k_download_..
	union { dword flags; byte flag_bytes[4]; };   // 0x18: k_request_ and k_post_ bits. Bit 3 of flag_bytes[2] selects a separate reply buffer
	dword timeout;                // 0x1c: ms for each state; 0 = none
	dword started;                // 0x20: GetTickCount in ms at the state change or last connection attempt
	long method;                  // 0x24: its number in the table of limits
	dword delay;                  // 0x28: ms to wait before the start, so that the method is not called too often
	dword number;                 // 0x2c: zero-based call number. Also 0 when this method has no limit entry
	s_service_address address;    // 0x30
	s_transfer transfer;          // 0x3c: of the file; without one the body in memory
	s_socket_transfer connection; // 0x70: connects, then sends, then receives
	s_buffer data;                // 0xa8: what is sent next, or where the next bytes go
	byte *buffer;                 // 0xb0: begins with the head of the request
	dword buffer_size;            // 0xb4: room in bytes for the request or response
	dword status;                 // 0xb8: HTTP status
	s_time modified;              // 0xbc: Last-Modified
	union { s_time date; qword date_value; };   // 0xc4: Date
	dword pad_cc;
	qword total;                  // 0xd0: bytes to receive
	qword done;                   // 0xd8: received; while a file is sent: read from it
	qword sent;                   // 0xe0: body bytes sent. The first send subtracts the entire header even on a short send
	qword size;                   // 0xe8: body bytes to send, excluding the header
	dword used;                   // 0xf0: of the buffer; while sending: taken from the body
	union { dword head; struct { byte head_state : 2; }; };   // 0xf4: bytes in front of the body; for the answer k_head_..
	byte *reply;                  // 0xf8: takes the first bytes of the content, if k_request_fills_reply is set
	dword reply_used;             // 0xfc: bytes already copied to reply
	dword reply_size;             // 0x100: capacity of reply in bytes
	union
	{
		s_upload_calls stream;    // 0x104: of the usual request
		s_download_calls download;   // with k_request_is_download
	};
	long pooled;                  // 0x128: from the heap of the client
	s_event_timer timer;          // 0x12c
};

struct s_request : s_web_request  // 0x150 bytes, then the buffer when the caller has none
{
	s_task wait;                  // 0x140: the task for the next block of the body: reads it from a file, or ends at once if it is in memory
};

struct s_datagram                 // 0xbc bytes: a request in one packet, repeated until the answer comes or the tries are over
{
	dword state;                  // k_datagram_..
	void *own_event;              // 0x4: made here if the caller has none
	long socket;                  // 0x8
	s_buffer body;                // 0xc
	s_socket_transfer send;       // 0x14
	s_buffer reply;               // 0x4c
	s_socket_transfer receive;    // 0x54
	union { long tries; HRESULT result; }; // 0x8c: repetitions that are left; at the end the result
	union { dword timeout; dword size; }; // 0x90: milliseconds before a retry, then reply bytes excluding the header unless raw is set
	dword time;                   // 0x94: GetTickCount in ms at send, or the earliest time to send
	s_event_timer timer;          // 0x98
	dword service;                // 0xac: k_service_..
	dword method;                 // 0xb0
	dword number;                 // 0xb4: of this call in the table of limits
	long raw;                     // 0xb8: the answer has no head
};

struct s_service_name             // a page of a server
{
	dword service;
	dword method;                 // its number in the table of limits
	const char *path;             // 0x8
	const char *headers;          // 0xc: more lines for the head of the request, or 0
	dword headers_size;           // 0x10: bytes copied verbatim if headers is present
};

// ---- the logon

struct s_user                     // 0x70 bytes, four per console
{
	union
	{
		struct
		{
			qword id;
			union
			{
				dword flags;      // 0x8: low two bits: guest number
				struct { dword guest : 2; dword flag_2 : 6; dword country : 8; dword no_teams : 1; dword flag_17 : 15; };
				byte flag_bytes[4];
			};
		};
		s_user_id user_id;
	};
	char name[k_name_size];       // 0xc
	dword options;                // 0x1c: the top four bits say which memory unit the account is on
	byte unknown_20[4];           // nothing uses it
	char domain[20];              // 0x24
	char realm[24];               // 0x38
	byte key[k_key_size];         // 0x50
	dword time;                   // 0x60
	byte account_digest[8];       // 0x64: comes along when an s_account is copied; nothing uses it
	HRESULT result;               // 0x6c
};

struct s_account                  // 0x6c bytes: an account as it is stored; the first 0x60 bytes are the same in s_user and s_machine
{
	qword id;
	dword flags;                  // 0x8
	char name[k_name_size];       // 0xc
	byte options[4];              // 0x1c
	byte unknown_20[4];           // nothing uses it
	char domain[20];              // 0x24
	char realm[24];               // 0x38
	byte key[k_key_size];         // 0x50: enciphered
	dword time;                   // 0x60: the newer of two copies is listed
	dword digest[2];              // 0x64: of what is before it
};

struct s_machine                  // 0x6c bytes: the console's identity
{
	union { qword id; struct { dword id_low, id_high; }; };
	byte unknown_08[4];           // 0x8: where the others have their flags; 0, or accounts_unseal refuses the account
	byte name[k_name_size];       // 0xc
	byte unknown_1c[8];           // 0x1c: where the others have their options; the bits for a memory unit must be 0, as with the flags
	byte domain[20];              // 0x24
	byte realm[24];               // 0x38
	byte key[k_key_size];         // 0x50
	byte unknown_60[0xc];         // 0x60: where an s_account has time and digest, which accounts_unseal checks
};

struct s_machine_account          // 0x54 bytes: what the servers answer
{
	qword id;
	byte name[k_name_size];       // 0x8
	byte domain[20];              // 0x18
	byte realm[24];               // 0x2c
	byte key[k_key_size];         // 0x44
};

struct s_account_record { qword id; qword last_used; dword unknown_10, unknown_14; };     // nothing here sets or reads the last two
struct s_account_place { dword used; qword vector; };   // on the hard disk; vector is the start value of the cipher

struct s_server                   // 0x44 bytes: a server of the logon service
{
	char name[0x18];
	long state;                   // 0x18: k_server_..
	s_lookup_result addresses;    // 0x1c
};

struct s_lookup                   // 0x18 bytes: a task that looks up the address of a server
{
	HRESULT (c_client::*run)(s_lookup *);
	void (c_client::*cleanup)(s_lookup *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	s_server *server;             // 0x10
	s_lookup_result *answer;      // 0x14
};

struct s_ticket                   // 0x568 bytes: for the console and its users
{
	qword machine_id;
	qword user_ids[k_most_users]; // 0x8
	int64 start;                  // 0x28
	int64 end;                    // 0x30
	dword request_count;          // 0x38
	dword nonces[k_ticket_nonces];    // 0x3c: of the requests so far; the answer names one of them
	byte account_key[k_key_size]; // 0x5c: of the user or console that asked last
	byte request_key[k_key_size]; // 0x6c: the time in the request and the answer are encrypted with it
	dword error_data_size;        // 0x7c
	byte error_data[40];          // 0x80: came with an error, goes along with the next request
	s_ticket *previous;           // 0xa8: the ticket for the users before this one
	s_machine_account *account;   // 0xac: of the console, if the answer brings one
	char client_name[64];         // 0xb0: to whom the ticket was given: number of the kind and the parts of the name as texts.
	                              // The data of its record in the file begin here
	char client_realm[24];        // 0xf0
	char server_realm[24];        // 0x108: whose ticket service was asked for
	byte unknown_120[0x20];       // nothing uses it
	byte key[k_key_size];         // 0x140: goes with the ticket; ciphered in the file
	byte digest[k_digest_size];   // 0x150: of the plain key
	dword ticket_size;            // 0x164
	byte ticket[k_ticket_capacity]; // 0x168: coded
};

struct s_services_ticket          // 0x6e0 bytes: for the services of a logon
{
	qword machine_id;
	qword user_ids[k_most_users]; // 0x8
	dword title_id;               // 0x28
	dword title_version;          // 0x2c
	dword count;                  // 0x30: up to k_short_list_count in ids, more in short_ids and long_ids
	union
	{
		dword ids[k_short_list_count]; // 0x34
		struct { byte short_ids[32]; dword long_ids[k_long_list_count]; };
		byte services[48];
	};
	int64 start;                  // 0x64
	int64 end;                    // 0x6c
	dword request_count;          // 0x74
	dword nonces[k_ticket_nonces];    // 0x78: of the requests so far
	int64 request_times[k_ticket_nonces];    // 0x98: when they were made
	HRESULT status;               // 0xd8: for all services together
	s_service_session session;    // 0xdc
	dword address;                // 0x1b8: of all services. The data of its record in the file begin here; its key ends before request_count
	dword send_limits;            // 0x1bc: k_send_rate_bits: bits a second; k_send_wait_bits: seconds ahead of that at which packets are dropped
	word short_ports[k_short_list_count]; // 0x1c0
	word long_ports[k_long_list_count]; // 0x1d8
	HRESULT user_results[k_most_users];   // 0x1e0
	dword user_flags[k_most_users];   // 0x1f0
	long results[k_short_list_count]; // 0x200: for each service
	union
	{
		long long_results[k_long_list_count]; // 0x230
		word ports[k_short_list_count]; // if all of them are in ids
	};
	char client_name[64];         // 0x248: to whom the ticket was given
	char client_realm[24];        // 0x288
	byte server_realm[24];        // 0x2a0
	byte key[k_key_size];         // 0x2b8: goes with the ticket; ciphered in the file
	byte digest[k_digest_size];   // 0x2c8: of the plain key
	dword ticket_size;            // 0x2dc
	byte ticket[k_ticket_capacity]; // 0x2e0: coded
};

struct s_service                  // 0x14 bytes: a service of the logon
{
	dword id;
	dword address;                // 0x4
	union { struct { word port; word zero; }; dword port_and_zero; };   // 0x8
	HRESULT result;               // 0xc
	s_services_ticket *ticket;    // 0x10
};

struct s_service_info { dword id, address, port; };

struct s_ticket_task              // 0x670 bytes: asks for a ticket
{
	HRESULT (c_client::*run)(s_ticket_task *);
	void (c_client::*cleanup)(s_ticket_task *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword state;                  // 0x10: k_ticket_..
	dword repetitions;            // 0x14: how often it was sent again after an error in the answer
	dword attempt;                // 0x18: how often it was sent again because no answer came
	dword deadline;               // 0x1c: until when to wait for the answer
	s_event_timer timer;          // 0x20
	long for_console;             // 0x34: 1 = `user` is the s_machine of the console
	const void *user;             // 0x38: an s_user
	s_lookup lookup;              // 0x3c
	s_lookup_result *addresses;   // 0x54
	s_overlapped send;            // 0x58
	s_buffer buffer;              // 0x6c
	s_socket_transfer receive;    // 0x74
	byte reply[k_ticket_message_size];            // 0xac
	s_ticket *ticket;             // 0x66c
};

struct s_machine_task             // 0x668 bytes: asks for the console's account
{
	HRESULT (c_client::*run)(s_machine_task *);
	void (c_client::*cleanup)(s_machine_task *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword state;                  // 0x10: k_ticket_..
	dword repetitions;            // 0x14: how often it was sent again after an error in the answer
	dword attempt;                // 0x18: how often it was sent again because no answer came
	dword deadline;               // 0x1c: until when to wait for the answer
	s_event_timer timer;          // 0x20
	s_lookup lookup;              // 0x34
	s_lookup_result *addresses;   // 0x4c
	s_overlapped send;            // 0x50
	s_buffer buffer;              // 0x64
	s_socket_transfer receive;    // 0x6c
	byte reply[k_ticket_message_size];            // 0xa4
	s_ticket *ticket;             // 0x664
};

struct s_console_task             // 0xb4 bytes: gets the ticket for the users and the console
{
	HRESULT (c_client::*run)(s_console_task *);
	void (c_client::*cleanup)(s_console_task *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword state;                  // 0x10: k_ticket_..
	s_machine machine;            // 0x14
	dword unknown_80;             // nothing uses it
	dword user;                   // 0x84: whose turn it is; user_count = the console, one more = the console's request runs or is done
	s_ticket_task *request;       // 0x88
	s_query query;                // 0x8c
	dword store_checked;          // 0xa0: the new ticket was handed to the file, or that has failed
	dword from_file;              // 0xa4: the ticket is a saved one
	dword file_only;              // 0xa8: do not ask the servers
	s_ticket *old_ticket;         // 0xac: stands in when the servers fail
	s_ticket *ticket;             // 0xb0
};

struct s_services_task            // 0x698 bytes: gets the tickets for the services
{
	HRESULT (c_client::*run)(s_services_task *);
	void (c_client::*cleanup)(s_services_task *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword state;                  // 0x10: k_ticket_..
	dword repetitions;            // 0x14: how often it was sent again after an error in the answer
	dword attempt;                // 0x18: how often it was sent again because no answer came
	dword deadline;               // 0x1c: until when to wait for the answer
	s_event_timer timer;          // 0x20
	s_ticket *console_ticket;     // 0x34
	s_lookup lookup;              // 0x38
	HRESULT lookup_result;        // 0x50
	s_lookup_result *addresses;   // 0x54
	s_overlapped send;            // 0x58
	s_buffer buffer;              // 0x6c
	s_socket_transfer receive;    // 0x74
	byte reply[k_ticket_message_size];            // 0xac
	s_query query;                // 0x66c
	dword store_checked;          // 0x680: the new tickets were handed to the file, or that has failed, or a service was refused: then they stay out
	dword from_file;              // 0x684: the tickets are saved ones
	dword file_only;              // 0x688: do not ask the servers
	s_services_ticket *new_ticket;   // 0x68c: empty, takes the place of a saved one that is to be renewed
	s_services_ticket *old_ticket;   // 0x690: stands in when the servers fail
	s_services_ticket *ticket;    // 0x694
};

typedef HRESULT (c_client::*logon_callback)(s_logon_task *);

struct s_logon_task               // 0x414 bytes
{
	logon_callback run;
	void (c_client::*cleanup)(s_logon_task *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc: what the caller sees
	HRESULT status;               // 0x10: the same in detail
	dword state;                  // 0x14: k_logon_..
	s_event_timer timer;          // 0x18
	dword deadline;               // 0x2c
	union
	{
		dword details;            // 0x30: what went wrong, or how far the parts of the logon are:
		struct
		{
			dword no_network : 1;
			dword unknown_console : 1;
			dword refused_console : 1;
			dword no_memory : 1;
			dword refused_user : 1;
			dword router_state : 2;       // bit 5: k_port_searching .. in router_task.cpp
			dword machine_state : 3;      // bit 7: this and the next two k_request_..
			dword ticket_state : 3;
			dword services_state : 3;
			dword machine_lookup : 2;     // bit 16: the look-ups of the three servers, k_logon_step_..
			dword ticket_lookup : 2;
			dword services_lookup : 2;
			dword machine_cache : 2;      // bit 22: whether saved tickets were used, k_saved_..
			dword ticket_cache : 2;
			dword services_cache : 2;
			dword connection_state : 2;   // bit 28: this and the next k_logon_step_..
			dword presence_state : 2;
		};
	};
	dword error;                  // 0x34
	dword saved_machine;          // 0x38: may be used; the same for the next two
	dword saved_ticket;           // 0x3c
	dword saved_services;         // 0x40
	dword new_tickets;            // 0x44: a saved ticket must not stand in when the servers fail
	dword reconnected;            // 0x48: there is no other try if the secure connection fails: this is the second one, or a change of users
	long socket;                  // 0x4c
	s_router_task *router_task_memory; // 0x50: for the next one
	s_router_task *router_task;   // 0x54: asks the home router to forward our port
	s_machine_task *machine_task; // 0x58
	s_console_task *console_task; // 0x5c
	s_ticket *console_ticket;     // 0x60
	dword wanted[k_service_places]; // 0x64: numbers of the services that the next ticket is asked for
	dword wanted_count;           // 0xa4
	s_services_task *services_task;   // 0xa8
	s_services_ticket *services_ticket;   // 0xac
	dword accounts_saved;         // 0xb0
	void *presence_task;          // 0xb4: tells the presence server and fetches the lists of friends
	dword change_waits;           // 0xb8: of the logon: a change of the users has begun; its event is set once the secure connection is on
	HRESULT user_results[k_most_users];   // 0xbc
	s_user users[k_most_users];   // 0xcc
	s_service services[k_service_places]; // 0x28c
	dword ticket_count;           // 0x3cc
	s_services_ticket *tickets[k_service_places];   // 0x3d0
	s_request *key_request;       // 0x410

	void set_socket_error();
};

#define k_logon_record_kind    'L'
#define k_logon_record_version 1

struct s_logon_record             // 0x204 bytes: who is on, for the title started next
{
	char kind;                    // k_logon_record_kind
	byte version;                 // k_logon_record_version
	word size;
	s_user users[k_most_users];   // 0x4
	dword services[k_service_places]; // 0x1c4: their numbers
};

struct s_launch_data              // 0xc00 bytes: what is left in memory for the title started next
{
	dword type;                   // dashboard reason (LDT_LAUNCH_DASHBOARD_REASON_..) or k_launch_title_update
	dword number;                 // 0x4: to an update what the title gave XOnlineTitleUpdate; to the dashboard 0
	dword parameter_1;            // 0x8: these two as in XapiBootToDash; to an update 0
	dword parameter_2;            // 0xc
	union { dword logon_offset; dword title_id; };   // 0x10: where the logon record is in this block
	dword field_14;               // 0x14: to an update 0; nothing here reads it
	dword version;                // 0x18: version of the title requesting an update
	byte data[0xc00 - 0x1c];      // 0x1c
};

struct s_signing_key { byte certificate[0x50]; byte key[0x14]; };   // from the server; the first part goes out with each signature

// ---- messages between users

#pragma pack(push, 1)
struct s_message                  // 0x34 bytes
{
	qword sender;
	qword context;                // 0x8: the team or the competition the message is about
	dword time;                   // 0x10: when it was sent, in seconds since 2003
	long number;                  // 0x14
	dword flags;                  // 0x18: k_message_ bits. The client adds k_message_details_wanted for a listener
	dword title_id;               // 0x1c
	word minutes;                 // 0x20: lifetime in minutes. With 0 it expires as soon as the send time passes
	word size;                    // 0x22: attribute list and values in bytes, 0 for neither
	byte type;                    // 0x24: k_message_..
	char name[k_name_size - 1];   // 0x25
};

struct s_message_attribute { byte id; byte type; word offset; };       // byte offset after the list, or the value for a byte, word or Boolean
struct s_attributes { word count; word used; union { word key; s_message_attribute attribute; } items[1]; };   // used counts value bytes only

struct s_message_reply            // the reply with one message
{
	dword type;                   // k_reply_one or k_reply_details
	byte header_tail[0x1c];       // 0x4: the bytes between type and result. The client skips them.
	HRESULT result;               // 0x20
	s_message message;            // 0x24
	s_attributes attributes;      // 0x58, then the data that they refer to
};

struct s_attached_file { dword size; dword flags; dword name_length; };   // file bytes, k_file_ bits and name bytes including the final zero
struct s_named_file : s_attached_file { char name[1]; };

struct s_message_file             // 0x10c bytes: a file sent with an attribute
{
	void *task;                   // the upload under way
	word attribute;               // 0x4: the place of the attribute
	word pad_06;
	union
	{
		char path[MAX_PATH];      // 0x8
		const void *data;
	};
};

struct s_draft                    // a message that is written, to be sent
{
	s_message_task *task;         // the task that sends it
	qword context;                // 0x4: the team or the competition the message is about
	qword uploaded;               // 0xc: bytes of the files so far
	dword flags;                  // 0x14: message flags plus k_draft_of_library if the sending task owns the draft
	byte *data;                   // 0x18: of the attributes
	word capacity;                // 0x1c: bytes available for values, excluding the list of attributes
	word limit;                   // 0x1e: how many attributes the title has announced
	word minutes;                 // 0x20: message lifetime. With 0 the attached files still get a default lifetime
	word upload_count;            // 0x22: files left to upload, taken from the end of uploads
	s_message_file uploads[k_most_files]; // 0x24
	byte type;                    // 0x10e4: k_message_ type. A user cannot send k_message_type_7
	s_attributes attributes;      // 0x10e5
};

struct s_send_request             // sends a message; in front is an s_message_head
{
	byte head[k_message_head];
	qword user_id;                // 0x20
	qword context;                // 0x28
	dword flags;                  // 0x30: flags copied from the draft
	dword title_id;               // 0x34
	word minutes;                 // 0x38
	word attributes_size;         // 0x3a: bytes of the list and its values
	word user_count;              // 0x3c
	byte type;                    // 0x3e: k_message_ type from the draft
	char name[k_name_size - 1];   // 0x3f
	qword users[1];               // 0x4e, then the attributes
};
#pragma pack(pop)

struct s_message_head             // 0x20 bytes: in front of each request to the servers for presence and messages; the content follows
{
	dword type;                   // k_presence_ or k_request_ number sent to the server
	dword size;                   // 0x4: bytes following the k_message_head bytes
	dword sequence;               // 0x8
	byte online_id[k_online_id_size];    // 0xc: of the console, from the network library
};

struct s_message_request : s_message_head   // a request to the message server
{
	qword user_id;                // 0x20
	long number;                  // 0x28: of the message
	dword set;                    // 0x2c: flags to set; of a deletion: 1 = block the sender too
	dword clear;                  // 0x30: flags to clear
	byte reply[4];                // 0x34
};

struct s_message_summary          // 0x40 bytes, as the game reads it
{
	qword sender;
	dword sender_flags;           // 0x8: see s_user_id; always 0
	byte type;                    // 0xc
	qword context;                // 0x10: the team or the competition the message is about
	qword time;                   // 0x18: when it was sent, as a time of the kernel
	dword number;                 // 0x20
	dword flags;                  // 0x24: message flags plus k_message_of_listed_title for a title on the caller's list
	dword title_id;               // 0x28
	word minutes;                 // 0x2c
	word size;                    // 0x2e: of the attributes
	char name[k_name_size];       // 0x30
};

struct s_post                     // the web request that is made when the files are stored
{
	dword service, method;
	char url[0x80];               // 0x8
	dword info_size;              // 0x88: bytes before the request body in data
	dword body_size;              // 0x8c: bytes between the start of the body and the reply buffer
	dword reply_size;             // 0x90: room for the reply in bytes
	byte data[4];                 // 0x94
};

typedef HRESULT (c_client::*message_task_step)(s_message_task *);
typedef void (c_client::*message_task_cleanup)(s_message_task *);

struct s_message_task             // a request to the server that may carry a message with files
{
	message_task_step run;
	message_task_cleanup cleanup; // 0x4
	void *event;                  // 0x8
	long internal;                // 0xc: 0, or k_of_library: begun by the library itself, memory from its own heap
	long state;                   // 0x10: k_task_..
	long user;                    // 0x14
	s_message_task *next;         // 0x18
	s_request request;            // 0x1c
	long request_open;            // 0x16c: cleanup must close the web request
	s_draft *draft;               // 0x170
	qword total_size;             // 0x174: of all files, and of the request if the task sends them
	union
	{
		s_post post;              // 0x17c
		s_message_request body;
		byte data[4];
	};
};

struct s_request_info
{
	HRESULT result;
	dword expected_reply;         // expected type at the start of the reply, 0 skips the type check
	dword time;                   // GetTickCount in ms for a pending friend request by name, 0 otherwise
};

struct s_message_list             // 0x1988 bytes: the messages of a user
{
	s_message_task *task;         // the request for messages under way
	s_message_task *waiting;      // 0x4: deletions that wait for the task
	long event_number;            // 0x8: under it the event is told about new messages
	dword new_count;              // 0xc: new messages to fetch one by one
	long new_numbers[k_most_new]; // 0x10
	word count;                   // 0x20
	word details_count;           // 0x22: messages whose details have to be fetched for a listener
	s_message messages[k_most_messages]; // 0x24
};

struct s_message_news             // messages that came in, or that were removed
{
	dword count;                  // can be more than k_newest
	dword numbers[k_newest];      // 0x4: of the newest three, the oldest first
	dword details[k_newest];      // 0x10: flags, and the type in the high byte
};

#define k_message_has_come 0     // `removed` of a listener
#define k_message_is_gone  1
#define k_all_users        -1    // instead of the place of a user: the listener is called for the messages of all of them

typedef HRESULT (c_client::*message_listener)(void *object, long user, long removed, s_message *);
typedef void (c_client::*details_listener)(void *object, long user, s_message *, s_message_task *);

struct s_listener                 // someone who wants to know about messages, such as the list of watched players
{
	message_listener on_message;  // a message has come or is gone. For one that has come a result other than 0 asks for its details
	details_listener on_details;  // the details of a message have come
	long user;                    // k_all_users: all
	void *object;                 // the first argument
};

// ---- what the server says about friends, invitations and messages

#pragma pack(push, 1)
struct s_notice { byte type; dword number; dword flags; };   // of a message; flags: k_message_..
#pragma pack(pop)

struct c_notices                  // a ring of notifications, 0x54 bytes
{
	dword end;                    // next slot to write, overwriting the oldest notice if full
	dword start;                  // 0x4: next slot to read. A zero message number there means empty
	long lost;                    // 0x8: an old one was overwritten
	s_notice list[k_most_notices]; // 0xc

	c_notices();
	void add(byte type, dword number, dword flags);
	long take(s_notice *out, long loading, dword do_not_wait, dword *flags);
};

struct c_player_events            // 0xb0 bytes
{
	c_client *client;
	long loading;                 // 0x4: the list of messages of the user is not complete yet
	dword player;                 // 0x8
	dword time;                   // 0xc: of the last look, in ms
	dword counters[k_counter_words]; // 0x10: k_counter_ groups. Counts occupy the upper 24 bits of each group's first word
	dword seen[4];                // 0x4c: the counters at the last look: not used, messages, their details, removed messages
	c_notices notices;            // 0x5c

	c_player_events();
	long get_news(long with_details, dword numbers, dword details, dword *seen, dword *seen_details, s_message_news *out);
	void read_counters();
	long peer_news_wait();
	void add_notice(byte type, dword number, dword flags, long);
	void init(dword player, c_client *client);
	long get_message_news(long make_notices, s_message_news *added, s_message_news *removed);
	long get_notice(s_notice *out, dword *flags);
};

struct c_events
{
	c_player_events players[k_most_users];

	void forget_seen_counters(long player);
	long events_peer_news_wait(long player);
	void events_add_notice(long player, const s_message *message);
	void events_change_players(const s_user *before, const s_user *after);
	void events_init(c_client *client);
	long events_get_notice(long player, s_notice *out, dword *flags);
	long events_get_message_news(long player, long make_notices, s_message_news *added, s_message_news *removed);
};

// ---- friends and blocked users

#pragma pack(push, 1)
struct s_friend                   // 0x56 bytes: a friend as the title gets it
{
	qword id;
	dword id_flags;               // 0x8: with the id; the low two bits are the number of a guest
	char name[k_name_size];       // 0xc
	union { dword state; struct { dword state_bits : 30; dword request : 2; }; };   // 0x1c: k_friend_..; request: not a friend yet
	qword invitation_data;        // 0x20: comes with an invitation and goes when it has ended; nothing here looks at it
	qword session;                // 0x28: the friend is in it
	dword title_id;               // 0x30: what the friend plays
	byte presence_size;           // 0x34: combined bytes of both parts, at most 32
	byte presence[32];            // 0x35: from the friend's title
	byte unknown_55;              // nothing uses it
};
#pragma pack(pop)

struct s_friend_entry : s_friend  // 0x74 bytes
{
	byte unknown_56[0x68 - 0x56]; // nothing uses it
	qword invited_session;        // 0x68: to which the friend has invited
	long version;                 // 0x70: of the list when the entry last changed, or k_friend_no_version
};

struct s_friends_list
{
	qword user_id;
	dword version;                // 0x8
	word count;                   // 0xc
	byte unknown_0e[0x30 - 0xe];  // nothing uses it
	s_friend_entry entries[k_most_friends]; // 0x30
};

struct s_blocked { qword id; dword id_flags; dword pad_0c; };

struct s_block_list
{
	qword user_id;
	dword version;                // 0x8
	word count;                   // 0xc
	byte unknown_0e[0x30 - 0xe];  // nothing uses it
	s_blocked entries[k_most_blocked]; // 0x30
};

struct s_block_change             // 0x18 bytes: a user to block or to unblock
{
	long block;                   // nonzero adds the user to the list, 0 removes the user
	dword pad_04;
	qword id;                     // 0x8
	s_block_change *next;         // 0x10: they wait for the task that has the file
	dword pad_14;
};

struct s_team_info                // 0x58 bytes: the teams of a user, as they are sent along with requests
{
	dword valid;                  // the team list can be sent without asking the server again
	word count;                   // 0x4
	qword teams[k_most_teams];    // 0x8
	word size;                    // 0x48: bytes after the team IDs
	byte data[14];                // 0x4a
};

struct s_player                   // 0x48 bytes: what the client knows about a user who is logged on
{
	qword user_id;
	dword sequence;               // 0x8: of the last question for the lists
	union
	{
		dword flags;              // 0xc: k_player_..
		struct { dword other_flags : 4; dword busy : 1; };   // busy = k_player_busy
	};
	dword state;                  // 0x10: k_friend_ bits. This and session are the last values sent to the servers
	qword session;                // 0x14
	qword last_session;           // 0x1c: the session that this user's invitations are for; in another one they are forgotten
	dword unknown_24;             // nothing uses it
	s_block_change *changes;      // 0x28: users to block or to unblock in the file
	s_friends_list *friends;      // 0x2c
	s_block_list *blocked;        // 0x30: only while the lists are fetched
	s_friends_task *task;         // 0x34
	s_message_list *messages;     // 0x38
	s_team_info *team;            // 0x3c: what is known about the teams of the user
	s_message_task *request_by_name;   // 0x40: a friend request that waits for its answer
	dword pad_44;
};

#pragma pack(push, 2)
struct s_friends_message : s_message_head   // a request about friends or blocked users
{
	qword user_id;                // 0x20
	union
	{
		struct
		{
			qword target;         // 0x28
			union
			{
				dword block;      // 0x30: with a refusal: block the user, too
				struct { qword target_session; word accepted; };   // 1 accepts the invitation, 0 declines it
			};
		};
		struct { qword session; word count; qword targets[1]; };
	};
};
#pragma pack(pop)

// sizes of these requests with the head; the content ends with a different field for each
#define k_request_one_target      0x30  // up to target
#define k_request_refusal         0x34  // up to block
#define k_request_invite_answer   0x3a  // up to accepted
#define k_request_withdrawal      0x32  // up to count; 8 more for each target

#pragma pack(push, 1)
struct s_news_request             // 0x34 bytes: asks for one kind of news about friends or watched players
{
	dword type;                   // k_presence_fetch_news
	dword size;                   // 0x4: of what follows the head
	union { dword sequence; long user; };   // 0x8: about watched players the number of the user is here
	byte online_id[k_online_id_size];    // 0xc
	qword user_id;                // 0x20
	word kind;                    // 0x28: k_news_..
	dword result;                 // 0x2a: 0; in the reply the result of the server is here
	word most;                    // 0x2e: entries in the reply
	dword room;                   // 0x30: bytes in the reply for counters and entries
};
#pragma pack(pop)

#define k_friends_news_room 0x800   // the buffer for the news about friends

struct s_open_request             // 0x10 bytes: a message under way
{
	s_request *request;
	s_open_request *next;         // 0x4
	void *body;                   // 0x8
	long on_heap;                 // 0xc: this and the body are from the heap of the library
};

struct s_friends_task             // 0x64 bytes
{
	HRESULT (c_client::*run)(s_friends_task *);
	void (c_client::*cleanup)(s_friends_task *);
	void *event;                  // 0x8
	dword kind;                   // 0xc: k_friends_task_..
	dword state;                  // 0x10: k_friends_state_..
	long player;                  // 0x14
	s_open_request *requests;     // 0x18
	s_query query;                // 0x1c
	void *list;                   // 0x30: a list on its way to or from a file
	dword failed_at;              // 0x34: GetTickCount in ms at the last failure, 0 clears the retry delay
	s_reply_copy *copy;           // 0x38: optional destination for parts of a k_friends_task_request reply
	s_user *users;                // 0x3c: those of the logon
	void *body;                   // 0x40
	dword body_size;              // 0x44: bytes to send
	byte *answer;                 // 0x48
	dword answer_size;            // 0x4c: room for the answer in bytes
	void *out;                    // 0x50: where the caller wants the blocked users
	union
	{
		dword *out_count;         // 0x54: receives the number of blocked users
		long event_number;        // under it the event is told about news
	};
	long friends_open;            // 0x58: this task has opened the file
	long blocked_open;            // 0x5c
	void *title_names_task;       // 0x60
};

struct s_leave_body : s_message_head   // 0x28 bytes: tells the server that a user is gone
{
	qword user_id;                // 0x20
};

struct s_leave_task               // 0x1c bytes
{
	HRESULT (c_client::*run)(s_leave_task *);
	void (c_client::*cleanup)(s_leave_task *);
	void *event;                  // 0x8
	s_friends_task *lists_task;   // 0xc: fetches the lists of the new users
	s_request *request;           // 0x10
	s_leave_body *body;           // 0x14
	dword count;                  // 0x18: users who are gone
};

#pragma pack(push, 1)
struct s_sent { qword id; byte kinds; };   // a bit for each kind; kinds above 7 do not fit
struct s_sent_list                // 0xb5 bytes: the last users a user sent feedback about
{
	byte next;                    // the place that is used next
	s_sent sent[k_sent_users];    // 0x1
};
#pragma pack(pop)

// ---- the lists of watched players

struct s_session_id { dword part[2]; };  // 8 bytes, compared bytewise

struct s_peer_flags
{
	union
	{
		dword value;
		struct
		{
			dword online : 1;
			dword flag_1 : 1;
			dword hidden : 1;     // the peer wants to appear offline
			dword flag_3 : 1;
			dword joinable : 1;
			dword guests : 2;     // how many guests of the peer are on
			dword flag_7 : 1;
			dword team_recruit : 1; // from here to bit 11: there is a message of this type from the peer
			dword competition_reminder : 1;
			dword competition_request : 1;
			dword title_message : 1;
			dword flag_12 : 14;
			dword sent_invite : 1; // 26: the user has invited the peer
			dword received_invite : 1; // 27: to the session the peer is in
			dword invite_accepted : 1;
			dword invite_rejected : 1;
			dword sent_request : 1; // for friendship, like the next
			dword received_request : 1;
		};
	};
};

#pragma pack(push, 1)
struct s_peer_data                // 0x3d bytes, what the game reads
{
	qword id;
	dword id_flags;               // 0x8: see s_user_id; nothing here sets it
	s_peer_flags state;           // 0xc
	s_session_id session;         // 0x10: that the peer is in, 0 = none
	dword title_id;               // 0x18
	byte size;                    // 0x1c: bytes supplied by the peer's title, at most 32
	byte data[0x20];              // 0x1d
};
#pragma pack(pop)

struct s_peer                     // 0x44 bytes: another player whose state is watched
{
	s_peer_data data;
	s_peer *next;                 // 0x40
};

struct s_peer_group               // 0x14 bytes: peers in the same session
{
	s_session_id session;
	byte inviting;                // 0x8: how many of them have invited us
	long joinable;                // 0xc: from the peer that came last, or whose news came last
	dword count;                  // 0x10
};

struct s_wanted_peer { qword id; dword order; dword pad_c; };   // order: given by the game, the larger ones come first
struct s_peer_slot { dword order; s_peer *peer; s_peer_group *group; };

struct c_peer_pool
{
	s_peer peers[k_most_peers];
	s_peer *free;                 // 0x109a0
	s_peer *used;                 // 0x109a4

	void add_used(s_peer *peer);
	void remove_used(s_peer *peer);
	void add_free(s_peer *peer);
	s_peer *take_free();
	void reset();
};

struct c_peer_list
{
	HRESULT (c_client::*run)(c_peer_list *);
	void (c_client::*cleanup)(c_peer_list *);
	dword unknown_08;             // 0x8: where other tasks have their event; nothing uses it
	s_title_names_task *titles_task;  // 0xc: looks up the names of titles
	s_peer_task *watch_task;      // 0x10
	s_peer_task *stop_task;       // 0x14
	s_peer_task *news_task;       // 0x18
	long user;                    // 0x1c
	c_peer_pool pool;             // 0x20
	s_peer_slot slots[k_most_peers]; // 0x109c8: who is watched
	dword slot_count;             // 0x138a8
	dword pad_138ac;
	s_wanted_peer wanted[k_most_peers]; // 0x138b0: the list the title has put together
	dword wanted_count;           // 0x17730
	long submit_waiting;          // 0x17734: the wanted list has to be submitted later
	long changed;                 // 0x17738: has to be sorted before it is read
	dword watching;               // 0x1773c: the server has been asked to watch the peers
	s_peer_group groups[k_most_peers]; // 0x17740
	s_peer_group no_group;        // 0x1c560: of those who are in no game
	c_client *client;             // 0x1c574

	HRESULT fill_slot(long slot, long wanted_index);
	void free_slot(long slot);
	HRESULT join_group(long slot);
	void leave_group(long slot);
	void sort();
	HRESULT prepare_request();
	HRESULT prepare_stop_request();
	HRESULT prepare_news_request();
	HRESULT update_peer(s_peer_entry *entry, const void *data);
	HRESULT read_news();
	HRESULT apply_message(long slot, long removed, s_message *message);
};

// ---- requests with a fixed page, among others those to the query server

typedef HRESULT (c_client::*service_step)(s_service_task *);
struct s_service_task             // 0x1a0 bytes: one request with a fixed page and body
{
	service_step run;
	void (c_client::*cleanup)(s_service_task *);
	void *event;                  // 0x8
	dword pad_0c;
	s_request request;            // 0x10
	s_service_name *service;      // 0x160
	dword state;                  // 0x164: k_service_task_..
	HRESULT result;               // 0x168
	void *body;                   // 0x16c
	dword body_size;              // 0x170: bytes sent from body
	void *reply;                  // 0x174
	dword reply_size;             // 0x178: room for the reply in bytes
	s_task *before;               // 0x17c: a task that the request waits for
	dword tag;                    // 0x180: of the memory of the task; 0 = without
	service_step steps[5];        // 0x184: for each state a method in place of the usual one, or 0
	void (c_client::*close)(s_service_task *); // 0x198: called at the end
	dword pad_19c;
};

#pragma pack(push, 1)
struct s_peer_news                // news about the peers
{
	dword type;
	dword size;                   // 0x4: bytes after the message header
	byte news_header_fields[0x2a - 8];  // 0x8: sequence, online ID, user and kind in s_friends_news. Skipped here.
	HRESULT result;               // 0x2a
	byte unknown_2e[6];           // nothing here looks at it
	word entry_count;             // 0x34
	dword unknown_36;             // nothing here looks at it
	dword counter_count;          // 0x3a: number of 32-bit counters before the first entry
	dword counters[1];            // 0x3e: the new counters of the user, then the entries
};
#pragma pack(pop)

struct s_peer_task : s_service_task   // 0x2c8 bytes, 0x1a50 for the news
{
	union { s_peer_news news; byte reply_data[0x128]; };   // 0x1a0
};

// What the title wants to read. In a search at the query server (query.cpp) the kind of the value is in the bits 20-23 of the id
// (k_query_type), and the size of a text is in characters. In matchmaking (match.cpp) the id is one of k_query_.. itself; match_search_parse
// takes the size of a text for bytes.
struct s_query_column { dword id; dword size; };

struct s_query_attribute          // 0x10 bytes: a property of a session
{
	dword id;                     // bits 20-23: k_query_..
	dword changed;                // 0x4: the server does not have the value yet
	union
	{
		qword value;              // 0x8
		struct { union { const wchar *text; const void *data; }; dword size; };   // size counts binary bytes. Text is measured separately
	};
};

struct s_search_body              // the request
{
	dword title_id;
	dword field_4;                // 0x4: query_start copies these three arguments in order. The client does not interpret them.
	dword field_8;                // 0x8: the game sends 0xaaaa, 1 and 0 when it asks for upload servers.
	dword field_c;
	dword rows;                   // 0x10: the most rows of an answer
	dword column_count;           // 0x14
	dword attribute_count;        // 0x18: packed attributes only, excluding k_query_null in query_pack_attributes
	s_query_column columns[1];    // 0x1c; then the packed attributes
};

// The answer. Each value in `data` has a dword, its length, and the bytes. Nothing here looks at unknown_8
struct s_search_reply { dword total; dword rows; dword unknown_8; byte data[1]; };
struct s_search_task : s_service_task { };

typedef HRESULT (c_client::*text_check_callback)(s_text_check *);
typedef HRESULT (c_client::*arbitration_callback)(s_arbitration_task *);

// ---- teams

struct s_member_properties { dword privileges; word length; byte data[2]; };   // length in bytes

struct c_title                    // which title the teams belong to
{
	dword value;                  // first nonzero title ID passed to get

	dword get(dword title_id)
	{
		if (value == 0)
			value = title_id;
		return value;
	}
};

#pragma pack(push, 1)
struct s_team_member              // 0x92 bytes, what the game reads
{
	s_user_id id;
	char name[k_name_size];       // 0xc
	dword privileges;             // 0x1c
	word size;                    // 0x20: bytes copied into data
	byte data[0x64];              // 0x22
	dword flags;                  // 0x86: k_team_..
	s_time joined;                // 0x8a
};

struct s_member_entry             // one member in the reply of the server
{
	qword id;
	byte name_size;               // 0x8: name bytes at the start of data
	dword suppress_member_flag_4;  // 0x9: teams_get_member_details adds k_team_member_4 only for zero.
	dword privileges;             // 0xd
	word size;                    // 0x11: member bytes after the name
	s_time joined;                // 0x13
	byte data[1];                 // 0x1b
};

struct s_member_reply             // the members of a team
{
	byte reply_header[0x20];      // 0x0: the client starts reading at result.
	HRESULT result;               // 0x20
	byte unknown_24[8];           // nothing here looks at it
	word count;                   // 0x2c
	byte entries[0x3bc6 - 0x2e];  // 0x2e
};
#pragma pack(pop)

#define k_most_team_members 100
struct s_member_index { qword id; dword flags; s_member_entry *entry; };   // k_team_invites and k_team_recruits from messages

struct s_member_list : s_service_task   // 0x43a8 bytes
{
	s_member_reply reply_data;    // 0x1a0
	s_member_index index[k_most_team_members]; // 0x3d68
};

struct s_teams_task               // 0x310 bytes: asks for the teams of the users, then puts them after the body of a request that waits
{
	HRESULT (c_client::*run)(s_teams_task *);
	void (c_client::*cleanup)(s_teams_task *);
	void *event;                  // 0x8
	dword mask;                   // 0xc: a bit for each user
	s_request request;            // 0x10
	dword request_open;           // 0x160
	s_request *target;            // 0x164: the request that waits for the teams, or 0
	struct
	{
		dword type;               // 0x168: k_teams_for_request
		dword size;
		long user;                // 0x170
		byte online_id[k_online_id_size];    // 0x174: of the console, from the network library
		qword id;                 // 0x188
		dword title_id;           // 0x190
	} body;
	byte reply[0x178];            // 0x194
	dword pad_30c;
};

// ---- the storage server: names of files, cabinets, packages

#pragma pack(push, 1)
struct s_storage_name             // the record of a name: this, the name without a zero, a wish, which says how the file is to be stored or
                                  // read (s_write_wish for k_action_write, else s_read_wish), and the head for the action
{
	word action;                  // 0x0: k_action_..
	word version;                 // 0x2: 1
	dword service;                // 0x4: k_service_storage
	long team;                    // 0x8: 1 if the file belongs to a team
	qword user_id;                // 0xc: who asks
	dword machine[2];             // 0x14: number of the console
	word length;                  // 0x1c: name bytes without the terminating zero
};

struct s_write_wish               // 0x16 bytes: the wish for k_action_write: the time of the caller and the largest size
{
	dword zero[2];
	s_time time;                  // 0x8: from the caller
	dword largest_size;           // 0x10: bytes; a larger folder is not sent
	word extra;                   // 0x14: bytes that follow; here 0
};

struct s_upload_head              // 0x90 bytes: what the server gets in front of a file
{
	dword title_id;
	dword title_version;          // 0x4
	byte user_country;            // 0x8: from the user's flags
	byte field_9;                 // 0x9: callers pass 0. The download also has a byte before packing.
	dword packing;                // 0xa: k_packing_..
	byte hash[k_digest_size];     // 0xe: of a cabinet the SHA-1 of its signature, of a block the signature
	byte field_22[100];           // 0x22: always 0
	dword disk_size;              // 0x86: bytes that it takes on the disk; of a block its size
	word field_8a;                // 0x8a: always 0
	dword size;                   // 0x8c: bytes that follow
};
#pragma pack(pop)

struct s_file_name                // the server name of a file
{
	long facility;                // k_facility_..
	const byte *before;           // 0x4: a task to wait for before the transfer; both point into data
	const byte *after;            // 0x8: a task that follows the transfer
	dword data_size;              // 0xc: bytes of task data to copy with the name
	const byte *data;             // 0x10: the tasks that come with the name
	void *owner;                  // 0x14
	dword size;                   // 0x18: bytes of the name record in body, including the wish
	byte body[4];                 // 0x1c: the name as the server gets it: s_storage_name
};

// The front of a package as it comes and as cache.xcd keeps it: s_cabinet, an s_digest of it (at 0x60), four free bytes, the signature
// (with room for 0x100 bytes), and at 0x180 the list of folders. The list of files is at files_offset.
#define k_head_digest_offset 0x60
#define k_signed_head_size   0x7c   // the head and its digest
#define k_progress_offset    0x7c   // the cache file keeps the number of the current folder in the four free bytes
#define k_signature_offset   0x80
#define k_folders_offset     0x180

// what the fixed fields of an s_cabinet have
#define k_cabinet_signature  'FCSM'  // "MSCF" in memory
#define k_cabinet_version    0x103   // 1.3
#define k_cabinet_has_extra  4       // s_cabinet.flags: with reserved parts
#define k_head_extra         0x158   // the reserved part of the head: from 0x28 up to the list of folders

struct s_cabinet                  // the head of a cabinet with its reserved part, 0x60 bytes
{
	dword signature;
	dword reserved_4;
	dword size;                   // 0x8: total cabinet bytes, including the header
	dword reserved_c;
	dword files_offset;           // 0x10: byte offset of the file list from the start of the cabinet
	dword reserved_14;
	word version;                 // 0x18
	word folder_count;            // 0x1a
	word file_count;              // 0x1c
	word flags;                   // 0x1e: 1 continued, 2 to be continued, k_cabinet_has_extra
	word set;                     // 0x20
	word number;                  // 0x22
	word head_extra;              // 0x24: extra bytes in the header, then per folder and per block
	byte folder_extra;            // 0x26
	byte block_extra;             // 0x27
	s_digest folders_digest;      // 0x28: of the list of folders
	s_digest files_digest;        // 0x44: of the list of files
};

#define k_packing_none 0          // s_cabinet_folder.method: nothing is compressed; package.cpp has the others

struct s_cabinet_folder           // 0x24 bytes
{
	dword offset;                 // byte offset of the folder's first block in the cabinet
	word block_count;             // 0x4
	word method;                  // 0x6: low four bits select no compression or LZX. Bits 8 to 12 give the LZX window size as a power of two
	s_digest digest;              // 0x8: of its blocks
};

struct s_cabinet_file             // an entry of the list; its name follows
{
	dword size;                   // unpacked bytes of this file or part
	dword offset;                 // 0x4: byte offset in the unpacked folder
	word folder;                  // 0x8
	word date;                    // 0xa: low half of the byte offset in the target file for k_file_continued
	word time;                    // 0xc: high half of that offset
	word attributes;              // 0xe: k_file_continued selects a further part of an existing file
};

struct s_hash                     // 0x1a0 bytes: a running hash over a part of a cabinet, which is decrypted at the same time
{
	dword size;                   // -1 unknown
	dword done;                   // 0x4: bytes that were added
	dword flags;                  // 0x8: k_hash_..
	const byte *key;              // 0xc
	dword key_size;               // 0x10
	byte digest[k_digest_size];   // 0x14: what the hash has to be
	byte context[k_sha1_context_size]; // 0x28
	byte cipher[k_rc4_state_size]; // 0x9c
};

struct s_file_list                // 0xa3c bytes: reads the list of files of a cabinet
{
	void *file;
	dword unknown_04;             // nothing uses it
	s_large offset;               // 0x8: where the next block is in the file
	byte *buffer;                 // 0x10
	dword buffer_size;            // 0x14: room in bytes
	word index;                   // 0x18: of the next entry
	word count;                   // 0x1a: of the entries
	word start;                   // 0x1c: offset of the first unread byte in the buffer
	word end;                     // 0x1e: byte offset just past the buffered data
	word unknown_20;              // nothing uses it
	byte flags;                   // 0x22: k_list_..
	byte padding;                 // 0x23: so that the next read goes to a multiple of 4
	byte own_buffer[0x840];       // 0x24
	s_hash hash;                  // 0x864
	s_transfer transfer;          // 0xa04
	void *event;                  // 0xa38
};

struct s_name_list { dword count; const char *names[2]; };
struct s_folder_task              // 0x58 bytes: makes, deletes or searches a folder
{
	HRESULT (c_client::*run)(s_folder_task *);
	void (c_client::*cleanup)(s_folder_task *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword kind;                   // 0x10: k_folder_..
	char *path;                   // 0x14: what is made or deleted; for a search first the pattern, then each name that is found
	dword size;                   // 0x18: path length in bytes without the zero. On a match it becomes the length of the name alone
	dword capacity;               // 0x1c: bytes available at path, including room for the zero
	char *name;                   // 0x20: the folder found in the current one
	dword name_length;            // 0x24: bytes before the terminating zero
	dword length;                 // 0x28: of the path of the folder that is being deleted
	dword position;               // 0x2c: end of the part that is being made
	dword flags;                  // 0x30: k_make_.., k_delete_.., k_find_..
	void *find;                   // 0x34: INVALID_HANDLE_VALUE outside a search
	void *found_task;             // 0x38: runs for each file or folder that is found
	void *last_task;              // 0x3c: runs at the end
	s_name_list kept_folders;     // 0x40: these are not deleted; nothing fills the two lists
	s_name_list kept_files;       // 0x4c
};

struct s_walk_task                // 0x378 bytes: walks through a tree of folders
{
	HRESULT (c_client::*run)(s_walk_task *);
	void (c_client::*cleanup)(s_walk_task *);
	void *event;                  // 0x8
	dword state;                  // 0xc: k_walk_..
	HRESULT result;               // 0x10
	char *path;                   // 0x14
	dword length;                 // 0x18: path bytes before the terminating zero
	char *target;                 // 0x1c: a second path that moves along
	dword target_length;          // 0x20: same count for target, if present
	dword capacity;               // 0x24: capacity of each path in bytes
	dword unused_walk_argument;   // 0x28: folder_walk_init saves the fourth argument. The walk never reads it.
	s_find_data found;            // 0x2c
	dword depth;                  // 0x16c: index in finds, starting at 0
	void *finds[k_most_folder_depth]; // 0x170: the search in the folder of each depth
	void *folder_task;            // 0x370: runs for each folder, if there is one
	void *file_task;              // 0x374: runs for each file, if there is one
};

struct s_file_callback { HRESULT (c_client::*run)(s_file_callback *); void *cleanup; void *event; };

typedef HRESULT (c_client::*files_callback)(s_files_task *);
struct s_files_task               // sends the files of a folder; at 0x21f58 the record of the name follows
{
	files_callback run;
	void (c_client::*cleanup)(s_files_task *);
	void *event;                  // 0x8
	long state;                   // 0xc: set to k_files_started or k_files_closed. The task advances by step
	HRESULT result;               // 0x10
	dword title_id;               // 0x14
	dword flags;                  // 0x18: k_files_wait leaves event signaling to the transfer or web request
	long user;                    // 0x1c
	s_file_name name;             // 0x20: with the rest of its body up to 0x1d4
	byte name_fields[0x58 - 0x40]; // 0x40: of its s_storage_name: service, team, user and machine
	word name_length;             // 0x58: s_storage_name.length
	byte name_rest[0x1d4 - 0x5a]; // 0x5a: the text of the name, the wish and the head
	long step;                    // 0x1d4: _step_list through _step_done in storage_upload.cpp
	dword packed_size;            // 0x1d8: size of the files with the heads of their blocks; later the size of the cabinet so far
	dword written;                // 0x1dc: bytes that are written to the cabinet, for the progress
	dword disk_size;              // 0x1e0: bytes of all files on the disk, each rounded up to whole clusters
	dword files_size;             // 0x1e4: sum of file bytes before rounding or adding block headers
	dword signature_size;         // 0x1e8: of the signature file
	dword packed_signature_size;  // 0x1ec: with the heads of its blocks
	dword folder_count;           // 0x1f0
	dword file_count;             // 0x1f4
	dword unknown_1f8;            // nothing uses it
	dword folder;                 // 0x1fc
	dword file_index;             // 0x200
	dword names_offset;           // 0x204: of the current file in names
	dword names_size;             // 0x208: bytes of full paths including their terminating zeros
	dword relative_names_size;    // 0x20c: bytes of names without the directory, including each terminating zero
	dword folder_size;            // 0x210: bytes of the files that are in the folder already
	dword unknown_214;            // nothing uses it
	dword file_size;              // 0x218
	dword output_used;            // 0x21c: bytes in output, including any partial sector kept for the next write
	s_large file_position;        // 0x220: where the current file is read
	s_large entries_position;     // 0x228: where the next entry of a file goes in the cabinet
	s_large write_position;       // 0x230: where the next blocks go
	void *cabinet_file;           // 0x238: a second handle for what is written at once
	s_cabinet cabinet;            // 0x23c
	s_cabinet_folder folders[k_most_folders]; // 0x29c: the first has the signature file, the second the files
	s_walk_task find;             // 0x10ac: lists the files
	s_file_callback file_found;   // 0x1424: called for each file of the list
	s_sha file_sha;               // 0x1430
	s_sha folder_sha;             // 0x14a4
	s_sha files_sha;              // 0x1518
	s_transfer read;              // 0x158c
	s_transfer write;             // 0x15c0
	byte input[k_cabinet_block_size]; // 0x15f4
	byte output[0x8400];          // 0x95f4
	char names[0x10000];          // 0x119f4: the paths of the files; at the end the hash of the signature
	char directory[0x200];        // 0x219f4
	char path[0x204];             // 0x21bf4
	s_request upload;             // 0x21df8
	s_lookup_task *name_task;     // 0x21f48: finds the server
	void *teams_task;             // 0x21f4c: asks for the teams of the user
	byte unknown_21f50[8];        // nothing uses it
	byte extra[4];                // 0x21f58
};

struct s_file_request             // puts together the request for a file: finds the server, adds the teams of the user
{
	HRESULT (c_client::*run)(s_file_request *);
	void (c_client::*cleanup)(s_file_request *);
	void *event;                  // 0x8
	s_lookup_task *name_task;     // 0xc: looks for the server
	void *teams_task;             // 0x10: asks for the teams of the user
	s_request *request;           // 0x14
	dword user;                   // 0x18
	const char *url;              // 0x1c
	char *body;                   // 0x20: the name of the file, then the teams
	dword size;                   // 0x24: without the teams
	dword space;                  // 0x28: room in body, with what is there; see storage_download for a case where it is less
};

struct s_memory_request : s_file_request   // with the place that the file goes to
{
	void *out;                    // 0x2c
	dword out_size;               // 0x30: maximum bytes to copy to out
	char buffer[4];               // 0x34: the answer, then the body of the request
};

struct s_file_task                // reading a file into memory
{
	s_request request;
	s_memory_request file_request; // 0x150
};

#pragma pack(push, 1)
struct s_lookup_answer            // 0x416 bytes
{
	s_server_address server;
	s_time expires;               // 0xc
	word name_length;             // 0x14: UTF-8 bytes passed to the converter
	char name[0x400];             // 0x16
};
#pragma pack(pop)

struct s_name_record              // 0x94 bytes: a name with the server it stands for; a record of the cache file
{
	wchar name[0x40];
	s_server_address server;      // 0x80
	s_time expires;               // 0x8c
};

struct s_lookup_task              // 0x628 bytes: looks up the server that a name stands for, in a file with earlier answers first
{
	HRESULT (c_client::*run)(s_lookup_task *);
	void (c_client::*cleanup)(s_lookup_task *);
	void *event;                  // 0x8
	s_request *request;           // 0xc
	dword state;                  // 0x10: k_lookup_..
	HRESULT result;               // 0x14
	long request_pooled;          // 0x18: the request is from the heap of the library itself
	long pooled;                  // 0x1c: the task is
	word length;                  // 0x20: bytes of UTF-8 text after this length
	char text[0xdf - 0x22];       // 0x22
	s_lookup_answer answer;       // 0xdf
	c_cache_task *cache_task;     // 0x4f8
	s_name_record record;         // 0x4fc
	wchar name[0x40];             // 0x590: the name to look for
	c_cache *cache;               // 0x610: the file with earlier answers
	s_query query;                // 0x614
};

struct s_mirror                   // 0x1f8 bytes: another server for the package
{
	word field_0;                 // from the server; it is copied, but nothing reads the copy
	word length;                  // of the text, with its zero
	char url[0x1f4];
};

// So many bits of a code are looked up in a table at once; longer codes go on in a tree
#define k_main_table_bits 10
#define k_length_table_bits 8              // also of the code in which the code lengths are written
#define k_low_table_bits 7
struct s_unpacker                 // 0x7994 bytes: LZX
{
	byte *window;
	dword window_size;            // 0x4: bytes, a power of two
	dword window_mask;            // 0x8: window_size minus one, for wrapping a byte offset
	dword last_offsets[3];        // 0xc: the last three distances
	short main_table[1 << k_main_table_bits]; // 0x18: symbol, or minus the number of a node
	short length_table[1 << k_length_table_bits]; // 0x818
	byte main_lengths[k_main_symbols];   // 0xa18: bits of each symbol
	byte length_lengths[k_length_symbols]; // 0x1430
	byte unknown_1529[3];                  // nothing uses it
	byte low_table[1 << k_low_table_bits]; // 0x152c: code for the low three bits of a distance
	byte low_lengths[8];          // 0x15ac
	short main_nodes[2 * k_main_symbols][2];   // 0x15b4
	short length_nodes[2 * k_length_symbols][2]; // 0x6674
	const byte *input;            // 0x6e3c
	const byte *input_end;        // 0x6e40: four bytes past the packed data for the bit reader's lookahead
	byte *output;                 // 0x6e44
	dword position;               // 0x6e48: bytes unpacked so far
	byte old_main_lengths[k_main_symbols];   // 0x6e4c
	byte old_length_lengths[k_length_symbols]; // 0x7864
	byte pad_795d[3];
	dword bits;                   // 0x7960: the next bits of the input, the first one on top
	char bit_count;               // 0x7964: how many of them, less 16
	dword slots;                  // 0x7968: for distances, by the size of the window
	bool first_block;             // 0x796c: the stream header still has to be read
	bool failed;                  // 0x796d
	dword window_position;        // 0x7970: next byte to write in the circular window
	dword translated_size;        // 0x7974: size of the program whose call addresses are packed as absolute ones; 0 = none
	dword translated_position;    // 0x7978: byte position for translating call addresses
	dword frame;                  // 0x797c: frames since lzx_reset, one for each block of the cabinet: calls of lzx_unpack, also those that failed
	long block_size;              // 0x7980: unpacked bytes of the current LZX block
	long block_left;              // 0x7984: bytes still to unpack from it, possibly in a later frame
	long block_type;              // 0x7988: k_block_..
	long state;                   // 0x798c: k_unpack_..
	bool long_matches;            // 0x7990: matches over 257 bytes have a length of their own; never set
};

typedef HRESULT (c_client::*install_callback)(s_install *);

struct s_signature_check { byte digest[k_digest_size]; byte signature[0x64]; };

struct s_package                  // 0x29d20 bytes: a package that is installed
{
	HRESULT (c_client::*run)(s_package *);
	void *cleanup;
	void *event;                  // 0x8
	dword title_id;               // 0xc: these four name the folder of the package
	union { qword id; struct { dword id_low, id_high; }; };
	dword place;                  // 0x18: kind of folder, a number of online_content_get_folder; k_place_given: the path is folder_path
	char url[0x200];              // 0x1c
	byte key[k_key_size];         // 0x21c
	byte public_key[0x11c];       // 0x22c
	byte unknown_348[8];          // nothing uses it
	long state;                   // 0x350: k_package_state_..
	dword size;                   // 0x354: of the file that is written, or of the package's head
	dword position;               // 0x358: byte position in the output file, including earlier parts on resumption
	dword block;                  // 0x35c: bytes of the write under way, or in front of the next block
	union
	{
		dword flags;              // 0x360: k_package_..
		struct { dword other_flags : 24; dword plain : 1; dword more_flags : 6; dword done : 1; };
	};
	union { dword folder_id; const char *folder_path; };   // 0x364: address of a text if place is 12; else a number from the list of servers
	dword total;                  // 0x368: total package bytes
	dword needed_clusters;        // 0x36c: clusters required on disk
	dword mirror_count;           // 0x370
	dword next_mirror;            // 0x374: the first one that was not tried yet
	s_cabinet head;               // 0x378
	dword folder;                 // 0x3d8
	dword folder_position;        // 0x3dc
	s_cabinet_file *entry;        // 0x3e0
	const char *entry_name;       // 0x3e4
	dword entry_name_length;      // 0x3e8: with the zero
	dword allocated;              // 0x3ec: bytes already allocated for the output file
	dword checksum;               // 0x3f0: these three are the head of a block of the cabinet; the checksum is not looked at
	word packed_size;             // 0x3f4: packed data bytes after the block header
	word unpacked_size;           // 0x3f6: unpacked bytes, then includes any carry from the last block. Zero requests a new block
	dword output_size;            // 0x3f8: unpacked and not written yet
	s_hash hash;                  // 0x3fc: of the current folder
	s_transfer file;              // 0x59c: the file that is written
	s_folder_task folder_task;    // 0x5d0: makes or deletes folders
	s_file_list files;            // 0x628: the list of files, in the cache file
	dword pad_1064;
	s_cabinet_folder folders[k_most_folders]; // 0x1068
	byte input[0x10000];          // 0x1e78
	char path[0x200];             // 0x11e78; also a sector of the cache file
	s_unpacker unpacker;          // 0x12078
	byte output[0x8200];          // 0x19a0c
	union
	{
		s_mirror mirrors[65];     // 0x21c0c
		byte window[0x8108];      // of the unpacker, later
		struct { s_signature_check check; byte check_reply[0x8108 - 0x78]; };   // of a package from the storage server, before the start
	};
	void *wait_task;              // 0x29d14: waited for in k_package_state_wait
	void *end_task;               // 0x29d18: waited for before the end
	dword next_state;             // 0x29d1c: after k_package_state_wait
};

struct s_limit_task               // the task before an installation: makes room among the folders of one kind
{
	HRESULT (c_client::*run)(s_limit_task *);
	void *cleanup;
	void *event;                  // 0x8
	long facility;                // 0xc: k_facility_..
};

struct s_install : s_web_request  // 0x29fc0 bytes: the transfer that brings a package, with the package
{
	s_request request;            // 0x140: asks for the servers, or for the check of the signature
	s_package package;            // 0x290
	void *file_request;           // 0x29fb0: puts the request together (plain packages)
	dword needed;                 // 0x29fb4: room on the disk, in clusters
	dword missing;                // 0x29fb8: how many clusters are too few
	dword pad_29fbc;
};

// ---- statistics

#pragma pack(push, 2)
struct s_file_report              // what the server is told when the file is in place
{
	dword title_id;
	dword packed_size;            // 0x4: this and the next are filled in after the upload
	dword disk_size;              // 0x8
	word name_length;             // 0xc: bytes before the records in name
	word count;                   // 0xe: records of 12 bytes after the name
	char name[0x3f0];             // 0x10, then the records
};

struct s_commit_task              // 0x418 bytes: tells the statistics server that the file is in place
{
	HRESULT (c_client::*run)(s_commit_task *);
	void (c_client::*cleanup)(s_commit_task *);
	void *event;                  // 0x8
	long state;                   // 0xc: k_commit_send, k_commit_wait, k_commit_told or k_commit_over
	s_request *request;           // 0x10
	dword size;                   // 0x14: report bytes sent to the server
	s_file_report report;         // 0x18
};
#pragma pack(pop)

typedef HRESULT (c_client::*stats_callback)(s_stats_task *);
struct s_stats_task               // 0x758 bytes: statistics that are written or read, and the name of the file that has to follow
{
	stats_callback run;
	void (c_client::*cleanup)(s_stats_task *);
	void *event;                  // 0x8
	dword pad_c;
	s_request request;            // 0x10
	long request_open;            // 0x160
	dword kind;                   // 0x164: k_stats_..
	byte *body;                   // 0x168
	byte *reply;                  // 0x16c
	dword body_size;              // 0x170: request bytes
	dword reply_size;             // 0x174: room for the reply in bytes
	long start;                   // 0x178: the request is still to be sent
	union
	{
		void *before;             // 0x17c: k_stats_after_task waits for this task
		dword row_count;          // k_stats_read
	};
	dword unknown_180;            // nothing uses it
	HRESULT result;               // 0x184: k_stats_file_wanted if a file has to follow
	s_commit_task commit;         // 0x188: reports the file
	s_file_name file_name;        // 0x5a0: the name for the file that has to follow, with the rest of its body up to the end
	byte name_fields[0x5d8 - 0x5c0]; // 0x5c0: as in s_files_task, and name_rest below
	word name_length;             // 0x5d8: s_storage_name.length
	char text[2];                 // 0x5da: the name; the zeros of the wish after it end it
	byte name_rest[0x758 - 0x5dc];
};

struct s_stats_column             // 0x10 bytes: a value and its column
{
	word id;                      // see k_column_id_name
	long type;                    // 0x4: e_column selects the value below, _column_empty for none
	union
	{
		dword value;              // 0x8
		qword value64;
		wchar *text;
	};
};

struct s_stats_row                // 0x18 bytes: a player on a board
{
	qword id;                     // the player
	dword unknown_08;             // 0x8: where an s_user_id has its flags; nothing here looks at it
	dword board;                  // 0xc
	dword count;                  // 0x10
	s_stats_column *columns;      // 0x14
};

// ---- title names

struct s_title_names_task         // 0x10 bytes
{
	HRESULT (c_client::*run)(s_title_names_task *);
	void (c_client::*cleanup)(s_title_names_task *);
	void *event;                  // 0x8
	s_title_names_task *next;     // 0xc
};

// ---- matchmaking, the home router

struct s_match_task               // 0x50 bytes: a request to the matchmaking servers
{
	HRESULT (c_client::*run)(s_match_task *);
	void (c_client::*cleanup)(s_match_task *);
	void *event;                  // 0x8
	s_request *request;           // 0xc
	dword kind;                   // 0x10: k_match_..
	dword id_low, id_high;        // 0x14: the session
	dword key[4];                 // 0x1c
	dword answer_size;            // 0x2c: bytes received in answer
	dword status;                 // 0x30: HTTP status, 0 before the first answer
	dword row_limit;              // 0x34: how many sessions fit into rows
	dword row_count;              // 0x38: sessions that were found
	byte **rows;                  // 0x3c: where the found sessions are in the answer
	byte *answer;                 // 0x40
	dword answer_limit;           // 0x44: reply buffer size in bytes, at least k_min_answer_size
	void *body;                   // 0x48: the request
	struct s_probe_results *probes;    // 0x4c: from XNetQosLookup, given back at the end
};

struct s_router_task              // 0x38f4 bytes: the task that opens a port of the home router
{
	HRESULT (c_client::*run)(s_router_task *);
	void (c_client::*cleanup)(s_router_task *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword state;                  // 0x10: k_router_task_..
	dword tries;                  // 0x14: searches without an answer; later ports that were taken
	dword started;                // 0x18: GetTickCount in ms when the search began
	dword deadline;               // 0x1c: next search deadline in ms, measured from started
	s_event_timer timer;          // 0x20
	long socket;                  // 0x34
	union { dword address; byte address_bytes[4]; }; // 0x38: of the router
	word port;                    // 0x3c: local port. All four ports here are in host order
	word outer_port;              // 0x3e: the port that the router is asked for
	word description_port;        // 0x40: where the description is
	word control_port;            // 0x42: where the requests go
	s_overlapped overlapped;      // 0x44
	s_buffer data;                // 0x58
	s_socket_transfer receive;    // 0x60
	s_request request;            // 0x98
	long is_ppp;                  // 0x1e8: the service is WANPPPConnection, else WANIPConnection
	char description_path[0x80];  // 0x1ec
	char control_path[0x80];      // 0x26c
	dword body_size;              // 0x2ec: bytes of the request body
	char body[0x600];             // 0x2f0
	dword received;               // 0x8f0: bytes in the buffer
	char buffer[0x3000];          // 0x8f4
};

struct s_content_query            // whether there is new content; it is sent up to its last byte that is used (k_content_query_size)
{
	dword title_id;
	dword parental_control;       // 0x4
	dword flags;                  // 0x8: caller's flags passed through to the server
	qword since;                  // 0xc: only content from this time on counts
	byte country;                 // 0x14
};

struct s_content_task             // 0x298 bytes: the question for new content
{
	HRESULT (c_client::*run)(s_content_task *);
	void (c_client::*cleanup)(s_content_task *);
	void *event;                  // 0x8
	dword pad_0c;
	s_request request;            // 0x10
	void *logon;                  // 0x160
	c_cache_task *file_task;      // 0x164
	c_cache *file;                // 0x168
	dword file_state;             // 0x16c: k_cache_opening ..
	dword has_record;             // 0x170: there was an earlier answer
	long state;                   // 0x174: k_content_..
	HRESULT result;               // 0x178
	HRESULT kept_result;          // 0x17c: the result, once the file is written
	byte reply[0x100];            // 0x180
	s_content_query query;        // 0x280
};

typedef void (__stdcall *release_type)(void *value);

struct s_asn_module              // the messages that the ASN.1 coder knows: for each type its functions and its size
{
	dword name;
	dword rules;                  // 0x4: k_rules_..
	dword flags;                  // 0x8: new coders begin with them
	dword count;                  // 0xc: of the types
	const release_type *release;  // 0x10
	const dword *sizes;           // 0x14
	const void *const *write;     // 0x18
	const void *const *read;      // 0x1c
};

// ---- the client: one object, made by XOnlineStartup. Everything in the library belongs to it.

struct s_accepted;
struct s_answer;
struct s_element;
struct s_feedback_task;
struct s_feedback_text;
struct s_friends_news;
struct s_game_invite_request;
struct s_group;
struct s_groups;
struct s_match_row;
struct s_method;
struct s_method_table;
struct s_round_id;
struct s_search;
struct s_stats_changes;
struct s_team;
struct s_team_create;
struct s_team_entry;
struct s_team_list;
struct s_team_properties;
struct s_title_name_request;

struct c_client
{
	long references;              // calls of XOnlineStartup that are still open
	dword title_id;               // 0x4
	dword title_version;          // 0x8
	dword title_region;           // 0xc
	char fallback_serial_key[k_serial_size];   // 0x10: twelve times '9'; with it a console without an identity makes a serial number
	union { char domain[8]; dword domain_letters[2]; };   // 0x1c: four letters and a zero; "GSRV" selects other sectors for the accounts and other folders
	s_machine machine;            // 0x24: the account of the console
	byte country;                 // 0x90: of the console; a logon changes it to that of a user if none of them has the same one
	void *settings;               // 0x94: handle of the part of the hard disk that holds settings and accounts
	void *heap;                   // 0x98: the library's own
	long want_new_tickets;        // 0x9c: the next logon does not use saved tickets
	s_asn_module asn_module;      // 0xa0: description of the messages of the ticket servers
	void *logon_event;            // 0xc0: made by the logon if the caller gives none
	s_logon_task *current;        // 0xc4: the logon task at work: logon or change
	s_logon_task *logon;          // 0xc8
	s_logon_task *change;         // 0xcc: of the users
	s_user *online_users;         // 0xd0: the four that are logged on: users, kept_users during a change, or 0
	s_service services[k_service_places]; // 0xd4
	s_user users[k_most_users];   // 0x214
	s_user kept_users[k_most_users];   // 0x3d4: users who stay at their place during a change
	long user_count;              // 0x594: different accounts of the logon
	s_user *user_list[k_most_users];   // 0x598: sorted by account number
	dword ticket_count;           // 0x5a8
	s_services_ticket *tickets[k_service_places];   // 0x5ac
	s_server servers[k_ticket_server_count]; // 0x5ec: the ticket servers
	byte user_marks[k_most_users];   // 0x6b8: of each user, k_user_..; nothing in the library reads them
	s_signing_key signing_key;    // 0x6bc
	dword signing_key_known;      // 0x720
	c_cache *account_file;        // 0x724: which user was logged on when
	c_cache_task *account_file_task;   // 0x728
	dword account_file_state;     // 0x72c: k_cache_..; the same for the next two
	c_cache *ticket_file;         // 0x730: tickets for users and console
	c_cache_task *ticket_file_task;    // 0x734
	dword ticket_file_state;      // 0x738
	dword ticket_file_dirty;      // 0x73c: has to be saved
	s_ticket saved_ticket;        // 0x740: the copy that is being stored
	c_cache *services_file;       // 0xca8: tickets for the services
	c_cache_task *services_file_task;  // 0xcac
	dword services_file_state;    // 0xcb0
	dword services_file_dirty;    // 0xcb4
	s_services_ticket saved_services_ticket;   // 0xcb8
	s_content_task *content_task; // 0x1398: the question for new content
	long content_started;         // 0x139c: somebody has asked for new content
	long install_count;           // 0x13a0: packages that are being installed
	dword pad_13a4;
	s_player players[k_most_users];   // 0x13a8
	dword sequence;               // 0x14c8: number of the next message to the presence servers
	s_friends_task *blocked_task; // 0x14cc: keeps the lists of blocked users in their file
	s_friends_task *friends_task; // 0x14d0: sends the messages of the friends service
	c_cache *friends_file;        // 0x14d4
	c_cache_task *friends_file_task;   // 0x14d8
	c_cache *blocked_file;        // 0x14dc
	c_cache_task *blocked_file_task;   // 0x14e0
	union { byte random_id[8]; struct { dword random_id_0, random_id_1; }; };   // 0x14e4: goes to the server with the question for the lists, like the next
	union { byte random_key[k_key_size]; dword random_key_words[4]; };   // 0x14ec
	s_listener message_listeners[k_most_listeners];   // 0x14fc: on_message 0 = free
	long notices_without_lists;   // 0x157c: nothing sets it; notices would not wait for the list of messages
	c_events events;              // 0x1580
	c_peer_list *peer_lists[k_most_users];   // 0x1840: the watched players of each user
	dword storage_title_id;       // 0x1850: the title whose storage is used
	c_title team_title;           // 0x1854
	dword message_title_id;       // 0x1858: is in the messages that are sent
	dword title_count;            // 0x185c: other titles whose messages are wanted. Startup sets this to 0 and no later call adds any
	dword titles[4];              // 0x1860
	c_cache *caches[k_cache_kind_count]; // 0x1870: the open file of each kind, k_cache_kind_..
	c_title_names *title_names;   // 0x18a4: exists as long as a task for it
	s_sent_list sent_lists[k_most_users];   // 0x18a8: of feedback
	qword own_sessions[k_known_sessions]; // 0x1b7c: made by this console, the last used first
	dword server_address;         // 0x1b9c: of the storage server whose name was looked up last

	// start and end, the logon and its tickets
	HRESULT console_get_id(dword *out);
	HRESULT client_start(dword *heap_size);
	long client_flush_files();
	HRESULT console_get_serial(byte *serial);
	void client_stop();
	HRESULT server_lookup_get_result(s_lookup *lookup, s_lookup_result **addresses);
	HRESULT ticket_request_get_result(s_ticket_task *task, s_ticket **ticket);
	void console_ticket_free(s_console_task *task);
	HRESULT console_ticket_get_result(s_console_task *task, s_ticket **ticket, dword *cached);
	HRESULT services_ticket_get_result(s_services_task *task, s_services_ticket **ticket, dword *cached);
	void logon_drop_tickets(s_logon_task *task);
	HRESULT logon_get_result(s_logon_task *task);
	HRESULT logon_change_get_results(s_logon_task *task, long *results);
	s_user *logon_get_users();
	long logon_find_user(qword id);
	long logon_is_complete();
	long router_get_type();
	HRESULT logon_save(s_logon_record *record);
	void account_file_close();
	void ticket_file_close();
	void services_file_close();
	void ticket_key_cipher(byte *block, byte *digest);
	long ticket_key_decipher(byte *block, byte *digest);
	HRESULT server_lookup_continue(s_lookup *lookup);
	void server_lookup_cancel(s_lookup *lookup);
	HRESULT server_lookup_start(long index, void *event, s_lookup *lookup);
	HRESULT ticket_request_send(s_ticket_task *task);
	HRESULT ticket_request_continue(s_ticket_task *task);
	void ticket_request_free(s_ticket_task *task);
	HRESULT ticket_request_start(long for_console, s_ticket *previous, const void *user, void *event, s_ticket_task **out);
	HRESULT console_account_send(s_machine_task *task);
	HRESULT console_account_continue(s_machine_task *task);
	void console_account_free(s_machine_task *task);
	HRESULT console_account_start(dword use_saved, void *event, s_machine_task **out);
	HRESULT console_ticket_continue(s_console_task *task);
	HRESULT console_ticket_start(const s_machine *machine, dword file_only, void *event, s_console_task **out);
	HRESULT services_ticket_send(s_services_task *task);
	HRESULT services_ticket_continue(s_services_task *task);
	void services_ticket_free(s_services_task *task);
	HRESULT services_ticket_start(s_ticket *console_ticket, const dword *services, dword count, dword file_only, void *event, s_services_task **out);
	void services_file_delete();
	void logon_free(s_logon_task *task);
	long logon_has_user(qword id);
	HRESULT service_get_info(dword id, s_service_info *info);
	s_service_session *service_get_session(dword id);
	HRESULT service_make_request(dword id, int64 *time, byte *data, dword data_size, byte *out, dword *out_size);
	HRESULT service_check_reply(dword id, const int64 *times, dword count, byte *out, dword out_size, const byte *data, dword data_size);
	s_service_session *network_get_session(dword service_id);
	long network_make_request(dword service_id, void *time, void *digest, dword digest_size, void *ticket, dword *ticket_size);
	long network_check_reply(dword service_id, const void *times, dword count, void *digest, dword digest_size, const void *answer, dword answer_size);
	dword network_get_service_address(dword service_id);
	HRESULT logon_continue(s_logon_task *task);
	HRESULT logon_start(s_user *in_users, dword *in_services, long in_count, void *event, s_logon_task **out);
	HRESULT logon_change_start(s_user *in_users, void *event, s_logon_task **out);
	HRESULT logon_check_user(const char *caller, long index);
	long service_decode_reply(s_services_ticket *ticket, const int64 *times, dword count, byte *out, dword out_size, const byte *data, dword size);
	long ticket_encode_request(long for_console, const s_account *account, byte *out, dword *out_size, s_ticket *ticket);
	long ticket_decode_reply(const byte *data, dword size, s_ticket *ticket);
	long services_ticket_decode_reply(const s_ticket *console_ticket, const byte *data, dword size, s_services_ticket *ticket);
	long services_ticket_encode_request(s_ticket *console_ticket, byte *out, dword *size, s_services_ticket *ticket);
	long service_encode_request(s_services_ticket *ticket, int64 *time, byte *data, dword data_size, byte *out, dword *size);

	// watched players, notices, invitations to a game
	HRESULT text_check_get_results(s_text_check *task, long, HRESULT *results);
	void text_check_free(s_text_check *task);
	HRESULT text_check_continue(s_text_check *task);
	HRESULT text_check_allocate(word count, dword request_size, dword reply_size, text_check_callback run, void *event, s_text_check **out,
		void **request, void **reply);
	HRESULT text_check_start(word count, const wchar **texts, word language, void *event, s_text_check **out);
	HRESULT presence_add_names(c_peer_list *list, dword order, dword count, s_user_id *users);
	HRESULT presence_clear_names(c_peer_list *list);
	HRESULT notification_continue(s_service_task *task);
	void presence_free_body(s_service_task *task);
	void presence_invite_details(c_peer_list *list, long, s_message *message, s_message_task *task);
	HRESULT presence_submit(c_peer_list *list);
	HRESULT presence_get_latest(c_peer_list *list, dword order, dword count, s_peer_data *out);
	HRESULT presence_message_changed(c_peer_list *list, long, long removed, s_message *message);
	void presence_close(c_peer_list *list);
	HRESULT presence_step(c_peer_list *list);
	HRESULT presence_start(long user, void *event, c_peer_list **out);
	HRESULT game_invite_send(long user, dword count, s_user_id *targets, qword session, dword, s_draft *draft, void *event, s_message_task **out);
	HRESULT game_invite_answer(long user, s_game_invite *invite, long answer, void *event, s_message_task **out);
	long notification_get(long player, s_notice *out, dword *flags);
	HRESULT notification_set_state(long player, dword state, qword session, dword size, const void *data);

	// messages
	void release_draft(s_message_task *task);
	HRESULT message_get_method(long server, long message);
	long messages_is_only_one(long user, s_message *message);
	HRESULT message_request_step(s_message_task *task);
	void message_request_close(s_message_task *task);
	HRESULT message_request_new(long server, dword request, dword size, dword expected_reply, dword reply_size, long user, s_draft *draft,
		void *event, s_message_task **task, s_request_info **info, s_game_invite_request **body);
	HRESULT messages_get_attribute(s_message_task *task, word key, dword size, void *value, dword *value_size, dword *value_flags);
	HRESULT messages_download_file(s_message_task *task, word key, void *buffer, dword size, void *event, s_file_task **out);
	HRESULT messages_download_get_result(s_file_task *task, void **data, dword *size, dword *total);
	HRESULT messages_draft_new(byte type, word limit, word capacity, qword context, dword flags, word minutes, s_draft **out);
	HRESULT messages_draft_free(s_draft *draft);
	HRESULT messages_draft_set(s_draft *draft, word key, dword value_size, const void *value, dword flags);
	HRESULT messages_draft_get(s_draft *draft, word key, dword size, void *value, dword *value_size, dword *value_flags);
	void messages_get_list(long user, s_message **messages, dword *count);
	void messages_add_listener(message_listener on_message, details_listener on_details, dword user, void *object);
	void messages_remove_listener(message_listener on_message, details_listener on_details, dword user, void *object);
	qword messages_draft_get_context(s_draft *draft);
	// The linker of the original has made one function of this and message_task_get_user, because their code is the same.
	// @symbol ?messages_draft_get_flags@c_client@@QAEKPAUs_draft@@@Z 0x3a9208
	dword messages_draft_get_flags(s_draft *draft);
	word messages_draft_free_places(s_draft *draft);
	void messages_draft_hand_over(s_message_task *task);
	word messages_draft_size(s_draft *draft);
	void messages_draft_write(s_message_task *task, dword size, byte *out);
	HRESULT message_task_send(s_message_task *task);
	s_request_info *message_task_get_info(s_message_task *task);
	long message_task_get_user(s_message_task *task);
	HRESULT message_task_get_reply(s_message_task *task, dword **data, dword *size);
	long messages_is_wanted(byte type, dword flags);
	HRESULT message_task_new(long internal, dword info_size, dword body_size, dword reply_size, long user, message_task_step run,
		message_task_cleanup cleanup, void *event, s_message_task **task, void **info, void **body, void **reply);
	void message_task_close(s_message_task *task);
	HRESULT messages_delete_step(s_message_task *task);
	HRESULT messages_send_step(s_message_task *task);
	HRESULT messages_check_nothing(const char *name, long user, s_draft *draft, dword count, const s_user_id *users);
	long messages_is_valid(s_message *message);
	long messages_are_details_valid(dword size, s_attributes *attributes, s_message *message, qword *total);
	void messages_tell_removed(long user, s_message *message);
	void messages_details_arrived(long user, s_message *message, s_message_task *task);
	void message_task_set_user(s_message_task *task, long old_user, long user);
	void messages_free_list(long user, s_message_list *list);
	void message_task_close_carrier(s_message_task *task);
	HRESULT message_task_step_carrier(s_message_task *task);
	long messages_is_for_us(s_message *message, long *listed);
	HRESULT message_task_new_request(long internal, dword type, dword body_size, dword reply_size, long user, message_task_step run,
		void *event, s_message_task **task, s_message_head **body, void **reply);
	HRESULT messages_details_step(s_message_task *task);
	long messages_add(long user, s_message *message);
	void messages_draft_name_files(s_draft *draft, s_user_id user, qword *total);
	HRESULT messages_enumerate(long user, s_message_summary *out, dword *count);
	HRESULT messages_delete(long user, long number, long block);
	HRESULT messages_send(long user, s_draft *draft, dword count, const s_user_id *to, void *event, s_message_task **out);
	HRESULT message_task_new_carrier(dword service, dword method, const char *url, dword info_size, dword body_size, dword reply_size,
		long user, s_draft *draft, message_task_step run, message_task_cleanup cleanup, void *event, s_message_task **out, void **info,
		void **body);
	HRESULT messages_details_start(long internal, long user, long number, word size, dword set, dword clear, void *event, s_message_task **out);
	HRESULT messages_list_step(s_message_task *task);
	HRESULT messages_fetch_step(s_message_task *task);
	long messages_is_fetching(s_message_task *task, long user, long number);
	HRESULT messages_details(long user, long number, dword set, dword clear, void *event, s_message_task **out);
	HRESULT messages_list_start(long user, void *event, s_message_task **out);
	HRESULT messages_fetch_start(long user, long number, void *event, s_message_task **out);
	void messages_step(s_logon_task *logon_task);

	// friends, blocked users, feedback
	void friends_request_by_name_done(s_message_task *task, HRESULT result);
	HRESULT friends_request(long user, s_user_id target, s_draft *draft, void *event, s_message_task **out);
	HRESULT friends_request_by_name(long user, const char *name, s_draft *draft, void *event, s_message_task **out);
	HRESULT friends_fetch_news(long player, word kind, s_friends_task *task);
	HRESULT friends_request_run(s_friends_task *task);
	HRESULT friends_enumerate_finish(s_friends_task *task);
	HRESULT friends_get_title_name(dword title_id, dword language, dword size, wchar *out);
	HRESULT friends_get_accepted_invitation(s_accepted *out);
	HRESULT friends_new_message(dword message, dword size, s_friends_message **out);
	HRESULT friends_send_message(s_message_head *body, dword size, dword answer_size, s_friends_task *task, dword server, long on_heap);
	HRESULT friends_save_invitation(long player, const s_friend *sender);
	HRESULT friends_leave_run(s_leave_task *task);
	void friends_leave_end(s_leave_task *task);
	HRESULT friends_file_open(s_friends_task *task);
	HRESULT friends_file_close(s_friends_task *task);
	void friends_file_release(s_friends_task *task);
	HRESULT blocked_file_open(s_friends_task *task);
	HRESULT blocked_file_close(s_friends_task *task);
	void blocked_file_release(s_friends_task *task);
	HRESULT friends_check_requests(s_friends_task *task);
	void friends_task_clean_up(s_friends_task *task);
	void friends_task_end(s_friends_task *task);
	long friends_task_exists(long player);
	s_player *friends_find_player(qword id);
	long friends_find_player_index(qword id);
	s_player *friends_find_player_by_sequence(dword sequence);
	s_friend_entry *friends_find(s_friends_list *list, qword id);
	s_friend_entry *friends_find_by_name(s_friends_list *list, const char *name);
	HRESULT friends_fetch_waiting_news(s_friends_task *task);
	HRESULT blocked_take_list(s_block_list *list, word count, dword version, byte **data, byte *end);
	HRESULT blocked_add(s_block_list *list, qword id);
	HRESULT blocked_remove(s_block_list *list, qword id);
	long friends_list_is_valid(s_friends_list *list, long allow_unconfirmed);
	long blocked_list_is_valid(s_block_list *list);
	word friends_count_guests(qword id);
	HRESULT friends_init();
	void friends_shut_down();
	HRESULT friends_copy(long player, dword first, dword *count, s_friend *out, dword *first_out, dword *after);
	HRESULT friends_join_game(long player, s_friend_entry *who);
	HRESULT blocked_block_user(long player, s_user_id who);
	HRESULT blocked_unblock_user(long player, s_user_id who);
	HRESULT friends_sender_run(s_friends_task *task);
	HRESULT blocked_get_run(s_friends_task *task);
	HRESULT blocked_keeper_run(s_friends_task *task);
	long friends_compare(const s_friend_entry *a, const s_friend_entry *b);
	HRESULT friends_sort(s_friends_list *list);
	HRESULT friends_move_to_place(s_friends_list *list, dword index);
	HRESULT friends_message_removed(void *, long player, long removed, s_message *message);
	dword friends_get_latest(long player, dword count, s_friend *friends);
	void friends_player_task_end(s_friends_task *task);
	HRESULT friends_take_list(s_friends_list *list, word count, dword version, byte **data, byte *end);
	HRESULT friends_set_state(s_friends_list *list, qword id, dword title, dword state, qword session, word size, const byte *data,
		word more_size, const byte *more);
	HRESULT friends_set_entry(s_friends_list *list, qword id, const char *name, dword name_size, dword request, dword version);
	HRESULT friends_remove_entry(s_friends_list *list, qword id, dword version);
	void friends_change_marks(s_friends_list *list, qword id, dword clear, dword set);
	void friends_set_invitation(s_friends_list *list, qword id, dword title, qword session, qword invitation_data);
	void friends_clear_invitation(s_friends_list *list, qword id, qword session);
	void friends_forget_our_invitations(s_friends_list *list);
	HRESULT friends_remove(long player, const s_user_id *who);
	HRESULT friends_withdraw_invitations(long player, qword session, dword count, const s_friend *friends);
	HRESULT friends_answer_request(long player, const s_user_id *who, long answer);
	HRESULT friends_answer_invitation(long player, s_friend_entry *who, long answer);
	HRESULT friends_lists_run(s_friends_task *task);
	HRESULT friends_take_news(s_friends_news *notice, qword size);
	HRESULT friends_player_run(s_friends_task *task);
	HRESULT friends_make_task(s_friends_task **out, void *event, dword kind, long player);
	HRESULT friends_lists_start(s_user *users, void *event, s_friends_task **out);
	HRESULT friends_change_players(const s_user *unused_old_users, s_user *users, void *event, s_leave_task **out);
	HRESULT friends_start(void *event, s_friends_task **out);
	HRESULT friends_enumerate_start(long player, void *event, s_friends_task **out);
	HRESULT blocked_get_start(long player, long, void *event, s_friends_task **out, void *blocked, dword *count);
	HRESULT blocked_start(void *event, s_friends_task **out);
	HRESULT feedback_forget_sent(long player);
	long feedback_note_sent(long player, s_user_id about, dword kind);
	HRESULT feedback_run(s_feedback_task *task);
	void feedback_end(s_feedback_task *task);
	HRESULT feedback_make_task(s_feedback_task **out, dword size, void *event);
	HRESULT feedback_send(long player, s_user_id about, dword kind, const s_feedback_text *text, void *event, s_feedback_task **out);

	// teams
	HRESULT teams_recruit_start(const char *function, long user, s_user_id team, const s_user_id *target, const char *name,
		s_member_properties *properties, s_draft *&draft, void *event, s_message_task **out);
	HRESULT teams_recruit(long user, s_user_id team, s_user_id target, s_member_properties *properties, s_draft *draft, void *event, s_message_task **out);
	HRESULT teams_recruit_by_name(long user, s_user_id team, const char *name, s_member_properties *properties, s_draft *draft, void *event,
		s_message_task **out);
	HRESULT teams_answer_recruit(long user, s_user_id team, long answer, void *event, s_message_task **out);
	HRESULT teams_get_list(s_team_list *list, dword *count, s_user_id *teams);
	HRESULT teams_get_members(s_member_list *list, dword *count, s_user_id *members);
	HRESULT service_task_run_with_result(s_service_task *task);
	void teams_request_free_body(s_service_task *task);
	void teams_create_close(s_team_create *task);
	HRESULT teams_create_step(s_team_create *task);
	HRESULT teams_check_properties(const char *, const s_team_properties *team);
	HRESULT teams_unpack_team(const s_team_entry *entry, s_team *team);
	HRESULT teams_unpack_member(const s_member_entry *entry, s_team_member *member);
	void teams_forget_info(long user);
	HRESULT teams_pack_info(dword mask, byte *buffer, dword *size);
	void teams_message_arrived(long user, s_message *message);
	void teams_ask_close(s_teams_task *task);
	HRESULT teams_create_start(long user, s_team_properties *team, s_member_properties *properties, dword member_limit, void *event, s_team_create **out);
	HRESULT teams_delete_start(long user, s_user_id team, void *event, s_service_task **out);
	HRESULT teams_set_member_start(long user, s_user_id team, s_user_id member, s_member_properties *properties, void *event, s_service_task **out);
	HRESULT teams_remove_member_start(long user, s_user_id team, s_user_id member, void *event, s_service_task **out);
	HRESULT teams_list_start(long user, s_user_id owner, void *event, s_service_task **out);
	HRESULT teams_get_details(s_team_list *list, s_user_id id, s_team *team);
	HRESULT teams_list_members_start(long user, s_user_id team, dword flags, void *event, s_service_task **out);
	HRESULT teams_get_member_details(s_member_list *list, s_user_id id, s_team_member *member);
	HRESULT teams_ask_step(s_teams_task *task);
	HRESULT teams_ask_start(dword mask, void *event, s_request *target, byte *, dword, s_teams_task **out);
	HRESULT teams_pack_or_ask(dword mask, void *event, s_request *target, byte *out, dword *size, s_teams_task **task);

	// matches, searches, statistics
	HRESULT stats_prepare_file(s_stats_task *task, const byte *answer, long);
	int arbitration_group_size(const s_group *group);
	HRESULT arbitration_get_server(s_request_options *address, qword session);
	void arbitration_close(s_arbitration_task *task);
	HRESULT arbitration_register_step(s_arbitration_task *task);
	HRESULT arbitration_extend_step(s_arbitration_task *task);
	HRESULT arbitration_report_step(s_arbitration_task *task);
	HRESULT arbitration_create_round_id(qword *round);
	byte *arbitration_put_machines(byte count, const s_console_address *machines, byte *out);
	byte *arbitration_put_group(const s_group *group, byte *out);
	HRESULT arbitration_make_task(dword body_size, dword reply_size, arbitration_callback run, void *event, s_arbitration_task **out,
		void **body, void **reply);
	HRESULT arbitration_register_start(const s_round_id *id, word seconds, dword flags, void *event, s_arbitration_task **out);
	HRESULT arbitration_extend_start(const s_round_id *id, word seconds, void *event, s_arbitration_task **out);
	HRESULT arbitration_report_start(const s_round_id *id, dword change_count, const void *changes, const s_groups *groups, dword data_size,
		const void *data, dword flags, void *event, s_arbitration_task **out);
	HRESULT arbitration_report_without_data(const s_round_id *id, dword change_count, const void *changes, const s_groups *groups, dword flags,
		void *event, s_arbitration_task **out);
	void query_free(s_service_task *task);
	dword query_results_size(dword rows, dword count, const s_query_column *columns);
	dword query_pack_attributes(byte *out, dword count, const s_query_attribute *attributes, dword *written);
	dword query_attributes_size(dword count, const s_query_attribute *attributes);
	HRESULT query_start(dword field_4, dword field_8, dword field_c, dword rows, dword column_count, const s_query_column *columns, dword count,
		const s_query_attribute *attributes, void *event, s_search_task **out);  // The first three arguments go straight into s_search_body.
	HRESULT query_get_results(s_search_task *task, dword *total, dword *rows, dword *size, byte *out);
	HRESULT match_touch_session(qword session, long add);
	HRESULT match_forget_session(qword session);
	HRESULT match_session_get_info(s_match_task *task, qword *session, xuid_t *key);   // `key` gets 16 bytes, more than the type says
	HRESULT match_search_get_results(s_match_task *task, byte ***rows, dword *count);
	HRESULT match_search_parse(s_match_row *row, long unused_size, const s_query_column *columns, byte *out);
	HRESULT match_search_results_length(dword rows, dword count, const s_query_column *columns);
	dword match_packed_size(long changed_only, dword count, const s_query_attribute *attributes);
	void match_pack_attributes(long changed_only, const void *base, dword count, const s_query_attribute *attributes, dword *offsets, byte *out);
	HRESULT match_run(s_match_task *task);
	HRESULT match_send(void *body, dword size, s_match_task *task, dword kind);
	void match_end(s_match_task *task);
	HRESULT match_new_task(s_match_task **out, dword size, dword answer_limit, qword session, void *event, dword row_count, dword kind);
	HRESULT match_session_delete(qword session, void *event, s_match_task **out);
	HRESULT match_session_send(qword session, dword public_filled, dword public_open, dword private_filled, dword private_open, dword count,
		s_query_attribute *attributes, void *event, s_match_task **out);
	HRESULT match_search_send(dword query, dword row_count, dword count, const s_query_attribute *attributes, dword answer_limit, void *event,
		s_match_task **out);
	HRESULT match_session_create(dword public_filled, dword public_open, dword private_filled, dword private_open, dword count,
		s_query_attribute *attributes, void *event, s_match_task **out);
	HRESULT match_session_update(qword session, dword public_filled, dword public_open, dword private_filled, dword private_open, dword count,
		s_query_attribute *attributes, void *event, s_match_task **out);
	HRESULT match_search_start(dword query, dword row_count, dword count, const s_query_attribute *attributes, dword answer_limit, void *event,
		s_match_task **out);
	HRESULT match_session_find(qword session, void *event, s_match_task **out);
	HRESULT stats_write_get_result(s_stats_task *task, void **file, void **references, dword *count);
	HRESULT stats_read_get_result(s_stats_task *task, dword count, s_stats_row *rows, dword texts_size, byte *texts);
	void stats_sort_users(const xuid_t *users, qword *ids);
	dword stats_columns_size(dword count, const s_stats_column *columns, const s_stats_change *);
	HRESULT stats_add_change_size(const char *caller, dword count, s_stats_change *changes, dword index, dword *size, dword *has_fe_id);
	HRESULT stats_changes_size(const char *caller, dword count, s_stats_change *changes, dword *size, dword *has_fe_id);
	void stats_put_changes(dword title_id, dword count, s_stats_change *changes, s_stats_changes *out, dword size);
	HRESULT stats_step(s_stats_task *task);
	void stats_close(s_stats_task *task);
	HRESULT stats_commit_step(s_commit_task *task);
	void stats_commit_close(s_commit_task *task);
	HRESULT stats_create_task(dword kind, dword body_size, dword reply_size, void *event, s_stats_task **out);
	HRESULT stats_write_start(dword count, s_stats_row *rows, void *event, s_stats_task **out);
	HRESULT stats_read_start(dword count, s_stats_row *rows, void *event, s_stats_task **out);

	// files from the storage server, packages, folders
	HRESULT delete_folder(const char *path, dword size, void *buffer, dword buffer_size, void *event, s_folder_task *task);
	HRESULT make_folder(const char *path, dword size, void *event, s_folder_task *task);
	HRESULT start_file_list(s_package *package, dword size);
	HRESULT storage_put_upload_head(s_files_task *task, byte field_9, dword packing, byte *out, dword *out_size);  // field_9 goes before packing. The caller passes 0.
	HRESULT storage_upload_count_file(s_file_callback *callback);
	HRESULT storage_upload_list_files(s_files_task *task);
	HRESULT storage_upload_wait_before(s_files_task *task);
	HRESULT storage_upload_find_server(s_files_task *task);
	HRESULT storage_upload_wait_teams(s_files_task *task);
	HRESULT storage_upload_start_signatures(s_files_task *task);
	HRESULT storage_upload_block_read(s_files_task *task);
	HRESULT storage_upload_block_written(s_files_task *task);
	HRESULT storage_upload_end_file(s_files_task *task);
	HRESULT storage_upload_last_written(s_files_task *task);
	HRESULT storage_upload_add_signatures(s_files_task *task);
	HRESULT storage_upload_end_cabinet(s_files_task *task);
	HRESULT storage_upload_send(s_files_task *task);
	HRESULT storage_upload_sending(s_files_task *task);
	HRESULT storage_upload_wait_after(s_files_task *task);
	HRESULT storage_upload_clean_up(s_files_task *task);
	HRESULT storage_upload_step(s_files_task *task);
	void storage_upload_close(s_files_task *task);
	HRESULT storage_upload_init(s_files_task *task, dword title_id, long user, s_file_name *name, const char *directory, dword flags, void *event);
	HRESULT storage_upload_folder_start(long facility, dword user, const wchar *name, qword time, const char *directory, dword flags, void *event, void **out);
	HRESULT storage_upload_memory_start(long facility, dword user, const wchar *name, qword time, const void *data, dword size, dword flags,
		void *event, void **out);
	HRESULT storage_get_progress(void *task, dword *percent, qword *out_done, qword *out_total);
	HRESULT storage_upload_start_cabinet(s_files_task *task);
	HRESULT storage_upload_next_file(s_files_task *task);
	HRESULT content_run(s_content_task *task);
	void content_end(s_content_task *task);
	HRESULT content_start(dword flags, void *event, s_content_task **out);
	HRESULT package_check_head(const s_cabinet *head);
	HRESULT package_check_signature(const s_package *package, const byte *head, const byte *signature);
	HRESULT package_take_servers(s_install *task);
	HRESULT package_take_signed_head(s_install *task, const byte *data);
	HRESULT package_take_folders(s_install *task, const byte *data);
	HRESULT package_begin_folder(s_package *package, dword index);
	void package_start_over(s_package *package);
	HRESULT package_try_next_server(HRESULT error, s_install *task);
	HRESULT package_answered(s_install *task);
	long package_head_is_through(s_install *task);
	long package_wants_more(s_install *task);
	HRESULT package_wait_signature(s_install *task);
	HRESULT package_unpack(s_install *task);
	HRESULT package_file_folder_made(s_install *task);
	HRESULT package_wait_servers(s_install *task);
	HRESULT package_wait(s_install *task);
	HRESULT package_check_installed(s_install *task);
	HRESULT package_check_file_list(s_install *task);
	HRESULT package_finish(s_install *task);
	HRESULT package_wait_end(s_install *task);
	HRESULT package_delete_cache(s_install *task);
	HRESULT package_take_head(s_install *task, const byte *data);
	void package_clean_up(s_install *task);
	void package_close(s_install *task);
	HRESULT package_receive_head(s_install *task);
	HRESULT package_open_file(s_install *task);
	HRESULT package_write_file(s_install *task);
	HRESULT package_old_deleted(s_install *task);
	HRESULT package_create_cache(s_install *task);
	HRESULT package_look_for_cache(s_install *task);
	HRESULT package_resume(s_install *task);
	HRESULT package_find_file(s_install *task);
	HRESULT package_save_progress(s_install *task);
	HRESULT package_run(s_package *package);
	HRESULT package_init(s_install *task, dword method, dword title_id, dword id_low, dword id_high, dword place, dword flags, dword timeout,
		void *wait_task, void *end_task, void *event);
	HRESULT storage_limit_run(s_limit_task *task);
	void storage_download_close(s_install *task);
	void storage_file_request_close(s_file_request *task);
	HRESULT storage_check_block_head(s_request *request);
	HRESULT storage_download(long facility, dword user, const wchar *name, const char *folder, dword, void *event, s_install **out);
	HRESULT storage_download_to_memory(long facility, dword user, const wchar *name, void *buffer, dword size, dword flags, void *event, s_file_task **out);
	HRESULT storage_download_get_result(s_file_task *task, void **data, dword *size, dword *total, s_time *first_detail, s_time *second_detail);
	HRESULT package_check_plain_head(s_install *task, const byte *data);
	HRESULT storage_check_facility(dword facility);
	HRESULT storage_write_name(long facility, word action, dword user, const char *name, byte field_9, dword packing, dword disk_size,
		dword data_size, const s_time *time, const byte *hash, byte *out, dword *size);  // On a write, field_9 goes before packing. All callers pass 0.
	HRESULT storage_get_folder(dword facility, const char *name, char *out, dword *size);
	HRESULT storage_get_server(void *task, s_service_address *out);
	HRESULT storage_file_request_run(s_file_request *task);
	void storage_block_close(s_file_task *task);
	HRESULT storage_add_teams(long facility, dword user, char *out, dword *size, void *event, void **task);
	HRESULT storage_make_path(long facility, qword user_id, qword team_id, const wchar *name, wchar *out, dword *size);
	HRESULT storage_block_start(long facility, dword user, s_file_task *task, const wchar *name, char *name_body, dword name_size, dword space,
		dword reply_size, const char *url, byte *buffer, dword buffer_size, const void *data, dword size, dword flags, dword timeout,
		void *event, s_file_request *file_request, HRESULT (c_client::*run)(s_file_request *), void (c_client::*close)(s_file_task *),
		request_step received);
	HRESULT file_set_size(void *file, dword size);
	HRESULT hex_to_number(const char *text, dword length, qword *out);
	HRESULT package_read_server_list(s_install *task, const byte *data, dword size);
	void storage_lookup_close(s_lookup_task *task);
	HRESULT storage_lookup_get_result(s_lookup_task *task, s_server_address *out);
	HRESULT storage_lookup_run(s_lookup_task *task);
	HRESULT storage_open_server(dword address, dword *out);
	HRESULT storage_lookup_start(const wchar *name, long no_cache, long pooled, void *event, s_lookup_task **out);
	HRESULT path_cut_last(char *path, dword *length);
	HRESULT path_add_next(char *path, dword end, dword *length);
	HRESULT folder_make_step(s_folder_task *task);
	long folder_is_in_list(const s_name_list *list, const char *name);
	HRESULT folder_delete_step(s_folder_task *task);
	HRESULT folder_find_step(s_folder_task *task);
	void folder_task_stop_search(s_folder_task *task);
	HRESULT folder_task_run(s_folder_task *task);
	void folder_task_close(s_folder_task *task);
	HRESULT folder_task_init(long kind, char *path, dword size, dword capacity, char *name, long flags, void *found_task, void *last_task,
		void *event, s_folder_task *task);
	HRESULT folder_walk_next(s_walk_task *task);
	HRESULT folder_walk_run_folder_task(s_walk_task *task);
	HRESULT folder_walk_run_file_task(s_walk_task *task);
	void folder_walk_stop_search(s_walk_task *task);
	HRESULT folder_walk_end(s_walk_task *task);
	HRESULT folder_walk_run(s_walk_task *task);
	void folder_walk_close(s_walk_task *task);
	HRESULT folder_walk_init(char *path, char *target, dword capacity, dword unused_walk_argument, void *folder_task, void *file_task, void *event, s_walk_task *task);
	HRESULT content_hash_start(const byte *key, dword key_size, dword size, dword plain, const s_digest *digest, s_hash *hash);
	HRESULT content_hash_add(s_hash *hash, byte *data, dword size);
	HRESULT content_hash_check(s_hash *hash);
	HRESULT content_hash_get_rest(const s_hash *hash, dword *left);
	void lzx_reset(s_unpacker *unpacker);
	bool lzx_init(byte *window, dword size, s_unpacker *unpacker);
	bool lzx_unpack(s_unpacker *unpacker, dword unpacked_size, const byte *data, dword packed_size, byte *out, dword *written);
	HRESULT package_get_signature_results(s_request *request, HRESULT **results, dword *count);
	HRESULT cabinet_files_start(void *file, dword offset, word count, dword flags, const byte *key, dword key_size, dword size, byte *buffer,
		dword buffer_size, const s_digest *digest, void *event, s_file_list *list);
	HRESULT cabinet_files_end(s_file_list *list);
	void file_close(void **file);
	HRESULT cabinet_files_next(s_file_list *list, dword *index, s_cabinet_file **entry, const char **name, dword *name_length);
	HRESULT cabinet_files_check(s_file_list *list);

	// titles, accounts
	HRESULT title_update_start(dword number);
	void accounts_wait_for_file();
	void accounts_put_user(const s_account *account, dword memory_unit, s_user *user);
	void accounts_seal(s_account *account, const qword *vector);
	long accounts_unseal(s_account *account, const qword *vector);
	void accounts_add(s_account *account, const qword *vector, dword memory_unit, qword *last_used, s_user *users, dword *count);
	HRESULT accounts_list(s_user *users, dword *count);
	long machine_account_save();
	void title_names_end(s_title_names_task *task);
	HRESULT title_name_get(dword title_id, word language, dword size, wchar *out);
	HRESULT title_names_run(s_title_names_task *task);
	HRESULT title_names_start(void *event, s_title_names_task **out);
	long title_is_same(dword other);
	long title_is_same_publisher(dword other);

	// cache files
	HRESULT cache_set_compare(c_cache *cache, long (__stdcall *compare)(const void *, const void *));
	c_cache_task *cache_get_open_task(c_cache *cache);
	HRESULT cache_delete(dword kind);
	HRESULT cache_close(c_cache *cache);
	void cache_task_free(c_cache_task *task);
	HRESULT cache_save(c_cache *cache, c_cache_task *task);
	HRESULT cache_find(c_cache *cache, s_query *query);
	HRESULT cache_find_next(c_cache *cache, s_query *query);
	HRESULT cache_remove(c_cache *cache, s_query *query);
	HRESULT cache_save_and_close(c_cache *cache, c_cache_task *task);
	HRESULT cache_read(c_cache *cache, c_cache_task *task, s_query *query);
	HRESULT cache_write_latest(c_cache *cache, c_cache_task *task, void *key, void *data);
	HRESULT cache_write_key(c_cache *cache, c_cache_task *task, void *key);
	HRESULT cache_task_run(c_cache_task *task);
	HRESULT cache_write_data(c_cache *cache, c_cache_task *task, void *data);
	HRESULT cache_open(dword kind, long (__stdcall *compare)(const void *, const void *), void *event, long pooled, c_cache **out, c_cache_task **out_task);
	HRESULT cache_store(c_cache *cache, c_cache_task *task, void *key, void *data, long save);

	// requests, the home router
	HRESULT start_request(s_service_task *task, s_service_name *service, s_task *before);
	HRESULT web_download_wait_before(s_web_request *request);
	HRESULT web_request_wait_delay(s_web_request *request);
	HRESULT web_download_wait_after(s_web_request *request);
	HRESULT web_download_close(s_web_request *request);
	HRESULT web_download_run(s_web_request *request);
	void web_request_forget_call(s_web_request *request);
	HRESULT web_download_start(const char *path, const char *headers, dword headers_size, const void *body, dword size, const s_time *time,
		qword offset, s_web_request *request);
	HRESULT web_download_check_answer(s_web_request *request);
	long web_download_wants_more(s_web_request *request);
	HRESULT web_download_get_progress(s_web_request *request, dword *percent, qword *done, qword *total);
	HRESULT web_download_connected(s_web_request *request);
	HRESULT web_download_sent(s_web_request *request);
	HRESULT web_download_received(s_web_request *request);
	HRESULT web_download_block_done(s_web_request *request);
	HRESULT web_download_get(const char *path, const char *headers, dword headers_size, const s_time *time, qword offset, s_web_request *request);
	HRESULT web_request_wait_before(s_request *request);
	HRESULT web_request_connected(s_request *request);
	HRESULT web_request_wait_after(s_request *request);
	HRESULT web_request_close(s_request *request);
	HRESULT web_request_run(s_request *request);
	HRESULT web_request_start(const char *path, const char *headers, dword headers_size, const void *body, dword size, s_request *request);
	HRESULT web_request_has_more(s_request *request);
	HRESULT web_request_no_callback(s_request *request);
	HRESULT web_request_copy_block(long what, s_request *request, s_task *);
	HRESULT web_request_block_ready(s_task *);
	HRESULT web_request_file_read(s_request *request);
	HRESULT web_request_file_run(s_task *wait);
	HRESULT web_request_get_progress(s_request *request, dword *percent, qword *sent, qword *size);
	HRESULT web_request_get_results(s_request *request, byte **data, dword *size, qword *done, qword *total, dword *status, qword *date);
	HRESULT web_request_send_block(s_request *request);
	HRESULT web_request_block_sent(s_request *request);
	HRESULT web_request_received(s_request *request);
	HRESULT web_request_part_received(s_request *request);
	HRESULT web_request_part_taken(s_request *request);
	HRESULT web_request_start_without_block(const char *path, const char *headers, dword headers_size, s_request *request);
	HRESULT web_request_init(dword service, long method, const char *path, byte *reply, dword reply_size, const char *headers,
		dword headers_size, const byte *body, dword body_size, dword timeout, void *event, s_request *request, s_request_options *options,
		s_task *before);
	HRESULT web_request_send(dword service, long method, const char *path, byte *reply, dword *reply_size, const char *headers,
		dword headers_size, const byte *body, dword body_size, dword timeout, void *event, long on_heap, s_request **out);
	HRESULT web_request_read_block(long what, s_request *request, s_task *);
	HRESULT web_request_print_date(char *out, dword *size, const s_time *time);
	int web_request_read_date(const char *text, s_time *out);
	HRESULT web_request_print_get(dword service, const char *path, dword address, char *out, dword *size, const char *headers,
		dword headers_size, const s_time *time, qword offset, dword flags);
	HRESULT web_request_print_post(dword service, const char *path, dword address, char *out, dword *size, const char *headers,
		dword headers_size, qword content_size, dword flags);
	HRESULT web_request_begin_call(dword service, dword method, s_web_request *request, qword size, dword *delay, dword *number);
	void web_request_end_call(dword service, dword method, dword number, s_web_request *request, long started);
	HRESULT web_url_find_path(const char *url, dword length, const char **path, dword *path_length);
	HRESULT web_url_read_address(const char *url, dword length, dword *address, word *port);
	long web_request_read_line(char *line, s_web_request *request);
	HRESULT web_request_read_head(s_web_request *request, dword size, long *head_ended);
	HRESULT web_request_make_event(s_web_request *request, void **event);
	HRESULT web_request_run_steps(s_web_request *request, const request_step *steps, dword count);
	HRESULT web_request_get_address(const s_service_address *address, s_socket_address *out);
	HRESULT web_request_connect(s_web_request *request);
	void web_request_shut_down(s_web_request *request);
	void web_request_free(s_web_request *request);
	HRESULT router_get_port(s_router_task *task, word *port);
	void router_take_service(s_search *search, s_answer *answer, s_element *elements, long *inside);
	void router_split_attributes(char *text, char **names, char **values, dword most, dword *count);
	char *router_skip_prefix(char *name, s_element *elements, s_element *element, dword count);
	long router_name_is(char *name, const char *wanted, s_element *elements, s_element *element, dword count);
	HRESULT router_split_url(char *url, const dword *address, word port, s_socket_address *out, char **path);
	HRESULT router_send_search(s_router_task *task);
	HRESULT router_read_search_answer(s_router_task *task);
	void router_write_request(s_router_task *task, word port);
	void router_close(s_router_task *task);
	void router_take_reply(s_search *search, s_answer *answer, s_element *elements, long *inside);
	void router_read_xml(char *text, s_search *search, s_answer *answer);
	void router_choose_port(s_router_task *task);
	HRESULT router_read_description(s_router_task *task);
	HRESULT router_read_reply(s_router_task *task, dword status);
	HRESULT router_run(s_router_task *task);
	HRESULT router_start(dword address, word port, void *event, s_router_task *task);
	void service_task_set_method(s_service_task *task, dword method);
	HRESULT service_task_run(s_service_task *task);
	void service_task_close(s_service_task *task);
	HRESULT datagram_get_result(s_datagram *task, const void **data, dword *size);
	void service_task_init(s_service_task *task, s_service_name *service, void *event);
	HRESULT datagram_start(dword method, const void *body, dword size, void *reply, dword reply_size, long tries, dword timeout, void *event,
		s_datagram *task, const s_request_options *address, long *shared_socket);
	void datagram_close(s_datagram *task, long close);
	HRESULT datagram_run(s_datagram *task);

	// tasks, memory, transfers
	void task_init(void *task);
	void task_no_op(void *);
	HRESULT task_continue(void *task);
	HRESULT task_close(void *task);
	byte *text_to_utf8(word *length, byte *out, const wchar *text);
	void *memory_allocate(dword size, dword tag);
	void *memory_allocate_cleared(dword size, dword tag);
	void memory_free(void *memory, dword tag);
	void memory_free_untagged(void *memory);
	void *heap_allocate(dword size, dword tag);
	void *heap_allocate_cleared(dword size, dword tag);
	void heap_free(void *memory);
	HRESULT file_transfer_run(s_transfer *transfer);
	void file_transfer_free(s_transfer *transfer);
	HRESULT file_transfer_start(s_transfer *transfer, long read);
	void file_transfer_init(void *file, void *data, dword size, s_large position, void *event, s_transfer *transfer);
	HRESULT file_transfer_get_result(s_transfer *transfer, dword *size, void **data);
	void socket_transfer_free(s_socket_transfer *transfer);
	HRESULT socket_transfer_get_result(s_socket_transfer *transfer, dword *size, dword *flags, s_buffer **buffers);
	HRESULT socket_connect_run(s_socket_transfer *transfer);
	HRESULT socket_connect_start(const s_socket_address *address, s_socket_transfer *transfer);
	void socket_connect_init(long socket, void *event, s_socket_transfer *transfer);
	HRESULT socket_transfer_run(s_socket_transfer *transfer);
	HRESULT socket_transfer_start(s_socket_transfer *transfer, long send);
	void socket_transfer_init(long socket, s_buffer *buffers, dword count, dword flags, void *event, s_socket_transfer *transfer);

	// for several of the above
	const char *suffix() const { return *(const dword *)domain == k_domain_gsrv ? domain : ""; }   // "GSRV" in memory: such an executable has files of its own
	dword get_notices_without_lists() { return notices_without_lists; }

	// of the network library (src/xnet/network_entries.cpp): each hands over to the network stack, an object of its own
	void network_set_client(c_client *client);
	long network_change_users(const qword *ids);
	dword network_get_first_notice(dword user);
	long network_read_notices(dword user, dword *notices, dword count);
	long network_store_notices(dword user, const dword *notices, dword count);
	long network_add_notice_event(dword user, void *event);
	long network_remove_notice_event(dword user, dword number);
	long network_set_presence(dword user, dword state, const qword *session_id, dword size, const void *data, long now);
	void network_set_send_rate(dword rate, dword seconds);
	void network_read_system_time();
	void network_log_off();
	void network_set_timer(s_event_timer *timer, void *event, dword milliseconds);
	void network_hold(long hold);
	dword network_most_channel_data();
	void network_log_on(dword address, const qword *user_ids, void *event);
	dword network_test_router(dword address, dword close);
	void network_configure_if_idle();
	dword network_poll_logon(byte *own_id, dword *reason);

	__forceinline void *allocate(long pooled, dword size, dword tag)
	{
		return pooled ? heap_allocate_cleared(size, tag) : memory_allocate_cleared(size, tag);
	}
	const s_signing_key *get_signing_key() { return signing_key_known ? &signing_key : 0; }
	HRESULT write(s_transfer *transfer);     // inline, is in xonline_cache.h
};

extern c_client *g_online_client;

// Notes that the list of a player has changed, and wakes the player's task, which tells the title.
__forceinline void tell_friends_changed(c_client *client, long player)
{
	client->players[player].flags |= k_player_friends_changed;
	SetEvent(client->players[player].task->event);
}
#pragma pack(pop)

// ---- functions that several files use

void __stdcall online_message_summarize(const s_message *message, s_message_summary *summary, long listed);
void __stdcall online_message_file_end(word minutes, int64 *expiry);
long __stdcall online_message_is_over(const s_message *message, const int64 *now);
long __stdcall online_message_key_is_valid(byte kind, word key);
long __stdcall online_teams_request_method(long type);
dword __stdcall online_presence_method(dword message);
dword __stdcall online_notification_method(dword);
dword __stdcall online_friends_method(dword server, dword message);
dword __stdcall online_stats_column_size(const s_stats_column *column);
void __stdcall kerberos_init_module(s_asn_module *module);
int __cdecl online_print(char *out, dword size, const char *format, ...);
void *__stdcall online_allocate(dword size, dword tag);
void __stdcall online_free(void *memory, dword tag);
HRESULT __stdcall online_storage_check_name(const byte *name, dword *size);
HRESULT __stdcall online_storage_check_file_name(s_file_name *name);
HRESULT __stdcall online_storage_get_name_size(s_file_name *name, dword *size);
HRESULT __stdcall online_storage_remove_oldest(dword limit, long);
HRESULT __stdcall online_content_get_folder(dword title_id, qword id, const char *given, dword place, dword *size, char *out);
HRESULT __stdcall online_content_get_path(dword title_id, qword id, const char *folder, const char *name, dword place, dword *size, char *out);
void __stdcall lzx_reset_translation(s_unpacker *unpacker);
long __stdcall lzx_unpack_blocks(s_unpacker *unpacker, long size);
void __stdcall lzx_start_frame(s_unpacker *unpacker);

// ---- records, tables and helpers that two or three files share

extern "C"
{
	int __stdcall CompareFileTime(const s_time *, const s_time *);
}

// the type of a column, here and in the messages about columns
enum e_column { _column_empty, _column_dword, _column_qword, _column_double, _column_text, k_column_type_count };

#pragma pack(push, 1)
struct s_team_properties          // 0x686 bytes: the texts of a team
{
	wchar name[0x10];             // 0x0
	wchar description[0x100];     // 0x20
	wchar motto[0x100];           // 0x220
	wchar url[0x100];             // 0x420
	word size;                    // 0x620: of data
	byte data[0x64];              // 0x622
};

struct s_team_entry               // one team in the reply of the server
{
	qword id;
	dword members;                // 0x8
	word name_size;               // 0xc: this and the next three lengths count bytes in data
	word description_size;        // 0xe
	word motto_size;              // 0x10
	word url_size;                // 0x12
	word size;                    // 0x14: of the data
	s_time created;               // 0x16
	byte data[1];                 // 0x1e: the texts and the data, one after the other
};

struct s_team_reply               // the teams of a user
{
	byte reply_header[0x20];      // 0x0: the client starts reading at result.
	HRESULT result;               // 0x20
	dword count;                  // 0x24
	byte entries[0x3fa8 - 0x28];  // 0x28
};
#pragma pack(pop)

#pragma pack(push, 4)
struct s_team_body                // the requests
{
	dword type;                   // 0x0: k_team_create..
	dword size;                   // 0x4: of the part after the online id
	long user;                    // 0x8
	byte online_id[k_online_id_size];    // 0xc: of the console, from the network library
	qword id;                     // 0x20: of the user
	dword title_id;               // 0x28
	union
	{
		struct                    // a new team
		{
			dword member_limit;   // 0x2c
			word name_size;       // 0x30: this and the next three lengths include the two-byte terminating zero
			word description_size;
			word motto_size;
			word url_size;
			word data_size;       // 0x38
			word owner_data_size; // 0x3a: of the member data of the user who makes it
			byte data[1];         // 0x3c
		};
		struct
		{
			qword team;           // 0x2c
			union
			{
				qword member;     // 0x34
				dword list_flags; // of the request for the list of members: the lowest bit of the title's flags
			};
			dword privileges;     // 0x3c
			word member_data_size; // 0x40: bytes that follow in member_data
			byte member_data[2];  // 0x42
		};
		struct                    // the list of teams
		{
			dword owner_count;    // 0x2c: always 1 here
			qword owners[1];      // 0x30: whose teams
		};
	};
};

struct s_team_index { qword id; dword flags; s_team_entry *entry; };   // k_team_invites and k_team_recruits from messages

struct s_team_list : s_service_task // 0x41c8 bytes
{
	s_team_reply reply_data;      // 0x1a0
	s_team_index index[k_most_teams]; // 0x4148
};

struct s_title_name               // 0xc bytes
{
	dword title_id;
	word language;
	wchar *name;                  // 0x8: points into c_title_names::names, 0 while the name is missing
};

struct s_title_name_record        // 0x78 bytes: a name as the file keeps it; title and language are the key
{
	dword title_id;
	word language;
	wchar name[0x39];
};
#pragma pack(pop)

#pragma pack(push, 1)
struct s_title_name_request       // the lengths and names follow in the answer, in the same order
{
	word version;
	word language;
	word count;
	dword title_ids[k_most_requested];
};
#pragma pack(pop)

#pragma pack(push, 4)
struct c_title_names              // 0x1784 bytes: names of titles, and the search for those that are missing
{
	s_title_names_task *first;    // the tasks that wait for names
	s_title_names_task *current;  // 0x4: the one that does the work
	dword state;                  // 0x8: k_title_names_..
	c_client *client;             // 0xc
	dword title_id;               // 0x10: of the running title
	dword count;                  // 0x14: of items
	dword used;                   // 0x18: bytes of names
	s_title_name items[100];      // 0x1c: new ones come in front, and one that is asked for moves up by one; without a name yet: to be looked up
	byte names[0x1000];           // 0x4cc: one after the other
	void *file;                   // 0x14cc
	void *file_task;              // 0x14d0
	s_query query;                // 0x14d4
	s_title_name_record record;   // 0x14e8
	dword failures;               // 0x1560: after two the server is not asked again
	s_request *request;           // 0x1564
	dword request_size;           // 0x1568: bytes in the request so far
	s_title_name_request *request_body; // 0x156c
	dword *next_title_id;         // 0x1570: next free position in the request's title_ids array
	byte *answer;                 // 0x1574
	dword answer_size;            // 0x1578: bytes in the server's reply
	dword answer_position;        // 0x157c: byte offset of the next item in the reply
	byte request_buffer[sizeof(s_title_name_request)]; // 0x1580
	byte answer_buffer[0x1ee];    // 0x1596

	void add(s_title_names_task *task) { task->next = first; first = task; }
	c_title_names *init_names(c_client *client, dword title_id);
	void next_names_task();
	HRESULT drop_name();
	HRESULT remove_names_task(s_title_names_task *task);
	HRESULT ask_for_name(dword title_id, word language);
	HRESULT store_name(dword title_id, word language, const wchar *name);
	HRESULT get_name(dword title_id, word language, dword size, wchar *out);
	HRESULT run_names_task(s_title_names_task *task);
};
#pragma pack(pop)

#pragma pack(push, 1)
struct s_stats_packed_row { qword id; dword board; };
struct s_stats_packed_column { word id; byte type; };   // type is an e_column value
#pragma pack(pop)

#pragma pack(push, 4)
struct s_call { dword time; dword delay; s_web_request *request; }; // start and delay in ms. The first call and completed calls have a null request

struct s_method                   // 0x6c bytes: how often one method of a service was called lately
{
	dword flags;                  // k_limit_add, k_limit_refuse and k_limit_replace bits in web_request_frame.cpp
	dword delay;                  // 0x4: milliseconds between two calls; the server sets it
	dword count;                  // 0x8: number of calls recorded, also the next call number
	s_call calls[k_calls_kept];   // 0xc: the last ones, a ring
};

struct s_method_table { dword count; s_method *methods; };
#pragma pack(pop)

extern dword g_online_ticket_tries, g_online_account_tries;
extern dword g_online_ticket_timeouts[6], g_online_account_timeouts[6];      // milliseconds that the answer may take, for each try
extern s_service_name g_online_message_services[3];      // by k_presence_server and so on
extern const qword g_online_user_cipher_start;      // left out on purpose: the start value of a cipher
extern const byte g_online_no_session[k_session_size];
extern const char *const g_online_presence_paths[2];      // by k_presence_server and k_notification_server
extern const dword g_online_stats_type_sizes[k_column_type_count];   // bytes of the types of columns; of a text those of a name with its length
extern s_method_table *const g_online_service_methods[k_service_count - 1];      // the methods of each service, from service 1 on
extern const byte g_lzx_distance_bits[];    // extra bits of each distance slot

// Compares two ids of sessions as bytes: 0 if they are the same, below 0 if `a` comes first, above 0 if `b` does.
inline int compare_sessions(const void *a, const void *b) { int order = memcmp(a, b, k_session_size); return order; }

// Sets what a player has seen of the counters (c_player_events.seen) back to the beginning.
#define FORGET_SEEN(player) \
	(player).seen[0] = k_nothing_seen; \
	(player).seen[1] = k_nothing_seen; \
	(player).seen[2] = k_nothing_seen; \
	(player).seen[3] = k_nothing_seen

// Begins to receive after what is in the buffer of a request or a download already. Returns 0 if that has begun, whether it is done or not, or the
// error of the socket. RECEIVE_MORE is the step with it: it goes to `failed` with an error, else it notes that the event of the request comes by
// itself.
__forceinline HRESULT receive_more(c_client *client, s_web_request *request)
{
	request->data.data = request->buffer + request->used;
	request->data.size = request->buffer_size - request->used;
	client->socket_transfer_init(request->connection.socket, &request->data, 1, 0, request->event, &request->connection);
	return client->socket_transfer_start(&request->connection, k_socket_receive);
}
#define RECEIVE_MORE(request, result) \
	result = receive_more(this, request); \
	if (FAILED(result)) \
		goto failed; \
	request->flags |= k_request_event_comes;

// Reads a sector of the settings, k_settings_.. in `kind`, as read_settings_sector does. Returns 1, or 0 if it cannot be read, and then `data`
// is as before. `data` needs room for k_settings_sector_size bytes, because `size` does not count.
__forceinline long get_settings(void *handle, dword kind, void *data, dword size)
{
	return read_settings_sector(handle, kind, data, size);
}

// Returns a position in a file as file_transfer_init wants it.
inline s_large at_position(dword low)
{
	s_large position;
	position.value = low;
	return position;
}

// Sends a datagram without waiting: the same as WSASendTo.
__forceinline long send_to(long socket, s_buffer *buffers, long count, dword *sent, long flags, const s_socket_address *address,
	long address_size, s_overlapped *overlapped, void *done)
{
	return WSASendTo(socket, buffers, count, sent, flags, address, address_size, overlapped, done);
}

// Closes a file if it is open, and marks it as closed; c_client::file_close takes 0 for a closed file, too.
__forceinline void close_if_open(void **file)
{
	if (*file != INVALID_HANDLE_VALUE)
	{
		CloseHandle(*file);
		*file = INVALID_HANDLE_VALUE;
	}
}

// Closes a task if there is one, and forgets it.
__forceinline void close_task(c_client *client, void **task)
{
	if (*task != 0)
	{
		client->task_close(*task);
		*task = 0;
	}
}

// ---- the sizes of the records. They are here and not after each record, because the number of declarations in front of a
// class decides registers in a few functions (docs/STEERED.md, G)
#include "layout_checks.h"
CHECK_SIZE(s_user_id, 0xc);
CHECK_SIZE(s_time, 0x8);
CHECK_SIZE(s_large, 0x8);
CHECK_SIZE(s_event_timer, 0x14);
CHECK_SIZE(s_sha, 0x74);
CHECK_SIZE(s_digest, 0x1c);
CHECK_SIZE(s_overlapped, 0x14);
CHECK_SIZE(s_buffer, 0x8);
CHECK_SIZE(s_socket_address, 0x10);
CHECK_SIZE(s_console_address, 0x24);
CHECK_SIZE(s_network_state, 0x3a);
CHECK_SIZE(s_version, 0x190);
CHECK_SIZE(s_file_attributes, 0x24);
CHECK_SIZE(s_find_data, 0x140);
CHECK_SIZE(s_task, 0x10);
CHECK_SIZE(s_transfer, 0x34);
CHECK_SIZE(s_socket_transfer, 0x38);
CHECK_SIZE(s_query, 0x14);
CHECK_SIZE(s_service_address, 0xc);
CHECK_SIZE(s_request_options, 0x10);
CHECK_SIZE(s_server_address, 0xc);
CHECK_SIZE(s_upload_calls, 0x1c);
CHECK_SIZE(s_download_calls, 0x24);
CHECK_SIZE(s_web_request, 0x140);
CHECK_SIZE(s_request, 0x150);
CHECK_SIZE(s_datagram, 0xbc);
CHECK_SIZE(s_service_name, 0x14);
CHECK_SIZE(s_user, 0x70);
CHECK_SIZE(s_account, 0x6c);
CHECK_SIZE(s_machine, 0x6c);
CHECK_SIZE(s_machine_account, 0x54);
CHECK_SIZE(s_account_record, 0x18);
CHECK_SIZE(s_account_place, 0xc);
CHECK_SIZE(s_lookup_result, 0x28);
CHECK_SIZE(s_server, 0x44);
CHECK_SIZE(s_lookup, 0x18);
CHECK_SIZE(s_ticket, 0x568);
CHECK_SIZE(s_service_session, 0xdc);
CHECK_SIZE(s_services_ticket, 0x6e0);
CHECK_SIZE(s_service, 0x14);
CHECK_SIZE(s_service_info, 0xc);
CHECK_SIZE(s_ticket_task, 0x670);
CHECK_SIZE(s_machine_task, 0x668);
CHECK_SIZE(s_console_task, 0xb4);
CHECK_SIZE(s_services_task, 0x698);
CHECK_SIZE(s_logon_task, 0x414);
CHECK_SIZE(s_logon_record, 0x204);
CHECK_SIZE(s_launch_data, 0xc00);
CHECK_SIZE(s_signing_key, 0x64);
CHECK_SIZE(s_message, 0x34);
CHECK_SIZE(s_message_attribute, 0x4);
CHECK_SIZE(s_attributes, 0x8);
CHECK_SIZE(s_message_reply, 0x60);
CHECK_SIZE(s_attached_file, 0xc);
CHECK_SIZE(s_named_file, 0xd);
CHECK_SIZE(s_message_file, 0x10c);
CHECK_SIZE(s_draft, 0x10ed);
CHECK_SIZE(s_send_request, 0x56);
CHECK_SIZE(s_message_head, 0x20);
CHECK_SIZE(s_message_request, 0x38);
CHECK_SIZE(s_message_summary, 0x40);
CHECK_SIZE(s_post, 0x98);
CHECK_SIZE(s_message_task, 0x214);
CHECK_SIZE(s_request_info, 0xc);
CHECK_SIZE(s_message_list, 0x1988);
CHECK_SIZE(s_message_news, 0x1c);
CHECK_SIZE(s_listener, 0x10);
CHECK_SIZE(s_notice, 0x9);
CHECK_SIZE(c_notices, 0x54);
CHECK_SIZE(c_player_events, 0xb0);
CHECK_SIZE(c_events, 0x2c0);
CHECK_SIZE(s_friend, 0x56);
CHECK_SIZE(s_friend_entry, 0x74);
CHECK_SIZE(s_friends_list, 0x2d80);
CHECK_SIZE(s_blocked, 0x10);
CHECK_SIZE(s_block_list, 0xfd0);
CHECK_SIZE(s_block_change, 0x18);
CHECK_SIZE(s_team_info, 0x58);
CHECK_SIZE(s_player, 0x48);
CHECK_SIZE(s_friends_message, 0x3a);
CHECK_SIZE(s_news_request, 0x34);
CHECK_SIZE(s_open_request, 0x10);
CHECK_SIZE(s_friends_task, 0x64);
CHECK_SIZE(s_leave_body, 0x28);
CHECK_SIZE(s_leave_task, 0x1c);
CHECK_SIZE(s_sent, 0x9);
CHECK_SIZE(s_sent_list, 0xb5);
CHECK_SIZE(s_session_id, 0x8);
CHECK_SIZE(s_peer_flags, 0x4);
CHECK_SIZE(s_peer_data, 0x3d);
CHECK_SIZE(s_peer, 0x44);
CHECK_SIZE(s_peer_group, 0x14);
CHECK_SIZE(s_wanted_peer, 0x10);
CHECK_SIZE(s_peer_slot, 0xc);
CHECK_SIZE(c_peer_pool, 0x109a8);
CHECK_SIZE(c_peer_list, 0x1c578);
CHECK_SIZE(s_service_task, 0x1a0);
CHECK_SIZE(s_peer_news, 0x42);
CHECK_SIZE(s_peer_task, 0x2c8);
CHECK_SIZE(s_query_column, 0x8);
CHECK_SIZE(s_query_attribute, 0x10);
CHECK_SIZE(s_search_body, 0x24);
CHECK_SIZE(s_search_reply, 0x10);
CHECK_SIZE(s_search_task, 0x1a0);
CHECK_SIZE(s_member_properties, 0x8);
CHECK_SIZE(c_title, 0x4);
CHECK_SIZE(s_team_member, 0x92);
CHECK_SIZE(s_member_entry, 0x1c);
CHECK_SIZE(s_member_reply, 0x3bc6);
CHECK_SIZE(s_member_index, 0x10);
CHECK_SIZE(s_member_list, 0x43a8);
CHECK_SIZE(s_teams_task, 0x310);
CHECK_SIZE(s_storage_name, 0x1e);
CHECK_SIZE(s_write_wish, 0x16);
CHECK_SIZE(s_upload_head, 0x90);
CHECK_SIZE(s_file_name, 0x20);
CHECK_SIZE(s_cabinet, 0x60);
CHECK_SIZE(s_cabinet_folder, 0x24);
CHECK_SIZE(s_cabinet_file, 0x10);
CHECK_SIZE(s_hash, 0x1a0);
CHECK_SIZE(s_file_list, 0xa3c);
CHECK_SIZE(s_name_list, 0xc);
CHECK_SIZE(s_folder_task, 0x58);
CHECK_SIZE(s_walk_task, 0x378);
CHECK_SIZE(s_file_callback, 0xc);
CHECK_SIZE(s_files_task, 0x21f5c);
CHECK_SIZE(s_file_request, 0x2c);
CHECK_SIZE(s_memory_request, 0x38);
CHECK_SIZE(s_file_task, 0x188);
CHECK_SIZE(s_lookup_answer, 0x416);
CHECK_SIZE(s_name_record, 0x94);
CHECK_SIZE(s_lookup_task, 0x628);
CHECK_SIZE(s_mirror, 0x1f8);
CHECK_SIZE(s_unpacker, 0x7994);
CHECK_SIZE(s_signature_check, 0x78);
CHECK_SIZE(s_package, 0x29d20);
CHECK_SIZE(s_limit_task, 0x10);
CHECK_SIZE(s_install, 0x29fc0);
CHECK_SIZE(s_file_report, 0x400);
CHECK_SIZE(s_commit_task, 0x418);
CHECK_SIZE(s_stats_task, 0x758);
CHECK_SIZE(s_stats_column, 0x10);
CHECK_SIZE(s_stats_row, 0x18);
CHECK_SIZE(s_title_names_task, 0x10);
CHECK_SIZE(s_match_task, 0x50);
CHECK_SIZE(s_router_task, 0x38f4);
CHECK_SIZE(s_content_query, 0x18);
CHECK_SIZE(s_content_task, 0x298);
CHECK_SIZE(s_asn_module, 0x20);
CHECK_SIZE(c_client, 0x1ba0);
CHECK_SIZE(s_team_properties, 0x686);
CHECK_SIZE(s_team_entry, 0x1f);
CHECK_SIZE(s_team_reply, 0x3fa8);
CHECK_SIZE(s_team_body, 0x44);
CHECK_SIZE(s_team_index, 0x10);
CHECK_SIZE(s_team_list, 0x41c8);
CHECK_SIZE(s_title_name, 0xc);
CHECK_SIZE(s_title_name_record, 0x78);
CHECK_SIZE(s_title_name_request, 0x16);
CHECK_SIZE(c_title_names, 0x1784);
CHECK_SIZE(s_stats_packed_row, 0xc);
CHECK_SIZE(s_stats_packed_column, 0x3);
CHECK_SIZE(s_call, 0xc);
CHECK_SIZE(s_method, 0x6c);
CHECK_SIZE(s_method_table, 0x8);
