"""The network library: what is on the cable around the consoles, what happens to the packets, and what the consoles have to notice. The programs that
they run are in native/xnet/programs, under the same names if a run does not name another one. A console takes packets from the cable with a driver of ours;
with chip=True it has a network chip (native/xnet/console/made_up_chip.cpp), and the library drives that itself."""
import hashlib
import struct

from ciphers import cipher
from consoles import Consoles, Failed, Runs, mac
from machines import (ACK, DISCOVER, EVERYBODY, IP, NAK, OFFER, OPTIONS, REQUEST, DhcpServer, NameServer, Neighbor, Router, address as to_bytes, checksum,
                      dhcp_options, ip_packet)
from online_service import ALIVE, CLOSE, PASS_ON, PRESENCE, PROBE, HomeRouter, Internet, Server
from ppp_server import PppServer
import trouble_runs
from world import SECOND

run = Runs()


# ---- the address

@run
def address(t):
    """Nobody answers the first console: it chooses an address of its own. The second one has no cable, and its search ends at once, with an error."""
    t.console('a')
    t.console('b', cable=1, cable_in=False)
    t.run(60)
    t.expect('a', 'address 169.254.243.82, mask 255.255.0.0, router 0.0.0.0', 'stopped; blocks of memory still in use: 0')
    t.expect('b', 'address 0.0.0.0', 'still in use: 0')


SAME_LEASE = 'address 192.0.2.1, mask 255.255.255.0, router 192.0.2.254, name server 192.0.2.53'


def dhcp_kinds(t, name):
    """The kinds of the DHCP messages that a machine has sent: the first option of each, behind 42 bytes of heads."""
    return [data[42 + OPTIONS + 2] for _, data in t.packets(name, lambda frame: frame[23] == 17 and frame[34:36] in (b'\0\x43', b'\0\x44'))]


@run
def lease(t):
    """A DHCP server lends an address for 20 minutes, and the console renews it after ten. The first offer is lost."""
    t.world.add_machine(DhcpServer(mac(67), ['192.0.2.1']))
    t.world.fate('dhcp server', 'L.........')
    t.console('a')
    t.run(900)
    # 20 minutes are too few to be kept on the disk, so after the new start it asks from the beginning
    t.expect('a', SAME_LEASE, 'still in use: 0', SAME_LEASE, SAME_LEASE, 'still in use: 0')
    # DHCP option 55 requests the mask, routers and name servers. Option 61 identifies the Ethernet client.
    packets = t.packets('a', lambda f: f[23] == 17 and f[34:38] == b'\0D\0C')
    if len(packets) != 6:
        raise Failed(f'expected six DHCP packets from port 68 to 67, got {len(packets)}')
    for _, frame in packets:
        options = dhcp_options(frame[42:])
        if options.get(55) != bytes([1, 3, 6]) or options.get(61) != b'\x01' + mac(1):
            raise Failed('wrong parameter list or client identifier')
    if dhcp_kinds(t, 'a') != [DISCOVER, DISCOVER, REQUEST, DISCOVER, REQUEST, REQUEST]:
        raise Failed(f'the console has sent {dhcp_kinds(t, "a")}')


@run
def lease_ends(t):
    """The server falls silent. Halfway through the lease the console asks for more time. Retries halve the time to rebinding or expiry,
    subject to a minimum interval and the deadline. At rebinding the console asks everybody.
    When the 20 minutes are over it has no address anymore."""
    t.world.add_machine(DhcpServer(mac(67), ['192.0.2.1'], silent_from=60 * SECOND))
    t.console('a')
    t.run(1500)
    t.expect('a', 'address 192.0.2.1,', 'address 0.0.0.0,', 'still in use: 0')


@run
def lease_taken(t):
    """The first address that the server offers is in use already: the console gives it back and gets another one."""
    t.world.add_machine(DhcpServer(mac(67), ['192.0.2.9', '192.0.2.1']))
    t.world.add_machine(Neighbor('neighbor', mac(9), '192.0.2.9'))
    t.console('a', program='address')
    t.run(60)
    t.expect('a', 'address 192.0.2.1,')


@run
def lease_refused(t):
    """A lease was kept, but the server does not know it anymore and refuses: the console asks for a new one."""
    server = DhcpServer(mac(67), ['192.0.2.1'], seconds=20000)
    t.world.add_machine(server)
    t.console('a', program='lease')
    t.world.run(5)
    server.lent, server.offers, server.refuses_old = {}, [bytes([192, 0, 2, 8])], True
    t.run(900)
    t.expect('a', 'address 192.0.2.1,', 'address 192.0.2.8,', 'address 192.0.2.8,')
    if dhcp_kinds(t, 'dhcp server') != [OFFER, ACK, NAK, OFFER, ACK]:
        raise Failed(f'the server has sent {dhcp_kinds(t, "dhcp server")}')


@run
def both_choose(t):
    """Without a server two consoles would choose the same address, because their hardware addresses give the same. One of them gives way."""
    t.console('a', program='address', mac=bytes([0, 0x50, 0xf2, 0, 0, 1]))
    t.console('b', program='address', mac=bytes([0, 0x50, 0xf2, 1, 0, 0]))
    t.run(60)
    chosen = {note.split(',')[0] for note in t.world.notes() if note.startswith('address ')}
    if len(chosen) != 2 or not all(c.startswith('address 169.254.') for c in chosen):
        raise Failed(f'the two have {sorted(chosen)}')


@run
def informed(t):
    """The address is fixed, and the hardware address is another one; a DHCP server only tells the name servers. The console has the network chip."""
    t.world.add_machine(DhcpServer(mac(67), []))
    t.console('a', chip=True)
    t.run(60)
    t.expect('a', 'address 192.0.2.1, mask 255.255.255.0, router 192.0.2.254, name server 192.0.2.53')
    if {data[6:12].hex() for _, data in t.packets('a')} != {'0250f2070707'}:
        raise Failed('the packets do not have the hardware address of the settings')


