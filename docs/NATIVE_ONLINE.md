# The online library runs

[src/xonline](../src/xonline/README.md) is the client of the online service: signing in, friends, invitations, matches, statistics, stored files,
messages, teams. On Linux all of it runs against a service that is made up. This page shows, for each of these subjects, what the console asks,
what the service answers, in which order, and what a program has to call until it is done.

**Everything here is made up**: the servers, the players, their accounts and keys. The addresses are those that are set aside for documentation.
The servers are written in Python from the public descriptions of the protocols and from the comments of the sources. The tests read names
and paths from your executable, including the names of the ticket servers, the pages and the storage folders.
No packet leaves your PC, and nothing here has been tried with a real service.

[online_functions.h](../native/xonline/include/online_functions.h) declares all 93 functions that a program can call, by subject.

The native library and the original in an emulator share a simulated clock, cable and servers. The tests compare packet logs and
program output, including timing, selected results, data and file digests. See [test coverage](NATIVE_TESTS.md#xonline-the-online-service)
and [setup](NATIVE.md#what-to-type). Set `RETAIL_XBE` to your own `default.xbe` for the [tables](NATIVE.md#what-comes-from-your-executable).
With 32-bit x86 support and clang, `python native/run_tests.py --show signing_in` prints the packets for one run.
Replace `signing_in` with another run name to inspect it.

- [How a program uses the library](#how-a-program-uses-the-library), and [how a request travels](#how-a-request-travels)
- [Signing in](#signing-in), and [the home router](#the-home-router)
- [Friends, and who is there](#friends-and-who-is-there); [invitations](#invitations)
- [Matches](#matches), [statistics](#statistics), [rounds and their arbitration](#rounds-and-their-arbitration)
- [Stored files](#stored-files), [messages](#messages), [new content and new versions](#new-content-and-new-versions),
  [packages from a list of servers](#packages-from-a-list-of-servers)
- [Teams](#teams), [searches, names of games, feedback](#searches-names-of-games-feedback)
- [What a port has to give](#what-a-port-has-to-give); [NATIVE_TESTS.md](NATIVE_TESTS.md#xonline-the-online-service) has the runs in which something goes
  wrong, and what cannot run

| Folder | What it is |
| --- | --- |
| [native/xonline/programs](../native/xonline/programs) | The programs that call the library. A file can cover several runs. Begin with [starting.cpp](../native/xonline/programs/starting.cpp). |
| [native/xonline/console](../native/xonline/console) | The hard disk, and what else the library asks of the console. |
| [native/xonline/tests](../native/xonline/tests) | The servers, and the runs: which program meets which servers, and what has to come out. Begin with [online_world.py](../native/xonline/tests/online_world.py). |

## How a program uses the library

A call that needs a server does not wait for it. It gives back a *task* or adds work to one that is already running.
The program calls `XOnlineTaskContinue` with it, usually once in each frame of the game.
Keep calling the logon task while anyone is signed in. It maintains the connection and delivers news.

```cpp
static bool sign_in(const dword *services, long service_count, void *event)
{
	s_user known[16], players[4];
	dword count = 0;
	HRESULT result;

	XOnlineStartup(0);                                     // once, after the network was started
	XOnlineGetUsers(known, &count);                        // the accounts on this console
	memset(players, 0, sizeof(players));
	players[0] = known[0];                                 // up to four play here; the others stay empty
	if (FAILED(XOnlineLogon(players, services, service_count, event, &g_logon)))
		return false;
	while ((result = XOnlineTaskContinue(g_logon)) == 0)   // a game draws a frame meanwhile
		Sleep(20);
	return result == k_online_logged_on;
}
```

For a single request such as a match search, follow these steps.

1. Call `XOnlineMatchSearch`. On error, close any task it returned and stop.
2. In each frame call `XOnlineTaskContinue`, for the task of the logon and for each other one.
3. On success, here `k_online_done`, take the results with `XOnlineMatchSearchGetResults`. The results lie in the task.
4. Call `XOnlineTaskClose`. It also ends a task that is still at work. Closing the task of the logon signs out.

The friends list returns `k_online_news` for a change. After you ask it to finish, keep calling it until it returns `k_online_done` or an error.
The friends service can return `k_online_idle` while it waits for work.

| Result | What it says |
| --- | --- |
| `0` | not yet |
| `0x1500f0`, `k_online_done` | done |
| `0x1500f1`, `k_online_news` | something is new; the task goes on |
| `0x1510f0`, `k_online_logged_on` | somebody is signed in; the task goes on |
| `0x8007042a` | the server has said that it cannot do it |
| `0x800705b4` | A step timed out. The wait depends on the operation. File transfers in memory and service tasks have longer limits. |
| `0x80072746` | the connection broke off in the middle of the answer |
| `0x80151004`, `k_online_connection_lost` | nobody is signed in any longer |

A program can try a failed request again. Some downloads try another address on their own.

## How a request travels

Signing in opens a protected channel to the service ([NATIVE_NETWORK.md](NATIVE_NETWORK.md#the-secure-session) shows how). It stays open.
The console talks to the service in three ways. Downloads from a package's list of web servers use ordinary sockets.

- **Web requests** usually travel over a new stream inside the channel. The library sends one HTTP request and usually closes
  its end for writing. The reply comes back on the same stream.
- **Datagrams** carry short requests such as a round extension. A report can also go this way.
- **Channel messages** report player activity and deliver notices. A notice can include the numbers, types and flags of the
  last three messages. The console can then fetch a message or a list.

A server can request a delay between calls of the same kind in the `X-Delay` response header. For an early call, the method's
flags decide whether it waits, replaces the previous call, fails or proceeds.

## Signing in

The console proves who it is and who plays, and gets *tickets* for it. A ticket is encrypted with a key that only the servers have. The console
keeps it and shows it as it is. The method is Kerberos, a public one (RFC 4120, with the encryption of RFC 4757).

```
seconds   console                                            servers
  0.2     name server: where is the first server?   <----->  its address; the same for each one below
  0.2     this is my serial number                  ------>
                                                    <------  the account of this console, with its key
          waits 2 seconds, so that the servers all know it
  2.2     a ticket for the player: the time,
          encrypted with the player's key           ------>
                                                    <------  ticket 1, and its key
  2.2     a ticket for the console: ticket 1, and
          the time, encrypted with both keys        ------>
                                                    <------  ticket 2 for player and console
  2.2     a ticket for the services: ticket 2, and
          the list of the wanted services           ------>
                                                    <------  ticket 3, and for each service its port or an error
  2.2     asks for a channel, and shows ticket 3    ------>
                                                    <------  the channel is open
  2.23    presence: who plays here, and which lists
          of friends the console has already        ------>
                                                    <------  the lists that have changed, and whether messages wait
  2.25    signatures: a key for this session        ------>
                                                    <------  the key
  2.25    the logon: 0x1510f0
```

The account of the console, the tickets and the lists stay on the hard disk. The second logon needs none of the servers above the channel: it is
done 12 milliseconds after its start.

**The program** calls `XOnlineLogon` and then `XOnlineTaskContinue`, for as long as anybody is signed in. `XOnlineGetLogonUsers` says who is, and
`XOnlineGetServiceInfo` for each service whether it can be used. `XOnlineChangeLogonUsers` lets a player come or go without a new logon: only the
tickets are asked for again. The result of the task goes back to `0x1510f0` after two others that tell of the change.

| Run | What happens, and what the program sees |
| --- | --- |
| `signing_in` | A player signs in, out, and in again. |
| `signing_in_errors` | The ticket server first wants 18 bytes shown again, then says that the clock is wrong: the library sets it, and asks once more. One service is refused; the logon goes on without it, and `XOnlineGetServiceInfo` gives the error. The servers write each text, time and byte string in two parts, which ASN.1 allows and Kerberos does not ask for. The library reads that, too, but no record whose length is left out. |
| `signing_in_refused` | The player is unknown, or the key is wrong: `0x80151006` both times. |
| `signing_in_late` | The ticket servers are silent for five seconds, and answers are lost, late or doubled. The question is repeated, and the logon gets through. |
| `signing_in_silence` | No server ever answers: `0x80151001`, after the last try. |
| `signing_in_presence_fails` | The presence server says that it cannot, or nothing: the logon fails with the same number. |
| `changing_players` | Two players sign in, and the ticket for the services says that the second one must not play online, `0x80151006`. This one goes. Then the service ends the channel: `0x80151004`. |
| `changing_places` | The second of two players takes the place of the first one. The list of messages, which was on its way, comes to the new place. |
| `guests` | The player who was here last comes first in the list of accounts. Then a guest plays along, who has no account and uses that of another player: a number in the lowest bits of `s_user::flags` tells the two apart. Without that player the guest is refused, `0x80150004`. |
| `probe_is_refused` | The ticket server refuses the service that tests the home router. The logon goes on, and `XOnlineGetNatType` says that the router is open. |
| `everybody_is_slow` | All servers answer late or never, but each still in time by its own rule. A logon ends 90 seconds after it has begun: `0x80151001`. |
| `ticket_messages` | Messages that a logon could have, but none of these has: tickets that are forwarded, a request with everything in it, answers whose values come in parts. The console has to write the same bytes as Python. |
| `coded_values` | The ASN.1 coder writes and reads tags, numbers, strings, bits and times on both sides of each limit that adds a byte. |

### The home router

If the address of the console is a lent one of a home network, others on the internet cannot reach it. The library asks the home router to pass a
port on (UPnP). That goes on beside the first steps of the logon.

```
seconds   console                                            home router
  1.2     to all: is there a router with a connection
          to the internet?                          ------>  (does not hear it, twice)
  3.2     the same                                  ------>
                                                    <------  yes, and here is my description
  3.2     GET the description                       <----->  where to send requests
  3.2     pass port 3074 on to 192.0.2.1            ------>
                                                    <------  error 718: another device has it
  3.2     pass port 35075 on, one chosen at random  ------>
                                                    <------  done
          the logon goes on
```

The program calls nothing for it. A router that refuses (`home_router_refuses`) is asked again at the next logon. One that does not know UPnP
(`home_router_is_deaf`) costs six seconds, once. In both cases the logon goes on without the port. `router_texts` tries out the texts by
themselves.

## Friends, and who is there

The logon brings the list of friends. What friends do comes later, by a notice and a request that fetches the news.

```
seconds   console                                            presence server
  2.2     the logon                                 <----->  the list: one friend, two who want to be one
  2.7     my player is online and can be joined     ------>
                                                    <------  notice: a friend does something
  2.8     what is new?                              ------>
                                                    <------  the friend plays this game, in this session, "plays a map"
  6.7     player 3003 shall be a friend             ------>
                                                    <------  taken, and a notice
  6.8     what is new?                              ------>
                                                    <------  3003 is in the list, asked by us
 13.1     yes to 3002                               ------>  and so on, each time with a notice, and the news
```

If you decline a friend request, the entry disappears from the game's copy as soon as the request starts.
If you accept, the entry changes with the next update from the server.

**The program** calls `XOnlineFriendsStartup` and `XOnlineFriendsEnumerate`, which give two tasks for the whole time. When the second one returns
`k_online_news`, `XOnlineFriendsGetLatest` copies the list. `XOnlineNotificationSetState` tells what the player does. `XOnlineFriendsRequestEx`
and `XOnlineFriendsRequestByNameEx` each start a separate task. The service task handles requests from
`XOnlineFriendsAnswerRequest` and `XOnlineFriendsRemove`. After `XOnlineFriendsEnumerateFinish`, keep calling the list task until it ends.

- `friends`: asking by number and by name, saying yes and no, and the end of a friendship. A name that nobody has gives `0x80152008`. A hidden friend
  appears offline unless the friend invited us or accepted our invitation.
- `blocked_users`: whom the player does not want to hear. The list came with the logon; `XOnlineMutelistGet` reads it from the console, and
  `XOnlineMutelistAdd` and `XOnlineMutelistRemove` tell the server. `many_blocked_users`: the same with 250, as many as the console keeps.
- `watched_players`: a game shows for its last opponents what they do now, friends or not. `XOnlinePresenceAdd` collects them,
  `XOnlinePresenceSubmit` sends the list, and the news come like those of friends. Hidden players follow the same invitation rule as friends.

`friends_in_trouble` is `friends` on an evening on which things go wrong: packets of the service are lost, late or doubled, the server refuses one request,
and leaves another one without an answer. Six of the following runs have such a second one, too.

## Invitations

```
seconds   console                                            presence server
  3.7     invite 3001 and 3002 to my session        ------>
                                                    <------  taken; a notice
  3.8     what is new?                              ------>
                                                    <------  3001 has said yes, 3002 no
  5.8     3001 is not invited any longer            ------>
  6.0     what is new?                              ------>
                                                    <------  3002 plays, and invites the player to session 77
  9.8     no to 3002, session 77                    ------>
 10.0     what is new?                              ------>
                                                    <------  the next one, to session 78 of another game
 13.8     yes: the library keeps it on the hard disk, for the other game
          the program changes the game number and reads it back
```

**The program** calls `XOnlineGameInviteSend`, with a task, and looks into the list of friends for the answers. `XOnlineFriendsAnswerGameInvite`
sends a no here. It can also send a yes. `XOnlineFriendsJoinGame` saves the second invitation for another game without sending an answer.
The program switches the game number and calls `XOnlineFriendsGetAcceptedGameInvite` twice. It gets 0, then 1.

An invitation can also come as a [message](#messages), from somebody who is no friend. In `invited_by_message` the program reads the session out
of its details, and answers with `XOnlineGameInviteAnswer`. `XOnlineSaveLogonState` writes down who is signed in and for which services, for the
game that is started next.

## Matches

The server for matches only brings players together. It keeps a list of sessions that consoles offer. What the players then do goes from console
to console.

```
seconds   console a                 server for matches              console b
  2.2     offers a session: places,
          and what kind of game     ------>
                                    <------  its number and its key
  4.2                                        <------  searches a game of this kind
                                             ------>  one row: address of a, number, key, places
  4.3     <---------------------------------------->  both open a channel to each other, with that key
  4.3     hears 'let me in', and
          says 'welcome'            <-------------->  is in the game
  4.4     two fewer open places     ------>
  8.4                                        <------  what is session ... now?
                                             ------>  two of eight public and one of two private places are taken
  8.5                                                 says goodbye
          two places open again     ------>
  8.6     there is no session now   ------>
```

**The program** that offers calls `XOnlineMatchSessionCreate`, and when that is done `XOnlineMatchSessionGetInfo` for number and key. It gives
both to the network library with `XNetRegisterKey`, so that others can open a channel.
`XOnlineMatchSessionUpdate` sends all four place counts and only the attributes marked as changed.
At the end come `XOnlineMatchSessionDelete` and `XNetUnregisterKey`.

The one that searches calls `XOnlineMatchSearch`, or `XOnlineMatchSessionFindFromID` for a known number, then `XOnlineMatchSearchGetResults` for
the rows, and `XOnlineMatchSearchParse`, which reads the attributes of one into a record of the game. Then `XNetRegisterKey`, and
`XNetXnAddrToInAddr`, which gives an address for the sockets.

The library remembers the last four sessions that this console has offered or changed. `many_sessions` offers five.
Trying to update or delete a session outside that list gives `0x80155100` before anything is sent.

## Statistics

A board is a table with a row for each player. The columns have numbers and types.

```
seconds   console                                            server for statistics
  2.2     write: for player 1001 these columns on
          board 1, and that one on board 2          ------>
                                                    <------  good
  2.3     write: one column, of which the server
          wants to keep a recording                 ------>
                                                    <------  written, and send me a file with this name
  2.4     read: these columns of 1001 and 3001      ------>
                                                    <------  one entry per column, type 0 for a missing value
```

**The program** calls `XOnlineStatWrite` and `XOnlineStatWriteGetResult`. The result `0x159203` means: written, but the server wants a file. Its
name comes with it, and the program sends the file as a [stored one](#stored-files). With the name comes a task that tells the statistics server
when the file is there; `XOnlineStorageUploadByServerPath` cannot take it along, so `statistics_with_a_file` prepares the transfer itself, step by
step. `XOnlineStatRead` takes a table of rows with the wanted columns; `XOnlineStatReadGetResult` fills it. A column that the server does not have
gets the type 0. The columns come in any order: they are found by their numbers.

## Rounds and their arbitration

In *arbitration*, each console reports the outcome of a round to the same server. The test server records the reports and the proposed
changes to the statistics.

```
seconds   console                                            server for arbitration
  2.2     makes a number for the round, and tells it to the other consoles
  2.2     I take part in this round, which ends in
          600 seconds                               ------>
                                                    <------  who else has registered
  2.3     120 seconds more (one datagram)           ------>
                                                    <------  good
  2.4     this has happened: seven changes          ------>
                                                    <------  good
  2.5     and these consoles and players were there ------>
                                                    <------  good
```

The service has 120 ports for this, one behind the other. Which one is used follows from the number of the session, so that all consoles of a
round come to the same server.

**The program** of the console that begins the round calls `XOnlineArbitrationCreateRoundID`; every one calls `XOnlineArbitrationRegister`,
during the round `XOnlineArbitrationExtendRound`, and at the end `XOnlineArbitrationReport` with a list of changes. There are kinds for a player,
for a team, for two who have played against each other, and tests on which other changes depend. The members of a team go out in rising order,
however the game lists them.

The library asks for more time by datagram. If a report cannot start as a web request or fails before an HTTP status arrives, it too goes by
datagram. After more than a second without an answer the library sends again, up to three retries. A final timeout gives `0x8015b101`.

## Stored files

A file at the server is either one block of memory, such as a saved game, or a whole folder, such as a map with all that belongs to it. It
belongs to a player, to a team or to the game.

```
seconds   console                                            servers
  2.3     file names: which server has the files
          of player 1001?                           ------>
                                                    <------  its address; the console keeps it for a while
  2.5     storage: this file, 5,000 bytes, signed   ------>
                                                    <------  good
  2.7     storage: this file, please                ------>
                                                    <------  its head and the 5,000 bytes
  3.4     which server has the files of the game?   ------>
                                                    <------  its address
  4.4     storage: the folder, packed into one file ------>
                                                    <------  good
  4.8     storage: the folder                       ------>
                                                    <------  the file, bit by bit; the library unpacks as it comes
  4.9     signatures: is this head signed by you?   ------>
                                                    <------  yes
  5.9     storage: the folder, if it is newer than
          this date                                 ------>
                                                    <------  not changed: only the head
```

A folder travels as a cabinet, the packed file of Windows, though nothing in this one is packed. Its head has digests of the contents and a
signature. Before the server for signatures has said that the head is good, nothing is installed.

**The program** calls `XOnlineStorageCreateServerPath` for the name at the server, then `XOnlineStorageUploadFromMemory` or
`XOnlineStorageUploadByServerPath`, `XOnlineStorageDownloadToMemory` with `XOnlineStorageDownloadToMemoryGetResults`, or
`XOnlineStorageDownload`, which installs a folder on the hard disk. While one of these is at work, `XOnlineStorageGetProgress` says how far it
is. Too little memory gives `0x8007007a` and as much as there is room for, a name that nobody has stored `0x8015c004`.

For statistics the library counts the folders in `t:\$y` before it requests the file. If there are more than twenty, it removes the oldest
first until twenty remain. Message downloads skip this check.

In `storage_in_trouble` the block and folder replies break off after 700 and 20,000 bytes, including the HTTP headers. The next attempt begins from the
first byte again. Then the server for signatures fails, and the installation ends. In the end the same files are on the disk as in the run
without trouble.

The HTTP header can arrive in pieces. In `storage_in_pieces` the first read succeeds. The second splits `s_file_head`, the record before the
file, and gives `0x8015c00e`. The reader counts some bytes twice when it continues a partial record.

`packages` and `packages_of_repeats` try out by themselves how the library unpacks a cabinet that is packed by LZX.

## Messages

```
seconds   console                                            server for messages
  2.2     the logon has said that messages wait
  2.3     the list                                  ------>
                                                    <------  two heads: from whom, when, of which kind
  3.3     file names, storage: the file of my new
          message                                   ------>  (the servers for stored files)
  3.6     this message to 3001 and to myself        ------>
                                                    <------  for each of them whether it has arrived
                                                    <------  notice: message 4 is new
  3.7     message 4                                 ------>
                                                    <------  its head
  5.7     all of message 4                          ------>
                                                    <------  its text, its values, the name of its file
  5.9     storage: that file                        <----->  3,000 bytes
          read message 4 and its file again         <----->
          delete message 4                          ------>
                                                    <------  good
          delete message 1 and block the sender     ------>
```

Messages have attributes: numbers, texts, bytes, and files, which are stored apart. Each has a key that says its type. Some keys mean the same in
all games, such as the text and its language.

**The program** learns of messages through `XOnlineGetNotificationEx`. `XOnlineMessageEnumerate` uses cached headers and needs no task.
The result `0x155a01` means the list is still loading. A zero can also follow a failed load.
`XOnlineMessageDetails` fetches one message. `XOnlineMessageDetailsGetResultsProperty` reads an attribute.
`XOnlineMessageDownloadAttachmentToMemory` reads a file. To write a message, call
`XOnlineMessageCreate`, `XOnlineMessageSetProperty` for each attribute, `XOnlineMessageSend`, `XOnlineMessageDestroy`. `XOnlineMessageDelete`
starts or queues the request, then removes the message from the list without waiting for an answer.

Some messages mark the sender in the list of watched players. A competition request keeps its mark until the last such request from that player
goes. Deleting one game invitation clears its mark in both lists (`messages_of_friends`).

In `messages_in_trouble` the server refuses to delete. Then the library reads the whole list again, and the message is back. If only some of the
players could be reached, the result of the sending is 1.

## New content and new versions

```
seconds   console                                            service
  0.2     signs in as a console, without a player   <----->  as above, without the presence server
  2.4     content: anything new for this game since
          the last time?                            ------>
                                                    <------  yes (0x153101) or no (0x153102)
```

**The program** calls `XOnlineOfferingIsNewContentAvailable`. That works before anybody has signed in: the library then signs the console in by itself. A file
on the disk can hold an earlier answer, which forbids to ask before some time, or says from when on content is new. Nothing in this library writes such an
answer, so the program `new_content` puts one there. The question names the country of the console. A console that has none
takes that of the first player whose ticket tells it, and keeps it on the disk (`new_content_elsewhere`).

If the ticket server says at the logon that this version of the game is too old, the logon ends with its error, and the program calls
`XOnlineTitleUpdate`. The library looks for an update on the hard disk (`update_from_the_disk`), or else starts the program on the disc that
brings one (`update_from_the_disc`). Both are programs of their own, so the console begins anew, and the call does not come back. The runs
compare what the console is told to start.

## Packages from a list of servers

```
seconds   console                                            servers
  3.8     content: where is this package?           ------>
                                                    <------  its size, its keys, and three URLs to try
  4.2     the first two URLs: the package           ------>
                                                    <------  not here (404)
  4.3     the third URL: the package                ------>
                                                    <------  breaks off in the last folder
  4.9     content: where is this package?           ------>  as above
  5.2     the third URL: the rest, from the
          beginning of the last folder on           ------>
                                                    <------  the rest (206)
```

A package is a cabinet, as the stored files of a folder are, but encrypted with RC4 under a key that comes with the list. So the web servers need
no channel, and need not be trusted: the head of the package is signed, and holds the digests of all the rest. The signature is made up here, see
[the ciphers](NATIVE_NETWORK.md#what-a-port-has-to-give).

The library unpacks into a folder named for the package under `t:\$c`. It saves the header and current folder number in `cache.xcd`.
The next attempt requests just the rest. If the server sends the whole package, as in `changed`, the library discards the partial copy
and returns `0x8007000d`. The next attempt installs the package. Installation removes `cache.xcd`. A later call only fetches the list.
The library checks disk space when the list arrives. Too little room gives `0x80070070`.

**The program** [listed_packages.cpp](../native/xonline/programs/listed_packages.cpp) prepares the installation with `package_init`.
It starts the list request with `web_request_init`, then starts the download with `web_download_start`. From there on it is a task like any other.

## Teams

```
seconds   console                                            servers
  4.2     texts: are this name, description,
          motto and address allowed?                ------>
                                                    <------  the motto is not: 0x8015210f, and no team
  4.3     the same with another motto               ------>
                                                    <------  all allowed
  4.5     teams: make this team                     ------>
                                                    <------  good
          teams: which teams am I on?               ------>
                                                    <------  team 5001
  4.7     teams: ask 3001 to join; the same for a
          player by name                            ------>
                                                    <------  both join at once
          teams: who belongs to team 5001?          ------>
                                                    <------  three members
  5.0     teams: which teams go with my players?    ------>
                                                    <------  5001
  5.1     arbitration: I take part in this round,
          with a player of team 5001                ------>
                                                    <------  who else has registered
```

**The program** calls `XOnlineTeamCreate`, `XOnlineTeamMemberRecruit` and `XOnlineTeamMemberRecruitByName`.
To list teams it calls `XOnlineTeamEnumerateByUserXUID`, `XOnlineTeamEnumerateGetResults` and `XOnlineTeamGetDetails`.
For members it calls `XOnlineTeamMembersEnumerate`, `XOnlineTeamMembersEnumerateGetResults` and `XOnlineTeamMemberGetDetails`.
It sets rights with `XOnlineTeamMemberSetProperties`, removes a member with `XOnlineTeamMemberRemove` and deletes the team with
`XOnlineTeamDelete`. The invited player answers with `XOnlineTeamMemberAnswerRecruit`. Without a recruitment message for that team
this gives `0x8015210b` before anything is sent.

## Searches, names of games, feedback

```
seconds   console                                            servers
  2.2     searches: find up to four rows with
          these values                              ------>
                                                    <------  two rows out of 100
          the same search again                     <----->  the same two rows
  2.5     texts: the names of these three games     ------>
                                                    <------  two names
 10.5     feedback about player 3001, kind 2        ------>
                                                    <------  thanks
          feedback about player 3001, kind 3        <----->  thanks
```

**The program** calls `XOnlineQuerySearch`, then `XOnlineQuerySearchGetResults` with room for 10 bytes. It tries again with the requested 160 bytes.

`XOnlineFriendsGetTitleName` gives an empty name until the friends task finds it. One request can ask for four names in the same language.
After two consecutive failures the library leaves missing names empty.
When the program restarts the library, it reads two names from disk and asks again for the third.

`XOnlineFeedbackSend` keeps a list for each player. It records kinds 0 through 7 for up to 20 people before sending.
A repeat gets a task that finishes on its first call without sending, even if the server refused the first request.

## What a port has to give

[NATIVE_NETWORK.md](NATIVE_NETWORK.md#what-a-port-has-to-give) says what the network library needs. The online library has more to ask:

- **A hard disk**: files and folders with the functions of Win32 for them, also with transfers that go on by themselves (`FILE_FLAG_OVERLAPPED`),
  and a few sectors for settings, where the accounts are. [disk.cpp](../native/xonline/console/disk.cpp) keeps all of it in memory.
- **Events, memory, dates and texts** of Win32: [stand_ins.cpp](../native/xonline/console/stand_ins.cpp). What the C library of Linux lacks is in
  `texts_on_linux.cpp` of [native/xonline](../native/xonline/texts_on_linux.cpp) and of [native/console](../native/console/texts_on_linux.cpp).
- **Keys.** The sources leave them out on purpose. [keys.cpp](../native/xonline/console/keys.cpp) has made-up ones.
- **A service.** The programs and servers here show how to send and read the messages used in these runs.

### With 64 bits

The library runs on x86-64 and on ARM with 64 bits, too, with the same packets, results and files, also when a console with the original and one with 64 bits
are on the same cable. A program has to be built with [xonline_lib.h](../include/xonline_lib.h): a task or a list with a pointer in it is longer there
than on the console. The messages and files in these runs keep the same layout.
[NATIVE_64_BITS.md](NATIVE_64_BITS.md) says what a port gives for the few numbers that stand for an address.

gcc and clang take all 77 files of the library, and the two of [src/xonlines](../src/xonlines). What was in the way:

- **`online_print`** uses `va_start` in [web_request_head.cpp](../src/xonline/web_request_head.cpp).
  [instead/web_request_head.cpp](../native/xonline/instead/web_request_head.cpp) only removes the declaration of `atol`.
- **A request to a home router** takes its version from entry zero of `g_online_versions_from_one_before`.
  [records_from_executable.cpp](../native/xonline/records_from_executable.cpp) reads the table from the executable.
- **`compare_exchange` is assembly** in [ticket_request.cpp](../src/xonline/ticket_request.cpp):
  [instead/ticket_request.cpp](../native/xonline/instead/ticket_request.cpp).
- **`%I64u` in formats** is `%llu` elsewhere. The C library of Linux takes the 64 for the width of the number, and says nothing.
- **`strtok` of the C library** is used by the reader of the router's answers. That one is not for two threads at once in every system.
