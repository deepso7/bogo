#include <stdint.h>
static _Thread_local uint64_t slot;
uint64_t shim_global;
uint64_t shim_tls_add(uint64_t v) { return slot += v; }
