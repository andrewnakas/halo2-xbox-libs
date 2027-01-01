"""A made-up sound library, as far as the voice engine needs it: streams that play packets, mix bins, and the effects of the sound processor that write what
is in the mix bin of a headphone into a ring in memory. It plays a millisecond with each frame of the USB chip, whose clock is another one on the console."""
import struct

from system_kernel import DISPATCH_LEVEL

STREAM_METHODS = ('add_reference', 'release', 'get_info', 'get_status', 'add_packet', 'end_after_packets', 'flush')
FIRST_METHOD = 30                                      # number of the first of them, as a function of the game
TAKES_PACKETS, PLAYING = 1, 0x10000                    # what get_status says
STOPPED = 0x80004004                                   # E_ABORT: the result of a packet that was not played
OUT_OF_MEMORY = 0x8007000e
FULL = 0x7fffff                                        # an effect lets a voice through as it is


class Stream:
    """A stream of the voice engine: 8000 samples of 16 bits in a second."""

    def __init__(self, record, callback, context, places):
        self.record, self.callback, self.context, self.places = record, callback, context, places
        self.packets, self.played = [], 0              # those that wait: (data, size, address for the bytes done, for the status, context); bytes of the first
        self.bins = {}                                 # mix bin -> volume, 0 = full
        self.stops = False


