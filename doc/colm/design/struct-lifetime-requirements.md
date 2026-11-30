# Struct lifetime and weak references: requirements

Part of [#663]. This says what must be true of struct lifetime and weak
references once #663 lands. It is the seed the design documents build on
([#667] the runtime model, [#668] the instructions, [#669] backing up,
[#670] weak references, [#671] the cycle check), not the design itself: it
says what, and leaves how to them.

## Terms

- A *struct* is any value the runtime keeps as a `struct colm_struct`: a
  user struct or context, a `list` or a `map`, a `parser`, an `_input`, a
  `stream`, and the program's globals.
- A *strong reference* keeps its struct alive. Every struct reference a
  program holds is strong, unless it is declared weak.
- A *weak reference* doesn't keep its struct alive. How one is declared is
  for [#670] to decide.

## Lifetime

1. A struct is freed as soon as the last strong reference to it goes, not at
   program exit. No freeing is deferred, apart from what backing up needs
   (7).
2. A strong reference is held wherever a struct can be: a struct field, a
   local, a parameter, a return value, a global, a list's value, a map's key
   or value, a value the VM holds part way through an expression, a def or a
   token attribute of a tree, and the references the runtime keeps for the
   program, such as a parser's to its context and its input, an input's to
   each stream pushed or sent into it, a `for` loop's to the list or map it
   is over, and those to `stdin`, `stdout`, `stderr` and `argv`.
3. A strong reference goes when its place is overwritten, when its local or
   parameter goes out of scope, however its function or action is left (a
   return, a reject or exit), when its element leaves its list or map, or
   when what holds it is freed.
4. Freeing a struct releases the strong references it holds, to trees and to
   other structs, which may free them in turn. Freeing a struct that leads to
   a great many others, such as a list of a million structs, must not
   exhaust the C stack, just as freeing a large tree doesn't.
5. A def or token attribute that holds a struct, and isn't declared weak,
   holds a strong reference: copying the tree, as copy-on-write does, adds
   one, and freeing the tree releases it. Trees keep their own `refs` scheme
   as it is.
6. At exit, every struct still allocated is freed, as today.

## Backing up

7. Backing up over an action leaves the structs as if the undone change had
   never run:
   - A struct whose last strong reference a change dropped is kept, so that
     backing up can put it back, until the parser that ran the change is
     freed, as a tree that a change dropped is, even past a commit point.
     Then the struct is freed if nothing else holds it.
   - A struct that only an undone change held is freed when the change is
     undone.
   - Undoing a write to a weak reference gives it back its old target, or nil
     if that target has been freed since. The undo record doesn't keep the
     old target alive.

## Weak references

8. A weak reference can be declared wherever a strong one can: a struct
   field, a local, a parameter, a return type, a global, a list's value, a
   map's value, and a def or token attribute of a tree. It can't be a map's
   key: a key that turned nil inside a map would break the map's order,
   and no program can write the key of an element a map holds.
9. A weak reference can refer to any struct a strong reference can.
10. A weak reference doesn't keep its target alive. The one exception is a
    weak token attribute that `make_token` gives a struct: it holds the
    struct strongly, as [#668]'s design says, so storing a strong reference
    there doesn't make a weak one (12).
11. Once its target is freed, a weak reference reads nil, never a dangling
    pointer. Reading or setting a field through it then stops the program,
    as it does through any nil struct.
12. A weak reference reads as its target: it can be used wherever a strong
    reference to its target's type can, and gives the target, or nil.
    Storing what it reads in a strong place makes a strong reference, and
    storing a strong reference in a weak place makes a weak one.
13. Copying a tree whose attribute holds a weak reference gives the copy a
    weak reference to the same target.

## Cycles

14. A program that compiles can't build a cycle of strong references. Colm
    rejects, at compile time, a struct type that can reach itself through
    strong references alone. Every strong reference counts: struct fields, a
    list's values, a map's keys and values, the runtime's own, such as a
    parser's to its input, and those that trees hold. An `any` can be
    assigned to a variable of any tree type, so a place that holds a tree,
    `str` included, can hold a tree of any type: a struct that can hold a
    tree reaches every struct type that an attribute of a tree, or a
    `make_token` argument, can hold. A weak reference on a path breaks it.
    Each cycle of types needs a weak reference in it: one elsewhere among
    the same types isn't enough.
    A cycle made only of contexts' fields that hold contexts is the
    exception ([#779]): a context object has one holder (requirements 4 and
    5 of the [context ownership
    requirements](context-ownership-requirements.md)), so such fields make
    chains of objects, never a cycle, and colm accepts them.
    A parser's reference to its context is the other exception ([#791]): a
    parser that goes anywhere but a local variable takes its object with it
    for good (requirement 10 there), so no parser comes to be held by the
    object it was given, and colm doesn't count the reference.

    This rejects a struct type that holds its own type through a strong
    field, as a singly linked list does, or through a list, as a node with a
    `list` of its children does, and a tree whose attribute holds a
    `list<str>`. In this repository that is `doc/colm/code/struct_route.lm`
    (`Next: stop`), `lang_object` in `grammar/c++/c++.lm` and `lookup1.lm`,
    `foo` in `pointer1.lm`, and the attribute in `globread2.lm` and
    `refcopy13.lm`, all in `test/colm.d`, which change when the check lands.
    The check rejected a context that holds a parser of its own too, until
    [#791]: the parser a context's field holds in `accumbt2.lm`,
    `ctxset1.lm`, `ntrejbt5.lm`, `undofrag2.lm` and `undofrag3.lm` was made
    weak, and is strong again.
15. Apart from what 14 rejects, and a program that names something `weak`,
    the keyword a weak reference is declared with ([#670]), a program that
    compiles today still compiles, and prints the same output, but for one
    change: a stream is closed when it is freed (1), as `close()` closes it,
    not when the program ends. A stream the program drops without closing it,
    by giving its variable another value or by leaving the variable's scope,
    is written out there, and a write that fails stops the program there.
    `stdin`, `stdout` and `stderr` are held until exit, and the streams
    still open at exit are closed in the order they were opened, as today.

## Seeing lost structs

16. With `COLM_LEAK_CHECK` set, and always in a DEBUG build, the runtime
    reports the structs still allocated once exit has released the
    program's own references (its globals, `stdin`, `stdout`, `stderr` and
    `argv`), as `warning: lost structs: N`, the way it reports lost kids and
    trees. The test harness then fails a manual example that loses one, and
    a colm.d case that does, unless the run's `LOST` section has the line
    `lost structs: N`. The runtime still frees them, so valgrind stays clean.

## Validation

colm.d cases show each of these, with `COLM_LEAK_CHECK` and `--valgrind`
clean:

- A struct is freed as soon as its last strong reference goes: a weak
  reference to it reads nil right after.
- A struct that only a tree attribute holds stays alive while the tree does,
  and a weak attribute reads nil once its target is freed.
- A parent and child, the child linked back by a weak reference, are freed in
  full: no lost structs.
- A stream the program drops without closing it is closed at the drop: a
  file reads back what was sent to it, and a stream on `/dev/full` stops
  the program there.
- An input reads a stream pushed into it after the statement that opened
  the stream has ended, and a `for` loop goes on over a list that a
  function it calls has replaced.
- Backing up keeps a struct that an undone action dropped, frees one that
  only the undone action held, and gives a weak reference back its old
  target, or nil.
- Colm rejects (a `COMP_ERR` case) a struct type that holds itself, two that
  hold each other, one that holds itself through a list, and one that holds
  itself through a tree attribute, and accepts each once a weak reference is
  on every cycle.

## Out of scope

- Trees keep their `refs` and downref scheme as it is, and cycles that run
  only through trees are not part of this.
- How a weak reference is declared, the runtime layout, the instructions,
  how backing up is done, and how the check works: [#667] to [#671].
- Host programs: exports give a host trees, never structs. A host function
  given a struct holds a counted reference to it, and counts a struct it
  returns, as [#668]'s design says.

[#663]: https://github.com/adrian-thurston/colm-suite/issues/663
[#667]: https://github.com/adrian-thurston/colm-suite/issues/667
[#668]: https://github.com/adrian-thurston/colm-suite/issues/668
[#669]: https://github.com/adrian-thurston/colm-suite/issues/669
[#670]: https://github.com/adrian-thurston/colm-suite/issues/670
[#671]: https://github.com/adrian-thurston/colm-suite/issues/671
[#779]: https://github.com/adrian-thurston/colm-suite/issues/779
[#791]: https://github.com/adrian-thurston/colm-suite/issues/791
