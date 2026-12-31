"""The voice engine with headsets on the made-up USB chip: players hear themselves, two consoles talk with each other, and voice mails are recorded and
played."""
import cmath
import math
import os
import struct
import sys

import build
from runs import Game, runs_into
from usb_console import HEADPHONE, MEMORY_UNIT, MICROPHONE, PAD, port_of, start
from usb_devices import Gamepad, Headset, gamepad_with_sockets
from voice_console import CHAT_ENCODER, FIRST_OF_TITLE, SPURT_TIME, TITLE_METHODS, VoiceConsole, VoiceRuns

sys.path.append(os.path.join(build.HERE, 'xnet', 'tests'))
from consoles import Run  # noqa: E402
from native_console import NativeConsole  # noqa: E402

RUNS = {}
INACTIVE, LOOPBACK, CHAT, MAIL = 'g_inactive_mode_object', 'g_loopback_mode_object', 'g_chat_mode_object', 'g_mail_mode_object'
E_FAIL = 0x80004005
FIRST_BIN = 10                                         # the mix bin of the headphone at port 0; the next ones follow
SPEAKERS, CENTER = 4, 2                                # in place of a port; the mix bin of the center speaker
MUTE, SILENT = 0xffffffff, -10000                      # a priority with which nobody is heard; a volume, in hundredths of a decibel, that nobody hears
RING = 0x1400                                          # bytes: 80 milliseconds of 16000 samples with 32 bits
TALK = 0.4                                             # seconds of talk, then as much silence
PUT_IN, PULLED_OUT = ('headset', 0, 0), ('headset', 0, 1)      # what the title is told of the headset at port 0


run = runs_into(RUNS)                                  # its setup: see UsbChip, SystemKernel, and `real_codecs` in made_up_codecs.py


def voice_of(pitch, starts=0):
    """What a player says: a tone with overtones like a vowel, on and off; `starts`: 1 to begin with the pause. A function of the sample's number.
    Each sample is 2 more than a multiple of 4, and none is near the largest one: so no four bytes of them look like an address, see plain_bytes in runs.py."""
    def sample(number):
        second = number / 16000
        if int(second / TALK) % 2 != starts:
            return 0
        return int(sum(6000 / n * math.sin(2 * math.pi * pitch * n * second) for n in (1, 2, 3, 5))) & ~3 | 2
    return sample


def without_a_pause(number):
    """A voice that goes on and on: a function of the sample's number, as voice_of gives one."""
    return int(6000 * math.sin(2 * math.pi * 200 * number / 16000)) & ~3 | 2


