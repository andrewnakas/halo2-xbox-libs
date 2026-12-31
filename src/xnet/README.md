# xnet: the network

This library is the whole network of the console, from the network chip up to the sockets of the game. The internet protocols in it are the
public ones: Ethernet, IP, UDP, TCP, DNS, DHCP. On top come *channels*, protected connections to other consoles and to servers. The game
(*the program* in the comments) starts it with `XNetStartup` (3cd576) and `WSAStartup` (3cd58d). Then it calls the sockets of Windows, such
as `socket` (3cd188), `sendto` (3cd254) and `recvfrom` (3cd22b). The [online library](../xonline/README.md) uses it too.

## Start here

1. The head of [xnet.h](../../include/xnet.h) explains the words, and the comment above `s_packet` shows how a protected packet is built.
   Most functions are methods of one object, `c_stack`.
2. `start_stack` ([stack.cpp](stack.cpp)) makes that object.
3. `c_stack::send_packet` ([ip.cpp](ip.cpp)) decides whether a packet is protected, waits, goes out or is dropped.
4. `c_stack::output_run` ([output.cpp](output.cpp)) sends what is queued.

## How it works

**A datagram, from the socket to the wire.** A *datagram* is a packet that travels alone, by the protocol UDP.

1. `sendto` leads to `c_stack::call_wsa_send_to` ([socket_calls.cpp](socket_calls.cpp)). It checks the address, and gives the socket a port
   if it has none. `c_stack::socket_send` ([sockets.cpp](sockets.cpp)) waits if too much is on its way already.
2. `c_stack::udp_send` ([udp.cpp](udp.cpp)) copies the data into a packet. The address decides the kind. Other consoles and servers have
   made-up addresses, 0.n.n.i, and what goes there is protected. So is what goes to everybody, unless the socket has `k_socket_plain`.
3. `c_stack::send_packet` looks for the channel behind such an address. If the channel is not open yet, `c_stack::channel_keep_packet`
   ([channels.cpp](channels.cpp)) keeps the packet, and begins to connect if nobody has.
4. `c_stack::send_protected_packet` ([channel_packets.cpp](channel_packets.cpp)) gives the packet a number, encrypts its secret part, and
   signs all of it with a digest that only a holder of the key can make.
5. `c_stack::ip_send` ([ip.cpp](ip.cpp)) writes the checksums. `c_stack::route_find` ([routes.cpp](routes.cpp)) says whether the packet goes
   straight to the other machine or to a router.
6. `c_stack::output_add` queues it. `c_stack::output_run` asks `c_stack::arp_find` ([arp.cpp](arp.cpp)) for the hardware address of the next
   machine. While that is unknown the packet waits there. For a console on the same local network steps 5 and 6 need no question: the
   channel knows its hardware address.
7. `c_stack::chip_send` ([chip.cpp](chip.cpp)) tells the chip where the packet lies. When it has been sent, `c_stack::chip_finish_sent`
   releases it.

**A datagram that comes in.** The chip writes packets into a ring of buffers with 2 KB each, as many as `max_receives` says.
`c_stack::chip_receive` ([chip.cpp](chip.cpp)) looks through the filled ones and gives them back to the chip at once.
`c_stack::receive_packet` ([output.cpp](output.cpp)) sorts by type, and `c_stack::ip_receive_packet` ([ip.cpp](ip.cpp)) drops what is
damaged or not for us. Protected packets come to the port 3074, or to another one that was agreed with the home router:
`c_stack::receive_protected_packet` ([channel_packets.cpp](channel_packets.cpp)) finds the channel, checks number and digest, and decrypts.
`c_stack::udp_deliver` ([udp.cpp](udp.cpp)) hands the data to a call that waits, or keeps it for a later `recvfrom` if the socket has room.

**A console finds another one on the cable.** No call does that: the game sends a datagram to 255.255.255.255, and both sockets need `SO_BROADCAST` for it. Only
a console with the same program can read it (`c_stack::send_protected_packet` without a channel). It comes from 0.0.0.1, where nobody can be reached: who wants to
be found puts its address (`XNetGetTitleXnAddr`, 3cd17d) and a key (`XNetCreateKey`, 3cd0cb) into the data. With both the next step is possible.

**A channel opens.** Both consoles have been given the same key (`XNetRegisterKey`, 3cd0d6). The first packet to the made-up address of the other one
(`XNetXnAddrToInAddr`, 3cd0ec) starts `c_stack::channel_ask_console` ([channel_messages.cpp](channel_messages.cpp)). The request does not contain the key, but
its id, a signature made with it, and a new random number, the *nonce*; the answer brings the nonce of the other side. On the local network both also bring a
public number for a key exchange (Diffie-Hellman). From all this `c_stack::channel_derive_keys` ([keys.cpp](keys.cpp)) makes keys for this channel only. The side
that has asked then sends what has waited (`c_stack::channel_opened`), the other one when the first good packet comes.

**Through two home routers.** A router lets a packet in only if its console has sent one out before. So if the first request through the internet has no answer,
`c_stack::channel_ask_console` also asks the logon server to pass on an *invitation*. The other console answers it straight to us
(`c_stack::receive_invitation`), which opens its router, and we send the request once more.

