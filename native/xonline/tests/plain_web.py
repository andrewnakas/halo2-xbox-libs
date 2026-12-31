"""Web servers without protection: streams that go over the cable as they are (TCP and IP), and a home router that lets a console reach such servers in the
internet."""
import struct

import streams
from machines import IP, checksum, ip_packet
from online_service import HomeRouter

TCP = 6


def tcp_packet(source, target, packet):
    """An IP packet with a packet of a stream."""
    head = struct.pack('>HHIIBBHHH', packet.source, packet.target, packet.sequence, packet.confirmed, 5 + len(packet.options) // 4 << 4, packet.flags,
                       packet.window, 0, 0) + packet.options
    whole = head + packet.data
    made = checksum(source + target + struct.pack('>HH', TCP, len(whole)) + whole)
    return ip_packet(source, target, TCP, whole[:16] + struct.pack('>H', made) + whole[18:])


def stream_packet(data):
    """The other way round: what is in an IP packet, without its head."""
    at = (data[0] & 15) * 4
    end, = struct.unpack_from('>H', data, 2)
    source, target, sequence, confirmed, offset, flags, window = struct.unpack_from('>HHIIBBH', data, at)
    begin = at + (offset >> 4) * 4
    return streams.Packet(source, target, sequence, confirmed, flags, window, data[begin:end], data[at + 20:begin])


class PlainWeb:
    """A web server at an address. page: gets a Request and the time and returns an Answer. The methods return the IP packets that it sends."""

    def __init__(self, address, page):
        self.address, self.page, self.streams, self.out = address, page, {}, []

    def receive(self, data, time):
        packet, place = stream_packet(data), (data[12:16], *data[(data[0] & 15) * 4:][:4])
        if packet.flags & streams.SYN and (place not in self.streams or self.streams[place][0].over):
            web = streams.Web(self.page)
            self.streams[place] = streams.Stream(packet, lambda made: self.out.append((place[0], made)), web.read), web
        elif place in self.streams:
            self.streams[place][0].receive(packet, time)
        return self.sent()

    def sent(self):
        made = [tcp_packet(self.address, target, packet) for target, packet in self.out]
        self.out = []
        return made

    @property
    def due(self):
        return min((min(stream.due, web.due) for stream, web in self.streams.values() if not stream.over), default=streams.NEVER)

    def wake(self, time):
        for stream, web in self.streams.values():
            if stream.over or min(stream.due, web.due) > time:
                continue
            again = stream.due <= time              # nobody has confirmed it
            web.speak(stream, time)
            stream.push(time, again=again)
        return self.sent()


class WebRouter(HomeRouter):
    """A home router that also passes on streams to plain web servers. Outside its console has the router's address; the ports stay as they are. web: such
    servers by their addresses."""

    def __init__(self, *place, **more):
        super().__init__(*place, **more)
        self.web, self.inside = {}, {}                # the console that uses a port

    def receive_ip(self, frame, time):
        server = self.web.get(frame[30:34]) if frame[23] == TCP else None
        if server is None:
            return super().receive_ip(frame, time)
        packet = stream_packet(frame[14:])
        self.inside[packet.source] = frame[26:30]
        return self.passed_in(server, server.receive(tcp_packet(self.public_address, server.address, packet), time))

    def passed_in(self, server, packets):
        made = []
        for packet in map(stream_packet, packets):
            console = self.inside[packet.target]
            made.append((self, self.frame(self.known[console], IP, tcp_packet(server.address, console, packet))))
        return made

    @property
    def due(self):
        return min([super().due, *(server.due for server in self.web.values())])

    def wake(self, time):
        return [entry for server in self.web.values() for entry in self.passed_in(server, server.wake(time))] + super().wake(time)
