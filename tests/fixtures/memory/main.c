// The heap, memory permissions, mappings and queries. Returns 0, or the number of the first test
// that failed.
#define MEMORY_FUNCTIONS
#include "calls.h"
#include "shared.h"

void sdk_make_allocator(u64 *object, u64 from, u64 to, u64 guard);

#define PAGE 0x1000ul
#define UNIT 0x200000ul
enum { FREE = 0, CODE = 3, CODE_DATA = 4, NORMAL = 5, STACK = 11, THREAD_LOCAL = 12, INACCESSIBLE = 16 };
enum { NONE = 0, R = 1, RW = 3, RX = 5 };

static const u32 constant = 7;
static u8 data[4 * 4096] __attribute__((aligned(4096)));
static u8 thread_stack[3 * 4096] __attribute__((aligned(4096)));

static int is_zero(const volatile u64 *at, u64 size) {
    for (u64 i = 0; i < size / 8; i += 64) if (at[i] != 0) return 0;
    return 1;
}

static int heap(void) {
    u64 at, again;
    struct memory_info m;
    CHECK(call_set_heap(UNIT + PAGE, &at) == INVALID_SIZE);
    CHECK(call_set_heap(0x100200000, &at) == INVALID_SIZE);
    CHECK(call_set_heap(0x100000000, &at) == LIMIT_REACHED);
    CHECK(call_set_heap(2 * UNIT, &at) == 0 && at != 0 && at % UNIT % PAGE == 0);
    volatile u64 *words = (u64 *)at;
    CHECK(is_zero(words, 2 * UNIT));
    words[0] = 11, words[2 * UNIT / 8 - 1] = 22;
    CHECK(call_set_heap(5 * UNIT, &again) == 0 && again == at);
    CHECK(words[0] == 11 && words[2 * UNIT / 8 - 1] == 22 && is_zero(words + 2 * UNIT / 8, 3 * UNIT));
    CHECK(call_query(&m, at + 3 * UNIT + 5) == 0);
    CHECK(m.address == at && m.size == 5 * UNIT && m.type == NORMAL && m.permission == RW && m.attribute == 0);
    CHECK(call_set_heap(UNIT, &again) == 0 && again == at && words[0] == 11);
    CHECK(call_query(&m, at + UNIT) == 0 && m.address == at + UNIT && m.type == FREE && m.permission == NONE);
    // What the heap gave up comes back empty.
    CHECK(call_set_heap(2 * UNIT, &again) == 0 && words[0] == 11 && is_zero(words + UNIT / 8, UNIT));
    CHECK(words[2 * UNIT / 8 - 1] == 0);
    return 1;
}

static int query_is(u64 address, u32 type, u32 permission) {
    struct memory_info m;
    return call_query(&m, address) == 0 && address >= m.address && address - m.address < m.size && m.type == type && m.permission == permission;
}

static int queries(void) {
    struct memory_info m;
    u64 local, stack = (u64)&m;
    __asm__ volatile("mrs %0, tpidrro_el0" : "=r"(local));
    CHECK(query_is((u64)queries, CODE, RX));
    CHECK(query_is((u64)&constant, CODE, R));
    CHECK(query_is((u64)data, CODE_DATA, RW));
    CHECK(query_is(stack, STACK, RW));
    CHECK(query_is(local, THREAD_LOCAL, RW));
    CHECK(query_is(0, FREE, NONE));
    CHECK(call_query((struct memory_info *)&constant, 0) == INVALID_POINTER);
    CHECK(call_query(0, 0) == INVALID_POINTER);
    CHECK(call_query((struct memory_info *)-16, 0) == INVALID_POINTER);
    // Every address belongs to one block, and neighbours differ.
    u64 at = 0;
    u32 count = 0, last = 99, last_permission = 99;
    for (;; count++) {
        CHECK(call_query(&m, at) == 0 && m.address == at && m.size != 0);
        if (m.type == INACCESSIBLE) break;
        CHECK(m.type != last || m.permission != last_permission || m.type != FREE);
        last = m.type, last_permission = m.permission;
        at += m.size;
    }
    CHECK(m.address + m.size == 0 && count > 10 && count < 200);
    return 1;
}

