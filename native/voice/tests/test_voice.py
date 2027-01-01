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
E_FAIL, OUT_OF_MEMORY = 0x80004005, 0x8007000e
FIRST_BIN = 10                                         # the mix bin of the headphone at port 0; the next ones follow
SPEAKERS, CENTER = 4, 2                                # in place of a port; the mix bin of the center speaker
MUTED, SILENT = 0xffffffff, -10000                     # a priority with which nobody is heard; a volume, in hundredths of a decibel, that nobody hears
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

    def __init__(self, g, *voices, **wishes):
        self.g, self.packets, self.told, self.speaks = g, [], [], 0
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
        self.effects = g.place([4, 0, *maps])
        self.table = g.place([g.side.callback(FIRST_OF_TITLE + i) for i in range(len(TITLE_METHODS))])
        for i, name in enumerate(TITLE_METHODS):
            g.function(FIRST_OF_TITLE + i, getattr(self, name))
        g.memory.holds_address(self.table)
        g.expect('there is no engine', self.make(**wishes) == 0)
        self.call('SetCallbackInterface', g.place([self.table]))

    def make(self, others=4, players=4, packets=8, effects=True, detects=False, headphones=False):
        """Makes the engine. others: how many players elsewhere it knows at most, players: how many here; packets: how many it keeps for the title; effects:
        whether the title has any; detects: whether the title says when somebody speaks; headphones: whether they are open in each mode. Returns the
        result."""
        out = self.g.place([0])
        result = self.g.call('XHVEngineCreate', self.g.place([others, players, packets, 0, self.effects * effects, 0, 0, detects, headphones]), out)
        self.engine = self.g.memory.read32(out)
        return result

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
        # One 20 ms packet of 16-bit samples at 16 kHz.
        self.g.expect(f'microphone {port} sent {size} bytes', 0 <= port < len(self.ears) and size == 640)
        self.g.expect('speech flag already set', self.g.memory.read32(talking) == 0)
        self.g.memory.write32(talking, self.speaks)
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

    def heard(self):
        """How loud the headphone at port 0 was in each 100 milliseconds."""
        data = self.ears[0].heard
        return [round(loudness(data[at:at + 3200])) for at in range(0, len(data) - 3199, 3200)]

    def end(self):
        # The last release closes every stream and gives the sound device back.
        self.g.expect('somebody still has it', self.call('Release') == 0)
        self.g.expect('sound still in use', not self.g.kernel.streams and self.g.kernel.devices == 0)


def another_console(g):
    """A second console, which writes into the same list."""
    return Game(g.name, g.make_console, **g.setup)


class Cable:
    """Between two consoles: each packet arrives after 60 milliseconds."""

    def __init__(self):
        self.under_way = []

    def send(self, now, to, data):
        self.under_way.append((now + 60, to, data))

    def arrivals(self, now):
        come = [packet for packet in self.under_way if packet[0] <= now]
        del self.under_way[:len(come)]
        return [(to, data) for _, to, data in come]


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
def over_the_network(g):
    """A player at each of two consoles: each hears the other one. The packets go over the cable of the network library: encrypted, with some that come late,
    twice or never."""
    cable = NetworkCable(('....S..L......D.', '.......L..S.....'))
    for console in talk(g, cable, 2):
        g.expect(f'the headphone plays {console.heard()}', max(console.heard()) > 300)
    cable.close()


@run
def three_players(g):
    """Two players share a console, and one of them is muted for the other console after a while. One speaks with another voice. At the end one leaves, and the
    voice of the other console comes out of the center speaker."""
    def at(frame, consoles):
        if frame == 10:
            consoles[0].call('SetVoiceMask', 1, struct.pack('<4f', -1.0, 0.9, -1.0, -1.0))
        if frame == 50:
            consoles[1].call('SetPlaybackPriority', 101, 0x9000000, 0, 0, MUTED)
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
            listener.call('SetPlaybackPriority', *xuid, SPEAKERS, MUTED)
            g.expect(f'it is not silent: {in_speakers()}', in_speakers() == [dict.fromkeys(volumes(frame), SILENT)])
        if frame == gone:
            speaker.call('UnregisterLocalTalker', 0)
        if frame == again:
            speaker.call('RegisterLocalTalker', 0)
            speaker.call('SetProcessingMode', 0, speaker.g.variable(CHAT))
    talk(g, Cable(), 2.6, ((voice_of(200),), (lambda number: 0,)), at)


