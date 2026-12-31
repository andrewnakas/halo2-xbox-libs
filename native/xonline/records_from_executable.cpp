// The records of the online library that have texts or other addresses beside their numbers, which come from the executable of the game: see
// native/values/values.h. The other tables are in from_executable.c.
#include <xboxkrnl/xboxkrnl.h>
#include "xonline_lib.h"
#include "xonline_asn1.h"
#include "values.h"

// Texts, each through its address
#define TEXTS(name, count, address) \
	WRITABLE(const char *, name, count); \
	RECORDS(name, count, address, "t")

// ---- the pages of the servers

TEXTS(g_online_arbitration_register_path, 1, 0x465480)
TEXTS(g_online_arbitration_extend_path, 1, 0x465484)
TEXTS(g_online_arbitration_report_path, 1, 0x465488)
TEXTS(g_online_match_paths, 3, 0x465500)
TEXTS(g_online_presence_paths, 2, 0x46550c)
TEXTS(g_online_text_check_path, 1, 0x465404)

#pragma pack(push, 4)
struct s_stats_page { dword service; const char *path; };      // the same as in stats_tasks.cpp, which has it for itself
#pragma pack(pop)
WRITABLE(s_stats_page, g_online_stats_pages, 8);
RECORDS(g_online_stats_pages, 8, 0x56b658, "pdt")

WRITABLE(s_service_name, g_online_message_services, 3);
RECORDS(g_online_message_services, 3, 0x56af2c, "pddtad")
WRITABLE(s_service_name, g_online_teams_service, 1);
RECORDS(g_online_teams_service, 1, 0x56b1f0, "pddtad")
WRITABLE(s_service_name, g_online_query_service, 1);
RECORDS(g_online_query_service, 1, 0x56b2dc, "pddtad")

// ---- how often the methods of each service may be called (web_request_frame.cpp). Service 20 has none. An s_method is three numbers and then eight
// calls, each with two numbers and an address

#define METHODS(service, address, count, methods_address) \
	WRITABLE(s_method, g_online_##service##_methods, count); \
	RECORDS(g_online_##service##_methods, count, methods_address, "pdddddaddaddaddaddaddaddadda") \
	WRITABLE(s_method_table, g_online_##service##_table, 1) = { { 0, writable_g_online_##service##_methods } }; \
	RECORDS(g_online_##service##_table, 1, address, "pda")
METHODS(presence, 0x46574c, 5, 0x465530)
METHODS(texts, 0x465830, 2, 0x465758)
METHODS(service_3, 0x4658a4, 1, 0x465838)
METHODS(content, 0x465988, 2, 0x4658b0)
METHODS(service_5, 0x4659fc, 1, 0x465990)
METHODS(matches, 0x465b4c, 3, 0x465a08)
METHODS(stats, 0x465eb8, 8, 0x465b58)
METHODS(feedback, 0x465f2c, 1, 0x465ec0)
METHODS(service_9, 0x465fa4, 1, 0x465f38)
METHODS(service_10, 0x46601c, 1, 0x465fb0)
METHODS(service_11, 0x466094, 1, 0x466028)
METHODS(signatures, 0x466178, 2, 0x4660a0)
METHODS(service_13, 0x4664e0, 8, 0x466180)
METHODS(file_names, 0x4665c0, 2, 0x4664e8)
METHODS(storage, 0x466634, 1, 0x4665c8)
METHODS(arbitration, 0x4667f0, 4, 0x466640)
METHODS(service_17, 0x466864, 1, 0x4667f8)
METHODS(messages, 0x4669b4, 3, 0x466870)
METHODS(teams, 0x466c48, 6, 0x4669c0)
s_method_table g_online_probe_table;
extern s_method_table *const g_online_service_methods[k_service_count - 1] =
{
	writable_g_online_presence_table, writable_g_online_texts_table, writable_g_online_service_3_table, writable_g_online_content_table,
	writable_g_online_service_5_table, writable_g_online_matches_table, writable_g_online_stats_table, writable_g_online_feedback_table,
	writable_g_online_service_9_table, writable_g_online_service_10_table, writable_g_online_service_11_table, writable_g_online_signatures_table,
	writable_g_online_service_13_table, writable_g_online_file_names_table, writable_g_online_storage_table, writable_g_online_arbitration_table,
	writable_g_online_service_17_table, writable_g_online_messages_table, writable_g_online_teams_table, &g_online_probe_table,
};

// ---- signing in: the servers, and the kinds of encryption that the console knows

TEXTS(g_online_ticket_server_names, 3, 0x4653c0)
WRITABLE(s_int_list, g_online_known_encryptions, 1);
RECORDS(g_online_known_encryptions, 1, 0x466ca0, "pad")

// ---- messages (message_draft.cpp): which attributes with a fixed meaning each type has

#pragma pack(push, 2)
struct s_attribute_keys { word count; word *keys; };           // the same as in message_draft.cpp, which has it for itself
#pragma pack(pop)
extern "C" word g_online_message_keys_common[], g_online_message_keys_invite[], g_online_message_keys_recruit[], g_online_message_keys_reminder[],
	g_online_message_keys_type_7[];
WRITABLE(s_attribute_keys, g_online_message_keys, 8) =
{
	{ 0, g_online_message_keys_common }, { 0, 0 }, { 0, 0 }, { 0, g_online_message_keys_invite },
	{ 0, g_online_message_keys_recruit }, { 0, g_online_message_keys_reminder }, { 0, 0 }, { 0, g_online_message_keys_type_7 },
};
RECORDS(g_online_message_keys, 8, 0x465448, "pwa")

// ---- the folders on the storage server

TEXTS(g_online_storage_folders, 6, 0x56c570)

// src/xapilib/content.cpp, which is built into this library as well
WRITABLE(OBJECT_STRING, g_drive_w, 1);
RECORDS(g_drive_w, 1, 0x461924, "wwt")

// ---- the heads of requests, and what a home router says

TEXTS(g_online_router_header_names, 22, 0x466cb0)
TEXTS(g_online_router_service_path, 8, 0x466d08)
TEXTS(g_online_router_reply_path, 3, 0x466d28)
TEXTS(g_online_router_error_path, 5, 0x466d34)
TEXTS(g_online_router_ip_headers, 1, 0x466d48)
TEXTS(g_online_router_ppp_headers, 1, 0x466d4c)

// Two numbers for each service. A request to a home router belongs to no service, and has -1 in the place of the number. So the original tells the router what
// it finds in front of this table, which is the end of a text. No router looks at it. Here it is read together with the table, whose name stands one place
// further on.
NUMBERS(uint32_t, g_online_versions_from_one_before, 22, 0x56bd64)
__asm__(".globl " SYMBOL(g_online_service_versions) "\n.set " SYMBOL(g_online_service_versions) ", " SYMBOL(g_online_versions_from_one_before) " + 4\n");
