# host

Loads a pack and runs it on arm64. `host.run(dir, options)` answers what the program's first thread returned. It is the only package that touches raw memory.

## How a run ends

| End | Exit status | Last line |
|---|---|---|
| The first thread returns | The caller decides; `bogo run` uses the result, at most 255 | `result: returned N` |
| Every thread has ended | As if the first returned 0 | `result: returned 0` |
| ExitProcess | 0 | `result: exited` |
| Unknown system call or import, Break, or a limit of the host | 70 | `result: stopped: ...` |
| Crash | 71 | `result: crashed: ...` |

Only one program can run in a process: other guest threads may still be running at the end, and nothing can stop them safely.

Strict mode is the default. A symbol nobody provides then stops the pack from loading, and an unknown system call stops the run. In lenient mode both answer `0xF801` and log a warning.

## Threads

Every guest thread, the first included, is a host thread. Guest code runs on the guest's stack; everything else runs on the host thread's own 512 KB. Signals have a third stack. One lock guards the kernel's records (`Kernel`). System calls hold it, and blocked threads wait on a condition variable each.

## System calls

Numbers, registers and results follow [switchbrew.org/wiki/SVC](https://switchbrew.org/wiki/SVC).

Working: `01`-`12`, `16`-`1E`, `25`-`27`, `29`, `34`, `35`, `45`. All others stop a strict run.

These differ from a Switch:

- **Scheduling.** A Switch runs one thread per core, strictly by priority. Here the machine decides who runs. Priorities only choose which waiter wakes first, and core masks are only remembered. A program that relies on a lower thread not running can misbehave. GetCurrentProcessorNumber answers the thread's own core, not where it runs.
- **Priority inheritance** isn't there: a lock's owner doesn't inherit the priority of those waiting.
- **MapMemory and UnmapMemory copy.** The guest can't use the source while it is mapped, so it can't tell, but a large mapping costs time.
- **Guard pages smaller than 16 KB may not guard.** Where the machine's pages are 16 KB, one page gets every permission that any 4 KB block in it has. System calls still check each block.
- **Memory attributes** are remembered and reported, but change nothing.
- **GetInfo** types 9, 10, 19 and 24 to 38 stop a strict run. The sizes of the address ranges are this host's own.
- **Break** ends the run without waiting for a debugger.
- **SleepThread** treats 0, -1 and -2 alike.

For locks, condition variables and address waits the wiki lists only arguments. These rules are our own reading of what programs need, and no real program has confirmed them yet:

- Bit 30 of a lock word means that somebody waits. ArbitrateLock returns at once if the word isn't the owner plus that bit.
- WaitProcessWideKeyAtomic writes 1 to the key. SignalProcessWideKey writes 0 once nobody waits.
- A wait on a condition variable that times out returns without the lock.
- SignalToAddress type 2 adds 1 when nobody waits, subtracts 1 when it wakes everybody, subtracts 2 when it wakes everybody because the count isn't positive, and otherwise leaves the word alone.

## Host functions

A host function is a `@c_fn` that takes the guest's registers and the address of its `Guest`. Pass it in `Options.functions` with its name. `call_guest` calls back into the program. `functions.blood` has examples.

- Check every pointer with `can_read` or `can_write`, and use wrapping arithmetic: a Blood trap ends the process without a report.
- A callback may end the thread, and then `call_guest` doesn't return. Hold nothing that needs releasing.
- `overrides` works only on calls between modules. A call inside one module doesn't pass through an import.

## Time and pausing

`Options.clock` holds the program's time, which can stand still. `pause` stops it and each guest thread at its next call to the host; `resume` goes on from the same moment, so waits don't run out while the program is paused. A thread that never calls the host runs on.

## Files

`rom:/` can only be read. `save:/` can be read, or written from empty. Names are opened one folder at a time without following links, so nothing outside the two folders can be reached.
