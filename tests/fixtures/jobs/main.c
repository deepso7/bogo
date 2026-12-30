// Three threads take jobs from one queue, under a lock taken with ldxr and stxr alone, as games do. Without
// acquire a processor may read `next` before the lock is held, and two threads then get the same job. Runs
// for as many seconds as `bogo_host_argument` says, or a few rounds. Returns 0, or what went wrong.
#define MEMORY_FUNCTIONS
#include "calls.h"

#define WORKERS 3
#define JOBS 4096

// The lock and what it guards are in two cache lines: `next` may be here while the lock is still on its way.
static struct {
    u32 lock;
    u8 apart[124];
    u32 next, count;
} queue __attribute__((aligned(128)));

static u8 stacks[WORKERS][4096] __attribute__((aligned(16)));
// Of each thread its own, and written plainly: an atomic count would put the threads in order itself.
static u8 taken[WORKERS][JOBS] __attribute__((aligned(128)));
static u32 round, finished, stop;

extern const u32 exclusive_load[] HIDDEN;

static NOINLINE u32 take(void) {
    u32 job, failed, one = 1;
    __asm__ volatile(".globl exclusive_load\n .hidden exclusive_load\n"
                     "1: ldr %w0, [%2]\n cmp %w0, #1\n b.eq 1b\n"
                     "exclusive_load:\n"
                     "2: ldxr %w0, [%2]\n cbnz %w0, 2b\n stxr %w1, %w3, [%2]\n cbnz %w1, 2b\n"
                     "ldr %w0, [%4]\n"
                     : "=&r"(job), "=&r"(failed) : "r"(&queue.lock), "r"(one), "r"(&queue.next) : "cc", "memory");
    if (job < queue.count) queue.next = job + 1;
    __asm__ volatile("dmb ish\n1: ldxr %w0, [%1]\n stxr %w0, wzr, [%1]\n cbnz %w0, 1b\n" : "=&r"(failed) : "r"(&queue.lock) : "memory");
    return job;
}

static void works(void *own) {
    for (u32 seen = 0;; seen++) {
        while (load(&round) == seen) __asm__ volatile("yield");
        if (load(&stop)) return;
        for (u32 job; (job = take()) < JOBS;) ((u8 *)own)[job]++;
        add_to(&finished, 1);
    }
}

static void print_number(const char *before, u64 n, const char *after) {
    char out[96], digits[20];
    u32 size = 0, k = 0;
    while (*before) out[size++] = *before++;
    do digits[k++] = (char)('0' + n % 10); while (n /= 10);
    while (k) out[size++] = digits[--k];
    while (*after) out[size++] = *after++;
    call_print((u64)out, size, 0, 0);
}

HIDDEN int fixture_entry(void) {
    u64 seconds = bogo_host_argument(), begin = ticks(), rounds = 0, twice = 0, never = 0;
    queue.count = JOBS;
    for (u32 i = 0; i < WORKERS; i++) {
        u32 handle;
        if (call_create_thread(&handle, works, taken[i], stacks[i] + sizeof stacks[i], 44, (s32)i) || call_start_thread(handle, 0, 0, 0)) return 1;
    }
    do {
        queue.next = 0;
        store(&finished, 0);
        add_to(&round, 1);
        while (load(&finished) != WORKERS) call_sleep(MILLISECOND / 10, 0, 0, 0);
        for (u32 job = 0; job < JOBS; job++) {
            u32 times = 0;
            for (u32 i = 0; i < WORKERS; i++) times += taken[i][job], taken[i][job] = 0;
            twice += times > 1, never += times == 0;
        }
        rounds++;
    } while (seconds ? ticks() - begin < seconds * 1000 * TICKS_PER_MILLISECOND : rounds < 50);
    store(&stop, 1);
    add_to(&round, 1);
    print_number("jobs: ", rounds * JOBS, "\n");
    print_number("jobs taken more than once: ", twice, "\n");
    print_number("jobs never taken: ", never, "\n");
    if (twice || never) return 2;
    // Most processors, and all that translate the code, show nothing even with a wrong lock.
    if (!(*exclusive_load & 1u << 15)) {
        call_print((u64)"the lock has no acquire\n", 24, 0, 0);
        return 3;
    }
    return 0;
}