def echo_request(size):
    message = struct.pack('>BBHHH', 8, 0, 0, 7, 1) + bytes(range(size))
    return message[:2] + struct.pack('>H', checksum(message)) + message[4:]


@run
def tested_address(t):
    """Echo replies preserve the identifier, sequence and data (RFC 792) up to the local limit of 64 data bytes."""
    neighbor, router = Neighbor('neighbor', mac(9), '192.0.2.9'), Neighbor('router', mac(0xfe), '192.0.2.254')
    t.world.add_machine(neighbor)
    t.world.add_machine(router)
    t.console('a')
    t.world.run(15)
    sizes = (0, 1, 32, 63, 64)
    for size in (*sizes, 65, 100):
        frame = neighbor.frame(mac(1), IP, ip_packet(neighbor.address, to_bytes('192.0.2.1'), 1, echo_request(size)))
        t.world.send('neighbor', 0, frame, t.world.time)
    t.run(60)
    answers = t.packets('a', lambda frame: frame[12:14] == b'\x08\x00' and frame[23] == 1)
    replies = [frame[34:14 + int.from_bytes(frame[16:18], 'big')] for _, frame in answers]
    expected = [struct.pack('>HH', 7, 1) + bytes(range(size)) for size in sizes]
    if [r[4:] for r in replies] != expected or any(r[:2] != b'\0\0' or checksum(r) for r in replies):
        raise Failed(f'wrong echo replies, sizes {[len(r) - 8 for r in replies]}')


@run
def redirect(t):
    """The router says that another one is better for an address: the next packets go there."""
    better = Neighbor('better router', mac(0xfd), '192.0.2.253')

    class OldRouter(Neighbor):
        def receive_ip(self, frame, time):
            if frame[:6] != self.mac:
                return []
            inner = frame[14:14 + 28]
            message = struct.pack('>BBH4s', 5, 1, 0, better.address) + inner
            message = message[:2] + struct.pack('>H', checksum(message)) + message[4:]
            return [(self, self.frame(frame[6:12], IP, ip_packet(self.address, frame[26:30], 1, message)))]
    t.world.add_machine(OldRouter('router', mac(0xfe), '192.0.2.254'))
    t.world.add_machine(better)
    t.console('a')
    t.run(60)
    went = [data[:6] for _, data in t.packets('a', lambda frame: frame[12:14] == b'\x08\x00' and frame[:6] != EVERYBODY)]
    if went != [mac(0xfe), mac(0xfd), mac(0xfd)]:
        raise Failed('the packets went to ' + ', '.join(m.hex(':') for m in went))


# ---- PPP over Ethernet

NAMES = {'console.example': ['192.0.2.1', '192.0.2.2'], 'alias.example': 'console.example'}


@run
def ppp(t):
    """A connection by PPP over Ethernet: the server, a session, options, a digest of the password, the address; then a name, and signs of life."""
    t.world.add_machine(PppServer(mac(80), {'player': 'made up'}, NAMES))
    t.console('a')
    t.run(400)
    t.expect('a', 'address 203.0.113.7, mask 0.0.0.0, router 0.0.0.0, name server 203.0.113.53', 'console.example: status 0, 2 addresses, 192.0.2.1',
             'after 5 minutes: 203.0.113.7', 'still in use: 0')


@run
def ppp_plain_password(t):
    """The same with a server that wants the password as it is. One message in ten is lost on both sides."""
    t.world.fate('a', '...L......')
    t.world.fate('ppp server', '.....L....')
    t.world.add_machine(PppServer(mac(80), {'player': 'made up'}, NAMES, plain=True))
    t.console('a', program='ppp')
    t.run(500)
    t.expect('a', 'address 203.0.113.7,', 'after 5 minutes: 203.0.113.7')


@run
def ppp_server_gone(t):
    """The server goes silent at 100 seconds. The console checks for signs of life and loses its address between minutes three and four."""
    t.world.add_machine(PppServer(mac(80), {'player': 'made up'}, NAMES, silent_after=100 * SECOND))
    t.console('a', program='ppp')
    t.run(500)
    t.expect('a', 'address 203.0.113.7,', 'after 3 minutes: 203.0.113.7', 'after 4 minutes: 0.0.0.0')


@run
def ppp_offers(t):
    """Only a list of the servers. The library keeps some names of services, each up to a longest length."""
    server = PppServer(mac(80), {}, NAMES)
    server.more_services = [(bytes(range(97, 123)) * 3)[:length] for length in (38, 39, 40, 41)]
    t.world.add_machine(server)
    t.console('a')
    t.run(100)
    t.expect('a', '1 offers', "services, ''", "and 'abcdefgh")


# ---- datagrams

def check_transport(t, protocol, port):
    """Check both directions on the wire, even when both consoles agree on a wrong packet."""
    for name in ('a', 'b'):
        packets = t.packets(name, lambda f: f[12:14] == b'\x08\x00' and f[23] == protocol)
        if not packets:
            raise Failed(f'{name} sent no packets for IP protocol {protocol}')
        for _, frame in packets:
            size = int.from_bytes(frame[16:18], 'big')
            head = frame[14:14 + 4 * (frame[14] & 15)]
            body = frame[14 + len(head):14 + size]
            if len(head) + len(body) != size or checksum(head):
                raise Failed(f'{name} sent a wrong IP length or checksum')
            pseudo = head[12:20] + struct.pack('>HH', protocol, len(body))
            if checksum(pseudo + body):
                raise Failed(f'{name} sent a wrong transport checksum')
            source, target = struct.unpack_from('>HH', body)
            if (source if name == 'a' else target) != port or (protocol == 17 and (source != target or int.from_bytes(body[4:6], 'big') != len(body))):
                raise Failed(f'{name} sent from {source} to {target} with {len(body)} bytes')


