# host

Loads a pack and runs it on arm64, for any system. `host.run` answers what the program's first thread returned.

## How a run ends

| End | Exit status | Last line |
|---|---|---|
| The first thread returns | The caller decides; `bogo run` uses the result, at most 255 | `result: returned N` |
| Every thread has ended | As if the first returned 0 | `result: returned 0` |
| The program ends itself | 0 | `result: exited` |
| Unknown system call or import, a deliberate stop, or a limit of the host | 70 | `result: stopped: ...` |
| Crash | 71 | `result: crashed: ...` |

Only one program can run in a process: other guest threads may still be running at the end, and nothing can stop them safely.

Strict mode is the default. With `Options.incomplete` a pack loads although nobody provides some symbols, which are listed, and the run stops when one is called. A symbol nobody provides then stops the pack from loading, and an unknown system call stops the run. In lenient mode both return what the system chose (`System.refusal`) and log a warning.

## Threads

Every guest thread, the first included, is a host thread. Guest code runs on the guest's stack; everything else runs on the host thread's own 1 MB, because graphics drivers compile shaders there. Signals have a third stack.

A system may give each thread a nice value with `set_nice`, before it starts or later. Where Linux refuses, as it does on a desktop for a value below 0, the thread keeps what it had.

## Systems

`load` puts a pack in memory, a package under `systems/` prepares its first thread, and `run` starts it:

```
let p = host.load(dir, options)?
let returned = host.run(p, the_system.start(p)?)?
```

`host.System` is everything the host asks of a system: five C functions, the address of its records, and what an unknown call returns. `enter` is what the gate calls; it hands everything to `host.dispatch`, along with what to do for a system call, what the counter shows, and what to do before an imported function runs. `allows` says whether the program may use some memory, `lend` keeps some in place for good, and `share` lets the program use memory of the host's, such as what a driver mapped. `signal` signals one of the program's events by its handle, from any thread. `ended` notes that a thread has ended.

In return, `start` gives each part of the modules its permission, and calls `prepare_thread` for thread 0. For later threads the system also calls `launch`. One lock, `Host.lock`, guards the system's records and the host's.

## Host functions

A host function is a `@c_fn` that takes the guest's registers, the address of its `Guest`, and the `data` it was listed with in `Options.functions`. `call_guest` calls back into the program. `functions.blood` has examples.

- Check every pointer with `can_read` or `can_write`, and use wrapping arithmetic: a Blood trap ends the process without a report.
- A pointer checked once may be unmapped later. Copy what it points to at once, or `lend` the memory.
- A callback may end the thread, and then `call_guest` doesn't return. Hold nothing that needs releasing.
- `overrides` puts the function in place of a module's own, also for calls inside that module: the loader writes a branch at its first instruction. If the module has another name for the same code that isn't replaced too, only calls between modules change, and a line in the log says so.
- `redirects` puts it in place of a module's own only for calls from other modules. The function doesn't change, and the host can call it at its address in `Program.exports`.
- `own_links` does the same for calls that a module makes to its own function through its import table, as libraries often do for what they export. Direct calls can't be seen this way. The two can be combined.
- `by_address` lets the program ask for the function by name. `address_of` answers code it can call.

## Time and pausing

`Options.clock` holds the program's time, which can stand still. `pause` stops it and each guest thread at its next call to the host; `resume` goes on from the same moment, so waits don't run out while the program is paused. A thread that never calls the host runs on.

## Files

`rom:/` can only be read. `save:/` can be read, or written from empty. Names are opened one folder at a time without following links, so nothing outside the two folders can be reached. `folders.blood` has these operations for other packages (`Root`).

## Hints about speed

In an app, `picture_done` tells Android how long the program's busiest thread worked for each picture, through `APerformanceHint`. The goal is the rate that the program asks for, which whoever shows the picture passes on. It measures processor time, which leaves out waiting. A device without these hints is noted in the log.

`cores` says which processors a thread may use and which of them aren't the fastest, and `stay_on` keeps the calling thread on some of them, for work that would make a phone's fastest one hot.

## The report

`Options.report` is a file that says how a run went, to be passed on: `bogo run --report FILE`, and always in the app. It has every line of the host's log, plus:

- each module's name and build ID
- functions that nobody provides, by readable name, and those that are only stand-ins, once each when they are first called
- files and folders that the program asked for and that aren't there, by name
- every five seconds: the frames' times, memory, and how many pipelines were made in how long
- when there has been no picture for ten seconds, and when the run stops or crashes: the last calls of each thread
- when the run stops or crashes: which objects that only one thread may use at a time each thread used last, and when, such as NVN's command buffers. A crash because two threads shared one shows here (threads that ended before the crash keep their marks, labeled `(ended)`, until another thread takes their slot)
- every five seconds, with `write_watch`: what it did for each picture on average, which is how many writes faulted and how long that took, how many pages were made read-only, how long looking took, and how much memory was clean or had to be compared. Linux's own part of a fault isn't in these times. "On pages nobody wrote" is what smaller ranges would have saved. "Hot" pages are written so often that they are just compared. "Ranges not watched" counts rejected loans since startup, not per picture: an overlap, no memory for page states or all 32768 slots in use. A look crosses neighbouring loans but never a gap
- when the run stops or crashes, with `write_watch`: how much memory was found unchanged without comparing it, or with `"check"` how much of that was compared after all, and how often it had changed
- when the program crashes, behind the result: where each of its threads was

Lines are written at once, with the time in UTC, so a killed run leaves a report too. Nothing the program prints goes in, nor anything that is in its files. Registers do, in a crash. It stops growing at 4 MB.

Remembering a call costs a few loads and stores in the thread's own memory; calls that only read the clock aren't remembered.

## How a run that stops explains itself

A stop and a crash list the calls that led there, each with the nearest exported name.

After a crash the report also says for each thread where it was, up to eight of the calls that led there (the closest six and the last two, which tell what the thread is for), and what it waited for in the system. The name is the one bogo gives the thread, because the program's own names are its text.

- The thread that crashed asks all others at once with a signal, `SIGURG`. They stand still while it reads their stacks, which are copied by Linux, so that a wrong pointer is an error and not a crash. Until they go on it neither locks nor allocates, because any of them may hold any lock.
- What isn't certain is left out or says so. `perhaps called by` is x30, which may also be where a function returned that this one had called. A stack that took longer to read than the thread stood still isn't shown, nor the last call to the host once it is over. A thread that doesn't answer within 500 ms is named as such.
- What the threads wait for comes last, because the system is asked for it after they went on, so it may have changed. A thread that has ended since is left out.
- The rest of the report never depends on this. If asking crashes, the report starts again and says nothing about them, and every wait there has a limit. The threads' lines come after the result, and what goes wrong with them only ends the process, with the same status.
- Without a report nobody is asked. With one, a start reserves memory for the answers and the handler, and goes on without if it can't.
- From the crash on, the program can't end the run in another way: a thread that tries to waits for the end of the process (`give_way`).
