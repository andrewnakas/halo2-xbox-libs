"""A home router that passes a port on to a console if it is asked by UPnP: it answers the search that goes to all devices (SSDP), gives its description, and
takes the request for the port (SOAP), the last two through streams on the home network, without protection. The texts are in texts.py."""
import struct

from machines import IP, address, udp_packet
from online_service import HomeRouter
from plain_web import TCP, PlainWeb
from streams import Answer
from texts import TEXTS, call_in_words

ALL_DEVICES, SEARCHES = address('239.255.255.250'), 1900


class PortRouter(HomeRouter):
    """deaf_to: so many searches get no answer. replies: names of texts for the requests for a port, with their status; the last one stays."""
    deaf_to, replies, description = 0, (('reply', 200),), TEXTS['description']

    def __init__(self, *place, **more):
        super().__init__(*place, **more)
        self.web, self.asked_for = PlainWeb(self.address, self.page), []
        self.replies = list(self.replies)

    def receive(self, frame, time):
        if frame[12:14] == b'\x08\x00' and frame[30:34] == ALL_DEVICES:
            return self.search(frame)
        return super().receive(frame, time)

    def search(self, frame):
        size = 14 + (frame[14] & 15) * 4
        port, target_port, length = struct.unpack_from('>HHH', frame, size)
        text = frame[size + 8:size + length].decode()
        if target_port != SEARCHES or 'ssdp:discover' not in text or 'WANIPConnection' not in text:
            return []                       # this one has no connection by PPP
        if self.deaf_to:
            self.deaf_to -= 1
            return []
        return [(self, self.frame(frame[6:12], IP, udp_packet(self.address, SEARCHES, frame[26:30], port, TEXTS['answer'].encode())))]

    def receive_ip(self, frame, time):
        if frame[23] != TCP or frame[30:34] != self.address:
            return super().receive_ip(frame, time)
        return self.on_the_cable(self.web.receive(frame[14:], time))

    def on_the_cable(self, packets):
        return [(self, self.frame(self.known[packet[16:20]], IP, packet)) for packet in packets]

    def page(self, request, time):
        if request.method == 'GET':
            self.asked_for.append(request.path)
            return Answer(self.description.encode())
        self.asked_for.append(call_in_words(request.body.decode()))
        text, status = self.replies.pop(0) if len(self.replies) > 1 else self.replies[0]
        return Answer(TEXTS[text].encode(), status)

    @property
    def due(self):
        return min(super().due, self.web.due)

    def wake(self, time):
        return self.on_the_cable(self.web.wake(time)) + super().wake(time)
