// The numbers and texts of the online library that come from the executable of the game: see native/values/values.h. src/xonline and its headers say what each
// holds. What has addresses in it, too, is in records_from_executable.cpp. Keys and the start values of ciphers are in neither: the sources leave these out on
// purpose.
#include "values.h"

// stats_tasks.cpp and stats_results.cpp
NUMBERS(uint32_t, g_online_stats_page_indices, 6, 0x465514)
NUMBERS(uint32_t, g_online_stats_type_sizes, 5, 0x56b640)

// client.cpp, ticket_request.cpp and console_account.cpp: how often the servers are asked and how long it may take, and what is told them
NUMBERS(uint32_t, g_online_ticket_tries, 1, 0x4653cc)
NUMBERS(uint32_t, g_online_account_tries, 1, 0x4653d0)
NUMBERS(uint32_t, g_online_ticket_timeouts, 6, 0x4653d4)
NUMBERS(uint32_t, g_online_account_timeouts, 6, 0x4653ec)
NUMBERS(uint32_t, g_online_library_version, 2, 0x56bde0)
NUMBERS(uint32_t, g_online_end_of_time, 2, 0x466ca8)

// asn1_coder.cpp, asn1_read.cpp and asn1_write.cpp
NUMBERS(uint32_t, g_asn1_largest_depth, 1, 0x466d58)
NUMBERS(uint32_t, g_asn1_largest_message, 1, 0x466d5c)
NUMBERS(uint8_t, g_asn1_first_bits, 9, 0x56cd18)
NUMBERS(uint8_t, g_asn1_first_bits_2, 8, 0x56cd24)
NUMBERS(uint8_t, g_asn1_last_bits, 9, 0x56cd70)
NUMBERS(uint32_t, g_asn1_sign_extension, 4, 0x56cd2c)
NUMBERS(uint32_t, g_asn1_tag_limits, 5, 0x56cd3c)
NUMBERS(uint32_t, g_asn1_length_limits, 4, 0x56cd50)
NUMBERS(uint32_t, g_asn1_unsigned_limits, 4, 0x56cd60)

// message_draft.cpp: the keys with a fixed meaning, those of all messages and those of single types; and teams_requests.cpp
NUMBERS(uint16_t, g_online_message_keys_common, 5, 0x465410)
NUMBERS(uint16_t, g_online_message_keys_invite, 1, 0x46541c)
NUMBERS(uint16_t, g_online_message_keys_recruit, 1, 0x465420)
NUMBERS(uint16_t, g_online_message_keys_reminder, 16, 0x465424)
NUMBERS(uint16_t, g_online_message_keys_type_7, 1, 0x465444)
NUMBERS(uint32_t, g_online_teams_text_errors, 4, 0x465490)

// cache_file.cpp and title_launch.cpp; lzx.cpp, which unpacks downloads
NUMBERS(uint16_t, g_online_cache_kinds, 65, 0x56bab0)
NUMBERS(char, g_online_dashboard_partition, 30, 0x4654a0)
NUMBERS(char, g_online_update_path_format, 46, 0x4654d0)
NUMBERS(uint32_t, g_lzx_first_distances, 291, 0x56c760)
NUMBERS(uint8_t, g_lzx_distance_bits, 291, 0x56cbf0)
NUMBERS(uint8_t, g_lzx_modulo_17, 34, 0x56cf64)

// src/xapilib/content.cpp, which is built into this library as well
NUMBERS(char, g_content_metadata_name, 17, 0x411aac)

// web_request_head.cpp
NUMBERS(char, g_online_month_names, 52, 0x56bb98)
NUMBERS(char, g_online_day_names, 28, 0x56bbcc)