@run
def datagrams(t):
    """The two consoles find each other by ARP, and datagrams go both ways."""
    t.two()
    t.run(60)
    check_transport(t, 17, 5000)
    t.expect('b', "'to myself' from port 5000", 'so many come as they were sent: 32', "'one' from port 5000", "'two' from port 5000",
             'the largest one: 1364', '1364 bytes come back, equal: 1', 'one byte more: -1, error 10040', 'an empty one: 0', 'it comes back: 0',
             'nothing received, error 10060')


@run
def datagrams_out_of_order(t):
    """'one' comes late and 'two' twice. The library does nothing about it: the program gets what comes, as it comes."""
    t.world.fate('b', '..SD................')
    t.two(program='datagrams')
    t.run(60)
    t.expect('a', *['3 bytes from 192.0.2.2'] * 3)
    t.expect('b', "'two' from port 5000", "'two' from port 5000")


def two_networks(t):
    """Two consoles, each behind a router of its own."""
    near = Router('router', mac(0xfe), '192.0.2.254', 0)
    far = Router('far router', mac(0xfd), '198.51.100.254', 1)
    near.other_side, far.other_side = far, near
    t.world.add_machine(near)
    t.world.add_machine(far)
    t.console('a', 0)
    t.console('b', 1, cable=1)


@run
def router(t):
    """The second console is in another network. The router passes the packets on, and cuts the large ones into pieces, which come in the wrong order."""
    two_networks(t)
    t.run(60)
    t.expect('a', '1300 bytes from 198.51.100.2')
    t.expect('b', '1300 bytes come back from 192.0.2.1, equal: 1')


@run
def broadcast(t):
    """A datagram to everybody, protected and not."""
    t.two()
    t.run(60)
    t.expect('a', 'sendto gives -1, error 10013')
    t.expect('b', "'to everybody' from port 1001", "'to everybody, plain' from port 5001")


# ---- streams

GOOD = '10000 bytes sent and 10000 received, 0 of them wrong'


@run
def stream(t):
    """Ten thousand bytes each way; the console that has connected closes first."""
    t.two()
    t.run(200)
    check_transport(t, 6, 6000)
    t.expect('a', 'a connection from 192.0.2.2', GOOD, 'the other side has closed: 0', 'closes, too: 0', 'still in use: 0')
    t.expect('b', 'connected', GOOD, 'closes: 0', 'the other side has closed, too: 0', 'still in use: 0')


@run
def stream_with_losses(t):
    """The same stream on a bad cable: packets are lost, come twice, or late."""
    t.world.fate('a', '......L....D......S..L')
    t.world.fate('b', '....D.....L..S.........L...L')
    t.two(program='stream')
    t.run(300)
    t.expect('a', GOOD, 'the other side has closed: 0', 'still in use: 0')
    t.expect('b', GOOD, 'the other side has closed, too: 0', 'still in use: 0')


@run
def long_stream(t):
    """150,000 bytes each way, between consoles with the network chip. Single losses are repeated early, and after an outage of 14 packets the streams begin
    slowly again."""
    t.world.fate('a', '.' * 30 + 'L' + '.' * 41 + 'S' + '.' * 12 + 'LL' + '.' * 60 + 'L' * 14 + '.' * 400)
    t.world.fate('b', '.' * 25 + 'L' + '.' * 33 + 'D' + '.' * 17 + 'L.L' + '.' * 80 + 'L' * 14 + '.' * 400)
    t.two(chip=True)
    t.run(600)
    for name in 'ab':
        t.expect(name, '150000 bytes sent and 150000 received, 0 of them wrong', 'still in use: 0')


@run
def stream_when_counters_wrap(t):
    """The clock of milliseconds starts over at 0 after 49.7 days; here it wraps during the wait after the stream closes.
    The console that accepted the connection closes first."""
    t.world.fate('b', '......L....')
    t.two(program='stream_ended_by_first', first_tick=0xffffffff - 1500)
    t.run(300)
    t.expect('a', GOOD, 'closes: 0', 'the other side has closed, too: 0')
    t.expect('b', GOOD, 'the other side has closed: 0', 'closes, too: 0')


@run
def unanswered_syn(t):
    """A peer that answers ARP alone leaves connect waiting until the 30 second deadline."""
    t.world.add_machine(Neighbor('quiet', mac(9), '192.0.2.1'))
    t.console('b', 1, program='stream')
    t.run(150)
    t.expect('b', 'connect: error 10060', 'still in use: 0')
    syns = t.packets('b', lambda f: f[12:14] == b'\x08\x00' and f[23] == 6 and f[47] & 2)
    ends = [time for time, who, kind, text in t.world.log if who == 'b' and kind == 'N' and 'connect: error' in text]
    if not syns or not ends or abs(ends[0] - syns[0][0] - 30 * SECOND) > SECOND / 5:
        raise Failed(f'SYN times {[time for time, _ in syns]}, timeout {ends}')


@run
def one_way_stream(t):
    """The receive window rounds up to whole segments. A late reader still gets all 40,000 bytes."""
    t.two()
    t.run(100)
    # RFC 2988 gives means 8, 9, 8 ticks and deviations 4, 5, 5.75. The log uses eighths and quarters.
    t.expect('a', 'RTT 8: 64 16 24', 'RTT 16: 72 20 29', 'RTT 1: 64 23 31')
    for name, window in (('a', 13040), ('b', 14344)):
        syns = t.packets(name, lambda f: f[12:14] == b'\x08\x00' and f[23] == 6 and f[47] & 2)
        # MSS option 2, length 4, 1304 bytes. The two buffers request 10 segments and 10 segments plus one byte.
        if not syns or any(f[46] >> 4 != 6 or f[54:58] != b'\x02\x04\x05\x18' or int.from_bytes(f[48:50], 'big') != window for _, f in syns):
            raise Failed(f'{name} advertised {[f[46:58].hex() for _, f in syns]}')
    t.expect('a', 'select: 1', '40000 bytes received', 'still in use: 0')
    t.expect('b', '40000 bytes sent', 'closes: 0', 'still in use: 0')