static int permissions(void) {
    struct memory_info m;
    u64 page = (u64)data + PAGE;
    CHECK(call_set_permission(page, PAGE, R, 0) == 0);
    CHECK(query_is(page, CODE_DATA, R) && query_is(page - 1, CODE_DATA, RW) && query_is(page + PAGE, CODE_DATA, RW));
    CHECK(((volatile u8 *)page)[5] == 0);
    CHECK(call_query((struct memory_info *)page, 0) == INVALID_POINTER);
    CHECK(call_set_permission(page, PAGE, NONE, 0) == 0 && query_is(page, CODE_DATA, NONE));
    CHECK(call_print(page, 4, 0, 0) == INVALID_POINTER);
    CHECK(call_set_permission(page, PAGE, RW, 0) == 0);
    ((volatile u8 *)page)[5] = 1;
    // One block again.
    CHECK(call_query(&m, page) == 0 && m.address < page && m.address + m.size > page + PAGE);
    CHECK(call_set_permission(page, PAGE, RX, 0) == INVALID_NEW_PERMISSION);
    CHECK(call_set_permission(page, PAGE, 2, 0) == INVALID_NEW_PERMISSION);
    CHECK(call_set_permission(page + 8, PAGE, R, 0) == INVALID_ADDRESS);
    CHECK(call_set_permission(page, 0, R, 0) == INVALID_SIZE);
    CHECK(call_set_permission(page, 100, R, 0) == INVALID_SIZE);
    CHECK(call_set_permission((u64)queries & -PAGE, PAGE, RW, 0) == INVALID_CURRENT_MEMORY);
    CHECK(call_set_permission(0, PAGE, RW, 0) == INVALID_CURRENT_MEMORY);
    CHECK(call_set_permission(page, -PAGE, RW, 0) == INVALID_CURRENT_MEMORY);
    return 1;
}

static int attributes(void) {
    struct memory_info m;
    u64 at;
    CHECK(call_set_heap(2 * UNIT, &at) == 0);
    CHECK(call_set_attribute(at, PAGE, 8, 8) == 0);
    CHECK(call_query(&m, at) == 0 && m.size == PAGE && m.attribute == 8 && m.permission == RW);
    ((volatile u8 *)at)[0] = 1;
    // Uncached memory can't change its permission.
    CHECK(call_set_permission(at, PAGE, R, 0) == INVALID_CURRENT_MEMORY);
    CHECK(call_set_attribute(at, PAGE, 8, 0) == 0);
    CHECK(call_query(&m, at) == 0 && m.size == 2 * UNIT && m.attribute == 0);
    CHECK(call_set_attribute(at, PAGE, 1, 1) == INVALID_COMBINATION);
    CHECK(call_set_attribute(at, PAGE, 0, 8) == INVALID_COMBINATION);
    CHECK(call_set_attribute((u64)queries & -PAGE, PAGE, 8, 8) == INVALID_CURRENT_MEMORY);
    return 1;
}

static volatile u64 seen_on_stack;

static void uses_stack(void *argument) {
    volatile u64 local = (u64)argument;
    seen_on_stack = (u64)&local;
    call_sleep(0, 0, 0, 0);
    if (local != 99) seen_on_stack = 0;
}

