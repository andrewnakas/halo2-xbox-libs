# The network library runs

[src/xnet](../src/xnet/README.md) is the whole network of the console, from the chip up to the sockets of the game. This page is for those who
want to use it on another system. On Linux two consoles with it find each other, open streams and protected channels, and lose packets on the way. The
cable between them is a program, and so is the clock: nothing here opens a socket of your computer, and every run is the same each time.

The original does all of this a second time in an emulator, with the same kernel under it and the same cable. Each packet that goes out, each
result that a program sees and the time of both are compared. They are equal.

[NATIVE.md](NATIVE.md) says what to type, which options the compiler needs, and how the library is built. The runs of the tests can be looked at one
by one: `python native/run_tests.py --show NAME` prints what goes over the cable, in words.

- [What a port has to give](#what-a-port-has-to-give): a few changes, a driver, a kernel
- [What goes over the cable](#what-goes-over-the-cable): the runs, one after the other
- [What the comparison shows](#what-the-comparison-shows), and what has not run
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

- **A pointer to a method is two addresses long** in gcc and clang, and one in the original; its records have no more room.
  [method_pointers.h](../native/xnet/include/method_pointers.h) has a type of one address that is called in the same way, and `build.py` puts it in the
  place of each such pointer.
- **The names of the sockets are taken.** The library defines `socket`, `send`, `recv`, `select`, `bind`, `connect` and `shutdown`, and so does
  your system. If one program is to have both, rename those of the library.
- **Numbers written `5i64`** are `5LL` elsewhere. `build.py` changes them.
- **An enum with the constant `0x80000000`** has a sign for the old compiler, and none for those of today. Nothing in the network and the online
  library depends on that; `-Wsign-compare` shows a place where a new line would.
- **Records in packets lie at odd addresses.** An x86 does not mind. For an ARM clang takes care of it with
  `-fmax-type-align=1`; with another compiler these places need `memcpy` or packed records, and
  `python native/run_tests.py xnet --on x86-32-clang --option=-fsanitize=undefined` names them while the runs go.
- **One line reads two bytes too many**: `(word)(dword &)port` in [channel_messages.cpp](../src/xnet/channel_messages.cpp) is so for the bytes
  of the original ([STEERED.md](STEERED.md)). Write `port`. With that change the address sanitizer of gcc finds nothing in any run.

### With 64 bits

A program can have its data and its stack anywhere: the records that it shares with the library, such as `s_buffer`, have whole addresses. Two places keep
32 bits for one: the handle of a socket, and the blocks of the chip. A port for such a processor gives two functions, `short_address` and
`from_short_address`, which turn an address into such a number and back. [short_addresses.cpp](../native/console/short_addresses.cpp) has them in ten lines.
[NATIVE_64_BITS.md](NATIVE_64_BITS.md#one-idea) says what they count on: the memory that the library takes from the kernel lies in one stretch.

### Parameters

How long the network waits, how often it tries and how much memory it takes, a program can say when it calls `XNetStartup`; for each value that is 0
the default of the library counts. `s_parameters` in [xnet.h](../include/xnet.h) has them all. The defaults of the original are not in the sources; those
of the library built here are values of our own, [start_parameters.h](../native/xnet/include/start_parameters.h). The programs of the runs give the same
values to the original, so the times on this page are not those of the game.

### A driver for the network chip

Every port has to write this, because no other machine has this chip. [cable_driver.cpp](../native/xnet/console/cable_driver.cpp) is a whole one in
180 lines. It is an object with the functions of `s_driver` ([xnet.h](../include/xnet.h)), and the library finds it in `network_driver` in the
block of the processor. Then it touches no register. The first line builds a [title that runs alone](../native/title/alone/main.cpp) with a driver of your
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
- **Bring short packets to 60 bytes**, the shortest that Ethernet allows. The library sends shorter ones, and drops what comes in with less than 42.
- **Choose what comes in.** Pass on what goes to the console's own hardware address and to everybody, and nothing else. `packet_received` gets
  the data behind the Ethernet header, and `k_driver_broadcast` for a packet to everybody.
- **Leave two bytes in front of a packet that comes in**, so that the IP header behind the 14 bytes of the Ethernet header lies at a multiple of 4.
- **Call the library at the interrupt level `DISPATCH_LEVEL`**, never above it. An interrupt of the chip queues a deferred call, and that one
  does the work.
- **`set_mac`** changes the hardware address, and writes the new one to `*old` as well. The library puts that into its packets, and does not
  change it itself.

Who wants to keep [chip.cpp](../src/xnet/chip.cpp) can: [made_up_chip.cpp](../native/xnet/console/made_up_chip.cpp) is the chip in software,
with its registers and its two rings of blocks, as far as the library uses it. The runs `chip_...` drive it. It shows one thing about the original: a packet
whose memory goes over the end of a page takes two blocks of the ring. So where the memory lies can change when a packet leaves.

### A kernel

The library asks for the functions and variables below. Each has the name and the meaning of the public ones of Windows NT and Win32, but for the
ciphers. [native/console](../native/console), on which the sound library runs, too, [system.cpp](../native/xnet/console/system.cpp),
[devices.cpp](../native/xnet/console/devices.cpp) and [ciphers.cpp](../native/xnet/console/ciphers.cpp) have them all, 2,000 lines together.

| What | Names | What the library counts on |
| --- | --- | --- |
| The clock | `KeTickCount`, `KeQuerySystemTime`, `KeQueryPerformanceCounter`, `KeQueryPerformanceFrequency` | `KeTickCount` counts milliseconds and may start over. The date tells whether a kept lease still holds; one before 2002 does not count. The counter times the probes, and gives each stream its first number. |
| The interrupt level | `KeRaiseIrqlToDpcLevel`, `KfLowerIrql` | At `DISPATCH_LEVEL` nothing else runs that touches the network: no thread, no deferred call. When the level goes down, the queued calls run before the thread goes on. |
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

- `listen` and `accept` are not in the executable, because the game never waits for a stream.
  [listen_and_accept.cpp](../native/xnet/console/listen_and_accept.cpp) has both in 30 lines.
- An ordinary socket talks only to the console itself, to everybody on the local network, and through channels. One that is to talk to any
  machine needs the option `k_option_plain` with the address of the online library's object `c_client` as its value. Four bytes are read there.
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
          half of the 20 minutes later
          REQUEST, to the server alone         --------------->
                                               <---------------  ACK: another 20 minutes
```

If the server does not answer that last question, the console repeats it after half of the time that is left, but not more than once a minute, and asks
everybody when seven eighths of the 20 minutes are over. At their end the address is gone (`lease_ends`).

A lease of an hour or more is kept on the disk. After a new start the console only asks whether it still holds (`lease_kept`), and if the server
refuses, it begins with DISCOVER again (`lease_refused`). If somebody answers the ARP question, the console gives the address back with DECLINE,
and begins anew after ten seconds (`lease_taken`).

**Without a server** (`address`). DISCOVER goes out five times, one every four seconds. Then the console chooses an address of its own, which begins
with 169.254. It asks by ARP whether somebody has it, once a second: four times, then four times more, now already in the name of the new address. The
choice comes from the hardware address, so two consoles can choose the same: when each hears the other ask for it, both choose again (`both_choose`).

**By PPP over Ethernet** (`ppp`), the way to dial in. The console looks for a server and opens a session. Both say what they want for the link and
refuse what they do not know. The server sends a number, the console sends a digest of it with the password, and gets its address. Every 30
seconds it asks for a sign of life; when none has come for 100 seconds, the connection is over (`ppp_server_gone`).

**From the program** (`informed`). The settings can fix the address and even the hardware address. Then a DHCP server is only asked for the name
servers (INFORM). Without a cable the search ends at once, with an error (`no_cable`).

### Two consoles find each other, and datagrams

**ARP and UDP** (`datagrams`). b wants to send to 192.0.2.1 and does not know its hardware address. It asks everybody "who has 192.0.2.1?", a answers
"that is me" straight to b, and the packet that has waited goes out. a needs no question for the way back: it has learned b's address from the
question. Datagrams are not confirmed. If one is lost, nobody notices; if two change places or one comes twice, the program gets them so
(`datagrams_out_of_order`). 1,364 bytes fit into one; one byte more is an error. For an address that nobody has, the question goes out four times,
one a second.

**To everybody** (`broadcast`). An ordinary socket sends a protected packet: any console with the same program can read it, others cannot. In front of
it stands, for all to read, which program it is from. A plain socket sends an ordinary datagram to 255.255.255.255.

**Through a router** (`router`). The second console is in another network, so ARP asks for the router. That one cuts large packets into pieces. They
come in the wrong order, and the library puts them together again. If a router says that another one is better, the next packets go there
(`redirect`).

### A stream

TCP makes a stream of packets that can get lost. Each byte has a number, and each packet says which byte its sender expects next. That confirms
all bytes before it.

In `stream` b connects with SYN, a agrees with SYN and ACK, and b confirms. Then ten thousand bytes go each way, in pieces of 1,100, and with them
the confirmations. A FIN ends one direction. b has connected and closes first; a confirms the FIN and sends its own, and b confirms that. b's side
of the stream then stays for a minute, in case that last packet was lost. In `stream_ended_by_first` it is a that closes first, and a's side that
stays. If nobody listens at the port, the answer to the SYN is a RST, and `connect` fails at once (`refused`).

In `one_way_stream` only b sends, 40,000 bytes, and the program of a begins to read three seconds later. a confirms every second full packet at once,
and says each time how much room it still has, its *window*. When that is too small for another packet, b waits. It goes on when a's program reads.

`stream_with_losses` does the same on a bad cable. This is what happens to one lost piece; the numbers count a's bytes from 0, and what b sends of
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
- `secure_question_lost`: b asks again after the same 0.9 seconds.
- `secure_answer_twice`: the second answer finds an open channel and changes nothing.
- `secure_at_once`: both ask at the same moment. The question of the console with the higher hardware address counts; the other one is dropped.
- `secure_stream`, `secure_stream_with_losses`: a stream inside of the channel. If a piece is repeated, it gets a new number in the channel and is
  encrypted anew, so nobody who listens sees that it is the same.
- `shut_down`: b is switched off. The library sends a last packet that closes the channel, so a second later `XNetGetConnectStatus` of a says 3, no channel.
- `match`: both ask for the state of the channel in each picture, 30 times a second, and send a datagram, as the game does; after three seconds they send
  only once a second. At 4.0 the cable of b comes out. a goes on sending, and nothing tells it that nobody hears that: only when nothing has come for
  `lost_time`, here a minute, does `XNetGetConnectStatus` say 3, no channel, and not 2.
- `nobody_answers`: the same without the other console. a asks for a channel eleven times, a second apart (`connect_tries` is 10 here), and a second
  after the last question the state is 3.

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

### The other runs

| Run | What it shows |
| --- | --- |
| `tested_address` | Tests the address of the settings: is it free, is the router there? Only then it answers a ping. |
| `ppp_plain_password`, `ppp_wrong_password`, `ppp_offers` | The password as it is, with losses; a password that is refused; only the list of servers |
| `split` | Datagrams with a part that everybody can read |
| `voices` | Short packets of two voices through a channel, one from each side every 20 ms. The voice engine uses it for its run `over_the_network` |
| `waits`, `options` | All ways to wait for a datagram, or not to wait; all options of a socket |
| `probes` | Measures the way to the other console: small packets in pairs, and the time between them when they arrive |
| `search` | Asks three targets at once, as a game does that looks for others: one that answers, an address where nobody is, and a console that does not know the key. First for their data only, then with eight pairs. The first one has answered in the next picture, with the pairs after 0.6 seconds; the others are given up when all tries were in vain, here after 5 seconds. With the data only there are no times: both are 65,535 |
| `stream_when_counters_wrap` | `KeTickCount` starts over at 0 in the middle of the stream, as it does after 49.7 days |
| `direct_server` | A channel to a server whose key the program has |
| `leftovers` | Calls that no other run makes: a port that the home router passes on, two sockets with one port, `select` with three |
| `calculations` | Calls what only computes, thousands of times with made-up inputs: names, options, checksums, digests, ciphers, keys, routes |
| `kernel_ciphers` | The ciphers of our kernel, against published examples and Python |
| `chip_...` | Some of the runs above once more, with the made-up chip in the place of the driver |
| `nobody_lends`, `lease_...`, `renewal_refused`, `tested_address_...`, `informed_by_nobody` | Trouble with the address: the DHCP server is silent or refuses, or another machine has the address by now |
| `ppp_opens_late`, `ppp_bargains`, `ppp_same_number`, `ppp_gives_no_address`, and the other runs `ppp_...` | Trouble with the PPP server: it is late, does not know what the console wants, or gives no address |
| `network_without_memory`, `full_tables` | Trouble at home: memory for only a part of the network, one piece more each time; all sockets, keys and channels in use |
| `calls_too_early`, `probes_in_vain` | Calls before the network is started, and consoles that do not answer |

The runs with trouble are in [trouble_runs.py](../native/xnet/tests/trouble_runs.py), all others in [test_xnet.py](../native/xnet/tests/test_xnet.py).

## What the comparison shows

Each run happens with the original on both consoles, with each build on both, and with the original on one and a build on the other: that of clang for x86
with 32 bits, and those with 64. The builds are those of clang and gcc for x86 with 32 bits, and of clang for x86 with 64, for ARM with 32 and with 64, and
for Windows with 32 and with 64. All packets, results and times are equal, also those of the runs with the chip.
In the emulator the network library is the one of the executable. Under it is the same kernel, built from the same files. So a difference is a fault of
a C version, a fault of a source that its bytes have hidden, or a missing compiler option. What our kernel does wrong can be the same on both sides; so
each run also looks at the results themselves, and `kernel_ciphers` at the ciphers.

The runs go through 442 of the 444 functions of `src/xnet`. What they never reach:

- the challenge of the logon server that brings code of its own along (`run_server_code`);
- `s_packet_list::free_all`, which frees packets without a word to their owners. Its two callers are the end of the network and of the list of neighbors, and
  by then all packets have been given back;
- damaged messages: the runs lose, delay, double and reorder packets, but change none;
- a real ARM: these programs ran in the emulator qemu;
- a real network, and a real console on the other side.
