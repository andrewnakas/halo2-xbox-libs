"""The tests of the online library. Here stand the runs in which a program calls single parts of it: which made-up server is there, and what the console
has to find out. The runs of the whole library are in the files runs_*.py, one for each subject. The programs are in native/xonline/programs, under the same
names."""
import datetime
import hashlib

from compare_values import compare_in
from consoles import DATE, Consoles, Failed, Runs, mac
import runs_friends
import runs_matches
import runs_messages
import runs_packages
import runs_questions
import runs_refusals
import runs_rounds
import runs_signing_in
import runs_single_calls
import runs_statistics
import runs_storage
import runs_teams
import runs_ticket_messages
import runs_updates
from packed_file import ALIGNED, PLAIN, VERBATIM, Packer, PackageServer, made_up_file
from texts import TextServer
from ticket_server import CLOCK_IS_WRONG, PREAUTHENTICATION_REQUIRED, TicketServer

SUBJECTS = (runs_signing_in, runs_friends, runs_matches, runs_statistics, runs_rounds, runs_storage, runs_packages, runs_messages, runs_updates, runs_teams,
            runs_questions, runs_single_calls, runs_ticket_messages, runs_refusals)
run = Runs()


@run
def tickets(t):
    """The tickets of a logon: for a user, for the console, for three services and for fourteen; then one is shown to a service."""
    server = TicketServer(mac(88), {'player_one': (0x1001, b'key of the user!'), 'console': (0x2001, b'key of the box!!')},
                          {2: (0, 3074), 0x10001: (0x80150001, 0), 6: (0, 3075), 0x10002: (0, 3076), 14: (0, 9)}, DATE // 10000000 + 3600,
                          {'player_one': [PREAUTHENTICATION_REQUIRED, CLOCK_IS_WRONG]})
    t.world.add_machine(server)
    t.console('a')
    t.run(60)
    if server.wrong:
        raise Failed('the server has found something wrong: ' + '; '.join(server.wrong))
    t.expect('a', 'asks for a user: 0', 'the reply: afff0019, 18 bytes', 'asks for a user: 0', 'the reply: afff0025, 18 bytes', 'asks for a user: 0', 'the reply: 0,',
             'for player_one, a name of kind 1, in TICKETS.EXAMPLE',
             'asks for the console: 0', 'the reply: 0', 'for console, a name of kind 1', 'account 2002, name new name, domain names.example, realm TICKETS.EXAMPLE',
             'asks for the services: 0', 'the reply: 0, status 0, address 192.0.2.88, limits 280400', 'service 6: 0, port 3075', 'service 2: 0, port 3074',
             'service 10001: 80150001, port 0', 'asks for the services: 0', 'the reply: 0', 'service 1: 80150033, port 0', 'service 6: 0, port 3075',
             'service 10001: 80150001, port 0', 'service 10002: 0, port 3076', 'shows the ticket: 0', 'the reply: 0',
             'what the service says: ' + hashlib.sha1(bytes(i * 11 for i in range(20))).hexdigest(), 'still in use: 0')


@run
def router_texts(t):
    """The texts of a home router (UPnP): its answer to the search, its description, the request for a port, and the replies to that."""
    t.world.add_machine(TextServer(mac(88)))
    t.console('a')
    t.run(60)
    bad = '80151918'                        # k_router_error_bad_answer
    t.expect('a', 'answer: 0, port 5678, path /router.xml', 'answer with a name: 0, port 80, path /other.xml', 'answer without a location: ' + bad,
             'answer from elsewhere: ' + bad, 'description: 0, port 6000, path /control, over PPP: 0',
             'description with a path: 0, port 80, path /control/ppp, over PPP: 1', 'description of nothing: ' + bad,
             'the router reads: AddPortMapping of WANPPPConnection: RemoteHost=, ExternalPort=3074, Protocol=UDP, InternalPort=3074, InternalClient=192.0.2.1, '
             'Enabled=1, LeaseDuration=0', 'reply with status 200: 0', 'taken with status 500: 8015191a', 'refused with status 500: ' + bad,
             'reply with status 404: ' + bad, 'another port: ', 'still in use: 0')


