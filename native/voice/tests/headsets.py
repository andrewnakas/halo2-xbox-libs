"""Made-up headsets, in place of the input library: what the voice engine calls of that. A headset has a microphone and a headphone, each of which takes
packets of 20 milliseconds and gives each back when it is full, or was played."""
import struct

from beside import VARIABLES
from system_kernel import DISPATCH_LEVEL

METHODS = ('add_reference', 'release', 'get_info', 'get_status', 'add_packet', 'end_after_packets', 'flush')      # of a microphone or a headphone
FIRST_OF_HALF = 40                                     # number of the first of them, as a function of the game
MICROPHONE = VARIABLES['XDEVICE_TYPE_VOICE_MICROPHONE_TABLE']      # the engine names the two halves by the addresses of these variables of the input library
MILLISECOND = 32                                       # bytes of sound in it: 16 samples of 16 bits
NOT_CONNECTED = 0x8007048f                             # the error of Win32 with this name, as an HRESULT


class Headset:
    """voice: what is said into it, a function of the sample's number. heard: the bytes that its headphone has played."""

    def __init__(self, voice):
        self.voice, self.heard, self.spoken = voice, b'', 0

    def speak(self):
        """The next millisecond of the voice."""
        self.spoken += MILLISECOND // 2
        return struct.pack(f'<{MILLISECOND // 2}h', *map(self.voice, range(self.spoken - MILLISECOND // 2, self.spoken)))


class Half:
    """The microphone or the headphone of a headset, opened by the engine."""

    def __init__(self, headset, is_microphone, callback, context):
        self.headset, self.is_microphone, self.callback, self.context = headset, is_microphone, callback, context
        self.packets, self.done = [], 0                # those that wait: (data, size, context); how many bytes of the first are done


class Headsets:
    """Part of a kernel."""
    also = 'headset_open', 'input_get_devices'

    def prepare_headsets(self):
        """Before the first call. headsets: port -> what is plugged in there; halves: address of the engine's object -> Half."""
        self.headsets, self.halves, self.methods_of_half = {}, {}, 0

    def input_get_devices(self, kind, taken_out, put_in):
        """At which ports there is a device of a kind, a bit for each. A headset is one of both kinds."""
        return sum(1 << port for port in self.headsets)

    def headset_open(self, kind, port, count, wave_format, callback, context, out):
        """Opens one half of the headset at a port. callback: is called with the context, that of the packet and its status, for each one that is done."""
        if port not in self.headsets:
            return NOT_CONNECTED
        if not self.methods_of_half:
            self.methods_of_half = self.console.place([self.console.side.callback(FIRST_OF_HALF + i) for i in range(len(METHODS))])
            self.memory.holds_address(self.methods_of_half)
        half = self.new_block(0x10, struct.pack('<4I', self.methods_of_half, 0, 0, 0))
        self.halves[half] = Half(self.headsets[port], kind == MICROPHONE, callback, context)
        self.memory.write(out, struct.pack('<I', half))
        return 0

    def method_of_half(self, number, this, *arguments):
        """One of METHODS was called for the object at the address `this`."""
        name = METHODS[number]
        if name == 'release':
            del self.halves[this]
            self.free(this)
        elif name == 'add_packet':                     # what a headphone gets, and what a microphone fills
            data, size, _, _, context, _ = self.memory.record_words(arguments[self.halves[this].is_microphone], 's_media_packet', 6)
            self.halves[this].packets.append((data, size, context))
        return 0

    # ---- what the player does

    def plug(self, port, headset):
        """Puts a headset into a port, or takes the one there out: its packets come back with an error."""
        old = self.headsets.pop(port, None)
        if headset:
            self.headsets[port] = headset
        for half in list(self.halves.values()):
            while half.headset is old and half.packets:
                self.half_done(half, NOT_CONNECTED)

    def half_done(self, half, status):
        """The first packet of a half goes back to the engine."""
        _, _, context = half.packets.pop(0)
        half.done = 0
        self.at_level(max(DISPATCH_LEVEL, self.running.irql), half.callback, half.context, context, status)

    def headsets_millisecond(self):
        """A millisecond of sound goes through each microphone and each headphone that has a packet."""
        for half in list(self.halves.values()):
            if half.packets:
                data, size, _ = half.packets[0]
                if half.is_microphone:
                    self.memory.write(data + half.done, half.headset.speak())
                else:
                    half.headset.heard += self.memory.read(data + half.done, MILLISECOND)
                half.done += MILLISECOND
                if half.done >= size:
                    self.half_done(half, 0)
