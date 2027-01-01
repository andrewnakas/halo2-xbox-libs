"""The texts of a made-up home router (UPnP) and of a made-up web server, by the names under which the programs router_texts and web_heads ask for them,
and the readers of what these two get. The addresses in them are those of the made-up network; nothing is taken from a real router."""
import xml.etree.ElementTree as xml

from compare_values import in_the_executable
from machines import Neighbor

# names of the public description of UPnP, as the library looks for them: what lies in what, from the outside in
_, _, DEVICES, _, _, _, SERVICES, _ = in_the_executable('g_online_router_service_path')
ENVELOPE, _, ADDED = in_the_executable('g_online_router_reply_path')
ERROR = in_the_executable('g_online_router_error_path')[-1]

SERVICE = 'urn:schemas-upnp-org:service:WAN{}Connection:1'
HEAD = ('HTTP/1.1 200 OK\r\nCache-Control: max-age=120\r\nEXT:\r\nServer: made-up/1.0 UPnP/1.0\r\n  goes on here\r\nST: ' + SERVICE.format('IP')
        + '\r\nUSN: uuid:made-up::' + SERVICE.format('IP') + '\r\n')


def device(kind, inside):
    return f'<device><deviceType>urn:schemas-upnp-org:device:{kind}:1</deviceType>{inside}</device>'


def service(kind, path):
    return (f'<service><serviceType>{SERVICE.format(kind)}</serviceType><serviceId>urn:upnp-org:serviceId:WAN{kind}Conn1</serviceId>\r\n'
            f'<controlURL>{path}</controlURL><eventSubURL>/events</eventSubURL><SCPDURL>/service.xml</SCPDURL></service>')


def description(services):
    """The service stands in a device in a device in a device."""
    inner = device('WANConnectionDevice', f'<{SERVICES}>{services}</{SERVICES}>')
    middle = device('WANDevice', f'<{DEVICES}>{inner}</{DEVICES}>')
    outer = device('InternetGatewayDevice', f'<friendlyName>a router</friendlyName><{DEVICES}>{middle}</{DEVICES}>')
    return f'<?xml version="1.0"?>\r\n<root xmlns="urn:schemas-upnp-org:device-1-0">\r\n{outer}\r\n</root>'


def envelope(inside):
    return (f'<?xml version="1.0"?><s:{ENVELOPE} xmlns:s="http://schemas.xmlsoap.org/soap/envelope/"\r\n s:encodingStyle="http://schemas.xmlsoap.org/soap/encoding/">'
            f'<s:Body>{inside}</s:Body></s:{ENVELOPE}>')


def fault(code, text):
    return envelope(f'<s:Fault><faultcode>s:Client</faultcode><faultstring>{ERROR}</faultstring><detail><{ERROR} xmlns="urn:schemas-upnp-org:control-1-0">'
                    f'<errorCode>{code}</errorCode><errorDescription>{text}</errorDescription></{ERROR}></detail></s:Fault>')


TEXTS = {
    'answer': HEAD + 'Location: \t http://192.0.2.254:5678/router.xml \t \r\n\r\n',         # what is empty around a value does not count
    'answer with a name': HEAD + 'Location: http://router.example/other.xml\r\n\r\n',
    'answer without a location': HEAD + '\r\n',
    'answer from elsewhere': HEAD + 'Location: http://192.0.2.99:5678/router.xml\r\n\r\n',
    'description': description(service('IP', 'http://192.0.2.254:6000/control')),
    'description with a path': description(service('Other', '/no') + service('PPP', '/control/ppp')),
    'description of nothing': description(service('Other', '/no')),
    'reply': envelope(f'<u:{ADDED} xmlns:u="{SERVICE.format("IP")}"></u:{ADDED}>'),
    'taken': fault(718, 'ConflictInMappingEntry'),
    'refused': fault(501, 'Action Failed'),
    'good answer': 'HTTP/1.1 200 OK\r\nContent-Length: 20\r\nLast-Modified: Sun, 06 Nov 1994 08:49:37 GMT\r\nDate: Tue, 29 Feb 2000 23:59:59 GMT\r\n'
                   'X-Delay: 1500\r\nX-Unknown: 5\r\n\r\ntwenty bytes of text',
    'bad answer': 'HTTP/1.0 500 Internal Error\r\nX-Err: 80155234\r\nX-DelayFlags: 23\r\nDate: Tue, 29 Feb 2000 24:59:59\r\n\r\n',
}


def call_in_words(text):
    """The request for a port: every element of the call with its text, but the first and last of the whole, which only frame it."""
    call = xml.fromstring(text.strip())[0][0]
    kind = call.tag[1:].split('}')
    return f'{kind[1]} of {kind[0].split(":")[-2]}: ' + ', '.join(f'{part.tag[3:]}={part.text or ""}' for part in call if part.tag != 'NewPortMappingDescription')


class TextServer(Neighbor):
    def __init__(self, own_mac):
        super().__init__('router', own_mac, '192.0.2.88')

    def receive_udp(self, packet, time):
        if packet.target_port != 7001:
            return None
        asked = packet.data.decode()
        if asked in TEXTS:
            return TEXTS[asked].encode()
        if asked.startswith(('GET ', 'POST ')):
            head, end, rest = asked.partition('\r\n\r\n')
            return (', '.join(head.split('\r\n')) + ('' if end and not rest else ', without a good end')).encode()
        return call_in_words(asked).encode()
