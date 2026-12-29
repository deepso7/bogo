// What differs between versions of the library. movie_older has another one of these.
#pragma once
#define CONSTRUCTOR "C1ENS_11DecoderTypeENS_19DecoderOutputFormatENS_11DecoderModeEi"
#define DATA "_ZNK5movie6Buffer4DataEv"
#define CAPACITY "_ZNK5movie6Buffer8CapacityEv"
#define HOW s32 type, s32 format, s32 mode, s32 priority
#define HOW_IT_IS type, format, mode, priority
#define CREATE(d, type, format, mode) create(d, type, format, mode, 16)
// `SIZE_MORE` is what a picture's memory has more than the picture, and `SIZE_SECOND` what comes with that size.
enum { NV12 = 4, NO_OUTPUT = 0x100e, NO_INPUT = 0x1011, SIZE_MORE = 0, SIZE_SECOND = 1 };
#define FORMAT_FUNCTIONS(of, result)                                                                                  \
    of(result, output_with_format, "15GetOutputBufferEiPNS_6BufferEPNS_9MediaDataE", (void *d, s32 n, struct buffer *b, struct values *v), (d, n, b, v)) \
    of(result, buffer_format, "21GetOutputBufferFormatEiPNS_9MediaDataE", (void *d, s32 n, struct values *v), (d, n, v))
#define HAS_FORMAT_FUNCTIONS 1
