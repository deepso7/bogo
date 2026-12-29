// The library as old SDKs have it. It is told neither where pictures go nor a priority, numbers their formats
// differently, has fewer functions, and says the same whenever there is nothing. The rest of the fixture is `movie`.
#pragma once
#define CONSTRUCTOR "C1ENS_11DecoderTypeENS_19DecoderOutputFormatE"
#define DATA "_ZN5movie6Buffer4DataEv"
#define CAPACITY "_ZN5movie6Buffer8CapacityEv"
#define HOW s32 type, s32 format
#define HOW_IT_IS type, format
#define CREATE(d, type, format, mode) create(d, type, (mode) == IN_MEMORY ? (format) : ARGB)
enum { ARGB = 2, NV12 = 3, NO_OUTPUT = 0x1000, NO_INPUT = 0x1000, SIZE_MORE = 0x40, SIZE_SECOND = 0x20 };
#define FORMAT_FUNCTIONS(of, result)
#define HAS_FORMAT_FUNCTIONS 0