// What the SDK does for each thread: shows its stack somewhere with free pages around it.
static int mappings(void) {
    u64 from, size, at, source = (u64)thread_stack;
    struct memory_info m;
    CHECK(call_info(&from, 14, CURRENT_PROCESS, 0) == 0 && call_info(&size, 15, CURRENT_PROCESS, 0) == 0);
    // Not on a 16 KB boundary, so the machine's own pages can't do it.
    at = from + size / 2 + PAGE;
    thread_stack[0] = 1, thread_stack[PAGE] = 2, thread_stack[2 * PAGE] = 3;
    CHECK(call_map_memory(source, source, PAGE, 0) == INVALID_MEMORY_REGION);
    CHECK(call_map_memory(at + 4, source, PAGE, 0) == INVALID_ADDRESS);
    CHECK(call_map_memory(at, source, 0, 0) == INVALID_SIZE);
    CHECK(call_map_memory(at, (u64)queries & -PAGE, PAGE, 0) == INVALID_CURRENT_MEMORY);
    CHECK(call_map_memory(at, source, sizeof thread_stack, 0) == 0);
    CHECK(((volatile u8 *)at)[0] == 1 && ((volatile u8 *)at)[PAGE] == 2 && ((volatile u8 *)at)[2 * PAGE] == 3);
    CHECK(call_query(&m, at) == 0 && m.address == at && m.size == sizeof thread_stack && m.type == STACK && m.permission == RW);
    CHECK(call_query(&m, source) == 0 && m.address == source && m.size == sizeof thread_stack && m.permission == NONE && m.attribute == 1);
    CHECK(query_is(at - 1, FREE, NONE) && query_is(at + sizeof thread_stack, FREE, NONE));
    CHECK(call_map_memory(at, source, PAGE, 0) == INVALID_CURRENT_MEMORY);

    u32 thread, index;
    CHECK(call_create_thread(&thread, uses_stack, (void *)99, (void *)(at + sizeof thread_stack), 44, 0) == 0);
    CHECK(call_start_thread(thread, 0, 0, 0) == 0 && call_wait(&index, &thread, 1, -1) == 0 && call_close(thread, 0, 0, 0) == 0);
    CHECK(seen_on_stack > at && seen_on_stack < at + sizeof thread_stack);

    ((volatile u8 *)at)[0] = 4, ((volatile u8 *)at)[PAGE] = 5;
    CHECK(call_unmap_memory(at, source + PAGE, PAGE, 0) == INVALID_CURRENT_MEMORY);
    // The middle page first, then the rest.
    CHECK(call_unmap_memory(at + PAGE, source + PAGE, PAGE, 0) == 0 && ((volatile u8 *)thread_stack)[PAGE] == 5);
    CHECK(query_is(at + PAGE, FREE, NONE) && query_is(at + 2 * PAGE, STACK, RW));
    CHECK(call_unmap_memory(at, source, sizeof thread_stack, 0) == INVALID_CURRENT_MEMORY);
    CHECK(call_unmap_memory(at + 2 * PAGE, source + 2 * PAGE, PAGE, 0) == 0 && call_unmap_memory(at, source, PAGE, 0) == 0);
    CHECK(((volatile u8 *)thread_stack)[0] == 4 && ((volatile u8 *)thread_stack)[2 * PAGE] == 3 && query_is(source, CODE_DATA, RW));
    CHECK(query_is(at, FREE, NONE));
    return 1;
}

// An SDK too old to ask for its address ranges makes its allocators for fixed ones.
static int old_ranges(void) {
    u64 stacks, stacks_size, range[3];
    CHECK(call_info(&stacks, 14, CURRENT_PROCESS, 0) == 0 && call_info(&stacks_size, 15, CURRENT_PROCESS, 0) == 0);
    sdk_make_allocator(range, 0x8000000, 0x80000000, 0x4000);
    CHECK(range[0] == stacks && range[1] == stacks + stacks_size && range[2] == 0x4000);
    sdk_make_allocator(range, 0x8000000, 0x1000000000, 0x4000);
    CHECK(range[0] == stacks && range[1] == stacks + stacks_size && range[2] == 0x4000);
    // One that did ask keeps what it was told, or a part of that.
    sdk_make_allocator(range, stacks + UNIT, stacks + 2 * UNIT, PAGE);
    CHECK(range[0] == stacks + UNIT && range[1] == stacks + 2 * UNIT && range[2] == PAGE);
    return 1;
}

