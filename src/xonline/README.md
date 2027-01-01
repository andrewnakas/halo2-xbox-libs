# xonline: the online service

This library is the client of the online service: signing in, friends, messages, teams, finding a match, statistics, files. The game (*the
title* in the comments) makes it with `XOnlineStartup` (3a0c39) and signs in with `XOnlineLogon` (3a0641). [api.cpp](api.cpp) has 45 of the 93 public
functions. The others are in the files of their subjects. Below the library is the [network library](../xnet/README.md). Two files of
[src/xonlines](../xonlines) belong to it as well.

## Start here

1. The head of [xonline_lib.h](../../include/xonline_lib.h) explains the words. More than half of the functions are methods of one object,
   `c_client`.
2. `c_client::task_continue` ([task.cpp](task.cpp)) has three lines, and nearly all work that takes time goes through it.
3. `c_client::logon_continue` ([logon.cpp](logon.cpp)) signs in. It is long, but each `case` is one step.

## How it works

**Tasks.** A call that needs a server does not wait for it. It returns a *task*, a record of work under way, or adds to a task that is
there. The game calls `XOnlineTaskContinue` (3a0620) again and again, and the library calls the function in the task's `run`.
Some steps wait for a smaller task to finish. The result 0 means "not finished", below 0 is an error, and `k_online_done` the end. Some tasks have other
results above 0 and go on.

**Signing in.** The steps are the states of `c_client::logon_continue`.

1. `c_client::logon_start` ([logon_start.cpp](logon_start.cpp)) looks for the network cable, and adds the services that others need.
2. The task waits until the console has an address. Without a router or a name server the logon ends. From here on it has 90 seconds. If the
   network library asks for it, `c_client::router_run` ([router_task.cpp](router_task.cpp)) meanwhile asks the home router to pass a port
   on. If that fails the logon goes on.
3. The console needs an account like a user. `c_client::console_account_start` ([console_account.cpp](console_account.cpp)) takes the saved
   one, or asks the server for a new one.
4. A *ticket* is what a server accepts as a proof of who asks. The method is Kerberos, a public one (RFC 4120).
   `c_client::services_ticket_continue` ([services_ticket.cpp](services_ticket.cpp)) gets the ticket for the services. A saved one is good
   as long as no more than half of its life has passed.
5. To ask for a new one, another ticket is needed first, one for all users and the console together: `c_client::console_ticket_continue`
   ([console_ticket.cpp](console_ticket.cpp)) asks for it for each user in turn, then for the console. If a server refuses a saved ticket,
   the logon goes back and asks for new ones; if it refuses a new one, the logon ends.
6. For each service with a server the network library gives a made-up address, which stands for a protected channel to it
   (`network_address_for_server`). `c_client::network_log_on` opens the channel that stays open the whole time.
7. The presence server learns who is there and sends the lists of friends that have changed. Then come the key for signatures and a test of
   the router.
8. Now the result is `k_online_logged_on`. The game goes on calling the task: it notices a lost connection, and fetches messages
   (`c_client::messages_step` in [message_server.cpp](message_server.cpp)).

**Which server is asked what.** With nothing saved, three *ticket servers* first, by name and with single datagrams: one for the console's account, one for the ticket
for users and console, one for that for the services, which brings all other addresses. Then through the channel: presence, signatures, the test of the router.

**A logon that fails.** The step that fails puts its error into `status` of the task. The game sees many of them only as
`k_online_cannot_log_on`: the last lines of `c_client::logon_continue` put that in their place. The request for the ticket has a proof that the
user's own secret is known, not the secret: `ticket_encode_request` ([kerberos_requests.cpp](kerberos_requests.cpp)), and
`ticket_decode_reply` reads what the server says to it.

**A request to a service.** `c_client::web_request_init` ([web_request.cpp](web_request.cpp)) looks up the service address unless the caller supplies one.
`c_client::web_request_begin_call` ([web_request_frame.cpp](web_request_frame.cpp)) decides whether the call comes too soon after the last
one of the same kind. The method's flags can make it wait, fail or replace the previous call and wait.
`c_client::web_request_run_steps` runs one step at a time. A change of state restarts the timeout if one is set.
Most service requests use HTTP, the protocol of the web, inside the protected channel.

**A download that breaks off.** `c_client::package_run` ([package_steps.cpp](package_steps.cpp)) installs a package while it comes in. A
file in its folder, `cache.xcd`, keeps how far it has come, so that another attempt could ask for the rest only. But
`c_client::storage_download` ([storage_download.cpp](storage_download.cpp)) normally deletes that file first, so it starts over.

