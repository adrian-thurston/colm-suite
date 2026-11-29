# The fence model: findings

For [#788]. This is what the model in this directory found about a fence for
a context object that has no borrow analysis:

- a `new parser` gets a deep copy of its context, with weak references fixed
  up;
- a plain `parse` gets the object itself, and evaluates its items before its
  first send;
- results come out through the parser after a final `finish()`;
- [#714]'s and [#729]'s rules stay;
- the undo checks what it undoes, as a backstop.

The model follows [#663]'s designs for struct lifetime, weak references and
backing up. It is C, kept apart from `src/colm`, and isn't linked into
libcolm. [README.md](README.md) says how to run it. Everything below was run
on main at f82f129e, with `make check` (79 cases, 0 failed), `make valgrind`
(78 cases, 0 failed; `double_free` checks the model's own state check, and
doesn't run under valgrind) and `make bench`.

## 1. The claim

> While a parser can back up over its actions, no other code reaches the data
> those actions changed. Any case the rules miss ends in a clean stop, never a
> crash or a corrupted structure.

**It holds in the model, with two exceptions to its first half.** In each of
the two, outside code reaches what the parser's actions changed, but the
backstop stops the program cleanly. So the second half holds in every case.

Each interference case (`t_interfere.c`) ran three ways:
- **fence on:** the theory;
- **fence off:** the parser gets the object itself, items run between sends,
  and no compile-time rule applies, as on main. The backstop stays on;
- **no backstop:** the fence off, and the undo's checks compiled out. This
  was a scratch build, not committed, to see what the backstop catches.

| Case | Outside code, between the sends | Fence on | Fence off | No backstop |
|---|---|---|---|---|
| `field_nil` | `C->S = nil` | ok: the copy is backed up | stop: nil on the path | colm's own nil stop |
| `field_replaced` | `C->S = new s` | ok | stop: another object | undone into the new struct, unseen |
| `field_value` | `C->N = 2` | ok | stop: a value it didn't write | the program's write lost |
| `global_change` | `global->N = 2` | refused (#714) | stop: a value it didn't write | the program's write lost, unseen |
| `global_take` | pops `global->L` | refused (#714) | stop: list changed | segfault |
| `tree_nil` | `C->T = nil` | ok | stop: nil on the path | colm's own nil stop |
| `tree_replaced` | `C->T` = another tree | ok | stop: another object | undone into the new tree, unseen |
| `tree_shape` | `C->T` = a leaf | ok | stop: another object | stopped by the kid range check |
| `tree_attr` | writes `C->T`'s attribute | ok | stop: a value it didn't write | the program's attribute lost, unseen |
| `list_push` (#683, #706) | pops `C->L` | ok | stop: list changed | the undo took the program's element |
| `list_pop` | pushes onto `C->L` | ok | stop: list changed | the list reordered, `[5, 7, 6]` |
| `map_insert` | removes the key | ok | stop: map changed | segfault |
| `map_remove` | sets the key | ok | stop: map changed | the map holds key 2 twice |
| `two_parsers` (#718) | a second parser pushes | ok: each has its own copy | stop: list changed | the undo took the other parser's element |
| `send_shared` (#368) | sends to the parser `C->Q` | refused: the type holds a parser | stop: parser sent to since | the undo backed `Q` up over the program's send too, unseen |
| `send_hidden` | the same, the parser under an `any` | stop: the copy reaches a parser | stop: parser sent to since | the same |
| `gets_push` | pushes through `P->gets()` | **stop: input changed** | stop: input changed | unseen |
| `drop_last_ref` | drops its last reference | ok: the record holds it | ok | ok |
| `parse_item` (#757) | a later item's code writes `C->N` | ok: the item ran first | stop: a value it didn't write | the item's write lost |
| `nested_lend` (#785) | the action pops what it lent | ok | stop: list changed | the undo took out the 5 the list started with |
| `stream_pull` | pulls from `C->S` | **stop: stream pulled from** | stop: stream pulled from | unseen |
| `stream_write` | writes to `C->S` | ok: writes aren't undone | ok | ok |
| `clean_backup` | nothing | ok: every kind of record undone | ok | ok |

"Unseen" means the run ended without a stop, as if nothing were wrong. The
undo had gone ahead on data that outside code had changed.

So with the fence off, every interference the cases make ends in the
backstop's clean stop. Without the backstop, they end in two segfaults, three
corrupted lists or maps, and lost or silently misdirected undos.
`clean_backup` backs up over every kind of record with no interference, and
shows that the backstop doesn't stop a correct program.

### The two exceptions

**A push through `gets()` before `finish()`** (`gets_push`). `P->gets()`
hands outside code the parser's input. A push onto it between the sends
changes what the parser's undo puts back. Only the input's count of changes
at its front catches it. Two rules could close it:

- Stop `gets()` on a `new parser` before its `finish()`. This refuses
  `src/cgil/rlhc-go.lm`, `src/cgil/rlhc-zig.lm` and the manual's
  `send_trim.lm`. Each calls `gets()` before its first send, only to call
  `auto_trim()`.
- Stop a push or a pull on a `new parser`'s input from outside its own
  actions before its `finish()`. This refuses only test cases: `toppush1.lm`,
  `toppush2.lm`, `toppush3.lm`, `pushnil1.lm`, `nilstream1.lm` and
  `treesend5.lm` push through `gets()`.

The second is the narrower, and is the one to take.

**A pull from a shared stream** (`stream_pull`). Streams are shared across
the fence, and colm undoes an action's pull from a stream (`IN_STREAM_PULL_BKT`).
So the undo of a pull, after outside code pulled from the same stream, puts
text back out of order. Only the stream's count of pulls catches it.
Section 4 weighs the rules.

### What the backstop can't see

- **A value written again.** A field's fingerprint is the value the change
  wrote. Outside code that writes the same value there passes the check, and
  the undo then puts the old value back over it. That loses a write, but
  corrupts nothing.
- **Fingerprints by serial.** The model compares objects and trees by a
  serial each allocation gets, never by pointer, since a freed address can be
  reused. Colm has no serials. It would need a word per struct and tree, or
  records that hold, strongly, the object each step of a path reached.

## 2. Cost

`make bench`, on this machine:

- machine: x86_64
- cpu: Intel(R) Core(TM) i9-10900K CPU @ 3.70GHz
- compiler: gcc 15.2.0
- flags: -O2 -g -DMODEL_MALLOC -std=gnu11 -Wall -Wextra
- each allocation's header (the model's own checks): 40 bytes
- times: the median of 5 runs, in microseconds

| graph | N | build | copy | copy / build | bytes copied | structs | trees copied | trees shared | weak fixed | memo |
|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| map | 1 | 0.3 | 0.4 | 1.25 | 600 | 3 | 0 | 3 | 0 | 6 |
| map | 10 | 2.3 | 1.5 | 0.64 | 2464 | 12 | 0 | 30 | 0 | 42 |
| map | 100 | 19.7 | 16.4 | 0.83 | 21360 | 102 | 0 | 300 | 0 | 402 |
| map | 1000 | 193.4 | 181.2 | 0.94 | 208528 | 1002 | 0 | 3000 | 0 | 4002 |
| map | 10000 | 2057.7 | 3582.9 | 1.74 | 2131408 | 10002 | 0 | 30000 | 0 | 40002 |
| map | 100000 | 31380.5 | 48148.1 | 1.53 | 21048912 | 100002 | 0 | 300000 | 0 | 400002 |
| map_lists | 1 | 0.4 | 0.6 | 1.25 | 1000 | 5 | 0 | 3 | 0 | 8 |
| map_lists | 10 | 3.3 | 2.2 | 0.66 | 4448 | 14 | 0 | 30 | 0 | 44 |
| map_lists | 100 | 28.3 | 36.5 | 1.29 | 39184 | 104 | 0 | 300 | 0 | 404 |
| map_lists | 1000 | 281.2 | 199.5 | 0.71 | 384752 | 1004 | 0 | 3000 | 0 | 4004 |
| map_lists | 10000 | 2637.3 | 3008.0 | 1.14 | 3891632 | 10004 | 0 | 30000 | 0 | 40004 |
| map_lists | 100000 | 42661.9 | 87530.4 | 2.05 | 38649136 | 100004 | 0 | 300000 | 0 | 400004 |
| map_weak | 1 | 0.3 | 0.5 | 1.36 | 616 | 3 | 0 | 3 | 0 | 6 |
| map_weak | 10 | 2.6 | 1.9 | 0.72 | 3200 | 12 | 0 | 30 | 9 | 42 |
| map_weak | 100 | 24.1 | 18.4 | 0.76 | 29296 | 102 | 0 | 300 | 99 | 402 |
| map_weak | 1000 | 231.7 | 188.8 | 0.81 | 288464 | 1002 | 0 | 3000 | 999 | 4002 |
| map_weak | 10000 | 2410.0 | 2352.9 | 0.98 | 2931344 | 10002 | 0 | 30000 | 9999 | 40002 |
| map_weak | 100000 | 39197.7 | 65853.3 | 1.68 | 29048848 | 100002 | 0 | 300000 | 99999 | 400002 |
| tree | 1 | 0.2 | 0.3 | 2.05 | 160 | 1 | 0 | 1 | 0 | 2 |
| tree | 10 | 0.3 | 0.4 | 1.30 | 160 | 1 | 0 | 10 | 0 | 11 |
| tree | 100 | 2.7 | 2.2 | 0.82 | 160 | 1 | 0 | 100 | 0 | 101 |
| tree | 1000 | 20.2 | 24.4 | 1.21 | 160 | 1 | 0 | 1000 | 0 | 1001 |
| tree | 10000 | 199.7 | 284.0 | 1.42 | 160 | 1 | 0 | 10000 | 0 | 10001 |
| tree | 100000 | 2177.4 | 4052.1 | 1.86 | 160 | 1 | 0 | 100000 | 0 | 100001 |
| tree_ref | 1 | 0.3 | 0.5 | 1.50 | 490 | 2 | 2 | 3 | 0 | 7 |
| tree_ref | 10 | 0.5 | 0.8 | 1.65 | 1498 | 2 | 11 | 3 | 0 | 16 |
| tree_ref | 100 | 2.8 | 5.8 | 2.10 | 11578 | 2 | 101 | 3 | 0 | 106 |
| tree_ref | 1000 | 20.4 | 47.7 | 2.33 | 112378 | 2 | 1001 | 3 | 0 | 1006 |
| tree_ref | 10000 | 205.6 | 515.3 | 2.51 | 1120378 | 2 | 10001 | 3 | 0 | 10006 |
| tree_ref | 100000 | 2138.3 | 6978.8 | 3.26 | 11200378 | 2 | 100001 | 3 | 0 | 100006 |

The graphs:
- `map`: a map of N structs, each with a three-node tree of its own;
- `map_lists`: the same, each struct also in two lists;
- `map_weak`: the same, each struct with a weak reference to the one before;
- `tree`: a chain of N nodes that holds no reference;
- `tree_ref`: the same chain, with a struct at the bottom, so the whole chain
  is copied.

"Bytes copied" is what the copy keeps once its memo is freed.

**What it costs.**
- **Time.** A copy costs about what building the graph cost: 0.6 to 2.1
  times for the maps, 0.5 microseconds or so an entry. At 1,000 entries that is
  0.2 ms. At 100,000 it is 48 ms for the map, 88 ms when every struct is in
  two lists, and 66 ms when each holds a weak reference.
- **Memory.** It doubles what the graph takes: about 210 bytes an entry for
  the map and 390 for `map_lists`. These figures include the model's
  40-byte header on every allocation, and its 16-byte tagged values.
- **Weak references.** A fix-up costs about 0.2 microseconds and 80 bytes:
  its cell with its header, and the field that holds it.

**When it is too dear.** Up to 10,000 entries, a copy at hand-off is a few
milliseconds, small beside the parse that follows. At 100,000 entries it is
tens of milliseconds and tens of megabytes for each `new parser` the object
goes to. A program that hands one large table to a parser per input is the
case to worry about, since it pays for every parser. Today no program outside
`test/colm.d` gives a `new parser` a context at all (section 6), so no
program pays it now. Persistent lists and maps, out of scope here, would make
the copy cheap for such a program.

**The summary bit.** The `tree` rows walk a tree that holds no reference and
copy nothing. From 1,000 nodes up, that costs 1.2 to 1.9 times what building
the tree did: 4 ms for 100,000 nodes. A bit on each tree, "something below holds a reference",
kept as trees are built and written, would let the copy share such a tree
without walking it. Colm needs it only if large parse trees go into contexts
that go to `new parser`s, and no program in the repository does that today.
It can wait for one.

**The model isn't colm.** Colm allocates from pools, and its fields are a
word, not a tagged value. Its trees are bigger, with kids kept as `kid_t`
lists. Its copy would differ in its constants, not in how it grows. The
growth is linear in what the copy reaches: the `tree` rows show that
reaching a node costs, even when the node is shared.

## 3. Weak references

- **Inside the graph, nothing changes.** Parent links and a ring of weak
  references come out pointing into the copy, as the originals pointed into
  the original (`copy_cycles`). A weak reference to a struct the context also
  holds strongly points at the copy of that struct (`copy_weak_outside`).
- **A link out of the graph becomes nil** (`copy_weak_outside`). A program
  with a weak reference from its context to an object it keeps outside, such
  as a table the main program owns, sees nil inside the parser. If the parser
  needs the object, the program has to put it in the context strongly, and
  then the parser gets a copy, not the program's object. Nothing the parser
  does to it reaches the program, until the program reads the parser's
  context after `finish()`.
- **Parsers, inputs and streams.** A weak reference to a parser or an input
  becomes nil, with no refusal (`copy_weak_parser`). A weak reference to a
  stream becomes the stream itself when the copy holds the stream strongly,
  since a shared stream is on both sides of the fence, and nil otherwise
  (`copy_stream`).
- **Cost.** The fix-up adds a pass over the weak references after the walk,
  with no search: the memo gives each target's copy.

## 4. Streams

- **Writes share harmlessly** (`stream_write`). Writes are never undone, so a
  stream that both sides write to, as an output stream, changes nothing the
  parser backs up over. Both sides' text comes out in the order it was
  written.
- **Pulls don't** (`stream_pull`). Colm undoes an action's pull from a
  stream, so a pull by outside code between the sends makes the undo put
  text back out of order. The model's backstop, the stream's count of
  pulls, stops it cleanly.

The options for colm:

- **(a) Refuse streams at hand-off**, as parsers and inputs are. The claim
  then holds by construction, but no context that holds a stream, an output
  stream included, can go to a `new parser`.
- **(b) Share them, with the backstop**, as the model does. Output streams
  just work, and for pulls the claim holds only through the clean stop.
- **(c) Share them, and refuse a pull from a stream in what a `new parser`
  runs.** Main already refuses one from a global stream there:
  `test/colm.d/globchg14.lm` is a compile-error case, "cannot change stdin, a
  global, in an action of a restartable parser". (c) extends that to a stream
  the context holds. In the repository's running programs, an action pulls
  from a stream other than its own input only in `pullbt2.lm`, in a plain
  parse, which the fence doesn't copy, and in `nilstream1.lm`, from a nil
  stream, to check the stop. So (c) refuses no running program.

**Streams can be shared.** Take (c): it keeps output streams in contexts,
closes the one gap, and refuses nothing that runs today.

## 5. What didn't fit

What colm's runtime does that the model leaves out, and what meeting it in
colm would take:

- **Parse trees.** The model's parser builds no tree: no `P->tree`, no
  `lhs`, no token attributes, no reducers or commit code. A tree that the
  actions of a `new parser` build can hold references into its copied
  context, and is read after `finish()`, as the context is, so the fence
  covers it. #785's tree variant, a tree an action builds and keeps in a
  local, is the struct variant `nested_lend` tests: the action holds its own
  object's data, and the new parser has a copy.
- **Parsing.** The model has no LR tables, no lookahead and no ignore
  tokens. Each character is a token and a step, and a send's text is used up
  before it returns. Colm's parser keeps lookahead, so undoing a send
  (`IN_SEND_TEXT_BKT`) has text partly scanned to deal with. The step count
  is still the fingerprint for it.
- **The input.** It is text only: no trees pushed as tokens, no
  `push_ignore`, no `push_stream`, and no stream held by an input. An input
  that holds a pushed stream would share that stream, as a context's does,
  under section 4's rule.
- **Maps.** A map's keys are `long`. Colm's maps can be keyed by a tree or
  a struct. A copy of one keyed by structs has new keys, and keeps the
  original's order only if the keys compare by value, not by address. The
  model doesn't test it.
- **Code.** There are no functions, iterators, locals or VM stack: an action
  is C. A `for` loop holds its list or map ([#715]). Under the fence, outside
  code's loops are over the original and the parser's over its copy, so
  nothing new arises.
- **Commits.** The model's `)` is a commit: no record is released before the
  parser is freed, as `struct-lifetime-backing-up.md` decides for colm. The
  model's parsers live as long as the case does, so the memory that keeps
  isn't measured.
- **Exit and unwinding** from an action, and host programs, aren't modelled.
- **The cycle check** ([#671]) isn't modelled. The copy handles cycles of
  strong references through its memo anyway.
- **Requirement 9 of `global-change-requirements.md`** isn't modelled. A
  scratch case, not committed, put a global's list into a context through a
  plain parse's action, then gave the context to a `new parser` and popped
  the global's list between the sends. With the fence on it ran clean: the
  parser's list was a copy. With the fence off it stopped. So under the
  fence, requirement 9 isn't needed.
- **#729's rule** holds by construction in the model, which sends only text.
- **#714's rule** stays. In the model it refuses a change through the global
  and a reference taken out of it, but not a write to a stream the global
  holds, since writes aren't undone (its requirement 6).
- **What the model adds to colm's runtime:**
  - the copy itself;
  - a serial, or a held reference, for each step's fingerprint (section 1);
  - a change count on lists, maps, streams and inputs. Main has none on
    lists, maps or streams; an input's undo has none either;
  - a record kind for a point's open and close, to restore the stack of
    points.

  The last is the model's own, since its points stand for colm's LR
  backtracking.

## 6. What the fence changes in colm

Each change a program would see:

- **A parse evaluates its items before its first send.** On main it doesn't.
  `LangTerm::evaluateParse()` (`src/colm/synthesis.cc`) emits each item's
  code, then its send, then the parse, in one loop. Built from f82f129e,
  `parse S: start[ "a; c; d; " f() " e;" ]`, with a print in `item`'s
  reduction action and in `f()`, prints `action: item a`, `action: item c`,
  `item 2 runs`, `action: item d`, `action: item b`, `action: item e`. Under
  the fence, `f()` runs first. A program whose later item depends on what an
  earlier item's actions did sees it not yet done. Main's other rules for
  this case go: [#757]'s, and requirement 7 of
  `context-ownership-requirements.md`.
- **`new parser<T>( C )` leaves `C` as it was.** The parser works on a copy,
  and the program reads the results through the parser after `finish()`
  (theory 4). Colm has no way to do that today: a parser's fields are `tree`
  and `error` (`Compiler::initParserFunctions()` and `initParserField()`,
  `src/colm/declare.cc`). It needs one, such as a `ctx` field that reads the
  parser's context after its `finish()` and stops before it. Of the 18
  running programs that give a `new parser` a context, all in `test/colm.d`,
  6 read the object they gave through `->` afterwards: `ctxhold13.lm`,
  `ctxhold5.lm`, `ctxhold6.lm`, `ctxlend2.lm`, `ctxloan28.lm` and
  `ctxset2.lm`.
- **A context that reaches a parser or an input is refused at hand-off.**
  It is refused by its declared type where that shows one, and stopped at
  run time where an `any` or a cast hides it. Of the 18, 4 have a context
  type that holds a parser: `ctxhold12.lm`, `ctxhold13.lm`, `ctxhold5.lm` and
  `ctxloan48.lm`. A context given to a plain `parse` isn't copied, so it can
  still hold a parser, as `accumbt2.lm` and `ctxset1.lm` do.
- **Two new stops, closing section 1's exceptions:** a push or a pull on a
  `new parser`'s input from outside its actions before its `finish()`, and a
  pull from a stream in what a `new parser` runs.
- **Rules that could go.** Of `context-ownership-requirements.md`
  ([#767]):
  - **Requirements 3 to 16**, with their errors (18), are what the copy
    makes unneeded: the compile-time claim, one owner, moves, lending, loans,
    and what outside code may put into an object. With them go
    `Compiler::Own`, `mergeOwns()`, `checkLoopOwns()`, `leaveLoop()`, the
    loans, and the 89 `COMP_ERR` cases in `test/colm.d` that refuse a
    program for giving a `new parser` a context. Most of those test those
    checks.
  - **Requirement 17**, [#729]'s, stays.
  - **[#779]'s exception** in requirement 14 of
    `struct-lifetime-requirements.md` rests on one owner: a context that holds
    its own type makes chains, never a cycle. It would go, and such a field
    would need a weak reference again.

  Of `global-change-requirements.md`, requirement 9 goes (section 5), and
  [#714]'s other requirements stay.
- **Programs outside the tests.** None outside `test/colm.d` gives a `new
  parser` a context. The programs that give a context at all use a plain
  `parse`, which the fence doesn't copy:
  - `grammar/c++/c++.lm` (`parse S: lookup::start( Lookup )[ stdin ]`);
  - `grammar/python/python.lm`;
  - the manual's `ctx_typedef.lm`, `ctx_undo.lm` and `ctx_reject.lm`.

  The manual's text in `3_04_undo.adoc` and `3_06_send.adoc` describes a
  `new parser` given a context, and would change.

## 7. Recommendation

**Replace #767's design with this one.**

- **The claim holds by construction.** In every way of interfering the model
  tried, it holds without any analysis of who owns what. The two exceptions
  are caught by the backstop, and each closes with a run-time rule that
  refuses only test cases.
- **The backstop catches what the rules miss.** With the fence off, it
  stopped every interference cleanly. Without it, the same cases segfaulted
  or corrupted lists and maps. A gap in the rules then costs a clean stop,
  not a crash, which #767's static checks can't promise: #787 lists how they
  were patched case by case.
- **The cost falls only on what uses it:** a `new parser` given a context.
  No program outside the tests does that, and it is linear in what the
  context reaches.

What it rests on, and so the order to build it in:

1. **[#663]'s runtime:** counting and freeing structs, weak cells, and
   records that hold what their undo puts back. The copy needs the counts,
   the fix-up the cells, and the backstop the records' holds. #663's
   implementation issues for [#668]'s and [#669]'s designs come first.
2. **The design issue below:** its requirements and design documents, then
   the change. It removes #767's checks and the cases that test only them,
   as #767's requirement 20 had #767 remove what came before it.

#785, #786 and #787 are gaps in #767's design, and would close with it, not
be fixed in it.

### The design issue to file

The maintainer files this; the session that wrote this report didn't.

**Title:** colm: a context object lent to a new parser stays reachable from outside code, and compile-time ownership checks can't close every way

**Body:**

```markdown
A context object given to a `new parser` is lent to it by #767's design:
compile-time ownership and borrowing keep outside code away from it while
the parser can back up. Colm can't make that sound. References alias, trees
copy implicitly, and no type says who owns what, so each review of #771,
#772 and #773 (PRs #781, #782 and #784) found the next missing case. #787
lists the design's gaps, and #785 and #786 are two of them.

#788 tested a fence with no borrow analysis in a standalone model of colm's
trees, structs and weak references (`experiment/fence/`, its findings in
`experiment/fence/findings.md`). The claim held there: while a parser can
back up, no other code reaches what its actions changed, but for two cases
that a run-time rule closes, and any case the rules miss ends in a clean
stop. Without the model's backstop, the same cases segfaulted or corrupted
lists and maps.

## The design

1. **A parse evaluates its items before its first send.** No code then runs
   while any `parse` can back up, so only a `new parser` needs a fence. A
   parse that a `new parser`'s action starts is undone only with the action.
2. **A `new parser` gets a deep copy of what it is given.**
   - The copy follows strong references, by run-time type, so a cast or an
     `any` hides nothing. A memo copies each object once, which keeps
     sharing and cycles.
   - A tree is copied along the paths to attributes that hold a reference,
     and shared otherwise.
   - Each weak reference in the copy points at the copy of its target, or
     is nil if the copy doesn't hold the target strongly.
   - Streams are shared. A context that reaches a parser or an input is
     refused: by its declared type where that shows one, at run time
     otherwise.
3. **A plain `parse` gets the object itself.**
4. **Results come out after a final `finish()`,** through the parser: a new
   way to read a parser's context, which stops before its `finish()`. A
   send, a push onto its input, or a second `finish()` after it stops the
   program (#439).
5. **These rules stay:** #714's (what a `new parser` runs doesn't change a
   global or take a reference out of one), and #729's (a tree that can hold
   a reference goes into a parse as its text).
6. **Two new stops:**
   - a push or a pull on a `new parser`'s input from outside its own
     actions, before its `finish()`;
   - a pull from a stream in what a `new parser` runs, as #714 already
     refuses one from a global stream.
7. **The undo checks what it undoes,** and stops cleanly through
   `runtime_error()` when it finds something else. Each record keeps:
   - for a field or a variable, the value written;
   - for a path, the object reached at each step;
   - for a tree write, the tree and the kid or attribute written;
   - for a list, a map, a stream or an input, its count of changes;
   - for a send, the target parser's step count after it.

## What it replaces

- **#767's requirements 3 to 16 and 18:** one owner, moves, lends, loans
  and their checks (`Compiler::Own`, `mergeOwns()`, `checkLoopOwns()`,
  `leaveLoop()`), and the `COMP_ERR` cases that test only them. #729's
  requirement 17 stays.
- **Requirement 9 of `global-change-requirements.md`,** and #757's rule for
  a parse whose later item runs code.
- **#779's exception to the cycle check,** which rests on one owner.

## What a program sees

- **A parse's items run before its first send.**
- **`new parser<T>( C )` leaves `C` as it was.** The program reads the
  results through the parser after `finish()`. Six running `test/colm.d`
  cases read `C` afterwards.
- **A context that reaches a parser can't go to a `new parser`.** Four
  running `test/colm.d` cases have one.
- **Programs outside `test/colm.d`** give contexts only to plain `parse`
  statements, and are unaffected. The manual's `3_04_undo.adoc` and
  `3_06_send.adoc` change.

## Depends on

#663's runtime: struct counting and freeing, weak cells, and records that
hold what they put back (the implementations of #668's and #669's designs).
The copy, the weak fix-up and the backstop rest on them.

## Decisions for the plan

- **Fingerprints:** a serial in each struct and tree, or records that hold
  each step's object strongly.
- **Reading a parser's context:** the field's name and type.
- **The summary bit:** whether trees get one, "something below holds a
  reference", so the copy skips a tree with nothing to copy (#788's bench:
  4 ms to walk 100,000 nodes that need no copy).
- **Splitting the work:** the requirements and design first, then the
  removal of #767's checks with the new fence, in one change or several.

#785, #786 and #787 are gaps in #767's design, and go with it.
```

[#663]: https://github.com/adrian-thurston/colm-suite/issues/663
[#668]: https://github.com/adrian-thurston/colm-suite/issues/668
[#669]: https://github.com/adrian-thurston/colm-suite/issues/669
[#671]: https://github.com/adrian-thurston/colm-suite/issues/671
[#714]: https://github.com/adrian-thurston/colm-suite/issues/714
[#715]: https://github.com/adrian-thurston/colm-suite/issues/715
[#729]: https://github.com/adrian-thurston/colm-suite/issues/729
[#757]: https://github.com/adrian-thurston/colm-suite/issues/757
[#767]: https://github.com/adrian-thurston/colm-suite/issues/767
[#779]: https://github.com/adrian-thurston/colm-suite/issues/779
[#788]: https://github.com/adrian-thurston/colm-suite/issues/788
