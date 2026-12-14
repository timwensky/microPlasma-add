# microPlasma-add

**The `mA::` add-on library for the microPlasma kernel** — smart pointers,
containers, streams, channels and a serialiser, each allocating from a heap you
choose.

The kernel itself includes four standard headers and no containers, on purpose:
a kernel that pulls in `<vector>` has decided how your application allocates
before you have. `mA::` is where that line is crossed, under your control. It
is the place where the standard library is allowed in, and where it is made to
allocate from a microPlasma heap rather than from the C runtime.

Version 2.0.0 · MIT licence · described in Part VI of the kernel's user manual

---

## Requirements

The microPlasma kernel, from its own repository
[`microPlasma`](https://github.com/timwensky/microPlasma). Every header here
includes `microPlasma.hpp`; nothing in the kernel includes anything from here.
Build it the way the kernel is built — the same compiler switches and the same
`microPlasma_cfg.hpp`.

## Opt-in, per header

`microPlasma.hpp` includes nothing from `mA::`. You include `mA_list.hpp` if
you want a list, and nothing else arrives with it. Each header pulls in
`microPlasma.hpp` and whichever siblings it needs, so the include you write is
the whole decision.

The headers are not independent of each other, though. What one of them brings
along:

| Header | What it is | Brings along |
|---|---|---|
| `mA_allocator.hpp` | the allocator policy the library is organised around | — |
| `mA_smartbase.hpp` | the reference count of the smart objects | — |
| `mA_heap.hpp` | a second, managed heap with malloc/free/realloc/calloc | — |
| `mA_dispatcher.hpp` | one producer, N callbacks, synchronous: subscribers run on the publisher's task | — |
| `mA_qlink.hpp` | one shared `mP::queue` named by a type, or a crosswise pair for two endpoints | — |
| `mA_mbxlink.hpp` | the same on `mP::mailbox`: one slot, `Send()` waits while it is taken, `Overwrite()` replaces what is there | — |
| `mA_ptr.hpp` | `unique_ptr`, `shared_ptr`, the array form and the `<void>` carriers | allocator, smartbase |
| `mA_stream.hpp` | a stream of items in chunks, safe between tasks | allocator, ptr |
| `mA_channel.hpp` | a channel between tasks, with message framing | allocator, ptr |
| `mA_corenet.hpp` | a bus: one send reaches a selected set of participants | ptr |
| `mA_serializer.hpp` | describing a type, storing an object and getting it back: by `serialize()` written by hand, or by members that declare themselves stored | ptr, stream |
| `mA_list.hpp` | a list that can serialise itself | serializer |
| `mA_set.hpp` | a set | list |
| `mA_map.hpp` | `map` and `multimap` | list |

## Getting started

**1. Set up the kernel first,** as its README describes.

**2. Add this repository's folder to the include path,** next to the kernel's.
The headers include each other without a path.

**3. Include what you need:**

```cpp
#include "mA_ptr.hpp"

mA::shared_ptr<sample_t>   last;           // allocates from the global operators
```

**The allocator must return `nullptr` and must never throw.** The kernel and
this library run without exceptions; most calls that allocate report a failure
instead, and the contract of each function in its header says whether it does.

## Documentation

Part VI of the kernel's user manual — `doc/microPlasma_UserManual.pdf` in the
[`microPlasma`](https://github.com/timwensky/microPlasma) repository — covers this library: the allocator as the
organising idea, how the headers stack, the two locking policies, the smart
pointers, the containers, streams and channels, serialisation, a second heap
and wiring tasks together. The headers themselves carry the per-function
detail.

Every add-on has a complete program in [`examples/`](examples/README.md). Its
head describes the add-on — what it is, when to use it, what to watch out
for — and the program checks what it shows, in the C-SPY simulator, with the
frame of the kernel's examples.

## Status

Published as-is, from a codebase in production use. There is no roadmap and no
free support commitment. Issues are welcome but may go unanswered. Pull
requests are read as proposals: a change that is taken comes with the next
release.

**Commercial support and integration** are available from WyEASE, Tim Wensky —
[tim.wensky@wy-ease.com](mailto:tim.wensky@wy-ease.com).

## Licence

MIT — see [LICENSE](LICENSE). Copyright (c) 2026 Tim Wensky.