**A packet is lost.** A datagram is not sent again: nobody keeps a copy, and the game has to notice. For a stream `c_stack::tcp_repeat` ([tcp_data.cpp](tcp_data.cpp))
sends the oldest unconfirmed packet again after a time that `c_stack::tcp_measure_round_trip` has worked out, and that doubles with each try;
`c_stack::tcp_repeat_early` does so at once if several confirmations in a row bring nothing new. After `repeat_tries` it breaks with `WSAETIMEDOUT`.

## The files

| File | What it does |
| --- | --- |
| **Start and stop** | |
| [stack.cpp](stack.cpp) | Starts each part on top of the one below, and stops them in reverse. Counts the users. |
| [stack_base.cpp](stack_base.cpp) | Ticks, timers, the stack's own memory, random numbers. |
| [settings_disk.cpp](settings_disk.cpp) | Reads and writes the network settings on the hard disk. |
| **Sockets** | |
| [socket_calls.cpp](socket_calls.cpp) | The calls of Windows Sockets. Lets one call at a time use a socket. |
| [socket_options.cpp](socket_options.cpp) | Options of a socket. |
| [socket_select.cpp](socket_select.cpp) | Waits until one of several sockets is ready. |
| [sockets.cpp](sockets.cpp) | Ports, closing, and calls that have to wait. |
| [udp.cpp](udp.cpp) | Datagrams, and which socket gets one. |
| [tcp_connection.cpp](tcp_connection.cpp) | Streams (TCP): opening, closing, and the one timer of a stream. |
| [tcp_data.cpp](tcp_data.cpp) | Streams: numbering and confirming bytes, and repeating what was lost. |
| **Packets on their way** | |
| [packets.cpp](packets.cpp) | Makes and frees packets. Knows where their parts lie. |
| [ip.cpp](ip.cpp) | Chooses the way for each packet that goes out or comes in. Joins packets that came in pieces. |
| [icmp.cpp](icmp.cpp) | Control messages of the internet, such as the echo request. |
| [routes.cpp](routes.cpp) | Which router leads to an address. |
| [arp.cpp](arp.cpp) | Hardware addresses of the machines on the local network. |
| [output.cpp](output.cpp) | The queue in front of the chip, and the first look at what comes in. |
| [chip.cpp](chip.cpp) | The network chip: its interrupt, its two rings of packets, and the speed that the cable allows. |
| [checksum.asm](checksum.asm) | The checksum of IP, UDP and TCP. |
| **Protection** | |
| [keys.cpp](keys.cpp) | The table of keys, and the keys of a channel. |
| [channels.cpp](channels.cpp) | The table of channels: which are open, silent for too long, or to be replaced. |
| [channel_messages.cpp](channel_messages.cpp) | The messages that open a channel. |
| [channel_packets.cpp](channel_packets.cpp) | Encrypts, signs and checks what goes through a channel. |
| [digests.cpp](digests.cpp) | MD5 itself, and the calls of the kernel for SHA-1, signatures and the cipher (DES). |
| **The console's own address** | |
| [address.cpp](address.cpp) | Decides how to get an address: fixed, DHCP, PPP, or one of our own choice. |
| [dhcp.cpp](dhcp.cpp) | Asks a DHCP server for an address. |
| [ppp.cpp](ppp.cpp) | Dials in by PPP over Ethernet, with name and password. |
| **Services for the game and the online library** | |
| [network_entries.cpp](network_entries.cpp) | The calls that are not sockets: keys, channels, probes, own address. |
| [lookup.cpp](lookup.cpp) | Finds the address for a name (DNS). |
| [probes.cpp](probes.cpp) | Sends probes, small packets that measure the way to other consoles and to servers. |
| [probe_results.cpp](probe_results.cpp) | Turns the answers into times and rates. |
| [probe_listener.cpp](probe_listener.cpp) | Answers the probes of others. |
| [logon.cpp](logon.cpp) | The network's part of signing in: the channel to the logon server and its challenge. |

## Good to know

- A *tick* is 200 ms. All timers count in ticks unless a comment says otherwise.
- Much of the work runs in deferred procedures, which the kernel calls soon after an interrupt. Code that shares data with them raises the
  interrupt level first (`s_irql`).
- Packets and sockets have addresses and ports in network order, the high byte first. 127.0.0.1 is 0x100007f.
- Through an ordinary socket a datagram reaches this console itself, everybody on the local network (then it is protected with the key that
  all consoles with this program have), and the consoles and servers with a channel. Unprotected packets to other machines need a socket
  with `k_socket_plain`.
- A good result of `sendto` means that the stack has taken the packet, not that it was sent.
- Nothing tells the sockets that the cable was pulled out: `c_stack::chip_check_cable` only sets the chip for the new state. Streams break
  and channels close when their time is over.
- Another network chip needs no change of the stack, but an object with the functions of `s_driver` ([xnet.h](../../include/xnet.h)). If the
  processor block has one at the start, the stack calls it in place of all that [chip.cpp](chip.cpp) does with the chip.
  [cable_driver.cpp](../../native/xnet/console/cable_driver.cpp) is one.
- [NATIVE_NETWORK.md](../../docs/NATIVE_NETWORK.md) shows what goes over the cable, packet by packet, and lists all that the library needs from
  outside.
- The checksum was written by hand in assembly. [in_c/xnet](../../in_c/xnet) has it in C.
