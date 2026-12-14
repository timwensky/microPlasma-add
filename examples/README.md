# microPlasma-add examples

One add-on per file, each a complete program with its own `main()`. The head
of every example is the documentation of its add-on: what it is, when to reach
for it instead of its neighbour, what the example shows and what to watch out
for, with the section of the user manual that explains the ideas behind it.
The program then checks what it shows with `expect()` lines that say in words
what holds at that point, and ends with `END ok`. All of them run in the C-SPY
simulator of IAR Embedded Workbench for Arm; none needs a board.

| No | File | Form | Headers | Shows |
|---|---|---|---|---|
| 01 | `01_smart_pointers.cpp` | plain | `mA_ptr`, `mA_smartbase`, `mA_allocator` | copying a `unique_ptr` transfers, a `shared_ptr` shares; the array form; converting to a base; messages of different types through one queue in `unique_ptr<void>` |
| 02 | `02_second_heap.cpp` | plain | `mA_heap` | a heap over a region of your own; what `available()` reports; `objalloc()` with destructors; a smart pointer that allocates from it; the deallocator that travels with the block |
| 03 | `03_list.cpp` | plain | `mA_list` | the two ways to add; searching and reordering without allocating; a task that waits for the next entry; several calls under one lock; the single-threaded variant |
| 04 | `04_set_and_map.cpp` | plain | `mA_set`, `mA_map` | linear containers: a lookup moves the entry it finds; an LRU cache; `Get()` and `Set()` against `operator[]`; a multimap |
| 05 | `05_stream_and_channel.cpp` | plain | `mA_stream`, `mA_channel` | a stream never blocks its writer; a channel between two tasks: reading with a timeout, messages, the end of a session |
| 06 | `06_serializer.cpp` | plain | `mA_serializer` | a type that describes itself by hand; storing it and getting it back; surviving your own updates; a record that ends early |
| 07 | `07_serializable.cpp` | plain | `mA_serializer` | the same data, the members declaring themselves stored; a member added later; the same bytes as by hand |
| 08 | `08_links.cpp` | class | `mA_dispatcher`, `mA_qlink`, `mA_mbxlink` | one value, four ways: callbacks in the own task, a queue named by a type, a pair for request and answer, the latest value only |
| 09 | `09_corenet.cpp` | class | `mA_corenet` | a bus: one send reaches the participants a mask selects |

The column *Form* says how an example writes its tasks: *plain* at file scope,
*class* as members of a class, made in its constructor - see "Two ways to write
a task" in the `examples/README.md` of the kernel.

Part VI of the kernel's user manual - `doc/microPlasma_UserManual.pdf` in the
repository [`microPlasma`](https://github.com/timwensky/microPlasma) - explains the ideas the library is built on: the
allocator as the organising idea, how the headers stack, the two locking
policies, and per add-on why it looks the way it does.

## Running them in the simulator

The frame that builds and runs the examples belongs to the kernel, in
`examples/sim/` of the repository `microPlasma`. With both repositories side by
side, from a Git Bash:

```bash
DEVICE=<folder of stm32l4xx.h> ADD=microPlasma-add bash microPlasma/examples/sim/run.sh          # all of them
DEVICE=<folder of stm32l4xx.h> ADD=microPlasma-add bash microPlasma/examples/sim/run.sh 01 06    # only these
```

`ADD` names the folder of this repository: `run.sh` then takes the examples
from `ADD/examples` instead of its own and puts `ADD` on the include path.
`DEVICE`, `IAR`, `OUT` and what the frame does in the simulator are described
in the `examples/README.md` of the kernel. Each example is built for a
Cortex-M4 with FPU (`-Ohs`, warnings as errors) with the template
configuration of the kernel; one line per example says `ok` and the simulated
cycles, or what went wrong.

On a board an example runs unchanged, with the startup code, the clock setup
and the vector table of the board in place of `examples/sim/`.
