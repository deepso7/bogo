// The functions that start a program made with the Switch's SDK. The `start` fixture tests that they
// run; here they have nothing to do.
#include "calls.h"

EXPORT void _init_libc0(void) {}
EXPORT void nnosInitialize(u64 thread, u64 arguments) { (void)thread, (void)arguments; }
EXPORT void _init_libc1(void) {}
EXPORT void nninitInitializeSdkModule(void) {}
EXPORT void set_count(int value) __asm__("_ZN2nn2os11SetHostArgcEi");
EXPORT void set_texts(char **value) __asm__("_ZN2nn2os11SetHostArgvEPPc");
void set_count(int value) { (void)value; }
void set_texts(char **value) { (void)value; }
EXPORT void nninitStartup(void) {}
EXPORT void _init_libc2(void) {}
HIDDEN void _init(void) {}

HIDDEN int fixture_entry(void) { return 0; }