# ---- channels

OPENED = ("'hello' from port 1000", 'the same key: 1, state 2', "'here I am' from port 1000", 'state at the end: 3', 'XNetUnregisterKey: 0',
          'still in use: 0')
ANSWERED = ('an announcement: 60', 'state before: 0', 'state now: 1', "'welcome' from port 1000", 'from the same: 1, state 2', "'a longer text",
            'XNetUnregisterInAddr: 0', 'state: 3', 'still in use: 0')


def is_open_message(kind):
    """A test for packets: a message of this kind outside of a channel (k_message_... in xnet.h)."""
    return lambda frame: frame[12:14] == b'\x08\x00' and frame[23] == 17 and frame[42:48] == bytes(4) + struct.pack('<H', kind)


ASK, ANSWER = 0x5800, 0x5801


@run
def secure(t):
    """The secure session: a key, the channel, datagrams through it, signs of life, and the end."""
    t.two()
    t.run(100)
    t.expect('a', *OPENED)
    t.expect('b', *ANSWERED)
    if len(t.packets('b', is_open_message(ASK))) != 1 or len(t.packets('a', is_open_message(ANSWER))) != 1:
        raise Failed('a channel needs one question and one answer')


def secure_with(t, row_of_a='.', row_of_b='.'):
    """The secure session, with rows that begin after the announcement."""
    t.two(program='secure')
    t.world.run(0.4)
    t.world.fate('a', '.' + row_of_a)
    t.world.fate('b', row_of_b)
    t.run(100)
    t.expect('a', *OPENED)
    t.expect('b', *ANSWERED)
    return len(t.packets('b', is_open_message(ASK))), len(t.packets('a', is_open_message(ANSWER)))


@run
def secure_question_lost(t):
    """The first message is lost: the console repeats it after a second. The answer comes twice, and the second one changes nothing."""
    if secure_with(t, row_of_a='D..........', row_of_b='L..........') != (2, 1):
        raise Failed('the question should go out twice')


@run
def secure_answer_lost(t):
    """The answer is lost: the question comes again, and the same answer goes out once more."""
    asked, answered = secure_with(t, row_of_a='L..........')
    if asked < 2 or answered < 2:
        raise Failed(f'{asked} questions, {answered} answers')


@run
def secure_stream_with_losses(t):
    """A repeated packet of a protected stream gets a new number and is encrypted anew."""
    t.world.fate('a', '......L....D......S..L')
    t.world.fate('b', '....D.....L..S.........L...L')
    t.two(program='secure_stream')
    t.run(300)
    t.expect('a', GOOD, 'still in use: 0')
    t.expect('b', GOOD, 'still in use: 0')


@run
def split(t):
    """Datagrams with a part that everybody can read."""
    t.two()
    t.run(60)
    t.expect('a', '32 bytes, 11 of them secret, equal: 1', '32 bytes, 0 of them secret, equal: 1', '32 bytes, 30 of them secret, equal: 1',
             '32 bytes, 8 of them secret, equal: 1')


@run
def many_packets(t):
    """Datagrams whose numbers pass 65,536, and of which so many are lost in a row that the console has to move on the 32 bits by which it knows what has come: by
    one less than all of them, by all, by nearly twice as many, and by more."""
    gaps = 30, 31, 32, 61, 62, 63, 64
    t.two()
    t.world.run(1.2)
    t.world.fate('b', '.' * 20 + ''.join('L' * gap + '...' for gap in gaps) + '.' * 200)
    t.run(60)
    t.expect('a', 'after ', f'{400 - sum(gaps)} have come', 'still in use: 0')
    t.expect('b', 'still in use: 0')


@run
def shut_down(t):
    """Two consoles have a channel, and one of them is switched off. The other one learns it from its last packet, long before lost_time is over."""
    t.two()
    t.run(30)
    t.expect('a', 'state: 2', 'a second later: 3', 'still in use: 0')
    t.expect('b', 'state: 2', 'still in use: 0')


@run
def match(t):
    """Two consoles in a match, until the cable of one is pulled out. A minute after the last datagram (lost_time in start_parameters.h) the channel counts as
    closed. The datagrams that have come are the 90 of the first three seconds and one more."""
    t.two()
    t.world.run(4)
    t.world.cable('b', False)
    t.run(200)
    for name in 'ab':
        t.expect(name, 'XNetConnect: 0', 'state: 1 in picture 0, 0 datagrams', 'state: 2 in picture 1', 'state: 3 in picture 1976, 91 datagrams')


@run
def nobody_answers(t):
    """The other console of a match is not there. The library asks for it, and ten times more, one second apart (connect_tries and connect_seconds in
    start_parameters.h). Then the channel counts as closed: far sooner than one that has been open."""
    t.two(program='match')
    t.world.cable('b', False)
    t.run(200)
    for name in 'ab':
        t.expect(name, 'XNetConnect: 0', 'state: 1 in picture 0, 0 datagrams', 'state: 3 in picture 334, 0 datagrams')


@run
def back_again(t):
    """The power of one console of a match goes, and ten seconds later the console is on again and asks for a channel. The other one still has the old
    channel, and gives it up as soon as the question comes: its program need not wait until lost_time is over to see that this is a new beginning."""
    t.two(program='match')
    t.console('b again', 1, mac=mac(2))
    t.world.run(4)
    t.world.switch_off('b')
    t.run(200)
    t.expect('a', 'state: 2 in picture 1', 'state: 3 in picture 425, 91 datagrams')
    # the program of a ends there, as in every match, and says so
    t.expect('b again', 'XNetConnect: 0', 'state: 1 in picture 0, 0 datagrams', 'state: 3 in picture 1')


