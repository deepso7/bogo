// Needs a function nobody provides, and makes a system call the host doesn't know.
#include "calls.h"

u64 bogo_nobody_provides(u64 value);

HIDDEN int fixture_entry(void) {
    u64 r[6] = {0};
    if (bogo_nobody_provides(1) != NOT_HANDLED) return 1;
    SVC(0x7f, r);
    if (r[0] != NOT_HANDLED) return 2;
    return 0;
}