// Shared memory goes where the allocator of an old SDK says, and where a newer one finds a place itself: in
// all that programs may use, but not in the ranges for aliases and for the heap.
static int shared_memory(void) {
    u64 range[3], alias, alias_size, heap, heap_size, all, all_size, size = 0x40000;
    // Only some of the programs that run packs have the system's services.
    if (bogo_host_argument() == 0) return 1;
    u32 handle = shared_handle();
    CHECK(handle != 0);
    sdk_make_allocator(range, 0x8000000, 0x1000000000, 0x4000);
    CHECK(maps_shared(handle, range[0] + (range[1] - range[0]) / 2, size) && maps_shared(handle, range[1] - size, size));
    CHECK(call_info(&alias, 2, CURRENT_PROCESS, 0) == 0 && call_info(&alias_size, 3, CURRENT_PROCESS, 0) == 0);
    CHECK(call_info(&heap, 4, CURRENT_PROCESS, 0) == 0 && call_info(&heap_size, 5, CURRENT_PROCESS, 0) == 0);
    CHECK(call_info(&all, 12, CURRENT_PROCESS, 0) == 0 && call_info(&all_size, 13, CURRENT_PROCESS, 0) == 0);
    int places = 0;
    for (u64 at = all + 0x10000000; at + size <= all + all_size; at += 0x10000000) {
        if (at + size > alias && at < alias + alias_size) continue;
        if (at + size > heap && at < heap + heap_size) continue;
        if (!query_is(at, FREE, NONE)) continue;
        CHECK(maps_shared(handle, at, size));
        places++;
    }
    CHECK(places > 0);
    CHECK(call_map_shared(handle, alias + UNIT, size, R) == INVALID_MEMORY_REGION);
    CHECK(call_map_shared(handle, heap + heap_size - UNIT, size, R) == INVALID_MEMORY_REGION);
    return call_close(handle, 0, 0, 0) == 0;
}

static int heap_in_use(void) {
    u64 at, from, size;
    CHECK(call_set_heap(2 * UNIT, &at) == 0 && call_info(&from, 14, CURRENT_PROCESS, 0) == 0);
    from += 0x20000000, size = 2 * PAGE;
    CHECK(call_map_memory(from, at + UNIT, size, 0) == 0);
    // Part of what would go is shown elsewhere.
    CHECK(call_set_heap(UNIT, &at) == INVALID_CURRENT_MEMORY);
    CHECK(call_unmap_memory(from, at + UNIT, size, 0) == 0);
    CHECK(call_set_heap(0, &at) == 0);
    return 1;
}

static int physical(void) {
    struct memory_info m;
    u64 alias, size, before, after;
    CHECK(call_info(&alias, 2, CURRENT_PROCESS, 0) == 0 && call_info(&size, 3, CURRENT_PROCESS, 0) == 0);
    CHECK(call_info(&before, 16, CURRENT_PROCESS, 0) == 0 && before != 0);
    CHECK(call_info(&before, 7, CURRENT_PROCESS, 0) == 0);
    // Past the first gigabyte, and not on a 16 KB boundary.
    u64 at = alias + 0x60001000;
    CHECK(call_map_physical(at, 5 * PAGE, 0, 0) == 0);
    CHECK(call_query(&m, at + PAGE) == 0 && m.address == at && m.size == 5 * PAGE && m.type == NORMAL && m.permission == RW);
    CHECK(is_zero((u64 *)at, 5 * PAGE));
    ((volatile u8 *)at)[0] = 1, ((volatile u8 *)at)[4 * PAGE] = 2;
    CHECK(call_info(&after, 7, CURRENT_PROCESS, 0) == 0 && after == before + 5 * PAGE);
    // What is there already stays, and counts once.
    CHECK(call_map_physical(at - PAGE, 8 * PAGE, 0, 0) == 0 && ((volatile u8 *)at)[0] == 1 && ((volatile u8 *)at)[4 * PAGE] == 2);
    CHECK(call_info(&after, 7, CURRENT_PROCESS, 0) == 0 && after == before + 8 * PAGE);
    CHECK(call_unmap_physical(at, 2 * PAGE, 0, 0) == 0 && query_is(at, FREE, NONE) && ((volatile u8 *)at)[4 * PAGE] == 2);
    CHECK(call_unmap_physical(at - PAGE, 8 * PAGE, 0, 0) == 0 && call_info(&after, 7, CURRENT_PROCESS, 0) == 0 && after == before);
    CHECK(call_map_physical(at + 8, PAGE, 0, 0) == INVALID_ADDRESS && call_map_physical(at, 8, 0, 0) == INVALID_SIZE);
    CHECK(call_map_physical(at, 0, 0, 0) == INVALID_SIZE && call_map_physical(at, size & -0x100000, 0, 0) == INVALID_MEMORY_REGION);
    CHECK(call_map_physical((u64)data, PAGE, 0, 0) == INVALID_MEMORY_REGION && call_unmap_physical(alias - PAGE, PAGE, 0, 0) == INVALID_MEMORY_REGION);
    CHECK(call_map_physical(alias, size, 0, 0) == LIMIT_REACHED && query_is(alias, FREE, NONE));
    return 1;
}

