#include "sqlite3.h"
// The program is only measured, so it needs no file system.
int sqlite3_os_init(void) { return SQLITE_OK; }
int sqlite3_os_end(void) { return SQLITE_OK; }
