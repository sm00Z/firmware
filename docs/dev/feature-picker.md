<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->
# The feature picker

A person chooses what their firmware can do, and the web editor makes that firmware. This page says how the choices, the
build and the editor stay the same thing.

## The table

`config/picker.json` is the one list of what can be chosen, for the board and variant it names.

| Part | What it holds |
|---|---|
| `core` | switches a person doesn't choose, each with the reason: always on, or with a choice (`follows`). The page names them in its box "What's always included" |
| `groups` | the page: groups, and in them the choices. A choice has the switches it stands for (`main`), smaller ones that go with it and can be left out alone (`parts`), the presets it is in, and `experimental` |
| `needs` | what a switch needs: all of the list, where a list inside it means any one of those |
| `instead` | a switch only for builds without the other one |
| `follows` | a core switch that is on only with choices: with all of those in its list. Choices only, never another core switch |
| `unruled` | needs that only make sense, with no rule in the build |
| `stacks`, `room` | see [Task stacks](#task-stacks) |

The first preset is the released firmware.

`tools/picker.py check` compares the table with the build: every switch of the variant is placed once; without any one
need, the build refuses; and what the table allows (each choice alone, each left out, the presets, random mixes) the build
takes. "Refuses" is a `$(error)` in `config/features.mk` or an `#error` in `core/config.h`: a feature that needs another
gets its rule there and in the table. Nothing is compiled for the radio, so it takes seconds. Run it after touching a
switch.

`tools/picker.py args <choice or SWITCH>...` and `preset <name>` print the arguments for `make`.

## Task stacks

A set of features can need a larger stack than the released one: the compiler joins functions differently, and the stack
check ([stack-check.md](stack-check.md)) counts calls through pointers it can't rule out. So a build is measured. When a
task has less than `stacks.free` bytes to spare, its stack is enlarged (`STACK_DEFS`, the defines in `stacks.tasks`), the
heap by as much (`stacks.heap`), and the firmware is built once more. A stack is never made smaller.

`tools/picker.py build <folder> <choices>` does all of it and says how full the firmware is. `room` holds the bytes a
build must leave free: `flash` (8 KB of program space) and `ram` (4 KB). A build with less than `flash_note` (16 KB, what a
release keeps) of program space left is allowed and says so. The editor's builder follows the same three numbers, names each
one that is short and by how much, and which features would free enough.

## Without make

The editor builds without `make`. `tools/picker_recipe.py` writes the commands down as rules: the files in link order, the
words of each command, the headers the build writes itself, and for each the choices it depends on. Nothing in it is written
by hand. The tool asks `make -n` about hundreds of sets, finds the rules, and compares the commands they give with `make`'s,
word for word, for those and for sets it hasn't seen. A Makefile change that the rules can't say stops it.

`sm00z/make-kit.py <label> <file>` packs the recipe, the table and the sources in one file for the editor's program, whose
`electron/builder/` follows it. Its stack check is a port of `tools/stack_check.py`: change both. The editor's
`tools/check_builder.mjs` builds random sets with both and compares the images byte for byte and the stacks' figures.

## Sizes

`tools/picker_sizes.py <folder> config/picker-sizes.json` builds a few hundred random sets (about 25 minutes on 32 cores)
and fits a size for each switch. The editor's bars add them up. A feature's size depends on what it is built with, so the
sum is off by `usual_error` for the middle one of the sets and `error` for the worst. A choice is refused only when it
wouldn't fit even with `error` in its favor. Run it again before a release and after adding a feature.

## Build codes and GitHub

The editor names a set in one line, the build code: the choices by `id`, and `-SWITCH` for a part left out. New features
never change what a code means. `sm00z/build-own.py "<code>" <label> <folder>` builds it, the same bytes as the editor from
the same commit. `.github/workflows/build-your-own.yml` runs that in a person's own copy of the repository, never in the
project's. It fetches the compiler, `csky-elf-linux-x64.tar.xz` of release v3.7.0, and checks it against the checksum in it.
`github` in `config/picker.json` is the repository's page: the editor links to it.

## Always included, with its system, or a choice

| Kind | What belongs there | Where |
|---|---|---|
| Always included | what makes the radio better whatever is listened to, at a reasonable size: scanning, FM tones, editing on the radio | `core` |
| With its system | what only makes one system complete or better: EQ with DMR, site memory with P25 trunking | `core` and `follows` |
| A choice | the systems and kinds of signals themselves, and large extras: Spanish, dual watch, recordings | `groups` |

**The maintainer decides, for every feature added or removed.** Ask once its size is measured, before the test build it goes
into. Before a release, compare the table with the last public release's, and ask about whatever wasn't asked. A switch that
isn't in the table fails `tools/picker.py check`, so none can be forgotten.

## Adding a feature

1. Its switch, as always ([build-config.md](../build-config.md)).
2. The maintainer's decision (above), a place in `config/picker.json`, and its needs. One always included goes into the page's
   box too (`builder.basics.*`).
3. Its name and texts in the editor (`sm00z/texts`, `builder.<choice>.*` and `builder.sw.<SWITCH>.*`).
4. `tools/picker.py check`, the kit made again, and `tools/check_builder.mjs`.

`tools/check_screens.py` preprocesses the UI for many sets and names every screen that can be opened and isn't in the build. Opening
one reads address 0.
