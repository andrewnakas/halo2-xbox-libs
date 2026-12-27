# Direct3D finishers

Read docs/LANE.md, then docs/GUIDE.md (its d3d8 paragraph too) and docs/IDIOMS.md to its end: the rules found last (operand order, visible callee
bodies, block-scoped locals, reused parameters, one more named value, `goto done`, constants' ranks, parentheses and casts for the
scheduler) solved nearly all other near misses, but have hardly been tried on Direct3D.

- src/d3d8 is ONE link: check with `./xl q src/d3d8/d3d8.cpp`. It agrees with the link of the whole game, so do not run gamelink.py.
- Several lanes work here at once. Edit only your own files, keep every change of a shared header additive, and work on a private copy
  of the folder (`build/lane_<name>/d3d8`, same relative includes) while a function is in flux; bring a change into src/d3d8 only when it
  makes nothing in the whole link worse. A new caller, a new callee body or another parameter order can turn the register convention of
  other functions: look at the total count, not only at your function.
- Tools: tools/ltvar.py (variants, SHAPE), tools/ltsearch.py, tools/lttrace.py (split). `./xl trace` and `./xl whatif` do not handle
  link-time sources: for a function whose conventions are ordinary, copy it into a plain `/O2` file without `// @ltcg` and trace that.
- At most 2 background jobs for each lane. No whole-game links.
- Final report in at most 6 lines: matched, near (address:rows), root cause of each solved one, anything artificial that you left.
