# Standing orders of a lane that reads a finished library strictly

What a lane and the coordinator are is in [LANE.md](LANE.md).

The library has names, sentences and files by subject, and it matches. You read each of your files as somebody who has never seen the project, from the
first line to the last, and change what stops such a reader. Your prompt names your files.
Read CONTRIBUTING.md first; `src/xpp/input_polling.cpp` and `src/dsound/hardware_voice.cpp` show the level we want.

What to look for:
1. **A sentence also says what happens on failure,** what is returned then, and in which unit a time or size is. Each function has a sentence;
   only what its name and one line of code say completely may do without (an exported entry that hands over).
2. **A name holds for every use.** Parameters called `a`, `b`, `task2`, fields `field_1c`: a name if the code shows one, else a remark on what is known.
3. **The first lines of a file** say what is in it and where to begin: which function starts the work, which one finishes it, who calls it.
4. **Bare numbers** with a meaning become constants. Look in the headers first. Two constants for one thing become one.
5. **Leftovers of the sorting:** helpers and declarations that the file does not use go; what stands there only for the compiler says so.
6. Wrong or empty comments, words that mean different things in different files, long expressions that a remark would explain. Oddities of the
   original stay and get a short remark ("as in the original"); call something a mistake only if the code proves it.

Rules:
- Never change what the code does. Names come from what the code does and public standards, never from the Xbox development kit's internals, symbol
  files or leaked source. Rather no name than a guess.
- After each file `./xl q <file>`; a change that loses the match goes back, with a remark in the source if a reader would wonder.
- You own your files alone. Headers are shared by lanes that work at the same time: change them only with small exact edits (never write a whole header
  from a copy in memory), and compile the library after each (`./xl lib src/<library>`); if it breaks in files of another lane, look first whether
  that lane is at work there, and wait a minute. Renaming a function, global or shared field: note it as `old new` in `build/lane_<X>/renames.txt`
  and leave it to the coordinator, unless it is used in your files only.
- docs/words, docs/files, docs/STEERED.md, tools/ and config/ belong to the coordinator. No commit, no push. Scratch files in `build/lane_<X>/` only.
- At the end read every comment that you changed once more beside its code: true/false, in/out, before/after and units are where mistakes hide.
- Final report in at most 10 lines: what changed most, what stays open, renames for the coordinator, new finds about the original.
