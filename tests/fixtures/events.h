// The host has the program make its own events. The layout is this library's own; `sdk_names.h` has it
// again for those who only use it.
#pragma once
#include "calls.h"

struct event { u32 writer, reader; u64 unused[4]; };
EXPORT u32 create_event(struct event *e, u32 clears_itself, int between_processes) __asm__("_ZN2nn2os17CreateSystemEventEPNS0_15SystemEventTypeENS0_14EventClearModeEb");
EXPORT u32 writing_end(const struct event *e) __asm__("_ZN2nn2os30GetWritableHandleOfSystemEventEPKNS0_15SystemEventTypeE");
u32 create_event(struct event *e, u32 clears_itself, int between_processes) { return clears_itself <= 1 && between_processes == 1 ? call_create_event(&e->writer, &e->reader) : 1; }
u32 writing_end(const struct event *e) { return e->writer; }
