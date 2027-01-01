# The network library runs

[src/xnet](../src/xnet/README.md) handles the network from the chip to the game's sockets. On Linux two simulated consoles
find each other, open streams and protected channels, and lose packets. A simulated clock and cable make runs repeatable.
No test packet goes through a host socket.

The emulator runs the original with the same kernel and cable. Outgoing packets, logged results and their times match.
For build options see [NATIVE.md](NATIVE.md). With 32-bit x86 Clang, `python native/run_tests.py --show NAME`
prints the traffic for one run.

- [What a port has to give](#what-a-port-has-to-give): a few changes, a driver, a kernel
- [What goes over the cable](#what-goes-over-the-cable): the runs, one after the other
- [NATIVE_TESTS.md](NATIVE_TESTS.md#xnet-the-network): the other runs, what was compared, and what has not run
- [NATIVE_ONLINE.md](NATIVE_ONLINE.md): the library above this one, against a made-up service

| Folder or file | What it is |
| --- | --- |
| [console/](../native/xnet/console) | The driver, and what else the library asks of the console besides the kernel, which is in [native/console](../native/console). [console.h](../native/xnet/console/console.h) lists the files. |
| [programs/](../native/xnet/programs) | The programs that use the network as a game does. [programs.h](../native/xnet/programs/programs.h) says what is where. |
| [include/](../native/xnet/include) | A pointer to a method that is as long as an address, the parameters with which the programs start the network, and the list of records that are longer with 64 bits |
| [rest.cpp](../native/xnet/rest.cpp) | Three functions that the original only finds by their addresses |
| [native/xonline](../native/xonline) | The same for the [online library](NATIVE_ONLINE.md) |
| [tests/](../native/xnet/tests) | The cable, the servers, and the runs, in Python: [world.py](../native/xnet/tests/world.py), [machines.py](../native/xnet/tests/machines.py), [test_xnet.py](../native/xnet/tests/test_xnet.py) |

## What a port has to give

### What no option helps with

- **A pointer to a method is two addresses long** in these gcc and clang builds. The original reserves room for one address.
  [method_pointers.h](../native/xnet/include/method_pointers.h) has a type of one address that is called in the same way, and `build.py` puts it in the
  place of each such pointer.
- **The names of the sockets are taken.** The library defines `socket`, `send`, `recv`, `select`, `bind`, `connect` and `shutdown`, and so does
  your system. If one program is to have both, rename those of the library.
- **Numbers written `5i64`** are `5LL` elsewhere. `build.py` changes them.
- **An enum with the constant `0x80000000`** has a sign for the old compiler, and none for those of today. Nothing in the network and the online
  library depends on that; `-Wsign-compare` shows a place where a new line would.
- **Records in packets lie at odd addresses.** An x86 does not mind. For an ARM clang takes care of it with
  `-fmax-type-align=1`; with another compiler these places need `memcpy` or packed records, and
  `python native/run_tests.py xnet --on x86-32-clang --option=-fsanitize=alignment` names them while the runs go.
- **One line reads two bytes too many**: `(word)(dword &)port` in [channel_messages.cpp](../src/xnet/channel_messages.cpp) is so for the bytes
  of the original ([STEERED.md](STEERED.md)). Write `port`, as native/ does in its copy ([instead](../native/instead/README.md)).

### With 64 bits

A program can have its data and its stack anywhere: the records that it shares with the library, such as `s_buffer`, have whole addresses. Two places keep
32 bits for one: the handle of a socket, and the blocks of the chip. A port for such a processor gives two functions, `short_address` and
`from_short_address`, which turn an address into such a number and back. [short_addresses.cpp](../native/console/short_addresses.cpp) has them.
[NATIVE_64_BITS.md](NATIVE_64_BITS.md#one-idea) says what they count on: the memory that the library takes from the kernel lies in one stretch.

### Parameters

Pass an `s_parameters` record ([xnet.h](../include/xnet.h)) to `XNetStartup` to set timeouts, retries and memory limits.
Zero selects the default for that field. The library clamps other values to their limits. It accepts the old and current record sizes.
Any other size selects defaults for the whole record.

This build uses [test settings](../native/xnet/include/start_parameters.h). The tests pass the same values to the original.
Times here describe those runs. The game's defaults are absent from the sources.

### A driver for the network chip

Supply your own driver or simulate the chip for `chip.cpp`. The [cable driver](../native/xnet/console/cable_driver.cpp)
implements `s_driver` ([xnet.h](../include/xnet.h)). The library finds it through `network_driver` in the processor block
and leaves the registers alone. The first line builds a [title that runs alone](../native/title/alone/main.cpp) with a driver of your
own, in a file with the same name, in place of that one. The title looks for an address as soon as it starts. To run it you need your executable:

```
python native/build.py title --own=native/title/alone/main.cpp --own=my/cable_driver.cpp
build/native/x86-32-clang-own/title
```

What a driver has to do:

- **`start`** writes the hardware address of the console to `mac`, says in `connected` whether a cable is there, and returns 0. `run` brings the
  object of the library whose functions the driver calls: `packet_received`, `packet_sent` and `has_room`.
- **Give every packet back.** `send` hands over a packet with its Ethernet header. Its memory stays in use until the driver calls `packet_sent`.
  `stop` has to give back those that are still on their way, too, or their memory is lost.
- **Call `has_room`** after `send_ready` has said no, as soon as there is room again. The library asks before each packet and otherwise waits.
- **Bring short packets to 60 bytes** before the Ethernet checksum. In the tests `world.py` adds the zeros. The cable driver drops packets shorter than 42 bytes or longer than 1,518.
- **Choose what comes in.** Pass on what goes to the console's own hardware address and to everybody, and nothing else. `packet_received` gets
  the data behind the Ethernet header, and `k_driver_broadcast` for a packet to everybody.
- **Leave two bytes in front of a packet that comes in**, so that the IP header behind the 14 bytes of the Ethernet header lies at a multiple of 4.
- **Call the library at the interrupt level `DISPATCH_LEVEL`**, never above it. An interrupt of the chip queues a deferred call, and that one
  does the work.
- **`set_mac`** changes the hardware address and writes it to `*old` as well. The library calls it with the second magic number and version 1 or later.
  From version 2 on it can also call `flush` to finish all sends.

Who wants to keep [chip.cpp](../src/xnet/chip.cpp) can: [made_up_chip.cpp](../native/xnet/console/made_up_chip.cpp) is the chip in software, with its
registers and its two rings of blocks, as far as the library uses it. The runs `informed`, `long_stream`, `cable_of_the_chip` and `rare_moments_of_the_chip`
drive it. It shows one thing about the original: a packet whose memory goes over the end of a page takes two blocks of the ring. So where the memory lies
can change when a packet leaves.

### A kernel

The library asks for the functions and variables below. Each has the name and the meaning of the public ones of Windows NT and Win32, but for the
ciphers. [native/console](../native/console), on which the sound library runs, too, [system.cpp](../native/xnet/console/system.cpp),
[devices.cpp](../native/xnet/console/devices.cpp) and [ciphers.cpp](../native/xnet/console/ciphers.cpp) provide them.

| What | Names | What the library counts on |
| --- | --- | --- |
| The clock | `KeTickCount`, `KeQuerySystemTime`, `KeQueryPerformanceCounter`, `KeQueryPerformanceFrequency` | `KeTickCount` counts milliseconds and may start over. The date tells whether a kept lease still holds; one before 2002 does not count. The counter times the probes, and gives each stream its first number. |
| The interrupt level | `KeRaiseIrqlToDpcLevel`, `KfLowerIrql` | At `DISPATCH_LEVEL` nothing else runs that touches the network: no thread, no deferred call. When the level goes below `DISPATCH_LEVEL`, the queued calls run before the thread goes on. |
| Deferred calls | `KeInitializeDpc`, `KeInsertQueueDpc`, `KeRemoveQueueDpc` | One after the other, in their order, at `DISPATCH_LEVEL`. A call that is in the queue is not queued twice. |
| Timers | `KeInitializeTimerEx`, `KeSetTimerEx`, `KeCancelTimer` | One timer every 200 milliseconds is the heart of the library: repeating, renewing, and ending what is silent. |
| Waiting | `KeSetEvent`, `KeWaitForSingleObject`, `KeWaitForMultipleObjects`, `WaitForSingleObject`, `Sleep`, `ObReferenceObjectByHandle`, `ObfDereferenceObject`, `ExEventObjectType` | Only events, and only until any one of several is set. The library makes and clears the events in its own records itself, by the fields of `KEVENT`. |
| Memory | `ExAllocatePoolWithTag`, `ExFreePool`, `LocalAlloc`, `LocalFree` | Also asked for in deferred calls. After the stop all of it has come back; each run looks at that. |
| Errors | `GetLastError`, `SetLastError`, `RtlNtStatusToDosError` | Each thread has its own last error. |
| Ciphers | `XcSHAInit_2d6f90`, `XcSHAUpdate_2d6f8a`, `XcSHAFinal_2d6f84`, `XcHMAC_2d6f96`, `XcRC4Key_36d1ee`, `XcRC4Crypt_36d1e8`, `XcDESKeyParity_36d200`, `XcKeyTable_36d1fa`, `XcBlockCryptCBC_36d1f4`, `XcModExp_36d206`, `XcVerifyPKCS1Signature_36d20c` | SHA-1, its HMAC, RC4, DES and triple DES in blocks that depend on each other, and powers modulo a number of 768 bits, the lowest dword first. The last one checks a signature of the maker of the console; nobody else can make one, so here a made-up digest counts as good. |
| Keys | `XboxLANKey`, `XboxHDKey`, `XePublicKeyData` | The first goes into the key for packets to everybody, so all consoles that are to hear each other need the same. The second signs the settings on this disk. |
| Settings | `ExQueryNonVolatileSetting_2d6f9c`, `NtOpenFile`, `NtReadFile`, `NtWriteFile`, `NtClose`, `RtlInitAnsiString` | The first gives the hardware address, if there is no driver. The others reach the sectors 8 to 31 of the hard disk: address, names, passwords, and the last lease. |
| Noise for the random numbers | `MmQueryStatistics`, `GetDiskFreeSpaceExA`, `HalDiskModelNumber`, `HalDiskSerialNumber` | See below. |
| The cable | `PhyGetLinkState` | With a driver, too: the search for an address asks it at the start. |
| The program | `g_executable`, `g_processor`: two records of [console_records.h](../include/console_records.h) | The header of the program has its number, its version, and a key that goes into the one for packets to everybody. The block of the processor has the driver. |
| Texts and arithmetic | `MulDiv`, `MultiByteToWideChar`, `_strnicmp`, `_wcsnicmp`, `memcpy`, `memset`, `strlen` | As everywhere. |
| When the console is switched off | `HalRegisterShutdownNotification` | It may do nothing. |
| Only the chip | `HalGetInterruptVector`, `KeInitializeInterrupt`, `KeConnectInterrupt`, `KeDisconnectInterrupt`, `KeStallExecutionProcessor`, `MmAllocateContiguousMemoryEx`, `MmFreeContiguousMemory`, `MmGetPhysicalAddress`, `MmLockUnlockBufferPages`, `PhyInitialize` | With a driver nobody calls them. |
| Only a challenge of the logon server | `ObReferenceObjectByName`, `IoBuildSynchronousFsdRequest`, `IofCallDriver` | Another service need not ask for that. |
| The online library | `c_client::network_get_session`, `network_make_request`, `network_check_reply`, `network_get_service_address` | Its tickets, and the addresses of its servers. They are only called for channels to servers. |

The kernel here has one thread at a time, and a chip interrupts only while the clock goes on, so the interrupt level is a number. Where threads really
run at the same time, it has to be a lock that keeps out all others; the console has only one processor, and the library counts on that. This was not
tried.

**Random numbers.** The library makes a stream of RC4 from the noise and from 20 bytes that the last start has put on the disk. `random_bytes`
does not write the stream into the buffer, but mixes it with what is there, often a new variable on the stack. For a port that is good. A run
that has to be the same twice needs two things: RC4 that clears the buffer first, as in `ciphers.cpp`, and settings on the disk from the start,
because without them the 20 bytes are what lies on the stack, too.

### Good to know for the program above it

- `listen` and `accept` are missing from the library.
  [listen_and_accept.cpp](../native/xnet/console/listen_and_accept.cpp) provides `stream_listen` and `stream_accept`.
- An ordinary socket talks only to the console itself, to everybody on the local network, and through channels. One that is to talk to any
  machine needs the option `k_option_plain` with the address of the online library's object `c_client` as its value. Give 4 as the size. The library checks the address itself. A split socket refuses this option.
- To hear packets to everybody a socket needs `SO_BROADCAST`, too, not only to send them.
- A stream with data in both directions sends some packets twice though nothing was lost, because it takes data for confirmations that bring nothing
  new (`c_stack::tcp_receive_ack` in [tcp_data.cpp](../src/xnet/tcp_data.cpp)). In the run `stream` that happens to b's first packet. The other
  side drops the second one, so it only costs time.

## What goes over the cable

The consoles are called a and b. A packet leaves when its bits are through, at 100 megabits a second, and arrives 0.2 milliseconds later. Where a row
of letters in [test_xnet.py](../native/xnet/tests/test_xnet.py) says so, it is lost, comes twice or comes late. The times below are seconds from the
moment when the consoles are switched on; most waiting ends on a tick of 0.2 seconds. The addresses are from the three networks that are set apart
for examples (RFC 5737): 192.0.2.x, 198.51.100.x and 203.0.113.x.

### The address

**From a server** (`lease`). DHCP is the protocol with which a machine is lent an address. The console asks everybody, a server offers an address,
the console asks for exactly this one, and the server agrees. Then it asks the local network by ARP, the protocol that finds the hardware address
for an IP address, whether somebody has it already. If nobody answers for a second, the address is its own.

```
seconds   console a                                              DHCP server
  0.2     DISCOVER: who lends me an address?   --------------->
  0.2                                             lost   X-----  OFFER: 192.0.2.1, for 20 minutes
  4.2     DISCOVER, once more                  --------------->
  4.2                                          <---------------  OFFER: 192.0.2.1, for 20 minutes
  4.2     REQUEST: I take 192.0.2.1            --------------->
  4.2                                          <---------------  ACK: it is yours
  4.2     ARP to everybody: who has 192.0.2.1? --------------->
          one second of silence
  5.2     ARP to everybody: 192.0.2.1 is me    --------------->
          the network starts again and takes a new lease
          halfway through that lease
          REQUEST, to the server alone         --------------->
                                               <---------------  ACK: another 20 minutes
```

Until seven eighths of the lease have elapsed, the console asks only the server. Then it broadcasts until expiration.
In each phase it waits half the remaining time before retrying, at least a minute unless the phase ends sooner.
Without an answer the console loses the address (`lease_ends`).

In these tests the console saves up to seven days of a lease if at least an hour remains and the year is 2002 or later.
On restart it asks whether the lease still holds (`impossible_leases`). A refusal starts DISCOVER again (`lease_refused`).
If another machine answers ARP, the console sends DECLINE and starts over after ten seconds (`lease_taken`).

**Without a server** (`address`). In this run the console sends DISCOVER five times at four-second intervals.
The flag `k_parameters_choose_without_dhcp` lets it choose a 169.254 address. Without that flag or a saved lease, the search fails.
The console sends four ARP queries a second apart, then four more using the new address. It bases the first choice on the hardware
address. Two consoles can choose the same address (`both_choose`). The next choice is random.

**By PPP over Ethernet** (`ppp`), the way to dial in. The console looks for a server and opens a session. Both say what they want for the link and
refuse what they do not know. The server sends a number, the console sends a digest of it with the password, and gets its address. In `ppp_server_gone` the console waits more than 30 seconds of silence\nbefore probing the server. It waits over 30 seconds between probes and disconnects after more than 100 seconds of silence.

**From the program** (`informed`). The settings can fix the address and even the hardware address. Then a DHCP server is only asked for the name servers
(INFORM), and only if these are not fixed as well. Without a cable the search ends at once, with an error (the second console of `address`).

### Two consoles find each other, and datagrams

**ARP and UDP** (`datagrams`). b wants to send to 192.0.2.1 and does not know its hardware address. It asks everybody "who has 192.0.2.1?", a answers
"that is me" straight to b, and the packet that has waited goes out. a needs no question for the way back: it has learned b's address from the
question. Datagrams are not confirmed. If one is lost, nobody notices; if two change places or one comes twice, the program gets them so
(`datagrams_out_of_order`). Here 1,364 bytes fit into one. One byte more is an error. A channel allows 1,304 bytes. For an address that nobody has, the question goes out four times,
one a second.

**To everybody** (`broadcast`). An ordinary socket sends a protected packet: any console with the same program can read it, others cannot. In front of
it stands, for all to read, which program it is from. The receiver gets 0.0.0.1 as the sender's address, to which nobody can answer: a program that wants to be
found puts its own address into the data (`XNetGetTitleXnAddr`). A plain socket sends an ordinary datagram to 255.255.255.255.

**Through a router** (`router`). The second console is in another network, so ARP asks for the router. That one cuts large packets into pieces. They
come in the wrong order, and the library puts them together again. If a router says that another one is better, the next packets go there
(`redirect`).

### A stream

TCP makes a stream of packets that can get lost. Each byte has a number, and each packet says which byte its sender expects next. That confirms
all bytes before it.

In `stream` b connects with SYN, a agrees with SYN and ACK, and b confirms. Then ten thousand bytes go each way, in pieces of 1,100, and with them the
confirmations. A FIN ends one direction. b has connected and closes first; a confirms the FIN and sends its own, and b confirms that. b's side of the stream
then stays for a minute, in case that last packet was lost. In `stream_when_counters_wrap` it is a that closes first, and a's side that stays; and
`KeTickCount` starts over at 0 in the middle of that stream, as it does after 49.7 days. If nobody listens at the port, the answer to the SYN is a RST, and
`connect` fails at once (`connects_in_vain`). The same socket may then try another port or machine, but as in the original not the same one again: that
gives 10048, because the library takes the socket itself for an old stream to there.

In `one_way_stream` only b sends, 40,000 bytes, and the program of a begins to read three seconds later. a confirms every second full packet at once,
and says each time how much room it still has, its *window*. When that is too small for another packet, b waits. It goes on when a's program reads.

`stream_with_losses` repeats the two-way run `stream` on a bad cable. This is what happens to one lost piece; the numbers count a's bytes from 0, and what b sends of
its own is left out:

```
console a                                                console b
bytes    0 to 1099             --------------------->
bytes 1100 to 2199             --------------------->
bytes 2200 to 3299             --------------------->
bytes 3300 to 4399             -----X  lost
bytes 4400 to 5499             --------------------->    keeps them: a piece is missing in front of them
                               <---------------------    ACK: I wait for byte 3300
bytes 5500 to 6599             --------------------->
                               <---------------------    ACK: I wait for byte 3300
  and so on, up to byte 9999
                               <---------------------    ACK: I wait for byte 3300, for the fourth time without any news
bytes 3300 to 4399, once more  --------------------->    now all of it is there, and goes to the program
                               <---------------------    ACK: I wait for byte 10000
```

That takes less than a millisecond, because a does not wait for its timer. The timer is for a loss that nothing follows. b's FIN shows it: the first
one comes while a piece in front of it is missing, so a cannot take it yet; the second one, at 1.6, is lost; the third one, at 3.6, ends the
stream. In `long_stream` 14 packets in a row get lost. Then a stream begins slowly, with one packet at a time, until confirmations come again.

### The secure session

A channel is a protected connection between two consoles, and all that they send each other goes through the same one. Before that, the game gives
both the same key: here a makes one, and tells it to everybody on the local network in a protected packet. The first datagram for the other
console then opens the channel. In `secure_answer_lost` that is b's:

```
seconds   console b                                                console a
  0.7     has 'hello' for a, keeps it, and asks for a channel:
          a random number, b's public number, and a digest
          that only a holder of the key can make           ------->  makes the keys of the channel, and answers:
  0.7                                              lost   X-------   a random number of its own, a's public number, a digest
  1.6                                                      <-------  has heard nothing, and answers again with the same numbers
  1.6     has heard nothing either, and asks again         ------->
  1.6     gets the answer, makes the same keys, and sends
          'hello', encrypted                               ------->  the first good packet: the channel is open here, too
  1.6     has its keys already, and changes nothing        <-------  answers the second question as well
  1.6                                                      <-------  'welcome', encrypted
 20       a sign of life each way, because nothing was
          sent for 15 seconds or more; again at 35 and 50  <------>
 51       closes the channel: a last message               ------->
```

From its own private number and the public number of the other side each console computes the same secret, which nobody can work out who has only
listened (the exchange of Diffie and Hellman). That secret and both random numbers make the keys of this one channel, for each direction a key for
the digests, one for the cipher, and a start value for the encryption.

- `secure`: nothing is lost, and 'hello' arrives 0.7 milliseconds after the question went out.
- `secure_question_lost`: b asks again after the same 0.9 seconds. Then the answer comes twice: the second one finds an open channel and changes nothing.
- `secure_stream_with_losses`: a stream inside of the channel. If a piece is repeated, it gets a new number in the channel and is encrypted anew, so nobody
  who listens sees that it is the same.
- `shut_down`: b is switched off. The library sends a last packet that closes the channel, so a second later `XNetGetConnectStatus` of a says 3, no channel.
- `match`: both ask for a channel at the same moment. The question of the console with the higher hardware address counts; the other one is dropped. Then
  both ask for the state of the channel in each picture, 30 times a second, and send a datagram, as the game does; after three seconds they send only once a
  second. At 4.0 the cable of b comes out. a goes on sending, and nothing tells it that nobody hears that: only when nothing has come for `lost_time`, here
  a minute, does `XNetGetConnectStatus` say 3, no channel, and not 2.
- `nobody_answers` uses the test setting `connect_tries` of 10. Console a asks eleven times, a second apart.
  If nobody answers, the state becomes 3 after the last question.
- `back_again`: the power of b goes, so nothing tells a that it has left, and ten seconds later b is on again and asks for a channel. a still has the old
  one. It answers, and closes the old channel in the same moment: `XNetGetConnectStatus` of a says 3 in the next picture, not after `lost_time`. A question
  with a new random number is how the library sees that the other console has begun anew (`c_stack::receive_console_message` in
  [channel_messages.cpp](../src/xnet/channel_messages.cpp)).

**Through two home routers** (`online`). A home router gives all of its machines one address on the internet, and lets a packet in only if one has
gone out before to where it comes from. A made-up online service helps. Both consoles have a channel to it.

```
seconds   console b            router of b    service    router of a      console a
  2.6     asks a for a channel --------------------------------->X  nobody inside has written there: dropped
  3.6     asks the service to invite a  --------->
  3.6     asks a again         --------------------------------->X  dropped
  3.6                                             ------------------------->  you are invited by b
  3.6                          <-------------------------------------------  a answers b, and so opens its own router
  3.6     asks a for a channel --------------------------------------------->
  3.6                          <-------------------------------------------  answers: the channel can be opened
          'hello', encrypted   --------------------------------------------->
```

Before that each console signs in: it asks the logon server for a channel, solves a challenge, and gets its number. The service tells it how its
router looks from outside. `online_with_losses` does the same with lost packets, `online_probes` measures the way to the other console.

### Names

In `names` the console asks a name server for the address of a name, with one small message each way (DNS). The second question is lost. After three
seconds the console turns to its other name server, but nobody has that one's address, so ARP finds nothing. After three more it asks the first one
again, and gets its answer. A name that does not exist gives `WSAHOST_NOT_FOUND`; one for which no answer ever comes gives `WSAETIMEDOUT` after
nine seconds.

### The cable is pulled out

In `cable` b sends 32 bytes a second. At 10.0 its cable comes out, and at 13.0 it goes in again. The library does not tell the program: `send`
goes on taking bytes. The driver throws the packets away as if they had been sent, the stream repeats them after a growing time, and at 13.6 the
one that is due gets through. All that has piled up follows at once.

If the cable stays out (`cable_stays_out`), `send` fails after 16 seconds, when enough tries were in vain. a only receives, so it never notices: its
`recv` ends because the program has set a limit of a minute.