# ---- names, waiting, probes, the cable

@run
def names(t):
    """RFC 1035 compression pointers use 14 bits. The last alias starts past byte 255 of the reply."""
    long_name = '.'.join(['x' * 55] * 4)
    names = {**NAMES, 'alias.example': long_name, long_name: 'console.example', 'mistake.example': ['192.0.2.3']}
    t.world.add_machine(NameServer(mac(53), names, silent=['silence.example'], mistaken=['mistake.example']))
    t.console('a')
    t.world.fate('a', '...L..............')
    t.run(120)
    # Each new question gets its own ID, even when the name server stays silent.
    queries = t.packets('a', lambda f: f[12:14] == b'\x08\x00' and f[23] == 17 and f[36:38] == b'\0\x35')
    if len({f[42:44] for _, f in queries}) < 5:
        raise Failed('fewer than five DNS transaction IDs')
    replies = [frame[42:] for _, frame in t.packets('name server') if frame[54:69].lower() == b'\x05alias\x07example\0']
    if not replies:
        raise Failed('no reply to Alias.Example')
    for reply in replies:
        # The second CNAME points to the long name at 43. Both address records point to its target at 280.
        pointers = [reply[at:at + 2] for at in (268, 297, 313)]
        if reply[280:297] != b'\x07console\x07example\0' or pointers != [struct.pack('>H', 0xc000 | at) for at in (43, 280, 280)]:
            raise Failed('wrong DNS compression pointer in the reply to Alias.Example')
    t.expect('a', 'console.example: status 0, 2 addresses, 192.0.2.1', 'Alias.Example: status 0, 2 addresses, 192.0.2.1',
             'nobody.example: status 11001, 0 addresses', 'silence.example: status 10060, 0 addresses', 'mistake.example: status 10060, 0 addresses', 'no..name: 10014')


@run
def waits(t):
    """All ways to wait for a datagram, or not."""
    t.two()
    t.run(60)
    t.expect('a', 'without waiting: -1, error 10035', 'a request: -1, error 997', 'is it done?: 0, error 996', 'a second one: -1, error 10035',
             'waits for it: 1',
             "'for the request'", 'select, half a second: 0', 'select, five seconds: 1', '10 bytes can be read', "'for select' from port 5000",
             'a request: -1, error 997',
             'canceled: 0', 'its result: 0')


@run
def options(t):
    """Reuse can be turned off and a zero send buffer request leaves one byte on either socket."""
    t.console('a')
    t.run(60)
    t.expect('a', *(f"address of '{text}': 192.0.2.1" for text in ('192.0.2.1', ' 0300.0.0x201 ', '192.513', '0xC0000201')),
             "address of '0': 0.0.0.0", *(f"address of '{text}': 255.255.255.255" for text in ('1..2', '0x', '1.2.3.4.5')))
    # Four bytes for the send timeout. The receive timeout has room for just the low byte of 800.
    t.expect('a', 'getsockopt 4 of the datagrams: 0, size 4, 1', 'getsockopt 20 of the datagrams: 0, size 1, 55555501',
             'getsockopt 1005 of the datagrams: 0, size 4, 2bc', 'getsockopt 1005 of the stream: 0, size 4, 2bc',
             'getsockopt 1006 of the datagrams: 0, size 1, 55555520', 'getsockopt 1006 of the stream: 0, size 1, 55555520',
             'getsockopt 1008 of the datagrams: 0, size 4, 2', 'getsockopt 1008 of the stream: 0, size 4, 1',
             'reset datagrams: reuse 0, send 1', 'reset stream: reuse 0, send 1',
             "13 bytes sent, received 'in two pieces'", 'a part of a datagram: -1, error 10040', 'sendto after that: -1, error 10058',
             'recv after that: -1, error 10058', 'type 0 with protocol 6: 1', 'type 0 with protocol 17: 1',
             'type 1 with protocol 17: 0', 'type 2 with protocol 6: 0', 'still in use: 0')


@run
def probes(t):
    """One console measures the way to the other."""
    t.two()
    t.run(60)
    t.expect('a', 'XNetQosListen: 0', 'XNetQosListen: 0')
    t.expect('b', 'XNetQosLookup: 0', '15 bytes of data', 'XNetQosLookup: 0', '3 received, 15 bytes of data')


@run
def search(t):
    """One console asks three targets at once, as a game does that looks for others: one that answers, and two that do not and are given up after all tries.
    The first two questions are only for the data, of which there are none yet the first time. The last one is given up by the program."""
    t.two()
    t.run(60)
    t.expect('a', 'XNetQosListen: 0', 'without data: 0', 'with data: 0', 'with a rate: 0', 'XNetQosListen: 0')
    given_up = 'target 1: flags 1, 5 sent, 0 received', 'target 2: flags 1, 5 sent, 0 received', 'still pending: 0'
    t.expect('b', 'target 0: flags 3, 1 sent, 0 received, 0 bytes of data', *given_up, 'target 0: flags b, 1 sent, 0 received, 100 bytes of data', *given_up,
             'target 0: flags b, 9 sent, 8 received, 100 bytes of data', *given_up, 'still pending: 1')


def pull_cable(t, **setup):
    """The cable of one console is pulled out for three seconds: the stream goes on afterward."""
    t.two(program='cable', **setup)
    t.world.run(10)
    t.world.cable('b', False)
    t.world.run(3)
    t.world.cable('b', True)
    t.run(120)
    t.expect('a', *(f'the first is {i}' for i in range(40)), 'recv: 0')


@run
def cable(t):
    """The driver of this console throws packets away while the cable is out, as if they had been sent."""
    pull_cable(t)


@run
def cable_of_the_chip(t):
    """The same if the library drives the network chip itself."""
    pull_cable(t, chip=True)


