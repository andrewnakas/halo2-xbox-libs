// The list of the programs that use the online library, for native/xnet/programs/programs.cpp. Each has a function with the name of its run in one of the
// files of this folder.
#include "made_up_service.h"

#define FOR_EACH_PROGRAM(DO) \
	DO(router_texts) DO(web_heads) DO(packages) DO(listed_packages) DO(signing_in) DO(changing_players) DO(changing_places) \
	DO(guests) DO(home_router) DO(friends) DO(invitations) DO(blocked_users) DO(watched_players) DO(invited_by_message) \
	DO(messages_of_friends) DO(matches) DO(many_sessions) DO(statistics) DO(statistics_with_a_file) DO(rounds) DO(storage) DO(messages) \
	DO(new_content) DO(new_content_elsewhere) DO(update_from_the_disk) DO(update_from_the_disc) DO(teams) DO(questions) DO(single_calls) DO(rare_calls) \
	DO(next_program) DO(all_services) DO(ticket_messages) DO(second_player_joins) DO(spoken_messages) \
	DO(answers_to_invitations) DO(too_early) DO(next_evening) DO(account_on_a_memory_unit) DO(folder_and_back) DO(storage_of_a_team) \
	DO(coded_values)

#define DECLARATION(name) void name();
#define ROW(name) { #name, name },
FOR_EACH_PROGRAM(DECLARATION)
extern const s_program g_more_programs[] = { FOR_EACH_PROGRAM(ROW) { 0, 0 } };