static int information(void) {
    u64 value, before, after, at;
    CHECK(call_info(&value, 4, CURRENT_PROCESS, 0) == 0 && call_set_heap(UNIT, &at) == 0 && at == value);
    CHECK(call_info(&before, 7, CURRENT_PROCESS, 0) == 0 && call_set_heap(3 * UNIT, &at) == 0);
    CHECK(call_info(&after, 7, CURRENT_PROCESS, 0) == 0 && after == before + 2 * UNIT);
    CHECK(call_info(&value, 6, CURRENT_PROCESS, 0) == 0 && value > after);
    CHECK(call_info(&value, 18, CURRENT_PROCESS, 0) == 0 && value == 0x0100b06000001000);
    CHECK(call_info(&value, 0, CURRENT_PROCESS, 0) == 0 && value == 0xf);
    CHECK(call_info(&before, 11, 0, 0) == 0 && call_info(&after, 11, 0, 0) == 0 && before != after);
    CHECK(call_info(&value, 11, 0, 4) == INVALID_COMBINATION);
    CHECK(call_info(&value, 6, 0, 0) == INVALID_HANDLE);
    CHECK(call_info(&value, 6, CURRENT_PROCESS, 1) == INVALID_COMBINATION);
    CHECK(call_info(&value, 1000, CURRENT_PROCESS, 0) == INVALID_ENUM);
    return 1;
}

static int bad_pointers(void) {
    static const u64 addresses[] = {0, 8, 0x1000, 0x7fffffffffff, 1ul << 48, 1ul << 63, -1ul, -8ul};
    u32 index;
    for (u32 i = 0; i < sizeof addresses / sizeof *addresses; i++) {
        volatile u64 at = addresses[i];
        CHECK(call_print(at, 16, 0, 0) == INVALID_POINTER);
        CHECK(call_print((u64)data, at | 0x100000, 0, 0) == INVALID_POINTER);
        CHECK(call_wait(&index, (u32 *)(at & -4ul), 2, 0) == INVALID_POINTER);
        CHECK(call_unlock(at & -4ul, 0, 0, 0) == INVALID_CURRENT_MEMORY);
        CHECK(call_wait_address(at & -4ul, 2, 0, 0) == INVALID_CURRENT_MEMORY);
        CHECK(call_signal_address(at & -4ul, 0, 0, 0) == INVALID_CURRENT_MEMORY);
        CHECK(call_set_permission(at & -PAGE, PAGE, RW, 0) == INVALID_CURRENT_MEMORY);
        CHECK(call_map_memory(at & -PAGE, at & -PAGE, PAGE, 0) != 0);
        CHECK(bogo_host_print((const char *)at, 1) == -1ul);
        call_signal_key(at, 0, 0, 0);
    }
    return 1;
}

HIDDEN int fixture_entry(void) {
    static int (*volatile const tests[])(void) = {heap, queries, permissions, attributes, mappings, old_ranges, shared_memory, heap_in_use, physical, information, bad_pointers};
    for (u32 i = 0; i < sizeof tests / sizeof *tests; i++)
        if (!tests[i]()) return (int)i + 1;
    return 0;
}
