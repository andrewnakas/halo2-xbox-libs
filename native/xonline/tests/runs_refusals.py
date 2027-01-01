"""Runs with selected failures. The online library can be refused an allocation, the hard disk refuses a request, or a service refuses one, is
late, or says nothing. The programs are those of other runs, and what they see differs. Each run still checks for stops, missed packet events and
programs that did not finish. The log is compared with the original."""
import runs_friends
import runs_matches
import runs_messages
import runs_questions
import runs_rounds
import runs_signing_in
import runs_single_calls
import runs_statistics
import runs_storage
import runs_teams
import runs_updates
from consoles import Failed, Runs
from online_world import ServiceHost
from streams import Answer
from world import World

run = Runs()
# For each program some of its requests by their numbers: those after which the library does something that it does after no other. With a few that are not
# here the original does not come to an end
WITHOUT_MEMORY = {'signing_in': (1, 2, 14, 21, 22, 34, 35, 44, 62, 65, 74), 'second_player_joins': (50,), 'home_router': (29,), 'friends': (75,),
                  'invitations': (59, 67, 71), 'matches': (50,), 'messages': (47, 53, 57, 58, 68), 'teams': (55, 56, 62, 67, 69, 71, 73, 76),
                  'storage_of_a_team': (55, 56), 'statistics_with_a_file': (59,), 'folder_and_back': (47,)}
BAD_DISK = {'signing_in': (7, 13), 'invitations': (41, 43), 'answers_to_invitations': (41,), 'update_from_the_disk': (8, 11), 'new_content': (10,),
            'single_calls': (44, 52, 54), 'storage_of_a_team': (47,), 'statistics_with_a_file': (79,),
            'folder_and_back': (36, 51, 52, 54, 59, 60, 69, 70, 72, 73, 87, 97)}
# And for each program what the services say to requests with these numbers in place of the right answer, see answer_or_fault
REFUSED, LATE, SILENT = Answer(status=500, lines=['X-Err: 8015C003']), 25, None        # LATE: seconds
BAD_SERVICES = {'friends': ({13: LATE},), 'answers_to_invitations': ({8: REFUSED},), 'messages': ({2: SILENT}, {6: SILENT}),
                'watched_players': ({2: LATE}, dict.fromkeys(range(4, 100), REFUSED)), 'questions': ({8: LATE}, {8: REFUSED, 9: REFUSED}),
                'teams': tuple({number: REFUSED} for number in (3, 5, 7, 9)), 'matches': ({2: REFUSED}, {4: REFUSED}), 'rounds': ({2: REFUSED}, {3: REFUSED}),
                'statistics': tuple({number: REFUSED} for number in (2, 3, 5)), 'storage': tuple({number: REFUSED} for number in (2, 3, 4, 6))}
SUBJECTS = (runs_signing_in, runs_friends, runs_matches, runs_messages, runs_teams, runs_storage, runs_single_calls, runs_statistics, runs_questions,
            runs_rounds, runs_updates)
OTHER_RUNS = {name: own for subject in SUBJECTS for name, own in subject.run.items()}


def with_failures(name, failures, ending):
    """Makes the run in which the program `name` runs once for each of these failures. Each is a pair: what is different at the console, see setup_record, and
    the faults of the services. ending: of the name of the run."""
    def run_with_failures(t):
        play = OTHER_RUNS[name]
        log, t.name, t.left_behind = [], name, None            # what the library loses then differs, as in the original
        for console, services in failures:
            t.world.close()
            t.world, t.common, ServiceHost.faults = World(), console, services
            try:
                play(t)
            except (Failed, KeyError):                         # the run misses something, such as a file at the server
                pass
            finally:
                ServiceHost.faults = {}
            t.left_behind = None
            t.finish()
            log += [(0, 'a', 'N', f'---- {name}: {console or list(services)}'), *t.world.log]
        t.world.log = log
    run_with_failures.__name__ = f'{name}_{ending}'
    run_with_failures.__doc__ = f'The program {name}, {len(failures)} times, each time with another failure.'
    run(run_with_failures)


