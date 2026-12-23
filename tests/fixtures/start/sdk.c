// A library with the functions that start a program made with the Switch's SDK, which here only
// write down that they ran.
#include "both.h"
#include "events.h"

static char notes[32];
static u32 count;
static u64 main_thread;
static int text_count;
static char **texts;

void sdk_note(char letter) { if (count < sizeof notes - 1) notes[count++] = letter; }
const char *sdk_notes(void) { return notes; }
u64 sdk_main_thread(void) { return main_thread; }
int sdk_count(void) { return text_count; }
char **sdk_texts(void) { return texts; }

EXPORT void _init_libc0(void) { sdk_note('a'); }
EXPORT void nnosInitialize(u64 thread, u64 arguments) { sdk_note(arguments == 0 ? 'b' : '?'), main_thread = thread; }
EXPORT void _init_libc1(void) { sdk_note('c'); }
EXPORT void nninitInitializeSdkModule(void) { sdk_note('d'); }
EXPORT void set_count(int value) __asm__("_ZN2nn2os11SetHostArgcEi");
EXPORT void set_texts(char **value) __asm__("_ZN2nn2os11SetHostArgvEPPc");
void set_count(int value) { sdk_note('e'), text_count = value; }
void set_texts(char **value) { sdk_note('f'), texts = value; }
EXPORT void nninitStartup(void) { sdk_note('g'); }
EXPORT void _init_libc2(void) { sdk_note('h'); }
HIDDEN void _init(void) { sdk_note('s'); }

// A second name that other modules can't see, so that calls through it are direct.
u64 bogo_replaced(u64 value) { return value * 3 + count; }
HIDDEN extern u64 replaced_here(u64 value) __attribute__((alias("bogo_replaced")));
u64 sdk_calls_replaced(u64 value) { return replaced_here(value) + 1; }
u64 (*sdk_finds_replaced(void))(u64) { return replaced_here; }
u64 sdk_neighbour(u64 value) { return value * 5; }

HIDDEN int fixture_entry(void) { return 0; }