class SoundLibrary:
    """Part of a kernel. The run says with `effects` where the effects of the headphones are: a list of (mix bin, address of the state, address of the ring,
    its size)."""
    also = ('DirectSoundCreate', 'DirectSoundDoWork', 'IDirectSound_Release', 'IDirectSound_SetEffectData', 'IDirectSound_SetMixBinHeadroom',
            'IDirectSoundStream_FlushEx', 'IDirectSoundStream_SetHeadroom', 'IDirectSoundStream_SetMixBins', 'IDirectSoundStream_SetMixBinVolumes',
            'sound_create_stream')

    def prepare_sound(self):
        self.streams, self.effects, self.devices = {}, [], 0
        self.table = 0

    # ---- the device

    def DirectSoundCreate(self, unused, out, unused_2):
        """Opens the sound device, or counts one user more. Without memory there is none."""
        if not self.has_room():
            return OUT_OF_MEMORY
        self.devices += 1
        self.memory.write(out, struct.pack('<I', 0x50000001))
        return 0

    def IDirectSound_Release(self, device):
        self.devices -= 1
        return self.devices

    def IDirectSound_SetEffectData(self, device, effect, place, data, size, flags):
        """Changes something of an effect while it runs."""
        self.memory.write(self.effects[effect][1] + place, self.console.side.read(data, size))
        return 0

    def IDirectSound_SetMixBinHeadroom(self, device, mixbin, headroom):
        """By how much a mix bin is made quieter, so that many voices have room in it."""
        return 0

    def DirectSoundDoWork(self):
        """Gives back the packets of streams that have stopped."""
        for stream in list(self.streams.values()):
            if stream.stops:
                stream.stops = False
                waiting, stream.packets, stream.played = stream.packets, [], 0
                for packet in waiting:
                    self.packet_done(stream, packet, STOPPED)

    # ---- streams

    def sound_create_stream(self, description, out):
        """Makes a stream, which plays as soon as it has a packet."""
        flags, count, wave_format, callback, context, mixbins = self.memory.record_words(description, 's_stream_description', 6)
        # A stream takes two packets of mono PCM. At 8 kHz, 16 bits per sample take 16000 bytes per second.
        pcm = struct.pack('<HHIIHHH', 1, 1, 8000, 16000, 2, 16, 0)
        if count != 2 or self.console.side.read(wave_format, len(pcm)) != pcm:
            raise ValueError('wrong packet capacity or voice stream format')
        if not self.table:
            self.table = self.console.place([self.console.side.callback(FIRST_METHOD + i) for i in range(len(STREAM_METHODS))])
            self.memory.holds_address(self.table)
        # new_block checks the allocation budget. A failed allocation leaves no stream to release.
        record = self.new_block(0x10, struct.pack('<4I', self.table, 0, 0, 0))
        if not record:
            return OUT_OF_MEMORY
        stream = Stream(record, callback, context, count)
        stream.bins = self.bins_at(mixbins)
        self.streams[stream.record] = stream
        self.memory.write(out, struct.pack('<I', stream.record))
        return 0

    def bins_at(self, mixbins):
        count, entries = self.memory.record_words(mixbins, '_DSMIXBINS', 2)
        return {mixbin: struct.unpack('<i', struct.pack('<I', volume))[0]
                for mixbin, volume in (self.console.side_words(entries + 8 * i, 2) for i in range(count))}

    def IDirectSoundStream_SetHeadroom(self, stream, headroom):
        """By how much a stream is made quieter, so that others have room beside it. It counts for nothing here."""
        return 0

    def IDirectSoundStream_SetMixBins(self, stream, mixbins):
        """Into which mix bins a stream goes, and how loud."""
        self.streams[stream].bins = self.bins_at(mixbins)
        return 0

    def IDirectSoundStream_SetMixBinVolumes(self, stream, mixbins):
        """How loud it is in some of them."""
        self.streams[stream].bins.update(self.bins_at(mixbins))
        return 0

    def IDirectSoundStream_FlushEx(self, stream, time, time_high, flags):
        """Stops a stream. DirectSoundDoWork gives its packets back."""
        self.streams[stream].stops = True
        return 0

    def method(self, number, this, *arguments):
        """One of STREAM_METHODS was called for the stream at the address `this`."""
        stream, name = self.streams[this], STREAM_METHODS[number]
        if name == 'release':
            del self.streams[this]
            self.free(this)
        elif name == 'get_status':
            self.memory.write(arguments[0], struct.pack('<I', TAKES_PACKETS * (len(stream.packets) < stream.places) | PLAYING * bool(stream.packets)))
        elif name == 'add_packet':
            data, size, completed, status, context, _ = self.memory.record_words(arguments[0], 's_media_packet', 6)
            # Each 20 ms packet holds 160 samples.
            if size != 320 or len(stream.packets) >= stream.places:
                raise ValueError('wrong voice packet size or no free slot')
            stream.packets.append((data, size, completed, status, context))
        return 0

    def packet_done(self, stream, packet, status):
        _, size, completed, result, context = packet
        self.store(completed, size)
        self.store(result, status)
        if stream.callback:
            self.at_level(max(DISPATCH_LEVEL, self.running.irql), stream.callback, stream.context, context, status)

    # ---- what the sound processor does

    def play_millisecond(self):
        """Eight samples of each stream go into its mix bins, and from the bin of each headphone 16 samples of 32 bits into the ring of its effect."""
        mix = {}
        for stream in list(self.streams.values()):
            if not stream.packets or stream.stops:
                continue
            packet = stream.packets[0]
            samples = struct.unpack('<8h', self.memory.read(packet[0] + stream.played, 16))
            for mixbin, volume in stream.bins.items():
                if volume > -10000:
                    loud = 10 ** (volume / 2000)
                    mix[mixbin] = [a + b * loud for a, b in zip(mix.get(mixbin, [0] * 8), samples)]
            stream.played += 16
            if stream.played >= packet[1]:
                stream.packets.pop(0)
                stream.played = 0
                self.packet_done(stream, packet, 0)
        for mixbin, state, ring, size in self.effects:
            gain, at = self.memory.read32(state + 0x20) / FULL, self.memory.read32(state + 0x34)
            samples = [max(-32768, min(32767, int(value * gain))) << 16 for value in mix.get(mixbin, [0] * 8) for _ in range(2)]
            self.memory.write(ring + at, struct.pack('<16i', *samples))
            self.memory.write32(state + 0x34, (at + 64) % size)