## The files

| File | What it does |
| --- | --- |
| **The frame** | |
| [api.cpp](api.cpp) | 45 public functions. Each hands over to a method of the client. |
| [client.cpp](client.cpp) | Makes and frees the client. Answers questions about the logon. |
| [task.cpp](task.cpp) | Lets a task go on, or ends it. |
| [memory.cpp](memory.cpp) | Takes memory from the game or from the library's own heap. |
| [transfer.cpp](transfer.cpp) | Tasks for one read or write of a file or a socket, and for connecting one. |
| **Signing in** | |
| [logon_start.cpp](logon_start.cpp) | Which services are needed, and what may be used of the last logon. |
| [logon.cpp](logon.cpp) | The steps of the logon, then the watch over the connection. |
| [accounts.cpp](accounts.cpp) | Reads accounts from the hard disk and memory units, and checks their signatures. |
| [console_account.cpp](console_account.cpp) | Gets the account of the console itself. |
| [ticket_request.cpp](ticket_request.cpp) | Finds the ticket server and asks it for one ticket. |
| [console_ticket.cpp](console_ticket.cpp) | The ticket for users and console: a saved one, or one request for each of them. |
| [services_ticket.cpp](services_ticket.cpp) | The ticket for the services, and what it says about each of them. |
| [kerberos_requests.cpp](kerberos_requests.cpp) | Builds the requests for tickets and reads the answers. |
| [kerberos.cpp](kerberos.cpp) | Helpers for it: times, names, checksums, encryption. |
| [kerberos_read.cpp](kerberos_read.cpp) | Reads each record of these messages, in ASN.1, a public way to pack records into bytes. |
| [kerberos_write.cpp](kerberos_write.cpp) | Writes them. |
| [asn1_coder.cpp](asn1_coder.cpp) | Finds the function for a record, and keeps buffer and error. |
| [asn1_read.cpp](asn1_read.cpp) | Reads ASN.1 itself: numbers, texts, times, and records in records. |
| [asn1_write.cpp](asn1_write.cpp) | Writes the same. |
| [asn1_time.cpp](asn1_time.cpp) | Times as text. |
| [network_cable.cpp](../xonlines/network_cable.cpp) | Whether the network cable is connected. |
| [router_task.cpp](router_task.cpp) | Finds the home router by UPnP, a public protocol, and asks for a port. |
| [router_text.cpp](router_text.cpp) | The texts for it, and a small reader for the answers. |
| **Requests** | |
| [web_request.cpp](web_request.cpp) | Sends a request and keeps the answer in memory, as far as there is room. |
| [web_download.cpp](web_download.cpp) | The same for large answers, which go on block by block. |
| [web_request_frame.cpp](web_request_frame.cpp) | How often each kind of call is allowed, connecting, time-outs. |
| [web_request_head.cpp](web_request_head.cpp) | Writes and reads the lines of HTTP. |
| [service_tasks.cpp](service_tasks.cpp) | Requests with a fixed page, or in a datagram that can be sent again. |
| **Friends and players** | |
| [friends_start.cpp](friends_start.cpp) | Starts the tasks for friends. Fetches the lists at the logon. |
| [friends_requests.cpp](friends_requests.cpp) | Their messages to the server, and who waits for which answer. |
| [friends_lists.cpp](friends_lists.cpp) | Searches the lists, and copies one for the game. |
| [friends_entries.cpp](friends_entries.cpp) | The order of a list, and changes of single friends. |
| [friends_files.cpp](friends_files.cpp) | The lists on the disk, and an invitation that is kept for another game. |
| [friends_answers.cpp](friends_answers.cpp) | Answers friend requests and invitations, removes friends and saves invitations. |
| [friends_player_task.cpp](friends_player_task.cpp) | Takes the news about one player's friends from the server: who has come, gone, or changed. |
| [friends_small.cpp](friends_small.cpp) | Small functions that the other files about friends include. |
| [blocked_users.cpp](blocked_users.cpp) | The players that somebody has blocked. |
| [presence_list.cpp](presence_list.cpp) | Players whose state the game watches, for example those of the last match. |
| [presence_peers.cpp](presence_peers.cpp) | Their order, and who of them is in the same match. |
| [presence_small.cpp](presence_small.cpp) | Takes one out of such a group. The two files before it include this one. |
| [player_events.cpp](player_events.cpp) | What is new for each player, by counters that the server sends. |
| [player_events_init.cpp](player_events_init.cpp) | Its first state. Apart only for the compiler. |
| [feedback.cpp](feedback.cpp) | Feedback about other players. Remembers whom it was about already. |
| [title_names.cpp](title_names.cpp) | Names of games, for the list of friends. |
| **Messages and teams** | |
| [message_server.cpp](message_server.cpp) | Fetches and deletes messages, and decides which request comes next. |
| [message_list.cpp](message_list.cpp) | The list in memory. Tells listeners what is new or gone. |
| [message_requests.cpp](message_requests.cpp) | Invitations and other requests that may carry a message. |
| [message_draft.cpp](message_draft.cpp) | The parts of a message, for one to send and one that has come. |
| [message_tasks.cpp](message_tasks.cpp) | Sends a message: first its files, then the message. |
| [message_small.cpp](message_small.cpp) | Small functions that the files about messages include. |
| [teams_requests.cpp](teams_requests.cpp) | Makes and changes teams, and asks for the lists. |
| [teams_results.cpp](teams_results.cpp) | Reads these lists. |
| [teams_info.cpp](teams_info.cpp) | Adds a player's team to other requests. |
| [text_check.cpp](text_check.cpp) | Asks the server whether a text is allowed. |
| **Matches and statistics** | |
| [match.cpp](match.cpp) | Offers a match, and searches for one. |
| [arbitration.cpp](arbitration.cpp) | Registers for a round, asks for more time and reports its end. |
| [stats_tasks.cpp](stats_tasks.cpp) | Writes and reads statistics. |
| [stats_results.cpp](stats_results.cpp) | What came back from both. |
| [stats_changes.cpp](stats_changes.cpp) | Packs the statistics that go with the report of a round. |
| [query.cpp](query.cpp) | Searches at the query server. |
| **Files on the server** | |
| [storage_calls.cpp](storage_calls.cpp) | The calls for stored files. Sends a block of memory. |
| [storage_names.cpp](storage_names.cpp) | The names of such files, as text and as the server wants them. |
| [storage_lookup.cpp](storage_lookup.cpp) | Which server has a file. |
| [storage_upload.cpp](storage_upload.cpp) | Sends a folder as one packed file. |
| [storage_download.cpp](storage_download.cpp) | Reads a file back, into memory or as a package to be installed. |
| [signature_file.cpp](../xonlines/signature_file.cpp) | Writes the file that says what the other files of a folder have to be. |
| **Downloaded content** | |
| [content.cpp](content.cpp) | Is there new content for this game? |
| [content_folders.cpp](content_folders.cpp) | In which folder it goes, and whether there is room. |
| [package_steps.cpp](package_steps.cpp) | Installs a package while it comes in: the order of the steps, and the files. |
| [package.cpp](package.cpp) | The checks of a package, other servers, and unpacking. |
| [content_hash.cpp](content_hash.cpp) | Checks what was downloaded. Signs for the game with the key from the logon. |
| [cabinet_files.cpp](cabinet_files.cpp) | Reads the list of files in a package. |
| [lzx_start.cpp](lzx_start.cpp) | The way into the unpacker. |
| [lzx.cpp](lzx.cpp) | Unpacks LZX, a method of cabinet files. |
| [folder_tasks.cpp](folder_tasks.cpp) | Makes, deletes and searches folders step by step. |
| [title_launch.cpp](title_launch.cpp) | Starts another program, or the update of the game. |
| **Files of the library** | |
| [cache_tasks.cpp](cache_tasks.cpp) | Signed files on the disk with earlier answers, tickets and lists: open, find, read, store. |
| [cache_file.cpp](cache_file.cpp) | Where in such a file something lies, and whether its signature is right. |
| [cache_range.cpp](cache_range.cpp) | A piece of one, counted without the signatures between the blocks. The two files before it include this one. |

## Good to know

- `c_client::task_close` ends a task at any time, by the function in its `cleanup`. The game closes what it was given; a part of a larger
  task is ended by that one. Results lie in the task: take them before.
- Closing the task of the logon signs out.
- A task can signal an *event* when it has more work. Without an event the game can keep calling the task each frame.
- Only `XOnlineStartup` and `XOnlineCleanup` take a lock. Nothing keeps two threads from calling the same task at the same time.
- The library also runs outside of the console, against made-up servers: [NATIVE_ONLINE.md](../../docs/NATIVE_ONLINE.md) shows for each subject who
  says what, and what a game has to call.
