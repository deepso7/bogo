// The threads of a stand-in for the Switch's SDK. Before this, define THREADS, which counts those that run, and
// STRANGERS, which counts what must not happen.
#pragma once
#include "locks.h"

struct thread { u32 handle; void (*entry)(void *); void *argument; u64 place, stack, size; };
SDK(u32, create_thread, "_ZN2nn2os12CreateThreadEPNS0_10ThreadTypeEPFvPvES3_S3_mi", struct thread *, void (*)(void *), void *, void *, u64, s32);
SDK(void, start_thread, "_ZN2nn2os11StartThreadEPNS0_10ThreadTypeE", struct thread *);
SDK(void, wait_thread, "_ZN2nn2os10WaitThreadEPNS0_10ThreadTypeE", struct thread *);
SDK(void, destroy_thread, "_ZN2nn2os13DestroyThreadEPNS0_10ThreadTypeE", struct thread *);
SDK(void, new_mutex, "_ZN2nn2os15InitializeMutexEPNS0_9MutexTypeEbi", u32 *, int, int);
SDK(void, lock_mutex, "_ZN2nn2os9LockMutexEPNS0_9MutexTypeE", u32 *);
SDK(void, unlock_mutex, "_ZN2nn2os11UnlockMutexEPNS0_9MutexTypeE", u32 *);

static u32 self(void) {
    u8 *region;
    __asm__("mrs %0, tpidrro_el0" : "=r"(region));
    return *(u32 *)(region + 0x110);
}

static void run(void *thread) {
    struct thread *t = thread;
    add_to(THREADS, 1);
    t->entry(t->argument);
    add_to(THREADS, (u32)-1);
}

u32 create_thread(struct thread *t, void (*entry)(void *), void *argument, void *stack, u64 size, s32 priority) {
    if (((u64)stack | size) & 0xfff || priority < 0 || priority > 31) return 0x1234;
    // The real one shows the stack a second time, which not all memory allows.
    static u64 place, region;
    if (region == 0) call_info(&region, 14, CURRENT_PROCESS, 0), place = region + 0x1000000;
    u32 result = call_map_memory(place, (u64)stack, size, 0);
    if (result != 0) return result;
    t->entry = entry, t->argument = argument, t->place = place, t->stack = (u64)stack, t->size = size;
    result = call_create_thread(&t->handle, run, t, (void *)(place + size), 28 + priority, -2);
    place += size + 0x10000;
    return result;
}
void start_thread(struct thread *t) { call_start_thread(t->handle, 0, 0, 0); }
void wait_thread(struct thread *t) { u32 index; call_wait(&index, &t->handle, 1, -1); }
void destroy_thread(struct thread *t) {
    if (call_unmap_memory(t->place, t->stack, t->size, 0) != 0) add_to(STRANGERS, 1);
    call_close(t->handle, 0, 0, 0), t->handle = 0;
}

void new_mutex(u32 *mutex, int recursive, int level) { (void)recursive, (void)level, *mutex = 0; }
void lock_mutex(u32 *mutex) { lock(mutex, self()); }
void unlock_mutex(u32 *mutex) { unlock(mutex, self()); }