@run
def cable_stays_out(t):
    """The cable is not put in again: sending fails after 16 seconds. The other side only receives, and waits as long as its program lets it."""
    t.two(program='cable')
    t.world.run(10)
    t.world.cable('b', False)
    t.run(400)
    t.expect('b', 'send: -1, error 10060')
    t.expect('a', 'recv: -1, error 10060')


@run
def calculations(t):
    """The functions that only compute, each with many made-up inputs: names, layouts, options, digests, ciphers, keys, memory, routes."""
    t.console('a')
    t.run(60)
    t.expect('a', 'inet_addr("192.0.2.1"): 10200c0', 'MD5 of abc begins with 90015098', 'still in use: 0')


@run
def kernel_ciphers(t):
    """The ciphers and digests that our kernel gives to the library: published examples, and larger inputs that Python computes as well."""
    t.console('a')
    t.run(60)
    data, key, base, exponent, modulus = (bytes(first + 7 * i & 0xff for i in range(size))
                                          for first, size in ((1, 200), (3, 24), (5, 96), (9, 96), (0x8b, 96)))
    key = bytes(b & 0xfe | (bin(b >> 1).count('1') + 1) % 2 for b in key)
    modulus = modulus[:95] + bytes([modulus[95] | 0x80])
    base, exponent, modulus = (int.from_bytes(number, 'little') for number in (base, exponent, modulus))
    # the examples are those of FIPS 180 (SHA-1) and RFC 2202 (HMAC), and two that stand in many textbooks (RC4 and DES)
    t.expect('a', 'SHA-1 of abc: a9993e364706816aba3e25717850c26c9cd0d89d',
             'SHA-1 of 200 bytes: ' + hashlib.sha1(data).hexdigest(),
             'HMAC: effcdf6ae5eb2fa2d27416d5f184df9c259a7c79',
             'RC4: bbf316e8d940af0ad3',
             'DES: 85e813540f0ab405', 'and back: the same',
             'key with odd parity: ' + key.hex(),
             'triple DES of 200 bytes: ' + cipher(True, key, bytes(8), data).hex(), 'and back: the same',
             'power: ' + pow(base, exponent, modulus).to_bytes(96, 'little').hex())


@run
def leftovers(t):
    """What no other run uses: a port that the router passes on, two sockets with one port, sends that wait, select with three sockets, the ring of the
    last packets."""
    t.world.add_machine(DhcpServer(mac(67), ['192.0.2.1'], seconds=20000))
    t.two()
    t.run(60)
    t.expect('a', 'XNetRandom: 10093, XNetConnect: 10093, XNetGetConnectStatus: 3', 'socket: -1', 'its error: 10093',
             'should the router pass on a port? 1, port 3074', 'after network_set_forwarded_port: 0', 'address 192.0.2.1', 'after a new start: 1, port 3080',
             'bind: 0', 'bind: 0', "'for one of two' from port 5010", 'nothing received, error 10060', 'connect: 0', 'nothing received, error 10060',
             "'for one of two' from port 5010", 'connect: 0', "'for one of two' from port 5010", 'nothing received, error 10060',
             'select: 1, 1 in the first set, 0 in the last', 'which one: 0 1 0', '1000 bytes', '1000 bytes', 'still in use: 0')
    t.expect('b', 'WSASendTo: 0', 'WSASendTo: -1, error 997', 'WSASendTo: -1, error 10035', 'sent: 1, 1000 bytes', 'sent: 1, 1000 bytes', 'still in use: 0')


@run
def rare_moments(t):
    """More packets at once than the driver has room for, a network that ends while a packet waits for a neighbor, and a console that shuts down."""
    t.two()
    t.run(60)
    t.expect('a', '60 have come', 'still in use: 0')
    t.expect('b', 'still in use: 0', 'still in use: 0')


@run
def rare_moments_of_the_chip(t):
    """The same with consoles that have the network chip."""
    t.two(program='rare_moments', chip=True)
    t.run(60)
    t.expect('a', '60 have come', 'still in use: 0')
    t.expect('b', 'still in use: 0', 'still in use: 0')


@run
def lost_piece(t):
    """The second console is in another network, and of its large datagram a piece is lost on the way: what has come of it is given up after a minute."""
    two_networks(t)
    t.world.fate('router', '.L................')
    t.run(120)
    t.expect('a', 'missing: 1', 'missing: 0', 'still in use: 0')


# ---- the online service

HOME_ROUTERS = '192.0.2.254', '198.51.100.254'          # their addresses at home


def behind_routers(t, with_challenge=False, direct_key=None, **router):
    """Two servers on the internet, and one or two consoles, each behind a home router. Returns the servers."""
    internet = Internet()
    first = internet.add(Server([PRESENCE], with_challenge), '203.0.113.11')
    second = internet.add(Server([PROBE], direct_key=direct_key), '203.0.113.12')
    for number in range(1 if direct_key else 2):
        t.world.add_machine(internet.add(HomeRouter(f'router {number + 1}', mac(0xf1 + number), HOME_ROUTERS[number], number, **router),
                 f'203.0.113.{number + 1}'))
        t.console('ab'[number], number, cable=number)
    return first, second


@run
def online(t):
    """The logon with a challenge, the test of the router, news about users, a channel between two consoles behind routers, new users."""
    first, second = behind_routers(t, with_challenge=True)
    t.run(200)
    t.world.run(1)                          # the last packets still have to arrive
    for name, port in ('a', 1), ('b', 2):
        t.expect(name, 'logon: state 6', f'the service sees 203.0.113.{port}, port 40001', 'network_test_router: 1', 'a notice comes: 0',
                 'the notice: 101 1234, first 1234',
                 'XNetXnAddrToInAddr: 0', 'network_change_users: 1', 'after that: 6', 'after network_log_off: 0, 3', 'still in use: 0')
    t.expect('a', "'hello' from port 1000", 'from the same: 1', 'its machine has the id 2020202', "'a datagram of about")
    t.expect('b', 'XNetConnect: 0', "'welcome' from port 1000")
    said = [kind for _, kind, _ in first.log]
    if PASS_ON not in said or said.count(CLOSE) != 2:
        raise Failed('the service has passed on no invitation, or the consoles have not said that they go')


