# switch.kernel

What the Switch's system calls do, on top of `pkg/host`. `start` prepares a loaded program and answers the `host.System` to run it with.

| File | Job |
|---|---|
| `system.blood` | Preparing a program, and the functions the host calls |
| `start.blood` | What the first thread does: offset 0 of the first module, or the SDK's start-up if a module exports `nnMain` |
| `calls.blood` | Which number does what, GetInfo, priorities and cores |
| `kernel.blood` | Threads, events, handles and thread-local regions |
| `waiting.blood` | Handles, locks, condition variables and address waits |
| `memory.blood`, `blocks.blood` | Memory calls, and the map of memory behind them |
| `ranges.blood` | Address ranges for SDKs too old to ask for them |
| `yields.blood` | When a yield becomes a short sleep |
| `clock_loops.blood` | When a read of the clock does, and how a thread that waits is told from one that works |
| `objects.blood` | Sessions, events and shared memory for the services that answer messages, and transfer memory |
| `results.blood` | Result codes |

System calls hold the host's lock while they use the records, and each blocked thread waits on a condition variable of its own.

Numbers, registers and results follow [switchbrew.org/wiki/SVC](https://switchbrew.org/wiki/SVC).

Working: `01`-`1E`, `25`-`27`, `29`, `2C`, `2D`, `34`, `35`, `45`. ConnectToNamedPort (`1F`) and SendSyncRequest (`21`) go to `systems/switch/services`, if a program was started with it. All others stop a strict run.

These differ from a Switch:

- **Scheduling.** A Switch runs one thread per core, strictly by priority. Here the machine decides who runs. A priority chooses which waiter wakes first, and becomes one of Linux's nice values, a larger or smaller share of the processor; core masks are only remembered. A program that relies on a lower thread not running can misbehave. GetCurrentProcessorNumber answers the thread's own core, not where it runs.
- **Priority inheritance** isn't there: a lock's owner doesn't inherit the priority of those waiting. With nice values even the least important thread runs, so such an owner is late, not stuck.
- **MapMemory and UnmapMemory copy.** The guest can't use the source while it is mapped, so it can't tell, but a large mapping costs time.
- **Guard pages smaller than 16 KB may not guard.** Where the machine's pages are 16 KB, one page gets every permission that any 4 KB block in it has. System calls still check each block.
- **Memory attributes** are remembered and reported, but change nothing. The one exception is attribute 4, set by `host.lend` for memory the GPU uses: system calls then refuse to unmap, protect or remap it.
- **GetInfo** types 9, 10, 19, 24 to 27 and 29 to 38 stop a strict run. The sizes of the address ranges are this host's own.
- **MapPhysicalMemory** works as switchbrew describes it. The program's NPDM must reserve memory for it; Hades' doesn't.
- **Shared memory is a copy.** The program picks any multiple of 4 KB for it, where a machine with larger pages can't show the same memory twice. A service's writes go to both. The program could write to its own, but nobody would see it.
- **Transfer memory** stays usable for the program, because no service here uses it.
- **Break** ends the run without waiting for a debugger.
- **SleepThread** treats 0, -1 and -2 alike. A thread that has only yielded for 2 ms, with the same values in x19 to x28, sleeps between 10 and 250 µs at each further yield: on a Switch it would give up its core, but here it would only heat one. The idea and the numbers are nxnative's.

For locks, condition variables and address waits the wiki lists only arguments. These rules are our own reading of what programs need, and no real program has confirmed them yet:

- Bit 30 of a lock word means that somebody waits. ArbitrateLock returns at once if the word isn't the owner plus that bit.
- WaitProcessWideKeyAtomic writes 1 to the key. SignalProcessWideKey writes 0 once nobody waits.
- A wait on a condition variable that times out returns without the lock.
- SignalToAddress type 2 adds 1 when nobody waits, subtracts 1 when it wakes everybody, subtracts 2 when it wakes everybody because the count isn't positive, and otherwise leaves the word alone.
