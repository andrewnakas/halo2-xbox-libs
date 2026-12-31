# The online library runs

[src/xonline](../src/xonline/README.md) is the client of the online service: signing in, friends, invitations, matches, statistics, stored files,
messages, teams. On Linux all of it runs against a service that is made up. This page shows, for each of these subjects, what the console asks,
what the service answers, in which order, and what a program has to call until it is done.

**Everything here is made up**: the servers, the players, their accounts and keys. The addresses are those that are set aside for documentation.
The servers are written in Python from the public descriptions of the protocols and from the comments of the sources; only the names of the
ticket servers and of the pages come from your executable. No packet leaves your PC, and nothing here has been tried with a real service.

[online_functions.h](../native/xonline/include/online_functions.h) declares all 93 functions that a program can call, by subject.

The original does all of it a second time in an emulator, with the same clock, the same cable and the same servers. Every packet, every result,
every block of memory that the library gives back, and the files on the disk at the end are compared. They are equal.
[NATIVE_NETWORK.md](NATIVE_NETWORK.md#what-the-comparison-shows) says how, and [NATIVE.md](NATIVE.md#what-to-type) what to type. `python
native/run_tests.py --show signing_in` prints one run with all its packets; each run below can stand in the place of `signing_in`. That needs
`default.xbe` from your own copy of the game, whose path is in the variable `RETAIL_XBE`: the library [takes its tables
from it](NATIVE.md#what-comes-from-your-executable).

- [How a program uses the library](#how-a-program-uses-the-library), and [how a request travels](#how-a-request-travels)
- [Signing in](#signing-in), and [the home router](#the-home-router)
- [Friends, and who is there](#friends-and-who-is-there); [invitations](#invitations)
- [Matches](#matches), [statistics](#statistics), [rounds and their arbitration](#rounds-and-their-arbitration)
- [Stored files](#stored-files), [messages](#messages), [new content and new versions](#new-content-and-new-versions),
  [packages from a list of servers](#packages-from-a-list-of-servers)
- [Teams](#teams), [searches, names of games, feedback](#searches-names-of-games-feedback)
- [What a port has to give](#what-a-port-has-to-give), and [what cannot run](#what-cannot-run-and-why)

| Folder | What it is |
| --- | --- |
| [native/xonline/programs](../native/xonline/programs) | The programs, which call the library as a game does, one file for each subject. Begin with [starting.cpp](../native/xonline/programs/starting.cpp). |
| [native/xonline/console](../native/xonline/console) | The hard disk, and what else the library asks of the console. |
| [native/xonline/tests](../native/xonline/tests) | The servers, and the runs: which program meets which servers, and what has to come out. Begin with [online_world.py](../native/xonline/tests/online_world.py). |

## How a program uses the library

A call that needs a server does not wait for it. It gives back a *task*, and the program calls `XOnlineTaskContinue` with it, usually once in
each frame of the game, until the result is no longer 0. The logon is such a task, too, and has to be called as long as anybody is signed in: it
keeps the connection, and brings the news.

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

Every other request goes the same way:

1. Call the function, such as `XOnlineMatchSearch`. An error comes at once if something about the call is wrong. Else there is a task.
2. In each frame call `XOnlineTaskContinue`, for the task of the logon and for each other one.
3. When the result is not 0, take what has come with the function for it, here `XOnlineMatchSearchGetResults`. The results lie in the task.
4. Call `XOnlineTaskClose`. It also ends a task that is still at work. Closing the task of the logon signs out.

Some tasks, such as the list of friends, have no end. They return `k_online_news` when there is something new, and 0 otherwise.

| Result | What it says |
| --- | --- |
| `0` | not yet |
| `0x1500f0`, `k_online_done` | done |
| `0x1500f1`, `k_online_news` | something is new; the task goes on |
| `0x1510f0`, `k_online_logged_on` | somebody is signed in; the task goes on |
| `0x8007042a` | the server has said that it cannot do it |
| `0x800705b4` | no answer has come for a long time; for stored files the library waits longer |
| `0x80072746` | the connection broke off in the middle of the answer |
| `0x80151004`, `k_online_connection_lost` | nobody is signed in any longer |

The library itself does not try again when a request has failed, but for the few cases that this page names. A game does, as the programs here
do.

## How a request travels

Signing in opens a protected channel to the service ([NATIVE_NETWORK.md](NATIVE_NETWORK.md#the-secure-session) shows how). It stays open.
Everything goes through it, in one of three forms:

- **A web request**, the usual form. The library opens a stream inside of the channel to the port of the service, sends one request of HTTP, the
  protocol of the web, with the question in it as bytes, and ends its own side of the stream. The answer comes the same way back, and then the
  stream is over. The next request has a stream of its own.
- **A single datagram** with the text of the request, for something small that is in a hurry: more time for a round.
- **A small message of the channel itself**: the console tells what its players do, and the service says that there is news. Such a *notice* does
  not say what the news is, only for whom, and of which kinds. The console then fetches it with a web request.

A server can want some time between two requests of the same kind: it says how much in the line `X-Delay` of an answer. If a program asks earlier, the
library waits with most kinds, and the task takes longer; some it refuses.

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
| `signing_in_errors` | The ticket server first wants 18 bytes shown again, then says that the clock is wrong: the library sets it, and asks once more. One service is refused; the logon goes on without it, and `XOnlineGetServiceInfo` gives the error. |
| `signing_in_refused` | The player is unknown, or the key is wrong: `0x80151006` both times. |
| `signing_in_late` | The ticket servers are silent for five seconds, and answers are lost, late or doubled. The question is repeated, and the logon gets through. |
| `signing_in_silence` | No server ever answers: `0x80151001`, after the last try. |
| `signing_in_presence_fails` | The presence server says that it cannot, or nothing: the logon fails with the same number. |
| `changing_players` | Two players sign in, and one goes. Then the service ends the channel: `0x80151004`. |
| `changing_places` | The second of two players takes the place of the first one. The list of messages, which was on its way, comes to the new place. |
| `guests` | The player who was here last comes first in the list of accounts. Then a guest plays along, who has no account and uses that of another player: a number in the lowest bits of `s_user::flags` tells the two apart. Without that player the guest is refused, `0x80150004`. |
| `tickets` | Only the messages, with every kind of refusal, and the ticket with which the console is known to a service. |
| `ticket_messages` | Messages that a logon could have, but none of these has: tickets that are forwarded, a request with everything in it, answers whose values come in parts. The console has to write the same bytes as Python. |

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

An answer to a request only says that it has come. The list changes with the news; for what the player does here the library changes its own copy
at once.

**The program** calls `XOnlineFriendsStartup` and `XOnlineFriendsEnumerate`, which give two tasks for the whole time. When the second one returns
`k_online_news`, `XOnlineFriendsGetLatest` copies the list. `XOnlineNotificationSetState` tells what the player does. `XOnlineFriendsRequestEx`
and `XOnlineFriendsRequestByNameEx` ask somebody, each with a task of its own; `XOnlineFriendsAnswerRequest` and `XOnlineFriendsRemove` leave the
sending to the task of the service. Before the end, `XOnlineFriendsEnumerateFinish` and a last look at the task.

- `friends`: asking by number and by name, saying yes and no, and the end of a friendship. A name that nobody has gives `0x80152008`. A friend who
  hides is shown as if the friend were off.
- `blocked_users`: whom the player does not want to hear. The list came with the logon; `XOnlineMutelistGet` reads it from the console, and
  `XOnlineMutelistAdd` and `XOnlineMutelistRemove` tell the server.
- `watched_players`: a game shows for its last opponents what they do now, friends or not. `XOnlinePresenceAdd` collects them,
  `XOnlinePresenceSubmit` sends the list, and the news come like those of friends. A player who hides is shown as if there were no game.

Each of them has a second run `..._in_trouble`, as nearly all of the following ones: packets of the service are lost, late or doubled, the server
refuses one request, and leaves another one without an answer.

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
          the other game starts, and finds it there
```

**The program** calls `XOnlineGameInviteSend`, with a task, and looks into the list of friends for the answers. `XOnlineFriendsAnswerGameInvite`
says no, `XOnlineFriendsJoinGame` yes. If the session is one of another game, the program starts that game, which calls
`XOnlineFriendsGetAcceptedGameInvite`: the result is 0 once, and 1 after that.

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
  4.4     one place less            ------>
  8.4                                        <------  what is session ... now?
                                             ------>  two of eight places are taken
  8.5                                                 says goodbye
  8.6     there is no session now   ------>
```

**The program** that offers calls `XOnlineMatchSessionCreate`, and when that is done `XOnlineMatchSessionGetInfo` for number and key. It gives
both to the network library with `XNetRegisterKey`, so that others can open a channel. `XOnlineMatchSessionUpdate` sends only what has changed.
At the end come `XOnlineMatchSessionDelete` and `XNetUnregisterKey`.

The one that searches calls `XOnlineMatchSearch`, or `XOnlineMatchSessionFindFromID` for a known number, then `XOnlineMatchSearchGetResults` for
the rows, and `XOnlineMatchSearchParse`, which reads the attributes of one into a record of the game. Then `XNetRegisterKey`, and
`XNetXnAddrToInAddr`, which gives an address for the sockets.

The library remembers the last four sessions that this console has offered or changed, and refuses to change any other one: `many_sessions` offers
five.

In `matches_in_trouble` the server cannot make the session at first and does not answer the first search. A session that this console has not
made gives `0x80155100` before anything is sent.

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
                                                    <------  the values, only those that there are
```

**The program** calls `XOnlineStatWrite` and `XOnlineStatWriteGetResult`. The result `0x159203` means: written, but the server wants a file. Its
name comes with it, and the program sends the file as a [stored one](#stored-files). With the name comes a task that tells the statistics server
when the file is there; `XOnlineStorageUploadByServerPath` cannot take it along, so `statistics_with_a_file` prepares the transfer itself, step by
step. `XOnlineStatRead` takes a table of rows with the wanted
columns; `XOnlineStatReadGetResult` fills it. A column that the server does not have gets the type 0. The columns come in any order: they are
found by their numbers.

## Rounds and their arbitration

In a round between strangers each console could claim to have won. So every one tells a server how the round has ended, and that server can
compare what they say before it changes the statistics. That is the *arbitration*.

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

Two of these requests the library repeats by itself. The datagram goes out four times, a second apart, and then the result is `0x8015b101`. A
report that gets no answer goes out once more, as a datagram.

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

Files that belong to statistics or messages go to `t:\$y`, a folder for each. Before the library installs another one it removes the oldest, until
there are twenty of them.

In `storage_in_trouble` the connection breaks off after 700 bytes of a block, and after 20,000 of a folder. The next attempt begins from the
first byte again. Then the server for signatures fails, and the installation ends. In the end the same files are on the disk as in the run
without trouble.

`packages` tries out by itself how the library unpacks a cabinet that is packed by LZX.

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
  6.2     delete message 4                          ------>
                                                    <------  good
```

Messages have attributes: numbers, texts, bytes, and files, which are stored apart. Each has a key that says its type. Some keys mean the same in
all games, such as the text and its language.

**The program** learns of a new message by `XOnlineGetNotificationEx`, and `XOnlineMessageEnumerate` lists those that wait; it needs no task,
because the heads are in the console. The result `0x155a01` says that not all of them have come yet. `XOnlineMessageDetails` fetches one,
`XOnlineMessageDetailsGetResultsProperty` reads an attribute, `XOnlineMessageDownloadAttachmentToMemory` a file. To write one:
`XOnlineMessageCreate`, `XOnlineMessageSetProperty` for each attribute, `XOnlineMessageSend`, `XOnlineMessageDestroy`. `XOnlineMessageDelete`
takes a message out of the list at once, and tells the server later.

A message also leaves a mark at its sender, in the list of friends and in that of the watched players. It goes when the message is deleted, but only
with the last one of its kind (`messages_of_friends`).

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

**The program** calls `XOnlineOfferingIsNewContentAvailable`. That works before anybody has signed in: the library then signs the console in by
itself. A file on the disk can hold an earlier answer, which forbids to ask before some time, or says from when on content is new. Nothing in this
library writes such an answer, so the program `new_content` puts one there.

If the ticket server says at the logon that this version of the game is too old, the logon ends with its error, and the program calls
`XOnlineTitleUpdate`. The library looks for an update on the hard disk (`update_from_the_disk`), or else starts the program on the disc that
brings one (`update_from_the_disc`). Both are programs of their own, so the console begins anew, and the call does not come back. The runs
compare what the console is told to start.

## Packages from a list of servers

```
seconds   console                                            servers
  3.8     content: where is this package?           ------>
                                                    <------  its size, its keys, and three web servers that have it
  4.2     the first two of them: the package        ------>
                                                    <------  not here (404)
  4.3     the third one: the package                ------>
                                                    <------  breaks off in the last folder
  4.9     content: where is this package?           ------>  as above
  5.2     the third one: the rest, from the
          beginning of the last folder on           ------>
                                                    <------  the rest (206)
```

A package is a cabinet, as the stored files of a folder are, but encrypted with RC4 under a key that comes with the list. So the web servers need
no channel, and need not be trusted: the head of the package is signed, and holds the digests of all the rest. The signature is made up here, see
[the ciphers](NATIVE_NETWORK.md#what-a-port-has-to-give).

While the library unpacks the files into the folder `t:\$c` and the number of the package, it keeps the head and the number of the folder that it is
at in the file `cache.xcd` beside them. The next attempt finds this file and asks for the rest only. If the server then sends the whole package,
because the file there is newer, the library gives up what it has, and as in the original this attempt ends with an error (0x8007000d); the one
after it installs the package. When all is there `cache.xcd` goes away, and a further call only fetches the list. A package for which the disk has no
room ends at once with 0x80070070.

**The program** has to take the steps itself, because no call of this library starts such a package:
[listed_packages.cpp](../native/xonline/programs/listed_packages.cpp) prepares the installation with `package_init` and the request for the list with
`web_request_init`, and starts both with `web_download_start`. From there on it is a task like any other.

## Teams

```
seconds   console                                            servers
  4.2     texts: are this name, motto and address
          allowed?                                  ------>
                                                    <------  the motto is not: 0x8015210f, and no team
  4.3     the same with another motto               ------>
                                                    <------  all allowed
  4.5     teams: make this team                     ------>
                                                    <------  number 5001
  4.7     teams: ask 3001 to join; the same for a
          player by name                            ------>
                                                    <------  taken; each gets a message
  5.0     teams: of which teams are my players?     ------>
                                                    <------  5001
  5.1     arbitration: I take part in this round,
          with a player of team 5001                ------>
                                                    <------  who else has registered
```

**The program** calls `XOnlineTeamCreate`, `XOnlineTeamMemberRecruit` and `XOnlineTeamMemberRecruitByName`; to look at teams
`XOnlineTeamEnumerateByUserXUID` with `XOnlineTeamEnumerateGetResults` and `XOnlineTeamGetDetails`, and the same three for members;
`XOnlineTeamMemberSetProperties` for the rights of a member, `XOnlineTeamMemberRemove` and `XOnlineTeamDelete`. Who was asked says yes or no with
`XOnlineTeamMemberAnswerRecruit`; without a message of that team this gives `0x8015210b` before anything is sent.

## Searches, names of games, feedback

```
seconds   console                                            servers
  2.2     searches: question 100 of this game, with
          these values                              ------>
                                                    <------  two rows
  2.5     texts: the names of these three games     ------>
                                                    <------  two names
 10.5     feedback: player 3001 plays well          ------>
                                                    <------  thanks
```

**The program** calls `XOnlineQuerySearch`, and `XOnlineQuerySearchGetResults` once without memory, to learn how much it takes, and once with it.
`XOnlineFriendsGetTitleName` has no task: it gives an empty name until the names have come, up to four with one request, which the library
repeats once if it fails. The names stay on the disk, and are not asked for again. `XOnlineFeedbackSend` sends the same about the same player only
once. The second call is done at once, and nothing goes out, also if the server had refused the first one.

## What a port has to give

[NATIVE_NETWORK.md](NATIVE_NETWORK.md#what-a-port-has-to-give) says what the network library needs. The online library has more to ask:

- **A hard disk**: files and folders with the functions of Win32 for them, also with transfers that go on by themselves (`FILE_FLAG_OVERLAPPED`),
  and a few sectors for settings, where the accounts are. [disk.cpp](../native/xonline/console/disk.cpp) keeps all of it in memory.
- **Events, memory, dates and texts** of Win32: [stand_ins.cpp](../native/xonline/console/stand_ins.cpp). What the C library of Linux lacks is in
  [texts_on_linux.cpp](../native/xonline/texts_on_linux.cpp) and [names_on_linux.cpp](../native/xonline/console/names_on_linux.cpp).
- **Keys.** The sources leave them out on purpose. [keys.cpp](../native/xonline/console/keys.cpp) has made-up ones.
- **A service.** Whoever wants to write one finds each message in the comments of the sources, and read once more in the servers here.

### With 64 bits

The library runs on x86-64 and on ARM with 64 bits, too, with the same packets, results and files, also when a console with the original and one with 64 bits
are on the same cable. A program has to be built with [xonline_lib.h](../include/xonline_lib.h): a task or a list with an address in it is longer there
than on the console. No message to a server and no file has an address in it, so all of these keep their form.
[NATIVE_64_BITS.md](NATIVE_64_BITS.md) says what a port gives for the few numbers that stand for an address.

gcc and clang take all 77 files of the library, and the two of [src/xonlines](../src/xonlines). What was in the way:

- **`online_print` goes through its arguments by their addresses.** That only works where all of them lie on the stack, one after the other.
  [instead/web_request_head.cpp](../native/xonline/instead/web_request_head.cpp) has it with `va_start`.
- **A request to a home router says a version of its own**, because it belongs to no service: in the original 0.2573. The same file puts this number there.
- **`compare_exchange` is assembly** in [ticket_request.cpp](../src/xonline/ticket_request.cpp):
  [instead/ticket_request.cpp](../native/xonline/instead/ticket_request.cpp).
- **`%I64u` in formats** is `%llu` elsewhere. The C library of Linux takes the 64 for the width of the number, and says nothing.
- **`strtok` of the C library** is used by the reader of the router's answers. That one is not for two threads at once in every system.

## What cannot run, and why

All 964 functions of the library and of `src/xonlines` run in the original while these tests go on (`run_tests.py --reach xonline`). For some of
them there is no public call in this library, so the program of a test starts them: [listed_packages](#packages-from-a-list-of-servers),
`ticket_messages`, the end of `statistics_with_a_file`, and `single_calls`, which has the rest: searches through folders, answers in parts, and a few
calls about the files in which the library keeps things.

Many runs are there for evenings on which something goes wrong. The programs are mostly the same:

| Runs | What goes wrong |
| --- | --- |
| `..._in_trouble` | Packets are lost, late or doubled, and each server refuses, is late or says nothing once |
| `..._without_memory`, `..._on_a_bad_disk`, `folder_and_a_slow_disk` | One request for memory or one to the disk is refused, each time another one; the disk is slow |
| `..._with_bad_services` | A service refuses one request, or answers it after 25 seconds or never, each time another one |
| `clock_is_never_right`, `clock_is_never_right_for_the_services` | A ticket server says that the clock is wrong, however often the console sets it |
| `saved_tickets_...`, `account_is_outdated`, `console_is_unknown`, `ticket_...`, `services_ticket_...` | Tickets of the last logon are old, over, or not taken; a ticket server refuses the player, the console or both |
| `ticket_servers_are_not_known`, `name_server_is_silent`, `services_are_deaf`, `presence_refuses`, `connection_ends_before_the_lists`, `messages_without_presence` | One server is out of order while the others work |
| `second_player_...`, `one_of_two_is_refused` | A second player joins, and the logon of the first one has to go on whatever happens |
| `messages_change_unseen`, `many_messages`, `full_box`, `messages_run_out`, `invited_before` | The list of messages changes without a notice, all at once, beyond its length, or before anybody looks |
| `too_early` | The game calls the library before it has started it |

That each function runs does not mean that each of its branches does. The runs do not show, on purpose or for lack of a counterpart:

- the update itself after `XOnlineTitleUpdate`: that is another program, which the console starts after it has begun anew;
- damaged answers. Servers refuse, are late, are silent, or break off, but what they say is well-formed;
- a real service. Where a made-up server and the library agree only because one was written from the comments of the other, nobody notices here.
