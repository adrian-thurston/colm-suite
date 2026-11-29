# The fence model

A standalone model of colm's trees, reference-counted structs, weak
references and the parser's undo. It was built for [#788], to test a fence for
a context object that needs no borrow analysis:

- a `new parser` gets a deep copy of its context;
- a plain `parse` gets the object itself;
- results come out after a final `finish()`;
- the undo checks what it undoes.

It follows [#663]'s designs in `doc/colm/design/`:
- `struct-lifetime-requirements.md`
- `struct-lifetime-runtime.md`
- `weak-reference-design.md`
- `struct-lifetime-backing-up.md`

It isn't colm, and isn't linked into libcolm. Nothing in the top-level build,
`make check`, CI or the dist builds or runs it.

What it found is in [findings.md](findings.md).

## Running it

```bash
make -C experiment/fence check      # every case
make -C experiment/fence valgrind   # every case under valgrind
make -C experiment/fence bench      # what the copy costs, as a Markdown table
```

`fence-test` takes options of its own:

```
fence-test [-v] [-V] [-l] [-1 NAME] [NAME...]
```

- **A NAME** picks the cases whose full name (`interfere.list_push/off`),
  `group.name` (`interfere.list_push`) or group (`interfere`) it is.
- **`-l`** lists the cases.
- **`-1 NAME`** runs one case in this process, as a debugger would want it.
- **`-V`** runs each case under valgrind.
- **`-v`** prints each case's stderr.

## The files

| File | What it holds |
|---|---|
| `model.h` | the types and calls |
| `heap.c` | every allocation's header, the state check, the stop, the leak report |
| `struct.c` | structs, lists, maps, weak cells, counting and freeing, paths |
| `tree.c` | copy-on-write trees, and pointer trees for a struct in an attribute |
| `undo.c` | the undo log, its records and their fingerprints |
| `parser.c` | inputs, streams, the model parser, `parse` and `new parser` |
| `fence.c` | the copy at hand-off and the declared-type check |
| `dump.c` | a graph's canonical text, for the checks |
| `runner.c`, `test.h` | the forking runner and the case table |
| `t_lifetime.c` | nothing lost or freed twice, across backing up and commits |
| `t_interfere.c` | each way outside code can interfere, with the fence on and off |
| `t_copy.c` | the copy: sharing, cycles, weak fix-ups, refusals, streams |
| `t_results.c` | reading the context after `finish()`, and the stops after it |
| `bench.c` | the cost of the copy |

## How a case ends

Each case runs in a forked child of its own. It passes when its exit status,
and the first line of its stderr, are what its entry expects:

| Outcome | Exit | Stderr | Stands for |
|---|---|---|---|
| ok | 0 | nothing | the program runs |
| fatal | 1 | `fatal: ...` | colm's `runtime_error()`: a clean stop |
| refused | 2 | `refused: ...` | a colm compile error, checked as the call is made |
| lost | 3 | `lost structs: N` | the leak check at `model_free()` |
| bug | 6 | `bug: ...` | the model's own error, such as a freed allocation used |

A failed `CHECK()` exits 4, and valgrind's errors 5. A signal, a hang or a
wrong message fails the case.

A stop frees every allocation through the kinds' lists, so valgrind stays
clean after one. By default a freed block is kept, marked freed, so the state
check sees a use or a second free. Built with `-DMODEL_MALLOC`, as the
valgrind and bench builds are, freed memory goes back to malloc.

## Modes

`model_new( global_type, fence )` sets the mode.

| | Fence on | Fence off, as main |
|---|---|---|
| `new_parser()` | the parser gets a copy of the context | the parser gets the context itself |
| refusals | the declared types, the copy's, #714's | none |
| `model_parse()`'s items | all evaluated before the first send | each before its own send |
| `parser_context()` before `finish()` | stops | allowed |

The backstop, the undo's checks, is on in both. Each interference case runs
in both modes: with the fence off, the backstop must stop it cleanly.

## The model parser

It has no grammar or LR tables. Each character of its input is a token, and a
step of its own, with a block of undo records:

- **`(`** opens a point the parser can back up to.
- **`)`** closes it: a commit, which releases nothing.
- **`!`** backs up to the point, putting the text back, and takes the same
  text again with the grammar's alternative actions, as colm tries `A1` and
  then `A2`. On the alternative path, `!` closes the point.
- **Any other character** runs its action, if the grammar has one. An action
  is C, and works on the model through paths, as colm code would.

[#663]: https://github.com/adrian-thurston/colm-suite/issues/663
[#788]: https://github.com/adrian-thurston/colm-suite/issues/788
