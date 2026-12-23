// The functions that start a program made with the Switch's SDK. The `start` fixture tests that they
// run; here they only remember the main thread's handle.
#pragma once
#include "calls.h"

static u64 main_handle;
EXPORT u32 main_thread(void) __asm__("bogo_main_thread");
u32 main_thread(void) { return (u32)main_handle; }

EXPORT void _init_libc0(void) {}
EXPORT void nnosInitialize(u64 thread, u64 arguments) { main_handle = thread, (void)arguments; }
EXPORT void _init_libc1(void) {}
EXPORT void nninitInitializeSdkModule(void) {}
EXPORT void set_count(int value) __asm__("_ZN2nn2os11SetHostArgcEi");
EXPORT void set_texts(char **value) __asm__("_ZN2nn2os11SetHostArgvEPPc");
void set_count(int value) { (void)value; }
void set_texts(char **value) { (void)value; }
EXPORT void nninitStartup(void) {}
EXPORT void _init_libc2(void) {}
HIDDEN void _init(void) {}