for program, requests in WITHOUT_MEMORY.items():
    with_failures(program, [({'memory_refused': number}, {}) for number in requests], 'without_memory')
for program, requests in BAD_DISK.items():
    with_failures(program, [({'disk_refused': number}, {}) for number in requests], 'on_a_bad_disk')
for program, answers in BAD_SERVICES.items():
    with_failures(program, [({}, faults) for faults in answers], 'with_bad_services')


# as in test_xonline.py
FAULTS = [
    ('match.cpp', 'memory_free((*out)->body, k_match_body_tag);', ';',
     'when there is no memory for the answer of the match server, that for the question is lost'),
    ('transfer.cpp', 'transfer->result = HRESULT_FROM_WIN32(error);', 'transfer->result = k_online_done;', 'what the disk has refused counts as done'),
    ('friends_start.cpp', 'sizeof(s_leave_body), k_friends_body_tag);\n\tif (task->body == 0)\n\t{\n\t\tresult = E_OUTOFMEMORY;',
     'sizeof(s_leave_body), k_friends_body_tag);\n\tif (task->body == 0)\n\t{\n\t\tresult = 0;',
     'when there is no memory for the second player, the game hears that this one has joined'),
    ('console_ticket.cpp', '\t\tresult = k_online_no_memory;\n\t\tgoto done;\n\t}\n\ttask_init(task);', '\t\tresult = 0;\n\t\tgoto done;\n\t}\n\ttask_init(task);',
     'without memory for the question for a ticket the logon waits for its answer all the same'),
    ('teams_info.cpp', 'if (task == 0)\n\t\tresult = E_OUTOFMEMORY;', 'if (task == 0)\n\t\tresult = 0;', 'a file of a team is stored although nobody knows the teams'),
    ('storage_download.cpp', 'memory_free_untagged(task);\ndone:', ';\ndone:', 'a download that cannot begin for want of memory keeps what it had got of it'),
    ('content_hash.cpp', 'failed:\n\treturn INVALID_HANDLE_VALUE;', 'failed:\n\treturn 0;', 'a folder is stored with a signature for which there was no memory'),
    ('cache_tasks.cpp', '\t\tthis->result = result;\n\t\tstate = k_state_done;\n\t\ttransfer = 0;\n\t}\n\treturn result;', '\t\ttransfer = 0;\n\t}\n\treturn 0;',
     'the disk refuses an invitation, and the library goes on as if it had been written'),
    ('package_steps.cpp', '\t\tresult = HRESULT_FROM_WIN32(GetLastError());\n\t\tgoto done;\n\t}\n\tpackage->next_state = k_package_state_receive_head;',
     '\t\tgoto done;\n\t}\n\tpackage->next_state = k_package_state_receive_head;', 'the download into a file that cannot be made never ends'),
    ('friends_entries.cpp', 'list->entries[i - 1] = list->entries[i];', ';', 'the last friend of the list goes in the place of the one who was removed'),
    ('web_request_head.cpp', "digit -= 'A' - 10;", "digit -= 'A';", 'an error of a service whose number has a capital letter becomes another one'),
    ('message_list.cpp', '\t\ttask_close(list->task);\n', '', 'the question for the messages of a player who has left goes on'),
    ('xnet/sockets.cpp', '\t\tif (first == 0)\n\t\t\tbreak;\n\t\tsocket_close(first, 1);', '\t\tbreak;',
     'after many refused requests there is no place for a new connection, though some of the old ones are about to end'),
    ('title_names.cpp', '\t{\n\t\tclose_file_and_request(this);\n\t\tcurrent = 0;', '\t{\n\t\tcurrent = 0;',
     'the question for the name of a game goes on after the game has given it up'),
]