@run
def online_with_losses(t):
    """The same, but the question for the router is lost, the one for the channel comes twice, and the answer to that is lost."""
    t.world.fate('a', '.L' + '.' * 50)
    t.world.fate('router 1', '......D' + '.' * 50)
    t.world.fate('router 2', '......L' + '.' * 50)
    t.name = 'online'
    behind_routers(t)
    t.run(200)
    t.expect('a', 'logon: state 6', "'hello' from port 1000", 'after that: 6', 'still in use: 0')
    t.expect('b', 'logon: state 6', "'welcome' from port 1000", 'after that: 6', 'still in use: 0')


def router_tests_with(t, one, two, address='203.0.113.1', echoes=True, **router):
    """One console that tests its router. address: the one that the servers see; one, two: the result when the console knows only one server, and both. Without
    any server the result is that of a router with many ports, as in the original."""
    t.name, internet = 'router_tests', Internet()
    internet.add(Server([PRESENCE]), '203.0.113.11')
    internet.add(Server([PROBE]), '203.0.113.12').echoes = echoes
    t.world.add_machine(internet.add(HomeRouter('router', mac(0xf1), HOME_ROUTERS[0], 0, **router), address))
    t.console('a')
    t.run(300)
    t.expect('a', *['no server: router 3', f'one server: router {one}', f'two servers: router {two}', f'again: router {two}, asked 1 times'] * 2,
             'still in use: 0')


@run
def router_is_silent(t):
    """The echo does not get through, though the console asks again and again: 2."""
    router_tests_with(t, one=1, two=2, echoes=False)


@run
def router_with_many_ports(t):
    """The router gives the console another port for each server: 3."""
    router_tests_with(t, one=1, two=3, another_port=True)


@run
def no_router(t):
    """The servers see the address that the console has at home: 0."""
    router_tests_with(t, one=0, two=0, address='192.0.2.1')


@run
def online_probes(t):
    """The way to a console behind two routers is measured, and that to the service."""
    behind_routers(t)
    t.run(200)
    t.expect('b', 'XNetQosLookup: 0', '4 received, 15 bytes of data', 'XNetQosServiceLookup: 0', '24 received', 'XNetQosServiceLookup: 0', ' 0 received',
             'still in use: 0')


@run
def direct_server(t):
    """A channel to a server whose key the program knows."""
    _, server = behind_routers(t, direct_key=b'made up'.ljust(16, b'\0'))
    t.run(100)
    t.expect('a', 'XNetTsAddrToInAddr: 0', 'XNetGetConnectStatus: 2', 'XNetGetConnectStatus: 2', 'still in use: 0')
    if [kind for _, kind, _ in server.log][:1] != [ALIVE] or server.log[-1][1] != CLOSE:
        raise Failed('the server has not got what it should')


