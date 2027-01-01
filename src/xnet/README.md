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
4. `c_stack::output_run` ([output.cpp](output.cpp)) takes packets from the queue while the chip has room.

## How it works

**A datagram, from the socket to the wire.** A *datagram* is a packet that travels alone, by the protocol UDP.

1. `sendto` leads to `c_stack::call_wsa_send_to` ([socket_calls.cpp](socket_calls.cpp)). It checks the address, and gives the socket a port
   if it has none. With a full buffer `c_stack::socket_send` ([sockets.cpp](sockets.cpp)) waits or returns `WSAEWOULDBLOCK`.
2. `c_stack::udp_send` ([udp.cpp](udp.cpp)) copies the data into a packet. The address and socket flags decide the kind.
   Packets to a channel's made-up address, 0.n.n.i, are protected. So is what goes to everybody, unless the socket has `k_socket_plain`.
3. `c_stack::send_packet` looks for the channel behind such an address. For a new console channel,
   `c_stack::channel_keep_packet` ([channels.cpp](channels.cpp)) starts the connection, then queues the packet. A closed channel drops it.
4. `c_stack::send_protected_packet` ([channel_packets.cpp](channel_packets.cpp)) gives the packet a number, encrypts its secret part, and
   signs all of it with a digest that only a holder of the key can make.
5. `c_stack::ip_send` ([ip.cpp](ip.cpp)) writes the checksums. For ordinary unicast it uses a saved route or calls
   `c_stack::route_find` ([routes.cpp](routes.cpp)) to select a direct route or a router. The broadcast to 255.255.255.255 skips this lookup.
6. `c_stack::output_add` queues the packet. For 255.255.255.255, `c_stack::output_run` ([output.cpp](output.cpp)) skips ARP and calls
   `output_send` with all six Ethernet destination bytes set to FF. A local channel already knows the hardware address. For an unknown
   neighbor the packet waits while `c_stack::arp_find` ([arp.cpp](arp.cpp)) asks for the address.
7. `c_stack::chip_send` ([chip.cpp](chip.cpp)) tells the chip where the packet lies. When it has been sent, `c_stack::chip_finish_sent`
   releases it.

**A datagram that comes in.** The chip writes packets into a ring of buffers with 2 KB each, as many as `max_receives` says.
`c_stack::chip_receive` ([chip.cpp](chip.cpp)) looks through the filled ones and gives them back to the chip at once.
`c_stack::receive_packet` ([output.cpp](output.cpp)) sorts by type, and `c_stack::ip_receive_packet` ([ip.cpp](ip.cpp)) checks the IP header,
its checksum and the addresses. Protected packets come to the port 3074, or to another one that was agreed with the home router:
`c_stack::receive_protected_packet` ([channel_packets.cpp](channel_packets.cpp)) finds the channel, checks number and digest, and decrypts.
`c_stack::udp_deliver` ([udp.cpp](udp.cpp)) hands the data to a call that waits, or keeps it for a later `recvfrom` if the socket has room.

**A console finds another one on the cable.** The game sends a protected datagram to 255.255.255.255. Both sockets need `SO_BROADCAST`. Only
a console with the same program can read it (`c_stack::send_protected_packet` without a channel). It comes from 0.0.0.1, where nobody can be reached: who wants to
be found puts its address (`XNetGetTitleXnAddr`, 3cd17d) and a key (`XNetCreateKey`, 3cd0cb) into the data. With both the next step is possible.

**A channel opens.** Both consoles have been given the same key (`XNetRegisterKey`, 3cd0d6). The first packet to the made-up address of the other one
(`XNetXnAddrToInAddr`, 3cd0ec) starts `c_stack::channel_ask_console` ([channel_messages.cpp](channel_messages.cpp)). The request does not contain the key, but
its id, a signature made with it, and a new random number, the *nonce*; the answer brings the nonce of the other side. On the local network both also bring a
public number for a key exchange (Diffie-Hellman). From all this `c_stack::channel_derive_keys` ([keys.cpp](keys.cpp)) makes keys for this channel only. The side
that has asked then sends what has waited (`c_stack::channel_opened`), the other one when the first good packet comes.

**Through two home routers.** On a retry `c_stack::channel_ask_console` can also ask the server to pass on an *invitation*.
It skips this step if both consoles have the same outside address. The other console replies directly. `c_stack::receive_invitation`
tries the request again at the address and port of the reply.

**A packet is lost.** UDP does not retry. For a stream `c_stack::tcp_repeat` ([tcp_data.cpp](tcp_data.cpp)) resends the oldest unconfirmed packet.
The delay doubles within set limits. `c_stack::tcp_measure_round_trip` ([tcp_connection.cpp](tcp_connection.cpp)) adjusts the base delay.
Four duplicate ACKs can trigger `c_stack::tcp_repeat_early`. The limit `repeat_tries` counts the first send. At the limit `tcp_repeat` gives `WSAETIMEDOUT`.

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
| [socket_select.cpp](socket_select.cpp) | Checks which sockets are ready. It can wait up to a time limit. |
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
| [ppp.cpp](ppp.cpp) | Connects by PPP over Ethernet, with a name and password if requested. |
| **Services for the game and the online library** | |
| [network_entries.cpp](network_entries.cpp) | The calls that are not sockets: keys, channels, probes, own address. |
| [lookup.cpp](lookup.cpp) | Finds the address for a name (DNS). |
| [probes.cpp](probes.cpp) | Sends probes, small packets that measure the way to other consoles and to servers. |
| [probe_results.cpp](probe_results.cpp) | Turns the answers into times and rates. |
| [probe_listener.cpp](probe_listener.cpp) | Answers the probes of others. |
| [logon.cpp](logon.cpp) | The network's part of signing in: the channel to the logon server and its challenge. |

## Good to know

- A *tick* is 200 ms. The stack measures `s_timer` intervals in ticks. Socket waits have their own timeouts.
- Much of the work runs in deferred procedures, which the kernel calls soon after an interrupt. Code that shares data with them raises the
  interrupt level first (`s_irql`).
- Packets and sockets have addresses and ports in network order, the high byte first. 127.0.0.1 is 0x100007f.
- An ordinary socket can reach this console, broadcast on the local network with `SO_BROADCAST` (then it is protected with the key that
  all consoles with this program have), and reach consoles and servers with a channel. Unprotected packets to other machines need a socket
  with `k_socket_plain`.
- A good result of `sendto` means that the stack has taken the packet, not that it was sent.
- Nothing tells the sockets that the cable was pulled out: `c_stack::chip_check_cable` only sets the chip for the new state. Streams break
  and channels close when their time is over.
- Another network chip can use an `s_driver` ([xnet.h](../../include/xnet.h)) in the processor block. At startup
  [chip.cpp](chip.cpp) checks the driver’s magic number and calls its `start` function if it matches.
  [cable_driver.cpp](../../native/xnet/console/cable_driver.cpp) is one.
- [NATIVE_NETWORK.md](../../docs/NATIVE_NETWORK.md) shows what goes over the cable, packet by packet, and lists all that the library needs from
  outside.
- The checksum was written by hand in assembly. [in_c/xnet](../../in_c/xnet) has it in C.
