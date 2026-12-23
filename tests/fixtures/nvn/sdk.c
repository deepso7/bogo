#include "calls.h"

// A program's own copy, which the host must replace.
EXPORT void *nvnBootstrapLoader(const char *name) { return (void *)name; }

HIDDEN int fixture_entry(void) { return 0; }