run.update(trouble_runs.run)
TESTS = Consoles('xnet', run)
LEFT_OUT = 'how long the network waits and how often it tries by default; both sides get numbers of ours, from native/xnet/include/start_parameters.h'
# source file, a text in it, what stands there instead, and what that does. Those with a processor behind them only are faults where an address has
# 64 bits: they are built for it. Some of them go through `size_t`, or the compiler would refuse them
FAULTS = [
    ('channel_packets.cpp', 'channel->received_bits |= 1 << distance;', 'channel->received_bits |= 1;',
     'a packet of a channel that comes twice counts twice'),
    ('channels.cpp', 'if (channel->receive_time <= now - channel->lost_delay)', 'if (channel->send_time <= now - channel->lost_delay)',
     'a channel stays open as long as this console sends, though nothing comes back'),
    ('channel_messages.cpp', '\t\t\t\tchannel_close(channel, k_close_by_stack);\n', '',
     'a console that was off and is on again goes on in its old channel, and the program of the other one does not learn it'),
    ('channels.cpp', '\tchannel->tries--;\n', '', 'a console that does not answer is asked for ever'),
    ('lookup.cpp', 'after = in + 1;', 'after = in;', 'what follows a shortened name in the answer of a name server is read one byte too early'),
    ('tcp_data.cpp', 'socket->congestion_window = socket->send_segment_size;', 'socket->congestion_window = socket->send_segment_size * 2;',
     'after a loss a stream sends two packets at once, not one'),
    ('dhcp.cpp', 'if (host_name[0] != 0)', 'if (0)', 'a DHCP server does not learn the name of the console'),
    ('dhcp.cpp', 'else if (new_address.value != message->your_address || new_mask.value != *mask_option)', 'else if (0)',
     'a lease counts as renewed although the server has confirmed another address'),
    ('chip.cpp', '\tout->address = console.address;\n', '', 'a driver that asks for the address of the console gets none'),
    ('chip.cpp', '\tstack->output_run();\n\tstack->chip_flush();', '\tstack->chip_flush();', 'a console that is switched off does not tell the others'),
    ('ip.cpp', 'SECONDS(parameters.reassembly_seconds)', 'SECONDS(parameters.reassembly_seconds * 2)', 'the pieces of a datagram are kept for two minutes'),
    ('probes.cpp', 'if (target->state != k_target_done)', 'if (target->state == k_target_done)', 'a measurement goes on though its channel has closed'),
    ('channel_packets.cpp', 'sequence = ++channel->sent_count;', 'sequence = channel->sent_count += 2;', 'the packets of a channel have every second number'),
    ('address.cpp', 'dword half = (end - when) / 2;', 'dword half = (end - when) / 3;', 'a lease that nobody renews is asked for again too early'),
    ('tcp_connection.cpp', 'socket->unconfirmed < socket->receive_segment_size * 2', 'socket->unconfirmed < socket->receive_segment_size * 3',
     'only every third full packet of a stream is confirmed at once'),
    ('probe_results.cpp', 'target->received == set->wanted_count / 2', 'target->received == set->wanted_count / 3',
     'the first result of a measurement comes after a third of the answers, not half'),
    ('probes.cpp', 'target->tries < parameters.probe_tries)', 'target->sent < parameters.probe_tries)',
     'a console that does not answer is given up one try too early'),
    ('probe_listener.cpp', 'if (flags & k_listen_set_rate)', 'if (flags & k_listen_set_data)',
     'a console answers as fast as it likes, not at the rate that the program allows'),
    ('address.cpp', 'if (state_repeats >= parameters.reboot_tries)', 'if (state_repeats >= parameters.reboot_tries + 2)',
     'a server that is gone is asked too often whether the lease of the last time still holds'),
    ('ppp.cpp', 'address_failed(k_link_failed | k_ppp_session_ended);', ';', 'the console goes on after the PPP server has ended the session'),
    ('ppp.cpp', 'link_state |= k_pppoe_other_server;\n\t\t\t\t\treturn;', 'link_state |= k_pppoe_other_server;',
     'a PPP server with another name than that in the settings is taken'),
    ('probes.cpp', 'target->tries < parameters.probe_tries)', 'target->tries <= parameters.probe_tries)',
     'a console that does not answer is measured once more than the parameters allow'),
    ('channels.cpp', 'channel = oldest;\n\t\tif (channel == 0)', 'channel = 0;\n\t\tif (channel == 0)', 'a channel that is closed keeps its place in a full table'),
    ('socket_calls.cpp', 'k_signature_in_use ? WSAEINPROGRESS : WSAENOTSOCK;', 'k_signature_in_use ? WSAENOTSOCK : WSAEINPROGRESS;',
     'whoever uses a closed socket hears that somebody else uses it right now'),
    ('address.cpp', 'if (!server.is_host())', 'if (0)', 'a name server that cannot be is taken from the settings'),
    ('address.cpp', 'if (!((s_ip_address *)&settings->lease_address)->is_host())', 'if (0)', 'a saved lease without an address is good'),
    ('address.cpp', 'if (!is_mask(settings->lease_mask))', 'if (0)', 'a saved lease is good although its mask cannot be'),
    ('address.cpp', 'if (!((s_ip_address *)&settings->lease_server)->is_host())', 'if (0)', 'a saved lease is good although its server cannot be'),
    ('address.cpp', '\t\t\tif (!part->is_host())', '\t\t\tif (0)', 'a saved lease is good although one of its routers or name servers cannot be'),
    ('dhcp.cpp', 'if (search_state != k_search_inform && !((s_ip_address *)&message->your_address)->is_host())', 'if (0)',
     'the console takes an address from a DHCP server that no machine can have'),
    ('dhcp.cpp', '(overload & k_dhcp_overload_file)', '0', 'what a DHCP server writes in the field for a file is not found'),
    ('dhcp.cpp', '(overload & k_dhcp_overload_server_name)', '0', 'what a DHCP server writes in the field for its own name is not found'),
    ('logon.cpp', 'if (stack->router_tries == 0)', 'if (0)', 'a router that lets no echo through is tested for ever'),
    ('tcp_connection.cpp', '\tif (socket->state == k_state_listen)\n\t\treturn NET_ERROR(WSAEINVAL);\n\tif (!(socket->flags & k_socket_bound))',
     '\tif (!(socket->flags & k_socket_bound))', 'a socket that listens can connect to another one'),
    ('ppp.cpp', '\t\t\t\t\t\t\trelay = tag;', '\t\t\t\t\t\t\t;', 'what a relay on the way to a PPP server has added does not go back to it'),
    ('socket_calls.cpp', 'return SHORT_ADDRESS(socket);', 'return (dword)(size_t)socket;', 'the handle of a socket is the lower half of its address', 'x86-64'),
    ('chip.cpp', 'return FROM_SHORT_ADDRESS(byte, block->address - physical_offset);', 'return (byte *)(size_t)(block->address - physical_offset);',
     'what the chip has for the address of a packet is taken for the address itself', 'x86-64'),
    ('tcp_data.cpp', 'segment->start = k_received_header_size;', 'segment->start = 0x14;',
     'the data of a stream is looked for behind a record as short as with 32 bits', 'x86-64'),
    ('socket_calls.cpp', 'buffer.data = (byte *)data;\n\ts_send_request request;', 'buffer.data = (byte *)(size_t)(dword)(size_t)data;\n\ts_send_request request;',
     'of the address of what a program sends only the lower half is kept', 'x86-64'),
    ('socket_calls.cpp', 'request.data = (byte *)data;', 'request.data = FROM_SHORT_ADDRESS(byte, SHORT_ADDRESS(data));',
     'the place where a program wants to receive, here on its stack, gets a number of 32 bits', 'x86-64'),
    ('udp.cpp', 'heap_allocate(total + k_received_header_size, k_received_tag)', 'heap_allocate(total + 0x14, k_received_tag)',
     'the memory for a kept datagram is as small as with 32 bits', 'x86-64'),
    ('ppp.cpp', 'heap_allocate(k_ppp_offers_head_size + parts_size', 'heap_allocate(sizeof(dword) + parts_size',
     'the memory for the offer of a PPP server is as small as with 32 bits', 'x86-64'),
    # where a function gets its arguments as on Windows with 64 bits, and built for that
    ('console/threads.cpp', '__attribute__((sysv_abi)) ', '', 'who changes from one thread to another looks for the stacks in the registers of Linux',
     'x86-64-windows'),
]