@run
def web_heads(t):
    """The first lines of web requests and of their answers (HTTP), also when an answer comes in small pieces."""
    t.world.add_machine(TextServer(mac(88)))
    t.console('a')
    t.run(60)
    first = 'GET /a/file HTTP/1.1, User-Agent: 6/1.00.5849, Content-type: xon/6'
    content = b'twenty bytes of text'
    date = datetime.datetime(1601, 1, 1) + datetime.timedelta(microseconds=DATE // 10)
    t.expect('a', first + ', Host: 192.0.2.9', first + f', If-Range: {date:%a, %d %b %Y %H:%M:%S} GMT, Range: bytes=1234567890-, X-More: something',
             'GET /a/file HTTP/1.0, User-Agent: 6/1.00.5849, Content-type: xon/6, Host: 192.0.2.9',
             'POST /a/page HTTP/1.1, User-Agent: 6/1.00.5849, Content-type: xon/6, Content-Length: 12884901888, X-More: something', 'too little room: 8007007a',
             'good answer: 0, ended 1', 'size 20, is it known: 1', 'the content so far: ' + content.hex(), 'good answer: 0, ended 1', 'size 20, is it known: 1',
             'good answer: 0, ended 1', 'size 12,', 'the reply: ' + content[:8].hex(), 'the content so far: ' + content[8:].hex(),
             'bad answer: 0, ended 1 after 99 bytes, status 500, error 80155234', 'the next call after 1500 milliseconds, flags 23',
             '192.0.2.5:99: 0, 192.0.2.5 port 99', '192.0.2.5: 0, 192.0.2.5 port 3074', '192.0.2.300: 80070035', 'a.name: 80070035', 'still in use: 0')


@run
def packages(t):
    """A packed file, with each kind of block of LZX, is unpacked block by block."""
    plain = made_up_file(5 * 0x8000 + 12345)
    packer = Packer(plain, [(VERBATIM, 40001), (ALIGNED, 30000), (PLAIN, 1001), (VERBATIM, 9), (PLAIN, 50000), (ALIGNED, len(plain) - 121011)], calls=True)
    ways = {(kind, way) for kind in (VERBATIM, ALIGNED) for way in (0, 1, 2, 'far')}
    if ways - packer.used:
        raise Failed(f'the packer has not used all ways to write a distance: {ways - packer.used}')
    t.world.add_machine(PackageServer(mac(88), packer))
    t.console('a')
    t.run(120)
    t.expect('a', '6 blocks, the unpacker is ready: 1', *(f'block {i}: 1, {32768 if i < 5 else 12345} bytes' for i in range(6)),
             'SHA-1 of the whole file: ' + hashlib.sha1(plain).hexdigest(), f'{len(plain)} bytes', 'still in use: 0')


for subject in SUBJECTS:
    run.update(subject.run)


class OnlineConsoles(Consoles):
    """The runs, and before them `values`: all variables that come from the executable, one by one. A run only shows those that a packet or a result depends on."""

    def __init__(self, library, runs):
        super().__init__(library, runs)
        self.parts = ['values', *self.parts]

    def run(self, pool, parts, programs, has_original=True):
        if 'values' in parts:
            waiting = {kind: pool.submit(compare_in, [*runner, program], self.library) for kind, (program, runner) in programs.items()}
            wrong = {kind: result.result() for kind, result in waiting.items()}
            yield 'values', 0, {kind: (not said, said) for kind, said in wrong.items()}
        parts = [part for part in parts if part != 'values']
        if parts:
            yield from super().run(pool, parts, programs, has_original)

    def show(self, name, program):
        if name != 'values':
            return super().show(name, program)
        wrong = compare_in([program], self.library)
        print(wrong or 'all variables have what the original has')
        return not wrong


TESTS = OnlineConsoles('xonline', run)
# source file, a text in it, what stands there instead, and what that does. Those with a processor behind them only are faults where an address has 64 bits
FAULTS = [
    ('xonline/records_from_executable.cpp', 'g_online_match_paths, 3, 0x465500', 'g_online_match_paths, 3, 0x465504', 'each request for a match goes to the page of the next one'),
    ('xonline/from_executable.c', 'g_online_ticket_timeouts, 6, 0x4653d4', 'g_online_ticket_timeouts, 6, 0x4653d0', 'the first answer with a ticket is waited for only a few milliseconds'),
    ('xonline/records_from_executable.cpp', '"pdt"', '"dt"', 'the reader leaves gaps in packed records and refuses the list', 'x86-64'),
    ('xonline/from_executable.c', 'g_asn1_largest_message, 1, 0x466d5c', 'g_asn1_largest_message, 1, 0x466d58', 'a limit that no message comes near is that of something else'),
    ('kerberos_requests.cpp', 'for (j = 0; j < k_long_list_count; j++)', 'for (j = 0; j < k_long_list_count - 1; j++)',
     'the last of the services with long numbers is not looked for in the answer'),
    ('lzx_start.cpp', '} while (covered < size);', '} while (covered <= size);', 'the unpacker counts on more kinds of distances than the packer'),
    ('lzx.cpp', 'else if (0 - address <= unpacker->translated_position)', 'else if (0 - address < unpacker->translated_position)',
     'a call of x86 code to the very end of the file goes elsewhere'),
    ('lzx.cpp', 'if (address < unpacker->translated_size)', 'if (address <= unpacker->translated_size)',
     'a number behind the byte of a call counts as one though it is too large'),
    ('router_text.cpp', "while (*end == ' ' || *end == '\\t')", 'while (0)', 'spaces behind a value of the home router belong to it'),
    ('web_request_head.cpp', 'const char *format = flags & k_get_http_1_0 ?', 'const char *format = 0 ?', 'no request goes out in the older form of HTTP'),
    ('lzx.cpp', 'memcpy((byte *)((size_t)end - k_call_tail)', 'memcpy((byte *)(size_t)(dword)((size_t)end - k_call_tail)',
     'of the address of the last bytes of a block only the lower half is kept', 'x86-64'),
    ('message_small.cpp', '#define k_message_task_head offsetof(s_message_task, data)', '#define k_message_task_head 0x17c',
     'the memory for a message is as small as with 32 bits', 'x86-64'),
    ('message_requests.cpp', 'body->title_id = title_id;\n\t\tbody->flags = messages_draft_get_flags(draft);',
     'body->title_id = title_id;\n\t\tbody->flags = message_task_get_user((s_message_task *)draft);',
     'the flags of an invitation are looked for where a task has its user', 'x86-64'),
    ('web_request_head.cpp', 'k_no_service\n\tword high = version->high;\n\tword low = version->low;\n\tconst char *format = flags & k_get_http_1_0',
     'k_no_service\n\tversion = &g_online_service_versions[service];\n\tword high = version->high;\n\tword low = version->low;\n\tconst char *format = flags & k_get_http_1_0',
     'the number -1, which stands for no service, becomes a very large one', 'x86-64'),
    ('logon_start.cpp', '(sizeof(s_router_task) + 4) ', '0x38f8 ', 'the memory for the talk with a home router is as small as with 32 bits', 'x86-64'),
    ('presence_list.cpp', '(offsetof(s_peer_task, reply_data) + k_news_head + k_news_room + 3 & ~3)', '0x1a50',
     'the memory for the news of watched players is as small as with 32 bits', 'x86-64'),
    *(fault for subject in SUBJECTS for fault in subject.FAULTS)]