@run
def soft_speech(g):
    """A player speaks softly, loudly and softly again, softly once more after a pause, and after another one below what counts as speech. A piece of 20
    milliseconds is loud with a sample above 600, or above 800 right after a loud one, and it counts as speech until 200 milliseconds after the last loud one.
    So soft speech between the two limits is sent as a whole: every second piece of it is loud."""
    parts = (0.5, 0.9, 700), (0.9, 1.1, 4000), (1.1, 1.5, 700), (2.0, 2.4, 700), (2.9, 3.3, 550)            # from, to, the loudest sample
    begin = [math.inf]

    def voice(number):
        second = (number - begin[0]) / 16000
        level = next((level for start, end, level in parts if start <= second < end), 0)
        return level and int(level * math.sin(2 * math.pi * 200 * second)) & ~3 | 2
    player = Player(g, voice)
    player.enter(CHAT)
    begin[0], sent = player.ears[0].spoken, []
    for _ in range(190):
        player.frame()
        sent.append(len(player.packets))
        player.packets.clear()
    spells = [len(spell) for spell in ''.join(' x'[count] for count in sent).split()]                       # in pieces; the first ten are always sent
    g.expect(f'the pieces sent are {spells}', spells == [10, 60, 29])
    player.end()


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
def packets_at_zero(g):
    """Across 4095 to 0, queued duplicates fail, late copies are ignored and only whole packets reach the decoder."""
    player = Player(g, lambda sample: 0, others=1)
    player.enter(CHAT)
    remote = player.know(200)

    def send(data, expected=0):
        result = player.call('SubmitIncomingVoicePacket', *remote, data, len(data))
        g.expect(f'{data[:2].hex()} returned {result:x}', result == expected)

    send(packet(1, 4094, 10))
    send(packet(1, 4094, 11), E_FAIL)
    for _ in range(2):
        send(packet(1, 4093, 12))
    send(packet(1, 0, 30))
    send(packet(1, 4095, 20))
    send(packet(1, 1, 40) + packet(1, 2, 50) + packet(1, 3, 60)[:9])
    for _ in range(25):
        player.frame()
    # Both runs log the input to the decoder. The queue repeats the last frame once. Chat then plays silence.
    expected = [bytes([n]) * 8 for n in (10, 20, 30, 40, 50, 50)]
    g.expect(f'wrong frames {g.kernel.decoded}', g.kernel.decoded == expected)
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
    for name, arguments in (('unregister_remote', xuid), ('set_mixbin_mapping', (*xuid, 0, bins)), ('set_playback_priority', (*xuid, 0, 0)),
                            ('set_max_streams', (1,)), ('set_voice_mask', (0, 0)), ('record_mail', (0, 0, 0, 0)), ('play_mail', (0, 0, 0, 0)),
                            ('stop_mail', (0, 0))):
        g.expect(f'the inactive mode can {name}', g.call('mode_' + name, inactive, *arguments) == E_FAIL)
    for number in (200, 201):
        result = g.call('chat_mode_set_mixbin_volumes', chat, number, *xuid[1:], bins)
        g.expect(f'the volumes of player {number}: {result:x}', result == (0 if number == 200 else E_FAIL))
    for mode in (inactive, chat):
        for _ in range(5):
            player.frame()
        g.expect('the player cannot go there', player.call('SetProcessingMode', 0, mode) == 0)
    g.expect('the inactive mode is not there', g.call('inactive_mode_check_enabled', inactive) == 0)
    g.expect('another mode is taken for it', g.call('inactive_mode_check_enabled', loopback) == E_FAIL)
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


