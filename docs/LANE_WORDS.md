# Standing orders of a lane that makes code readable

What a lane and the coordinator are is in [LANE.md](LANE.md).

Your files match retail byte for byte already. You give them words: names, comments, constants. Your prompt names your files and your lane.
Read CONTRIBUTING.md, the last chapter of docs/GUIDE.md, and as the example `src/xpp/usb_hub.cpp` with a part of `docs/words/xpp.txt`.
You do not need docs/IDIOMS.md; docs/STEERED.md lists places that are worded only for the compiler (search it for your addresses).

1. Read all of your files before you name anything. Follow a call into another file where that is needed to understand yours.
2. **Functions and globals: only in your word list** `docs/words/<library>_<lane>.txt` (format: head of tools/words.py). Do not rename them in the
   sources and do not run `words.py apply`: the coordinator applies all lists at once. List the functions DEFINED in your files, and the globals that
   mainly belong to your subject. Each function gets a name and a sentence (plain words, at most two sentences: what it does and, where it is not
   obvious, why or when). Order: by address.
3. **Everything else directly in your files:** record fields (`field_1c`), parameters and locals (`a`, `b`, `value`), record names that say
   little, constants (`k_name`) for bare numbers with a meaning (HRESULT codes, request numbers, flags, states). Put `// volatile only for the compiler` or the like at steered places. Keep
   the comments that are good. Do not touch files outside of your list, `include/`, `tools/`, `config/`. Do not commit.
4. Never change what the code does or how it is worded beyond names: no moved statements, no other types, casts or parentheses. After each file:
   `./xl q <file>` must say that all functions match (a file takes under a second). At the end `./xl lib <folder>` for your files.
5. **A name says what the code does.** What the code does not show stays `field_1c` / gets no name; leave a function out of the list rather than guess.
   Do not use names you remember from the Xbox development kit's internals, symbol files or leaked source. Public API names
   (Win32, NT kernel, HTTP, Kerberos, ASN.1, cabinet format, UPnP) and the exported `XOnline...` names in `config/game_names.csv` are fine.
6. The same thing has the same name in all of your files. Records that several files declare in their own way (`c_client`, `s_user`, ...): use the
   same field name for the same offset; write the fields of `c_client` that you could name into `docs/words/<library>_<lane>_client.txt`
   (`offset name | what it is | how sure`). The files get one common header later.
7. Write `docs/files/<library>_<lane>.txt`: how your functions could be sorted into files by subject (format: head of tools/resort.py; 200 to 900 lines
   a file; new file names in lower case with the subject first). Do not move anything yourself.
8. **Second reading:** when all is done, go through your word list from top to bottom with the code beside it and ask of each name and sentence:
   does the code show this? Typical mistakes: two similar functions exchanged, in and out exchanged, true and false exchanged, a time in the wrong
   unit, a name for the case one had in mind instead of what happens. Correct them. This pass is part of the job, not optional.
9. Scratch files only in `build/lane_<name>/`; no background jobs; no compile of more than your own folder.
10. Final report in at most 10 lines: functions named / left open, fields still open, what surprised you (possible bugs in retail, wrong old names),
    and what the coordinator must know.

## XOnline
- Exported functions (3a0620.. and others in `config/game_names.csv`) take the public name, e.g. `XOnlineLogon`. The client's method behind one is named after the
  subject: `logon_start`.
- Methods of `c_client`: subject first (`logon_`, `friends_`, `messages_`, `teams_`, `storage_`, `stats_`, `peers_`, `web_request_`, `presence_`, ...).
- Plain functions and globals begin with `online_` and then the subject, so that they do not collide with other libraries; the ASN.1 coder `asn1_`, the
  Kerberos structures `kerberos_`, the unpacker `lzx_`, cabinets `cabinet_`. No name twice, except methods of different classes.