def loudness(data):
    """The mean of the samples without their signs."""
    samples = struct.unpack(f'<{len(data) // 2}h', data[:len(data) // 2 * 2])
    return sum(map(abs, samples)) / max(len(samples), 1)


def strength(data, hertz):
    """How strong a tone of this pitch is in what a headphone has played."""
    samples = struct.unpack(f'<{len(data) // 2}h', data[:len(data) // 2 * 2])
    turn = 2j * math.pi * hertz / 16000
    return abs(sum(value * cmath.exp(turn * i) for i, value in enumerate(samples))) / len(samples)


class Player:
    """A console with headsets at some of its ports, and its voice engine. voices: what is said into each."""

    def __init__(self, g, *voices):
        self.g, self.packets, self.told = g, [], []
        self.ears = [Headset(voice) for voice in voices]
        for port, ear in enumerate(self.ears):
            g.hardware.plug(port_of(port), gamepad_with_sockets(Gamepad(), ear))
        start(g, **{PAD: 4, MEMORY_UNIT: 8, MICROPHONE: 4, HEADPHONE: 4})
        g.wait(1200)
        # the effects of the headphones, as a title finds them in the image that it has loaded into the sound processor
        maps = []
        for port in range(4):
            state = g.place(bytes(0x14) + struct.pack('<II', 0x1400 + 32 * (FIRST_BIN + port), 0) + bytes(0x1c))
            ring = g.place(bytes(RING))
            g.memory.write32(state + 0x20, 0x7fffff)
            g.kernel.effects.append((FIRST_BIN + port, state, ring, RING))
            maps += [0, 0, state, 0x38, 0, 0, ring, RING]
        effects = g.place([4, 0, *maps])
        table = g.place([g.side.callback(FIRST_OF_TITLE + i) for i in range(len(TITLE_METHODS))])
        for i, name in enumerate(TITLE_METHODS):
            g.function(FIRST_OF_TITLE + i, getattr(self, name))
        out = g.place([0])
        g.expect('there is no engine', g.call('XHVEngineCreate', g.place([4, 4, 8, 0, effects, 0, 0, 0, 0]), out) == 0)
        self.engine = g.memory.read32(out)
        g.memory.holds_address(table)
        self.call('SetCallbackInterface', g.place([table]))

    def call(self, name, *arguments):
        return self.g.call('XHVEngine_' + name, self.engine, *arguments)

    # ---- what the engine tells the title

    def packet_ready(self, this, port, size, data):
        self.packets.append((port, self.g.memory.read(data, size)))
        return 0

    def device_changed(self, this, port, event):
        self.told.append(('headset', port, event))
        return 0

    def unknown_08(self, this, *arguments):
        return 0

    def microphone_data(self, this, port, size, data, talking):
        return 0

    def mail_recorded(self, this, port, duration, size):
        self.told.append(('recorded', port, duration, size))
        return 0

    def mail_stopped(self, this, port):
        self.told.append(('stopped', port))
        return 0

    # ---- what the title does

    def enter(self, mode):
        """Makes a mode usable and puts all players into it. A mode has to be there before the first player."""
        mode = self.g.variable(mode)
        self.g.expect('the mode cannot be used', self.call('EnableProcessingMode', mode) == 0)
        for port in range(len(self.ears)):
            self.g.expect('nobody can be there', self.call('RegisterLocalTalker', port) == 0)
            self.g.expect('nobody can enter the mode', self.call('SetProcessingMode', port, mode) == 0)

    def know(self, number):
        """Another player is heard in all headphones here. number: of their account."""
        xuid = number, 0x9000000, 0                    # three words: the number with 64 bits, and flags
        self.g.expect('nobody new', self.call('RegisterRemoteTalker', *xuid) == 0)
        for port in range(len(self.ears)):
            self.g.expect('not in this headphone', self.call('SetPlaybackPriority', *xuid, port, 0) == 0)
        return xuid

    def frame(self):
        """20 milliseconds pass."""
        self.g.wait(20)
        self.call('DoWork')

    def heard(self, port=0):
        """How loud the headphone was in each 100 milliseconds."""
        data = self.ears[port].heard
        return [round(loudness(data[at:at + 3200])) for at in range(0, len(data) - 3199, 3200)]

    def end(self):
        self.g.expect('somebody still has it', self.call('Release') == 0)


@run
def loopback(g):
    """A player hears themselves."""
    player = Player(g, voice_of(200))
    player.enter(LOOPBACK)
    for _ in range(100):
        player.frame()
    g.expect(f'the headphone plays {player.heard()}', max(player.heard()) > 2000 and min(player.heard()[2:]) == 0)
    player.end()


def another_console(g):
    """A second console, which writes into the same list."""
    return Game(g.name, g.make_console, **g.setup)


class Cable:
    """Between two consoles. Each packet takes its time; `lost` says which do not arrive, by their number."""

    def __init__(self, delay=60, spread=0, lost=()):
        self.delay, self.spread, self.lost, self.count, self.under_way = delay, spread, lost, 0, []

    def send(self, now, to, data):
        self.count += 1
        if self.count not in self.lost:
            self.under_way.append((now + self.delay + self.count * 37 % (self.spread + 1), self.count, to, data))

    def arrivals(self, now):
        come = sorted(packet for packet in self.under_way if packet[0] <= now)
        self.under_way = [packet for packet in self.under_way if packet[0] > now]
        return [(to, data) for _, _, to, data in come]


class NetworkCable:
    """The same with the network library: two consoles more, at the made-up cable of native/xnet, open a secure channel, and each packet goes through it as a
    datagram of its own. That library is the same for all builds of this one: it belongs to the world here, and native/xnet/tests compares it with the
    original."""

    def __init__(self, fates=('.', '.')):
        """fates: what happens to the packets of each console, see world.py: S comes late, D comes twice, L is lost."""
        program = build.build_to_compare_with('xnet')
        self.net = Run('voices', lambda name: NativeConsole(program))
        self.net.two()
        self.net.world.run(2)                          # until the channel is open
        for name, fate in zip('ab', fates):
            self.net.world.fate(name, fate)
        self.start, self.seen = self.net.world.time, len(self.net.world.log)

    def send(self, now, to, data):
        self.net.world.give('ab'[1 - to[0]], bytes([to[1]]) + data)

    def arrivals(self, now):
        world = self.net.world
        world.run((self.start + now * 10000 - world.time) / 1e7)
        new, self.seen = world.log[self.seen:], len(world.log)
        come = [('ab'.index(who), bytes.fromhex(text.split(': ')[1])) for _, who, kind, text in new if kind == 'N' and text.startswith('a voice: ')]
        return [((who, piece[0]), piece[1:]) for who, piece in come]

    def close(self):
        for name in 'ab':
            self.net.world.give(name, b'')
        self.net.run(20)
        self.net.finish()                              # both programs have ended, and nothing is left in memory
        self.net.world.close()


def talk(g, cable, seconds, players=((voice_of(200),), (voice_of(310, 1),)), at=lambda frame, consoles: None):
    """Two consoles talk with each other. Returns the players of each."""
    games = [g, another_console(g)]
    consoles = [Player(game, *voices) for game, voices in zip(games, players)]
    known = []
    for i, console in enumerate(consoles):
        console.enter(CHAT)
        console.call('SetMaxPlaybackStreamsCount', 4)
        known.append([console.know(100 * (2 - i) + port) for port in range(len(players[1 - i]))])
    for frame in range(int(seconds * 50)):
        at(frame, consoles)
        for i, console in enumerate(consoles):
            console.frame()
            for port, data in console.packets:
                cable.send(20 * frame, (1 - i, port), data)
            console.packets.clear()
        for (i, port), data in cable.arrivals(20 * frame):
            consoles[i].call('SubmitIncomingVoicePacket', *known[i][port], data, len(data))
        for i, console in enumerate(consoles):
            for xuid in known[i]:
                console.call('IsTalking', *xuid)
    for console in consoles:
        console.end()
    for name, game in zip(('first', 'second'), games):
        if game is not g:
            g.log.append(('note', f'the {name} console'))
            g.log.extend(game.log)
            game.side.close()
    return consoles


@run
def two_consoles(g):
    """A player at each of two consoles: each hears the other one, and only while they speak."""
    for console in talk(g, Cable(), 2):
        heard = console.heard()
        g.expect(f'the headphone plays {heard}', max(heard) > 300 and heard.count(0) > 5)      # quieter for who speaks a lot
        g.expect(f'the title is told {console.told}', console.told == [PUT_IN])


@run
def over_the_network(g):
    """The same, and the packets go over the cable of the network library: encrypted, with some that come late, twice or never."""
    cable = NetworkCable(('....S..L......D.', '.......L..S.....'))
    for console in talk(g, cable, 2):
        g.expect(f'the headphone plays {console.heard()}', max(console.heard()) > 300)
    cable.close()


@run
def bad_cable(g):
    """Packets are late, come in another order, and some are lost."""
    for console in talk(g, Cable(80, 90, lost=(12, 13, 14, 40, 41, 77)), 2.4):
        g.expect(f'the headphone plays {console.heard()}', max(console.heard()) > 200)


@run
def three_players(g):
    """Two players share a console, and one of them is muted for the other console after a while. One speaks with another voice. At the end one leaves, and the
    voice of the other console comes out of the center speaker."""
    def at(frame, consoles):
        if frame == 10:
            consoles[0].call('SetVoiceMask', 1, struct.pack('<4f', -1.0, 0.9, -1.0, -1.0))
        if frame == 50:
            consoles[1].call('SetPlaybackPriority', 101, 0x9000000, 0, 0, MUTE)
        if frame == 60:
            status, count, names = g.place([7, 7]), g.place([0]), g.place(bytes(48))
            consoles[0].call('GetLocalTalkerStatus', 0, status)
            consoles[0].call('GetRemoteTalkers', count, names)
            g.expect('there is no headset', g.memory.read32(status) == 0)
            g.expect(f'{g.memory.read32(count)} others', g.memory.read32(count) == 1 and g.memory.read32(names) == 200)
        if frame == 65:
            bins = g.place([1, g.place([CENTER, 0])])
            g.expect('not in the speaker', consoles[0].call('SetMixBinMapping', 200, 0x9000000, 0, SPEAKERS, bins) == 0)
            g.expect('they cannot leave', consoles[0].call('UnregisterLocalTalker', 1) == 0)
            g.expect('they have left twice', consoles[0].call('UnregisterLocalTalker', 1) != 0)
        if frame == 70:
            consoles[1].call('UnregisterRemoteTalker', 101, 0x9000000, 0)
    talk(g, Cable(), 1.6, ((voice_of(200), voice_of(150)), (voice_of(310, 1),)), at)


@run
def nearby(g):
    """A voice comes out of the speakers, louder on the side where the player stands, and softer the farther that is: the volumes are set anew all the time.
    Too far away it is silent. The first priority after that gives all speakers the full volume, until the next volumes are set. Then the player leaves and
    comes back, so that the packets are counted from the beginning again."""
    left, right, xuid = 6, 7, (100, 0x9000000, 0)      # mix bins; and the account of the other player, see talk
    step = 4                                           # frames from one time that the volumes are set to the next
    away, back, gone, again = 40, 60, 80, 84           # the frames in which the player is too far away, near again, has left, and is there again

    def volumes(frame):
        return {left: -100 * frame, right: -40 * frame, CENTER: -70 * frame}      # hundredths of a decibel

    def at(frame, consoles):
        speaker, listener = consoles
        streams = listener.g.kernel.streams.values()

        def in_speakers():
            return [{mixbin: stream.bins[mixbin] for mixbin in (left, right, CENTER)} for stream in streams if left in stream.bins]
        if frame % step == 0 and not away <= frame < back:
            pairs = [value for pair in volumes(frame).items() for value in pair]
            g.expect('not in the speakers', listener.call('SetMixBinMapping', *xuid, SPEAKERS, listener.g.place([3, listener.g.place(pairs)])) == 0)
            g.expect('nobody hears it', listener.call('SetPlaybackPriority', *xuid, SPEAKERS, 0) == 0)
            expected = dict.fromkeys(volumes(frame), 0) if frame in (0, back) else volumes(frame)
            g.expect(f'the speakers have {in_speakers()}', in_speakers() == [expected])
        if frame == away:
            listener.call('SetPlaybackPriority', *xuid, SPEAKERS, MUTE)
            g.expect(f'it is not silent: {in_speakers()}', in_speakers() == [dict.fromkeys(volumes(frame), SILENT)])
        if frame == gone:
            speaker.call('UnregisterLocalTalker', 0)
        if frame == again:
            speaker.call('RegisterLocalTalker', 0)
            speaker.call('SetProcessingMode', 0, speaker.g.variable(CHAT))
    talk(g, Cable(40), 2.6, ((voice_of(200),), (lambda number: 0,)), at)


@run
def headset_pulled_out(g):
    """A headset goes while its player talks, and comes back."""
    pads = {}

    def at(frame, consoles):
        if frame == 20:
            pads[0] = g.hardware.devices[port_of(0)]
            g.hardware.plug(port_of(0), None)
        if frame == 40:
            g.expect(f'the title is told {consoles[0].told}', consoles[0].told == [PUT_IN, PULLED_OUT])
            pads[0].reset()
            g.hardware.plug(port_of(0), pads[0])
    first, _ = talk(g, Cable(), 3.2, at=at)
    g.expect(f'the title is told {first.told}', first.told == [PUT_IN, PULLED_OUT, PUT_IN])


def packet(spurt, number, level):
    """A packet as another console sends it: the number of the spurt in 4 bits and that of the frame in 12, both of which start over from 0, and what the
    made-up codec makes a voice of."""
    return struct.pack('<H', spurt & 0xf | (number & 0xfff) << 4) + bytes([level]) * 8


@run
def numbers_start_over(g):
    """Two players elsewhere, whose packets the run makes itself, have spoken for so long that the numbers of their packets and of their spurts start over from
    0. Then the first of the two leaves, and the other one is still heard."""
    player = Player(g, lambda number: 0)
    player.enter(CHAT)
    others = [player.know(200 + i) for i in range(2)]
    for frame in range(100):
        player.frame()
        for i, xuid in enumerate(others):
            data = packet(15 + (frame >= 30), 4090 + frame, 40)
            g.expect(f'the packet {frame} of player {i} is not taken', player.call('SubmitIncomingVoicePacket', *xuid, data, len(data)) == 0)
        if frame == 60:
            g.expect('the first one cannot leave', player.call('UnregisterRemoteTalker', *others.pop(0)) == 0)
    heard = player.heard()[-20:]                       # two seconds: in the third 100 milliseconds the first packets are due
    both, one = heard[5:10], heard[-5:]
    g.expect(f'the headphone plays {heard}', min(both) > 0 and min(one) > 0 and max(one) < min(both))
    player.end()


@run
def numbers_jump(g):
    """The packets of a player elsewhere suddenly have numbers that are far from those before, as if packets of a whole minute had been lost. The first ones are
    dropped, and then the queue starts over with the new numbers."""
    player = Player(g, lambda number: 0)
    player.enter(CHAT)
    xuid = player.know(200)
    for frame in range(120):
        player.frame()
        data = packet(1, frame + (3000 if frame >= 50 else 0), 40)
        g.expect(f'the packet {frame} is not taken', player.call('SubmitIncomingVoicePacket', *xuid, data, len(data)) == 0)
    heard = player.heard()[-20:]
    g.expect(f'the headphone plays {heard}', 0 in heard[5:15] and min(heard[-5:]) > 0)
    player.end()


@run
def what_modes_cannot_do(g):
    """Each mode is asked for what only another one can do, which it refuses. Then the chat mode sets the volumes of a player's voice, for which the engine
    itself has no function, and a player goes into the inactive mode."""
    player = Player(g, voice_of(200))
    player.enter(CHAT)
    xuid = player.know(200)
    loopback, mail, inactive, chat = map(g.variable, (LOOPBACK, MAIL, INACTIVE, CHAT))
    bins, data, count = g.place([1, g.place([CENTER, 0])]), packet(1, 1, 40), g.place([5])
    for mode in (inactive, loopback, mail):
        for name, arguments in (('register_remote', xuid), ('get_remotes', (count, 0)), ('submit_packets', (*xuid, data, len(data))),
                                ('set_mixbin_volumes', (*xuid, bins)), ('unknown_40', (1,))):
            g.expect(f'a mode can {name}', g.call('mode_' + name, mode, *arguments) == E_FAIL)
        g.expect('somebody talks', g.call('mode_is_talking', mode, *xuid) == 0)
    for number in (200, 201):
        result = g.call('chat_mode_set_mixbin_volumes', chat, number, *xuid[1:], bins)
        g.expect(f'the volumes of player {number}: {result:x}', result == (0 if number == 200 else E_FAIL))
    for mode in (inactive, chat):
        for _ in range(5):
            player.frame()
        g.expect('the player cannot go there', player.call('SetProcessingMode', 0, mode) == 0)
    player.end()


@run
def long_speech(g):
    """Who speaks without a pause begins a new spurt after 30 seconds. The run does not wait that long: it writes into the encoder that nearly all of this time
    is over."""
    player = Player(g, without_a_pause)
    player.enter(CHAT)
    for frame in range(60):
        if frame == 10:
            g.memory.write32(g.kernel.blocks_of_engine[CHAT_ENCODER][0] + SPURT_TIME, 29500)
        player.frame()
    spurts = [data[0] & 0xf for _, data in player.packets]
    g.expect(f'the spurts of the packets are {spurts}', len(spurts) > 40 and spurts == sorted(spurts) and set(spurts) == {0, 1})
    player.end()


@run
def mail(g):
    """A voice mail of a second is recorded, played in the headphone, and then in the center speaker until the title stops it."""
    player = Player(g, voice_of(200))
    player.enter(MAIL)
    player.frame()
    player.frame()
    player.told.clear()
    room = 0x1000
    letter = g.place(bytes(room))
    g.expect('it cannot be recorded', player.call('VoiceMailRecord', 0, 1000, room, letter) == 0)
    for _ in range(60):
        player.frame()
    g.expect(f'the title is told {player.told}', len(player.told) == 1 and player.told[0][:3] == ('recorded', 0, 1000))
    size = player.told[0][3]
    g.expect(f'it has {size} bytes', g.memory.read(letter, 4) == b'RIFF' and 400 < size < room - 100)
    before = len(player.ears[0].heard)
    g.expect('it cannot be played', player.call('VoiceMailPlay', 0, size, letter, 0) == 0)
    for _ in range(80):
        player.frame()
    g.expect(f'the title is told {player.told[1:]}', player.told[1:] == [('stopped', 0)])
    heard = player.heard()[before // 3200:]
    g.expect(f'the headphone plays {heard}', max(heard) > 2000)
    g.expect('it cannot be played', player.call('VoiceMailPlay', 0, size, letter, 1) == 0)
    for _ in range(10):
        player.frame()
    g.expect('it cannot be stopped', player.call('VoiceMailStop', 0) == 0)
    for _ in range(5):
        player.frame()
    g.expect(f'the title is told {player.told[2:]}', player.told[2:] == [('stopped', 0)])
    # recorded until the title stops it
    g.expect('it cannot be recorded', player.call('VoiceMailRecord', 0, 5000, room, letter) == 0)
    for _ in range(20):
        player.frame()
    player.call('VoiceMailStop', 0)
    for _ in range(5):
        player.frame()
    g.expect(f'the title is told {player.told[3:]}', any(what == 'recorded' for what, *_ in player.told[3:]))
    player.end()


@run(real_codecs=True)
def with_the_real_codecs(g):
    """Two consoles talk with the codecs that belong to the engine. What each headphone plays has the pitch of the other voice; the voice mask that one of them
    puts on changes nothing. The two sides are not compared here: what the codecs calculate is equal only within limits."""
    def at(frame, consoles):
        if frame == 10:
            consoles[0].call('SetVoiceMask', 0, struct.pack('<4f', -1.0, -1.0, -1.0, -1.0))
    first, second = talk(g, Cable(), 1.6, at=at)
    g.log[:] = [('note', 'this run is judged by what is heard')]
    for console, own, other in ((first, 200, 310), (second, 310, 200)):
        heard = console.ears[0].heard
        g.expect(f'the headphone plays {console.heard()}', max(console.heard()) > 200)
        g.expect('it has another pitch', strength(heard, other) > 5 * max(strength(heard, own), strength(heard, other * 1.2)))


TESTS = VoiceRuns('voice', RUNS, VoiceConsole)
TESTS.beside = 'xnet',                                 # native/run_tests.py builds this library, too
# faults for native/run_tests.py --faults: a file, what stands there, what is put in its place, what that does
FAULTS = [
    ('remote_talker.cpp', 'memcpy(out.data, samples + k_stream_packet_size, out.size);', 'memcpy(out.data, samples, out.size);',
     'each piece of a voice is played 20 milliseconds too early'),
    ('remote_talker.cpp', '\t\t\tfor (i = k_speakers; i < mixbins.count; i++)\n\t\t\t\tmixbin_volumes[i].volume = 0;',
     '\t\t\tmixbin_volumes[k_speakers].volume = 0;', 'a voice that is heard again comes out of one speaker only with the full volume'),
    ('packet_queue.cpp', 'if (losses[delay_index] < wanted_loss)', 'if (losses[delay_index] > wanted_loss)',
     'after packets that came too late the delay becomes shorter, not longer'),
    ('local_talker.cpp', 'mail_max_time = duration - duration % k_frame_time;', 'mail_max_time = duration + k_frame_time - duration % k_frame_time;',
     'a mail is a piece longer than it should be'),
    ('microphone_input.cpp', 'mail_output_index = (mail_output_index + 1) & (k_mail_ring_size - 1);',
     'mail_output_index = (mail_output_index + 2) & (k_mail_ring_size - 1);',
     'every second piece of a mail is missing'),
    ('packet_queue.cpp', 'if (low > index || index >= expected)', 'if (index >= expected)',
     'when the numbers of the packets start over, those that come early are thrown away'),
    ('voice_codecs.cpp', ' || input.spurt_time > k_max_spurt_time)', ')', 'who speaks for longer than 30 seconds has one spurt all the time'),
    ('chat_mode.cpp', '\t\t\tremotes[index] = remotes[index + 1];\n', '\t\t\t;\n',
     'when the first of two players elsewhere leaves, the other one is gone, too'),
    ('packet_queue.cpp', 'if (max_out_of_range >= out_of_range)', 'if (max_out_of_range + 100 >= out_of_range)',
     'after a jump of the numbers the voice stays away for two seconds more'),
    ('chat_mode.cpp', 'result = IDirectSoundStream_SetMixBinVolumes(output, mixbins);', 'result = 0;', 'new volumes for a voice do not come to its stream'),
    # with 64 bits
    ('voice_engine.cpp', '*buffer = map->scratch;', '*buffer = (void *)(size_t)map->scratch.number;',
     'the engine takes the number for the ring of a headphone for its address', 'x86-64'),
    ('codec_stack.cpp', 'void *stack = exchange(&g_codec_stack, 0);', 'void *stack = (void *)(size_t)exchange((LONG *)&g_codec_stack, 0);',
     'the kernel gets half of an address for the stack of the codecs that it is to take back', 'x86-64'),
]