def uses_sample_mail_format(g):
    """The rate table sets the block size even for the simulated encoder. Only without_the_game.py sets sample_folder."""
    return getattr(g.side, 'sample_folder', None) is not None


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
    header = g.memory.read(letter, 92)
    riff, riff_size, wave, format_size = struct.unpack_from('<4sI8sI', header)
    tag, channels, rate, byte_rate, block_size, bits, extra, valid_bits, mask = struct.unpack_from('<HHIIHHHHI', header, 20)
    data, data_size = struct.unpack_from('<4sI', header, 84)
    g.expect('wrong mail header', (riff, wave, format_size, data) == (b'RIFF', b'WAVEfmt ', 64, b'data'))
    g.expect('wrong mail format', (tag, channels, rate, byte_rate, bits, extra, valid_bits, mask) == (10, 1, 8000, 625, 16, 46, 16, 4))
    if uses_sample_mail_format(g):
        # One second takes five 240 ms blocks. Both size fields count the 92-byte header again.
        g.expect(f'wrong block size {block_size}', block_size == 150)
        g.expect(f'wrong mail size {size}', size == 842)
        g.expect(f'wrong RIFF and data sizes {riff_size}, {data_size}', (riff_size, data_size) == (926, 842))
    before = len(player.ears[0].heard)
    g.expect('it cannot be played', player.call('VoiceMailPlay', 0, size, letter, 0) == 0)
    for _ in range(80):
        player.frame()
    g.expect(f'the title is told {player.told[1:]}', player.told[1:] == [('stopped', 0)])
    heard = player.heard()[before // 3200:]
    g.expect(f'the headphone plays {heard}', max(heard) > 2000)
    # Speaker playback sends the message only to the center channel at full volume.
    g.expect('it cannot be played', player.call('VoiceMailPlay', 0, size, letter, 1) == 0)
    g.expect('mail missed the center speaker', any(s.bins == {CENTER: 0} for s in g.kernel.streams.values()))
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


@run
def without_memory(g):
    """The engine is made and each mode made usable, again and again, each time with memory for one piece more. The codecs and the sound library, which ask for
    some, too, have none then either. Whatever was made before goes back."""
    player = Player(g, voice_of(200))
    player.end()
    before = len(g.kernel.blocks)

    def make():
        result = player.make(others=2, players=2)
        g.expect(f'the engine says {result:x}', result in (0, OUT_OF_MEMORY) and (result == 0) == (player.engine != 0))
        if player.engine:
            for mode in LOOPBACK, CHAT, MAIL:
                result = player.call('EnableProcessingMode', g.variable(mode))
                # A failed allocation must reach the caller even when cleanup succeeds.
                expected = OUT_OF_MEMORY if g.kernel.rooms < 0 else 0
                g.expect(f'the mode {mode} says {result:x}', result == expected)
            player.end()
        g.expect(f'{len(g.kernel.blocks) - before} blocks are left', len(g.kernel.blocks) == before)
    pieces = g.run_out_of_memory(make)
    g.expect(f'it was enough with {pieces} pieces', pieces > 80)


@run
def nobody_is_there(g):
    """A title asks for players that are not there and for modes that are not usable yet, enters a player twice, and makes engines that lack something."""
    player = Player(g, voice_of(200))
    chat, loopback, mail = map(g.variable, (CHAT, LOOPBACK, MAIL))
    mask, status, bins, xuid = struct.pack('<4f', -1.0, 0.9, -1.0, -1.0), g.place([7, 7]), g.place([1, g.place([CENTER, 0])]), (200, 0x9000000, 0)
    data, count, names = packet(1, 1, 40), g.place([5]), g.place(bytes(48))

    def refused():
        """Which of the calls fail."""
        calls = (('SetProcessingMode', 0, chat), ('SetVoiceMask', 0, mask), ('GetLocalTalkerStatus', 0, status), ('RegisterRemoteTalker', *xuid),
                 ('SetPlaybackPriority', *xuid, 0, 0), ('SetMixBinMapping', *xuid, SPEAKERS, bins), ('SubmitIncomingVoicePacket', *xuid, data, len(data)),
                 ('GetRemoteTalkers', count, names), ('SetMaxPlaybackStreamsCount', 2), ('UnregisterRemoteTalker', *xuid),
                 ('VoiceMailRecord', 0, 100, 0x200, g.place(bytes(0x400))), ('VoiceMailPlay', 0, len(data), data, 0), ('VoiceMailStop', 0))
        return [call[0] for call in calls if player.call(*call)]
    g.expect('something can be done without anybody', len(refused()) == 13)
    for mode in loopback, chat, mail, mail:
        g.expect('the mode cannot be used', player.call('EnableProcessingMode', mode) == 0)
    g.expect('there is no such player', refused() == ['SetProcessingMode', 'SetVoiceMask', 'GetLocalTalkerStatus', 'VoiceMailRecord', 'VoiceMailPlay',
                                                      'VoiceMailStop'])
    g.expect('nobody can be there', player.call('RegisterLocalTalker', 0) == 0)
    g.expect('they are there twice', player.call('RegisterLocalTalker', 0) != 0)
    g.expect('a mail can be recorded in a chat', refused() == ['VoiceMailRecord', 'VoiceMailPlay'])
    player.end()
    # an engine for one player here, one for nobody elsewhere, and one without the effects of the sound library; and which modes each can have
    for wishes, usable in (({'players': 1}, [loopback, chat, mail]), ({'others': 0}, [loopback, mail]), ({'effects': False}, [])):
        g.expect('there is no engine', player.make(**wishes) == 0)
        g.expect('somebody is there before the title has said whom to tell', player.call('RegisterLocalTalker', 0) != 0)
        player.call('DoWork')                          # nobody is told anything yet
        player.call('SetCallbackInterface', g.place([player.table]))
        modes = [mode for mode in (loopback, chat, mail) if player.call('EnableProcessingMode', mode) == 0]
        g.expect(f'{wishes}: {len(modes)} modes', modes == usable)
        results = [player.call('RegisterLocalTalker', port) for port in range(2)]
        g.expect(f'{wishes}: {results}', results == [0, E_FAIL if wishes.get('players') == 1 else 0])
        g.expect('a mode comes too late', len(modes) == 3 or player.call('EnableProcessingMode', chat) != 0)
        player.end()


@run
def title_says_who_speaks(g):
    """A title that finds out itself whether somebody speaks: it gets each packet of the microphone, and only what it takes for speech is sent. The headphones
    are open in this title before their players enter a mode."""
    # The test codec stores the peak of each group of 40 samples divided by 128.
    player = Player(g, lambda sample: 3842, detects=True, headphones=True)
    chat = g.variable(CHAT)
    g.expect('the mode cannot be used', player.call('EnableProcessingMode', chat) == 0)
    g.expect('nobody can be there', player.call('RegisterLocalTalker', 0) == 0)
    for _ in range(10):
        player.frame()
    g.expect(f'the title is told {player.told}', player.told == [PUT_IN] and len(player.ears[0].heard) > 0)
    g.expect('nobody can enter the mode', player.call('SetProcessingMode', 0, chat) == 0)
    # A registered local player cannot stop mail before mail mode is enabled.
    g.expect('stopped mail without mail mode', player.call('VoiceMailStop', 0) == E_FAIL)
    status = g.place([7, 7])
    for frame in range(60):
        player.speaks = int(20 <= frame < 40)
        player.frame()
        if frame in (15, 35, 55):
            result = player.call('GetLocalTalkerStatus', 0, status)
            g.expect(f'wrong local status at frame {frame}', result == 0 and g.memory.words(status, 2) == (0, player.speaks))
    g.expect(f'{len(player.packets)} packets are sent', len(player.packets) == 20)
    # The title controls speech detection, so the spurt number stays zero.
    first = int.from_bytes(player.packets[0][1][:2], 'little') >> 4
    for i, (port, data) in enumerate(player.packets):
        g.expect(f'wrong chat packet {i} on port {port}', port == 0 and data == packet(0, first + i, 30))
    player.end()


@run
def more_players_than_places(g):
    """Four players elsewhere speak in turns, and the title lets only two of them be heard at once: which two follows from their priorities, which change. A
    fifth one finds no place. One is heard in several speakers, is muted there for a while, and then another one gets another mix bin for a headphone."""
    player = Player(g, lambda number: 0)
    player.enter(CHAT)
    # Each remote starts muted in all four headphones and the center speaker.
    streams = list(g.kernel.streams.values())
    silent = {FIRST_BIN + i: SILENT for i in range(4)}
    silent[CENTER] = SILENT
    g.expect('wrong initial outputs', len(streams) == 4 and all(s.bins == silent for s in streams))
    others = [player.know(200 + i) for i in range(4)]
    g.expect('wrong headphone', all(s.bins == {**silent, FIRST_BIN: 0} for s in streams))
    g.expect('a fifth one has a place', player.call('RegisterRemoteTalker', 204, *others[0][1:]) == E_FAIL)
    g.expect('one is there twice', player.call('RegisterRemoteTalker', *others[0]) == E_FAIL)
    g.expect('nobody has left', player.call('UnregisterRemoteTalker', 204, *others[0][1:]) == E_FAIL)

    def check_players(expected):
        count, names = g.place([99]), g.place(bytes(48))
        result = player.call('GetRemoteTalkers', count, names)
        g.expect('wrong player count', result == 0 and g.memory.read32(count) == len(expected))
        actual = [g.memory.words(names + 12 * i, 3) for i in range(len(expected))]
        g.expect(f'wrong remote players {actual}', sorted(actual) == sorted(expected))

    check_players(others)
    player.call('SetMaxPlaybackStreamsCount', 2)

    def priorities(*of_each):
        for xuid, priority in zip(others, of_each):
            g.expect('it has no priority', player.call('SetPlaybackPriority', *xuid, 0, priority) == 0)
    for frame in range(140):
        player.frame()
        if frame == 40:
            priorities(3, 1, 2, 0)
        if frame == 60:
            priorities(0, 1, 2, 3)
            # All four speaker volumes change together. Headphone volumes survive muting and unmuting.
            bins = g.place([4, g.place([CENTER, 0, 0, -600 & 0xffffffff, 1, -600 & 0xffffffff, 3, -1200 & 0xffffffff])])
            g.expect('not in the speakers', player.call('SetMixBinMapping', *others[1], SPEAKERS, bins) == 0)
        if frame in (70, 80):
            g.expect('it is not muted', player.call('SetPlaybackPriority', *others[1], SPEAKERS, MUTED if frame == 70 else 5) == 0)
        if frame in (60, 70, 80):
            mapped = [s.bins for s in streams if 3 in s.bins]
            levels = {60: (0, -600, -600, -1200), 70: (SILENT,) * 4, 80: (0,) * 4}
            expected = {**silent, FIRST_BIN: 0, **dict(zip((CENTER, 0, 1, 3), levels[frame]))}
            g.expect(f'wrong outputs at frame {frame}: {mapped}', mapped == [expected])
        if frame == 90:
            g.expect('no other mix bin', player.call('SetMixBinMapping', *others[2], 0, g.place([1, g.place([FIRST_BIN, -1200 & 0xffffffff])])) == 0)
            g.expect('wrong headphone level', sum(s.bins[FIRST_BIN] == -1200 for s in streams) == 1)
        for i, xuid in enumerate(others):
            if (frame // 20 + i) % 4:
                data = packet(1, frame, 20 * (i + 1))
                g.expect('the packet is not taken', player.call('SubmitIncomingVoicePacket', *xuid, data, len(data)) == 0)
    heard = player.heard()[-20:]
    g.expect(f'the headphone plays {heard}', min(heard) > 0)
    g.expect('it cannot leave', player.call('UnregisterRemoteTalker', *others[1]) == 0)
    check_players(others[:1] + others[2:])
    g.expect('the player who left is still talking', player.call('IsTalking', *others[1]) == 0)
    data = packet(1, 140, 40)
    g.expect('a former player sent a packet', player.call('SubmitIncomingVoicePacket', *others[1], data, len(data)) == E_FAIL)
    others[1] = player.know(204)                       # now there is a place
    check_players(others)
    player.frame()
    player.end()


@run
def one_of_two_headsets_goes(g):
    """Two players share a console. The headset of one is pulled out and put in again, then that of the other one: the title is told whose it was."""
    player = Player(g, without_a_pause, without_a_pause)
    player.enter(CHAT)
    pads = [g.hardware.devices[port_of(port)] for port in range(2)]

    def told(milliseconds):
        """What the title is told of the headsets in this time."""
        player.told = []
        for _ in range(milliseconds // 20):
            player.frame()
        return player.told
    told(200)
    for port in 1, 0:
        g.hardware.plug(port_of(port), None)
        found = told(200)
        g.expect(f'pulled out: {found}', found == [('headset', port, PULLED_OUT[2])])
        pads[port].reset()
        g.hardware.plug(port_of(port), pads[port])
        found = told(1200)
        g.expect(f'put in: {found}', found == [('headset', port, PUT_IN[2])])
    player.end()


@run
def packets_twice_and_late(g):
    """In each spurt many packets come too late and some twice. So the queue waits a little longer from spurt to spurt, until they come in time. Then all come
    at once, and it waits for less."""
    player = Player(g, lambda number: 0)
    player.enter(CHAT)
    xuid, twice = player.know(200), 0
    for frame in range(600):
        player.frame()
        late = 14 if frame < 360 else 0
        for sent in {frame - late * (frame % 3 == 0), frame - (frame % 10 == 0)}:
            if sent >= 0:
                data = packet(sent // 30, sent, 40)
                twice += player.call('SubmitIncomingVoicePacket', *xuid, data, len(data)) == E_FAIL
    heard = player.heard()[-20:]
    g.expect(f'the headphone plays {heard}', min(heard) > 0)
    g.expect(f'{twice} packets have come twice', twice > 0)
    player.end()


@run
def mails_go_wrong(g):
    """The codec fails at each step of a voice mail that is recorded or played, and once in a chat. Some mails have little room, one is none, one is stopped
    by the next one, and during one the headset is pulled out."""
    player = Player(g, lambda number: 4098 if number % 2 else 8194)
    player.enter(MAIL)
    letter = g.place(bytes(0x1000))

    def go_on(frames):
        for _ in range(frames):
            player.frame()

    def record(time, room=0x800, frames=0):
        g.expect('it cannot be recorded', player.call('VoiceMailRecord', 0, time, room, letter) == 0)
        go_on(frames or time // 20 + 4)
        told, player.told = player.told, []
        return told
    go_on(3)
    player.told = []
    # Only whole 20 ms frames count. The simulated encoder starts a second block at frame 13.
    sample_format = uses_sample_mail_format(g)
    for request, duration, size in ((239, 220, 242), (240, 240, 242), (259, 240, 242), (260, 260, 392)):
        told = record(request)
        g.expect(f'{request} ms gave {told}', len(told) == 1 and told[0][:3] == ('recorded', 0, duration))
        if sample_format:
            g.expect(f'{request} ms gave {told}', told[0][3] == size)
    if sample_format:
        # Each sample pair averages to 6146, or level 48 in the simulated codec.
        g.expect('wrong level after downsampling', g.memory.read(letter + 92, 150) == bytes([48]) * 150)
    # mails with much room and with little
    sizes = {room: record(1000, room)[-1][3] for room in (0x800, 200, 191, 92)}
    g.expect(f'the mails have {sizes} bytes', sizes[0x800] > 500 and 92 <= sizes[92] <= sizes[191] <= sizes[200] < 300)
    # the codec fails while a mail is recorded
    for step in 'speech_encoder_create', 'speech_encoder_set_up', 'speech_encoder_encode', 'speech_encoder_flush':
        g.kernel.let_fail(step)
        told = record(500)
        g.expect(f'with an error in {step} the title is told {told}', told[-1][0] == 'recorded')
        g.kernel.let_fail('')
    # a second mail is recorded before the first one has ended
    record(1000, frames=10)
    told = record(400)
    g.expect(f'the title is told {told}', [what for what, *_ in told] == ['recorded'] * len(told) and told)
    size = told[-1][3]
    # this one is played: when the codec cannot be made, when it fails for a frame, and when all is well
    for step, is_played in ('speech_decoder_create', False), ('speech_decoder_get_samples', True), ('', True):
        g.kernel.let_fail(step)
        g.expect(f'with an error in {step} it is played: {not is_played}', (player.call('VoiceMailPlay', 0, size, letter, 0) == 0) == is_played)
        go_on(60)
        g.kernel.let_fail('')
        g.expect(f'the title is told {player.told}', player.told == [('stopped', 0)] * is_played)
        player.told = []
    # the headset goes while a mail is recorded, and comes back
    record(3000, frames=10)
    pad = g.hardware.devices[port_of(0)]
    g.hardware.plug(port_of(0), None)
    go_on(20)
    pad.reset()
    g.hardware.plug(port_of(0), pad)
    go_on(80)
    g.expect(f'the title is told {player.told}', player.told == [PULLED_OUT, ('stopped', 0), PUT_IN])
    # what begins with something else is no mail
    g.memory.write(letter, b'NONE')
    for speakers in 0, 1:
        g.expect('something else is played', player.call('VoiceMailPlay', 0, size, letter, speakers) == E_FAIL)
    player.end()


@run
def title_is_late(g):
    """A title is busy with something else and does not call the engine for a second, first in a chat, then while a mail is recorded. Meanwhile the headset is
    pulled out and put in again. The title is told both, one after the other. Then the headset comes, goes and comes again before the title has time."""
    player = Player(g, without_a_pause)
    chat, mail = map(g.variable, (CHAT, MAIL))
    g.expect('the mode cannot be used', player.call('EnableProcessingMode', chat) == 0)
    player.enter(MAIL)
    letter, pad = g.place(bytes(0x1000)), g.hardware.devices[port_of(0)]

    def pull_out():
        g.hardware.plug(port_of(0), None)
        g.wait(100)

    def put_in():
        pad.reset()
        g.hardware.plug(port_of(0), pad)
        g.wait(900)

    def go_on():
        """The title has time again. Returns what it is told."""
        player.told, player.packets = [], []
        for _ in range(40):
            player.frame()
        return [what for what in player.told if what[0] == 'headset']
    for mode in chat, mail:
        g.expect('the player cannot go there', player.call('SetProcessingMode', 0, mode) == 0)
        go_on()
        g.expect(f'the title gets {len(player.packets)} packets', bool(player.packets) == (mode == chat))
        if mode == mail:
            g.expect('it cannot be recorded', player.call('VoiceMailRecord', 0, 5000, 0x1000, letter) == 0)
        g.wait(300)
        pull_out()
        put_in()
        told = go_on()
        g.expect(f'the title is told {told}', told == [PULLED_OUT, PUT_IN])
    pull_out()
    player.call('DoWork')
    put_in()
    pull_out()
    put_in()
    told = go_on()
    g.expect(f'the title is told {told}', told == [PUT_IN])
    player.end()


@run
def chat_codec_fails(g):
    """A player hears themselves, and the codec fails for a while. Then it refuses the mask for a voice, and takes the next one."""
    player = Player(g, without_a_pause)
    player.enter(LOOPBACK)
    mask, results = struct.pack('<4f', -1.0, 0.9, -1.0, -1.0), []
    for step in 'chat_codec_encode_16khz', 'chat_codec_decode', 'chat_codec_make_voice_effect', '':
        g.kernel.let_fail(step)
        # A rejected mask cancels the old effect. The next successful mask takes effect again.
        g.kernel.last_effect = None
        results.append(player.call('SetVoiceMask', 0, mask))
        for _ in range(30):
            player.frame()
        if step != 'chat_codec_encode_16khz':
            expected = bytes(16) if step == 'chat_codec_make_voice_effect' else mask
            g.expect(f'wrong effect after {step}', g.kernel.last_effect == expected)
    g.expect(f'the masks: {results}', results == [0, 0, E_FAIL, 0])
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
    ('voice_codecs.cpp', '\t\tthreshold = k_loud_after_silence;\n', '', 'who has spoken loudly once is no longer heard when they speak softly'),
    ('chat_mode.cpp', '\t\t\tremotes[index] = remotes[index + 1];\n', '\t\t\t;\n',
     'when the first of two players elsewhere leaves, the other one is gone, too'),
    ('packet_queue.cpp', 'if (max_out_of_range >= out_of_range)', 'if (max_out_of_range + 100 >= out_of_range)',
     'after a jump of the numbers the voice stays away for two seconds more'),
    ('chat_mode.cpp', 'result = IDirectSoundStream_SetMixBinVolumes(output, mixbins);', 'result = 0;', 'new volumes for a voice do not come to its stream'),
    ('voice_engine.cpp', '\t\t\t\t\tfor (DWORD j = 0; j < i; j++)\n\t\t\t\t\t\tmode->release_talker(&talker_memory[j]);\n', '',
     'when there is no memory for the second player, that of the first one is not given back'),
    ('voice_engine.cpp', 'else if (talkers[port])\n\t\tresult = E_FAIL;', 'else if (0)\n\t\tresult = E_FAIL;', 'two players can be at one port'),
    ('microphone_input.cpp', 'encoder->input.talking = talking;', 'encoder->input.talking = 1;', 'what the title says about who speaks counts for nothing'),
    ('chat_mode.cpp', 'if (priority >= remotes[i - 1]->get_first_priority())', 'if (priority <= remotes[i - 1]->get_first_priority())',
     'the player who is the least important is heard first'),
    ('packet_queue.cpp', '\t\t\t\tadd_free(record);\n\t\t\t\treceived--;', '\t\t\t\treceived--;', 'the memory for a packet that comes twice is lost'),
    ('local_talker.cpp', '\t\t\tg_voice_engine->title->mail_stopped(port);\n', '', 'the title is not told that a recording has ended with an error'),
    ('local_talker.cpp', '\tif (microphone == 0)\n\t\tchange = ', '\tchange = ', 'a headset that is back before the title has time is taken for a second one'),
    ('voice_codecs.cpp', '\t\tresult = E_FAIL;\n\t\tmemset(effect, 0, sizeof(*effect));', '\t\tresult = 0;',
     'a title is not told that the codec has refused the mask for a voice'),
    # with 64 bits
    ('voice_engine.cpp', '*buffer = map->scratch;', '*buffer = (void *)(size_t)map->scratch.number;',
     'the engine takes the number for the ring of a headphone for its address', 'x86-64'),
    ('codec_stack.cpp', 'void *stack = exchange(&g_codec_stack, 0);', 'void *stack = (void *)(size_t)exchange((LONG *)&g_codec_stack, 0);',
     'the kernel gets half of an address for the stack of the codecs that it is to take back', 'x86-64'),
]
