/*
Opus audio decoder. Choice of public domain or MIT-0. See license statements at the end of this file.
mda_opus - v0.1.0 - 2026-10-25

MarcroSoft and Claude (Anthropic)
https://github.com/MarcroSoft
*/

/*
Introduction
============
mda_opus is a single file library for decoding Opus audio (RFC 6716 + RFC 8251) from Ogg containers (RFC 7845)
or from raw Opus packets. It has no dependencies beyond the C standard library. It was written from the text of the
RFCs, without using the reference implementation or libopus as source material, so that the whole file can be offered
as public domain or MIT-0.

    #define MDA_OPUS_IMPLEMENTATION
    #include "mda_opus.h"

Two APIs are provided:

  * A high level API for decoding Ogg Opus files (.opus) from a file, a block of memory or custom callbacks. This
    handles all of the Ogg framing, OpusHead/OpusTags parsing, pre-skip, output gain, end trimming, multistream
    channel mapping (families 0, 1 and 255), seeking and total frame count calculation.

  * A low level "stream" API which decodes individual Opus packets. Use this if you have your own container
    (Matroska/WebM, RTP, etc.).

Output is always 48 kHz. Opus is defined at 48 kHz internally; the "input sample rate" stored in the OpusHead is
purely informational and is exposed as `inputSampleRate` for those who care. Both 32-bit floating point and
signed 16-bit output are supported.

Example (high level):

    mdaopus opus;
    if (mdaopus_init_file(&opus, "my_file.opus", NULL) != MDAOPUS_SUCCESS) {
        return -1;
    }

    float* pSamples = malloc(frameCount * opus.channels * sizeof(float));
    mdaopus_uint64 framesRead = mdaopus_read_pcm_frames_f32(&opus, frameCount, pSamples);

    mdaopus_uninit(&opus);

Example (low level):

    mdaopus_stream stream;
    mdaopus_stream_init(&stream, 2);

    float pcm[MDAOPUS_MAX_PCM_FRAMES_PER_PACKET * 2];
    mdaopus_uint32 frameCount;
    mdaopus_stream_decode_packet(&stream, pPacketData, packetSize, pcm, &frameCount);

Build options
=============
#define MDA_OPUS_NO_STDIO
  Disables file-based APIs.

#define MDA_OPUS_NO_PLC
  Disables packet loss concealment. When disabled, lost packets (and the rare mode transitions without redundancy
  defined by the specification to use concealment) produce silence instead. Saves a little code.

Notes
=====
- Everything that steers the bitstream (the range decoder, the SILK parameter decoding, the CELT bit allocation and
  shape decoding) uses the bit-exact integer arithmetic the specification prescribes, and the final range decoder
  state matches the reference decoder for every packet of every test stream. The SILK synthesis filters, stereo
  unmixing and resampler follow the floating point description in RFC 6716 Section 4.2.7.9 onwards, which the
  specification explicitly allows to differ from the fixed-point reference; expect roughly 30 to 40 dB SNR against
  libopus for SILK content (the difference is the reference's own fixed-point rounding) and around 135 dB for CELT
  content. Conformance is measured with the opus_compare tool of RFC 6716: all twelve official test vectors of
  RFC 8251 pass, decoded to stereo as well as to mono. Of the original RFC 6716 vectors, 05, 06 and 12 fail, as
  they must for any decoder with the RFC 8251 hybrid folding change (RFC 8251 Section 11: passing either set is
  compliant).
- The SILK resampler (Section 4.2.9, non-normative) is a 48-tap polyphase FIR interpolator per bandwidth. opus_compare
  needs the output to line up with the reference decoder to within a sample or two, and the reference resampler's
  group delay is not flat (it equals the Table 54 delay at low frequencies and grows by several samples towards the
  band edge), so the filters were fitted by least squares to the response of the reference decoder's resampler as
  measured from outside, by sending an impulse through it (tools/measure_reference_resampler.c and
  tools/design_resampler.py). No code or coefficient tables of the reference were used.
- Multichannel (mapping family 1) output uses the channel order defined by the Ogg Opus specification (the Vorbis
  order: for 5.1 that is FL, FC, FR, RL, RR, LFE). Tools such as opusdec reorder to the WAV order on output; mda_opus
  does not.
- Seeking uses an 80ms pre-roll as recommended by RFC 7845. Positions are sample accurate, but because Opus is a
  stateful codec the first few hundred milliseconds of audio after a seek can differ slightly from a straight
  decode. This is inherent to the format.
- Packet loss concealment (Section 4.4, non-normative) is mda_opus' own: pitch-period repetition for the MDCT layer
  and re-running the last frame's filters on noise for the LP layer. It is only used for lost packets, for zero
  length (DTX) packets, and for the mode transitions that the specification leaves to concealment.
- The decoder does not support "Opus custom" modes, which are not part of the Opus codec proper.
- Thread safety: a `mdaopus` or `mdaopus_stream` object must not be used from multiple threads simultaneously, but
  separate objects can be used from separate threads.
- Stack usage peaks at roughly 100 KB while decoding a packet with the 16-bit API (about half of that is the
  intermediate floating point buffer). Heap usage is one `mdaopus_stream` (about 40 KB) per Opus stream plus small
  buffers for the high level API.

Provenance
==========
The tables in this file were transcribed from the tables printed in RFC 6716 (the generator script is in the
tools directory of the repository). The text of the RFC is licensed by the IETF Trust for exactly this kind of
derivative use. A few CELT constants are not printed in the RFC, which instead tells implementations to share them
with the reference decoder: the Laplace model of the coarse energy and the inter-frame prediction coefficients
(Section 4.3.2.1), the per-band mean energies (Section 4.3.6), the PVQ codebook cost table (Section 4.3.4.1), the
per-band allocation caps (Section 4.3.3) and the Hadamard sequency order (Section 4.3.4.5). Those are reproduced as
plain numbers, marked as such. The code itself was written from the prose, with the normative behaviour of the
parts the prose leaves to the reference (notably the Laplace coder and the split/allocation details of the CELT
layer) established by black-box testing against the reference decoder's output.

Credits
=======
Thanks to the Xiph.Org Foundation and everyone who built Opus, and to the authors of the specifications this decoder
was written from: Jean-Marc Valin, Koen Vos and Timothy B. Terriberry (RFC 6716), Jean-Marc Valin and Koen Vos
(RFC 8251), and Timothy B. Terriberry, Ron Lee and Ralph Giles (RFC 7845). The official Opus test vectors and
opus_compare are what this decoder was checked against.

Thanks to David Reid (mackron) for dr_libs, whose style this library follows. The scaffolding of this file comes from
the unreleased dr_opus on the opus branch of his dr_libs repository: the sized types, the allocation callbacks and
memory functions, the file and memory I/O, the result codes and their descriptions, and the outline of the init
functions. The decoder itself is new, and he is not responsible for it: report problems with it to MarcroSoft, not
to him.
*/

#ifndef mda_opus_h
#define mda_opus_h

#ifdef __cplusplus
extern "C" {
#endif

#define MDAOPUS_STRINGIFY(x)      #x
#define MDAOPUS_XSTRINGIFY(x)     MDAOPUS_STRINGIFY(x)

#define MDAOPUS_VERSION_MAJOR     0
#define MDAOPUS_VERSION_MINOR     1
#define MDAOPUS_VERSION_REVISION  0
#define MDAOPUS_VERSION_STRING    MDAOPUS_XSTRINGIFY(MDAOPUS_VERSION_MAJOR) "." MDAOPUS_XSTRINGIFY(MDAOPUS_VERSION_MINOR) "." MDAOPUS_XSTRINGIFY(MDAOPUS_VERSION_REVISION)

#include <stddef.h> /* For size_t. */

/* Sized types. Prefer built-in types. Fall back to stdint. */
#ifdef _MSC_VER
    #if defined(__clang__)
        #pragma GCC diagnostic push
        #pragma GCC diagnostic ignored "-Wlanguage-extension-token"
        #pragma GCC diagnostic ignored "-Wlong-long"
        #pragma GCC diagnostic ignored "-Wc++11-long-long"
    #endif
    typedef   signed __int8  mdaopus_int8;
    typedef unsigned __int8  mdaopus_uint8;
    typedef   signed __int16 mdaopus_int16;
    typedef unsigned __int16 mdaopus_uint16;
    typedef   signed __int32 mdaopus_int32;
    typedef unsigned __int32 mdaopus_uint32;
    typedef   signed __int64 mdaopus_int64;
    typedef unsigned __int64 mdaopus_uint64;
    #if defined(__clang__)
        #pragma GCC diagnostic pop
    #endif

    #if defined(_WIN32)
        #if defined(_WIN64)
            typedef mdaopus_uint64 mdaopus_uintptr;
        #else
            typedef mdaopus_uint32 mdaopus_uintptr;
        #endif
    #elif defined(__GNUC__)
        #if defined(__LP64__)
            typedef mdaopus_uint64 mdaopus_uintptr;
        #else
            typedef mdaopus_uint32 mdaopus_uintptr;
        #endif
    #else
        typedef mdaopus_uint64 mdaopus_uintptr;   /* Fallback. */
    #endif
#else
    #include <stdint.h>
    typedef int8_t    mdaopus_int8;
    typedef uint8_t   mdaopus_uint8;
    typedef int16_t   mdaopus_int16;
    typedef uint16_t  mdaopus_uint16;
    typedef int32_t   mdaopus_int32;
    typedef uint32_t  mdaopus_uint32;
    typedef int64_t   mdaopus_int64;
    typedef uint64_t  mdaopus_uint64;
    typedef uintptr_t mdaopus_uintptr;
#endif
typedef mdaopus_uint8  mdaopus_bool8;
typedef mdaopus_uint32 mdaopus_bool32;
#define MDAOPUS_TRUE   1
#define MDAOPUS_FALSE  0

typedef void* mdaopus_handle;
typedef void* mdaopus_ptr;
typedef void (* mdaopus_proc)(void);

#ifndef NULL
#define NULL 0
#endif

#if defined(SIZE_MAX)
    #define MDAOPUS_SIZE_MAX SIZE_MAX
#else
    #define MDAOPUS_SIZE_MAX 0xFFFFFFFF  /* When SIZE_MAX is not defined by the standard library just default to the maximum 32-bit unsigned integer. */
#endif

#ifdef _MSC_VER
    #define MDAOPUS_INLINE __forceinline
#elif defined(__GNUC__)
    /*
    I've had a bug report where GCC is emitting warnings about functions possibly not being inlineable. This warning happens when
    the __attribute__((always_inline)) attribute is defined without an "inline" statement. I think therefore there must be some
    case where "__inline__" is not always defined, thus the compiler emitting these warnings. When using -std=c89 or -ansi on the
    command line, we cannot use the "inline" keyword and instead need to use "__inline__". In an attempt to work around this issue
    I am using "__inline__" only when we're compiling in strict ANSI mode.
    */
    #if defined(__STRICT_ANSI__)
        #define MDAOPUS_INLINE __inline__ __attribute__((always_inline))
    #else
        #define MDAOPUS_INLINE inline __attribute__((always_inline))
    #endif
#else
    #define MDAOPUS_INLINE
#endif

#if !defined(MDAOPUS_API)
    #if defined(MDAOPUS_DLL)
        #if defined(_WIN32)
            #define MDAOPUS_DLL_IMPORT  __declspec(dllimport)
            #define MDAOPUS_DLL_EXPORT  __declspec(dllexport)
            #define MDAOPUS_DLL_PRIVATE static
        #else
            #if defined(__GNUC__) && __GNUC__ >= 4
                #define MDAOPUS_DLL_IMPORT  __attribute__((visibility("default")))
                #define MDAOPUS_DLL_EXPORT  __attribute__((visibility("default")))
                #define MDAOPUS_DLL_PRIVATE __attribute__((visibility("hidden")))
            #else
                #define MDAOPUS_DLL_IMPORT
                #define MDAOPUS_DLL_EXPORT
                #define MDAOPUS_DLL_PRIVATE static
            #endif
        #endif

        #if defined(MDA_OPUS_IMPLEMENTATION) || defined(MDAOPUS_IMPLEMENTATION)
            #define MDAOPUS_API  MDAOPUS_DLL_EXPORT
        #else
            #define MDAOPUS_API  MDAOPUS_DLL_IMPORT
        #endif
        #define MDAOPUS_PRIVATE MDAOPUS_DLL_PRIVATE
    #else
        #define MDAOPUS_API extern
        #define MDAOPUS_PRIVATE static
    #endif
#endif

typedef int mdaopus_result;
#define MDAOPUS_SUCCESS                           0
#define MDAOPUS_ERROR                            -1   /* A generic error. */
#define MDAOPUS_INVALID_ARGS                     -2
#define MDAOPUS_INVALID_OPERATION                -3
#define MDAOPUS_OUT_OF_MEMORY                    -4
#define MDAOPUS_OUT_OF_RANGE                     -5
#define MDAOPUS_ACCESS_DENIED                    -6
#define MDAOPUS_DOES_NOT_EXIST                   -7
#define MDAOPUS_ALREADY_EXISTS                   -8
#define MDAOPUS_TOO_MANY_OPEN_FILES              -9
#define MDAOPUS_INVALID_FILE                     -10
#define MDAOPUS_TOO_BIG                          -11
#define MDAOPUS_PATH_TOO_LONG                    -12
#define MDAOPUS_NAME_TOO_LONG                    -13
#define MDAOPUS_NOT_DIRECTORY                    -14
#define MDAOPUS_IS_DIRECTORY                     -15
#define MDAOPUS_DIRECTORY_NOT_EMPTY              -16
#define MDAOPUS_END_OF_FILE                      -17
#define MDAOPUS_NO_SPACE                         -18
#define MDAOPUS_BUSY                             -19
#define MDAOPUS_IO_ERROR                         -20
#define MDAOPUS_INTERRUPT                        -21
#define MDAOPUS_UNAVAILABLE                      -22
#define MDAOPUS_ALREADY_IN_USE                   -23
#define MDAOPUS_BAD_ADDRESS                      -24
#define MDAOPUS_BAD_SEEK                         -25
#define MDAOPUS_BAD_PIPE                         -26
#define MDAOPUS_DEADLOCK                         -27
#define MDAOPUS_TOO_MANY_LINKS                   -28
#define MDAOPUS_NOT_IMPLEMENTED                  -29
#define MDAOPUS_NO_MESSAGE                       -30
#define MDAOPUS_BAD_MESSAGE                      -31
#define MDAOPUS_NO_DATA_AVAILABLE                -32
#define MDAOPUS_INVALID_DATA                     -33
#define MDAOPUS_TIMEOUT                          -34
#define MDAOPUS_NO_NETWORK                       -35
#define MDAOPUS_NOT_UNIQUE                       -36
#define MDAOPUS_NOT_SOCKET                       -37
#define MDAOPUS_NO_ADDRESS                       -38
#define MDAOPUS_BAD_PROTOCOL                     -39
#define MDAOPUS_PROTOCOL_UNAVAILABLE             -40
#define MDAOPUS_PROTOCOL_NOT_SUPPORTED           -41
#define MDAOPUS_PROTOCOL_FAMILY_NOT_SUPPORTED    -42
#define MDAOPUS_ADDRESS_FAMILY_NOT_SUPPORTED     -43
#define MDAOPUS_SOCKET_NOT_SUPPORTED             -44
#define MDAOPUS_CONNECTION_RESET                 -45
#define MDAOPUS_ALREADY_CONNECTED                -46
#define MDAOPUS_NOT_CONNECTED                    -47
#define MDAOPUS_CONNECTION_REFUSED               -48
#define MDAOPUS_NO_HOST                          -49
#define MDAOPUS_IN_PROGRESS                      -50
#define MDAOPUS_CANCELLED                        -51
#define MDAOPUS_MEMORY_ALREADY_MAPPED            -52
#define MDAOPUS_AT_END                           -53
#define MDAOPUS_CRC_MISMATCH                     -100
#define MDAOPUS_BAD_DATA                         -101

#define MDAOPUS_SAMPLE_RATE                      48000   /* Opus always decodes at 48kHz. */
#define MDAOPUS_MAX_OPUS_FRAMES_PER_PACKET       48      /* RFC 6716 - Section 3.2.5 */
#define MDAOPUS_MAX_PCM_FRAMES_PER_PACKET        5760    /* RFC 6716 - Section 3.2.5. Maximum of 120ms at 48kHz. */
#define MDAOPUS_MAX_FRAME_SIZE_IN_BYTES          1275    /* RFC 6716 - Section 3.4 [R2] */
#define MDAOPUS_MAX_PACKET_SIZE_IN_BYTES         (MDAOPUS_MAX_FRAME_SIZE_IN_BYTES*MDAOPUS_MAX_OPUS_FRAMES_PER_PACKET + 2 + 2*MDAOPUS_MAX_OPUS_FRAMES_PER_PACKET)
#define MDAOPUS_MAX_CHANNELS                     255     /* Maximum number of output channels of an Ogg Opus stream. */

typedef enum
{
    mdaopus_mode_silk,
    mdaopus_mode_celt,
    mdaopus_mode_hybrid
} mdaopus_mode;

typedef enum
{
    mdaopus_bandwidth_narrowband = 0,    /*  4 kHz */
    mdaopus_bandwidth_mediumband,        /*  6 kHz */
    mdaopus_bandwidth_wideband,          /*  8 kHz */
    mdaopus_bandwidth_superwideband,     /* 12 kHz */
    mdaopus_bandwidth_fullband           /* 20 kHz */
} mdaopus_bandwidth;

typedef struct
{
    void* pUserData;
    void* (* onMalloc)(size_t sz, void* pUserData);
    void* (* onRealloc)(void* p, size_t sz, void* pUserData);
    void  (* onFree)(void* p, void* pUserData);
} mdaopus_allocation_callbacks;


/***********************************************************************************************************************************************************

Low-Level Opus Stream API

This API is where the low-level decoding takes place. In order to use this, you must know the packet structure of the Opus stream. This is usually the job of
encapsulations such as Ogg and Matroska. Each `mdaopus_stream` decodes a single Opus stream of 1 or 2 channels. Multistream (surround) Ogg files are made up
of several such streams which the high level API handles for you.

************************************************************************************************************************************************************/

/* Internal constants, not for use by applications. */
#define MDAOPUS_SILK_MAX_LPC_ORDER               16
#define MDAOPUS_SILK_MAX_SUBFRAMES               4
#define MDAOPUS_SILK_MAX_FRAME_LENGTH            320     /* 20 ms at 16 kHz. */
#define MDAOPUS_SILK_OUT_HISTORY                 306     /* RFC 6716 Section 4.2.7.9.1: 18 ms at 16 kHz + 16 + 2. */
#define MDAOPUS_SILK_RESAMPLER_MAX_TAPS          48
#define MDAOPUS_SILK_RESAMPLER_MAX_HISTORY       64      /* Input samples kept between frames: taps plus the oldest phase offset. */
#define MDAOPUS_SILK_RESAMPLER_MAX_FACTOR        6
#define MDAOPUS_CELT_BANDS                       21
#define MDAOPUS_CELT_OVERLAP                     120
#define MDAOPUS_CELT_MAX_FRAME                   960     /* 20 ms at 48 kHz. */
#define MDAOPUS_CELT_HISTORY                     2048    /* Past output kept for concealment. */

typedef struct
{
    mdaopus_int32 factor;                                            /* 6, 4 or 3 for NB, MB and WB. */
    mdaopus_int32 tapCount;
    mdaopus_int32 historyLength;                                     /* How many past input samples the oldest tap reaches back. */
    mdaopus_int32 phaseOffset[MDAOPUS_SILK_RESAMPLER_MAX_FACTOR];
    float coef[MDAOPUS_SILK_RESAMPLER_MAX_FACTOR][MDAOPUS_SILK_RESAMPLER_MAX_TAPS];
    float history[MDAOPUS_SILK_RESAMPLER_MAX_HISTORY];
} mdaopus_silk_resampler;

typedef struct
{
    mdaopus_int16  lsfQ15[MDAOPUS_SILK_MAX_LPC_ORDER];                /* Normalized LSFs of the previous frame. */
    mdaopus_int32  logGain;                                          /* Last quantization gain index, for relative coding. */
    mdaopus_int32  pitchLag;                                         /* Last primary pitch lag, for relative coding. */
    mdaopus_bool32 hasHistory;                                       /* False after a reset or an uncoded side channel frame. */
    float         out[MDAOPUS_SILK_OUT_HISTORY + MDAOPUS_SILK_MAX_FRAME_LENGTH];  /* Clamped output: history followed by the current frame. */
    float         lpc[MDAOPUS_SILK_MAX_LPC_ORDER + MDAOPUS_SILK_MAX_FRAME_LENGTH];  /* Unclamped LPC synthesis output, likewise. */
    /* Concealment. */
    mdaopus_int32  lostFrames;
    mdaopus_int32  lastSignalType;
    mdaopus_int32  lastGainQ16;
    mdaopus_int32  lastPitchLag;
    mdaopus_int8   lastLTPQ7[5];
    float         lastExcitationRMS;
    mdaopus_uint32 concealSeed;
} mdaopus_silk_channel;

typedef struct
{
    mdaopus_int32  bandwidth;                                        /* 0 = NB, 1 = MB, 2 = WB. */
    mdaopus_silk_channel channel[2];
    mdaopus_int16  stereoWeightsQ13[2];
    mdaopus_int16  prevStereoWeightsQ13[2];
    float         stereoMidHistory[2];
    float         stereoSideHistory;
    mdaopus_bool32 wasStereo;
    mdaopus_silk_resampler resampler[2];
} mdaopus_silk_decoder;

typedef struct
{
    float re;
    float im;
} mdaopus_cpx;

typedef struct
{
    mdaopus_int32  channels;                                         /* 1 or 2. */
    mdaopus_uint32 seed;                                             /* Pseudo-random generator for noise filling and anti-collapse. */
    float         energy[2][MDAOPUS_CELT_BANDS];                     /* Log2 band energy of the previous frame, relative to the band means. */
    float         energyPrev[2][MDAOPUS_CELT_BANDS];                 /* The frame before that, for anti-collapse. */
    float         energyPrev2[2][MDAOPUS_CELT_BANDS];
    float         history[2][MDAOPUS_CELT_HISTORY + MDAOPUS_CELT_OVERLAP];  /* Past output, followed by the pending overlap. */
    float         preemphasisState[2];
    mdaopus_int32  postfilterPeriod;
    mdaopus_int32  postfilterPeriodOld;
    float         postfilterGain;
    float         postfilterGainOld;
    mdaopus_int32  postfilterTapset;
    mdaopus_int32  postfilterTapsetOld;
    mdaopus_int32  lostFrames;
    mdaopus_int32  lastPitch;
    mdaopus_uint32 finalRange;
} mdaopus_celt_decoder;

typedef struct
{
    mdaopus_cpx twiddle[480];                                        /* exp(-2*pi*i*k/480) */
    mdaopus_cpx mdctTwiddle[60 + 120 + 240 + 480];                   /* Per transform size pre/post rotation. */
} mdaopus_mdct_tables;

typedef struct
{
    mdaopus_uint32 channels;             /* 1 or 2. The number of channels this stream will be decoded to. */
    mdaopus_int32  streamChannels;       /* Channels in the current packet. */
    mdaopus_int32  mode;                 /* mdaopus_mode of the current packet, or -1. */
    mdaopus_int32  bandwidth;            /* mdaopus_bandwidth of the current packet. */
    mdaopus_int32  frameSize;            /* PCM frames per Opus frame of the current packet. */
    mdaopus_int32  prevMode;             /* -1 if nothing has been decoded yet. */
    mdaopus_int32  prevBandwidth;
    mdaopus_int32  prevRedundancy;
    mdaopus_int32  prevFrameSize;
    mdaopus_int32  silkBandwidth;        /* 0 = NB, 1 = MB, 2 = WB. Persists across packets for concealment. */
    mdaopus_bool32 silkWasStereo;
    mdaopus_uint32 rangeFinal;           /* The final range coder state of the last decoded frame. For conformance testing. */
    mdaopus_silk_decoder silk;
    mdaopus_celt_decoder celt;
    mdaopus_mdct_tables mdct;
} mdaopus_stream;

/*
Initializes a new low-level Opus stream object. `channels` must be 1 or 2 and determines the number of channels in the output.
Packets may change between mono and stereo freely; the output is always `channels` channels.
*/
MDAOPUS_API mdaopus_result mdaopus_stream_init(mdaopus_stream* pOpusStream, mdaopus_uint32 channels);

/*
Resets the decoder state. Call this when seeking or when the stream is otherwise discontinuous.
*/
MDAOPUS_API void mdaopus_stream_reset(mdaopus_stream* pOpusStream);

/*
Decodes a packet from raw compressed data. Output is interleaved 48kHz PCM with `pOpusStream->channels` channels. `pPCMOut` must
be large enough for MDAOPUS_MAX_PCM_FRAMES_PER_PACKET frames. The number of frames written is returned via `pPCMFrameCount`.
*/
MDAOPUS_API mdaopus_result mdaopus_stream_decode_packet(mdaopus_stream* pOpusStream, const void* pData, size_t dataSize, float* pPCMOut, mdaopus_uint32* pPCMFrameCount);
MDAOPUS_API mdaopus_result mdaopus_stream_decode_packet_s16(mdaopus_stream* pOpusStream, const void* pData, size_t dataSize, mdaopus_int16* pPCMOut, mdaopus_uint32* pPCMFrameCount);

/*
Generates `pcmFrameCount` frames of audio to conceal a lost packet. `pcmFrameCount` must be a multiple of 120 (2.5ms) and no more than
MDAOPUS_MAX_PCM_FRAMES_PER_PACKET.
*/
MDAOPUS_API mdaopus_result mdaopus_stream_decode_lost(mdaopus_stream* pOpusStream, mdaopus_uint32 pcmFrameCount, float* pPCMOut);

/*
Retrieves the final state of the range decoder for the last decoded packet. This can be compared against the reference decoder
(opusdec --save-range) to verify bit-exact parsing of the bitstream.
*/
MDAOPUS_API mdaopus_uint32 mdaopus_stream_get_final_range(const mdaopus_stream* pOpusStream);

/*
Packet inspection. These only look at the TOC byte and framing and do not require a decoder.
*/
MDAOPUS_API mdaopus_result mdaopus_packet_get_pcm_frame_count(const void* pData, size_t dataSize, mdaopus_uint32* pPCMFrameCount);
MDAOPUS_API mdaopus_mode mdaopus_packet_get_mode(const void* pData, size_t dataSize);
MDAOPUS_API mdaopus_bandwidth mdaopus_packet_get_bandwidth(const void* pData, size_t dataSize);
MDAOPUS_API mdaopus_uint32 mdaopus_packet_get_channels(const void* pData, size_t dataSize);


/***********************************************************************************************************************************************************

High-Level Opus Decoding API (Ogg Opus)

************************************************************************************************************************************************************/
typedef enum
{
    mdaopus_seek_origin_start,
    mdaopus_seek_origin_current
} mdaopus_seek_origin;

typedef size_t        (* mdaopus_read_proc)(void* pUserData, void* pBufferOut, size_t bytesToRead);
typedef mdaopus_bool32 (* mdaopus_seek_proc)(void* pUserData, int offset, mdaopus_seek_origin origin);

typedef struct
{
    mdaopus_uint8  headerType;
    mdaopus_int64  granulePosition;
    mdaopus_uint32 serialNumber;
    mdaopus_uint32 sequenceNumber;
    mdaopus_uint32 crc;
    mdaopus_uint8  segmentCount;
    mdaopus_uint8  segmentTable[255];
    mdaopus_uint32 bodySize;
} mdaopus_ogg_page_header;

typedef struct
{
    mdaopus_read_proc onRead;
    mdaopus_seek_proc onSeek;
    void* pUserData;
    mdaopus_allocation_callbacks allocationCallbacks;
    void* pFile;                        /* Only used for decoders that were opened against a file. */
    struct
    {
        const mdaopus_uint8* pData;
        size_t dataSize;
        size_t currentReadPos;
    } memory;                           /* Only used for decoders that were opened against a block of memory. */

    /* Stream information. */
    mdaopus_uint32 channels;             /* Number of output channels. */
    mdaopus_uint32 sampleRate;           /* Always 48000. */
    mdaopus_uint32 inputSampleRate;      /* Informational only. The rate of the original audio before encoding. */
    mdaopus_uint16 preSkip;              /* Number of PCM frames to discard at the start. This is handled internally; applications don't need to care. */
    mdaopus_int16  outputGainQ8;         /* Output gain in Q7.8 dB from the OpusHead. Applied automatically. */
    mdaopus_uint8  mappingFamily;
    mdaopus_uint8  streamCount;
    mdaopus_uint8  coupledStreamCount;
    mdaopus_uint8  channelMapping[MDAOPUS_MAX_CHANNELS];
    mdaopus_uint64 totalPCMFrameCount;   /* Total number of PCM frames, excluding pre-skip. 0 if unknown (not seekable or not yet calculated). */

    /* Internal state. */
    float outputGain;                   /* Linear output gain. */
    mdaopus_uint32 serialNumber;         /* Serial number of the Opus logical stream. */
    mdaopus_bool32 hasSerialNumber;
    mdaopus_stream* pStreams;            /* One per Opus stream (streamCount). */
    mdaopus_uint8* pPageData;            /* Page body buffer. */
    mdaopus_uint32 pageDataSize;
    mdaopus_uint32 pageDataReadPos;      /* Byte offset into pPageData of the next unread segment. */
    mdaopus_uint32 pageSegmentIndex;     /* Next segment index to read from the current page. */
    mdaopus_ogg_page_header pageHeader;  /* Header of the current page. */
    mdaopus_bool32 hasPage;
    mdaopus_uint64 pageStartByteOffset;  /* Byte offset in the stream of the start of the current page. */
    mdaopus_uint64 nextPageByteOffset;   /* Byte offset of the first byte after the current page. */
    mdaopus_uint8* pPacketData;          /* Packet assembly buffer. */
    size_t packetDataCap;
    size_t packetDataSize;
    mdaopus_bool32 packetIsContinued;    /* True if the packet buffer holds a partial packet continuing onto the next page. */
    float* pPCMCache;                   /* Decoded PCM frames of the most recently decoded packet. */
    float* pPCMScratch;                 /* Scratch buffer for decoding one stream. */
    mdaopus_uint32 pcmCacheCount;        /* Frames in cache. */
    mdaopus_uint32 pcmCacheReadPos;      /* Frames consumed from cache. */
    mdaopus_uint64 currentPCMFrame;      /* Current read position in PCM frames, excluding pre-skip. */
    mdaopus_uint64 decodedPCMFrameCount; /* Total frames decoded from the stream so far (including pre-skip), for granule tracking. */
    mdaopus_int64  pageGranuleEnd;       /* Granule position of the current page, for end trimming. */
    mdaopus_uint64 preSkipRemaining;     /* Frames still to be skipped. */
    mdaopus_bool32 atEnd;
    mdaopus_bool32 isSeekable;
    mdaopus_uint64 firstAudioPageByteOffset;
    mdaopus_int64  firstGranuleOffset;   /* Granule position corresponding to the first sample of the stream (normally 0 after pre-skip). */
    mdaopus_uint64 streamSize;           /* Size of the stream in bytes, if known. */
    mdaopus_uint32 crcTable[256];
} mdaopus;

/*
Initializes a pre-allocated decoder object from callbacks. `onSeek` is optional, but if NULL seeking and total frame count calculation are not available.
*/
MDAOPUS_API mdaopus_result mdaopus_init(mdaopus* pOpus, mdaopus_read_proc onRead, mdaopus_seek_proc onSeek, void* pUserData, const mdaopus_allocation_callbacks* pAllocationCallbacks);

#ifndef MDA_OPUS_NO_STDIO
/*
Initializes a pre-allocated decoder object from a file.

This keeps hold of the file handle throughout the lifetime of the decoder and closes it in mdaopus_uninit().
*/
MDAOPUS_API mdaopus_result mdaopus_init_file(mdaopus* pOpus, const char* pFilePath, const mdaopus_allocation_callbacks* pAllocationCallbacks);
MDAOPUS_API mdaopus_result mdaopus_init_file_w(mdaopus* pOpus, const wchar_t* pFilePath, const mdaopus_allocation_callbacks* pAllocationCallbacks);
#endif

/*
Initializes a pre-allocated decoder object from a block of memory.

This does not make a copy of the memory.
*/
MDAOPUS_API mdaopus_result mdaopus_init_memory(mdaopus* pOpus, const void* pData, size_t dataSize, const mdaopus_allocation_callbacks* pAllocationCallbacks);

/*
Uninitializes an Opus decoder.
*/
MDAOPUS_API void mdaopus_uninit(mdaopus* pOpus);

/*
Reads PCM frames as interleaved 32-bit floating point or signed 16-bit. Returns the number of frames actually read which will be less than
`framesToRead` at the end of the stream. `pBufferOut` can be NULL in which case the frames are seeked over.
*/
MDAOPUS_API mdaopus_uint64 mdaopus_read_pcm_frames_f32(mdaopus* pOpus, mdaopus_uint64 framesToRead, float* pBufferOut);
MDAOPUS_API mdaopus_uint64 mdaopus_read_pcm_frames_s16(mdaopus* pOpus, mdaopus_uint64 framesToRead, mdaopus_int16* pBufferOut);

/*
Seeks to the given PCM frame. Requires a seekable stream. Seeking backwards without onSeek is not possible.
*/
MDAOPUS_API mdaopus_bool32 mdaopus_seek_to_pcm_frame(mdaopus* pOpus, mdaopus_uint64 pcmFrameIndex);

/*
Retrieves the total number of PCM frames in the stream. This requires scanning to the end of the stream on the first call and therefore requires
a seekable stream. Returns 0 if unknown.
*/
MDAOPUS_API mdaopus_uint64 mdaopus_get_pcm_frame_count(mdaopus* pOpus);

/*
High level convenience helpers for opening and decoding an entire file in one go. Free the returned pointer with mdaopus_free().
*/
MDAOPUS_API float* mdaopus_open_and_read_pcm_frames_f32(mdaopus_read_proc onRead, mdaopus_seek_proc onSeek, void* pUserData, mdaopus_uint32* pChannels, mdaopus_uint32* pSampleRate, mdaopus_uint64* pTotalPCMFrameCount, const mdaopus_allocation_callbacks* pAllocationCallbacks);
MDAOPUS_API mdaopus_int16* mdaopus_open_and_read_pcm_frames_s16(mdaopus_read_proc onRead, mdaopus_seek_proc onSeek, void* pUserData, mdaopus_uint32* pChannels, mdaopus_uint32* pSampleRate, mdaopus_uint64* pTotalPCMFrameCount, const mdaopus_allocation_callbacks* pAllocationCallbacks);
#ifndef MDA_OPUS_NO_STDIO
MDAOPUS_API float* mdaopus_open_file_and_read_pcm_frames_f32(const char* pFilePath, mdaopus_uint32* pChannels, mdaopus_uint32* pSampleRate, mdaopus_uint64* pTotalPCMFrameCount, const mdaopus_allocation_callbacks* pAllocationCallbacks);
MDAOPUS_API mdaopus_int16* mdaopus_open_file_and_read_pcm_frames_s16(const char* pFilePath, mdaopus_uint32* pChannels, mdaopus_uint32* pSampleRate, mdaopus_uint64* pTotalPCMFrameCount, const mdaopus_allocation_callbacks* pAllocationCallbacks);
#endif
MDAOPUS_API float* mdaopus_open_memory_and_read_pcm_frames_f32(const void* pData, size_t dataSize, mdaopus_uint32* pChannels, mdaopus_uint32* pSampleRate, mdaopus_uint64* pTotalPCMFrameCount, const mdaopus_allocation_callbacks* pAllocationCallbacks);
MDAOPUS_API mdaopus_int16* mdaopus_open_memory_and_read_pcm_frames_s16(const void* pData, size_t dataSize, mdaopus_uint32* pChannels, mdaopus_uint32* pSampleRate, mdaopus_uint64* pTotalPCMFrameCount, const mdaopus_allocation_callbacks* pAllocationCallbacks);


/************************************************************************************************************************************************************

Utilities

************************************************************************************************************************************************************/
/*
Retrieves a human readable description of the given result code.
*/
MDAOPUS_API const char* mdaopus_result_description(mdaopus_result result);

/*
Allocates memory from callbacks.


Parameters
----------
sz (in)
    The size of the allocation in bytes.

pAllocationCallbacks (in, optional)
    A pointer to the `mdaopus_allocation_callbacks` object containing pointers to the allocation routines.


Return Value
------------
A pointer to the allocated block of memory. NULL if an error occurs.


Remarks
-------
`pAllocationCallbacks` can be NULL, in which case MDAOPUS_MALLOC() will be used. Otherwise, if `pAllocationCallbacks` is not null, either `onMalloc` or
`onRealloc` must be set. If `onMalloc` is NULL, it will fall back to `onRealloc`. If both `onMalloc` and `onRealloc` are NULL, NULL will be returned.
*/
MDAOPUS_API void* mdaopus_malloc(size_t sz, const mdaopus_allocation_callbacks* pAllocationCallbacks);

/*
Reallocates memory from callbacks.


Parameters
----------
p (in)
    A pointer to the memory being reallocated.

sz (in)
    The size of the allocation in bytes.

pAllocationCallbacks (in, optional)
    A pointer to the `mdaopus_allocation_callbacks` object containing pointers to the allocation routines.


Return Value
------------
A pointer to the allocated block of memory. NULL if an error occurs.


Remarks
-------
`pAllocationCallbacks` can be NULL, in which case MDAOPUS_REALLOC() will be used. If `onRealloc` is NULL, this will fail and NULL will be returned.
*/
MDAOPUS_API void* mdaopus_realloc(void* p, size_t sz, const mdaopus_allocation_callbacks* pAllocationCallbacks);

/*
Frees memory allocated by `mdaopus_malloc()` or `mdaopus_realloc()`.


Parameters
----------
p (in)
    A pointer to the memory being freed.


Remarks
-------
`pAllocationCallbacks` can be NULL in which case MDAOPUS_FREE() will be used. If `onFree` is NULL, this will be a no-op.
*/
MDAOPUS_API void mdaopus_free(void* p, const mdaopus_allocation_callbacks* pAllocationCallbacks);

#ifdef __cplusplus
}
#endif
#endif  /* mda_opus_h */

/************************************************************************************************************************************************************
 ************************************************************************************************************************************************************

 IMPLEMENTATION

 ************************************************************************************************************************************************************
 ************************************************************************************************************************************************************/
#if defined(MDA_OPUS_IMPLEMENTATION) || defined(MDAOPUS_IMPLEMENTATION)
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifndef MDA_OPUS_NO_STDIO
#include <stdio.h>
#include <wchar.h>      /* For wcslen(), wcsrtombs() */
#endif

/* CPU Architecture. */
#if defined(__x86_64__) || defined(_M_X64)
    #define MDAOPUS_X64
#elif defined(__i386) || defined(_M_IX86)
    #define MDAOPUS_X86
#elif defined(__arm__) || defined(_M_ARM)
    #define MDAOPUS_ARM
#endif

#ifndef MDAOPUS_ASSERT
#include <assert.h>
#define MDAOPUS_ASSERT(expression)           assert(expression)
#endif
#ifndef MDAOPUS_MALLOC
#define MDAOPUS_MALLOC(sz)                   malloc((sz))
#endif
#ifndef MDAOPUS_REALLOC
#define MDAOPUS_REALLOC(p, sz)               realloc((p), (sz))
#endif
#ifndef MDAOPUS_FREE
#define MDAOPUS_FREE(p)                      free((p))
#endif
#ifndef MDAOPUS_COPY_MEMORY
#define MDAOPUS_COPY_MEMORY(dst, src, sz)    memcpy((dst), (src), (sz))
#endif
#ifndef MDAOPUS_MOVE_MEMORY
#define MDAOPUS_MOVE_MEMORY(dst, src, sz)    memmove((dst), (src), (sz))
#endif
#ifndef MDAOPUS_ZERO_MEMORY
#define MDAOPUS_ZERO_MEMORY(p, sz)           memset((p), 0, (sz))
#endif
#ifndef MDAOPUS_ZERO_OBJECT
#define MDAOPUS_ZERO_OBJECT(p)               MDAOPUS_ZERO_MEMORY((p), sizeof(*(p)))
#endif

#ifndef MDAOPUS_MIN
#define MDAOPUS_MIN(x, y)                    (((x) < (y)) ? (x) : (y))
#endif
#ifndef MDAOPUS_MAX
#define MDAOPUS_MAX(x, y)                    (((x) > (y)) ? (x) : (y))
#endif
#ifndef MDAOPUS_CLAMP
#define MDAOPUS_CLAMP(x, lo, hi)             (MDAOPUS_MAX(lo, MDAOPUS_MIN(x, hi)))
#endif
#ifndef MDAOPUS_COUNTOF
#define MDAOPUS_COUNTOF(p)                   (sizeof(p) / sizeof((p)[0]))
#endif
#ifndef MDAOPUS_ABS
#define MDAOPUS_ABS(x)                       (((x) > 0) ? (x) : -(x))
#endif

#define MDAOPUS_PI 3.14159265358979323846



/************************************************************************************************************************************************************
*************************************************************************************************************************************************************

Bit twiddling helpers.

*************************************************************************************************************************************************************
************************************************************************************************************************************************************/
/* Number of bits needed to represent x: ilog(0) = 0, ilog(1) = 1, ilog(255) = 8. */
static MDAOPUS_INLINE mdaopus_uint32 mdaopus_ilog(mdaopus_uint32 x)
{
    mdaopus_uint32 n = 0;
    while (x != 0) {
        x >>= 1;
        n += 1;
    }
    return n;
}

/* Integer square root: the largest y with y*y <= x. */
static mdaopus_uint32 mdaopus_isqrt32(mdaopus_uint32 x)
{
    mdaopus_uint32 y = 0;
    mdaopus_uint32 bit = (mdaopus_uint32)1 << 30;
    while (bit > x) {
        bit >>= 2;
    }
    while (bit != 0) {
        if (x >= y + bit) {
            x -= y + bit;
            y = (y >> 1) + bit;
        } else {
            y >>= 1;
        }
        bit >>= 2;
    }
    return y;
}

static MDAOPUS_INLINE mdaopus_int32 mdaopus_clamp_i32(mdaopus_int32 lo, mdaopus_int32 x, mdaopus_int32 hi)
{
    return (x < lo) ? lo : ((x > hi) ? hi : x);
}

static MDAOPUS_INLINE mdaopus_int32 mdaopus_min_i32(mdaopus_int32 a, mdaopus_int32 b) { return (a < b) ? a : b; }
static MDAOPUS_INLINE mdaopus_int32 mdaopus_max_i32(mdaopus_int32 a, mdaopus_int32 b) { return (a > b) ? a : b; }
static MDAOPUS_INLINE mdaopus_int32 mdaopus_abs_i32(mdaopus_int32 a) { return (a < 0) ? -a : a; }
static MDAOPUS_INLINE float mdaopus_clamp_f32(float lo, float x, float hi) { return (x < lo) ? lo : ((x > hi) ? hi : x); }
static MDAOPUS_INLINE float mdaopus_min_f32(float a, float b) { return (a < b) ? a : b; }
static MDAOPUS_INLINE float mdaopus_max_f32(float a, float b) { return (a > b) ? a : b; }

/* sign(x) as defined in RFC 6716 Section 1.1.4: -1, 0 or 1. */
static MDAOPUS_INLINE mdaopus_int32 mdaopus_sign_i32(mdaopus_int32 x)
{
    return (x > 0) - (x < 0);
}

/* Saturating conversion to 16 bits. */
static MDAOPUS_INLINE mdaopus_int16 mdaopus_saturate_i16(mdaopus_int32 x)
{
    return (mdaopus_int16)mdaopus_clamp_i32(-32768, x, 32767);
}

/* Fixed-point multiply: (a*b) >> shift with a 64-bit intermediate. */

/* Fixed-point multiply with rounding: (a*b + (1 << (shift-1))) >> shift with a 64-bit intermediate. */

/* Arithmetic shift right with rounding to nearest. */

/************************************************************************************************************************************************************
*************************************************************************************************************************************************************

Range Decoder (RFC 6716 Section 4.1)

The range decoder reads range coded symbols from the front of the frame and "raw bits" from the back. All arithmetic is
bit-exact integer arithmetic as the specification requires.

*************************************************************************************************************************************************************
************************************************************************************************************************************************************/
typedef struct
{
    const mdaopus_uint8* pData;
    mdaopus_uint32 dataSize;         /* Size of the frame as seen by the range coder. Can be reduced for redundancy (Section 4.5.1.3). */
    mdaopus_uint32 frontPos;         /* Next byte to be read by the range coder. */
    mdaopus_uint32 backPos;          /* Bytes at or beyond this position have been consumed as raw bits. */
    mdaopus_uint32 rawWindow;        /* Raw bits read from the back but not yet returned. */
    mdaopus_uint32 rawWindowBits;    /* Number of valid bits in rawWindow. */
    mdaopus_uint32 rng;              /* Section 4.1: the size of the current range. */
    mdaopus_uint32 val;              /* Section 4.1: distance from the high end of the range to the coded value, minus one. */
    mdaopus_uint32 totalBits;        /* Section 4.1.6: nbits_total. */
    mdaopus_uint8  leftoverBit;      /* Section 4.1.2.1: the low bit of the last byte read, used as the high bit of the next symbol. */
} mdaopus_range_decoder;

#define MDAOPUS_RANGE_MIN    ((mdaopus_uint32)1 << 23)   /* Renormalize while rng <= 2**23. */
#define MDAOPUS_VAL_MASK     0x7FFFFFFF

static mdaopus_uint8 mdaopus_range_decoder_read_front(mdaopus_range_decoder* pRD)
{
    /* Section 4.1.2.1: "If no more input bytes remain, it uses zero bits instead." */
    if (pRD->frontPos < pRD->dataSize) {
        return pRD->pData[pRD->frontPos++];
    }
    return 0;
}

/* Section 4.1.2.1: renormalization. */
static void mdaopus_range_decoder_normalize(mdaopus_range_decoder* pRD)
{
    while (pRD->rng <= MDAOPUS_RANGE_MIN) {
        mdaopus_uint8 b;
        mdaopus_uint32 sym;

        pRD->rng <<= 8;
        b = mdaopus_range_decoder_read_front(pRD);
        sym = ((mdaopus_uint32)pRD->leftoverBit << 7) | (b >> 1);   /* The leftover bit on top of the top 7 bits of the new byte. */
        pRD->leftoverBit = (mdaopus_uint8)(b & 1);
        pRD->val = ((pRD->val << 8) + (255 - sym)) & MDAOPUS_VAL_MASK;
        pRD->totalBits += 8;
    }
}

/* Section 4.1.1: initialization. */
static void mdaopus_range_decoder_init(mdaopus_range_decoder* pRD, const mdaopus_uint8* pData, mdaopus_uint32 dataSize)
{
    mdaopus_uint8 b0;

    pRD->pData         = pData;
    pRD->dataSize      = dataSize;
    pRD->frontPos      = 0;
    pRD->backPos       = dataSize;
    pRD->rawWindow     = 0;
    pRD->rawWindowBits = 0;

    b0 = mdaopus_range_decoder_read_front(pRD);
    pRD->rng         = 128;
    pRD->val         = 127 - (b0 >> 1);
    pRD->leftoverBit = (mdaopus_uint8)(b0 & 1);
    pRD->totalBits   = 9;   /* Section 4.1.6: nbits_total starts at 9 just before the initial renormalization. */
    mdaopus_range_decoder_normalize(pRD);
}

/* Section 4.1.2, first step: fs = ft - min(val/(rng/ft) + 1, ft). */
static mdaopus_uint32 mdaopus_range_decoder_decode(mdaopus_range_decoder* pRD, mdaopus_uint32 ft)
{
    mdaopus_uint32 q = pRD->rng / ft;
    mdaopus_uint32 t = pRD->val / q + 1;
    if (t > ft) {
        t = ft;
    }
    return ft - t;
}

/* Section 4.1.2, second step: update the state with the tuple (fl, fh, ft) of the identified symbol. */
static void mdaopus_range_decoder_update(mdaopus_range_decoder* pRD, mdaopus_uint32 fl, mdaopus_uint32 fh, mdaopus_uint32 ft)
{
    mdaopus_uint32 q = pRD->rng / ft;
    pRD->val -= q * (ft - fh);
    if (fl > 0) {
        pRD->rng = q * (fh - fl);
    } else {
        pRD->rng -= q * (ft - fh);
    }
    mdaopus_range_decoder_normalize(pRD);
}

/* Section 4.1.3.2: decodes one bit whose probability of being 1 is 1/(1 << logp). */
static mdaopus_uint32 mdaopus_range_decoder_decode_bit(mdaopus_range_decoder* pRD, mdaopus_uint32 logp)
{
    mdaopus_uint32 ft = (mdaopus_uint32)1 << logp;
    mdaopus_uint32 fs = mdaopus_range_decoder_decode(pRD, ft);
    if (fs < ft - 1) {
        mdaopus_range_decoder_update(pRD, 0, ft - 1, ft);
        return 0;
    } else {
        mdaopus_range_decoder_update(pRD, ft - 1, ft, ft);
        return 1;
    }
}

/* Section 4.1.3.3: decodes one symbol from an inverse CDF table over (1 << ftb). The table ends with a 0. */
static mdaopus_uint32 mdaopus_range_decoder_decode_icdf(mdaopus_range_decoder* pRD, const mdaopus_uint8* pICDF, mdaopus_uint32 ftb)
{
    mdaopus_uint32 ft = (mdaopus_uint32)1 << ftb;
    mdaopus_uint32 fs = mdaopus_range_decoder_decode(pRD, ft);
    mdaopus_uint32 k = 0;
    mdaopus_uint32 fl = 0;
    mdaopus_uint32 fh;

    for (;;) {
        fh = ft - pICDF[k];
        if (fs < fh) {
            break;
        }
        fl = fh;
        k += 1;
    }

    mdaopus_range_decoder_update(pRD, fl, fh, ft);
    return k;
}

/* Section 4.1.4: raw bits are packed starting at the least significant bit of the last byte. */
static mdaopus_uint32 mdaopus_range_decoder_decode_raw_bits(mdaopus_range_decoder* pRD, mdaopus_uint32 bitCount)
{
    mdaopus_uint32 result;

    MDAOPUS_ASSERT(bitCount <= 25);

    while (pRD->rawWindowBits < bitCount) {
        mdaopus_uint32 b = 0;
        if (pRD->backPos > 0) {
            pRD->backPos -= 1;
            b = pRD->pData[pRD->backPos];
        }
        pRD->rawWindow |= b << pRD->rawWindowBits;
        pRD->rawWindowBits += 8;
    }

    result = pRD->rawWindow & (((mdaopus_uint32)1 << bitCount) - 1);
    pRD->rawWindow >>= bitCount;
    pRD->rawWindowBits -= bitCount;
    pRD->totalBits += bitCount;
    return result;
}

/* Section 4.1.5: decodes a uniformly distributed integer in [0, ft). ft may be up to 2**32 - 1. */
static mdaopus_uint32 mdaopus_range_decoder_decode_uint(mdaopus_range_decoder* pRD, mdaopus_uint32 ft)
{
    mdaopus_uint32 ftb;
    mdaopus_uint32 t;

    MDAOPUS_ASSERT(ft > 1);
    ft -= 1;
    ftb = mdaopus_ilog(ft);
    if (ftb > 8) {
        mdaopus_uint32 ftHigh = (ft >> (ftb - 8)) + 1;
        t = mdaopus_range_decoder_decode(pRD, ftHigh);
        mdaopus_range_decoder_update(pRD, t, t + 1, ftHigh);
        t = (t << (ftb - 8)) | mdaopus_range_decoder_decode_raw_bits(pRD, ftb - 8);
        if (t > ft) {
            t = ft;     /* Corrupt frame. Section 4.1.5 allows saturating. */
        }
        return t;
    } else {
        ft += 1;
        t = mdaopus_range_decoder_decode(pRD, ft);
        mdaopus_range_decoder_update(pRD, t, t + 1, ft);
        return t;
    }
}

/* Section 4.1.6.1: whole number of bits used so far (an upper bound). */
static mdaopus_uint32 mdaopus_range_decoder_tell(const mdaopus_range_decoder* pRD)
{
    return pRD->totalBits - mdaopus_ilog(pRD->rng);
}

/* Section 4.1.6.2: bits used so far in 1/8 bit units. */
static mdaopus_uint32 mdaopus_range_decoder_tell_frac(const mdaopus_range_decoder* pRD)
{
    mdaopus_uint32 lg = mdaopus_ilog(pRD->rng);
    mdaopus_uint32 rQ15 = pRD->rng >> (lg - 16);
    int i;
    for (i = 0; i < 3; i += 1) {
        mdaopus_uint32 bit;
        rQ15 = (rQ15 * rQ15) >> 15;
        bit = rQ15 >> 16;
        lg = 2*lg + bit;
        rQ15 >>= bit;
    }
    return pRD->totalBits*8 - lg;
}

/* Section 4.5.1.3: the redundant CELT frame takes the last bytes of the frame away from the range coder. */
static void mdaopus_range_decoder_shrink(mdaopus_range_decoder* pRD, mdaopus_uint32 newSize)
{
    MDAOPUS_ASSERT(newSize <= pRD->dataSize);
    MDAOPUS_ASSERT(pRD->rawWindowBits == 0);
    pRD->dataSize = newSize;
    pRD->backPos  = newSize;
}

/* Section 6: the final range coder state used to check conformance. */
static mdaopus_uint32 mdaopus_range_decoder_final_range(const mdaopus_range_decoder* pRD)
{
    return pRD->rng;
}

/* SILK tables, transcribed from the tables of RFC 6716 Section 4.2. PDFs are stored as inverse CDFs over 256
   (Section 4.1.3.3): icdf[k] = 256 - fl[k+1]. Where a PDF starts with zero-probability symbols those are
   dropped and the matching _OFFSET must be added to the decoded value. */

/* RFC 6716 Table 4 */
static const mdaopus_uint8 mdaopus_silk_lbrr_flags_40ms_icdf[3] = {
    203, 150, 0,
};

#define MDAOPUS_SILK_LBRR_FLAGS_40MS_OFFSET 1

/* RFC 6716 Table 4 */
static const mdaopus_uint8 mdaopus_silk_lbrr_flags_60ms_icdf[7] = {
    215, 195, 166, 125, 110, 82, 0,
};

#define MDAOPUS_SILK_LBRR_FLAGS_60MS_OFFSET 1

/* RFC 6716 Table 6 */
static const mdaopus_uint8 mdaopus_silk_stereo_weight_stage1_icdf[25] = {
    249, 247, 246, 245, 244, 234, 210, 202, 201, 200, 197, 174, 82, 59, 56, 55,
    54, 46, 22, 12, 11, 10, 9, 7, 0,
};

/* RFC 6716 Table 6 */
static const mdaopus_uint8 mdaopus_silk_stereo_weight_stage2_icdf[3] = {
    171, 85, 0,
};

/* RFC 6716 Table 6 */
static const mdaopus_uint8 mdaopus_silk_stereo_weight_stage3_icdf[5] = {
    205, 154, 102, 51, 0,
};

/* RFC 6716 Table 7 */
static const mdaopus_int16 mdaopus_silk_stereo_weights_Q13[16] = {
    -13732, -10050, -8266, -7526, -6500, -5000, -2950, -820, 820, 2950, 5000, 6500, 7526, 8266, 10050, 13732,
};

/* RFC 6716 Table 8 */
static const mdaopus_uint8 mdaopus_silk_mid_only_icdf[2] = {
    64, 0,
};

/* RFC 6716 Table 9 */
static const mdaopus_uint8 mdaopus_silk_frame_type_inactive_icdf[2] = {
    230, 0,
};

/* RFC 6716 Table 9 */
static const mdaopus_uint8 mdaopus_silk_frame_type_active_icdf[4] = {
    232, 158, 10, 0,
};

#define MDAOPUS_SILK_FRAME_TYPE_ACTIVE_OFFSET 2

/* RFC 6716 Table 11, indexed by signal type (inactive, unvoiced, voiced) */
static const mdaopus_uint8 mdaopus_silk_gain_msb_icdf[3][8] = {
    { 224, 112, 44, 15, 3, 2, 1, 0 },
    { 254, 237, 192, 132, 70, 23, 4, 0 },
    { 255, 252, 226, 155, 61, 11, 2, 0 },
};

/* RFC 6716 Table 12 */
static const mdaopus_uint8 mdaopus_silk_gain_lsb_icdf[8] = {
    224, 192, 160, 128, 96, 64, 32, 0,
};

/* RFC 6716 Table 13 */
static const mdaopus_uint8 mdaopus_silk_gain_delta_icdf[41] = {
    250, 245, 234, 203, 71, 50, 42, 38, 35, 33, 31, 29, 28, 27, 26, 25,
    24, 23, 22, 21, 20, 19, 18, 17, 16, 15, 14, 13, 12, 11, 10, 9,
    8, 7, 6, 5, 4, 3, 2, 1, 0,
};

/* RFC 6716 Table 14: [0]=NB/MB unvoiced [1]=NB/MB voiced [2]=WB unvoiced [3]=WB voiced */
static const mdaopus_uint8 mdaopus_silk_lsf_stage1_icdf[4][32] = {
    {
        212, 178, 148, 129, 108, 96, 85, 82, 79, 77, 61, 59, 57, 56, 51, 49,
        48, 45, 42, 41, 40, 38, 36, 34, 31, 30, 21, 12, 10, 3, 1, 0,
    },
    {
        255, 245, 244, 236, 233, 225, 217, 203, 190, 176, 175, 161, 149, 136, 125, 114,
        102, 91, 81, 71, 60, 52, 43, 35, 28, 20, 19, 18, 12, 11, 5, 0,
    },
    {
        225, 204, 201, 184, 183, 175, 158, 154, 153, 135, 119, 115, 113, 110, 109, 99,
        98, 95, 79, 68, 52, 50, 48, 45, 43, 32, 31, 27, 18, 10, 3, 0,
    },
    {
        255, 251, 235, 230, 212, 201, 196, 182, 167, 166, 163, 151, 138, 124, 110, 104,
        90, 78, 76, 70, 69, 57, 45, 34, 24, 21, 11, 6, 5, 4, 3, 0,
    },
};

/* RFC 6716 Table 15, codebooks a..h */
static const mdaopus_uint8 mdaopus_silk_lsf_stage2_nbmb_icdf[8][9] = {
    { 255, 254, 253, 238, 14, 3, 2, 1, 0 },
    { 255, 254, 252, 218, 35, 3, 2, 1, 0 },
    { 255, 254, 250, 208, 59, 4, 2, 1, 0 },
    { 255, 254, 246, 194, 71, 10, 2, 1, 0 },
    { 255, 252, 236, 183, 82, 8, 2, 1, 0 },
    { 255, 252, 235, 180, 90, 17, 2, 1, 0 },
    { 255, 248, 224, 171, 97, 30, 4, 1, 0 },
    { 255, 254, 236, 173, 95, 37, 7, 1, 0 },
};

/* RFC 6716 Table 16, codebooks i..p */
static const mdaopus_uint8 mdaopus_silk_lsf_stage2_wb_icdf[8][9] = {
    { 255, 254, 253, 244, 12, 3, 2, 1, 0 },
    { 255, 254, 252, 224, 38, 3, 2, 1, 0 },
    { 255, 254, 251, 209, 57, 4, 2, 1, 0 },
    { 255, 254, 244, 195, 69, 4, 2, 1, 0 },
    { 255, 251, 232, 184, 84, 7, 2, 1, 0 },
    { 255, 254, 240, 186, 86, 14, 2, 1, 0 },
    { 255, 254, 239, 178, 91, 30, 5, 1, 0 },
    { 255, 248, 227, 177, 100, 19, 2, 1, 0 },
};

/* RFC 6716 Table 17 (a..h as 0..7) */
static const mdaopus_uint8 mdaopus_silk_lsf_stage2_select_nbmb[32][10] = {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 1, 3, 1, 2, 2, 1, 2, 1, 1, 1 },
    { 2, 1, 1, 1, 1, 1, 1, 1, 1, 1 },
    { 1, 2, 2, 2, 2, 1, 2, 1, 1, 1 },
    { 2, 3, 3, 3, 3, 2, 2, 2, 2, 2 },
    { 0, 5, 3, 3, 2, 2, 2, 2, 1, 1 },
    { 0, 2, 2, 2, 2, 2, 2, 2, 2, 1 },
    { 2, 3, 6, 4, 4, 4, 5, 4, 5, 5 },
    { 2, 4, 5, 5, 4, 5, 4, 6, 4, 4 },
    { 2, 4, 4, 7, 4, 5, 4, 5, 5, 4 },
    { 4, 3, 3, 3, 2, 3, 2, 2, 2, 2 },
    { 1, 5, 5, 6, 4, 5, 4, 5, 5, 5 },
    { 2, 7, 4, 6, 5, 5, 5, 5, 5, 5 },
    { 2, 7, 5, 5, 5, 5, 5, 6, 5, 4 },
    { 3, 3, 5, 4, 4, 5, 4, 5, 4, 4 },
    { 2, 3, 3, 5, 5, 4, 4, 4, 4, 4 },
    { 2, 4, 4, 6, 4, 5, 4, 5, 5, 5 },
    { 2, 5, 4, 6, 5, 5, 5, 4, 5, 4 },
    { 2, 7, 4, 5, 4, 5, 4, 5, 5, 5 },
    { 2, 5, 4, 6, 7, 6, 5, 6, 5, 4 },
    { 3, 6, 7, 4, 6, 5, 5, 6, 4, 5 },
    { 2, 7, 6, 4, 4, 4, 5, 4, 5, 5 },
    { 4, 5, 5, 4, 6, 6, 5, 6, 5, 4 },
    { 2, 5, 5, 6, 5, 6, 4, 6, 4, 4 },
    { 4, 5, 5, 5, 3, 7, 4, 5, 5, 4 },
    { 2, 3, 4, 5, 5, 6, 4, 5, 5, 4 },
    { 2, 3, 2, 3, 3, 4, 2, 3, 3, 3 },
    { 1, 1, 2, 2, 2, 2, 2, 3, 2, 2 },
    { 4, 5, 5, 6, 6, 6, 5, 6, 4, 5 },
    { 3, 5, 5, 4, 4, 4, 4, 3, 3, 2 },
    { 2, 5, 3, 7, 5, 5, 4, 4, 5, 4 },
    { 4, 4, 5, 4, 5, 6, 5, 6, 5, 4 },
};

/* RFC 6716 Table 18 (i..p as 0..7) */
static const mdaopus_uint8 mdaopus_silk_lsf_stage2_select_wb[32][16] = {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 2, 3, 3, 3, 3, 3, 2, 2, 2, 2, 2, 1, 1, 1, 0, 3 },
    { 2, 5, 5, 3, 7, 4, 4, 5, 2, 5, 4, 5, 5, 4, 3, 3 },
    { 0, 2, 1, 2, 2, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 1 },
    { 0, 6, 5, 4, 6, 4, 7, 5, 4, 4, 4, 5, 5, 4, 4, 3 },
    { 0, 3, 5, 5, 4, 3, 3, 5, 3, 3, 3, 3, 3, 3, 2, 4 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 2, 6, 3, 7, 2, 5, 3, 4, 5, 5, 4, 3, 3, 2, 3 },
    { 0, 6, 2, 6, 6, 4, 5, 4, 6, 5, 4, 4, 5, 3, 3, 3 },
    { 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 },
    { 2, 2, 3, 4, 5, 3, 3, 3, 3, 3, 3, 3, 2, 2, 1, 3 },
    { 2, 2, 3, 3, 4, 3, 3, 3, 3, 3, 3, 3, 3, 2, 1, 3 },
    { 3, 4, 4, 4, 6, 4, 4, 5, 3, 5, 4, 4, 5, 4, 3, 4 },
    { 0, 6, 4, 5, 4, 7, 5, 2, 6, 5, 7, 4, 4, 3, 5, 3 },
    { 0, 1, 0, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 0 },
    { 1, 6, 5, 7, 5, 4, 5, 3, 4, 5, 4, 4, 4, 3, 3, 4 },
    { 1, 3, 3, 4, 4, 3, 3, 5, 2, 3, 3, 5, 5, 5, 3, 4 },
    { 2, 3, 3, 2, 2, 2, 3, 2, 1, 2, 1, 2, 1, 1, 1, 4 },
    { 0, 2, 3, 5, 3, 3, 2, 2, 2, 1, 1, 0, 0, 0, 0, 0 },
    { 3, 4, 3, 5, 3, 3, 2, 2, 1, 1, 1, 1, 1, 2, 2, 4 },
    { 2, 6, 3, 7, 7, 4, 5, 4, 5, 3, 5, 3, 3, 2, 3, 3 },
    { 2, 3, 5, 6, 6, 3, 5, 3, 4, 4, 3, 3, 3, 3, 2, 4 },
    { 1, 3, 3, 4, 4, 4, 4, 3, 5, 5, 5, 3, 1, 1, 1, 1 },
    { 2, 5, 3, 6, 6, 4, 7, 4, 4, 5, 3, 4, 4, 3, 3, 3 },
    { 0, 6, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 6, 6, 3, 5, 2, 5, 5, 3, 4, 4, 7, 7, 4, 4, 4 },
    { 3, 3, 7, 3, 5, 4, 3, 3, 3, 2, 2, 3, 3, 3, 2, 3 },
    { 0, 0, 1, 0, 0, 0, 2, 1, 2, 1, 1, 2, 2, 2, 1, 1 },
    { 0, 3, 2, 5, 3, 3, 2, 3, 2, 1, 0, 0, 1, 0, 0, 1 },
    { 3, 5, 5, 4, 7, 5, 3, 3, 2, 3, 2, 2, 1, 0, 1, 0 },
    { 2, 3, 5, 3, 4, 3, 3, 3, 2, 1, 2, 6, 4, 0, 0, 0 },
};

/* RFC 6716 Table 19 */
static const mdaopus_uint8 mdaopus_silk_lsf_extension_icdf[7] = {
    100, 40, 16, 7, 3, 1, 0,
};

/* RFC 6716 Table 20 columns A and B */
static const mdaopus_uint8 mdaopus_silk_lsf_pred_weights_nbmb_Q8[2][9] = {
    { 179, 138, 140, 148, 151, 149, 153, 151, 163 },
    { 116, 67, 82, 59, 92, 72, 100, 89, 92 },
};

/* RFC 6716 Table 20 columns C and D */
static const mdaopus_uint8 mdaopus_silk_lsf_pred_weights_wb_Q8[2][15] = {
    { 175, 148, 160, 176, 178, 173, 174, 164, 177, 174, 196, 182, 198, 192, 182 },
    { 68, 62, 66, 60, 72, 117, 85, 90, 118, 136, 151, 142, 160, 142, 155 },
};

/* RFC 6716 Table 21 (A=0, B=1) */
static const mdaopus_uint8 mdaopus_silk_lsf_pred_select_nbmb[32][9] = {
    { 0, 1, 0, 0, 0, 0, 0, 0, 0 },
    { 1, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 1, 1, 1, 0, 0, 0, 0, 1, 0 },
    { 0, 1, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 1, 0, 0, 0, 0, 0, 0, 0 },
    { 1, 0, 1, 1, 0, 0, 0, 1, 0 },
    { 0, 1, 1, 0, 0, 1, 1, 0, 0 },
    { 0, 0, 1, 1, 0, 1, 0, 1, 1 },
    { 0, 0, 1, 1, 0, 0, 1, 1, 1 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 1, 0, 1, 1, 1, 1, 1, 0 },
    { 0, 1, 0, 1, 1, 1, 1, 1, 0 },
    { 0, 1, 1, 1, 1, 1, 1, 1, 0 },
    { 1, 0, 1, 1, 0, 1, 1, 1, 1 },
    { 0, 1, 1, 1, 1, 1, 0, 1, 0 },
    { 0, 0, 1, 1, 0, 1, 0, 1, 0 },
    { 0, 0, 1, 1, 1, 0, 1, 1, 1 },
    { 0, 1, 1, 0, 0, 1, 1, 1, 0 },
    { 0, 0, 0, 1, 1, 1, 0, 1, 0 },
    { 0, 1, 1, 0, 0, 1, 0, 1, 0 },
    { 0, 1, 1, 0, 0, 0, 1, 1, 0 },
    { 0, 0, 0, 0, 0, 1, 1, 1, 1 },
    { 0, 0, 1, 1, 0, 0, 0, 1, 1 },
    { 0, 0, 0, 1, 0, 1, 1, 1, 1 },
    { 0, 1, 1, 1, 1, 1, 1, 1, 0 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 0, 1, 0, 1, 1, 0, 1, 0 },
    { 1, 0, 0, 1, 0, 0, 0, 0, 0 },
    { 0, 0, 0, 1, 1, 0, 1, 0, 1 },
    { 1, 0, 1, 1, 0, 1, 1, 1, 1 },
};

/* RFC 6716 Table 22 (C=0, D=1) */
static const mdaopus_uint8 mdaopus_silk_lsf_pred_select_wb[32][15] = {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 0, 1, 0, 0, 1, 1, 1, 0, 1, 1, 1, 1, 0, 0 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0 },
    { 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 1, 1, 1, 1, 0 },
    { 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0 },
    { 0, 1, 1, 0, 0, 0, 1, 0, 1, 1, 1, 0, 1, 0, 1 },
    { 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 1, 1, 1, 1 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 },
    { 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 0, 1, 0, 1, 1, 1, 1, 1, 1, 1, 0, 1, 0, 0 },
    { 0, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 0 },
    { 0, 0, 0, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1, 0, 0 },
    { 0, 1, 0, 0, 0, 1, 1, 0, 1, 1, 1, 0, 1, 1, 1 },
    { 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0 },
    { 0, 1, 1, 0, 1, 0, 1, 1, 1, 1, 1, 0, 1, 0, 0 },
    { 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 1, 1, 1, 0, 0 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 1, 0 },
    { 0, 0, 1, 1, 1, 1, 0, 1, 1, 0, 0, 1, 1, 0, 0 },
    { 0, 1, 1, 0, 1, 0, 1, 0, 1, 0, 0, 0, 0, 1, 0 },
    { 0, 0, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1, 1, 1, 1 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 },
    { 0, 1, 1, 0, 0, 0, 1, 1, 0, 0, 1, 1, 1, 1, 1 },
    { 0, 0, 0, 0, 0, 1, 0, 1, 1, 1, 1, 0, 1, 1, 1 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 },
    { 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0 },
    { 0, 0, 1, 0, 0, 1, 1, 1, 0, 0, 1, 0, 0, 1, 0 },
};

/* RFC 6716 Table 23 */
static const mdaopus_uint8 mdaopus_silk_lsf_codebook_nbmb_Q8[32][10] = {
    { 12, 35, 60, 83, 108, 132, 157, 180, 206, 228 },
    { 15, 32, 55, 77, 101, 125, 151, 175, 201, 225 },
    { 19, 42, 66, 89, 114, 137, 162, 184, 209, 230 },
    { 12, 25, 50, 72, 97, 120, 147, 172, 200, 223 },
    { 26, 44, 69, 90, 114, 135, 159, 180, 205, 225 },
    { 13, 22, 53, 80, 106, 130, 156, 180, 205, 228 },
    { 15, 25, 44, 64, 90, 115, 142, 168, 196, 222 },
    { 19, 24, 62, 82, 100, 120, 145, 168, 190, 214 },
    { 22, 31, 50, 79, 103, 120, 151, 170, 203, 227 },
    { 21, 29, 45, 65, 106, 124, 150, 171, 196, 224 },
    { 30, 49, 75, 97, 121, 142, 165, 186, 209, 229 },
    { 19, 25, 52, 70, 93, 116, 143, 166, 192, 219 },
    { 26, 34, 62, 75, 97, 118, 145, 167, 194, 217 },
    { 25, 33, 56, 70, 91, 113, 143, 165, 196, 223 },
    { 21, 34, 51, 72, 97, 117, 145, 171, 196, 222 },
    { 20, 29, 50, 67, 90, 117, 144, 168, 197, 221 },
    { 22, 31, 48, 66, 95, 117, 146, 168, 196, 222 },
    { 24, 33, 51, 77, 116, 134, 158, 180, 200, 224 },
    { 21, 28, 70, 87, 106, 124, 149, 170, 194, 217 },
    { 26, 33, 53, 64, 83, 117, 152, 173, 204, 225 },
    { 27, 34, 65, 95, 108, 129, 155, 174, 210, 225 },
    { 20, 26, 72, 99, 113, 131, 154, 176, 200, 219 },
    { 34, 43, 61, 78, 93, 114, 155, 177, 205, 229 },
    { 23, 29, 54, 97, 124, 138, 163, 179, 209, 229 },
    { 30, 38, 56, 89, 118, 129, 158, 178, 200, 231 },
    { 21, 29, 49, 63, 85, 111, 142, 163, 193, 222 },
    { 27, 48, 77, 103, 133, 158, 179, 196, 215, 232 },
    { 29, 47, 74, 99, 124, 151, 176, 198, 220, 237 },
    { 33, 42, 61, 76, 93, 121, 155, 174, 207, 225 },
    { 29, 53, 87, 112, 136, 154, 170, 188, 208, 227 },
    { 24, 30, 52, 84, 131, 150, 166, 186, 203, 229 },
    { 37, 48, 64, 84, 104, 118, 156, 177, 201, 230 },
};

/* RFC 6716 Table 24 */
static const mdaopus_uint8 mdaopus_silk_lsf_codebook_wb_Q8[32][16] = {
    { 7, 23, 38, 54, 69, 85, 100, 116, 131, 147, 162, 178, 193, 208, 223, 239 },
    { 13, 25, 41, 55, 69, 83, 98, 112, 127, 142, 157, 171, 187, 203, 220, 236 },
    { 15, 21, 34, 51, 61, 78, 92, 106, 126, 136, 152, 167, 185, 205, 225, 240 },
    { 10, 21, 36, 50, 63, 79, 95, 110, 126, 141, 157, 173, 189, 205, 221, 237 },
    { 17, 20, 37, 51, 59, 78, 89, 107, 123, 134, 150, 164, 184, 205, 224, 240 },
    { 10, 15, 32, 51, 67, 81, 96, 112, 129, 142, 158, 173, 189, 204, 220, 236 },
    { 8, 21, 37, 51, 65, 79, 98, 113, 126, 138, 155, 168, 179, 192, 209, 218 },
    { 12, 15, 34, 55, 63, 78, 87, 108, 118, 131, 148, 167, 185, 203, 219, 236 },
    { 16, 19, 32, 36, 56, 79, 91, 108, 118, 136, 154, 171, 186, 204, 220, 237 },
    { 11, 28, 43, 58, 74, 89, 105, 120, 135, 150, 165, 180, 196, 211, 226, 241 },
    { 6, 16, 33, 46, 60, 75, 92, 107, 123, 137, 156, 169, 185, 199, 214, 225 },
    { 11, 19, 30, 44, 57, 74, 89, 105, 121, 135, 152, 169, 186, 202, 218, 234 },
    { 12, 19, 29, 46, 57, 71, 88, 100, 120, 132, 148, 165, 182, 199, 216, 233 },
    { 17, 23, 35, 46, 56, 77, 92, 106, 123, 134, 152, 167, 185, 204, 222, 237 },
    { 14, 17, 45, 53, 63, 75, 89, 107, 115, 132, 151, 171, 188, 206, 221, 240 },
    { 9, 16, 29, 40, 56, 71, 88, 103, 119, 137, 154, 171, 189, 205, 222, 237 },
    { 16, 19, 36, 48, 57, 76, 87, 105, 118, 132, 150, 167, 185, 202, 218, 236 },
    { 12, 17, 29, 54, 71, 81, 94, 104, 126, 136, 149, 164, 182, 201, 221, 237 },
    { 15, 28, 47, 62, 79, 97, 115, 129, 142, 155, 168, 180, 194, 208, 223, 238 },
    { 8, 14, 30, 45, 62, 78, 94, 111, 127, 143, 159, 175, 192, 207, 223, 239 },
    { 17, 30, 49, 62, 79, 92, 107, 119, 132, 145, 160, 174, 190, 204, 220, 235 },
    { 14, 19, 36, 45, 61, 76, 91, 108, 121, 138, 154, 172, 189, 205, 222, 238 },
    { 12, 18, 31, 45, 60, 76, 91, 107, 123, 138, 154, 171, 187, 204, 221, 236 },
    { 13, 17, 31, 43, 53, 70, 83, 103, 114, 131, 149, 167, 185, 203, 220, 237 },
    { 17, 22, 35, 42, 58, 78, 93, 110, 125, 139, 155, 170, 188, 206, 224, 240 },
    { 8, 15, 34, 50, 67, 83, 99, 115, 131, 146, 162, 178, 193, 209, 224, 239 },
    { 13, 16, 41, 66, 73, 86, 95, 111, 128, 137, 150, 163, 183, 206, 225, 241 },
    { 17, 25, 37, 52, 63, 75, 92, 102, 119, 132, 144, 160, 175, 191, 212, 231 },
    { 19, 31, 49, 65, 83, 100, 117, 133, 147, 161, 174, 187, 200, 213, 227, 242 },
    { 18, 31, 52, 68, 88, 103, 117, 126, 138, 149, 163, 177, 192, 207, 223, 239 },
    { 16, 29, 47, 61, 76, 90, 106, 119, 133, 147, 161, 176, 193, 209, 224, 240 },
    { 15, 21, 35, 50, 61, 73, 86, 97, 110, 119, 129, 141, 175, 198, 218, 237 },
};

/* RFC 6716 Table 25, NB and MB */
static const mdaopus_int16 mdaopus_silk_lsf_min_spacing_nbmb_Q15[11] = {
    250, 3, 6, 3, 3, 3, 4, 3, 3, 3, 461,
};

/* RFC 6716 Table 25, WB */
static const mdaopus_int16 mdaopus_silk_lsf_min_spacing_wb_Q15[17] = {
    100, 3, 40, 3, 3, 3, 5, 14, 14, 10, 11, 3, 8, 9, 7, 3,
    347,
};

/* RFC 6716 Table 26 */
static const mdaopus_uint8 mdaopus_silk_lsf_interpolation_icdf[5] = {
    243, 221, 192, 181, 0,
};

/* RFC 6716 Table 27, NB and MB */
static const mdaopus_uint8 mdaopus_silk_lsf_ordering_nbmb[10] = {
    0, 9, 6, 3, 4, 5, 8, 1, 2, 7,
};

/* RFC 6716 Table 27, WB */
static const mdaopus_uint8 mdaopus_silk_lsf_ordering_wb[16] = {
    0, 15, 8, 7, 4, 11, 12, 3, 2, 13, 10, 5, 6, 9, 14, 1,
};

/* RFC 6716 Table 28 */
static const mdaopus_int16 mdaopus_silk_lsf_cos_Q12[129] = {
    4096, 4095, 4091, 4085, 4076, 4065, 4052, 4036, 4017, 3997, 3973, 3948, 3920, 3889, 3857, 3822,
    3784, 3745, 3703, 3659, 3613, 3564, 3513, 3461, 3406, 3349, 3290, 3229, 3166, 3102, 3035, 2967,
    2896, 2824, 2751, 2676, 2599, 2520, 2440, 2359, 2276, 2191, 2106, 2019, 1931, 1842, 1751, 1660,
    1568, 1474, 1380, 1285, 1189, 1093, 995, 897, 799, 700, 601, 501, 401, 301, 201, 101,
    0, -101, -201, -301, -401, -501, -601, -700, -799, -897, -995, -1093, -1189, -1285, -1380, -1474,
    -1568, -1660, -1751, -1842, -1931, -2019, -2106, -2191, -2276, -2359, -2440, -2520, -2599, -2676, -2751, -2824,
    -2896, -2967, -3035, -3102, -3166, -3229, -3290, -3349, -3406, -3461, -3513, -3564, -3613, -3659, -3703, -3745,
    -3784, -3822, -3857, -3889, -3920, -3948, -3973, -3997, -4017, -4036, -4052, -4065, -4076, -4085, -4091, -4095,
    -4096,
};

/* RFC 6716 Table 29 */
static const mdaopus_uint8 mdaopus_silk_pitch_lag_high_icdf[32] = {
    253, 250, 244, 233, 212, 182, 150, 131, 120, 110, 98, 85, 72, 60, 49, 40,
    32, 25, 19, 15, 13, 11, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0,
};

/* RFC 6716 Table 30 */
static const mdaopus_uint8 mdaopus_silk_pitch_lag_low_nb_icdf[4] = {
    192, 128, 64, 0,
};

/* RFC 6716 Table 30 */
static const mdaopus_uint8 mdaopus_silk_pitch_lag_low_mb_icdf[6] = {
    213, 171, 128, 85, 43, 0,
};

/* RFC 6716 Table 30 */
static const mdaopus_uint8 mdaopus_silk_pitch_lag_low_wb_icdf[8] = {
    224, 192, 160, 128, 96, 64, 32, 0,
};

/* RFC 6716 Table 30, "Scale" for NB, MB, WB */
static const mdaopus_uint8 mdaopus_silk_pitch_lag_scale[3] = {
    4, 6, 8,
};

/* RFC 6716 Table 30, "Minimum Lag" */
static const mdaopus_int16 mdaopus_silk_pitch_lag_min[3] = {
    16, 24, 32,
};

/* RFC 6716 Table 30, "Maximum Lag" */
static const mdaopus_int16 mdaopus_silk_pitch_lag_max[3] = {
    144, 216, 288,
};

/* RFC 6716 Table 31 */
static const mdaopus_uint8 mdaopus_silk_pitch_lag_delta_icdf[21] = {
    210, 208, 206, 203, 199, 193, 183, 168, 142, 104, 74, 52, 37, 27, 20, 14,
    10, 6, 4, 2, 0,
};

/* RFC 6716 Table 32 */
static const mdaopus_uint8 mdaopus_silk_pitch_contour_nb_10ms_icdf[3] = {
    113, 63, 0,
};

/* RFC 6716 Table 32 */
static const mdaopus_uint8 mdaopus_silk_pitch_contour_nb_20ms_icdf[11] = {
    188, 176, 155, 138, 119, 97, 67, 43, 26, 10, 0,
};

/* RFC 6716 Table 32 */
static const mdaopus_uint8 mdaopus_silk_pitch_contour_mbwb_10ms_icdf[12] = {
    165, 119, 80, 61, 47, 35, 27, 20, 14, 9, 4, 0,
};

/* RFC 6716 Table 32 */
static const mdaopus_uint8 mdaopus_silk_pitch_contour_mbwb_20ms_icdf[34] = {
    223, 201, 183, 167, 152, 138, 124, 111, 98, 88, 79, 70, 62, 56, 50, 44,
    39, 35, 31, 27, 24, 21, 18, 16, 14, 12, 10, 8, 6, 4, 3, 2,
    1, 0,
};

/* RFC 6716 Table 33 */
static const mdaopus_int8 mdaopus_silk_pitch_contour_nb_10ms[3][2] = {
    { 0, 0 },
    { 1, 0 },
    { 0, 1 },
};

/* RFC 6716 Table 34 */
static const mdaopus_int8 mdaopus_silk_pitch_contour_nb_20ms[11][4] = {
    { 0, 0, 0, 0 },
    { 2, 1, 0, -1 },
    { -1, 0, 1, 2 },
    { -1, 0, 0, 1 },
    { -1, 0, 0, 0 },
    { 0, 0, 0, 1 },
    { 0, 0, 1, 1 },
    { 1, 1, 0, 0 },
    { 1, 0, 0, 0 },
    { 0, 0, 0, -1 },
    { 1, 0, 0, -1 },
};

/* RFC 6716 Table 35 */
static const mdaopus_int8 mdaopus_silk_pitch_contour_mbwb_10ms[12][2] = {
    { 0, 0 },
    { 0, 1 },
    { 1, 0 },
    { -1, 1 },
    { 1, -1 },
    { -1, 2 },
    { 2, -1 },
    { -2, 2 },
    { 2, -2 },
    { -2, 3 },
    { 3, -2 },
    { -3, 3 },
};

/* RFC 6716 Table 36 */
static const mdaopus_int8 mdaopus_silk_pitch_contour_mbwb_20ms[34][4] = {
    { 0, 0, 0, 0 },
    { 0, 0, 1, 1 },
    { 1, 1, 0, 0 },
    { -1, 0, 0, 0 },
    { 0, 0, 0, 1 },
    { 1, 0, 0, 0 },
    { -1, 0, 0, 1 },
    { 0, 0, 0, -1 },
    { -1, 0, 1, 2 },
    { 1, 0, 0, -1 },
    { -2, -1, 1, 2 },
    { 2, 1, 0, -1 },
    { -2, 0, 0, 2 },
    { -2, 0, 1, 3 },
    { 2, 1, -1, -2 },
    { -3, -1, 1, 3 },
    { 2, 0, 0, -2 },
    { 3, 1, 0, -2 },
    { -3, -1, 2, 4 },
    { -4, -1, 1, 4 },
    { 3, 1, -1, -3 },
    { -4, -1, 2, 5 },
    { 4, 2, -1, -3 },
    { 4, 1, -1, -4 },
    { -5, -1, 2, 6 },
    { 5, 2, -1, -4 },
    { -6, -2, 2, 6 },
    { -5, -2, 2, 5 },
    { 6, 2, -1, -5 },
    { -7, -2, 3, 8 },
    { 6, 2, -2, -6 },
    { 5, 2, -2, -5 },
    { 8, 3, -2, -7 },
    { -9, -3, 3, 9 },
};

/* RFC 6716 Table 37 */
static const mdaopus_uint8 mdaopus_silk_ltp_periodicity_icdf[3] = {
    179, 99, 0,
};

/* RFC 6716 Table 38 */
static const mdaopus_uint8 mdaopus_silk_ltp_filter_index_icdf_0[8] = {
    71, 56, 43, 30, 21, 12, 6, 0,
};

/* RFC 6716 Table 38 */
static const mdaopus_uint8 mdaopus_silk_ltp_filter_index_icdf_1[16] = {
    199, 165, 144, 124, 109, 96, 84, 71, 61, 51, 42, 32, 23, 15, 8, 0,
};

/* RFC 6716 Table 38 */
static const mdaopus_uint8 mdaopus_silk_ltp_filter_index_icdf_2[32] = {
    241, 225, 211, 199, 187, 175, 164, 153, 142, 132, 123, 114, 105, 96, 88, 80,
    72, 64, 57, 50, 44, 38, 33, 29, 24, 20, 16, 12, 9, 5, 2, 0,
};

/* RFC 6716 Table 39 */
static const mdaopus_int8 mdaopus_silk_ltp_filter_0_Q7[8][5] = {
    { 4, 6, 24, 7, 5 },
    { 0, 0, 2, 0, 0 },
    { 12, 28, 41, 13, -4 },
    { -9, 15, 42, 25, 14 },
    { 1, -2, 62, 41, -9 },
    { -10, 37, 65, -4, 3 },
    { -6, 4, 66, 7, -8 },
    { 16, 14, 38, -3, 33 },
};

/* RFC 6716 Table 40 */
static const mdaopus_int8 mdaopus_silk_ltp_filter_1_Q7[16][5] = {
    { 13, 22, 39, 23, 12 },
    { -1, 36, 64, 27, -6 },
    { -7, 10, 55, 43, 17 },
    { 1, 1, 8, 1, 1 },
    { 6, -11, 74, 53, -9 },
    { -12, 55, 76, -12, 8 },
    { -3, 3, 93, 27, -4 },
    { 26, 39, 59, 3, -8 },
    { 2, 0, 77, 11, 9 },
    { -8, 22, 44, -6, 7 },
    { 40, 9, 26, 3, 9 },
    { -7, 20, 101, -7, 4 },
    { 3, -8, 42, 26, 0 },
    { -15, 33, 68, 2, 23 },
    { -2, 55, 46, -2, 15 },
    { 3, -1, 21, 16, 41 },
};

/* RFC 6716 Table 41 */
static const mdaopus_int8 mdaopus_silk_ltp_filter_2_Q7[32][5] = {
    { -6, 27, 61, 39, 5 },
    { -11, 42, 88, 4, 1 },
    { -2, 60, 65, 6, -4 },
    { -1, -5, 73, 56, 1 },
    { -9, 19, 94, 29, -9 },
    { 0, 12, 99, 6, 4 },
    { 8, -19, 102, 46, -13 },
    { 3, 2, 13, 3, 2 },
    { 9, -21, 84, 72, -18 },
    { -11, 46, 104, -22, 8 },
    { 18, 38, 48, 23, 0 },
    { -16, 70, 83, -21, 11 },
    { 5, -11, 117, 22, -8 },
    { -6, 23, 117, -12, 3 },
    { 3, -8, 95, 28, 4 },
    { -10, 15, 77, 60, -15 },
    { -1, 4, 124, 2, -4 },
    { 3, 38, 84, 24, -25 },
    { 2, 13, 42, 13, 31 },
    { 21, -4, 56, 46, -1 },
    { -1, 35, 79, -13, 19 },
    { -7, 65, 88, -9, -14 },
    { 20, 4, 81, 49, -29 },
    { 20, 0, 75, 3, -17 },
    { 5, -9, 44, 92, -8 },
    { 1, -3, 22, 69, 31 },
    { -6, 95, 41, -12, 5 },
    { 39, 67, 16, -4, 1 },
    { 0, -6, 120, 55, -36 },
    { -13, 44, 122, 4, -24 },
    { 81, 5, 11, 3, 7 },
    { 2, 0, 9, 10, 88 },
};

/* RFC 6716 Table 42 */
static const mdaopus_uint8 mdaopus_silk_ltp_scaling_icdf[3] = {
    128, 64, 0,
};

/* RFC 6716 Section 4.2.7.6.3 */
static const mdaopus_int16 mdaopus_silk_ltp_scale_Q14[3] = {
    15565, 12288, 8192,
};

/* RFC 6716 Table 43 */
static const mdaopus_uint8 mdaopus_silk_lcg_seed_icdf[4] = {
    192, 128, 64, 0,
};

/* RFC 6716 Table 45: [0]=inactive or unvoiced [1]=voiced */
static const mdaopus_uint8 mdaopus_silk_rate_level_icdf[2][9] = {
    { 241, 190, 178, 132, 87, 74, 41, 14, 0 },
    { 223, 193, 157, 140, 106, 57, 39, 18, 0 },
};

/* RFC 6716 Table 46, indexed by rate level 0..10 */
static const mdaopus_uint8 mdaopus_silk_pulse_count_icdf[11][18] = {
    {
        125, 51, 26, 18, 15, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2,
        1, 0,
    },
    {
        198, 105, 45, 22, 15, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2,
        1, 0,
    },
    {
        213, 162, 116, 83, 59, 43, 32, 24, 18, 15, 12, 9, 7, 6, 5, 3,
        2, 0,
    },
    {
        239, 187, 116, 59, 28, 16, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2,
        1, 0,
    },
    {
        250, 229, 188, 135, 86, 51, 30, 19, 13, 10, 8, 6, 5, 4, 3, 2,
        1, 0,
    },
    {
        249, 235, 213, 185, 156, 128, 103, 83, 66, 53, 42, 33, 26, 21, 17, 13,
        10, 0,
    },
    {
        254, 249, 235, 206, 164, 118, 77, 46, 27, 16, 10, 7, 5, 4, 3, 2,
        1, 0,
    },
    {
        255, 253, 249, 239, 220, 191, 156, 119, 85, 57, 37, 23, 15, 10, 6, 4,
        2, 0,
    },
    {
        255, 253, 251, 246, 237, 223, 203, 179, 152, 124, 98, 75, 55, 40, 29, 21,
        15, 0,
    },
    {
        255, 254, 253, 247, 220, 162, 106, 67, 42, 28, 18, 12, 9, 6, 4, 3,
        2, 0,
    },
    {
        254, 253, 247, 220, 162, 106, 67, 42, 28, 18, 12, 9, 6, 4, 3, 2,
        0, 0,
    },
};

/* RFC 6716 Table 47: 16-sample partitions, indexed by pulse count - 1 */
static const mdaopus_uint8 mdaopus_silk_pulse_split_16_icdf[16][17] = {
    {
        130, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        200, 58, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        231, 130, 26, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        244, 184, 76, 12, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        249, 214, 130, 43, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        252, 232, 173, 87, 24, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        253, 241, 203, 131, 56, 14, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        254, 246, 221, 167, 94, 35, 8, 1, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        254, 249, 232, 193, 130, 65, 23, 5, 1, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        255, 251, 239, 211, 162, 99, 45, 15, 4, 1, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        255, 251, 243, 223, 186, 131, 74, 33, 11, 3, 1, 0, 0, 0, 0, 0,
        0,
    },
    {
        255, 252, 245, 230, 202, 158, 105, 57, 24, 8, 2, 1, 0, 0, 0, 0,
        0,
    },
    {
        255, 253, 247, 235, 214, 179, 132, 84, 44, 19, 7, 2, 1, 0, 0, 0,
        0,
    },
    {
        255, 254, 250, 240, 223, 196, 159, 112, 69, 36, 15, 6, 2, 1, 0, 0,
        0,
    },
    {
        255, 254, 253, 245, 231, 209, 176, 136, 93, 55, 27, 11, 3, 2, 1, 0,
        0,
    },
    {
        255, 254, 253, 252, 239, 221, 194, 158, 117, 76, 42, 18, 4, 3, 2, 1,
        0,
    },
};

/* RFC 6716 Table 48: 8-sample partitions, indexed by pulse count - 1 */
static const mdaopus_uint8 mdaopus_silk_pulse_split_8_icdf[16][17] = {
    {
        129, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        203, 54, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        234, 129, 23, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        245, 184, 73, 10, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        250, 215, 129, 41, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        252, 232, 173, 86, 24, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        253, 240, 200, 129, 56, 15, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        253, 244, 217, 164, 94, 38, 10, 1, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        253, 245, 226, 189, 132, 71, 27, 7, 1, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        253, 246, 231, 203, 159, 105, 56, 23, 6, 1, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        255, 248, 235, 213, 179, 133, 85, 47, 19, 5, 1, 0, 0, 0, 0, 0,
        0,
    },
    {
        255, 254, 243, 221, 194, 159, 117, 70, 37, 12, 2, 1, 0, 0, 0, 0,
        0,
    },
    {
        255, 254, 248, 234, 208, 171, 128, 85, 48, 22, 8, 2, 1, 0, 0, 0,
        0,
    },
    {
        255, 254, 250, 240, 220, 189, 149, 107, 67, 36, 16, 6, 2, 1, 0, 0,
        0,
    },
    {
        255, 254, 251, 243, 227, 201, 166, 128, 90, 55, 29, 13, 5, 2, 1, 0,
        0,
    },
    {
        255, 254, 252, 246, 234, 213, 183, 147, 109, 73, 43, 22, 10, 4, 2, 1,
        0,
    },
};

/* RFC 6716 Table 49: 4-sample partitions, indexed by pulse count - 1 */
static const mdaopus_uint8 mdaopus_silk_pulse_split_4_icdf[16][17] = {
    {
        129, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        207, 50, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        236, 129, 20, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        245, 185, 72, 10, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        249, 213, 129, 42, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        250, 226, 169, 87, 27, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        251, 233, 194, 130, 62, 20, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        250, 236, 207, 160, 99, 47, 17, 3, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        255, 240, 217, 182, 131, 81, 41, 11, 1, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        255, 254, 233, 201, 159, 107, 61, 20, 2, 1, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        255, 249, 233, 206, 170, 128, 86, 50, 23, 7, 1, 0, 0, 0, 0, 0,
        0,
    },
    {
        255, 250, 238, 217, 186, 148, 108, 70, 39, 18, 6, 1, 0, 0, 0, 0,
        0,
    },
    {
        255, 252, 243, 226, 200, 166, 128, 90, 56, 30, 13, 4, 1, 0, 0, 0,
        0,
    },
    {
        255, 252, 245, 231, 209, 180, 146, 110, 76, 47, 25, 11, 4, 1, 0, 0,
        0,
    },
    {
        255, 253, 248, 237, 219, 194, 163, 128, 93, 62, 37, 19, 8, 3, 1, 0,
        0,
    },
    {
        255, 254, 250, 241, 226, 205, 177, 145, 111, 79, 51, 30, 15, 6, 2, 1,
        0,
    },
};

/* RFC 6716 Table 50: 2-sample partitions, indexed by pulse count - 1 */
static const mdaopus_uint8 mdaopus_silk_pulse_split_2_icdf[16][17] = {
    {
        128, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        214, 42, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        235, 128, 21, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        244, 184, 72, 11, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        248, 214, 128, 42, 7, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        248, 225, 170, 80, 25, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        251, 236, 198, 126, 54, 18, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        250, 238, 211, 159, 82, 35, 15, 5, 0, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        250, 231, 203, 168, 128, 88, 53, 25, 6, 0, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        252, 238, 216, 185, 148, 108, 71, 40, 18, 4, 0, 0, 0, 0, 0, 0,
        0,
    },
    {
        253, 243, 225, 199, 166, 128, 90, 57, 31, 13, 3, 0, 0, 0, 0, 0,
        0,
    },
    {
        254, 246, 233, 212, 183, 147, 109, 73, 44, 23, 10, 2, 0, 0, 0, 0,
        0,
    },
    {
        255, 250, 240, 223, 198, 166, 128, 90, 58, 33, 16, 6, 1, 0, 0, 0,
        0,
    },
    {
        255, 251, 244, 231, 210, 181, 146, 110, 75, 46, 25, 12, 5, 1, 0, 0,
        0,
    },
    {
        255, 253, 248, 238, 221, 196, 164, 128, 92, 60, 35, 18, 8, 3, 1, 0,
        0,
    },
    {
        255, 253, 249, 242, 229, 208, 180, 146, 110, 76, 48, 27, 14, 7, 3, 1,
        0,
    },
};

/* RFC 6716 Table 51 */
static const mdaopus_uint8 mdaopus_silk_lsb_icdf[2] = {
    120, 0,
};

/* RFC 6716 Table 52: [signal type][quantization offset type][min(pulse count, 6)] */
static const mdaopus_uint8 mdaopus_silk_sign_icdf[3][2][7][2] = {
    {
        {
            { 254, 0 },
            { 49, 0 },
            { 67, 0 },
            { 77, 0 },
            { 82, 0 },
            { 93, 0 },
            { 99, 0 },
        },
        {
            { 198, 0 },
            { 11, 0 },
            { 18, 0 },
            { 24, 0 },
            { 31, 0 },
            { 36, 0 },
            { 45, 0 },
        },
    },
    {
        {
            { 255, 0 },
            { 46, 0 },
            { 66, 0 },
            { 78, 0 },
            { 87, 0 },
            { 94, 0 },
            { 104, 0 },
        },
        {
            { 208, 0 },
            { 14, 0 },
            { 21, 0 },
            { 32, 0 },
            { 42, 0 },
            { 51, 0 },
            { 66, 0 },
        },
    },
    {
        {
            { 255, 0 },
            { 94, 0 },
            { 104, 0 },
            { 109, 0 },
            { 112, 0 },
            { 115, 0 },
            { 118, 0 },
        },
        {
            { 248, 0 },
            { 53, 0 },
            { 69, 0 },
            { 80, 0 },
            { 88, 0 },
            { 95, 0 },
            { 102, 0 },
        },
    },
};

/* RFC 6716 Table 53: [signal type][quantization offset type] */
static const mdaopus_int32 mdaopus_silk_quant_offset_Q23[3][2] = {
    { 25, 60 },
    { 25, 60 },
    { 8, 25 },
};

/* SILK resampler filters (RFC 6716 Section 4.2.9 leaves the resampler to the implementation), generated by
   tools/design_resampler.py. Output sample q*R + phase is the dot product of coef[bw][phase][0..taps-1] with the
   input samples q + offset[bw][phase] + 0..taps-1. The conformance test of RFC 6716 (opus_compare) requires the
   decoder output to be aligned in time with the reference decoder to within a sample or two, and the reference
   resampler has a frequency dependent group delay (the delay of Table 54 at low frequencies, several samples
   more near the band edge), so these filters are weighted least-squares fits to the response of the reference
   decoder's resampler as measured from outside by sending an impulse through it (see
   tools/measure_reference_resampler.c and tools/reference_resampler_response_*.txt). No code or coefficient
   tables of the reference implementation were used. */
static const mdaopus_int8 mdaopus_silk_resampler_offset[3][MDAOPUS_SILK_RESAMPLER_MAX_FACTOR] = {
    { -50, -50, -49, -49, -49, -49 },  /* NB */
    { -54, -54, -53, -53, 0, 0 },  /* MB */
    { -57, -56, -56, 0, 0, 0 },  /* WB */
};

static const mdaopus_int32 mdaopus_silk_resampler_tap_count[3] = { 48, 48, 48 };

static const float mdaopus_silk_resampler_coef[3][MDAOPUS_SILK_RESAMPLER_MAX_FACTOR][MDAOPUS_SILK_RESAMPLER_MAX_TAPS] = {
    {   /* NB: group delay +0.08, +0.89, +4.13 input samples beyond the Table 54 delay at F/fs = 0.1, 0.3, 0.45; response -0.0, 0.0, -0.0, -3.1, -58.4, -77.9 dB at F/fs = 0.1, 0.3, 0.45, 0.5, 0.6, 1.0 */
        {
            8.572197330e-05f, -2.509852034e-04f, 3.343762123e-04f, -4.136737988e-04f, 4.906517547e-04f, -5.640426613e-04f, 6.953321304e-04f, -8.219596210e-04f,
            9.448477897e-04f, -1.128128158e-03f, 1.311195493e-03f, -1.558119032e-03f, 1.807272208e-03f, -2.183587913e-03f, 2.561262695e-03f, -2.939039527e-03f,
            3.503177748e-03f, -4.127997031e-03f, 4.876020492e-03f, -5.747998476e-03f, 6.807591173e-03f, -8.055944801e-03f, 9.431244846e-03f, -1.118335739e-02f,
            1.318646536e-02f, -1.550173034e-02f, 1.837776786e-02f, -2.162628525e-02f, 2.549725660e-02f, -3.005412143e-02f, 3.548595524e-02f, -4.185699547e-02f,
            4.935596726e-02f, -5.823308785e-02f, 6.854990698e-02f, -8.080435685e-02f, 9.493150267e-02f, -1.112416018e-01f, 1.294210528e-01f, -1.487203521e-01f,
            1.659545997e-01f, -1.728786923e-01f, 1.485007426e-01f, -4.183491588e-02f, -2.490321346e-01f, 7.617770609e-01f, 4.288945793e-01f, 3.738909357e-02f,
        },
        {
            5.766429594e-05f, -2.152456319e-04f, 2.773614663e-04f, -3.461653570e-04f, 3.562908944e-04f, -4.295895615e-04f, 5.635422230e-04f, -6.315624465e-04f,
            7.581244843e-04f, -8.813321156e-04f, 1.065067101e-03f, -1.248557817e-03f, 1.433298857e-03f, -1.745101079e-03f, 2.058968368e-03f, -2.436596483e-03f,
            2.876767321e-03f, -3.378308299e-03f, 4.003017348e-03f, -4.688453732e-03f, 5.497864227e-03f, -6.557408980e-03f, 7.680788794e-03f, -9.118635952e-03f,
            1.068340713e-02f, -1.262418719e-02f, 1.487712355e-02f, -1.756580508e-02f, 2.068935041e-02f, -2.431024555e-02f, 2.861691568e-02f, -3.361103282e-02f,
            3.948190381e-02f, -4.623090325e-02f, 5.392087878e-02f, -6.261341577e-02f, 7.205655415e-02f, -8.181029421e-02f, 9.087244295e-02f, -9.699203594e-02f,
            9.548263574e-02f, -7.634808100e-02f, 1.953317671e-02f, 1.135751784e-01f, -3.743999116e-01f, 6.685821309e-01f, 5.371258331e-01f, 6.519577272e-02f,
        },
        {
            -1.385173911e-04f, 1.726196429e-04f, -1.643369966e-04f, 1.657939903e-04f, -2.349010589e-04f, 3.058067657e-04f, -3.133481101e-04f, 3.806957417e-04f,
            -5.071304257e-04f, 5.680500872e-04f, -6.271482942e-04f, 7.484903505e-04f, -9.334916377e-04f, 1.057987149e-03f, -1.246936476e-03f, 1.499573493e-03f,
            -1.752220132e-03f, 2.066211214e-03f, -2.440870606e-03f, 2.876254459e-03f, -3.373135297e-03f, 3.995204798e-03f, -4.743646547e-03f, 5.556675291e-03f,
            -6.559185323e-03f, 7.687806659e-03f, -9.128590946e-03f, 1.069263296e-02f, -1.250396779e-02f, 1.468753407e-02f, -1.711932991e-02f, 1.986357337e-02f,
            -2.292221392e-02f, 2.610929002e-02f, -2.923781067e-02f, 3.193200515e-02f, -3.331500529e-02f, 3.175941218e-02f, -2.451314947e-02f, 6.513020771e-03f,
            3.155178715e-02f, -1.051766002e-01f, 2.367288844e-01f, -4.326411761e-01f, 5.234453372e-01f, 6.411210409e-01f, 1.061617495e-01f, 1.339272941e-03f,
        },
        {
            -7.279366971e-05f, 1.498585554e-05f, 7.656012162e-06f, -1.651869407e-05f, 7.949124193e-05f, -7.489238076e-05f, 6.810796812e-05f, -6.166331813e-05f,
            5.737658536e-05f, -5.607291996e-05f, 5.752416544e-05f, -1.231515543e-04f, 1.265137195e-04f, -1.287512824e-04f, 1.915710968e-04f, -1.900133270e-04f,
            2.498033610e-04f, -2.471415523e-04f, 3.081416418e-04f, -3.709844966e-04f, 4.356049255e-04f, -5.637021095e-04f, 6.290738297e-04f, -7.554824510e-04f,
            8.797161642e-04f, -1.126822180e-03f, 1.310242000e-03f, -1.556405890e-03f, 1.929310951e-03f, -2.367475214e-03f, 3.058437539e-03f, -3.938736028e-03f,
            5.194040702e-03f, -7.009750938e-03f, 9.884122448e-03f, -1.419147648e-02f, 2.111983969e-02f, -3.210848536e-02f, 4.997221003e-02f, -7.896304813e-02f,
            1.258942077e-01f, -1.995770567e-01f, 3.061343839e-01f, -4.176947590e-01f, 3.381090357e-01f, 7.282698270e-01f, 1.628330667e-01f, 3.974753150e-03f,
        },
        {
            -2.719155061e-06f, -1.426158362e-04f, 1.744826205e-04f, -2.542690310e-04f, 3.248945643e-04f, -3.261885590e-04f, 3.853108049e-04f, -4.421681391e-04f,
            5.615485958e-04f, -6.202378923e-04f, 7.440773538e-04f, -8.704450088e-04f, 1.060866637e-03f, -1.251476232e-03f, 1.503472848e-03f, -1.753616904e-03f,
            2.064414230e-03f, -2.436609783e-03f, 2.871370016e-03f, -3.369829856e-03f, 3.995140660e-03f, -4.684742640e-03f, 5.500317766e-03f, -6.503096578e-03f,
            7.691833346e-03f, -9.128261105e-03f, 1.074995546e-02f, -1.274529827e-02f, 1.511579590e-02f, -1.786303123e-02f, 2.123803279e-02f, -2.530341760e-02f,
            3.030816226e-02f, -3.643787705e-02f, 4.425276264e-02f, -5.412594214e-02f, 6.711893747e-02f, -8.441967182e-02f, 1.080297991e-01f, -1.407642504e-01f,
            1.858755550e-01f, -2.451784004e-01f, 3.109256962e-01f, -3.348773756e-01f, 1.313837701e-01f, 7.853279337e-01f, 2.365167976e-01f, 9.537086688e-03f,
        },
        {
            8.777076235e-05f, -2.489724482e-04f, 2.809028148e-04f, -3.639638079e-04f, 4.400028087e-04f, -5.096933051e-04f, 6.362633428e-04f, -7.586518617e-04f,
            8.788315461e-04f, -9.988811089e-04f, 1.182961462e-03f, -1.431946355e-03f, 1.683272575e-03f, -1.998542549e-03f, 2.313959436e-03f, -2.753257347e-03f,
            3.253221577e-03f, -3.813878773e-03f, 4.498460960e-03f, -5.308134522e-03f, 6.244036648e-03f, -7.369320183e-03f, 8.683906622e-03f, -1.031194631e-02f,
            1.212717638e-02f, -1.431577178e-02f, 1.693943006e-02f, -1.999819836e-02f, 2.361798843e-02f, -2.786284649e-02f, 3.298438335e-02f, -3.904625262e-02f,
            4.629859543e-02f, -5.492791321e-02f, 6.543219292e-02f, -7.812155836e-02f, 9.368138904e-02f, -1.127980984e-01f, 1.364095209e-01f, -1.653925056e-01f,
            1.995627165e-01f, -2.345495574e-01f, 2.534221099e-01f, -2.011938798e-01f, -7.279008600e-02f, 7.994795977e-01f, 3.264069281e-01f, 1.982783711e-02f,
        },
    },
    {   /* MB: group delay +0.08, +0.89, +4.13 input samples beyond the Table 54 delay at F/fs = 0.1, 0.3, 0.45; response -0.0, 0.0, -0.0, -3.1, -60.2, -74.1 dB at F/fs = 0.1, 0.3, 0.45, 0.5, 0.6, 1.0 */
        {
            1.359040631e-04f, -2.531858845e-04f, 3.459765152e-04f, -4.336491053e-04f, 5.141232543e-04f, -5.851529231e-04f, 7.090573375e-04f, -8.255603845e-04f,
            9.386131925e-04f, -1.115182594e-03f, 1.296428776e-03f, -1.546595184e-03f, 1.802623356e-03f, -2.186922752e-03f, 2.570921735e-03f, -2.951277031e-03f,
            3.513521641e-03f, -4.132809335e-03f, 4.873746506e-03f, -5.739669162e-03f, 6.796421065e-03f, -8.046165381e-03f, 9.426582701e-03f, -1.118569510e-02f,
            1.319513556e-02f, -1.551372124e-02f, 1.838877141e-02f, -2.163222405e-02f, 2.549579228e-02f, -3.004558483e-02f, 3.547337097e-02f, -4.184514561e-02f,
            4.934978732e-02f, -5.823591025e-02f, 6.856214103e-02f, -8.082309247e-02f, 9.495119186e-02f, -1.112556971e-01f, 1.294240970e-01f, -1.487099182e-01f,
            1.659324484e-01f, -1.728507769e-01f, 1.484759589e-01f, -4.182282052e-02f, -2.490238195e-01f, 7.617404296e-01f, 4.290185162e-01f, 3.708188400e-02f,
        },
        {
            4.691882281e-05f, -1.357259482e-04f, 2.039195119e-04f, -2.187727495e-04f, 3.002542453e-04f, -3.803323930e-04f, 4.545491771e-04f, -5.205749962e-04f,
            5.786777615e-04f, -6.939383118e-04f, 8.078398458e-04f, -9.868950679e-04f, 1.108917528e-03f, -1.362087174e-03f, 1.619935484e-03f, -1.879369410e-03f,
            2.261801138e-03f, -2.639484646e-03f, 3.136393237e-03f, -3.691146944e-03f, 4.306567234e-03f, -5.111159385e-03f, 6.045404115e-03f, -7.110623039e-03f,
            8.368454918e-03f, -9.878603676e-03f, 1.163728334e-02f, -1.376600690e-02f, 1.620040998e-02f, -1.900345493e-02f, 2.230291729e-02f, -2.610308088e-02f,
            3.053328525e-02f, -3.559645026e-02f, 4.123043180e-02f, -4.730767567e-02f, 5.351083638e-02f, -5.920919319e-02f, 6.296053025e-02f, -6.226282498e-02f,
            5.193054482e-02f, -2.222003426e-02f, -4.517066052e-02f, 1.808526467e-01f, -4.126255708e-01f, 6.019462527e-01f, 5.904432835e-01f, 8.374918469e-02f,
        },
        {
            -5.369620133e-06f, -2.511074171e-05f, 3.456317871e-05f, -3.035898740e-05f, 8.023014752e-05f, -6.472698142e-05f, 5.153686131e-05f, -4.441173402e-05f,
            4.479991736e-05f, -5.163275600e-05f, 6.185518591e-05f, -1.340277261e-04f, 1.397133479e-04f, -1.395410297e-04f, 1.963041268e-04f, -1.873129183e-04f,
            2.409573291e-04f, -2.355707254e-04f, 2.981552207e-04f, -3.662386828e-04f, 4.378110598e-04f, -5.720261827e-04f, 6.404315866e-04f, -7.656434486e-04f,
            8.848197819e-04f, -1.124793490e-03f, 1.301590178e-03f, -1.544131430e-03f, 1.917911137e-03f, -2.361374564e-03f, 3.060379801e-03f, -3.948679775e-03f,
            5.208983635e-03f, -7.024575546e-03f, 9.893242778e-03f, -1.419076575e-02f, 2.110824807e-02f, -3.208878072e-02f, 4.995059742e-02f, -7.894771603e-02f,
            1.258932250e-01f, -1.995961953e-01f, 3.061754105e-01f, -4.177540928e-01f, 3.381747758e-01f, 7.282286993e-01f, 1.628836449e-01f, 3.554298688e-03f,
        },
        {
            1.092557395e-04f, -2.278968711e-04f, 3.206037627e-04f, -3.364288568e-04f, 4.022746115e-04f, -4.582268751e-04f, 5.708929700e-04f, -6.202099250e-04f,
            7.355972032e-04f, -8.573475864e-04f, 9.858921138e-04f, -1.181846120e-03f, 1.441795661e-03f, -1.699523570e-03f, 2.014757784e-03f, -2.324135996e-03f,
            2.753899232e-03f, -3.244472462e-03f, 3.799360091e-03f, -4.483886884e-03f, 5.299197031e-03f, -6.244310742e-03f, 7.378930399e-03f, -8.761919391e-03f,
            1.032761502e-02f, -1.219943668e-02f, 1.437807566e-02f, -1.699130544e-02f, 2.010562184e-02f, -2.372487733e-02f, 2.816382653e-02f, -3.342231618e-02f,
            3.974754843e-02f, -4.744736572e-02f, 5.689167724e-02f, -6.863910368e-02f, 8.331338103e-02f, -1.021039045e-01f, 1.264529510e-01f, -1.582419039e-01f,
            1.988521473e-01f, -2.468512200e-01f, 2.893057603e-01f, -2.729743384e-01f, 2.744849111e-02f, 7.983926804e-01f, 2.797620648e-01f, 1.353676406e-02f,
        },
        { 0 },
        { 0 },
    },
    {   /* WB: group delay +0.09, +0.90, +4.14 input samples beyond the Table 54 delay at F/fs = 0.1, 0.3, 0.45; response -0.0, 0.0, -0.0, -3.1, -57.8, -77.9 dB at F/fs = 0.1, 0.3, 0.45, 0.5, 0.6, 1.0 */
        {
            2.377908744e-05f, -2.170345134e-04f, 2.984418051e-04f, -3.807255147e-04f, 4.668130367e-04f, -5.531769094e-04f, 6.978768602e-04f, -8.349825811e-04f,
            9.630445475e-04f, -1.145417727e-03f, 1.322447952e-03f, -1.560499344e-03f, 1.800865810e-03f, -2.171130920e-03f, 2.547140385e-03f, -2.927836624e-03f,
            3.498247062e-03f, -4.130505343e-03f, 4.884683777e-03f, -5.759600693e-03f, 6.818075693e-03f, -8.061735488e-03f, 9.430373320e-03f, -1.117602899e-02f,
            1.317496132e-02f, -1.548962216e-02f, 1.836873381e-02f, -2.162294150e-02f, 2.550028344e-02f, -3.006203884e-02f, 3.549555845e-02f, -4.186434546e-02f,
            4.935760190e-02f, -5.822710128e-02f, 6.853658084e-02f, -8.078610154e-02f, 9.491221602e-02f, -1.112255171e-01f, 1.294115159e-01f, -1.487188021e-01f,
            1.659601663e-01f, -1.728885725e-01f, 1.485116085e-01f, -4.184569314e-02f, -2.490163418e-01f, 7.617492792e-01f, 4.288160978e-01f, 3.752401717e-02f,
        },
        {
            -1.634224951e-04f, 1.755294449e-04f, -1.504980013e-04f, 1.419555525e-04f, -2.088155240e-04f, 2.846238552e-04f, -3.020138880e-04f, 3.809200686e-04f,
            -5.172544366e-04f, 5.838157726e-04f, -6.431092048e-04f, 7.596695610e-04f, -9.367988878e-04f, 1.053001309e-03f, -1.235831861e-03f, 1.486294276e-03f,
            -1.741160361e-03f, 2.060813334e-03f, -2.442592370e-03f, 2.884192043e-03f, -3.384398610e-03f, 4.005899806e-03f, -4.750151233e-03f, 5.556796962e-03f,
            -6.552825959e-03f, 7.676973250e-03f, -9.116712310e-03f, 1.068346770e-02f, -1.250037468e-02f, 1.469054483e-02f, -1.712780658e-02f, 1.987451636e-02f,
            -2.293166616e-02f, 2.611355743e-02f, -2.923461821e-02f, 3.192126931e-02f, -3.329900767e-02f, 3.174232830e-02f, -2.450008689e-02f, 6.508903576e-03f,
            3.154310106e-02f, -1.051526766e-01f, 2.366884632e-01f, -4.325848074e-01f, 5.233857185e-01f, 6.410981942e-01f, 1.061565782e-01f, 1.557868650e-03f,
        },
        {
            -7.477557500e-05f, -9.815974959e-05f, 1.477410283e-04f, -2.450971132e-04f, 3.313043578e-04f, -3.434254878e-04f, 4.068009979e-04f, -4.611868370e-04f,
            5.729105265e-04f, -6.215290858e-04f, 7.360447703e-04f, -8.565133392e-04f, 1.045913689e-03f, -1.240283649e-03f, 1.499288440e-03f, -1.757273268e-03f,
            2.074210865e-03f, -2.448983627e-03f, 2.882103304e-03f, -3.375408438e-03f, 3.993835588e-03f, -4.677104395e-03f, 5.488923433e-03f, -6.491670262e-03f,
            7.684026451e-03f, -9.126471036e-03f, 1.075456997e-02f, -1.275456287e-02f, 1.512638378e-02f, -1.787109656e-02f, 2.124041335e-02f, -2.529865278e-02f,
            3.029696689e-02f, -3.642296133e-02f, 4.423800821e-02f, -5.411523178e-02f, 6.711489280e-02f, -8.442273883e-02f, 1.080378573e-01f, -1.407728758e-01f,
            1.858788610e-01f, -2.451702925e-01f, 3.109015914e-01f, -3.348374499e-01f, 1.313414802e-01f, 7.853287464e-01f, 2.364274906e-01f, 9.769018074e-03f,
        },
        { 0 },
        { 0 },
        { 0 },
    },
};

/************************************************************************************************************************************************************
*************************************************************************************************************************************************************

SILK Decoder (RFC 6716 Section 4.2)

The SILK layer runs at 8, 12 or 16 kHz internally. Parameters are decoded with the bit-exact fixed-point arithmetic the
specification prescribes (gains, LSFs, LPC coefficients, excitation), and the frame is then reconstructed in floating
point as described in Section 4.2.7.9, unmixed (Section 4.2.8) and resampled to 48 kHz (Section 4.2.9).

*************************************************************************************************************************************************************
************************************************************************************************************************************************************/
#define MDAOPUS_SILK_ICDF(pRD, table)    mdaopus_range_decoder_decode_icdf((pRD), (table), 8)

/* Section 4.2.7.3, Table 10. */
#define MDAOPUS_SILK_SIGNAL_INACTIVE     0
#define MDAOPUS_SILK_SIGNAL_UNVOICED     1
#define MDAOPUS_SILK_SIGNAL_VOICED       2

/* Bandwidth indices used by the tables. */
#define MDAOPUS_SILK_BANDWIDTH_NB        0
#define MDAOPUS_SILK_BANDWIDTH_MB        1
#define MDAOPUS_SILK_BANDWIDTH_WB        2

typedef struct
{
    mdaopus_int32 signalType;                                /* Section 4.2.7.3 */
    mdaopus_int32 quantOffsetType;                           /* Section 4.2.7.3 */
    mdaopus_int32 gainQ16[MDAOPUS_SILK_MAX_SUBFRAMES];        /* Section 4.2.7.4 */
    mdaopus_int16 lsfQ15[MDAOPUS_SILK_MAX_LPC_ORDER];         /* Section 4.2.7.5, n2_Q15 */
    mdaopus_int32 interpolationFactorQ2;                     /* Section 4.2.7.5.5, 4 when not interpolating */
    mdaopus_int32 pitchLag[MDAOPUS_SILK_MAX_SUBFRAMES];       /* Section 4.2.7.6.1 */
    mdaopus_int8  ltpFilterQ7[MDAOPUS_SILK_MAX_SUBFRAMES][5]; /* Section 4.2.7.6.2 */
    mdaopus_int32 ltpScaleQ14;                               /* Section 4.2.7.6.3 */
    mdaopus_int32 excitationQ23[MDAOPUS_SILK_MAX_FRAME_LENGTH]; /* Section 4.2.7.8.6 */
} mdaopus_silk_frame;

/* Conditions that depend on the position of a SILK frame inside the Opus frame (Sections 4.2.7.1 - 4.2.7.6.3). */
typedef struct
{
    mdaopus_bool32 isStereoPacket;
    mdaopus_bool32 isMidChannel;
    mdaopus_bool32 codeMidOnlyFlag;
    mdaopus_bool32 isActive;             /* VAD flag, or always set for LBRR frames. */
    mdaopus_bool32 previousOfTypeCoded;  /* A SILK frame of the same type for this channel was coded earlier in this Opus frame. */
    mdaopus_bool32 previousOfTypeVoiced;
    mdaopus_bool32 codeLTPScaling;
    mdaopus_bool32 is10ms;
    mdaopus_int32  bandwidth;
} mdaopus_silk_frame_conditions;

static mdaopus_int32 mdaopus_silk_subframe_length(mdaopus_int32 bandwidth)
{
    return 40 + 20*bandwidth;   /* 5 ms at 8, 12 or 16 kHz. */
}

static mdaopus_int32 mdaopus_silk_lpc_order(mdaopus_int32 bandwidth)
{
    return (bandwidth == MDAOPUS_SILK_BANDWIDTH_WB) ? 16 : 10;
}


/* The reference decoder produces 16-bit samples at the SILK rate (the clamped output of each channel, and the
   unmixed left/right signals that go into the resampler). Rounding to the same grid keeps quiet passages, where
   the conformance test weighs every LSB, in step with it. */
static MDAOPUS_INLINE float mdaopus_silk_round16(float x)
{
#ifdef MDAOPUS_NO_ROUND16
    return x;
#else
    return (float)floor(x * 32768.0f + 0.5f) * (1.0f / 32768.0f);
#endif
}

/*
Section 4.2.7.1: Stereo prediction weights.
*/
static void mdaopus_silk_decode_stereo_weights(mdaopus_range_decoder* pRD, mdaopus_int16 pWeightsQ13[2])
{
    mdaopus_int32 n, i0, i1, i2, i3, wi0, wi1, w0, w1;
    const mdaopus_int16* w = mdaopus_silk_stereo_weights_Q13;

    n  = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_stereo_weight_stage1_icdf);
    i0 = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_stereo_weight_stage2_icdf);
    i1 = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_stereo_weight_stage3_icdf);
    i2 = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_stereo_weight_stage2_icdf);
    i3 = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_stereo_weight_stage3_icdf);

    wi0 = i0 + 3*(n / 5);
    wi1 = i2 + 3*(n % 5);

    w1 = w[wi1] + (((w[wi1 + 1] - w[wi1]) * 6554) >> 16) * (2*i3 + 1);
    w0 = w[wi0] + (((w[wi0 + 1] - w[wi0]) * 6554) >> 16) * (2*i1 + 1) - w1;

    pWeightsQ13[0] = (mdaopus_int16)w0;
    pWeightsQ13[1] = (mdaopus_int16)w1;
}


/*
Section 4.2.7.4: Subframe gains.
*/
static mdaopus_int32 mdaopus_silk_log2lin(mdaopus_int32 inLogQ7)
{
    mdaopus_int32 i = inLogQ7 >> 7;
    mdaopus_int32 f = inLogQ7 & 127;
    return (1 << i) + ((((-174 * f * (128 - f)) >> 16) + f) * ((1 << i) >> 7));
}

static void mdaopus_silk_decode_gains(mdaopus_range_decoder* pRD, mdaopus_silk_frame* pFrame, mdaopus_int32 subframeCount, mdaopus_int32 signalType, mdaopus_bool32 independent, mdaopus_int32* pLogGain, mdaopus_bool32 previousGainAvailable)
{
    mdaopus_int32 s;
    for (s = 0; s < subframeCount; s += 1) {
        mdaopus_int32 logGain;
        if (s == 0 && independent) {
            mdaopus_int32 gainIndex = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_gain_msb_icdf[signalType]) * 8;
            gainIndex += (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_gain_lsb_icdf);
            if (previousGainAvailable) {
                logGain = mdaopus_max_i32(gainIndex, *pLogGain - 16);
            } else {
                logGain = gainIndex;
            }
        } else {
            mdaopus_int32 delta = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_gain_delta_icdf);
            logGain = mdaopus_clamp_i32(0, mdaopus_max_i32(2*delta - 16, *pLogGain + delta - 4), 63);
        }
        *pLogGain = logGain;
        pFrame->gainQ16[s] = mdaopus_silk_log2lin(((0x1D1C71 * logGain) >> 16) + 2090);
    }
}


/*
Section 4.2.7.5: Normalized LSF decoding.
*/
static void mdaopus_silk_decode_lsf(mdaopus_range_decoder* pRD, mdaopus_int16* pLSFQ15, mdaopus_int32 bandwidth, mdaopus_int32 signalType)
{
    mdaopus_int32 order = mdaopus_silk_lpc_order(bandwidth);
    mdaopus_bool32 isWB = (bandwidth == MDAOPUS_SILK_BANDWIDTH_WB);
    mdaopus_int32 I1;
    mdaopus_int32 I2[MDAOPUS_SILK_MAX_LPC_ORDER];
    mdaopus_int32 resQ10[MDAOPUS_SILK_MAX_LPC_ORDER];
    const mdaopus_uint8* cb1Q8;
    const mdaopus_uint8* stage2Select;
    const mdaopus_uint8* predSelect;
    const mdaopus_uint8 (*stage2ICDF)[9];
    mdaopus_int32 qstep;
    mdaopus_int32 k;

    /* Section 4.2.7.5.1: stage 1. */
    I1 = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_lsf_stage1_icdf[(isWB ? 2 : 0) + ((signalType == MDAOPUS_SILK_SIGNAL_VOICED) ? 1 : 0)]);

    if (isWB) {
        cb1Q8        = mdaopus_silk_lsf_codebook_wb_Q8[I1];
        stage2Select = mdaopus_silk_lsf_stage2_select_wb[I1];
        stage2ICDF   = mdaopus_silk_lsf_stage2_wb_icdf;
        predSelect   = mdaopus_silk_lsf_pred_select_wb[I1];
        qstep        = 9830;
    } else {
        cb1Q8        = mdaopus_silk_lsf_codebook_nbmb_Q8[I1];
        stage2Select = mdaopus_silk_lsf_stage2_select_nbmb[I1];
        stage2ICDF   = mdaopus_silk_lsf_stage2_nbmb_icdf;
        predSelect   = mdaopus_silk_lsf_pred_select_nbmb[I1];
        qstep        = 11796;
    }

    /* Section 4.2.7.5.2: stage 2 indices, -10 to 10. */
    for (k = 0; k < order; k += 1) {
        mdaopus_int32 v = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, stage2ICDF[stage2Select[k]]) - 4;
        if (v == -4) {
            v -= (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_lsf_extension_icdf);
        } else if (v == 4) {
            v += (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_lsf_extension_icdf);
        }
        I2[k] = v;
    }

    /* Section 4.2.7.5.2: undo the backwards prediction. */
    for (k = order - 1; k >= 0; k -= 1) {
        mdaopus_int32 pred = 0;
        if (k + 1 < order) {
            mdaopus_int32 predQ8 = isWB ? mdaopus_silk_lsf_pred_weights_wb_Q8[predSelect[k]][k] : mdaopus_silk_lsf_pred_weights_nbmb_Q8[predSelect[k]][k];
            pred = (resQ10[k + 1] * predQ8) >> 8;
        }
        resQ10[k] = pred + ((((I2[k] << 10) - mdaopus_sign_i32(I2[k]) * 102) * qstep) >> 16);
    }

    /* Section 4.2.7.5.3: reconstruction with the inverse harmonic mean weights. */
    for (k = 0; k < order; k += 1) {
        mdaopus_int32 prev = (k == 0) ? 0 : cb1Q8[k - 1];
        mdaopus_int32 next = (k + 1 == order) ? 256 : cb1Q8[k + 1];
        mdaopus_int32 w2Q18 = (1024 / (cb1Q8[k] - prev) + 1024 / (next - cb1Q8[k])) << 16;
        mdaopus_int32 i = (mdaopus_int32)mdaopus_ilog((mdaopus_uint32)w2Q18);
        mdaopus_int32 f = (w2Q18 >> (i - 8)) & 127;
        mdaopus_int32 y = ((i & 1) ? 32768 : 46214) >> ((32 - i) >> 1);
        mdaopus_int32 wQ9 = y + ((213 * f * y) >> 16);
        pLSFQ15[k] = (mdaopus_int16)mdaopus_clamp_i32(0, (cb1Q8[k] << 7) + (resQ10[k] << 14) / wQ9, 32767);
    }
}

/*
Section 4.2.7.5.4: Normalized LSF stabilization. Includes the saturation from RFC 8251 Section 7.
*/
static void mdaopus_silk_stabilize_lsf(mdaopus_int16* pLSFQ15, mdaopus_int32 order, mdaopus_int32 bandwidth)
{
    const mdaopus_int16* minDelta = (bandwidth == MDAOPUS_SILK_BANDWIDTH_WB) ? mdaopus_silk_lsf_min_spacing_wb_Q15 : mdaopus_silk_lsf_min_spacing_nbmb_Q15;
    mdaopus_int32 iteration;
    mdaopus_int32 k;

    for (iteration = 0; iteration < 20; iteration += 1) {
        mdaopus_int32 minDiff = 0x7FFFFFFF;
        mdaopus_int32 minIndex = 0;
        mdaopus_int32 i;

        /* Find the pair with the smallest (possibly negative) margin, lowest index on ties. */
        for (i = 0; i <= order; i += 1) {
            mdaopus_int32 lo = (i == 0) ? 0 : pLSFQ15[i - 1];
            mdaopus_int32 hi = (i == order) ? 32768 : pLSFQ15[i];
            mdaopus_int32 diff = hi - lo - minDelta[i];
            if (diff < minDiff) {
                minDiff = diff;
                minIndex = i;
            }
        }

        if (minDiff >= 0) {
            return;
        }

        if (minIndex == 0) {
            pLSFQ15[0] = minDelta[0];
        } else if (minIndex == order) {
            pLSFQ15[order - 1] = (mdaopus_int16)(32768 - minDelta[order]);
        } else {
            mdaopus_int32 minCenterQ15 = minDelta[minIndex] >> 1;
            mdaopus_int32 maxCenterQ15 = 32768 - (minDelta[minIndex] >> 1);
            mdaopus_int32 centerFreqQ15;
            for (k = 0; k < minIndex; k += 1) {
                minCenterQ15 += minDelta[k];
            }
            for (k = minIndex + 1; k <= order; k += 1) {
                maxCenterQ15 -= minDelta[k];
            }
            centerFreqQ15 = mdaopus_clamp_i32(minCenterQ15, (pLSFQ15[minIndex - 1] + pLSFQ15[minIndex] + 1) >> 1, maxCenterQ15);
            pLSFQ15[minIndex - 1] = (mdaopus_int16)(centerFreqQ15 - (minDelta[minIndex] >> 1));
            pLSFQ15[minIndex]     = (mdaopus_int16)(pLSFQ15[minIndex - 1] + minDelta[minIndex]);
        }
    }

    /* Fallback: sort, then enforce the spacing in both directions. */
    for (k = 1; k < order; k += 1) {
        mdaopus_int16 v = pLSFQ15[k];
        mdaopus_int32 j = k;
        while (j > 0 && pLSFQ15[j - 1] > v) {
            pLSFQ15[j] = pLSFQ15[j - 1];
            j -= 1;
        }
        pLSFQ15[j] = v;
    }
    for (k = 0; k < order; k += 1) {
        mdaopus_int32 lo = (k == 0) ? 0 : pLSFQ15[k - 1];
        pLSFQ15[k] = (mdaopus_int16)mdaopus_max_i32(pLSFQ15[k], mdaopus_saturate_i16(lo + minDelta[k]));
    }
    for (k = order - 1; k >= 0; k -= 1) {
        mdaopus_int32 hi = (k + 1 == order) ? 32768 : pLSFQ15[k + 1];
        pLSFQ15[k] = (mdaopus_int16)mdaopus_min_i32(pLSFQ15[k], hi - minDelta[k + 1]);
    }
}

/*
Section 4.2.7.5.8: stability check through the inverse prediction gain. Includes the overflow checks from RFC 8251
Section 6. Returns true if the Q12 filter is stable.
*/
static mdaopus_bool32 mdaopus_silk_lpc_is_stable(const mdaopus_int16* pLPCQ12, mdaopus_int32 order)
{
    mdaopus_int32 aQ24[MDAOPUS_SILK_MAX_LPC_ORDER];
    mdaopus_int32 rowQ24[MDAOPUS_SILK_MAX_LPC_ORDER];
    mdaopus_int32 dcResponse = 0;
    mdaopus_int32 invGainQ30 = 1 << 30;
    mdaopus_int32 k, n;

    for (n = 0; n < order; n += 1) {
        dcResponse += pLPCQ12[n];
        aQ24[n] = (mdaopus_int32)pLPCQ12[n] << 12;
    }
    if (dcResponse > 4096) {
        return MDAOPUS_FALSE;
    }

    for (k = order - 1; k >= 0; k -= 1) {
        mdaopus_int32 rcQ31, divQ30, b1, b2, invQb2, errQ29, gainQb1;

        if (mdaopus_abs_i32(aQ24[k]) > 16773022) {
            return MDAOPUS_FALSE;
        }

        rcQ31 = -(aQ24[k] << 7);
        divQ30 = (1 << 30) - (mdaopus_int32)(((mdaopus_int64)rcQ31 * rcQ31) >> 32);
        invGainQ30 = (mdaopus_int32)(((mdaopus_int64)invGainQ30 * divQ30) >> 32) << 2;
        if (invGainQ30 < 107374) {
            return MDAOPUS_FALSE;
        }
        if (k == 0) {
            break;
        }

        b1 = (mdaopus_int32)mdaopus_ilog((mdaopus_uint32)divQ30);
        b2 = b1 - 16;
        invQb2 = ((1 << 29) - 1) / (divQ30 >> (b2 + 1));
        errQ29 = (1 << 29) - (mdaopus_int32)(((mdaopus_int64)(divQ30 << (15 - b2)) * invQb2) >> 16);
        gainQb1 = (invQb2 << 16) + ((errQ29 * invQb2) >> 13);

        for (n = 0; n < k; n += 1) {
            rowQ24[n] = aQ24[n];
        }
        for (n = 0; n < k; n += 1) {
            mdaopus_int64 num = (mdaopus_int64)rowQ24[n] - (((mdaopus_int64)rowQ24[k - n - 1] * rcQ31 + ((mdaopus_int64)1 << 30)) >> 31);
            mdaopus_int64 a;
            if (num > 0x7FFFFFFF) {
                num = 0x7FFFFFFF;
            } else if (num < -0x7FFFFFFF - 1) {
                num = -0x7FFFFFFF - 1;
            }
            a = (num * gainQb1 + ((mdaopus_int64)1 << (b1 - 1))) >> b1;
            if (a > 0x7FFFFFFF || a < -0x7FFFFFFF - 1) {
                return MDAOPUS_FALSE;
            }
            aQ24[n] = (mdaopus_int32)a;
        }
    }

    return MDAOPUS_TRUE;
}

/*
Sections 4.2.7.5.7 and 4.2.7.5.8: bandwidth expansion with chirp factor sc_Q16[0].
*/
static void mdaopus_silk_bandwidth_expand(mdaopus_int32* pAQ17, mdaopus_int32 order, mdaopus_int32 sc0Q16)
{
    mdaopus_int32 scQ16 = sc0Q16;
    mdaopus_int32 k;
    for (k = 0; k < order; k += 1) {
        pAQ17[k] = (mdaopus_int32)(((mdaopus_int64)pAQ17[k] * scQ16) >> 16);
        scQ16 = (mdaopus_int32)(((mdaopus_int64)sc0Q16 * scQ16 + 32768) >> 16);
    }
}

/*
Sections 4.2.7.5.6 - 4.2.7.5.8: normalized LSFs to Q12 LPC coefficients.
*/
static void mdaopus_silk_lsf_to_lpc(const mdaopus_int16* pLSFQ15, mdaopus_int32 bandwidth, mdaopus_int16* pLPCQ12)
{
    mdaopus_int32 order = mdaopus_silk_lpc_order(bandwidth);
    mdaopus_int32 d2 = order / 2;
    const mdaopus_uint8* ordering = (bandwidth == MDAOPUS_SILK_BANDWIDTH_WB) ? mdaopus_silk_lsf_ordering_wb : mdaopus_silk_lsf_ordering_nbmb;
    mdaopus_int32 cQ17[MDAOPUS_SILK_MAX_LPC_ORDER];
    mdaopus_int32 pQ16[MDAOPUS_SILK_MAX_LPC_ORDER/2 + 2];
    mdaopus_int32 qQ16[MDAOPUS_SILK_MAX_LPC_ORDER/2 + 2];
    mdaopus_int32 aQ17[MDAOPUS_SILK_MAX_LPC_ORDER];
    mdaopus_int32 k, j, round;

    /* Approximate cosines by table lookup with linear interpolation, re-ordered for numerical accuracy. */
    for (k = 0; k < order; k += 1) {
        mdaopus_int32 i = pLSFQ15[k] >> 8;
        mdaopus_int32 f = pLSFQ15[k] & 255;
        cQ17[ordering[k]] = (mdaopus_silk_lsf_cos_Q12[i] * 256 + (mdaopus_silk_lsf_cos_Q12[i + 1] - mdaopus_silk_lsf_cos_Q12[i]) * f + 4) >> 3;
    }

    /* Build P(z) and Q(z) one root pair at a time. Only the first k+2 coefficients of row k are stored; the rest follow by symmetry. */
    pQ16[0] = 1 << 16;  pQ16[1] = -cQ17[0];
    qQ16[0] = 1 << 16;  qQ16[1] = -cQ17[1];
    for (k = 1; k < d2; k += 1) {
        mdaopus_int32 pPrev[MDAOPUS_SILK_MAX_LPC_ORDER/2 + 2];
        mdaopus_int32 qPrev[MDAOPUS_SILK_MAX_LPC_ORDER/2 + 2];
        for (j = 0; j <= k + 1; j += 1) {
            pPrev[j] = (j <= k) ? pQ16[j] : pQ16[k - 1];   /* p[k-1][k+1] = p[k-1][k-1] by symmetry. */
            qPrev[j] = (j <= k) ? qQ16[j] : qQ16[k - 1];
        }
        for (j = 0; j <= k + 1; j += 1) {
            mdaopus_int32 pj2 = (j >= 2) ? pPrev[j - 2] : 0;
            mdaopus_int32 pj1 = (j >= 1) ? pPrev[j - 1] : 0;
            mdaopus_int32 qj2 = (j >= 2) ? qPrev[j - 2] : 0;
            mdaopus_int32 qj1 = (j >= 1) ? qPrev[j - 1] : 0;
            pQ16[j] = pPrev[j] + pj2 - (mdaopus_int32)(((mdaopus_int64)cQ17[2*k]     * pj1 + 32768) >> 16);
            qQ16[j] = qPrev[j] + qj2 - (mdaopus_int32)(((mdaopus_int64)cQ17[2*k + 1] * qj1 + 32768) >> 16);
        }
    }

    for (k = 0; k < d2; k += 1) {
        mdaopus_int32 qd = qQ16[k + 1] - qQ16[k];
        mdaopus_int32 ps = pQ16[k + 1] + pQ16[k];
        aQ17[k]             = -qd - ps;
        aQ17[order - k - 1] =  qd - ps;
    }

    /* Section 4.2.7.5.7: limit the magnitude of the coefficients so that they fit in 16 bits once in Q12. */
    for (round = 0; round < 10; round += 1) {
        mdaopus_int32 maxIndex = 0;
        mdaopus_int32 maxAbsQ17 = 0;
        mdaopus_int32 maxAbsQ12;
        mdaopus_int32 sc0Q16;
        for (k = 0; k < order; k += 1) {
            mdaopus_int32 a = mdaopus_abs_i32(aQ17[k]);
            if (a > maxAbsQ17) {
                maxAbsQ17 = a;
                maxIndex = k;
            }
        }
        maxAbsQ12 = mdaopus_min_i32((maxAbsQ17 + 16) >> 5, 163838);
        if (maxAbsQ12 <= 32767) {
            break;
        }
        sc0Q16 = 65470 - (((maxAbsQ12 - 32767) << 14) / ((maxAbsQ12 * (maxIndex + 1)) >> 2));
        mdaopus_silk_bandwidth_expand(aQ17, order, sc0Q16);
    }
    if (round == 10) {
        for (k = 0; k < order; k += 1) {
            aQ17[k] = mdaopus_clamp_i32(-32768, (aQ17[k] + 16) >> 5, 32767) << 5;
        }
    }

    /* Section 4.2.7.5.8: limit the prediction gain. */
    for (round = 0; round < 16; round += 1) {
        for (k = 0; k < order; k += 1) {
            pLPCQ12[k] = (mdaopus_int16)((aQ17[k] + 16) >> 5);
        }
        if (mdaopus_silk_lpc_is_stable(pLPCQ12, order)) {
            return;
        }
        mdaopus_silk_bandwidth_expand(aQ17, order, 65536 - (2 << round));
    }
    for (k = 0; k < order; k += 1) {
        pLPCQ12[k] = (mdaopus_int16)((aQ17[k] + 16) >> 5);
    }
}


/*
Section 4.2.7.6: LTP parameters.
*/
static void mdaopus_silk_decode_pitch_lags(mdaopus_range_decoder* pRD, mdaopus_silk_frame* pFrame, mdaopus_int32 subframeCount, mdaopus_int32 bandwidth, mdaopus_bool32 absolute, mdaopus_int32* pPreviousLag)
{
    mdaopus_int32 lagMin = mdaopus_silk_pitch_lag_min[bandwidth];
    mdaopus_int32 lagMax = mdaopus_silk_pitch_lag_max[bandwidth];
    mdaopus_int32 lag = 0;   /* Always set below; initialised only because MSVC cannot see that. */
    mdaopus_int32 contour;
    mdaopus_int32 s;

    if (!absolute) {
        mdaopus_int32 delta = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_pitch_lag_delta_icdf);
        if (delta == 0) {
            absolute = MDAOPUS_TRUE;
        } else {
            lag = *pPreviousLag + (delta - 9);
        }
    }
    if (absolute) {
        mdaopus_int32 high = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_pitch_lag_high_icdf);
        mdaopus_int32 low;
        switch (bandwidth) {
            case MDAOPUS_SILK_BANDWIDTH_NB: low = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_pitch_lag_low_nb_icdf); break;
            case MDAOPUS_SILK_BANDWIDTH_MB: low = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_pitch_lag_low_mb_icdf); break;
            default:                       low = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_pitch_lag_low_wb_icdf); break;
        }
        lag = high * mdaopus_silk_pitch_lag_scale[bandwidth] + low + lagMin;
    }
    *pPreviousLag = lag;    /* Stored unclamped for the relative coding of the next frame. */

    /* Pitch contour. */
    if (bandwidth == MDAOPUS_SILK_BANDWIDTH_NB) {
        if (subframeCount == 2) {
            contour = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_pitch_contour_nb_10ms_icdf);
            for (s = 0; s < subframeCount; s += 1) pFrame->pitchLag[s] = mdaopus_clamp_i32(lagMin, lag + mdaopus_silk_pitch_contour_nb_10ms[contour][s], lagMax);
        } else {
            contour = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_pitch_contour_nb_20ms_icdf);
            for (s = 0; s < subframeCount; s += 1) pFrame->pitchLag[s] = mdaopus_clamp_i32(lagMin, lag + mdaopus_silk_pitch_contour_nb_20ms[contour][s], lagMax);
        }
    } else {
        if (subframeCount == 2) {
            contour = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_pitch_contour_mbwb_10ms_icdf);
            for (s = 0; s < subframeCount; s += 1) pFrame->pitchLag[s] = mdaopus_clamp_i32(lagMin, lag + mdaopus_silk_pitch_contour_mbwb_10ms[contour][s], lagMax);
        } else {
            contour = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_pitch_contour_mbwb_20ms_icdf);
            for (s = 0; s < subframeCount; s += 1) pFrame->pitchLag[s] = mdaopus_clamp_i32(lagMin, lag + mdaopus_silk_pitch_contour_mbwb_20ms[contour][s], lagMax);
        }
    }
}

static void mdaopus_silk_decode_ltp_filters(mdaopus_range_decoder* pRD, mdaopus_silk_frame* pFrame, mdaopus_int32 subframeCount)
{
    mdaopus_int32 periodicity = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_ltp_periodicity_icdf);
    mdaopus_int32 s, k;
    for (s = 0; s < subframeCount; s += 1) {
        mdaopus_int32 index;
        const mdaopus_int8* taps;
        switch (periodicity) {
            case 0:  index = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_ltp_filter_index_icdf_0); taps = mdaopus_silk_ltp_filter_0_Q7[index]; break;
            case 1:  index = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_ltp_filter_index_icdf_1); taps = mdaopus_silk_ltp_filter_1_Q7[index]; break;
            default: index = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_ltp_filter_index_icdf_2); taps = mdaopus_silk_ltp_filter_2_Q7[index]; break;
        }
        for (k = 0; k < 5; k += 1) {
            pFrame->ltpFilterQ7[s][k] = taps[k];
        }
    }
}


/*
Section 4.2.7.8: Excitation.
*/
static void mdaopus_silk_decode_pulse_locations(mdaopus_range_decoder* pRD, mdaopus_int32* pPulses, mdaopus_int32 size, mdaopus_int32 count)
{
    mdaopus_int32 half = size / 2;
    mdaopus_int32 left, right, i;

    if (size == 1) {
        pPulses[0] = count;
        return;
    }

    switch (size) {
        case 16: left = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_pulse_split_16_icdf[count - 1]); break;
        case 8:  left = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_pulse_split_8_icdf[count - 1]);  break;
        case 4:  left = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_pulse_split_4_icdf[count - 1]);  break;
        default: left = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_pulse_split_2_icdf[count - 1]);  break;
    }
    right = count - left;

    if (left > 0) {
        mdaopus_silk_decode_pulse_locations(pRD, pPulses, half, left);
    } else {
        for (i = 0; i < half; i += 1) pPulses[i] = 0;
    }
    if (right > 0) {
        mdaopus_silk_decode_pulse_locations(pRD, pPulses + half, half, right);
    } else {
        for (i = 0; i < half; i += 1) pPulses[half + i] = 0;
    }
}

static void mdaopus_silk_decode_excitation(mdaopus_range_decoder* pRD, mdaopus_silk_frame* pFrame, mdaopus_int32 frameLength, mdaopus_uint32 seed)
{
    mdaopus_int32 blockCount = (frameLength + 15) / 16;      /* Table 44: 10 ms MB frames code 8 blocks for 120 samples. */
    mdaopus_int32 pulseCount[MDAOPUS_SILK_MAX_FRAME_LENGTH/16];
    mdaopus_int32 lsbCount[MDAOPUS_SILK_MAX_FRAME_LENGTH/16];
    mdaopus_int32 magnitude[MDAOPUS_SILK_MAX_FRAME_LENGTH];   /* Always a multiple of 16 samples; 320 is. */
    mdaopus_int32 rateLevel;
    mdaopus_int32 offsetQ23;
    mdaopus_int32 b, i;

    /* Section 4.2.7.8.1: rate level. */
    rateLevel = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_rate_level_icdf[(pFrame->signalType == MDAOPUS_SILK_SIGNAL_VOICED) ? 1 : 0]);

    /* Section 4.2.7.8.2: pulse counts, with 17 escaping to another round of LSBs. */
    for (b = 0; b < blockCount; b += 1) {
        mdaopus_int32 count = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_pulse_count_icdf[rateLevel]);
        mdaopus_int32 lsbs = 0;
        while (count == 17) {
            lsbs += 1;
            count = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_pulse_count_icdf[(lsbs < 10) ? 9 : 10]);
        }
        pulseCount[b] = count;
        lsbCount[b] = lsbs;
    }

    /* Section 4.2.7.8.3: pulse locations. */
    for (b = 0; b < blockCount; b += 1) {
        if (pulseCount[b] > 0) {
            mdaopus_silk_decode_pulse_locations(pRD, magnitude + 16*b, 16, pulseCount[b]);
        } else {
            for (i = 0; i < 16; i += 1) magnitude[16*b + i] = 0;
        }
    }

    /* Section 4.2.7.8.4: LSBs, most significant first. */
    for (b = 0; b < blockCount; b += 1) {
        if (lsbCount[b] > 0) {
            for (i = 0; i < 16; i += 1) {
                mdaopus_int32 m = magnitude[16*b + i];
                mdaopus_int32 bit;
                for (bit = 0; bit < lsbCount[b]; bit += 1) {
                    m = 2*m + (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_lsb_icdf);
                }
                magnitude[16*b + i] = m;
            }
        }
    }

    /* Section 4.2.7.8.5: signs. */
    for (b = 0; b < blockCount; b += 1) {
        const mdaopus_uint8* icdf = mdaopus_silk_sign_icdf[pFrame->signalType][pFrame->quantOffsetType][mdaopus_min_i32(pulseCount[b], 6)];
        for (i = 0; i < 16; i += 1) {
            if (magnitude[16*b + i] != 0) {
                if (MDAOPUS_SILK_ICDF(pRD, icdf) == 0) {
                    magnitude[16*b + i] = -magnitude[16*b + i];
                }
            }
        }
    }

    /* Section 4.2.7.8.6: reconstruction. */
    offsetQ23 = mdaopus_silk_quant_offset_Q23[pFrame->signalType][pFrame->quantOffsetType];
    for (i = 0; i < frameLength; i += 1) {
        mdaopus_int32 raw = magnitude[i];
        mdaopus_int32 e = (raw << 8) - mdaopus_sign_i32(raw) * 20 + offsetQ23;
        seed = 196314165u * seed + 907633515u;
        if (seed & 0x80000000u) {
            e = -e;
        }
        seed += (mdaopus_uint32)raw;
        pFrame->excitationQ23[i] = e;
    }
}


/*
Section 4.2.7: decodes the side information and excitation of one SILK frame.
*/
static void mdaopus_silk_decode_frame_parameters(mdaopus_range_decoder* pRD, mdaopus_silk_channel* pChannel, const mdaopus_silk_frame_conditions* pCond, mdaopus_silk_frame* pFrame, mdaopus_int16* pStereoWeightsQ13, mdaopus_bool32* pMidOnly)
{
    mdaopus_int32 subframeCount = pCond->is10ms ? 2 : 4;
    mdaopus_int32 frameLength = subframeCount * mdaopus_silk_subframe_length(pCond->bandwidth);
    mdaopus_int32 frameType;
    mdaopus_uint32 seed;

    /* Section 4.2.7.1: stereo prediction weights, mid channel of a stereo packet only. */
    if (pCond->isStereoPacket && pCond->isMidChannel) {
        mdaopus_silk_decode_stereo_weights(pRD, pStereoWeightsQ13);
    }

    /* Section 4.2.7.2: mid-only flag. */
    *pMidOnly = MDAOPUS_FALSE;
    if (pCond->isStereoPacket && pCond->isMidChannel && pCond->codeMidOnlyFlag) {
        *pMidOnly = MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_mid_only_icdf) != 0;
    }

    /* Section 4.2.7.3: frame type. */
    if (pCond->isActive) {
        frameType = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_frame_type_active_icdf) + MDAOPUS_SILK_FRAME_TYPE_ACTIVE_OFFSET;
    } else {
        frameType = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_frame_type_inactive_icdf);
    }
    pFrame->signalType      = frameType >> 1;
    pFrame->quantOffsetType = frameType & 1;

    /* Section 4.2.7.4: gains. Independent coding for the first subframe when nothing of this type came before in the Opus frame. */
    mdaopus_silk_decode_gains(pRD, pFrame, subframeCount, pFrame->signalType, !pCond->previousOfTypeCoded, &pChannel->logGain, pChannel->hasHistory);

    /* Section 4.2.7.5: LSFs. */
    mdaopus_silk_decode_lsf(pRD, pFrame->lsfQ15, pCond->bandwidth, pFrame->signalType);
    mdaopus_silk_stabilize_lsf(pFrame->lsfQ15, mdaopus_silk_lpc_order(pCond->bandwidth), pCond->bandwidth);
    pFrame->interpolationFactorQ2 = 4;
    if (!pCond->is10ms) {
        mdaopus_int32 w = (mdaopus_int32)MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_lsf_interpolation_icdf);
        if (pChannel->hasHistory) {
            pFrame->interpolationFactorQ2 = w;
        }
    }

    /* Section 4.2.7.6: LTP parameters for voiced frames. */
    pFrame->ltpScaleQ14 = 15565;
    if (pFrame->signalType == MDAOPUS_SILK_SIGNAL_VOICED) {
        mdaopus_bool32 absolute = !pCond->previousOfTypeCoded || !pCond->previousOfTypeVoiced;
        mdaopus_silk_decode_pitch_lags(pRD, pFrame, subframeCount, pCond->bandwidth, absolute, &pChannel->pitchLag);
        mdaopus_silk_decode_ltp_filters(pRD, pFrame, subframeCount);
        if (pCond->codeLTPScaling) {
            pFrame->ltpScaleQ14 = mdaopus_silk_ltp_scale_Q14[MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_ltp_scaling_icdf)];
        }
    }

    /* Section 4.2.7.7: LCG seed. */
    seed = MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_lcg_seed_icdf);

    /* Section 4.2.7.8: excitation. */
    mdaopus_silk_decode_excitation(pRD, pFrame, frameLength, seed);
}


/*
Section 4.2.7.9: SILK frame reconstruction.

The channel keeps the last MDAOPUS_SILK_OUT_HISTORY clamped output samples in front of the current frame in out[], and
the last d_LPC unclamped LPC synthesis outputs in front of the current frame in lpc[].
*/
static void mdaopus_silk_reconstruct_frame(mdaopus_silk_channel* pChannel, const mdaopus_silk_frame* pFrame, mdaopus_int32 bandwidth, mdaopus_int32 subframeCount)
{
    mdaopus_int32 order = mdaopus_silk_lpc_order(bandwidth);
    mdaopus_int32 n = mdaopus_silk_subframe_length(bandwidth);
    mdaopus_int32 frameLength = subframeCount * n;
    mdaopus_int16 lpcQ12Current[MDAOPUS_SILK_MAX_LPC_ORDER];
    mdaopus_int16 lpcQ12Interpolated[MDAOPUS_SILK_MAX_LPC_ORDER];
    float res[MDAOPUS_SILK_OUT_HISTORY + MDAOPUS_SILK_MAX_FRAME_LENGTH];   /* Indexed like out[]. */
    float* out = pChannel->out;                                           /* out[MDAOPUS_SILK_OUT_HISTORY] is the first sample of this frame. */
    float* lpc = pChannel->lpc;                                           /* lpc[MDAOPUS_SILK_MAX_LPC_ORDER] is the first sample of this frame. */
    mdaopus_int32 s, i, k;

    if (!pChannel->hasHistory) {
        for (i = 0; i < MDAOPUS_SILK_OUT_HISTORY; i += 1) out[i] = 0;
        for (i = 0; i < MDAOPUS_SILK_MAX_LPC_ORDER; i += 1) lpc[i] = 0;
    }

    mdaopus_silk_lsf_to_lpc(pFrame->lsfQ15, bandwidth, lpcQ12Current);
    if (pFrame->interpolationFactorQ2 < 4) {
        mdaopus_int16 lsfInterpolatedQ15[MDAOPUS_SILK_MAX_LPC_ORDER];
        for (k = 0; k < order; k += 1) {
            lsfInterpolatedQ15[k] = (mdaopus_int16)(pChannel->lsfQ15[k] + ((pFrame->interpolationFactorQ2 * (pFrame->lsfQ15[k] - pChannel->lsfQ15[k])) >> 2));
        }
        mdaopus_silk_lsf_to_lpc(lsfInterpolatedQ15, bandwidth, lpcQ12Interpolated);
    }

    for (s = 0; s < subframeCount; s += 1) {
        const mdaopus_int16* aQ12 = (s < 2 && pFrame->interpolationFactorQ2 < 4) ? lpcQ12Interpolated : lpcQ12Current;
        float a[MDAOPUS_SILK_MAX_LPC_ORDER];
        mdaopus_int32 j = MDAOPUS_SILK_OUT_HISTORY + s*n;     /* Index of the first sample of the subframe in out[] and res[]. */
        mdaopus_int32 jl = MDAOPUS_SILK_MAX_LPC_ORDER + s*n;  /* The same sample in lpc[]. */
        float gain = (float)pFrame->gainQ16[s] / 65536.0f;

        for (k = 0; k < order; k += 1) {
            a[k] = (float)aQ12[k] / 4096.0f;
        }

        if (pFrame->signalType == MDAOPUS_SILK_SIGNAL_VOICED) {
            /* Section 4.2.7.9.1: rewhiten the previous output into an LPC residual, then run the LTP filter. */
            mdaopus_int32 lag = pFrame->pitchLag[s];
            mdaopus_int32 outEnd;
            float ltpScale;
            const mdaopus_int8* b = pFrame->ltpFilterQ7[s];

            if (s >= 2 && pFrame->interpolationFactorQ2 < 4) {
                outEnd = j - (s - 2)*n;
                ltpScale = 16384.0f;
            } else {
                outEnd = j - s*n;
                ltpScale = (float)pFrame->ltpScaleQ14;
            }

            for (i = j - lag - 2; i < outEnd; i += 1) {
                float pred = 0;
                for (k = 0; k < order; k += 1) {
                    pred += out[i - k - 1] * a[k];
                }
                res[i] = (4.0f * ltpScale / (float)pFrame->gainQ16[s]) * mdaopus_clamp_f32(-1.0f, out[i] - pred, 1.0f);
            }
            for (i = outEnd; i < j; i += 1) {
                mdaopus_int32 il = i - MDAOPUS_SILK_OUT_HISTORY + MDAOPUS_SILK_MAX_LPC_ORDER;
                float pred = 0;
                for (k = 0; k < order; k += 1) {
                    pred += lpc[il - k - 1] * a[k];
                }
                res[i] = (65536.0f / (float)pFrame->gainQ16[s]) * (lpc[il] - pred);
            }
            for (i = j; i < j + n; i += 1) {
                float r = (float)pFrame->excitationQ23[i - MDAOPUS_SILK_OUT_HISTORY] / 8388608.0f;
                for (k = 0; k < 5; k += 1) {
                    r += res[i - lag + 2 - k] * ((float)b[k] / 128.0f);
                }
                res[i] = r;
            }
        } else {
            for (i = j; i < j + n; i += 1) {
                res[i] = (float)pFrame->excitationQ23[i - MDAOPUS_SILK_OUT_HISTORY] / 8388608.0f;
            }
        }

        /* Section 4.2.7.9.2: LPC synthesis. */
        for (i = 0; i < n; i += 1) {
            float v = gain * res[j + i];
            for (k = 0; k < order; k += 1) {
                v += lpc[jl + i - k - 1] * a[k];
            }
            lpc[jl + i] = v;
            out[j + i] = mdaopus_silk_round16(mdaopus_clamp_f32(-1.0f, v, 1.0f));
        }
    }

    /* Remember state for the next frame. */
    for (k = 0; k < order; k += 1) {
        pChannel->lsfQ15[k] = pFrame->lsfQ15[k];
    }
    pChannel->hasHistory = MDAOPUS_TRUE;

    /* The caller reads out[MDAOPUS_SILK_OUT_HISTORY .. +frameLength) before the histories are shifted. */
    (void)frameLength;
}

static void mdaopus_silk_shift_history(mdaopus_silk_channel* pChannel, mdaopus_int32 frameLength)
{
    mdaopus_int32 i;
    for (i = 0; i < MDAOPUS_SILK_OUT_HISTORY; i += 1) {
        pChannel->out[i] = pChannel->out[i + frameLength];
    }
    for (i = 0; i < MDAOPUS_SILK_MAX_LPC_ORDER; i += 1) {
        pChannel->lpc[i] = pChannel->lpc[i + frameLength];
    }
}


/*
Section 4.2.8: Stereo unmixing. mid and side are the clamped outputs of the two channels for the frame; side is NULL
when the side channel was not coded. Output is interleaved left/right. Mono output takes the mid channel with the same
one sample delay.
*/
static void mdaopus_silk_unmix_stereo(mdaopus_silk_decoder* pDecoder, const float* mid, const float* side, mdaopus_int32 frameLength, mdaopus_int32 outputChannels, float* pOut)
{
    mdaopus_int32 n1 = 64 + 32*pDecoder->bandwidth;    /* 8 ms: 64, 96 or 128 samples. */
    float prevW0 = (float)pDecoder->prevStereoWeightsQ13[0] / 8192.0f;
    float prevW1 = (float)pDecoder->prevStereoWeightsQ13[1] / 8192.0f;
    float w0Step = ((float)pDecoder->stereoWeightsQ13[0] / 8192.0f - prevW0) / (float)n1;
    float w1Step = ((float)pDecoder->stereoWeightsQ13[1] / 8192.0f - prevW1) / (float)n1;
    float mid1 = pDecoder->stereoMidHistory[1];   /* mid[i-1] */
    float mid2 = pDecoder->stereoMidHistory[0];   /* mid[i-2] */
    float side1 = pDecoder->stereoSideHistory;    /* side[i-1] */
    mdaopus_int32 i;

    for (i = 0; i < frameLength; i += 1) {
        float m = mid[i];
        float sd = (side != NULL) ? side[i] : 0.0f;
        if (outputChannels == 1) {
            pOut[i] = mid1;
        } else {
            mdaopus_int32 t = mdaopus_min_i32(i, n1);
            float w0 = prevW0 + (float)t * w0Step;
            float w1 = prevW1 + (float)t * w1Step;
            float p0 = (mid2 + 2.0f*mid1 + m) / 4.0f;
            pOut[2*i + 0] = mdaopus_silk_round16(mdaopus_clamp_f32(-1.0f, (1.0f + w1)*mid1 + side1 + w0*p0, 1.0f));
            pOut[2*i + 1] = mdaopus_silk_round16(mdaopus_clamp_f32(-1.0f, (1.0f - w1)*mid1 - side1 - w0*p0, 1.0f));
        }
        mid2 = mid1;
        mid1 = m;
        side1 = sd;
    }

    pDecoder->stereoMidHistory[0] = mid2;
    pDecoder->stereoMidHistory[1] = mid1;
    pDecoder->stereoSideHistory = side1;
    pDecoder->prevStereoWeightsQ13[0] = pDecoder->stereoWeightsQ13[0];
    pDecoder->prevStereoWeightsQ13[1] = pDecoder->stereoWeightsQ13[1];
}


/*
Section 4.2.9: Resampling to 48 kHz.

A polyphase interpolator whose kernels were designed by least squares (tools/design_resampler.py) so that the group
delay equals the delay allocation of Table 54 (0.538 ms for NB, 0.692 ms for MB, 0.706 ms for WB) while no tap
reaches past the newest input sample. The delay therefore bounds how far the kernels extend into the future (4, 8
and 11 input samples), but they may extend as far as wanted into the past, which is what gives them a flat passband.
*/
static void mdaopus_silk_resampler_setup(mdaopus_silk_resampler* pResampler, mdaopus_int32 bandwidth)
{
    static const mdaopus_int32 factor[3] = { 6, 4, 3 };
    mdaopus_int32 p, k;

    pResampler->factor = factor[bandwidth];
    pResampler->tapCount = mdaopus_silk_resampler_tap_count[bandwidth];
    pResampler->historyLength = 0;
    for (p = 0; p < pResampler->factor; p += 1) {
        pResampler->phaseOffset[p] = mdaopus_silk_resampler_offset[bandwidth][p];
        if (-pResampler->phaseOffset[p] > pResampler->historyLength) {
            pResampler->historyLength = -pResampler->phaseOffset[p];
        }
        for (k = 0; k < pResampler->tapCount; k += 1) {
            pResampler->coef[p][k] = mdaopus_silk_resampler_coef[bandwidth][p][k];
        }
    }
    MDAOPUS_ASSERT(pResampler->historyLength <= MDAOPUS_SILK_RESAMPLER_MAX_HISTORY);
    for (k = 0; k < MDAOPUS_SILK_RESAMPLER_MAX_HISTORY; k += 1) {
        pResampler->history[k] = 0;
    }
}

/* Resamples frameLength input samples to factor*frameLength output samples. Input and output may be strided (interleaved). */
static void mdaopus_silk_resample(mdaopus_silk_resampler* pResampler, const float* pIn, mdaopus_int32 inStride, mdaopus_int32 frameLength, float* pOut, mdaopus_int32 outStride)
{
    mdaopus_int32 taps = pResampler->tapCount;
    mdaopus_int32 hist = pResampler->historyLength;
    mdaopus_int32 R = pResampler->factor;
    mdaopus_int32 q, p, k;

    /* Output sample q*R + p is the dot product of coef[p] with the input samples from q + phaseOffset[p] on. The
       phase offsets are negative (the filters look back in time), so history[] holds the last hist input samples of
       the previous frame at indices -hist..-1. */
    for (q = 0; q < frameLength; q += 1) {
        for (p = 0; p < R; p += 1) {
            mdaopus_int32 base = q + pResampler->phaseOffset[p];
            const float* c = pResampler->coef[p];
            float acc = 0;
            for (k = 0; k < taps; k += 1) {
                mdaopus_int32 idx = base + k;
                float x = (idx >= 0) ? pIn[idx * inStride] : pResampler->history[hist + idx];
                acc += c[k] * x;
            }
            pOut[(q*R + p) * outStride] = acc;
        }
    }

    /* Keep the last hist input samples for the next frame. */
    for (k = 0; k < hist; k += 1) {
        mdaopus_int32 idx = frameLength - hist + k;
        pResampler->history[k] = (idx >= 0) ? pIn[idx * inStride] : pResampler->history[hist + idx];
    }
}


/*
Decoder state management.
*/
static void mdaopus_silk_reset_channels(mdaopus_silk_decoder* pDecoder)
{
    mdaopus_int32 c, i;
    for (c = 0; c < 2; c += 1) {
        mdaopus_silk_channel* ch = &pDecoder->channel[c];
        for (i = 0; i < MDAOPUS_SILK_MAX_LPC_ORDER; i += 1) ch->lsfQ15[i] = 0;
        ch->logGain = 0;
        ch->pitchLag = 0;
        ch->hasHistory = MDAOPUS_FALSE;
        ch->lostFrames = 0;
        ch->lastSignalType = MDAOPUS_SILK_SIGNAL_INACTIVE;
        ch->lastGainQ16 = 0;
        ch->lastPitchLag = 0;
        ch->lastExcitationRMS = 0;
        for (i = 0; i < MDAOPUS_SILK_OUT_HISTORY + MDAOPUS_SILK_MAX_FRAME_LENGTH; i += 1) ch->out[i] = 0;
        for (i = 0; i < MDAOPUS_SILK_MAX_LPC_ORDER + MDAOPUS_SILK_MAX_FRAME_LENGTH; i += 1) ch->lpc[i] = 0;
        ch->concealSeed = 0;
        for (i = 0; i < 5; i += 1) ch->lastLTPQ7[i] = 0;
        mdaopus_silk_resampler_setup(&pDecoder->resampler[c], pDecoder->bandwidth);
    }
}

/* Section 4.5.2: the full reset before a SILK frame that follows a CELT-only frame also forgets the stereo unmixing
   state (Section 4.2.8: zeros are used for the first frame after a decoder reset). */
static void mdaopus_silk_reset(mdaopus_silk_decoder* pDecoder)
{
    mdaopus_silk_reset_channels(pDecoder);
    pDecoder->prevStereoWeightsQ13[0] = 0;
    pDecoder->prevStereoWeightsQ13[1] = 0;
    pDecoder->stereoWeightsQ13[0] = 0;
    pDecoder->stereoWeightsQ13[1] = 0;
    pDecoder->stereoMidHistory[0] = 0;
    pDecoder->stereoMidHistory[1] = 0;
    pDecoder->stereoSideHistory = 0;
    pDecoder->wasStereo = MDAOPUS_FALSE;
}

/* A change of SILK bandwidth (Figure 19: ";S") starts the prediction filters and the resampler afresh at the new rate
   (Section 4.2.9), but it is not one of the decoder resets of Section 4.5.2, so the one sample delay line and the
   prediction weights of the stereo unmixing carry over. */
static void mdaopus_silk_set_bandwidth(mdaopus_silk_decoder* pDecoder, mdaopus_int32 bandwidth)
{
    pDecoder->bandwidth = bandwidth;
    mdaopus_silk_reset_channels(pDecoder);
}

static void mdaopus_silk_init(mdaopus_silk_decoder* pDecoder, mdaopus_int32 bandwidth)
{
    pDecoder->bandwidth = bandwidth;
    mdaopus_silk_reset(pDecoder);
}

/* Remembers what concealment needs from a decoded frame. */
static void mdaopus_silk_remember_frame(mdaopus_silk_channel* pChannel, const mdaopus_silk_frame* pFrame, mdaopus_int32 bandwidth, mdaopus_int32 subframeCount)
{
    mdaopus_int32 frameLength = subframeCount * mdaopus_silk_subframe_length(bandwidth);
    double energy = 0;
    mdaopus_int32 i, k;
    mdaopus_int32 last = subframeCount - 1;

    pChannel->lastSignalType = pFrame->signalType;
    pChannel->lastGainQ16 = pFrame->gainQ16[last];
    if (pFrame->signalType == MDAOPUS_SILK_SIGNAL_VOICED) {
        pChannel->lastPitchLag = pFrame->pitchLag[last];
        for (k = 0; k < 5; k += 1) pChannel->lastLTPQ7[k] = pFrame->ltpFilterQ7[last][k];
    }
    for (i = 0; i < frameLength; i += 1) {
        double e = (double)pFrame->excitationQ23[i] / 8388608.0;
        energy += e*e;
    }
    pChannel->lastExcitationRMS = (float)sqrt(energy / (double)frameLength);
    pChannel->lostFrames = 0;
}

/*
Packet loss concealment for the SILK layer (Section 4.4, non-normative). The last frame's filters are re-run on a
pseudo-random excitation with decaying gain, through the same reconstruction path as a decoded frame so that the
history buffers stay consistent.
*/
static void mdaopus_silk_conceal_channel(mdaopus_silk_decoder* pDecoder, mdaopus_silk_channel* pChannel, mdaopus_int32 subframeCount)
{
    mdaopus_silk_frame frame;
    mdaopus_int32 frameLength = subframeCount * mdaopus_silk_subframe_length(pDecoder->bandwidth);
    mdaopus_int32 order = mdaopus_silk_lpc_order(pDecoder->bandwidth);
    float attenuation;
    mdaopus_uint32 seed = pChannel->concealSeed;
    mdaopus_int32 s, i, k;

    pChannel->lostFrames += 1;
    attenuation = 1.0f;
    for (i = 0; i < pChannel->lostFrames; i += 1) {
        attenuation *= 0.85f;
    }
    if (pChannel->lostFrames > 8) {
        attenuation = 0;
    }

    MDAOPUS_ZERO_OBJECT(&frame);
    frame.signalType = (pChannel->lastSignalType == MDAOPUS_SILK_SIGNAL_VOICED) ? MDAOPUS_SILK_SIGNAL_VOICED : MDAOPUS_SILK_SIGNAL_UNVOICED;
    frame.quantOffsetType = 0;
    frame.interpolationFactorQ2 = 4;
    frame.ltpScaleQ14 = 15565;
    for (k = 0; k < order; k += 1) frame.lsfQ15[k] = pChannel->lsfQ15[k];
    for (s = 0; s < subframeCount; s += 1) {
        frame.gainQ16[s] = pChannel->lastGainQ16;
        frame.pitchLag[s] = pChannel->lastPitchLag;
        for (k = 0; k < 5; k += 1) {
            /* Shrink the LTP gain a little per lost frame so a repeated pitch period does not ring forever. */
            frame.ltpFilterQ7[s][k] = (mdaopus_int8)((pChannel->lastLTPQ7[k] * 3) / 4);
        }
    }
    for (i = 0; i < frameLength; i += 1) {
        float noise;
        seed = 196314165u * seed + 907633515u;
        noise = ((float)(mdaopus_int32)(seed >> 1) / 1073741824.0f) - 1.0f;    /* Uniform in [-1, 1). */
        noise *= 1.7320508f;                                                /* Unit variance. */
        frame.excitationQ23[i] = (mdaopus_int32)(noise * pChannel->lastExcitationRMS * attenuation * 8388608.0f);
    }
    pChannel->concealSeed = seed;

    /* The frame's LSFs are the previous ones, so interpolation would be a no-op anyway. */
    if (!pChannel->hasHistory) {
        for (i = 0; i < frameLength; i += 1) pChannel->out[MDAOPUS_SILK_OUT_HISTORY + i] = 0;
        for (i = 0; i < frameLength; i += 1) pChannel->lpc[MDAOPUS_SILK_MAX_LPC_ORDER + i] = 0;
        return;
    }
    mdaopus_silk_reconstruct_frame(pChannel, &frame, pDecoder->bandwidth, subframeCount);
}

/*
Produces 48 kHz output for a 10 or 20 ms SILK frame from the two channels' out[] buffers, then shifts the histories.
*/
static void mdaopus_silk_output_frame(mdaopus_silk_decoder* pDecoder, mdaopus_bool32 isStereoPacket, mdaopus_bool32 sideCoded, mdaopus_int32 subframeCount, mdaopus_int32 outputChannels, float* pOut48k)
{
    mdaopus_int32 frameLength = subframeCount * mdaopus_silk_subframe_length(pDecoder->bandwidth);
    float unmixed[2 * MDAOPUS_SILK_MAX_FRAME_LENGTH];
    mdaopus_int32 c;

    if (!isStereoPacket) {
        /* Mono packets still impose the one sample delay of Section 4.2.8. */
        pDecoder->stereoWeightsQ13[0] = 0;
        pDecoder->stereoWeightsQ13[1] = 0;
        mdaopus_silk_unmix_stereo(pDecoder, pDecoder->channel[0].out + MDAOPUS_SILK_OUT_HISTORY, NULL, frameLength, outputChannels == 2 ? 2 : 1, unmixed);
    } else {
        mdaopus_silk_unmix_stereo(pDecoder, pDecoder->channel[0].out + MDAOPUS_SILK_OUT_HISTORY, sideCoded ? pDecoder->channel[1].out + MDAOPUS_SILK_OUT_HISTORY : NULL, frameLength, outputChannels, unmixed);
    }

    for (c = 0; c < outputChannels; c += 1) {
        mdaopus_silk_resample(&pDecoder->resampler[c], unmixed + c, outputChannels, frameLength, pOut48k + c, outputChannels);
    }

    mdaopus_silk_shift_history(&pDecoder->channel[0], frameLength);
    if (isStereoPacket) {
        mdaopus_silk_shift_history(&pDecoder->channel[1], frameLength);
    }
}

/*
Decodes the SILK layer of one Opus frame (Sections 4.2.3 - 4.2.9). frameDurationMs is 10, 20, 40 or 60. Output is
48 kHz, interleaved with outputChannels channels, frameDurationMs*48 frames. Returns the number of frames written.
*/
static mdaopus_uint32 mdaopus_silk_decode(mdaopus_silk_decoder* pDecoder, mdaopus_range_decoder* pRD, mdaopus_bool32 isStereoPacket, mdaopus_int32 frameDurationMs, mdaopus_int32 outputChannels, float* pOut48k)
{
    mdaopus_int32 packetChannels = isStereoPacket ? 2 : 1;
    mdaopus_int32 silkFrameCount = (frameDurationMs <= 20) ? 1 : frameDurationMs / 20;
    mdaopus_bool32 is10ms = (frameDurationMs == 10);
    mdaopus_int32 subframeCount = is10ms ? 2 : 4;
    mdaopus_int32 frameLength = subframeCount * mdaopus_silk_subframe_length(pDecoder->bandwidth);
    mdaopus_uint32 vadFlags[2][3];
    mdaopus_uint32 lbrrFlag[2];
    mdaopus_uint32 lbrrFlags[2][3];
    mdaopus_silk_frame frame;
    mdaopus_int32 c, f;

    /* Section 4.2.7.1: previous stereo weights are zeros on a transition from mono to stereo. */
    if (isStereoPacket && !pDecoder->wasStereo) {
        pDecoder->prevStereoWeightsQ13[0] = 0;
        pDecoder->prevStereoWeightsQ13[1] = 0;
        pDecoder->stereoWeightsQ13[0] = 0;
        pDecoder->stereoWeightsQ13[1] = 0;
    }
    pDecoder->wasStereo = isStereoPacket;

    /* Section 4.2.3: header bits. */
    for (c = 0; c < packetChannels; c += 1) {
        for (f = 0; f < silkFrameCount; f += 1) {
            vadFlags[c][f] = mdaopus_range_decoder_decode_bit(pRD, 1);
        }
        lbrrFlag[c] = mdaopus_range_decoder_decode_bit(pRD, 1);
    }

    /* Section 4.2.4: per-frame LBRR flags. */
    for (c = 0; c < packetChannels; c += 1) {
        for (f = 0; f < 3; f += 1) lbrrFlags[c][f] = 0;
        if (lbrrFlag[c]) {
            if (silkFrameCount == 1) {
                lbrrFlags[c][0] = 1;
            } else {
                mdaopus_uint32 bits;
                if (silkFrameCount == 2) {
                    bits = MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_lbrr_flags_40ms_icdf) + MDAOPUS_SILK_LBRR_FLAGS_40MS_OFFSET;
                } else {
                    bits = MDAOPUS_SILK_ICDF(pRD, mdaopus_silk_lbrr_flags_60ms_icdf) + MDAOPUS_SILK_LBRR_FLAGS_60MS_OFFSET;
                }
                for (f = 0; f < silkFrameCount; f += 1) {
                    lbrrFlags[c][f] = (bits >> f) & 1;
                }
            }
        }
    }

    /* Section 4.2.5: LBRR frames. They are parsed so that the range decoder stays in sync, but their contents are not
       used: they describe the previous Opus frame, which has already been decoded or concealed. Decoding them does not
       touch the channel state, so a scratch copy of the gain and lag chain is used. */
    {
        mdaopus_bool32 anyLBRR = MDAOPUS_FALSE;
        for (c = 0; c < packetChannels; c += 1) {
            if (lbrrFlag[c]) anyLBRR = MDAOPUS_TRUE;
        }
        if (anyLBRR) {
            mdaopus_silk_channel scratch[2];
            mdaopus_bool32 prevCoded[2] = { MDAOPUS_FALSE, MDAOPUS_FALSE };
            mdaopus_bool32 prevVoiced[2] = { MDAOPUS_FALSE, MDAOPUS_FALSE };
            mdaopus_int16 weightsQ13[2];
            mdaopus_bool32 midOnly;
            for (c = 0; c < packetChannels; c += 1) {
                scratch[c].logGain = pDecoder->channel[c].logGain;
                scratch[c].pitchLag = pDecoder->channel[c].pitchLag;
                scratch[c].hasHistory = pDecoder->channel[c].hasHistory;
            }
            for (f = 0; f < silkFrameCount; f += 1) {
                for (c = 0; c < packetChannels; c += 1) {
                    mdaopus_silk_frame_conditions cond;
                    if (!lbrrFlags[c][f]) {
                        prevCoded[c] = MDAOPUS_FALSE;
                        continue;
                    }
                    cond.isStereoPacket      = isStereoPacket;
                    cond.isMidChannel        = (c == 0);
                    cond.codeMidOnlyFlag     = isStereoPacket && c == 0 && !lbrrFlags[1][f];
                    cond.isActive            = MDAOPUS_TRUE;
                    cond.previousOfTypeCoded = prevCoded[c];
                    cond.previousOfTypeVoiced = prevVoiced[c];
                    cond.codeLTPScaling      = (f == 0) || !lbrrFlags[c][f - 1];
                    cond.is10ms              = is10ms;
                    cond.bandwidth           = pDecoder->bandwidth;
                    mdaopus_silk_decode_frame_parameters(pRD, &scratch[c], &cond, &frame, weightsQ13, &midOnly);
                    prevCoded[c] = MDAOPUS_TRUE;
                    prevVoiced[c] = (frame.signalType == MDAOPUS_SILK_SIGNAL_VOICED);
                }
            }
        }
    }

    /* Section 4.2.6: regular SILK frames, mid and side interleaved per 20 ms interval. */
    {
        mdaopus_bool32 prevCoded[2] = { MDAOPUS_FALSE, MDAOPUS_FALSE };
        mdaopus_bool32 prevVoiced[2] = { MDAOPUS_FALSE, MDAOPUS_FALSE };
        for (f = 0; f < silkFrameCount; f += 1) {
            mdaopus_bool32 midOnly = MDAOPUS_FALSE;
            mdaopus_bool32 sideCoded = MDAOPUS_FALSE;
            for (c = 0; c < packetChannels; c += 1) {
                mdaopus_silk_frame_conditions cond;
                mdaopus_silk_channel* ch = &pDecoder->channel[c];
                mdaopus_int16 weightsQ13[2];
                mdaopus_bool32 flag;

                if (c == 1 && midOnly) {
                    /* Section 4.2.7.2: the side channel is skipped and its history is cleared. */
                    ch->hasHistory = MDAOPUS_FALSE;
                    prevCoded[1] = MDAOPUS_FALSE;
                    break;
                }

                cond.isStereoPacket       = isStereoPacket;
                cond.isMidChannel         = (c == 0);
                cond.codeMidOnlyFlag      = isStereoPacket && c == 0 && !vadFlags[1][f];
                cond.isActive             = vadFlags[c][f] != 0;
                cond.previousOfTypeCoded  = prevCoded[c];
                cond.previousOfTypeVoiced = prevVoiced[c];
                cond.codeLTPScaling       = (f == 0);
                cond.is10ms               = is10ms;
                cond.bandwidth            = pDecoder->bandwidth;

                weightsQ13[0] = pDecoder->stereoWeightsQ13[0];
                weightsQ13[1] = pDecoder->stereoWeightsQ13[1];
                mdaopus_silk_decode_frame_parameters(pRD, ch, &cond, &frame, weightsQ13, &flag);
                if (c == 0) {
                    pDecoder->stereoWeightsQ13[0] = weightsQ13[0];
                    pDecoder->stereoWeightsQ13[1] = weightsQ13[1];
                    midOnly = flag;
                } else {
                    sideCoded = MDAOPUS_TRUE;
                }

                mdaopus_silk_reconstruct_frame(ch, &frame, pDecoder->bandwidth, subframeCount);
                mdaopus_silk_remember_frame(ch, &frame, pDecoder->bandwidth, subframeCount);
                prevCoded[c] = MDAOPUS_TRUE;
                prevVoiced[c] = (frame.signalType == MDAOPUS_SILK_SIGNAL_VOICED);
            }

            mdaopus_silk_output_frame(pDecoder, isStereoPacket, sideCoded, subframeCount, outputChannels, pOut48k + (mdaopus_uint32)f * frameLength * pDecoder->resampler[0].factor * outputChannels);
        }
    }

    return (mdaopus_uint32)(frameDurationMs * 48);
}

/*
Conceals one Opus frame's worth of SILK output (frameDurationMs of 10, 20, 40 or 60 ms).
*/
static mdaopus_uint32 mdaopus_silk_conceal(mdaopus_silk_decoder* pDecoder, mdaopus_bool32 isStereoPacket, mdaopus_int32 frameDurationMs, mdaopus_int32 outputChannels, float* pOut48k)
{
    mdaopus_int32 silkFrameCount = (frameDurationMs <= 20) ? 1 : frameDurationMs / 20;
    mdaopus_int32 subframeCount = (frameDurationMs == 10) ? 2 : 4;
    mdaopus_int32 frameLength = subframeCount * mdaopus_silk_subframe_length(pDecoder->bandwidth);
    mdaopus_int32 f;

    for (f = 0; f < silkFrameCount; f += 1) {
        mdaopus_bool32 sideCoded = MDAOPUS_FALSE;
        mdaopus_silk_conceal_channel(pDecoder, &pDecoder->channel[0], subframeCount);
        if (isStereoPacket && pDecoder->channel[1].hasHistory) {
            mdaopus_silk_conceal_channel(pDecoder, &pDecoder->channel[1], subframeCount);
            sideCoded = MDAOPUS_TRUE;
        }
        mdaopus_silk_output_frame(pDecoder, isStereoPacket, sideCoded, subframeCount, outputChannels, pOut48k + (mdaopus_uint32)f * frameLength * pDecoder->resampler[0].factor * outputChannels);
    }

    return (mdaopus_uint32)(frameDurationMs * 48);
}

/* CELT tables for the 48 kHz Opus modes (frame sizes 2.5, 5, 10 and 20 ms, 21 bands). The band layout,
   allocation table and PDFs are transcribed from RFC 6716 Section 4.3; the window, band logarithms and
   PVQ codebook sizes are computed from the formulas given there. */

/* RFC 6716 Table 55: first MDCT bin of each band for a 2.5 ms frame; scale by frame size / 120 */
static const mdaopus_int16 mdaopus_celt_band_start[22] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28, 34, 40, 48, 60, 78, 100,
};

/* ceil(8*log2(width)) of the 2.5 ms band widths in 1/8 bit (used by the split decoding of Section 4.3.4.4) */
static const mdaopus_uint8 mdaopus_celt_band_log2_width[21] = {
    0, 0, 0, 0, 0, 0, 0, 0, 8, 8, 8, 8, 16, 16, 16, 21, 21, 24, 29, 34, 36,
};

/* RFC 6716 Table 57: 1/32 bit per MDCT bin, [band][quality] */
static const mdaopus_uint8 mdaopus_celt_static_allocation[21][11] = {
    { 0, 90, 110, 118, 126, 134, 144, 152, 162, 172, 200 },
    { 0, 80, 100, 110, 119, 127, 137, 145, 155, 165, 200 },
    { 0, 75, 90, 103, 112, 120, 130, 138, 148, 158, 200 },
    { 0, 69, 84, 93, 104, 114, 124, 132, 142, 152, 200 },
    { 0, 63, 78, 86, 95, 103, 113, 123, 133, 143, 200 },
    { 0, 56, 71, 80, 89, 97, 107, 117, 127, 137, 200 },
    { 0, 49, 65, 75, 83, 91, 101, 111, 121, 131, 200 },
    { 0, 40, 58, 70, 78, 85, 95, 105, 115, 125, 200 },
    { 0, 34, 51, 65, 72, 78, 88, 98, 108, 118, 198 },
    { 0, 29, 45, 59, 66, 72, 82, 92, 102, 112, 193 },
    { 0, 20, 39, 53, 60, 66, 76, 86, 96, 106, 188 },
    { 0, 18, 32, 47, 54, 60, 70, 80, 90, 100, 183 },
    { 0, 10, 26, 40, 47, 54, 64, 74, 84, 94, 178 },
    { 0, 0, 20, 31, 39, 47, 57, 67, 77, 87, 173 },
    { 0, 0, 12, 23, 32, 41, 51, 61, 71, 81, 168 },
    { 0, 0, 0, 15, 25, 35, 45, 55, 65, 75, 163 },
    { 0, 0, 0, 4, 17, 29, 39, 49, 59, 69, 158 },
    { 0, 0, 0, 0, 12, 23, 33, 43, 53, 63, 153 },
    { 0, 0, 0, 0, 1, 16, 26, 36, 46, 56, 148 },
    { 0, 0, 0, 0, 0, 10, 15, 20, 30, 45, 129 },
    { 0, 0, 0, 0, 0, 1, 1, 1, 1, 20, 104 },
};

/* RFC 6716 Table 58, ft = 128 */
static const mdaopus_uint8 mdaopus_celt_trim_icdf[11] = {
    126, 124, 119, 109, 87, 41, 19, 9, 4, 2, 0,
};

/* RFC 6716 Table 56: spread {7, 2, 21, 2}/32 */
static const mdaopus_uint8 mdaopus_celt_spread_icdf[4] = {
    25, 23, 2, 0,
};

/* RFC 6716 Table 56: tapset {2, 1, 1}/4 */
static const mdaopus_uint8 mdaopus_celt_tapset_icdf[3] = {
    2, 1, 0,
};

/* RFC 6716 Tables 60-63: [LM][transient][tf_select][tf_change] */
static const mdaopus_int8 mdaopus_celt_tf_adjust[4][2][2][2] = {
    {
        {
            { 0, -1 },
            { 0, -1 },
        },
        {
            { 0, -1 },
            { 0, -1 },
        },
    },
    {
        {
            { 0, -1 },
            { 0, -2 },
        },
        {
            { 1, 0 },
            { 1, -1 },
        },
    },
    {
        {
            { 0, -2 },
            { 0, -3 },
        },
        {
            { 2, 0 },
            { 1, -1 },
        },
    },
    {
        {
            { 0, -2 },
            { 0, -3 },
        },
        {
            { 3, 0 },
            { 1, -1 },
        },
    },
};

/* RFC 6716 Section 4.3.7: W(n) = sin(pi/2 * sin(pi/2 * (n+1/2)/L)^2), L = 120 */
static const float mdaopus_celt_window[120] = {
    6.728696598e-05f, 6.055134836e-04f, 1.681596964e-03f, 3.294796217e-03f,
    5.443994286e-03f, 8.127692298e-03f, 1.134400137e-02f, 1.509063266e-02f,
    1.936488568e-02f, 2.416363494e-02f, 2.948331519e-02f, 3.531990532e-02f,
    4.166891112e-02f, 4.852534719e-02f, 5.588371809e-02f, 6.373799903e-02f,
    7.208161639e-02f, 8.090742820e-02f, 9.020770497e-02f, 9.997411110e-02f,
    1.101976870e-01f, 1.208688327e-01f, 1.319772922e-01f, 1.435121404e-01f,
    1.554617710e-01f, 1.678138875e-01f, 1.805554963e-01f, 1.936729023e-01f,
    2.071517081e-01f, 2.209768157e-01f, 2.351324319e-01f, 2.496020777e-01f,
    2.643686005e-01f, 2.794141909e-01f, 2.947204031e-01f, 3.102681796e-01f,
    3.260378793e-01f, 3.420093109e-01f, 3.581617686e-01f, 3.744740739e-01f,
    3.909246190e-01f, 4.074914159e-01f, 4.241521480e-01f, 4.408842254e-01f,
    4.576648433e-01f, 4.744710435e-01f, 4.912797781e-01f, 5.080679758e-01f,
    5.248126103e-01f, 5.414907695e-01f, 5.580797268e-01f, 5.745570127e-01f,
    5.909004863e-01f, 6.070884077e-01f, 6.230995089e-01f, 6.389130644e-01f,
    6.545089597e-01f, 6.698677588e-01f, 6.849707684e-01f, 6.998001000e-01f,
    7.143387292e-01f, 7.285705501e-01f, 7.424804278e-01f, 7.560542452e-01f,
    7.692789456e-01f, 7.821425714e-01f, 7.946342966e-01f, 8.067444548e-01f,
    8.184645620e-01f, 8.297873333e-01f, 8.407066947e-01f, 8.512177889e-01f,
    8.613169753e-01f, 8.710018253e-01f, 8.802711110e-01f, 8.891247894e-01f,
    8.975639809e-01f, 9.055909426e-01f, 9.132090374e-01f, 9.204226976e-01f,
    9.272373849e-01f, 9.336595458e-01f, 9.396965634e-01f, 9.453567058e-01f,
    9.506490713e-01f, 9.555835306e-01f, 9.601706671e-01f, 9.644217143e-01f,
    9.683484924e-01f, 9.719633427e-01f, 9.752790611e-01f, 9.783088315e-01f,
    9.810661583e-01f, 9.835647985e-01f, 9.858186949e-01f, 9.878419093e-01f,
    9.896485566e-01f, 9.912527399e-01f, 9.926684871e-01f, 9.939096889e-01f,
    9.949900387e-01f, 9.959229739e-01f, 9.967216201e-01f, 9.973987370e-01f,
    9.979666665e-01f, 9.984372840e-01f, 9.988219514e-01f, 9.991314738e-01f,
    9.993760575e-01f, 9.995652726e-01f, 9.997080167e-01f, 9.998124830e-01f,
    9.998861299e-01f, 9.999356547e-01f, 9.999669698e-01f, 9.999851814e-01f,
    9.999945721e-01f, 9.999985861e-01f, 9.999998167e-01f, 9.999999977e-01f,
};

/* ceil(8*log2(n)) for n = 0..24, the conservative band-count logarithm of RFC 6716 Section 4.3.3 */
static const mdaopus_uint8 mdaopus_celt_log2_frac_ceil[25] = {
    0, 0, 8, 13, 16, 19, 21, 23, 24, 26, 27, 28, 29, 30, 31, 32,
    32, 33, 34, 34, 35, 36, 36, 37, 37,
};

/* The following constants are not printed in RFC 6716, which instead requires implementations to use the same values
   as the reference decoder (Sections 4.3.2.1, 4.3.3 and 4.3.6). They are reproduced here as plain numbers. */
/* Laplace model of the coarse energy (RFC 6716 Section 4.3.2.1): [LM][intra][band*2 + {probability of zero, decay}] */
static const mdaopus_uint8 mdaopus_celt_energy_laplace_model[4][2][42] = {
    {
        {
            72, 127, 65, 129, 66, 128, 65, 128, 64, 128, 62, 128, 64, 128,
            64, 128, 92, 78, 92, 79, 92, 78, 90, 79, 116, 41, 115, 40,
            114, 40, 132, 26, 132, 26, 145, 17, 161, 12, 176, 10, 177, 11,
        },
        {
            24, 179, 48, 138, 54, 135, 54, 132, 53, 134, 56, 133, 55, 132,
            55, 132, 61, 114, 70, 96, 74, 88, 75, 88, 87, 74, 89, 66,
            91, 67, 100, 59, 108, 50, 120, 40, 122, 37, 97, 43, 78, 50,
        },
    },
    {
        {
            83, 78, 84, 81, 88, 75, 86, 74, 87, 71, 90, 73, 93, 74,
            93, 74, 109, 40, 114, 36, 117, 34, 117, 34, 143, 17, 145, 18,
            146, 19, 162, 12, 165, 10, 178, 7, 189, 6, 190, 8, 177, 9,
        },
        {
            23, 178, 54, 115, 63, 102, 66, 98, 69, 99, 74, 89, 71, 91,
            73, 91, 78, 89, 86, 80, 92, 66, 93, 64, 102, 59, 103, 60,
            104, 60, 117, 52, 123, 44, 138, 35, 133, 31, 97, 38, 77, 45,
        },
    },
    {
        {
            61, 90, 93, 60, 105, 42, 107, 41, 110, 45, 116, 38, 113, 38,
            112, 38, 124, 26, 132, 27, 136, 19, 140, 20, 155, 14, 159, 16,
            158, 18, 170, 13, 177, 10, 187, 8, 192, 6, 175, 9, 159, 10,
        },
        {
            21, 178, 59, 110, 71, 86, 75, 85, 84, 83, 91, 66, 88, 73,
            87, 72, 92, 75, 98, 72, 105, 58, 107, 54, 115, 52, 114, 55,
            112, 56, 129, 51, 132, 40, 150, 33, 140, 29, 98, 35, 77, 42,
        },
    },
    {
        {
            42, 121, 96, 66, 108, 43, 111, 40, 117, 44, 123, 32, 120, 36,
            119, 33, 127, 33, 134, 34, 139, 21, 147, 23, 152, 20, 158, 25,
            154, 26, 166, 21, 173, 16, 184, 13, 184, 10, 150, 13, 139, 15,
        },
        {
            22, 178, 63, 114, 74, 82, 84, 83, 92, 82, 103, 62, 96, 72,
            96, 67, 101, 73, 107, 72, 113, 55, 118, 52, 125, 52, 118, 52,
            117, 55, 135, 49, 137, 39, 157, 32, 145, 29, 97, 33, 77, 40,
        },
    },
};

/* Mean log2 energy per band removed before coding (RFC 6716 Section 4.3.6) */
static const float mdaopus_celt_band_mean_energy[25] = {
    6.437500f, 6.250000f, 5.750000f, 5.312500f, 5.062500f,
    4.812500f, 4.500000f, 4.375000f, 4.875000f, 4.687500f,
    4.562500f, 4.437500f, 4.875000f, 4.625000f, 4.312500f,
    4.500000f, 4.375000f, 4.625000f, 4.750000f, 4.437500f,
    3.750000f, 3.750000f, 3.750000f, 3.750000f, 3.750000f,
};

/* Inter-frame energy prediction coefficient alpha per LM (RFC 6716 Section 4.3.2.1), Q15 */
static const mdaopus_int16 mdaopus_celt_energy_pred_coef_Q15[4] = {
    29440, 26112, 21248, 16384,
};

/* Intra-frame energy prediction coefficient beta per LM for inter frames (RFC 6716 Section 4.3.2.1), Q15; intra frames use 4915 */
static const mdaopus_int16 mdaopus_celt_energy_beta_coef_Q15[4] = {
    30147, 22282, 12124, 6554,
};

/* Offset into mdaopus_celt_pulse_cache_bits of the row for [LM + 1][band] (LM = -1..3), -1 for one-sample bands */
static const mdaopus_int16 mdaopus_celt_pulse_cache_index[5][21] = {
    { -1, -1, -1, -1, -1, -1, -1, -1, 0, 0, 0, 0, 41, 41, 41, 82, 82, 123, 164, 200, 222 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 41, 41, 41, 41, 123, 123, 123, 164, 164, 240, 266, 283, 295 },
    { 41, 41, 41, 41, 41, 41, 41, 41, 123, 123, 123, 123, 240, 240, 240, 266, 266, 305, 318, 328, 336 },
    { 123, 123, 123, 123, 123, 123, 123, 123, 240, 240, 240, 240, 305, 305, 305, 318, 318, 343, 351, 358, 364 },
    { 240, 240, 240, 240, 240, 240, 240, 240, 305, 305, 305, 305, 343, 343, 343, 351, 351, 370, 376, 382, 387 },
};

/* Rows of allowed pulse counts: length, then bits - 1 (1/8 bit units) per pulse count (RFC 6716 Section 4.3.4.1) */
static const mdaopus_uint8 mdaopus_celt_pulse_cache_bits[392] = {
    40, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    7, 7, 7, 7, 7, 7, 7, 7, 7, 40, 15, 23, 28, 31, 34, 36,
    38, 39, 41, 42, 43, 44, 45, 46, 47, 47, 49, 50, 51, 52, 53, 54,
    55, 55, 57, 58, 59, 60, 61, 62, 63, 63, 65, 66, 67, 68, 69, 70,
    71, 71, 40, 20, 33, 41, 48, 53, 57, 61, 64, 66, 69, 71, 73, 75,
    76, 78, 80, 82, 85, 87, 89, 91, 92, 94, 96, 98, 101, 103, 105, 107,
    108, 110, 112, 114, 117, 119, 121, 123, 124, 126, 128, 40, 23, 39, 51, 60,
    67, 73, 79, 83, 87, 91, 94, 97, 100, 102, 105, 107, 111, 115, 118, 121,
    124, 126, 129, 131, 135, 139, 142, 145, 148, 150, 153, 155, 159, 163, 166, 169,
    172, 174, 177, 179, 35, 28, 49, 65, 78, 89, 99, 107, 114, 120, 126, 132,
    136, 141, 145, 149, 153, 159, 165, 171, 176, 180, 185, 189, 192, 199, 205, 211,
    216, 220, 225, 229, 232, 239, 245, 251, 21, 33, 58, 79, 97, 112, 125, 137,
    148, 157, 166, 174, 182, 189, 195, 201, 207, 217, 227, 235, 243, 251, 17, 35,
    63, 86, 106, 123, 139, 152, 165, 177, 187, 197, 206, 214, 222, 230, 237, 250,
    25, 31, 55, 75, 91, 105, 117, 128, 138, 146, 154, 161, 168, 174, 180, 185,
    190, 200, 208, 215, 222, 229, 235, 240, 245, 255, 16, 36, 65, 89, 110, 128,
    144, 159, 173, 185, 196, 207, 217, 226, 234, 242, 250, 11, 41, 74, 103, 128,
    151, 172, 191, 209, 225, 241, 255, 9, 43, 79, 110, 138, 163, 186, 207, 227,
    246, 12, 39, 71, 99, 123, 144, 164, 182, 198, 214, 228, 241, 253, 9, 44,
    81, 113, 142, 168, 192, 214, 235, 255, 7, 49, 90, 127, 160, 191, 220, 247,
    6, 51, 95, 134, 170, 203, 234, 7, 47, 87, 123, 155, 184, 212, 237, 6,
    52, 97, 137, 174, 208, 240, 5, 57, 106, 151, 192, 231, 5, 59, 111, 158,
    202, 243, 5, 55, 103, 147, 187, 224, 5, 60, 113, 161, 206, 248, 4, 65,
    122, 175, 224, 4, 67, 127, 182, 234,
};

/* Per-band allocation maximums (RFC 6716 Section 4.3.3): index [2*LM + stereo][band], actual cap = (caps + 64) * channels * N / 4 */
static const mdaopus_uint8 mdaopus_celt_allocation_caps[8][21] = {
    { 224, 224, 224, 224, 224, 224, 224, 224, 160, 160, 160, 160, 185, 185, 185, 178, 178, 168, 134, 61, 37 },
    { 224, 224, 224, 224, 224, 224, 224, 224, 240, 240, 240, 240, 207, 207, 207, 198, 198, 183, 144, 66, 40 },
    { 160, 160, 160, 160, 160, 160, 160, 160, 185, 185, 185, 185, 193, 193, 193, 183, 183, 172, 138, 64, 38 },
    { 240, 240, 240, 240, 240, 240, 240, 240, 207, 207, 207, 207, 204, 204, 204, 193, 193, 180, 143, 66, 40 },
    { 185, 185, 185, 185, 185, 185, 185, 185, 193, 193, 193, 193, 193, 193, 193, 183, 183, 172, 138, 65, 39 },
    { 207, 207, 207, 207, 207, 207, 207, 207, 204, 204, 204, 204, 201, 201, 201, 188, 188, 176, 141, 66, 40 },
    { 193, 193, 193, 193, 193, 193, 193, 193, 193, 193, 193, 193, 194, 194, 194, 184, 184, 173, 139, 65, 39 },
    { 204, 204, 204, 204, 204, 204, 204, 204, 201, 201, 201, 201, 198, 198, 198, 187, 187, 175, 140, 66, 40 },
};


/************************************************************************************************************************************************************
*************************************************************************************************************************************************************

CELT Decoder (RFC 6716 Section 4.3)

Everything here is single precision floating point, which is what the normative decoder uses for the MDCT layer. The
bit allocation (Section 4.3.3) and everything that steers the range decoder is integer arithmetic and must be bit-exact.

*************************************************************************************************************************************************************
************************************************************************************************************************************************************/
#define MDAOPUS_CELT_BITRES              3           /* Allocation is done in 1/8 bit units. */
#define MDAOPUS_CELT_MAX_FINE_BITS       8
#define MDAOPUS_CELT_SHORT_BLOCK         120         /* 2.5 ms. */
#define MDAOPUS_CELT_POSTFILTER_MIN_PERIOD   15
#define MDAOPUS_CELT_MAX_SPECTRUM        (MDAOPUS_CELT_MAX_FRAME * 2)
#define MDAOPUS_CELT_NORM_SIZE           (8 * 78)    /* Normalized spectrum kept for folding: all bands but the last, at 20 ms. */

/* Section 4.3.4.3, Table 59 */
#define MDAOPUS_CELT_SPREAD_NONE         0
#define MDAOPUS_CELT_SPREAD_LIGHT        1
#define MDAOPUS_CELT_SPREAD_NORMAL       2
#define MDAOPUS_CELT_SPREAD_AGGRESSIVE   3

/* The pseudo-random generator shared by noise filling and anti-collapse. */
static MDAOPUS_INLINE mdaopus_uint32 mdaopus_celt_lcg(mdaopus_uint32 seed)
{
    return 1664525u * seed + 1013904223u;
}

static MDAOPUS_INLINE mdaopus_int32 mdaopus_celt_band_width(mdaopus_int32 band, mdaopus_int32 LM)
{
    return (mdaopus_celt_band_start[band + 1] - mdaopus_celt_band_start[band]) << LM;
}

static MDAOPUS_INLINE mdaopus_int32 mdaopus_celt_band_bin(mdaopus_int32 band, mdaopus_int32 LM)
{
    return mdaopus_celt_band_start[band] << LM;
}


/*
FFT and inverse MDCT (Section 4.3.7).

The inverse MDCT of M coefficients is computed as a DCT-IV of size M, which in turn is computed with a complex FFT of
size M/2: t[j] = (X[2j] + i*X[M-1-2j]) * exp(-i*pi*j/M), U = FFT(t), c[2p] = Re(U[p]*exp(-i*pi*(p+1/4)/M)),
c[M-1-2p] = -Im(U[p]*exp(-i*pi*(p+1/4)/M)). The 2M outputs of the IMDCT are then c[M/2..M), -c reversed, -c[0..M/2).
*/
static void mdaopus_mdct_tables_init(mdaopus_mdct_tables* pTables)
{
    mdaopus_int32 k;
    mdaopus_int32 M;
    mdaopus_int32 offset = 0;

    for (k = 0; k < 480; k += 1) {
        double a = -2.0 * MDAOPUS_PI * (double)k / 480.0;
        pTables->twiddle[k].re = (float)cos(a);
        pTables->twiddle[k].im = (float)sin(a);
    }

    /* Combined pre- and post-rotation per transform size: entry p holds exp(-i*pi*(p+1/4)/M) and we recompute the pre-rotation from the same table. */
    for (M = 120; M <= 960; M *= 2) {
        for (k = 0; k < M/2; k += 1) {
            double a = -MDAOPUS_PI * ((double)k + 0.25) / (double)M;
            pTables->mdctTwiddle[offset + k].re = (float)cos(a);
            pTables->mdctTwiddle[offset + k].im = (float)sin(a);
        }
        offset += M/2;
    }
}

static MDAOPUS_INLINE mdaopus_cpx mdaopus_cpx_mul(mdaopus_cpx a, mdaopus_cpx b)
{
    mdaopus_cpx r;
    r.re = a.re*b.re - a.im*b.im;
    r.im = a.re*b.im + a.im*b.re;
    return r;
}

/* Recursive mixed radix (2, 3, 5) decimation in time. n divides 480. Input is read with the given stride. */
static void mdaopus_fft(const mdaopus_mdct_tables* pTables, const mdaopus_cpx* pIn, mdaopus_int32 inStride, mdaopus_cpx* pOut, mdaopus_int32 n)
{
    mdaopus_int32 radix;
    mdaopus_int32 m;
    mdaopus_int32 twStep = 480 / n;
    mdaopus_int32 k, r;

    if (n == 1) {
        pOut[0] = pIn[0];
        return;
    }

    if ((n % 5) == 0 && (n % 2) != 0 && (n % 3) != 0) {
        radix = 5;
    } else if ((n % 3) == 0 && (n % 2) != 0) {
        radix = 3;
    } else if ((n % 2) == 0) {
        radix = 2;
    } else {
        radix = (n % 3 == 0) ? 3 : 5;
    }
    m = n / radix;

    /* Sub-transforms of the decimated sequences land in consecutive blocks of pOut. */
    for (r = 0; r < radix; r += 1) {
        mdaopus_fft(pTables, pIn + r*inStride, inStride*radix, pOut + r*m, m);
    }

    /* Butterflies. */
    for (k = 0; k < m; k += 1) {
        mdaopus_cpx x[5];
        mdaopus_cpx y[5];
        for (r = 0; r < radix; r += 1) {
            x[r] = pOut[r*m + k];
            if (r > 0) {
                x[r] = mdaopus_cpx_mul(x[r], pTables->twiddle[(r*k*twStep) % 480]);
            }
        }
        for (r = 0; r < radix; r += 1) {
            mdaopus_int32 s;
            y[r].re = 0;
            y[r].im = 0;
            for (s = 0; s < radix; s += 1) {
                /* exp(-2*pi*i*r*s/radix) */
                mdaopus_cpx w = pTables->twiddle[((r*s) % radix) * (480 / radix)];
                mdaopus_cpx t = mdaopus_cpx_mul(x[s], w);
                y[r].re += t.re;
                y[r].im += t.im;
            }
        }
        for (r = 0; r < radix; r += 1) {
            pOut[r*m + k] = y[r];
        }
    }
}

/*
Inverse MDCT of M coefficients read with stride `stride` from pX, producing the windowed 2M-sample output of the frame
and adding it into pOut (M + overlap samples: the first `overlap` samples are the cross-fade with the previous frame's
tail, the last `overlap` samples are the new tail). See the layout discussion at mdaopus_celt_synthesize().
*/
static void mdaopus_imdct_add(const mdaopus_mdct_tables* pTables, const float* pX, mdaopus_int32 stride, mdaopus_int32 M, float* pOut)
{
    mdaopus_cpx t[480];
    mdaopus_cpx U[480];
    float c[MDAOPUS_CELT_MAX_FRAME];
    const mdaopus_cpx* post;
    mdaopus_int32 H = M/2;
    mdaopus_int32 offset = 0;
    mdaopus_int32 half = (M - MDAOPUS_CELT_OVERLAP) / 2;     /* Zero part of the low-overlap window on each side. */
    mdaopus_int32 j, n;

    for (j = 120; j < M; j *= 2) {
        offset += j/2;
    }
    post = pTables->mdctTwiddle + offset;

    for (j = 0; j < H; j += 1) {
        /* Pre-rotation exp(-i*pi*j/M). The table holds exp(-i*pi*(j+1/4)/M); rotate back by exp(i*pi/(4M)). */
        mdaopus_cpx pre;
        mdaopus_cpx in;
        double a = -MDAOPUS_PI * (double)j / (double)M;
        pre.re = (float)cos(a);
        pre.im = (float)sin(a);
        in.re = pX[(2*j) * stride];
        in.im = pX[(M - 1 - 2*j) * stride];
        t[j] = mdaopus_cpx_mul(in, pre);
    }

    mdaopus_fft(pTables, t, 1, U, H);

    for (j = 0; j < H; j += 1) {
        mdaopus_cpx v = mdaopus_cpx_mul(U[j], post[j]);
        c[2*j]         =  v.re;
        c[M - 1 - 2*j] = -v.im;
    }

    /* Unfold into the 2M sample frame and apply the window. Sample n of the frame is y[n]:
         y[n] =  c[n + M/2]          for 0 <= n < M/2
         y[n] = -c[3M/2 - 1 - n]     for M/2 <= n < 3M/2
         y[n] = -c[n - 3M/2]         for 3M/2 <= n < 2M
       The window is zero for the first and last `half` samples, rises over the next `overlap`, is one in between. We
       only need the samples from `half` to 2M - half, i.e. M + overlap of them. */
    for (n = 0; n < M + MDAOPUS_CELT_OVERLAP; n += 1) {
        mdaopus_int32 m = n + half;
        float y;
        float w;
        if (m < M/2) {
            y = c[m + M/2];
        } else if (m < 3*M/2) {
            y = -c[3*M/2 - 1 - m];
        } else {
            y = -c[m - 3*M/2];
        }
        if (n < MDAOPUS_CELT_OVERLAP) {
            w = mdaopus_celt_window[n];
        } else if (n >= M) {
            w = mdaopus_celt_window[M + MDAOPUS_CELT_OVERLAP - 1 - n];
        } else {
            w = 1.0f;
        }
        pOut[n] += y * w;
    }
}


/*
Laplace decoding of the coarse energy residual (Section 4.3.2.1). fs is the probability of zero in Q15, decay the
decay per unit of magnitude in Q14. The total frequency is 32768. Every symbol keeps a minimum frequency of 1, and
the mass left after the zero symbol is spread geometrically over the positive and negative values until the per-sign
frequency reaches that minimum, after which all remaining values get the minimum.
*/
static mdaopus_int32 mdaopus_celt_decode_laplace(mdaopus_range_decoder* pRD, mdaopus_uint32 fs, mdaopus_uint32 decay)
{
    mdaopus_uint32 fm = mdaopus_range_decoder_decode(pRD, 32768);
    mdaopus_uint32 fl = 0;
    mdaopus_int32 value = 0;

    if (fm >= fs) {
        /* Non-zero. Frequency of magnitude 1 (per sign): the remaining mass minus the 2*16 minimum frequencies kept for the tail, decayed once. */
        value = 1;
        fl = fs;
        fs = (((32768 - 32 - fs) * (16384 - decay)) >> 15) + 1;
        while (fs > 1 && fm >= fl + 2*fs) {
            fs *= 2;
            fl += fs;
            fs = (((fs - 2) * decay) >> 15) + 1;
            value += 1;
        }
        if (fs <= 1) {
            /* The tail: all remaining values have frequency 1 for each sign. */
            mdaopus_uint32 di = (fm - fl) >> 1;
            value += (mdaopus_int32)di;
            fl += 2*di;
        }
        if (fm < fl + fs) {
            value = -value;
        } else {
            fl += fs;
        }
    }

    mdaopus_range_decoder_update(pRD, fl, mdaopus_min_i32((mdaopus_int32)(fl + fs), 32768), 32768);
    return value;
}


/*
Section 4.3.2.1: coarse energy. pEnergy holds the previous frame's energies on input and is updated in place.
*/
static void mdaopus_celt_decode_coarse_energy(mdaopus_range_decoder* pRD, mdaopus_celt_decoder* pDecoder, mdaopus_int32 start, mdaopus_int32 end, mdaopus_int32 C, mdaopus_int32 LM, mdaopus_bool32 intra, mdaopus_uint32 budgetBits)
{
    static const mdaopus_uint8 smallEnergyICDF[3] = { 2, 1, 0 };
    const mdaopus_uint8* model = mdaopus_celt_energy_laplace_model[LM][intra ? 1 : 0];
    float alpha = intra ? 0.0f : (float)mdaopus_celt_energy_pred_coef_Q15[LM] / 32768.0f;
    float beta  = intra ? 4915.0f / 32768.0f : (float)mdaopus_celt_energy_beta_coef_Q15[LM] / 32768.0f;
    float prev[2] = { 0, 0 };
    mdaopus_int32 i, c;

    for (i = start; i < end; i += 1) {
        for (c = 0; c < C; c += 1) {
            mdaopus_uint32 tell = mdaopus_range_decoder_tell(pRD);
            mdaopus_int32 qi;
            float q, oldE, tmp;

            if (budgetBits - tell >= 15) {
                qi = mdaopus_celt_decode_laplace(pRD, (mdaopus_uint32)model[2*i] << 7, (mdaopus_uint32)model[2*i + 1] << 6);
            } else if (budgetBits - tell >= 2) {
                qi = (mdaopus_int32)mdaopus_range_decoder_decode_icdf(pRD, smallEnergyICDF, 2);
                qi = (qi >> 1) ^ -(qi & 1);
            } else if (budgetBits - tell >= 1) {
                qi = -(mdaopus_int32)mdaopus_range_decoder_decode_bit(pRD, 1);
            } else {
                qi = -1;
            }

            q = (float)qi;
            oldE = mdaopus_max_f32(-9.0f, pDecoder->energy[c][i]);     /* Clamp the prediction so that the state stays bounded. */
            tmp = alpha*oldE + prev[c] + q;
            pDecoder->energy[c][i] = tmp;
            prev[c] = prev[c] + q - beta*q;
        }
    }
}

/* Section 4.3.2.2: fine energy. */
static void mdaopus_celt_decode_fine_energy(mdaopus_range_decoder* pRD, mdaopus_celt_decoder* pDecoder, mdaopus_int32 start, mdaopus_int32 end, mdaopus_int32 C, const mdaopus_int32* pFineBits)
{
    mdaopus_int32 i, c;
    for (i = start; i < end; i += 1) {
        if (pFineBits[i] <= 0) {
            continue;
        }
        for (c = 0; c < C; c += 1) {
            mdaopus_int32 q = (mdaopus_int32)mdaopus_range_decoder_decode_raw_bits(pRD, (mdaopus_uint32)pFineBits[i]);
            pDecoder->energy[c][i] += ((float)q + 0.5f) / (float)(1 << pFineBits[i]) - 0.5f;
        }
    }
}

/* Section 4.3.2.2: the leftover bits give one more bit of fine energy to the bands by priority. */
static void mdaopus_celt_decode_final_energy(mdaopus_range_decoder* pRD, mdaopus_celt_decoder* pDecoder, mdaopus_int32 start, mdaopus_int32 end, mdaopus_int32 C, const mdaopus_int32* pFineBits, const mdaopus_int32* pFinePriority, mdaopus_int32 bitsLeft)
{
    mdaopus_int32 priority, i, c;
    for (priority = 0; priority < 2; priority += 1) {
        for (i = start; i < end && bitsLeft >= C; i += 1) {
            if (pFineBits[i] >= MDAOPUS_CELT_MAX_FINE_BITS || pFinePriority[i] != priority) {
                continue;
            }
            for (c = 0; c < C; c += 1) {
                mdaopus_int32 q = (mdaopus_int32)mdaopus_range_decoder_decode_raw_bits(pRD, 1);
                pDecoder->energy[c][i] += ((float)q - 0.5f) / (float)(1 << (pFineBits[i] + 1));
                bitsLeft -= 1;
            }
        }
    }
}


/*
Section 4.3.1: time-frequency resolution changes.
*/
static void mdaopus_celt_decode_tf(mdaopus_range_decoder* pRD, mdaopus_int32 start, mdaopus_int32 end, mdaopus_bool32 transient, mdaopus_int32 LM, mdaopus_uint32 budgetBits, mdaopus_int32* pTF)
{
    mdaopus_uint32 tell = mdaopus_range_decoder_tell(pRD);
    mdaopus_uint32 logp = transient ? 2 : 4;
    mdaopus_bool32 selectReserved = (LM > 0) && (tell + logp + 1 <= budgetBits);
    mdaopus_int32 changed = 0;
    mdaopus_int32 current = 0;
    mdaopus_int32 select = 0;
    mdaopus_int32 i;

    if (selectReserved) {
        budgetBits -= 1;
    }
    for (i = start; i < end; i += 1) {
        if (tell + logp <= budgetBits) {
            current ^= (mdaopus_int32)mdaopus_range_decoder_decode_bit(pRD, logp);
            tell = mdaopus_range_decoder_tell(pRD);
            changed |= current;
        }
        pTF[i] = current;
        logp = transient ? 4 : 5;
    }
    /* tf_select is only coded when it makes a difference given the per-band flags. */
    if (selectReserved && mdaopus_celt_tf_adjust[LM][transient][0][changed] != mdaopus_celt_tf_adjust[LM][transient][1][changed]) {
        select = (mdaopus_int32)mdaopus_range_decoder_decode_bit(pRD, 1);
    }
    for (i = start; i < end; i += 1) {
        pTF[i] = mdaopus_celt_tf_adjust[LM][transient][select][pTF[i]];
    }
}


/*
Section 4.3.3: bit allocation.
*/
typedef struct
{
    mdaopus_int32 shapeBits[MDAOPUS_CELT_BANDS];      /* 1/8 bits for the PVQ of each band. */
    mdaopus_int32 fineBits[MDAOPUS_CELT_BANDS];       /* Fine energy bits per channel. */
    mdaopus_int32 finePriority[MDAOPUS_CELT_BANDS];
    mdaopus_int32 codedBands;
    mdaopus_int32 intensity;
    mdaopus_int32 dualStereo;
    mdaopus_int32 balance;
} mdaopus_celt_allocation;

/* Number of bits (1/8) for the static allocation entry of a band at quality q. */
static MDAOPUS_INLINE mdaopus_int32 mdaopus_celt_static_bits(mdaopus_int32 band, mdaopus_int32 q, mdaopus_int32 C, mdaopus_int32 LM)
{
    mdaopus_int32 N0 = mdaopus_celt_band_start[band + 1] - mdaopus_celt_band_start[band];
    return (C * N0 * mdaopus_celt_static_allocation[band][q] << LM) >> 2;
}

static void mdaopus_celt_compute_allocation(mdaopus_range_decoder* pRD, mdaopus_int32 start, mdaopus_int32 end, const mdaopus_int32* pBoost, const mdaopus_int32* pCap, mdaopus_int32 trim, mdaopus_int32 total, mdaopus_int32 C, mdaopus_int32 LM, mdaopus_celt_allocation* pAlloc)
{
    mdaopus_int32 thresh[MDAOPUS_CELT_BANDS];
    mdaopus_int32 trimOffset[MDAOPUS_CELT_BANDS];
    mdaopus_int32 bits1[MDAOPUS_CELT_BANDS];
    mdaopus_int32 bits2[MDAOPUS_CELT_BANDS];
    mdaopus_int32* bits = pAlloc->shapeBits;
    mdaopus_int32 allocFloor = C << MDAOPUS_CELT_BITRES;
    mdaopus_int32 stereo = (C > 1) ? 1 : 0;
    mdaopus_int32 skipReserve, intensityReserve = 0, dualReserve = 0;
    mdaopus_int32 skipStart = start;
    mdaopus_int32 lo, hi, j, psum, codedBands, left, perCoeff, balance;

    /* Reservations for the skip flag and, in stereo, the intensity and dual stereo parameters. */
    total = mdaopus_max_i32(total, 0);
    skipReserve = (total >= (1 << MDAOPUS_CELT_BITRES)) ? (1 << MDAOPUS_CELT_BITRES) : 0;
    total -= skipReserve;
    if (C == 2) {
        intensityReserve = mdaopus_celt_log2_frac_ceil[end - start + 1];   /* Bits to code one of end-start+1 values. */
        if (intensityReserve > total) {
            intensityReserve = 0;
        } else {
            total -= intensityReserve;
            dualReserve = (total >= (1 << MDAOPUS_CELT_BITRES)) ? (1 << MDAOPUS_CELT_BITRES) : 0;
            total -= dualReserve;
        }
    }

    /* Per-band minimum worth coding, and the trim bias. */
    for (j = start; j < end; j += 1) {
        mdaopus_int32 N0 = mdaopus_celt_band_start[j + 1] - mdaopus_celt_band_start[j];
        mdaopus_int32 N = N0 << LM;
        thresh[j] = mdaopus_max_i32(allocFloor, (3 * N << MDAOPUS_CELT_BITRES) >> 4);
        trimOffset[j] = (C * N0 * (trim - 5 - LM) * (end - j - 1) * (1 << (LM + MDAOPUS_CELT_BITRES))) >> 6;
        if (N == 1) {
            trimOffset[j] -= allocFloor;
        }
    }

    /* Find the highest quality of the static table that fits. */
    lo = 1;
    hi = 10;
    do {
        mdaopus_int32 mid = (lo + hi) >> 1;
        mdaopus_bool32 done = MDAOPUS_FALSE;
        psum = 0;
        for (j = end - 1; j >= start; j -= 1) {
            mdaopus_int32 b = mdaopus_celt_static_bits(j, mid, C, LM);
            if (b > 0) {
                b = mdaopus_max_i32(0, b + trimOffset[j]);
            }
            b += pBoost[j];
            if (b >= thresh[j] || done) {
                done = MDAOPUS_TRUE;
                psum += mdaopus_min_i32(b, pCap[j]);
            } else if (b >= allocFloor) {
                psum += allocFloor;
            }
        }
        if (psum > total) {
            hi = mid - 1;
        } else {
            lo = mid + 1;
        }
    } while (lo <= hi);
    hi = lo;
    lo -= 1;

    /* Interpolate between quality lo and hi in 64 steps. */
    for (j = start; j < end; j += 1) {
        bits1[j] = mdaopus_celt_static_bits(j, lo, C, LM);
        bits2[j] = (hi >= 11) ? pCap[j] : mdaopus_celt_static_bits(j, hi, C, LM);
        if (bits1[j] > 0) bits1[j] = mdaopus_max_i32(0, bits1[j] + trimOffset[j]);
        if (bits2[j] > 0) bits2[j] = mdaopus_max_i32(0, bits2[j] + trimOffset[j]);
        if (lo > 0) bits1[j] += pBoost[j];
        bits2[j] += pBoost[j];
        if (pBoost[j] > 0) skipStart = j;
        bits2[j] = mdaopus_max_i32(0, bits2[j] - bits1[j]);
    }
    lo = 0;
    hi = 64;
    for (j = 0; j < 6; j += 1) {
        mdaopus_int32 mid = (lo + hi) >> 1;
        mdaopus_bool32 done = MDAOPUS_FALSE;
        mdaopus_int32 k;
        psum = 0;
        for (k = end - 1; k >= start; k -= 1) {
            mdaopus_int32 b = bits1[k] + ((mid * bits2[k]) >> 6);
            if (b >= thresh[k] || done) {
                done = MDAOPUS_TRUE;
                psum += mdaopus_min_i32(b, pCap[k]);
            } else if (b >= allocFloor) {
                psum += allocFloor;
            }
        }
        if (psum > total) {
            hi = mid;
        } else {
            lo = mid;
        }
    }
    psum = 0;
    {
        mdaopus_bool32 done = MDAOPUS_FALSE;
        for (j = end - 1; j >= start; j -= 1) {
            mdaopus_int32 b = bits1[j] + ((lo * bits2[j]) >> 6);
            if (b < thresh[j] && !done) {
                b = (b >= allocFloor) ? allocFloor : 0;
            } else {
                done = MDAOPUS_TRUE;
            }
            b = mdaopus_min_i32(b, pCap[j]);
            bits[j] = b;
            psum += b;
        }
    }

    /* Band skipping, from the top down. A skipped band keeps one bit per channel for fine energy. */
    for (codedBands = end; ; codedBands -= 1) {
        mdaopus_int32 bandWidth, bandBits, rem;
        j = codedBands - 1;
        if (j <= skipStart) {
            total += skipReserve;    /* The first band, and boosted bands, are never skipped, so the flag is not coded. */
            break;
        }
        left = total - psum;
        perCoeff = left / (mdaopus_celt_band_start[codedBands] - mdaopus_celt_band_start[start]);
        left -= (mdaopus_celt_band_start[codedBands] - mdaopus_celt_band_start[start]) * perCoeff;
        rem = mdaopus_max_i32(left - (mdaopus_celt_band_start[j] - mdaopus_celt_band_start[start]), 0);
        bandWidth = mdaopus_celt_band_start[codedBands] - mdaopus_celt_band_start[j];
        bandBits = bits[j] + perCoeff * bandWidth + rem;
        if (bandBits >= mdaopus_max_i32(thresh[j], allocFloor + (1 << MDAOPUS_CELT_BITRES))) {
            if (mdaopus_range_decoder_decode_bit(pRD, 1)) {
                break;      /* The band is coded. */
            }
            psum += 1 << MDAOPUS_CELT_BITRES;
            bandBits -= 1 << MDAOPUS_CELT_BITRES;
        }
        /* Reclaim the band's bits. Fewer coded bands also make the intensity parameter cheaper, which is accounted for
           by swapping the old reservation for the new one in the allocated sum. */
        psum -= bits[j] + intensityReserve;
        if (intensityReserve > 0) {
            intensityReserve = mdaopus_celt_log2_frac_ceil[j - start + 1];
        }
        psum += intensityReserve;
        if (bandBits >= allocFloor) {
            psum += allocFloor;
            bits[j] = allocFloor;
        } else {
            bits[j] = 0;
        }
    }

    /* Intensity and dual stereo parameters. */
    pAlloc->intensity = 0;
    if (intensityReserve > 0) {
        pAlloc->intensity = start + (mdaopus_int32)mdaopus_range_decoder_decode_uint(pRD, (mdaopus_uint32)(codedBands + 1 - start));
    }
    if (pAlloc->intensity <= start) {
        total += dualReserve;
        dualReserve = 0;
    }
    pAlloc->dualStereo = 0;
    if (dualReserve > 0) {
        pAlloc->dualStereo = (mdaopus_int32)mdaopus_range_decoder_decode_bit(pRD, 1);
    }

    /* Spread what is left evenly over the coded bands. */
    left = total - psum;
    perCoeff = left / (mdaopus_celt_band_start[codedBands] - mdaopus_celt_band_start[start]);
    left -= (mdaopus_celt_band_start[codedBands] - mdaopus_celt_band_start[start]) * perCoeff;
    for (j = start; j < codedBands; j += 1) {
        bits[j] += perCoeff * (mdaopus_celt_band_start[j + 1] - mdaopus_celt_band_start[j]);
    }
    for (j = start; j < codedBands; j += 1) {
        mdaopus_int32 t = mdaopus_min_i32(left, mdaopus_celt_band_start[j + 1] - mdaopus_celt_band_start[j]);
        bits[j] += t;
        left -= t;
    }

    /* Split each band's bits between fine energy and shape. */
    balance = 0;
    for (j = start; j < codedBands; j += 1) {
        mdaopus_int32 N0 = mdaopus_celt_band_start[j + 1] - mdaopus_celt_band_start[j];
        mdaopus_int32 N = N0 << LM;
        mdaopus_int32 bit = bits[j] + balance;
        mdaopus_int32 excess;
        if (N > 1) {
            mdaopus_int32 den, offset, NClogN;
            excess = mdaopus_max_i32(bit - pCap[j], 0);
            bits[j] = bit - excess;
            /* One extra degree of freedom for stereo bands coded as mid/side. */
            den = C * N + ((C == 2 && N > 2 && !pAlloc->dualStereo && j < pAlloc->intensity) ? 1 : 0);
            NClogN = den * (mdaopus_celt_band_log2_width[j] + (LM << MDAOPUS_CELT_BITRES));
            /* Fine bits are offset by log2(N)/2 to compensate for the vector norm, less a fixed amount. */
            offset = (NClogN >> 1) - den * 21;
            if (N == 2) {
                offset += (den << MDAOPUS_CELT_BITRES) >> 2;
            }
            if (bits[j] + offset < (den * 2) << MDAOPUS_CELT_BITRES) {
                offset += NClogN >> 2;
            } else if (bits[j] + offset < (den * 3) << MDAOPUS_CELT_BITRES) {
                offset += NClogN >> 3;
            }
            pAlloc->fineBits[j] = mdaopus_max_i32(0, bits[j] + offset + (den << (MDAOPUS_CELT_BITRES - 1)));
            pAlloc->fineBits[j] = (pAlloc->fineBits[j] / den) >> MDAOPUS_CELT_BITRES;
            if (C * pAlloc->fineBits[j] > (bits[j] >> MDAOPUS_CELT_BITRES)) {
                pAlloc->fineBits[j] = (bits[j] >> stereo) >> MDAOPUS_CELT_BITRES;
            }
            pAlloc->fineBits[j] = mdaopus_min_i32(pAlloc->fineBits[j], MDAOPUS_CELT_MAX_FINE_BITS);
            pAlloc->finePriority[j] = (pAlloc->fineBits[j] * (den << MDAOPUS_CELT_BITRES) >= bits[j] + offset) ? 1 : 0;
            bits[j] -= (C * pAlloc->fineBits[j]) << MDAOPUS_CELT_BITRES;
        } else {
            /* A single sample only needs a sign; everything else is fine energy. */
            excess = mdaopus_max_i32(0, bit - allocFloor);
            bits[j] = bit - excess;
            pAlloc->fineBits[j] = 0;
            pAlloc->finePriority[j] = 1;
        }
        if (excess > 0) {
            mdaopus_int32 extraFine = mdaopus_min_i32(excess >> (stereo + MDAOPUS_CELT_BITRES), MDAOPUS_CELT_MAX_FINE_BITS - pAlloc->fineBits[j]);
            mdaopus_int32 extraBits = (extraFine * C) << MDAOPUS_CELT_BITRES;
            pAlloc->fineBits[j] += extraFine;
            pAlloc->finePriority[j] = (extraBits >= excess - balance) ? 1 : 0;
            excess -= extraBits;
        }
        balance = excess;
    }
    pAlloc->balance = balance;

    /* Skipped bands put all their bits into fine energy. */
    for (j = codedBands; j < end; j += 1) {
        pAlloc->fineBits[j] = (bits[j] >> stereo) >> MDAOPUS_CELT_BITRES;
        bits[j] = 0;
        pAlloc->finePriority[j] = (pAlloc->fineBits[j] < 1) ? 1 : 0;
    }
    pAlloc->codedBands = codedBands;
}

/* Section 4.3.4.1: the pulse count whose cost is nearest to (and the cost of a pulse count), via the pulse cache. */
static MDAOPUS_INLINE const mdaopus_uint8* mdaopus_celt_pulse_cache_row(mdaopus_int32 band, mdaopus_int32 LM)
{
    return mdaopus_celt_pulse_cache_bits + mdaopus_celt_pulse_cache_index[LM + 1][band];
}

static mdaopus_int32 mdaopus_celt_bits_to_pulses(mdaopus_int32 band, mdaopus_int32 LM, mdaopus_int32 bits)
{
    const mdaopus_uint8* row = mdaopus_celt_pulse_cache_row(band, LM);
    mdaopus_int32 lo = 0;
    mdaopus_int32 hi = row[0];
    mdaopus_int32 i;
    bits -= 1;
    for (i = 0; i < 6; i += 1) {
        mdaopus_int32 mid = (lo + hi + 1) >> 1;
        if ((mdaopus_int32)row[mid] >= bits) {
            hi = mid;
        } else {
            lo = mid;
        }
    }
    {
        mdaopus_int32 r = (bits - ((lo == 0) ? -1 : (mdaopus_int32)row[lo]) <= (mdaopus_int32)row[hi] - bits) ? lo : hi;
        return r;
    }
}

static mdaopus_int32 mdaopus_celt_pulses_to_bits(mdaopus_int32 band, mdaopus_int32 LM, mdaopus_int32 pulses)
{
    const mdaopus_uint8* row = mdaopus_celt_pulse_cache_row(band, LM);
    return (pulses == 0) ? 0 : (mdaopus_int32)row[pulses] + 1;
}

/* Section 4.3.4.1: the allowed pulse counts are 1..7, 8..15, then even values, multiples of 4, and so on. */
static MDAOPUS_INLINE mdaopus_int32 mdaopus_celt_pulse_count(mdaopus_int32 index)
{
    return (index < 8) ? index : ((8 + (index & 7)) << ((index >> 3) - 1));
}


/*
Section 4.3.4.2: PVQ decoding. Decodes the codeword index with ft = V(N, K) and converts it to the pulse vector with
the procedure of the RFC. V(n, k) is computed on the fly: the row for n = N by the recurrence going up, and the rows
for smaller n by the same recurrence going down (V(n-1, k) = V(n, k) - V(n, k-1) - V(n-1, k-1)). Codebooks are
limited to 32 bits by the split decoding, so unsigned 32-bit arithmetic is exact.
*/
static void mdaopus_celt_decode_pvq(mdaopus_range_decoder* pRD, mdaopus_int32* pY, mdaopus_int32 N, mdaopus_int32 K)
{
    mdaopus_uint32 row[129];     /* V(n, k) for the current n, k = 0..K. */
    mdaopus_uint32 rowDown[129]; /* V(n-1, k). */
    mdaopus_uint32 index;
    mdaopus_int32 n, k, j;

    MDAOPUS_ASSERT(K <= 128);

    /* Row for n = N, built up from V(0, k): in place with k increasing, row[k] still holds V(n-1, k), row[k-1]
       already holds V(n, k-1) and prevK1 holds V(n-1, k-1). */
    row[0] = 1;
    for (k = 1; k <= K; k += 1) row[k] = 0;
    for (n = 1; n <= N; n += 1) {
        mdaopus_uint32 prevK1 = 1;
        for (k = 1; k <= K; k += 1) {
            mdaopus_uint32 vn1k = row[k];
            row[k] = vn1k + row[k - 1] + prevK1;
            prevK1 = vn1k;
        }
    }

    index = mdaopus_range_decoder_decode_uint(pRD, row[K]);

    k = K;
    for (j = 0; j < N; j += 1) {
        mdaopus_uint32 p;
        mdaopus_int32 sign = 1;
        mdaopus_int32 k0;
        mdaopus_int32 t;

        /* Row for n-1 = N-j-1. */
        rowDown[0] = 1;
        for (t = 1; t <= k; t += 1) {
            rowDown[t] = row[t] - row[t - 1] - rowDown[t - 1];
        }

        p = rowDown[k] + (row[k] - rowDown[k]) / 2;    /* (V(n-1,k) + V(n,k))/2 without overflowing 32 bits. */
        if (index >= p) {
            sign = -1;
            index -= p;
        }
        k0 = k;
        p -= rowDown[k];
        while (p > index) {
            k -= 1;
            p -= rowDown[k];
        }
        pY[j] = sign * (k0 - k);
        index -= p;

        for (t = 0; t <= k; t += 1) {
            row[t] = rowDown[t];
        }
    }
}

/*
Section 4.3.4.3: spreading rotation, applied to the decoded vector. For blocks of 8 samples or more a second rotation
by (pi/2 - theta) is applied first, interleaved with a stride of round(sqrt(N/blocks)).
*/
static void mdaopus_celt_rotate(float* pX, mdaopus_int32 len, mdaopus_int32 stride, float c, float s)
{
    mdaopus_int32 i;
    for (i = 0; i < len - stride; i += 1) {
        float x1 = pX[i];
        float x2 = pX[i + stride];
        pX[i + stride] = c*x2 + s*x1;
        pX[i]          = c*x1 - s*x2;
    }
    for (i = len - 2*stride - 1; i >= 0; i -= 1) {
        float x1 = pX[i];
        float x2 = pX[i + stride];
        pX[i + stride] = c*x2 + s*x1;
        pX[i]          = c*x1 - s*x2;
    }
}

static void mdaopus_celt_spread(float* pX, mdaopus_int32 N, mdaopus_int32 K, mdaopus_int32 spread, mdaopus_int32 blocks)
{
    static const mdaopus_int32 factor[4] = { 0, 15, 10, 5 };    /* Table 59 */
    float gain, theta, c, s;
    mdaopus_int32 stride2 = 0;
    mdaopus_int32 len;
    mdaopus_int32 i;

    if (2*K >= N || spread == MDAOPUS_CELT_SPREAD_NONE) {
        return;
    }

    gain = (float)N / (float)(N + factor[spread] * K);
    theta = 0.5f * gain * gain;
    c = (float)cos(0.5 * MDAOPUS_PI * theta);
    s = (float)cos(0.5 * MDAOPUS_PI * (1.0 - theta));

    if (N >= 8*blocks) {
        /* round(sqrt(N/blocks)) */
        stride2 = 1;
        while ((stride2*stride2 + stride2)*blocks + (blocks >> 2) < N) {
            stride2 += 1;
        }
    }

    len = N / blocks;
    for (i = 0; i < blocks; i += 1) {
        if (stride2) {
            mdaopus_celt_rotate(pX + i*len, len, stride2, s, c);
        }
        mdaopus_celt_rotate(pX + i*len, len, 1, c, s);
    }
}

/* Scales a vector to unit norm times gain. */
static void mdaopus_celt_normalize(float* pX, mdaopus_int32 N, float gain)
{
    float energy = 0;
    float g;
    mdaopus_int32 i;
    for (i = 0; i < N; i += 1) {
        energy += pX[i] * pX[i];
    }
    g = gain / (float)sqrt(energy + 1e-15f);
    for (i = 0; i < N; i += 1) {
        pX[i] *= g;
    }
}

/*
Section 4.3.4.5: Hadamard (Haar) steps and the time/frequency reordering of interleaved short blocks.
*/
static void mdaopus_celt_haar(float* pX, mdaopus_int32 N0, mdaopus_int32 stride)
{
    mdaopus_int32 i, j;
    for (i = 0; i < stride; i += 1) {
        for (j = 0; j < N0/2; j += 1) {
            float a = 0.70710678f * pX[stride*(2*j) + i];
            float b = 0.70710678f * pX[stride*(2*j + 1) + i];
            pX[stride*(2*j) + i]     = a + b;
            pX[stride*(2*j + 1) + i] = a - b;
        }
    }
}

/* Sequency ordering of the Hadamard transform for 2, 4, 8 and 16 blocks (format constant). */
static const mdaopus_uint8 mdaopus_celt_hadamard_order[30] = {
    1, 0,
    3, 0, 2, 1,
    7, 0, 4, 3, 6, 1, 5, 2,
    15, 0, 8, 7, 12, 3, 11, 4, 14, 1, 9, 6, 13, 2, 10, 5
};

static void mdaopus_celt_deinterleave(float* pX, mdaopus_int32 N0, mdaopus_int32 stride, mdaopus_bool32 hadamard)
{
    float tmp[MDAOPUS_CELT_MAX_FRAME];
    mdaopus_int32 N = N0 * stride;
    mdaopus_int32 i, j;
    if (hadamard) {
        const mdaopus_uint8* order = mdaopus_celt_hadamard_order + stride - 2;
        for (i = 0; i < stride; i += 1) {
            for (j = 0; j < N0; j += 1) {
                tmp[order[i]*N0 + j] = pX[j*stride + i];
            }
        }
    } else {
        for (i = 0; i < stride; i += 1) {
            for (j = 0; j < N0; j += 1) {
                tmp[i*N0 + j] = pX[j*stride + i];
            }
        }
    }
    for (i = 0; i < N; i += 1) pX[i] = tmp[i];
}

static void mdaopus_celt_interleave(float* pX, mdaopus_int32 N0, mdaopus_int32 stride, mdaopus_bool32 hadamard)
{
    float tmp[MDAOPUS_CELT_MAX_FRAME];
    mdaopus_int32 N = N0 * stride;
    mdaopus_int32 i, j;
    if (hadamard) {
        const mdaopus_uint8* order = mdaopus_celt_hadamard_order + stride - 2;
        for (i = 0; i < stride; i += 1) {
            for (j = 0; j < N0; j += 1) {
                tmp[j*stride + i] = pX[order[i]*N0 + j];
            }
        }
    } else {
        for (i = 0; i < stride; i += 1) {
            for (j = 0; j < N0; j += 1) {
                tmp[j*stride + i] = pX[i*N0 + j];
            }
        }
    }
    for (i = 0; i < N; i += 1) pX[i] = tmp[i];
}

/* Collapse masks: one bit per short block telling whether the block received any pulses. */
static mdaopus_uint32 mdaopus_celt_collapse_mask(const mdaopus_int32* pY, mdaopus_int32 N, mdaopus_int32 blocks)
{
    mdaopus_uint32 mask = 0;
    mdaopus_int32 N0 = N / blocks;
    mdaopus_int32 i, j;
    if (blocks <= 1) {
        return 1;
    }
    for (i = 0; i < blocks; i += 1) {
        mdaopus_int32 any = 0;
        for (j = 0; j < N0; j += 1) {
            any |= pY[i*N0 + j];
        }
        mask |= (any != 0) << i;
    }
    return mask;
}

/* Merging two blocks' collapse bits when the frequency resolution is doubled, and splitting them back. */
static MDAOPUS_INLINE mdaopus_uint32 mdaopus_celt_mask_merge(mdaopus_uint32 mask)
{
    /* Each pair of bits of the 4-bit mask becomes one bit. */
    return ((mask & 3) ? 1 : 0) | ((mask & 12) ? 2 : 0);
}

static MDAOPUS_INLINE mdaopus_uint32 mdaopus_celt_mask_split(mdaopus_uint32 mask)
{
    /* Each bit of the 4-bit mask becomes two bits. */
    mdaopus_uint32 r = 0;
    mdaopus_int32 i;
    for (i = 0; i < 4; i += 1) {
        if (mask & (1u << i)) {
            r |= 3u << (2*i);
        }
    }
    return r;
}

/*
Section 4.3.4.4: the fixed-point angle approximations used by the split decoding. These determine the bit split
between the two halves, so they are reproduced exactly.
*/
static MDAOPUS_INLINE mdaopus_int32 mdaopus_celt_frac_mul16(mdaopus_int32 a, mdaopus_int32 b)
{
    return (16384 + (mdaopus_int32)(mdaopus_int16)a * (mdaopus_int32)(mdaopus_int16)b) >> 15;
}

static mdaopus_int32 mdaopus_celt_cos_q15(mdaopus_int32 x)
{
    mdaopus_int32 x2 = (4096 + x*x) >> 13;
    x2 = (32767 - x2) + mdaopus_celt_frac_mul16(x2, -7651 + mdaopus_celt_frac_mul16(x2, 8277 + mdaopus_celt_frac_mul16(-626, x2)));
    return 1 + x2;
}

static mdaopus_int32 mdaopus_celt_log2_tan_q11(mdaopus_int32 isin, mdaopus_int32 icos)
{
    mdaopus_int32 lc = (mdaopus_int32)mdaopus_ilog((mdaopus_uint32)icos);
    mdaopus_int32 ls = (mdaopus_int32)mdaopus_ilog((mdaopus_uint32)isin);
    icos <<= 15 - lc;
    isin <<= 15 - ls;
    return (ls - lc) * (1 << 11)
         + mdaopus_celt_frac_mul16(isin, mdaopus_celt_frac_mul16(isin, -2597) + 7932)
         - mdaopus_celt_frac_mul16(icos, mdaopus_celt_frac_mul16(icos, -2597) + 7932);
}

/* Resolution of the angle quantizer for a split, from the bits available. */
static mdaopus_int32 mdaopus_celt_split_resolution(mdaopus_int32 N, mdaopus_int32 bits, mdaopus_int32 offset, mdaopus_int32 pulseCap, mdaopus_bool32 stereo)
{
    static const mdaopus_int16 exp2Q14[8] = { 16384, 17866, 19483, 21247, 23170, 25267, 27554, 30048 };  /* floor(16384 * 2^(k/8)) */
    mdaopus_int32 N2 = 2*N - 1;
    mdaopus_int32 qb, qn;
    if (stereo && N == 2) {
        N2 -= 1;
    }
    qb = (bits + N2*offset) / N2;
    qb = mdaopus_min_i32(bits - pulseCap - (4 << MDAOPUS_CELT_BITRES), qb);
    qb = mdaopus_min_i32(8 << MDAOPUS_CELT_BITRES, qb);
    if (qb < (1 << MDAOPUS_CELT_BITRES >> 1)) {
        qn = 1;
    } else {
        qn = exp2Q14[qb & 7] >> (14 - (qb >> MDAOPUS_CELT_BITRES));
        qn = ((qn + 1) >> 1) << 1;
    }
    return qn;
}

/*
State shared by the recursive band decoding.
*/
typedef struct
{
    mdaopus_range_decoder* pRD;
    mdaopus_int32 band;
    mdaopus_int32 intensity;
    mdaopus_int32 spread;
    mdaopus_int32 tfChange;
    mdaopus_int32 remainingBits;     /* 1/8 bits */
    mdaopus_uint32 seed;
    mdaopus_bool32 disableInversion;
} mdaopus_celt_band_context;

typedef struct
{
    mdaopus_int32 imid, iside, delta, itheta, qalloc;
    mdaopus_bool32 inverted;
} mdaopus_celt_split;

/* Decodes the angle between the two halves of a split (or between mid and side for stereo). */
static void mdaopus_celt_decode_split_angle(mdaopus_celt_band_context* pCtx, mdaopus_celt_split* pSplit, mdaopus_int32 N, mdaopus_int32* pBits, mdaopus_int32 B, mdaopus_int32 B0, mdaopus_int32 LM, mdaopus_bool32 stereo, mdaopus_uint32* pFill)
{
    mdaopus_range_decoder* pRD = pCtx->pRD;
    mdaopus_uint32 tell = mdaopus_range_decoder_tell_frac(pRD);
    mdaopus_int32 pulseCap = mdaopus_celt_band_log2_width[pCtx->band] + LM*(1 << MDAOPUS_CELT_BITRES);
    mdaopus_int32 offset = (pulseCap >> 1) - ((stereo && N == 2) ? 16 : 4);
    mdaopus_int32 qn = mdaopus_celt_split_resolution(N, *pBits, offset, pulseCap, stereo);
    mdaopus_int32 itheta = 0;
    mdaopus_bool32 inverted = MDAOPUS_FALSE;

    if (stereo && pCtx->band >= pCtx->intensity) {
        qn = 1;
    }

    if (qn != 1) {
        if (stereo && N > 2) {
            /* A step distribution: probability 3 up to the midpoint, 1 above it. */
            mdaopus_int32 p0 = 3;
            mdaopus_int32 x0 = qn / 2;
            mdaopus_uint32 ft = (mdaopus_uint32)(p0*(x0 + 1) + x0);
            mdaopus_uint32 fs = mdaopus_range_decoder_decode(pRD, ft);
            mdaopus_int32 x;
            if (fs < (mdaopus_uint32)((x0 + 1)*p0)) {
                x = (mdaopus_int32)fs / p0;
            } else {
                x = x0 + 1 + ((mdaopus_int32)fs - (x0 + 1)*p0);
            }
            if (x <= x0) {
                mdaopus_range_decoder_update(pRD, (mdaopus_uint32)(p0*x), (mdaopus_uint32)(p0*(x + 1)), ft);
            } else {
                mdaopus_range_decoder_update(pRD, (mdaopus_uint32)((x - 1 - x0) + (x0 + 1)*p0), (mdaopus_uint32)((x - x0) + (x0 + 1)*p0), ft);
            }
            itheta = x;
        } else if (B0 > 1 || stereo) {
            /* Uniform. */
            itheta = (mdaopus_int32)mdaopus_range_decoder_decode_uint(pRD, (mdaopus_uint32)(qn + 1));
        } else {
            /* Triangular. */
            mdaopus_uint32 ft = (mdaopus_uint32)(((qn >> 1) + 1) * ((qn >> 1) + 1));
            mdaopus_uint32 fm = mdaopus_range_decoder_decode(pRD, ft);
            mdaopus_uint32 fl, fs;
            if (fm < (mdaopus_uint32)(((qn >> 1) * ((qn >> 1) + 1)) >> 1)) {
                itheta = ((mdaopus_int32)mdaopus_isqrt32(8*fm + 1) - 1) >> 1;
                fs = (mdaopus_uint32)(itheta + 1);
                fl = (mdaopus_uint32)((itheta * (itheta + 1)) >> 1);
            } else {
                itheta = (2*(qn + 1) - (mdaopus_int32)mdaopus_isqrt32(8*(ft - fm - 1) + 1)) >> 1;
                fs = (mdaopus_uint32)(qn + 1 - itheta);
                fl = ft - (mdaopus_uint32)(((qn + 1 - itheta) * (qn + 2 - itheta)) >> 1);
            }
            mdaopus_range_decoder_update(pRD, fl, fl + fs, ft);
        }
        itheta = (mdaopus_int32)(((mdaopus_int64)itheta * 16384) / qn);
    } else if (stereo) {
        /* No angle coded: the side is either absent or a phase-inverted copy. */
        if (*pBits > (2 << MDAOPUS_CELT_BITRES) && pCtx->remainingBits > (2 << MDAOPUS_CELT_BITRES)) {
            inverted = mdaopus_range_decoder_decode_bit(pRD, 2) != 0;
        }
        itheta = 0;
    }

    pSplit->qalloc = (mdaopus_int32)(mdaopus_range_decoder_tell_frac(pRD) - tell);
    *pBits -= pSplit->qalloc;

    if (itheta == 0) {
        pSplit->imid = 32767;
        pSplit->iside = 0;
        *pFill &= ((mdaopus_uint32)1 << B) - 1;
        pSplit->delta = -16384;
    } else if (itheta == 16384) {
        pSplit->imid = 0;
        pSplit->iside = 32767;
        *pFill &= (((mdaopus_uint32)1 << B) - 1) << B;
        pSplit->delta = 16384;
    } else {
        pSplit->imid = mdaopus_celt_cos_q15(itheta);
        pSplit->iside = mdaopus_celt_cos_q15(16384 - itheta);
        pSplit->delta = mdaopus_celt_frac_mul16((N - 1) << 7, mdaopus_celt_log2_tan_q11(pSplit->iside, pSplit->imid));
    }
    pSplit->itheta = itheta;
    pSplit->inverted = inverted && !pCtx->disableInversion;
}

/* A band of one sample: a sign bit per channel when there is room. */
static mdaopus_uint32 mdaopus_celt_decode_band_n1(mdaopus_celt_band_context* pCtx, float* pX, float* pY, float* pLowbandOut)
{
    float* x = pX;
    mdaopus_int32 c;
    for (c = 0; c < ((pY != NULL) ? 2 : 1); c += 1) {
        mdaopus_uint32 sign = 0;
        if (pCtx->remainingBits >= (1 << MDAOPUS_CELT_BITRES)) {
            sign = mdaopus_range_decoder_decode_raw_bits(pCtx->pRD, 1);
            pCtx->remainingBits -= 1 << MDAOPUS_CELT_BITRES;
        }
        x[0] = sign ? -1.0f : 1.0f;
        x = pY;
    }
    if (pLowbandOut != NULL) {
        pLowbandOut[0] = pX[0];
    }
    return 1;
}

/*
Decodes the shape of (part of) a band, splitting it in two while the codebook would exceed 32 bits. pLowband is the
spectrum to fold from when no pulses are coded, fill tells which blocks may be folded or noise-filled.
*/
static mdaopus_uint32 mdaopus_celt_decode_partition(mdaopus_celt_band_context* pCtx, float* pX, mdaopus_int32 N, mdaopus_int32 bits, mdaopus_int32 B, const float* pLowband, mdaopus_int32 LM, float gain, mdaopus_uint32 fill)
{
    const mdaopus_uint8* cacheRow = mdaopus_celt_pulse_cache_row(pCtx->band, LM);
    mdaopus_uint32 mask;
    mdaopus_int32 j;

    if (LM != -1 && bits > (mdaopus_int32)cacheRow[cacheRow[0]] + 12 && N > 2) {
        /* Split in two. */
        mdaopus_celt_split split;
        float* pY;
        float mid, side;
        mdaopus_int32 midBits, sideBits, rebalance;
        mdaopus_int32 B0 = B;
        const float* pLowband2 = NULL;

        N >>= 1;
        pY = pX + N;
        LM -= 1;
        if (B == 1) {
            fill = (fill & 1) | (fill << 1);
        }
        B = (B + 1) >> 1;

        mdaopus_celt_decode_split_angle(pCtx, &split, N, &bits, B, B0, LM, MDAOPUS_FALSE, &fill);
        mid  = (float)split.imid / 32768.0f;
        side = (float)split.iside / 32768.0f;

        /* Short blocks with little energy get more bits than the angle alone would give them. */
        if (B0 > 1 && (split.itheta & 0x3FFF)) {
            if (split.itheta > 8192) {
                split.delta -= split.delta >> (4 - LM);
            } else {
                split.delta = mdaopus_min_i32(0, split.delta + (N << MDAOPUS_CELT_BITRES >> (5 - LM)));
            }
        }
        midBits = mdaopus_max_i32(0, mdaopus_min_i32(bits, (bits - split.delta) / 2));
        sideBits = bits - midBits;
        pCtx->remainingBits -= split.qalloc;

        if (pLowband != NULL) {
            pLowband2 = pLowband + N;
        }

        rebalance = pCtx->remainingBits;
        if (midBits >= sideBits) {
            mask = mdaopus_celt_decode_partition(pCtx, pX, N, midBits, B, pLowband, LM, gain*mid, fill);
            rebalance = midBits - (rebalance - pCtx->remainingBits);
            if (rebalance > (3 << MDAOPUS_CELT_BITRES) && split.itheta != 0) {
                sideBits += rebalance - (3 << MDAOPUS_CELT_BITRES);
            }
            mask |= mdaopus_celt_decode_partition(pCtx, pY, N, sideBits, B, pLowband2, LM, gain*side, fill >> B) << (B0 >> 1);
        } else {
            mask = mdaopus_celt_decode_partition(pCtx, pY, N, sideBits, B, pLowband2, LM, gain*side, fill >> B) << (B0 >> 1);
            rebalance = sideBits - (rebalance - pCtx->remainingBits);
            if (rebalance > (3 << MDAOPUS_CELT_BITRES) && split.itheta != 16384) {
                midBits += rebalance - (3 << MDAOPUS_CELT_BITRES);
            }
            mask |= mdaopus_celt_decode_partition(pCtx, pX, N, midBits, B, pLowband, LM, gain*mid, fill);
        }
        return mask;
    } else {
        /* PVQ of the whole vector. */
        mdaopus_int32 q = mdaopus_celt_bits_to_pulses(pCtx->band, LM, bits);
        mdaopus_int32 cost = mdaopus_celt_pulses_to_bits(pCtx->band, LM, q);
        pCtx->remainingBits -= cost;
        while (pCtx->remainingBits < 0 && q > 0) {
            pCtx->remainingBits += cost;
            q -= 1;
            cost = mdaopus_celt_pulses_to_bits(pCtx->band, LM, q);
            pCtx->remainingBits -= cost;
        }

        if (q != 0) {
            mdaopus_int32 y[MDAOPUS_CELT_MAX_FRAME];
            mdaopus_int32 K = mdaopus_celt_pulse_count(q);
            mdaopus_celt_decode_pvq(pCtx->pRD, y, N, K);
            for (j = 0; j < N; j += 1) {
                pX[j] = (float)y[j];
            }
            mdaopus_celt_normalize(pX, N, gain);
            mdaopus_celt_spread(pX, N, K, pCtx->spread, B);
            return mdaopus_celt_collapse_mask(y, N, B);
        } else {
            /* No pulses: fold the lower spectrum, or fill with noise. */
            mdaopus_uint32 blockMask = ((mdaopus_uint32)1 << B) - 1;
            fill &= blockMask;
            if (fill == 0) {
                for (j = 0; j < N; j += 1) pX[j] = 0;
                return 0;
            }
            if (pLowband == NULL) {
                for (j = 0; j < N; j += 1) {
                    pCtx->seed = mdaopus_celt_lcg(pCtx->seed);
                    pX[j] = (float)((mdaopus_int32)pCtx->seed >> 20);
                }
                mask = blockMask;
            } else {
                for (j = 0; j < N; j += 1) {
                    float dither;
                    pCtx->seed = mdaopus_celt_lcg(pCtx->seed);
                    dither = (pCtx->seed & 0x8000) ? (1.0f / 256.0f) : -(1.0f / 256.0f);   /* About 48 dB below the folded level. */
                    pX[j] = pLowband[j] + dither;
                }
                mask = fill;
            }
            mdaopus_celt_normalize(pX, N, gain);
            return mask;
        }
    }
}

/*
Decodes one band (mono, or one channel of dual stereo): time/frequency changes around the partition decoding.
*/
static mdaopus_uint32 mdaopus_celt_decode_band(mdaopus_celt_band_context* pCtx, float* pX, mdaopus_int32 N, mdaopus_int32 bits, mdaopus_int32 B, const float* pLowband, mdaopus_int32 LM, float* pLowbandOut, float gain, float* pLowbandScratch, mdaopus_uint32 fill)
{
    mdaopus_int32 N0 = N;
    mdaopus_int32 NB = N / B;
    mdaopus_int32 B0 = B;
    mdaopus_int32 tfChange = pCtx->tfChange;
    mdaopus_int32 timeDivide = 0;
    mdaopus_int32 recombine = 0;
    mdaopus_bool32 longBlocks = (B0 == 1);
    mdaopus_uint32 mask;
    mdaopus_int32 k, j;

    if (N == 1) {
        return mdaopus_celt_decode_band_n1(pCtx, pX, NULL, pLowbandOut);
    }

    if (tfChange > 0) {
        recombine = tfChange;
    }

    /* The folding source goes through the same transformations as the band, so work on a copy. */
    if (pLowbandScratch != NULL && pLowband != NULL && (recombine || ((NB & 1) == 0 && tfChange < 0) || B0 > 1)) {
        for (j = 0; j < N; j += 1) pLowbandScratch[j] = pLowband[j];
        pLowband = pLowbandScratch;
    }

    /* Increase the frequency resolution. */
    for (k = 0; k < recombine; k += 1) {
        if (pLowband != NULL) {
            mdaopus_celt_haar(pLowbandScratch, N >> k, 1 << k);
        }
        fill = mdaopus_celt_mask_merge(fill & 0xF) | (mdaopus_celt_mask_merge(fill >> 4) << 2);
    }
    B >>= recombine;
    NB <<= recombine;

    /* Increase the time resolution. */
    while ((NB & 1) == 0 && tfChange < 0) {
        if (pLowband != NULL) {
            mdaopus_celt_haar(pLowbandScratch, NB, B);
        }
        fill |= fill << B;
        B <<= 1;
        NB >>= 1;
        timeDivide += 1;
        tfChange += 1;
    }
    B0 = B;

    /* Short blocks are decoded in time order rather than interleaved. */
    if (B0 > 1 && pLowband != NULL) {
        mdaopus_celt_deinterleave(pLowbandScratch, NB >> recombine, B0 << recombine, longBlocks);
    }

    mask = mdaopus_celt_decode_partition(pCtx, pX, N, bits, B, pLowband, LM, gain, fill);

    /* Back to frequency order, and undo the time/frequency changes. */
    if (B0 > 1) {
        mdaopus_celt_interleave(pX, NB >> recombine, B0 << recombine, longBlocks);
    }
    {
        mdaopus_int32 Bt = B0;
        mdaopus_int32 NBt = N0 / B0;
        for (k = 0; k < timeDivide; k += 1) {
            Bt >>= 1;
            NBt <<= 1;
            mask |= mask >> Bt;
            mdaopus_celt_haar(pX, NBt, Bt);
        }
        for (k = 0; k < recombine; k += 1) {
            mask = mdaopus_celt_mask_split(mask);
            mdaopus_celt_haar(pX, N0 >> k, 1 << k);
        }
        Bt <<= recombine;
        B = Bt;
    }

    if (pLowbandOut != NULL) {
        float n = (float)sqrt((double)N0);
        for (j = 0; j < N0; j += 1) {
            pLowbandOut[j] = n * pX[j];
        }
    }

    return mask & (((mdaopus_uint32)1 << B) - 1);
}

/*
Decodes a band coded as mid/side stereo.
*/
static mdaopus_uint32 mdaopus_celt_decode_band_stereo(mdaopus_celt_band_context* pCtx, float* pX, float* pY, mdaopus_int32 N, mdaopus_int32 bits, mdaopus_int32 B, const float* pLowband, mdaopus_int32 LM, float* pLowbandOut, float* pLowbandScratch, mdaopus_uint32 fill)
{
    mdaopus_celt_split split;
    mdaopus_uint32 origFill = fill;
    mdaopus_uint32 mask;
    float mid, side;
    mdaopus_int32 j;

    if (N == 1) {
        return mdaopus_celt_decode_band_n1(pCtx, pX, pY, pLowbandOut);
    }

    mdaopus_celt_decode_split_angle(pCtx, &split, N, &bits, B, B, LM, MDAOPUS_TRUE, &fill);
    mid  = (float)split.imid / 32768.0f;
    side = (float)split.iside / 32768.0f;

    if (N == 2) {
        /* Mid and side are orthogonal, so the side only needs a sign. */
        mdaopus_int32 sideBits = 0;
        mdaopus_int32 midBits;
        mdaopus_int32 sign = 0;
        float* x2;
        float* y2;
        float tmp;
        if (split.itheta != 0 && split.itheta != 16384) {
            sideBits = 1 << MDAOPUS_CELT_BITRES;
        }
        midBits = bits - sideBits;
        pCtx->remainingBits -= split.qalloc + sideBits;
        x2 = (split.itheta > 8192) ? pY : pX;
        y2 = (split.itheta > 8192) ? pX : pY;
        if (sideBits) {
            sign = (mdaopus_int32)mdaopus_range_decoder_decode_raw_bits(pCtx->pRD, 1);
        }
        sign = 1 - 2*sign;
        mask = mdaopus_celt_decode_band(pCtx, x2, N, midBits, B, pLowband, LM, pLowbandOut, 1.0f, pLowbandScratch, origFill);
        y2[0] = -(float)sign * x2[1];
        y2[1] =  (float)sign * x2[0];
        pX[0] *= mid; pX[1] *= mid;
        pY[0] *= side; pY[1] *= side;
        tmp = pX[0]; pX[0] = tmp - pY[0]; pY[0] = tmp + pY[0];
        tmp = pX[1]; pX[1] = tmp - pY[1]; pY[1] = tmp + pY[1];
    } else {
        mdaopus_int32 midBits = mdaopus_max_i32(0, mdaopus_min_i32(bits, (bits - split.delta) / 2));
        mdaopus_int32 sideBits = bits - midBits;
        mdaopus_int32 rebalance;
        pCtx->remainingBits -= split.qalloc;
        rebalance = pCtx->remainingBits;
        if (midBits >= sideBits) {
            /* The mid keeps unit gain because it is the folding source for later bands. */
            mask = mdaopus_celt_decode_band(pCtx, pX, N, midBits, B, pLowband, LM, pLowbandOut, 1.0f, pLowbandScratch, fill);
            rebalance = midBits - (rebalance - pCtx->remainingBits);
            if (rebalance > (3 << MDAOPUS_CELT_BITRES) && split.itheta != 0) {
                sideBits += rebalance - (3 << MDAOPUS_CELT_BITRES);
            }
            mask |= mdaopus_celt_decode_band(pCtx, pY, N, sideBits, B, NULL, LM, NULL, side, NULL, fill >> B);
        } else {
            mask = mdaopus_celt_decode_band(pCtx, pY, N, sideBits, B, NULL, LM, NULL, side, NULL, fill >> B);
            rebalance = sideBits - (rebalance - pCtx->remainingBits);
            if (rebalance > (3 << MDAOPUS_CELT_BITRES) && split.itheta != 16384) {
                midBits += rebalance - (3 << MDAOPUS_CELT_BITRES);
            }
            mask |= mdaopus_celt_decode_band(pCtx, pX, N, midBits, B, pLowband, LM, pLowbandOut, 1.0f, pLowbandScratch, fill);
        }

        /* Mid/side to left/right with the energy split given by the angle. */
        {
            float xp = 0, sideE = 0, El, Er;
            for (j = 0; j < N; j += 1) {
                xp += pX[j] * pY[j];
                sideE += pY[j] * pY[j];
            }
            xp *= mid;
            El = mid*mid + sideE - 2*xp;
            Er = mid*mid + sideE + 2*xp;
            if (Er < 6e-4f || El < 6e-4f) {
                for (j = 0; j < N; j += 1) pY[j] = pX[j];
            } else {
                float lgain = 1.0f / (float)sqrt(El);
                float rgain = 1.0f / (float)sqrt(Er);
                for (j = 0; j < N; j += 1) {
                    float l = mid * pX[j];
                    float r = pY[j];
                    pX[j] = lgain * (l - r);
                    pY[j] = rgain * (l + r);
                }
            }
        }
    }

    if (split.inverted) {
        for (j = 0; j < N; j += 1) pY[j] = -pY[j];
    }
    return mask;
}

/*
Section 4.3.4: decodes the shape of every band into the normalized spectrum pX (C channels of N bins each).
*/
static void mdaopus_celt_decode_bands(mdaopus_range_decoder* pRD, mdaopus_celt_decoder* pDecoder, mdaopus_int32 start, mdaopus_int32 end, mdaopus_int32 C, mdaopus_int32 LM, mdaopus_bool32 transient, mdaopus_int32 spread, const mdaopus_celt_allocation* pAlloc, const mdaopus_int32* pTF, mdaopus_int32 totalBits, float* pX, mdaopus_uint8* pCollapseMasks)
{
    mdaopus_int32 M = 1 << LM;
    mdaopus_int32 B = transient ? M : 1;
    mdaopus_int32 N = MDAOPUS_CELT_SHORT_BLOCK * M;
    mdaopus_int32 normOffset = mdaopus_celt_band_bin(start, LM);
    float norm[2][MDAOPUS_CELT_NORM_SIZE];
    float scratch[MDAOPUS_CELT_MAX_FRAME];
    mdaopus_celt_band_context ctx;
    mdaopus_int32 lowbandOffset = 0;
    mdaopus_bool32 updateLowband = MDAOPUS_TRUE;
    mdaopus_int32 dualStereo = pAlloc->dualStereo;
    mdaopus_int32 balance = pAlloc->balance;     /* Bits the allocation could not place (above the caps) are carried into the bands. */
    mdaopus_int32 i;

    ctx.pRD = pRD;
    ctx.intensity = pAlloc->intensity;
    ctx.spread = spread;
    ctx.seed = pDecoder->seed;
    ctx.disableInversion = MDAOPUS_FALSE;

    for (i = start; i < end; i += 1) {
        mdaopus_int32 bin = mdaopus_celt_band_bin(i, LM);
        mdaopus_int32 width = mdaopus_celt_band_width(i, LM);
        mdaopus_int32 tell = (mdaopus_int32)mdaopus_range_decoder_tell_frac(pRD);
        mdaopus_int32 remaining, bits;
        mdaopus_int32 effectiveLowband = -1;
        mdaopus_uint32 xMask, yMask;
        float* X = pX + bin;
        float* Y = (C == 2) ? pX + N + bin : NULL;
        float* lowbandOut = (i == end - 1) ? NULL : &norm[0][bin - normOffset];
        float* lowbandOut2 = (i == end - 1) ? NULL : &norm[1][bin - normOffset];
        mdaopus_bool32 last = (i == end - 1);

        if (i != start) {
            balance -= tell;
        }
        remaining = totalBits - tell - 1;
        ctx.remainingBits = remaining;
        if (i < pAlloc->codedBands) {
            mdaopus_int32 currentBalance = balance / mdaopus_min_i32(3, pAlloc->codedBands - i);
            bits = mdaopus_max_i32(0, mdaopus_min_i32(16383, mdaopus_min_i32(remaining + 1, pAlloc->shapeBits[i] + currentBalance)));
        } else {
            bits = 0;
        }

        /* Where to fold from. The lower band must be at least as wide as this one (RFC 8251 Section 9 lets the second band fold from the first regardless). */
        if ((bin - width >= normOffset || i == start + 1) && (updateLowband || lowbandOffset == 0)) {
            lowbandOffset = i;
        }
        if (i == start + 1) {
            /* RFC 8251 Section 9: repeat enough of the first band so that the second one can always fold from it. */
            mdaopus_int32 n1 = mdaopus_celt_band_width(start, LM);
            mdaopus_int32 n2 = mdaopus_celt_band_width(start + 1, LM);
            mdaopus_int32 j;
            for (j = 0; j < n2 - n1; j += 1) {
                norm[0][n1 + j] = norm[0][2*n1 - n2 + j];
                if (C == 2) {
                    norm[1][n1 + j] = norm[1][2*n1 - n2 + j];
                }
            }
        }

        ctx.band = i;
        ctx.tfChange = pTF[i];

        /* The collapse masks of the bands being folded from decide which blocks of this band may be filled. */
        if (lowbandOffset != 0 && (spread != MDAOPUS_CELT_SPREAD_AGGRESSIVE || B > 1 || ctx.tfChange < 0)) {
            mdaopus_int32 foldStart, foldEnd, foldI;
            effectiveLowband = mdaopus_max_i32(0, mdaopus_celt_band_bin(lowbandOffset, LM) - normOffset - width);
            foldStart = lowbandOffset;
            while (mdaopus_celt_band_bin(--foldStart, LM) > effectiveLowband + normOffset) {}
            foldEnd = lowbandOffset - 1;
            while (++foldEnd < i && mdaopus_celt_band_bin(foldEnd, LM) < effectiveLowband + normOffset + width) {}
            xMask = yMask = 0;
            for (foldI = foldStart; foldI < foldEnd; foldI += 1) {
                xMask |= pCollapseMasks[foldI*C + 0];
                yMask |= pCollapseMasks[foldI*C + C - 1];
            }
        } else {
            xMask = yMask = ((mdaopus_uint32)1 << B) - 1;
        }

        if (dualStereo && i == pAlloc->intensity) {
            /* Switch from dual stereo to intensity: the folding spectra are averaged. */
            mdaopus_int32 j;
            dualStereo = 0;
            for (j = 0; j < bin - normOffset; j += 1) {
                norm[0][j] = 0.5f * (norm[0][j] + norm[1][j]);
            }
        }

        if (dualStereo) {
            xMask = mdaopus_celt_decode_band(&ctx, X, width, bits/2, B, (effectiveLowband != -1) ? &norm[0][effectiveLowband] : NULL, LM, lowbandOut, 1.0f, scratch, xMask);
            yMask = mdaopus_celt_decode_band(&ctx, Y, width, bits/2, B, (effectiveLowband != -1) ? &norm[1][effectiveLowband] : NULL, LM, lowbandOut2, 1.0f, scratch, yMask);
        } else if (Y != NULL) {
            xMask = mdaopus_celt_decode_band_stereo(&ctx, X, Y, width, bits, B, (effectiveLowband != -1) ? &norm[0][effectiveLowband] : NULL, LM, lowbandOut, scratch, xMask | yMask);
            yMask = xMask;
        } else {
            xMask = mdaopus_celt_decode_band(&ctx, X, width, bits, B, (effectiveLowband != -1) ? &norm[0][effectiveLowband] : NULL, LM, lowbandOut, 1.0f, scratch, xMask | yMask);
            yMask = xMask;
        }
        pCollapseMasks[i*C + 0] = (mdaopus_uint8)(xMask & 0xFF);
        pCollapseMasks[i*C + C - 1] = (mdaopus_uint8)(yMask & 0xFF);
        balance += pAlloc->shapeBits[i] + tell;

        /* Folding only moves up while the bands have at least one bit per sample. */
        updateLowband = bits > (width << MDAOPUS_CELT_BITRES);
        (void)last;
    }

    pDecoder->seed = ctx.seed;
}

/*
Section 4.3.5: anti-collapse. Short blocks of a band that received no pulses get noise at the level of the lowest
energy of the two previous frames (relative to the current energy), then the band is renormalized.
*/
static void mdaopus_celt_anti_collapse(mdaopus_celt_decoder* pDecoder, float* pX, const mdaopus_uint8* pCollapseMasks, mdaopus_int32 LM, mdaopus_int32 C, mdaopus_int32 N, mdaopus_int32 start, mdaopus_int32 end, const mdaopus_int32* pShapeBits)
{
    mdaopus_uint32 seed = pDecoder->seed;    /* A private copy: anti-collapse noise does not advance the decoder's generator. */
    mdaopus_int32 i, c, k, j;
    for (i = start; i < end; i += 1) {
        mdaopus_int32 N0 = mdaopus_celt_band_start[i + 1] - mdaopus_celt_band_start[i];
        mdaopus_int32 depth = ((1 + pShapeBits[i]) / N0) >> LM;    /* bits per sample in 1/8 bit */
        float thresh = 0.5f * (float)exp(-0.125 * (double)depth * 0.69314718);
        float sqrtInv = 1.0f / (float)sqrt((double)(N0 << LM));
        for (c = 0; c < C; c += 1) {
            float prev1 = pDecoder->energyPrev[c][i];
            float prev2 = pDecoder->energyPrev2[c][i];
            float diff, r;
            mdaopus_bool32 renormalize = MDAOPUS_FALSE;
            float* X = pX + c*N + (mdaopus_celt_band_start[i] << LM);
            if (C == 1) {
                prev1 = mdaopus_max_f32(prev1, pDecoder->energyPrev[1][i]);
                prev2 = mdaopus_max_f32(prev2, pDecoder->energyPrev2[1][i]);
            }
            diff = mdaopus_max_f32(0.0f, pDecoder->energy[c][i] - mdaopus_min_f32(prev1, prev2));
            r = 2.0f * (float)exp(-(double)diff * 0.69314718);
            if (LM == 3) {
                r *= 1.41421356f;
            }
            r = mdaopus_min_f32(thresh, r) * sqrtInv;
            for (k = 0; k < (1 << LM); k += 1) {
                if (!(pCollapseMasks[i*C + c] & (1 << k))) {
                    for (j = 0; j < N0; j += 1) {
                        seed = mdaopus_celt_lcg(seed);
                        X[(j << LM) + k] = (seed & 0x8000) ? r : -r;
                    }
                    renormalize = MDAOPUS_TRUE;
                }
            }
            if (renormalize) {
                mdaopus_celt_normalize(X, N0 << LM, 1.0f);
            }
        }
    }
}

/*
Section 4.3.6: denormalization. pX is the normalized spectrum of one channel, pFreq receives the scaled spectrum.
*/
static void mdaopus_celt_denormalize(const float* pX, const float* pEnergy, mdaopus_int32 start, mdaopus_int32 end, mdaopus_int32 LM, mdaopus_int32 N, float* pFreq)
{
    mdaopus_int32 i, j;
    for (j = 0; j < mdaopus_celt_band_bin(start, LM); j += 1) {
        pFreq[j] = 0;
    }
    for (i = start; i < end; i += 1) {
        float lg = mdaopus_min_f32(32.0f, pEnergy[i] + mdaopus_celt_band_mean_energy[i]);    /* RFC 8251 Section 8 caps the energy. */
        float g = (float)exp((double)lg * 0.69314718055994530942);
        for (j = mdaopus_celt_band_bin(i, LM); j < mdaopus_celt_band_bin(i + 1, LM); j += 1) {
            pFreq[j] = pX[j] * g;
        }
    }
    for (j = mdaopus_celt_band_bin(end, LM); j < N; j += 1) {
        pFreq[j] = 0;
    }
}

/*
Section 4.3.7: inverse MDCT of the whole frame of one channel, with overlap-add against the channel's history.

The channel history holds MDAOPUS_CELT_HISTORY samples of past output followed by the MDAOPUS_CELT_OVERLAP samples of
windowed tail of the previous frame. This function produces N new output samples (appended to the history) and a new
tail. With B short blocks, each block of M = N/B coefficients (interleaved: coefficient k of block b at pFreq[b + B*k])
yields M + overlap samples which are overlap-added at offset b*M.
*/
static void mdaopus_celt_synthesize_channel(const mdaopus_mdct_tables* pTables, const float* pFreq, mdaopus_int32 N, mdaopus_int32 B, float* pHistory)
{
    float frame[MDAOPUS_CELT_MAX_FRAME + MDAOPUS_CELT_OVERLAP];
    mdaopus_int32 M = N / B;
    mdaopus_int32 b, i;

    /* Start with the previous tail, then zeros. */
    for (i = 0; i < MDAOPUS_CELT_OVERLAP; i += 1) {
        frame[i] = pHistory[MDAOPUS_CELT_HISTORY + i];
    }
    for (i = MDAOPUS_CELT_OVERLAP; i < N + MDAOPUS_CELT_OVERLAP; i += 1) {
        frame[i] = 0;
    }

    for (b = 0; b < B; b += 1) {
        mdaopus_imdct_add(pTables, pFreq + b, B, M, frame + b*M);
    }

    /* Shift the history and append the N finished samples; the last `overlap` samples are the new tail. */
    for (i = 0; i < MDAOPUS_CELT_HISTORY - N; i += 1) {
        pHistory[i] = pHistory[i + N];
    }
    for (i = 0; i < N + MDAOPUS_CELT_OVERLAP; i += 1) {
        pHistory[MDAOPUS_CELT_HISTORY - N + i] = frame[i];
    }
}

/*
Section 4.3.7.1: the post-filter. Filters pY in place over `count` samples, cross-fading from the old parameters to
the new ones over the first `overlap` samples with the squared window. pY must have at least period + 2 samples of
already filtered output in front of it.
*/
static void mdaopus_celt_postfilter(float* pY, mdaopus_int32 count, mdaopus_int32 periodOld, mdaopus_int32 period, float gainOld, float gain, mdaopus_int32 tapsetOld, mdaopus_int32 tapset)
{
    static const float taps[3][3] = {
        { 0.3066406250f, 0.2170410156f, 0.1296386719f },
        { 0.4638671875f, 0.2680664062f, 0.0f },
        { 0.7998046875f, 0.1000976562f, 0.0f }
    };
    float g0o = gainOld * taps[tapsetOld][0], g1o = gainOld * taps[tapsetOld][1], g2o = gainOld * taps[tapsetOld][2];
    float g0n = gain * taps[tapset][0],       g1n = gain * taps[tapset][1],       g2n = gain * taps[tapset][2];
    mdaopus_int32 i;
    mdaopus_int32 overlap = MDAOPUS_CELT_OVERLAP;

    if (gainOld == 0 && gain == 0) {
        return;
    }
    if (count < overlap) {
        overlap = count;
    }

    for (i = 0; i < overlap; i += 1) {
        float w = mdaopus_celt_window[i];
        float f = w * w;
        float xo = g0o*pY[i - periodOld] + g1o*(pY[i - periodOld + 1] + pY[i - periodOld - 1]) + g2o*(pY[i - periodOld + 2] + pY[i - periodOld - 2]);
        float xn = g0n*pY[i - period]    + g1n*(pY[i - period + 1]    + pY[i - period - 1])    + g2n*(pY[i - period + 2]    + pY[i - period - 2]);
        pY[i] += (1.0f - f)*xo + f*xn;
    }
    if (gain == 0) {
        return;
    }
    for (i = overlap; i < count; i += 1) {
        pY[i] += g0n*pY[i - period] + g1n*(pY[i - period + 1] + pY[i - period - 1]) + g2n*(pY[i - period + 2] + pY[i - period - 2]);
    }
}

/*
Section 4.3.7.2: de-emphasis, with the 1/32768 scaling that brings the CELT signal to the nominal +/-1 range.
*/
static void mdaopus_celt_deemphasize(const float* pIn, mdaopus_int32 count, float* pState, float* pOut, mdaopus_int32 outStride)
{
    float m = *pState;
    mdaopus_int32 i;
    for (i = 0; i < count; i += 1) {
        float x = pIn[i] + m;
        m = 0.8500061035f * x;
        pOut[i * outStride] = x * (1.0f / 32768.0f);
    }
    *pState = m;
}


/*
CELT decoder state.
*/
static void mdaopus_celt_reset(mdaopus_celt_decoder* pDecoder)
{
    mdaopus_int32 c, i;
    for (c = 0; c < 2; c += 1) {
        for (i = 0; i < MDAOPUS_CELT_BANDS; i += 1) {
            pDecoder->energy[c][i] = 0;
            pDecoder->energyPrev[c][i] = -28.0f;
            pDecoder->energyPrev2[c][i] = -28.0f;
        }
        for (i = 0; i < MDAOPUS_CELT_HISTORY + MDAOPUS_CELT_OVERLAP; i += 1) {
            pDecoder->history[c][i] = 0;
        }
        pDecoder->preemphasisState[c] = 0;
    }
    pDecoder->seed = 0;
    pDecoder->postfilterPeriod = 0;
    pDecoder->postfilterPeriodOld = 0;
    pDecoder->postfilterGain = 0;
    pDecoder->postfilterGainOld = 0;
    pDecoder->postfilterTapset = 0;
    pDecoder->postfilterTapsetOld = 0;
    pDecoder->lostFrames = 0;
    pDecoder->lastPitch = 0;
    pDecoder->finalRange = 0;
}

static void mdaopus_celt_init(mdaopus_celt_decoder* pDecoder, mdaopus_int32 channels)
{
    pDecoder->channels = channels;
    mdaopus_celt_reset(pDecoder);
}

/*
Section 4.3: decodes one CELT frame of N samples (120, 240, 480 or 960) with C coded channels from the range decoder,
into pOut (interleaved, pDecoder->channels channels). Bands [startBand, endBand) are coded; the Hybrid mode uses
startBand = 17.
*/
static mdaopus_result mdaopus_celt_decode_frame(mdaopus_celt_decoder* pDecoder, const mdaopus_mdct_tables* pTables, mdaopus_range_decoder* pRD, mdaopus_int32 N, mdaopus_int32 C, mdaopus_int32 startBand, mdaopus_int32 endBand, float* pOut)
{
    mdaopus_int32 CC = pDecoder->channels;
    mdaopus_int32 LM = (N == 120) ? 0 : (N == 240) ? 1 : (N == 480) ? 2 : 3;
    mdaopus_int32 M = 1 << LM;
    mdaopus_uint32 budgetBits = pRD->dataSize * 8;
    mdaopus_uint32 tell;
    mdaopus_bool32 silence = MDAOPUS_FALSE;
    mdaopus_bool32 transient = MDAOPUS_FALSE;
    mdaopus_bool32 intra;
    mdaopus_int32 postfilterPeriod = 0;
    mdaopus_int32 postfilterTapset = 0;
    float postfilterGain = 0;
    mdaopus_int32 tf[MDAOPUS_CELT_BANDS];
    mdaopus_int32 spread = MDAOPUS_CELT_SPREAD_NORMAL;
    mdaopus_int32 cap[MDAOPUS_CELT_BANDS];
    mdaopus_int32 boost[MDAOPUS_CELT_BANDS];
    mdaopus_int32 totalBits8;
    mdaopus_int32 trim;
    mdaopus_int32 bits;
    mdaopus_int32 antiCollapseReserve;
    mdaopus_bool32 antiCollapse = MDAOPUS_FALSE;
    mdaopus_celt_allocation alloc;
    float X[MDAOPUS_CELT_MAX_SPECTRUM];
    float freq[MDAOPUS_CELT_MAX_FRAME];
    float freq2[MDAOPUS_CELT_MAX_FRAME];
    mdaopus_uint8 collapseMasks[MDAOPUS_CELT_BANDS * 2];
    mdaopus_int32 i, c;

    if (C == 1) {
        /* A mono frame after stereo frames: carry the louder of the two channel energies. The energy state follows the
           channels of the stream, so this applies to a decoder producing mono output as well. */
        for (i = 0; i < MDAOPUS_CELT_BANDS; i += 1) {
            pDecoder->energy[0][i] = mdaopus_max_f32(pDecoder->energy[0][i], pDecoder->energy[1][i]);
        }
    }

    /* Silence flag (Table 56). */
    tell = mdaopus_range_decoder_tell(pRD);
    if (tell >= budgetBits) {
        silence = MDAOPUS_TRUE;
    } else if (tell == 1) {
        silence = mdaopus_range_decoder_decode_bit(pRD, 15) != 0;
    }
    if (silence) {
        /* Everything else is implied; account for the whole frame as consumed. */
        pRD->totalBits += budgetBits - mdaopus_range_decoder_tell(pRD);
        tell = budgetBits;
    }

    /* Section 4.3.7.1: post-filter parameters. */
    if (startBand == 0 && tell + 16 <= budgetBits) {
        if (mdaopus_range_decoder_decode_bit(pRD, 1)) {
            mdaopus_uint32 octave = mdaopus_range_decoder_decode_uint(pRD, 6);
            mdaopus_uint32 qg;
            postfilterPeriod = (16 << octave) + (mdaopus_int32)mdaopus_range_decoder_decode_raw_bits(pRD, 4 + octave) - 1;
            qg = mdaopus_range_decoder_decode_raw_bits(pRD, 3);
            if (mdaopus_range_decoder_tell(pRD) + 2 <= budgetBits) {
                postfilterTapset = (mdaopus_int32)mdaopus_range_decoder_decode_icdf(pRD, mdaopus_celt_tapset_icdf, 2);
            }
            postfilterGain = 0.09375f * (float)(qg + 1);
        }
        tell = mdaopus_range_decoder_tell(pRD);
    }

    /* Section 4.3.1: transient flag. */
    if (LM > 0 && tell + 3 <= budgetBits) {
        transient = mdaopus_range_decoder_decode_bit(pRD, 3) != 0;
        tell = mdaopus_range_decoder_tell(pRD);
    }

    /* Section 4.3.2.1: energy. */
    intra = (tell + 3 <= budgetBits) ? (mdaopus_range_decoder_decode_bit(pRD, 3) != 0) : MDAOPUS_FALSE;
    mdaopus_celt_decode_coarse_energy(pRD, pDecoder, startBand, endBand, C, LM, intra, budgetBits);

    /* Section 4.3.1: per-band time/frequency flags. */
    mdaopus_celt_decode_tf(pRD, startBand, endBand, transient, LM, budgetBits, tf);

    /* Section 4.3.4.3: spreading. */
    tell = mdaopus_range_decoder_tell(pRD);
    if (tell + 4 <= budgetBits) {
        spread = (mdaopus_int32)mdaopus_range_decoder_decode_icdf(pRD, mdaopus_celt_spread_icdf, 5);
    }

    /* Section 4.3.3: allocation caps, boosts and trim. */
    for (i = 0; i < MDAOPUS_CELT_BANDS; i += 1) {
        mdaopus_int32 N0 = mdaopus_celt_band_start[i + 1] - mdaopus_celt_band_start[i];
        cap[i] = ((mdaopus_int32)mdaopus_celt_allocation_caps[2*LM + (C - 1)][i] + 64) * C * (N0 << LM) / 4;
        boost[i] = 0;
    }
    totalBits8 = (mdaopus_int32)(budgetBits << MDAOPUS_CELT_BITRES);
    {
        mdaopus_int32 dynallocLogp = 6;
        mdaopus_int32 tell8 = (mdaopus_int32)mdaopus_range_decoder_tell_frac(pRD);
        for (i = startBand; i < endBand; i += 1) {
            mdaopus_int32 width = C * mdaopus_celt_band_width(i, LM);
            mdaopus_int32 quanta = mdaopus_min_i32(width << MDAOPUS_CELT_BITRES, mdaopus_max_i32(6 << MDAOPUS_CELT_BITRES, width));
            mdaopus_int32 loopLogp = dynallocLogp;
            mdaopus_int32 b = 0;
            while (tell8 + (loopLogp << MDAOPUS_CELT_BITRES) < totalBits8 && b < cap[i]) {
                mdaopus_uint32 flag = mdaopus_range_decoder_decode_bit(pRD, (mdaopus_uint32)loopLogp);
                tell8 = (mdaopus_int32)mdaopus_range_decoder_tell_frac(pRD);
                if (!flag) {
                    break;
                }
                b += quanta;
                totalBits8 -= quanta;
                loopLogp = 1;
            }
            boost[i] = b;
            if (b > 0) {
                dynallocLogp = mdaopus_max_i32(2, dynallocLogp - 1);
            }
        }
        trim = 5;
        if (tell8 + (6 << MDAOPUS_CELT_BITRES) <= totalBits8) {
            trim = (mdaopus_int32)mdaopus_range_decoder_decode_icdf(pRD, mdaopus_celt_trim_icdf, 7);
        }
    }

    bits = (mdaopus_int32)((budgetBits << MDAOPUS_CELT_BITRES) - mdaopus_range_decoder_tell_frac(pRD)) - 1;
    antiCollapseReserve = (transient && LM >= 2 && bits >= ((LM + 2) << MDAOPUS_CELT_BITRES)) ? (1 << MDAOPUS_CELT_BITRES) : 0;
    bits -= antiCollapseReserve;
    mdaopus_celt_compute_allocation(pRD, startBand, endBand, boost, cap, trim, bits, C, LM, &alloc);

    /* Section 4.3.2.2: fine energy. */
    mdaopus_celt_decode_fine_energy(pRD, pDecoder, startBand, endBand, C, alloc.fineBits);

    /* Section 4.3.4: shapes. */
    for (i = 0; i < C * N; i += 1) {
        X[i] = 0;
    }
    for (i = 0; i < MDAOPUS_CELT_BANDS * 2; i += 1) {
        collapseMasks[i] = 0;
    }
    mdaopus_celt_decode_bands(pRD, pDecoder, startBand, endBand, C, LM, transient, spread, &alloc, tf, (mdaopus_int32)(budgetBits << MDAOPUS_CELT_BITRES) - antiCollapseReserve, X, collapseMasks);

    if (antiCollapseReserve > 0) {
        antiCollapse = mdaopus_range_decoder_decode_raw_bits(pRD, 1) != 0;
    }

    mdaopus_celt_decode_final_energy(pRD, pDecoder, startBand, endBand, C, alloc.fineBits, alloc.finePriority, (mdaopus_int32)budgetBits - (mdaopus_int32)mdaopus_range_decoder_tell(pRD));

    if (antiCollapse) {
        mdaopus_celt_anti_collapse(pDecoder, X, collapseMasks, LM, C, N, startBand, endBand, alloc.shapeBits);
    }

    if (silence) {
        for (c = 0; c < 2; c += 1) {
            for (i = 0; i < MDAOPUS_CELT_BANDS; i += 1) {
                pDecoder->energy[c][i] = -28.0f;
            }
        }
    }

    /* Sections 4.3.6 and 4.3.7: denormalize and transform. */
    {
        mdaopus_int32 B = transient ? M : 1;
        if (C == 2 && CC == 1) {
            mdaopus_celt_denormalize(X, pDecoder->energy[0], startBand, endBand, LM, N, freq);
            mdaopus_celt_denormalize(X + N, pDecoder->energy[1], startBand, endBand, LM, N, freq2);
            for (i = 0; i < N; i += 1) {
                freq[i] = 0.5f * (freq[i] + freq2[i]);
            }
            mdaopus_celt_synthesize_channel(pTables, freq, N, B, pDecoder->history[0]);
        } else {
            for (c = 0; c < CC; c += 1) {
                mdaopus_celt_denormalize(X + ((C == 2) ? c : 0) * N, pDecoder->energy[(C == 2) ? c : 0], startBand, endBand, LM, N, freq);
                mdaopus_celt_synthesize_channel(pTables, freq, N, B, pDecoder->history[c]);
            }
        }
    }

    /* Section 4.3.7.1: post-filter, then de-emphasis. */
    pDecoder->postfilterPeriod = mdaopus_max_i32(pDecoder->postfilterPeriod, MDAOPUS_CELT_POSTFILTER_MIN_PERIOD);
    pDecoder->postfilterPeriodOld = mdaopus_max_i32(pDecoder->postfilterPeriodOld, MDAOPUS_CELT_POSTFILTER_MIN_PERIOD);
    postfilterPeriod = mdaopus_max_i32(postfilterPeriod, MDAOPUS_CELT_POSTFILTER_MIN_PERIOD);
    for (c = 0; c < CC; c += 1) {
        float* y = pDecoder->history[c] + MDAOPUS_CELT_HISTORY - N;
        mdaopus_celt_postfilter(y, MDAOPUS_CELT_SHORT_BLOCK, pDecoder->postfilterPeriodOld, pDecoder->postfilterPeriod, pDecoder->postfilterGainOld, pDecoder->postfilterGain, pDecoder->postfilterTapsetOld, pDecoder->postfilterTapset);
        if (LM != 0) {
            mdaopus_celt_postfilter(y + MDAOPUS_CELT_SHORT_BLOCK, N - MDAOPUS_CELT_SHORT_BLOCK, pDecoder->postfilterPeriod, postfilterPeriod, pDecoder->postfilterGain, postfilterGain, pDecoder->postfilterTapset, postfilterTapset);
        }
        mdaopus_celt_deemphasize(y, N, &pDecoder->preemphasisState[c], pOut + c, CC);
    }
    pDecoder->postfilterPeriodOld = pDecoder->postfilterPeriod;
    pDecoder->postfilterGainOld   = pDecoder->postfilterGain;
    pDecoder->postfilterTapsetOld = pDecoder->postfilterTapset;
    pDecoder->postfilterPeriod = postfilterPeriod;
    pDecoder->postfilterGain   = postfilterGain;
    pDecoder->postfilterTapset = postfilterTapset;
    if (LM != 0) {
        pDecoder->postfilterPeriodOld = pDecoder->postfilterPeriod;
        pDecoder->postfilterGainOld   = pDecoder->postfilterGain;
        pDecoder->postfilterTapsetOld = pDecoder->postfilterTapset;
    }

    /* Energy bookkeeping for the next frame. */
    if (C == 1) {
        for (i = 0; i < MDAOPUS_CELT_BANDS; i += 1) {
            pDecoder->energy[1][i] = pDecoder->energy[0][i];
        }
    }
    for (c = 0; c < 2; c += 1) {
        for (i = 0; i < MDAOPUS_CELT_BANDS; i += 1) {
            if (!transient) {
                pDecoder->energyPrev2[c][i] = pDecoder->energyPrev[c][i];
                pDecoder->energyPrev[c][i] = pDecoder->energy[c][i];
            } else {
                pDecoder->energyPrev[c][i] = mdaopus_min_f32(pDecoder->energyPrev[c][i], pDecoder->energy[c][i]);
            }
        }
        for (i = 0; i < startBand; i += 1) {
            pDecoder->energy[c][i] = 0;
            pDecoder->energyPrev[c][i] = pDecoder->energyPrev2[c][i] = -28.0f;
        }
        for (i = endBand; i < MDAOPUS_CELT_BANDS; i += 1) {
            pDecoder->energy[c][i] = 0;
            pDecoder->energyPrev[c][i] = pDecoder->energyPrev2[c][i] = -28.0f;
        }
    }

    /* The final range coder state seeds the noise generator of the next frame. */
    pDecoder->finalRange = mdaopus_range_decoder_final_range(pRD);
    pDecoder->seed = pDecoder->finalRange;
    pDecoder->lostFrames = 0;

    if (mdaopus_range_decoder_tell(pRD) > budgetBits) {
        return MDAOPUS_BAD_DATA;
    }
    return MDAOPUS_SUCCESS;
}

/*
Packet loss concealment for the CELT layer (Section 4.4, non-normative). The most recent output is extrapolated by
repeating its last pitch period with decreasing amplitude. The extrapolation also provides the windowed tail that the
next decoded frame will cross-fade with, so there is no discontinuity in either direction.
*/
static mdaopus_int32 mdaopus_celt_find_pitch(const float* pHistory)
{
    /* Normalized correlation over the last 1024 samples, on a 4x decimated copy for speed. */
    float x[MDAOPUS_CELT_HISTORY / 4];
    mdaopus_int32 n = MDAOPUS_CELT_HISTORY / 4;
    mdaopus_int32 lag, bestLag = 0;
    float best = 0;
    mdaopus_int32 i;

    for (i = 0; i < n; i += 1) {
        x[i] = pHistory[4*i] + pHistory[4*i + 1] + pHistory[4*i + 2] + pHistory[4*i + 3];
    }
    /* Correlate the last 256 decimated samples against the segment `lag` earlier, lag 30..256 (120..1024 samples). */
    for (lag = 30; lag <= 256; lag += 1) {
        float xy = 0, yy = 0;
        for (i = n - 256; i < n; i += 1) {
            xy += x[i] * x[i - lag];
            yy += x[i - lag] * x[i - lag];
        }
        if (yy > 0) {
            float score = xy / (float)sqrt(yy);
            if (score > best) {
                best = score;
                bestLag = lag;
            }
        }
    }
    return bestLag * 4;
}

static void mdaopus_celt_conceal(mdaopus_celt_decoder* pDecoder, const mdaopus_mdct_tables* pTables, mdaopus_int32 N, float* pOut)
{
    mdaopus_int32 CC = pDecoder->channels;
    float attenuation;
    mdaopus_int32 c, i;

    (void)pTables;

    if (pDecoder->lostFrames == 0) {
        pDecoder->lastPitch = mdaopus_celt_find_pitch(pDecoder->history[0]);
    }
    attenuation = 1.0f;
    for (i = 0; i < pDecoder->lostFrames; i += 1) {
        attenuation *= 0.8f;
    }
    if (pDecoder->lostFrames >= 8) {
        attenuation = 0;
    }

    for (c = 0; c < CC; c += 1) {
        float* hist = pDecoder->history[c];
        float frame[MDAOPUS_CELT_MAX_FRAME + MDAOPUS_CELT_OVERLAP];
        mdaopus_int32 T = pDecoder->lastPitch;

        if (T < MDAOPUS_CELT_OVERLAP) {
            /* No usable periodicity: fade out. */
            for (i = 0; i < N + MDAOPUS_CELT_OVERLAP; i += 1) {
                frame[i] = 0;
            }
        } else {
            for (i = 0; i < N + MDAOPUS_CELT_OVERLAP; i += 1) {
                frame[i] = hist[MDAOPUS_CELT_HISTORY - T + (i % T)] * attenuation;
            }
        }

        /* Cross-fade the pending tail into the extrapolation, and leave a windowed tail for the next frame. */
        for (i = 0; i < MDAOPUS_CELT_OVERLAP; i += 1) {
            frame[i] = hist[MDAOPUS_CELT_HISTORY + i] + frame[i] * mdaopus_celt_window[i];
            frame[N + i] *= mdaopus_celt_window[MDAOPUS_CELT_OVERLAP - 1 - i];
        }

        for (i = 0; i < MDAOPUS_CELT_HISTORY - N; i += 1) {
            hist[i] = hist[i + N];
        }
        for (i = 0; i < N + MDAOPUS_CELT_OVERLAP; i += 1) {
            hist[MDAOPUS_CELT_HISTORY - N + i] = frame[i];
        }

        /* The history is the pre-emphasized signal, so de-emphasize for output like a decoded frame. */
        mdaopus_celt_deemphasize(hist + MDAOPUS_CELT_HISTORY - N, N, &pDecoder->preemphasisState[c], pOut + c, CC);
    }

    pDecoder->lostFrames += 1;
}


/************************************************************************************************************************************************************
*************************************************************************************************************************************************************

Opus Packets and Frames (RFC 6716 Sections 3 and 4.5)

*************************************************************************************************************************************************************
************************************************************************************************************************************************************/

/* Section 3.1: the TOC byte. */
static MDAOPUS_INLINE mdaopus_uint8 mdaopus_toc_config(mdaopus_uint8 toc) { return (mdaopus_uint8)(toc >> 3); }
static MDAOPUS_INLINE mdaopus_uint8 mdaopus_toc_stereo(mdaopus_uint8 toc) { return (mdaopus_uint8)((toc >> 2) & 1); }
static MDAOPUS_INLINE mdaopus_uint8 mdaopus_toc_code(mdaopus_uint8 toc)   { return (mdaopus_uint8)(toc & 3); }

static mdaopus_mode mdaopus_toc_mode(mdaopus_uint8 toc)
{
    mdaopus_uint8 config = mdaopus_toc_config(toc);
    if (config < 12) return mdaopus_mode_silk;
    if (config < 16) return mdaopus_mode_hybrid;
    return mdaopus_mode_celt;
}

static mdaopus_bandwidth mdaopus_toc_bandwidth(mdaopus_uint8 toc)
{
    mdaopus_uint8 config = mdaopus_toc_config(toc);
    if (config < 12) {
        return (mdaopus_bandwidth)(config / 4);                              /* NB, MB, WB */
    }
    if (config < 16) {
        return (config < 14) ? mdaopus_bandwidth_superwideband : mdaopus_bandwidth_fullband;
    }
    switch ((config - 16) / 4) {
        case 0:  return mdaopus_bandwidth_narrowband;
        case 1:  return mdaopus_bandwidth_wideband;
        case 2:  return mdaopus_bandwidth_superwideband;
        default: return mdaopus_bandwidth_fullband;
    }
}

/* Frame duration in 48 kHz samples. */
static mdaopus_int32 mdaopus_toc_frame_size(mdaopus_uint8 toc)
{
    mdaopus_uint8 config = mdaopus_toc_config(toc);
    if (config < 12) {
        switch (config & 3) {                                              /* 10, 20, 40, 60 ms */
            case 0:  return 480;
            case 1:  return 960;
            case 2:  return 1920;
            default: return 2880;
        }
    }
    if (config < 16) {
        return (config & 1) ? 960 : 480;                                   /* 10, 20 ms */
    }
    return 120 << (config & 3);                                            /* 2.5, 5, 10, 20 ms */
}

static MDAOPUS_INLINE mdaopus_uint32 mdaopus_toc_channels(mdaopus_uint8 toc)
{
    return mdaopus_toc_stereo(toc) ? 2 : 1;
}


/*
Section 3.2: frame packing. Splits a packet into its frames. With `selfDelimited` the variant of Appendix B is parsed.
Returns the number of frames, or -1 if the packet is malformed. *pBytesConsumed receives the packet size (which for
self-delimited packets is only known after parsing).
*/
static mdaopus_int32 mdaopus_packet_read_length(const mdaopus_uint8* pData, mdaopus_int32 len, mdaopus_int32* pOffset, mdaopus_int32* pLength)
{
    mdaopus_int32 b;
    if (*pOffset >= len) {
        return -1;
    }
    b = pData[*pOffset];
    *pOffset += 1;
    if (b < 252) {
        *pLength = b;
    } else {
        if (*pOffset >= len) {
            return -1;
        }
        *pLength = pData[*pOffset] * 4 + b;
        *pOffset += 1;
    }
    return 0;
}

static mdaopus_int32 mdaopus_packet_parse(const mdaopus_uint8* pData, mdaopus_int32 len, mdaopus_bool32 selfDelimited, const mdaopus_uint8** ppFrames, mdaopus_int16* pFrameSizes, mdaopus_int32* pBytesConsumed)
{
    mdaopus_uint8 toc;
    mdaopus_int32 code;
    mdaopus_int32 count;
    mdaopus_int32 offset = 1;
    mdaopus_int32 padding = 0;
    mdaopus_int32 lastSize = -1;      /* The extra length of the self-delimited framing. */
    mdaopus_int32 i;

    if (len < 1) {
        return -1;   /* [R1] */
    }
    toc = pData[0];
    code = mdaopus_toc_code(toc);

    switch (code) {
        case 0:
        {
            count = 1;
            if (selfDelimited) {
                if (mdaopus_packet_read_length(pData, len, &offset, &lastSize) != 0) return -1;
                pFrameSizes[0] = (mdaopus_int16)lastSize;
            } else {
                pFrameSizes[0] = (mdaopus_int16)(len - 1);
            }
        } break;

        case 1:
        {
            count = 2;
            if (selfDelimited) {
                if (mdaopus_packet_read_length(pData, len, &offset, &lastSize) != 0) return -1;
                pFrameSizes[0] = pFrameSizes[1] = (mdaopus_int16)lastSize;
            } else {
                if (((len - 1) & 1) != 0) return -1;   /* [R3] */
                pFrameSizes[0] = pFrameSizes[1] = (mdaopus_int16)((len - 1) / 2);
            }
        } break;

        case 2:
        {
            mdaopus_int32 size0;
            count = 2;
            if (mdaopus_packet_read_length(pData, len, &offset, &size0) != 0) return -1;
            pFrameSizes[0] = (mdaopus_int16)size0;
            if (selfDelimited) {
                if (mdaopus_packet_read_length(pData, len, &offset, &lastSize) != 0) return -1;
                pFrameSizes[1] = (mdaopus_int16)lastSize;
            } else {
                if (size0 > len - offset) return -1;  /* [R4] */
                pFrameSizes[1] = (mdaopus_int16)(len - offset - size0);
            }
        } break;

        default:
        {
            mdaopus_int32 countByte;
            mdaopus_bool32 vbr, hasPadding;
            mdaopus_int32 frameSize = mdaopus_toc_frame_size(toc);
            if (len < 2) return -1;   /* [R6, R7] */
            countByte = pData[1];
            offset = 2;
            count = countByte & 0x3F;
            vbr = (countByte & 0x80) != 0;
            hasPadding = (countByte & 0x40) != 0;
            if (count == 0 || count * frameSize > 5760) return -1;   /* [R5]: at most 120 ms. */

            /* Section 3.2.5: padding. The padding length bytes count towards the padding. RFC 8251 Section 4: shrink len as we go. */
            if (hasPadding) {
                mdaopus_int32 p;
                do {
                    if (offset >= len) return -1;
                    p = pData[offset];
                    offset += 1;
                    len -= (p == 255) ? 254 : p;
                    padding += (p == 255) ? 254 : p;
                    if (len < offset) return -1;
                } while (p == 255);
            }

            if (vbr) {
                mdaopus_int32 total = 0;
                for (i = 0; i < count - 1; i += 1) {
                    mdaopus_int32 s;
                    if (mdaopus_packet_read_length(pData, len, &offset, &s) != 0) return -1;
                    pFrameSizes[i] = (mdaopus_int16)s;
                    total += s;
                }
                if (selfDelimited) {
                    if (mdaopus_packet_read_length(pData, len, &offset, &lastSize) != 0) return -1;
                    pFrameSizes[count - 1] = (mdaopus_int16)lastSize;
                } else {
                    if (total > len - offset) return -1;   /* [R7] */
                    pFrameSizes[count - 1] = (mdaopus_int16)(len - offset - total);
                }
            } else {
                mdaopus_int32 size;
                if (selfDelimited) {
                    if (mdaopus_packet_read_length(pData, len, &offset, &lastSize) != 0) return -1;
                    size = lastSize;
                } else {
                    if ((len - offset) % count != 0) return -1;   /* [R6] */
                    size = (len - offset) / count;
                }
                for (i = 0; i < count; i += 1) {
                    pFrameSizes[i] = (mdaopus_int16)size;
                }
            }
        } break;
    }

    /* Lay out the frames and check that they fit. */
    for (i = 0; i < count; i += 1) {
        if (pFrameSizes[i] < 0 || pFrameSizes[i] > MDAOPUS_MAX_FRAME_SIZE_IN_BYTES) return -1;   /* [R2] */
        if (offset + pFrameSizes[i] > len) return -1;
        ppFrames[i] = pData + offset;
        offset += pFrameSizes[i];
    }

    if (pBytesConsumed != NULL) {
        *pBytesConsumed = offset + padding;
    }
    return count;
}


/*
The CELT bands coded for each audio bandwidth (Section 4.3): 4, 8, 12 and 20 kHz.
*/
static mdaopus_int32 mdaopus_celt_end_band(mdaopus_bandwidth bandwidth)
{
    switch (bandwidth) {
        case mdaopus_bandwidth_narrowband:    return 13;
        case mdaopus_bandwidth_mediumband:    return 17;
        case mdaopus_bandwidth_wideband:      return 17;
        case mdaopus_bandwidth_superwideband: return 19;
        default:                             return 21;
    }
}

/* Produces one CELT frame of silence: the pending overlap tail followed by zeros, with the post-filter fading out. */
static void mdaopus_celt_decode_silence(mdaopus_celt_decoder* pDecoder, const mdaopus_mdct_tables* pTables, mdaopus_int32 N, float* pOut)
{
    float freq[MDAOPUS_CELT_MAX_FRAME];
    mdaopus_int32 c, i;
    for (i = 0; i < N; i += 1) {
        freq[i] = 0;
    }
    for (c = 0; c < pDecoder->channels; c += 1) {
        float* y = pDecoder->history[c] + MDAOPUS_CELT_HISTORY - N;
        mdaopus_celt_synthesize_channel(pTables, freq, N, 1, pDecoder->history[c]);
        mdaopus_celt_postfilter(y, mdaopus_min_i32(N, MDAOPUS_CELT_SHORT_BLOCK), mdaopus_max_i32(pDecoder->postfilterPeriod, MDAOPUS_CELT_POSTFILTER_MIN_PERIOD), MDAOPUS_CELT_POSTFILTER_MIN_PERIOD, pDecoder->postfilterGain, 0, pDecoder->postfilterTapset, 0);
        mdaopus_celt_deemphasize(y, N, &pDecoder->preemphasisState[c], pOut + c, pDecoder->channels);
    }
    pDecoder->postfilterGain = 0;
    pDecoder->postfilterGainOld = 0;
    for (c = 0; c < 2; c += 1) {
        for (i = 0; i < MDAOPUS_CELT_BANDS; i += 1) {
            pDecoder->energy[c][i] = -28.0f;
        }
    }
}

static mdaopus_int32 mdaopus_silk_bandwidth_index(mdaopus_bandwidth bandwidth)
{
    if (bandwidth == mdaopus_bandwidth_narrowband) return MDAOPUS_SILK_BANDWIDTH_NB;
    if (bandwidth == mdaopus_bandwidth_mediumband) return MDAOPUS_SILK_BANDWIDTH_MB;
    return MDAOPUS_SILK_BANDWIDTH_WB;   /* WB, and the Hybrid modes. */
}

/*
Section 4.5: decodes one Opus frame of the current packet (mode, bandwidth, channels and frame size are taken from
the stream, which the packet decoder set from the TOC byte). A zero-length frame is a lost or DTX frame and is
concealed. Output is interleaved 48 kHz with pOpusStream->channels channels.
*/
static mdaopus_result mdaopus_stream_decode_frame(mdaopus_stream* pOpusStream, const mdaopus_uint8* pData, mdaopus_int32 len, float* pOut)
{
    mdaopus_int32 CC = (mdaopus_int32)pOpusStream->channels;
    mdaopus_int32 C = pOpusStream->streamChannels;
    mdaopus_mode mode = (mdaopus_mode)pOpusStream->mode;
    mdaopus_bandwidth bandwidth = (mdaopus_bandwidth)pOpusStream->bandwidth;
    mdaopus_int32 N = pOpusStream->frameSize;
    mdaopus_range_decoder rd;
    mdaopus_bool32 redundancy = MDAOPUS_FALSE;
    mdaopus_bool32 redundancyAtStart = MDAOPUS_FALSE;
    mdaopus_int32 redundancyBytes = 0;
    mdaopus_uint32 redundancyRange = 0;
    float redundant[240 * 2];
    float transition[MDAOPUS_CELT_SHORT_BLOCK * 2];
    mdaopus_bool32 haveTransition = MDAOPUS_FALSE;
    mdaopus_bool32 needTransition;
    mdaopus_bool32 celtReset = MDAOPUS_FALSE;
    mdaopus_result result;
    mdaopus_int32 i, c;

    /* Lost frame. The TOC of a lost packet can announce up to 60 ms, which the MDCT layer conceals in 20 ms pieces. */
    if (len == 0) {
        if (pOpusStream->prevMode == -1) {
            for (i = 0; i < N * CC; i += 1) pOut[i] = 0;
        } else if (pOpusStream->prevMode == mdaopus_mode_celt) {
            mdaopus_int32 done;
            for (done = 0; done < N; done += MDAOPUS_CELT_MAX_FRAME) {
                mdaopus_celt_conceal(&pOpusStream->celt, &pOpusStream->mdct, mdaopus_min_i32(N - done, MDAOPUS_CELT_MAX_FRAME), pOut + done * CC);
            }
        } else {
            mdaopus_silk_conceal(&pOpusStream->silk, pOpusStream->silkWasStereo, N / 48, CC, pOut);
            if (pOpusStream->prevMode == mdaopus_mode_hybrid) {
                float celtOut[MDAOPUS_CELT_MAX_FRAME * 2];
                mdaopus_int32 done;
                for (done = 0; done < N; done += MDAOPUS_CELT_MAX_FRAME) {
                    mdaopus_int32 chunk = mdaopus_min_i32(N - done, MDAOPUS_CELT_MAX_FRAME);
                    mdaopus_celt_conceal(&pOpusStream->celt, &pOpusStream->mdct, chunk, celtOut);
                    for (i = 0; i < chunk * CC; i += 1) pOut[done * CC + i] += celtOut[i];
                }
            }
        }
        return MDAOPUS_SUCCESS;
    }

    mdaopus_range_decoder_init(&rd, pData, (mdaopus_uint32)len);

    /* Section 4.5.2: state resets. */
    if (mode != mdaopus_mode_celt) {
        mdaopus_int32 silkBandwidth = mdaopus_silk_bandwidth_index(bandwidth);
        if (pOpusStream->prevMode == -1 || pOpusStream->prevMode == mdaopus_mode_celt) {
            mdaopus_silk_init(&pOpusStream->silk, silkBandwidth);
        } else if (pOpusStream->silkBandwidth != silkBandwidth) {
            mdaopus_silk_set_bandwidth(&pOpusStream->silk, silkBandwidth);
        }
        pOpusStream->silkBandwidth = silkBandwidth;
    }
    if (pOpusStream->prevMode != -1) {
        if (mode == mdaopus_mode_celt) {
            celtReset = (pOpusStream->prevMode != mdaopus_mode_celt) && !pOpusStream->prevRedundancy;
        } else if (mode == mdaopus_mode_hybrid) {
            celtReset = (pOpusStream->prevMode == mdaopus_mode_celt) || (pOpusStream->prevMode == mdaopus_mode_silk && !pOpusStream->prevRedundancy);
        }
    }

    /* Transitions out of a mode that used the MDCT layer keep its pending overlap (Section 4.5: "c" in Figure 18),
       unless a redundant frame at the start of this frame takes care of it. Decided below once redundancy is known. */
    needTransition = (pOpusStream->prevMode != -1 && pOpusStream->prevMode != mdaopus_mode_silk && (mode == mdaopus_mode_silk || celtReset));

    if (mode == mdaopus_mode_celt) {
        if (celtReset) {
            mdaopus_celt_reset(&pOpusStream->celt);
        }
        result = mdaopus_celt_decode_frame(&pOpusStream->celt, &pOpusStream->mdct, &rd, N, C, 0, mdaopus_celt_end_band(bandwidth), pOut);
        if (result != MDAOPUS_SUCCESS) {
            return result;
        }
    } else {
        /* SILK part. */
        mdaopus_bool32 isStereoPacket = (C == 2);
        mdaopus_int32 frameDurationMs = N / 48;
        mdaopus_uint32 tell;

        mdaopus_silk_decode(&pOpusStream->silk, &rd, isStereoPacket, frameDurationMs, CC, pOut);
        pOpusStream->silkWasStereo = isStereoPacket;

        /* Section 4.5.1: redundancy. */
        tell = mdaopus_range_decoder_tell(&rd);
        if (mode == mdaopus_mode_silk) {
            redundancy = (tell + 17 <= (mdaopus_uint32)len * 8);
        } else {
            if (tell + 37 <= (mdaopus_uint32)len * 8) {
                redundancy = mdaopus_range_decoder_decode_bit(&rd, 12) != 0;
            }
        }
        if (redundancy) {
            mdaopus_int32 wholeBytesLeft;
            redundancyAtStart = mdaopus_range_decoder_decode_bit(&rd, 1) != 0;
            wholeBytesLeft = len - (mdaopus_int32)((mdaopus_range_decoder_tell(&rd) + 7) >> 3);
            if (mode == mdaopus_mode_silk) {
                redundancyBytes = wholeBytesLeft;
            } else {
                redundancyBytes = 2 + (mdaopus_int32)mdaopus_range_decoder_decode_uint(&rd, 256);
                if (redundancyBytes > wholeBytesLeft) {
                    return MDAOPUS_BAD_DATA;     /* Section 4.5.1.3: the frame is invalid. */
                }
            }
            mdaopus_range_decoder_shrink(&rd, (mdaopus_uint32)(len - redundancyBytes));
        }

        if (needTransition && !(redundancy && redundancyAtStart)) {
            mdaopus_celt_decode_silence(&pOpusStream->celt, &pOpusStream->mdct, MDAOPUS_CELT_SHORT_BLOCK, transition);
            haveTransition = MDAOPUS_TRUE;
        }

        /* Section 4.5.1.4: a redundant frame at the start of a CELT to SILK/Hybrid transition uses the old CELT state. */
        if (redundancy && redundancyAtStart) {
            mdaopus_range_decoder rrd;
            mdaopus_range_decoder_init(&rrd, pData + len - redundancyBytes, (mdaopus_uint32)redundancyBytes);
            result = mdaopus_celt_decode_frame(&pOpusStream->celt, &pOpusStream->mdct, &rrd, 240, C, 0, mdaopus_celt_end_band((bandwidth == mdaopus_bandwidth_mediumband) ? mdaopus_bandwidth_wideband : bandwidth), redundant);
            if (result != MDAOPUS_SUCCESS) {
                return result;
            }
            redundancyRange = mdaopus_range_decoder_final_range(&rrd);
        }

        if (mode == mdaopus_mode_hybrid) {
            float celtOut[MDAOPUS_CELT_MAX_FRAME * 2];
            if (celtReset) {
                mdaopus_celt_reset(&pOpusStream->celt);
            }
            result = mdaopus_celt_decode_frame(&pOpusStream->celt, &pOpusStream->mdct, &rd, N, C, 17, mdaopus_celt_end_band(bandwidth), celtOut);
            if (result != MDAOPUS_SUCCESS) {
                return result;
            }
            for (i = 0; i < N * CC; i += 1) {
                pOut[i] += celtOut[i];
            }
        }

        /* Section 4.5.1.4: a redundant frame at the end of a SILK/Hybrid to CELT transition starts from a reset CELT state. */
        if (redundancy && !redundancyAtStart) {
            mdaopus_range_decoder rrd;
            mdaopus_celt_reset(&pOpusStream->celt);
            mdaopus_range_decoder_init(&rrd, pData + len - redundancyBytes, (mdaopus_uint32)redundancyBytes);
            result = mdaopus_celt_decode_frame(&pOpusStream->celt, &pOpusStream->mdct, &rrd, 240, C, 0, mdaopus_celt_end_band((bandwidth == mdaopus_bandwidth_mediumband) ? mdaopus_bandwidth_wideband : bandwidth), redundant);
            if (result != MDAOPUS_SUCCESS) {
                return result;
            }
            redundancyRange = mdaopus_range_decoder_final_range(&rrd);
        }

        /* Cross-lap the redundant frame with the SILK/Hybrid output. Section 4.5.1.4 asks for CELT's power-complementary
           MDCT window: the window is applied on both analysis and synthesis, so the weight a sample ends up with across
           an MDCT overlap is the square of the window, and the squares of the rising and falling halves sum to one. */
        if (redundancy) {
            if (redundancyAtStart) {
                for (i = 0; i < MDAOPUS_CELT_SHORT_BLOCK; i += 1) {
                    float wUp = mdaopus_celt_window[i] * mdaopus_celt_window[i];
                    float wDown = 1.0f - wUp;
                    for (c = 0; c < CC; c += 1) {
                        pOut[i*CC + c] = redundant[i*CC + c];
                        pOut[(MDAOPUS_CELT_SHORT_BLOCK + i)*CC + c] = redundant[(MDAOPUS_CELT_SHORT_BLOCK + i)*CC + c] * wDown + pOut[(MDAOPUS_CELT_SHORT_BLOCK + i)*CC + c] * wUp;
                    }
                }
            } else {
                for (i = 0; i < MDAOPUS_CELT_SHORT_BLOCK; i += 1) {
                    float wUp = mdaopus_celt_window[i] * mdaopus_celt_window[i];
                    float wDown = 1.0f - wUp;
                    for (c = 0; c < CC; c += 1) {
                        mdaopus_int32 o = (N - MDAOPUS_CELT_SHORT_BLOCK + i)*CC + c;
                        pOut[o] = pOut[o] * wDown + redundant[(MDAOPUS_CELT_SHORT_BLOCK + i)*CC + c] * wUp;
                    }
                }
            }
        }
    }

    /* Add the overlap left over by the previous mode to the start of this frame. */
    if (haveTransition) {
        for (i = 0; i < MDAOPUS_CELT_SHORT_BLOCK * CC; i += 1) {
            pOut[i] += transition[i];
        }
    }

    pOpusStream->rangeFinal = mdaopus_range_decoder_final_range(&rd) ^ redundancyRange;
    pOpusStream->prevMode = (mdaopus_int32)mode;
    pOpusStream->prevBandwidth = (mdaopus_int32)bandwidth;
    pOpusStream->prevRedundancy = redundancy && !redundancyAtStart;
    pOpusStream->prevFrameSize = N;
    return MDAOPUS_SUCCESS;
}


/*
Public low-level API.
*/
MDAOPUS_API mdaopus_result mdaopus_stream_init(mdaopus_stream* pOpusStream, mdaopus_uint32 channels)
{
    if (pOpusStream == NULL || (channels != 1 && channels != 2)) {
        return MDAOPUS_INVALID_ARGS;
    }
    MDAOPUS_ZERO_OBJECT(pOpusStream);
    pOpusStream->channels = channels;
    mdaopus_mdct_tables_init(&pOpusStream->mdct);
    mdaopus_stream_reset(pOpusStream);
    return MDAOPUS_SUCCESS;
}

MDAOPUS_API void mdaopus_stream_reset(mdaopus_stream* pOpusStream)
{
    if (pOpusStream == NULL) {
        return;
    }
    pOpusStream->streamChannels = (mdaopus_int32)pOpusStream->channels;
    pOpusStream->mode = -1;
    pOpusStream->bandwidth = mdaopus_bandwidth_fullband;
    pOpusStream->frameSize = 960;
    pOpusStream->prevMode = -1;
    pOpusStream->prevBandwidth = -1;
    pOpusStream->prevRedundancy = MDAOPUS_FALSE;
    pOpusStream->prevFrameSize = 960;
    pOpusStream->silkBandwidth = MDAOPUS_SILK_BANDWIDTH_WB;
    pOpusStream->silkWasStereo = MDAOPUS_FALSE;
    pOpusStream->rangeFinal = 0;
    mdaopus_silk_init(&pOpusStream->silk, MDAOPUS_SILK_BANDWIDTH_WB);
    mdaopus_celt_init(&pOpusStream->celt, (mdaopus_int32)pOpusStream->channels);
}

static mdaopus_result mdaopus_stream_decode_packet_ex(mdaopus_stream* pOpusStream, const void* pData, size_t dataSize, mdaopus_bool32 selfDelimited, float* pPCMOut, mdaopus_uint32* pPCMFrameCount, mdaopus_int32* pBytesConsumed)
{
    const mdaopus_uint8* pData8 = (const mdaopus_uint8*)pData;
    const mdaopus_uint8* ppFrames[MDAOPUS_MAX_OPUS_FRAMES_PER_PACKET];
    mdaopus_int16 frameSizes[MDAOPUS_MAX_OPUS_FRAMES_PER_PACKET];
    mdaopus_int32 count, consumed, i;
    mdaopus_uint32 total = 0;

    if (pPCMFrameCount != NULL) *pPCMFrameCount = 0;
    if (pBytesConsumed != NULL) *pBytesConsumed = 0;
    if (pOpusStream == NULL || pData == NULL || pPCMOut == NULL) {
        return MDAOPUS_INVALID_ARGS;
    }
    if (dataSize == 0 || dataSize > MDAOPUS_MAX_PACKET_SIZE_IN_BYTES) {
        return MDAOPUS_BAD_DATA;
    }

    count = mdaopus_packet_parse(pData8, (mdaopus_int32)dataSize, selfDelimited, ppFrames, frameSizes, &consumed);
    if (count < 0) {
        return MDAOPUS_BAD_DATA;
    }

    pOpusStream->mode           = (mdaopus_int32)mdaopus_toc_mode(pData8[0]);
    pOpusStream->bandwidth      = (mdaopus_int32)mdaopus_toc_bandwidth(pData8[0]);
    pOpusStream->frameSize      = mdaopus_toc_frame_size(pData8[0]);
    pOpusStream->streamChannels = (mdaopus_int32)mdaopus_toc_channels(pData8[0]);

    if ((mdaopus_uint32)count * (mdaopus_uint32)pOpusStream->frameSize > MDAOPUS_MAX_PCM_FRAMES_PER_PACKET) {
        return MDAOPUS_BAD_DATA;
    }

    for (i = 0; i < count; i += 1) {
        mdaopus_result result = mdaopus_stream_decode_frame(pOpusStream, ppFrames[i], frameSizes[i], pPCMOut + total * pOpusStream->channels);
        if (result != MDAOPUS_SUCCESS) {
            return result;
        }
        total += (mdaopus_uint32)pOpusStream->frameSize;
    }

    if (pPCMFrameCount != NULL) *pPCMFrameCount = total;
    if (pBytesConsumed != NULL) *pBytesConsumed = consumed;
    return MDAOPUS_SUCCESS;
}

MDAOPUS_API mdaopus_result mdaopus_stream_decode_packet(mdaopus_stream* pOpusStream, const void* pData, size_t dataSize, float* pPCMOut, mdaopus_uint32* pPCMFrameCount)
{
    return mdaopus_stream_decode_packet_ex(pOpusStream, pData, dataSize, MDAOPUS_FALSE, pPCMOut, pPCMFrameCount, NULL);
}

static MDAOPUS_INLINE mdaopus_int16 mdaopus_f32_to_s16(float x)
{
    x *= 32768.0f;
    x = (x > 0) ? x + 0.5f : x - 0.5f;
    if (x > 32767.0f) x = 32767.0f;
    if (x < -32768.0f) x = -32768.0f;
    return (mdaopus_int16)x;
}

static void mdaopus_f32_to_s16_array(const float* pIn, mdaopus_int16* pOut, size_t count)
{
    size_t i;
    for (i = 0; i < count; i += 1) {
        pOut[i] = mdaopus_f32_to_s16(pIn[i]);
    }
}

MDAOPUS_API mdaopus_result mdaopus_stream_decode_packet_s16(mdaopus_stream* pOpusStream, const void* pData, size_t dataSize, mdaopus_int16* pPCMOut, mdaopus_uint32* pPCMFrameCount)
{
    float pcm[MDAOPUS_MAX_PCM_FRAMES_PER_PACKET * 2];
    mdaopus_uint32 frameCount = 0;
    mdaopus_result result;

    if (pPCMFrameCount != NULL) *pPCMFrameCount = 0;
    if (pOpusStream == NULL || pPCMOut == NULL) {
        return MDAOPUS_INVALID_ARGS;
    }
    result = mdaopus_stream_decode_packet(pOpusStream, pData, dataSize, pcm, &frameCount);
    if (result != MDAOPUS_SUCCESS) {
        return result;
    }
    mdaopus_f32_to_s16_array(pcm, pPCMOut, (size_t)frameCount * pOpusStream->channels);
    if (pPCMFrameCount != NULL) *pPCMFrameCount = frameCount;
    return MDAOPUS_SUCCESS;
}

MDAOPUS_API mdaopus_result mdaopus_stream_decode_lost(mdaopus_stream* pOpusStream, mdaopus_uint32 pcmFrameCount, float* pPCMOut)
{
    mdaopus_uint32 done = 0;

    if (pOpusStream == NULL || pPCMOut == NULL) {
        return MDAOPUS_INVALID_ARGS;
    }
    if (pcmFrameCount == 0 || (pcmFrameCount % 120) != 0 || pcmFrameCount > MDAOPUS_MAX_PCM_FRAMES_PER_PACKET) {
        return MDAOPUS_INVALID_ARGS;
    }

    while (done < pcmFrameCount) {
        mdaopus_uint32 remaining = pcmFrameCount - done;
        mdaopus_uint32 chunk;
        if (pOpusStream->prevMode == mdaopus_mode_celt || pOpusStream->prevMode == -1) {
            /* Any multiple of 2.5 ms up to 20 ms. */
            chunk = (remaining >= 960) ? 960 : (remaining >= 480) ? 480 : (remaining >= 240) ? 240 : 120;
            pOpusStream->frameSize = (mdaopus_int32)chunk;
            mdaopus_stream_decode_frame(pOpusStream, NULL, 0, pPCMOut + done * pOpusStream->channels);
        } else {
            /* SILK conceals in 10 ms units; a shorter remainder takes the first part of a 10 ms unit. */
            float tmp[480 * 2];
            chunk = (remaining >= 960) ? 960 : 480;
            pOpusStream->frameSize = (mdaopus_int32)chunk;
            if (remaining >= chunk) {
                mdaopus_stream_decode_frame(pOpusStream, NULL, 0, pPCMOut + done * pOpusStream->channels);
            } else {
                mdaopus_stream_decode_frame(pOpusStream, NULL, 0, tmp);
                MDAOPUS_COPY_MEMORY(pPCMOut + done * pOpusStream->channels, tmp, remaining * pOpusStream->channels * sizeof(float));
                chunk = remaining;
            }
        }
        done += chunk;
    }

    return MDAOPUS_SUCCESS;
}

MDAOPUS_API mdaopus_uint32 mdaopus_stream_get_final_range(const mdaopus_stream* pOpusStream)
{
    if (pOpusStream == NULL) {
        return 0;
    }
    return pOpusStream->rangeFinal;
}

MDAOPUS_API mdaopus_result mdaopus_packet_get_pcm_frame_count(const void* pData, size_t dataSize, mdaopus_uint32* pPCMFrameCount)
{
    const mdaopus_uint8* ppFrames[MDAOPUS_MAX_OPUS_FRAMES_PER_PACKET];
    mdaopus_int16 frameSizes[MDAOPUS_MAX_OPUS_FRAMES_PER_PACKET];
    mdaopus_int32 count;

    if (pPCMFrameCount != NULL) *pPCMFrameCount = 0;
    if (pData == NULL || dataSize == 0 || pPCMFrameCount == NULL) {
        return MDAOPUS_INVALID_ARGS;
    }
    count = mdaopus_packet_parse((const mdaopus_uint8*)pData, (mdaopus_int32)dataSize, MDAOPUS_FALSE, ppFrames, frameSizes, NULL);
    if (count < 0) {
        return MDAOPUS_BAD_DATA;
    }
    *pPCMFrameCount = (mdaopus_uint32)count * (mdaopus_uint32)mdaopus_toc_frame_size(((const mdaopus_uint8*)pData)[0]);
    return MDAOPUS_SUCCESS;
}

MDAOPUS_API mdaopus_mode mdaopus_packet_get_mode(const void* pData, size_t dataSize)
{
    if (pData == NULL || dataSize == 0) return mdaopus_mode_silk;
    return mdaopus_toc_mode(((const mdaopus_uint8*)pData)[0]);
}

MDAOPUS_API mdaopus_bandwidth mdaopus_packet_get_bandwidth(const void* pData, size_t dataSize)
{
    if (pData == NULL || dataSize == 0) return mdaopus_bandwidth_narrowband;
    return mdaopus_toc_bandwidth(((const mdaopus_uint8*)pData)[0]);
}

MDAOPUS_API mdaopus_uint32 mdaopus_packet_get_channels(const void* pData, size_t dataSize)
{
    if (pData == NULL || dataSize == 0) return 0;
    return mdaopus_toc_channels(((const mdaopus_uint8*)pData)[0]);
}


/***********************************************************************************************************************************************************

High-Level Opus Decoding API (Ogg Opus)

RFC 7845. Ogg page parsing, OpusHead/OpusTags, multistream channel mapping, pre-skip, output gain, end trimming and seeking.

************************************************************************************************************************************************************/
#define MDAOPUS_OGG_CAPTURE_PATTERN      0x5367674F  /* "OggS" little endian */
#define MDAOPUS_OGG_HEADER_CONTINUED     0x01
#define MDAOPUS_OGG_HEADER_BOS           0x02
#define MDAOPUS_OGG_HEADER_EOS           0x04
#ifndef MDAOPUS_OGG_PREROLL
#define MDAOPUS_OGG_PREROLL              3840        /* 80ms, as recommended by RFC 7845 - Section 4.4. */
#endif

static void* mdaopus__malloc_default(size_t sz, void* pUserData)
{
    (void)pUserData;
    return MDAOPUS_MALLOC(sz);
}

static void* mdaopus__realloc_default(void* p, size_t sz, void* pUserData)
{
    (void)pUserData;
    return MDAOPUS_REALLOC(p, sz);
}

static void mdaopus__free_default(void* p, void* pUserData)
{
    (void)pUserData;
    MDAOPUS_FREE(p);
}

static void* mdaopus__malloc_from_callbacks(size_t sz, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    if (pAllocationCallbacks == NULL) {
        return NULL;
    }

    if (pAllocationCallbacks->onMalloc != NULL) {
        return pAllocationCallbacks->onMalloc(sz, pAllocationCallbacks->pUserData);
    }

    /* Try using realloc(). */
    if (pAllocationCallbacks->onRealloc != NULL) {
        return pAllocationCallbacks->onRealloc(NULL, sz, pAllocationCallbacks->pUserData);
    }

    return NULL;
}

static void* mdaopus__realloc_from_callbacks(void* p, size_t szNew, size_t szOld, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    if (pAllocationCallbacks == NULL) {
        return NULL;
    }

    if (pAllocationCallbacks->onRealloc != NULL) {
        return pAllocationCallbacks->onRealloc(p, szNew, pAllocationCallbacks->pUserData);
    }

    /* Try emulating realloc() in terms of malloc()/free(). */
    if (pAllocationCallbacks->onMalloc != NULL && pAllocationCallbacks->onFree != NULL) {
        void* p2;

        p2 = pAllocationCallbacks->onMalloc(szNew, pAllocationCallbacks->pUserData);
        if (p2 == NULL) {
            return NULL;
        }

        if (p != NULL) {
            MDAOPUS_COPY_MEMORY(p2, p, szOld);
            pAllocationCallbacks->onFree(p, pAllocationCallbacks->pUserData);
        }

        return p2;
    }

    return NULL;
}

static void mdaopus__free_from_callbacks(void* p, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    if (p == NULL || pAllocationCallbacks == NULL) {
        return;
    }

    if (pAllocationCallbacks->onFree != NULL) {
        pAllocationCallbacks->onFree(p, pAllocationCallbacks->pUserData);
    }
}

static mdaopus_allocation_callbacks mdaopus__copy_allocation_callbacks_or_defaults(const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    if (pAllocationCallbacks != NULL) {
        /* Copy. */
        return *pAllocationCallbacks;
    } else {
        /* Defaults. */
        mdaopus_allocation_callbacks allocationCallbacks;
        allocationCallbacks.pUserData = NULL;
        allocationCallbacks.onMalloc  = mdaopus__malloc_default;
        allocationCallbacks.onRealloc = mdaopus__realloc_default;
        allocationCallbacks.onFree    = mdaopus__free_default;
        return allocationCallbacks;
    }
}


/***********************************
Stream I/O Helpers
************************************/
static MDAOPUS_INLINE mdaopus_uint16 mdaopus__read_le16(const mdaopus_uint8* p)
{
    return (mdaopus_uint16)(p[0] | (p[1] << 8));
}

static MDAOPUS_INLINE mdaopus_uint32 mdaopus__read_le32(const mdaopus_uint8* p)
{
    return (mdaopus_uint32)p[0] | ((mdaopus_uint32)p[1] << 8) | ((mdaopus_uint32)p[2] << 16) | ((mdaopus_uint32)p[3] << 24);
}

static MDAOPUS_INLINE mdaopus_int64 mdaopus__read_le64(const mdaopus_uint8* p)
{
    return (mdaopus_int64)((mdaopus_uint64)mdaopus__read_le32(p) | ((mdaopus_uint64)mdaopus__read_le32(p + 4) << 32));
}

/* Reads exactly `bytesToRead` bytes, or fails. */
static mdaopus_bool32 mdaopus__read_exact(mdaopus* pOpus, void* pBufferOut, size_t bytesToRead, mdaopus_uint64* pByteOffset)
{
    size_t bytesRead = pOpus->onRead(pOpus->pUserData, pBufferOut, bytesToRead);
    if (pByteOffset != NULL) {
        *pByteOffset += bytesRead;
    }
    return bytesRead == bytesToRead;
}

/* Seeks to an absolute byte offset. Handles offsets beyond the range of an int by seeking in steps. */
static mdaopus_bool32 mdaopus__seek_to(mdaopus* pOpus, mdaopus_uint64 offset)
{
    if (pOpus->onSeek == NULL) {
        return MDAOPUS_FALSE;
    }

    if (offset <= 0x7FFFFFFF) {
        return pOpus->onSeek(pOpus->pUserData, (int)offset, mdaopus_seek_origin_start);
    } else {
        if (!pOpus->onSeek(pOpus->pUserData, 0x7FFFFFFF, mdaopus_seek_origin_start)) {
            return MDAOPUS_FALSE;
        }
        offset -= 0x7FFFFFFF;
        while (offset > 0) {
            int step = (offset > 0x7FFFFFFF) ? 0x7FFFFFFF : (int)offset;
            if (!pOpus->onSeek(pOpus->pUserData, step, mdaopus_seek_origin_current)) {
                return MDAOPUS_FALSE;
            }
            offset -= (mdaopus_uint64)step;
        }
        return MDAOPUS_TRUE;
    }
}


/***********************************
Ogg CRC
************************************/
static void mdaopus__ogg_crc_init(mdaopus_uint32 table[256])
{
    mdaopus_uint32 i, j;
    for (i = 0; i < 256; i++) {
        mdaopus_uint32 r = i << 24;
        for (j = 0; j < 8; j++) {
            if (r & 0x80000000) {
                r = (r << 1) ^ 0x04C11DB7;
            } else {
                r = (r << 1);
            }
        }
        table[i] = r;
    }
}

static mdaopus_uint32 mdaopus__ogg_crc(const mdaopus_uint32 table[256], mdaopus_uint32 crc, const mdaopus_uint8* pData, size_t dataSize)
{
    size_t i;
    for (i = 0; i < dataSize; i++) {
        crc = (crc << 8) ^ table[((crc >> 24) & 0xFF) ^ pData[i]];
    }
    return crc;
}


/***********************************
Ogg Page Reading
************************************/
/*
Reads the next Ogg page header, resynchronising on the capture pattern if necessary. `pByteOffset` tracks the stream position. On success
`pOpus->pageStartByteOffset` is set to the position of the page. The 27 byte header plus segment table is returned in `rawHeader`.
*/
static mdaopus_result mdaopus__ogg_read_page_header(mdaopus* pOpus, mdaopus_ogg_page_header* pHeader, mdaopus_uint8 rawHeader[27 + 255], mdaopus_uint64* pByteOffset, mdaopus_uint64 maxByteOffset)
{
    mdaopus_uint32 i;

    /* Find the capture pattern. In the normal case it's right at the current position. */
    for (;;) {
        mdaopus_uint64 pageStart = *pByteOffset;

        if (maxByteOffset != 0 && pageStart >= maxByteOffset) {
            return MDAOPUS_END_OF_FILE;
        }

        if (!mdaopus__read_exact(pOpus, rawHeader, 27, pByteOffset)) {
            return MDAOPUS_END_OF_FILE;
        }

        if (rawHeader[0] == 'O' && rawHeader[1] == 'g' && rawHeader[2] == 'g' && rawHeader[3] == 'S' && rawHeader[4] == 0) {
            pHeader->headerType      = rawHeader[5];
            pHeader->granulePosition = mdaopus__read_le64(rawHeader + 6);
            pHeader->serialNumber    = mdaopus__read_le32(rawHeader + 14);
            pHeader->sequenceNumber  = mdaopus__read_le32(rawHeader + 18);
            pHeader->crc             = mdaopus__read_le32(rawHeader + 22);
            pHeader->segmentCount    = rawHeader[26];

            if (!mdaopus__read_exact(pOpus, rawHeader + 27, pHeader->segmentCount, pByteOffset)) {
                return MDAOPUS_END_OF_FILE;
            }

            pHeader->bodySize = 0;
            for (i = 0; i < pHeader->segmentCount; i++) {
                pHeader->segmentTable[i] = rawHeader[27 + i];
                pHeader->bodySize += pHeader->segmentTable[i];
            }

            pOpus->pageStartByteOffset = pageStart;
            return MDAOPUS_SUCCESS;
        }

        /*
        An Ogg stream starts with a page, so anything else at the very start is not Ogg at all. Reject it right away instead of scanning
        for a capture pattern: the input may be another format tried by the same application (a WAV or MP3 file, or an endless internet
        radio stream where the scan would never finish).
        */
        if (pageStart == 0) {
            return MDAOPUS_INVALID_FILE;
        }

        /* Not a page. Resync by scanning forward one byte at a time for the capture pattern. We have 27 bytes buffered; look for "OggS" inside them. */
        {
            mdaopus_uint32 shift = 27;
            for (i = 1; i < 27; i++) {
                if (rawHeader[i] == 'O') {
                    mdaopus_uint32 remaining = 27 - i;
                    const char* pattern = "OggS";
                    mdaopus_uint32 k;
                    mdaopus_bool32 match = MDAOPUS_TRUE;
                    for (k = 0; k < remaining && k < 4; k++) {
                        if (rawHeader[i + k] != (mdaopus_uint8)pattern[k]) {
                            match = MDAOPUS_FALSE;
                            break;
                        }
                    }
                    if (match) {
                        shift = i;
                        break;
                    }
                }
            }

            /* Seek back so that the next read starts at the candidate position. If we can't seek, we have no choice but to read forward. */
            if (pOpus->onSeek != NULL) {
                if (!pOpus->onSeek(pOpus->pUserData, -(int)(27 - shift), mdaopus_seek_origin_current)) {
                    return MDAOPUS_BAD_SEEK;
                }
                *pByteOffset -= (27 - shift);
            } else {
                /* Without seeking we can only continue from where we are. Candidates inside the buffer are lost, which only matters for corrupt files. */
            }
        }
    }
}

/* Reads the next page (any serial number) into pOpus->pPageData. */
static mdaopus_result mdaopus__ogg_read_page(mdaopus* pOpus, mdaopus_uint64 maxByteOffset)
{
    mdaopus_result result;
    mdaopus_uint8 rawHeader[27 + 255];
    mdaopus_ogg_page_header header;
    mdaopus_uint32 crc;

    for (;;) {
        result = mdaopus__ogg_read_page_header(pOpus, &header, rawHeader, &pOpus->nextPageByteOffset, maxByteOffset);
        if (result != MDAOPUS_SUCCESS) {
            return result;
        }

        if (!mdaopus__read_exact(pOpus, pOpus->pPageData, header.bodySize, &pOpus->nextPageByteOffset)) {
            return MDAOPUS_END_OF_FILE;
        }

        /* Validate the CRC. The CRC field itself is zeroed for the calculation. */
        rawHeader[22] = rawHeader[23] = rawHeader[24] = rawHeader[25] = 0;
        crc = mdaopus__ogg_crc(pOpus->crcTable, 0, rawHeader, 27 + header.segmentCount);
        crc = mdaopus__ogg_crc(pOpus->crcTable, crc, pOpus->pPageData, header.bodySize);
        if (crc != header.crc) {
            /* Corrupt page. Skip it and resynchronise on the next one. */
            continue;
        }

        pOpus->pageHeader       = header;
        pOpus->pageDataSize     = header.bodySize;
        pOpus->pageDataReadPos  = 0;
        pOpus->pageSegmentIndex = 0;
        pOpus->hasPage          = MDAOPUS_TRUE;
        return MDAOPUS_SUCCESS;
    }
}

/* Reads the next page belonging to the Opus logical stream. */
static mdaopus_result mdaopus__ogg_read_stream_page(mdaopus* pOpus, mdaopus_uint64 maxByteOffset)
{
    for (;;) {
        mdaopus_result result = mdaopus__ogg_read_page(pOpus, maxByteOffset);
        if (result != MDAOPUS_SUCCESS) {
            return result;
        }
        if (!pOpus->hasSerialNumber || pOpus->pageHeader.serialNumber == pOpus->serialNumber) {
            return MDAOPUS_SUCCESS;
        }
        /* Page from a different logical stream (e.g. a multiplexed video stream). Skip it. */
    }
}

static mdaopus_bool32 mdaopus__packet_buffer_reserve(mdaopus* pOpus, size_t size)
{
    if (size <= pOpus->packetDataCap) {
        return MDAOPUS_TRUE;
    } else {
        size_t newCap = MDAOPUS_MAX(size, pOpus->packetDataCap * 2);
        mdaopus_uint8* pNewData = (mdaopus_uint8*)mdaopus__realloc_from_callbacks(pOpus->pPacketData, newCap, pOpus->packetDataCap, &pOpus->allocationCallbacks);
        if (pNewData == NULL) {
            return MDAOPUS_FALSE;
        }
        pOpus->pPacketData = pNewData;
        pOpus->packetDataCap = newCap;
        return MDAOPUS_TRUE;
    }
}

/*
Reads the next complete packet of the Opus logical stream into pOpus->pPacketData. On output `pIsLastOnPage` is set if no further packet completes
on the page the packet ended on, in which case the page's granule position applies to the end of this packet.
*/
static mdaopus_result mdaopus__ogg_read_packet(mdaopus* pOpus, mdaopus_bool32* pIsLastOnPage)
{
    mdaopus_result result;

    *pIsLastOnPage = MDAOPUS_FALSE;
    pOpus->packetDataSize = 0;

    for (;;) {
        if (!pOpus->hasPage || pOpus->pageSegmentIndex >= pOpus->pageHeader.segmentCount) {
            mdaopus_bool32 wasAtEOS = pOpus->hasPage && (pOpus->pageHeader.headerType & MDAOPUS_OGG_HEADER_EOS) != 0;
            if (wasAtEOS) {
                return MDAOPUS_AT_END;
            }

            result = mdaopus__ogg_read_stream_page(pOpus, 0);
            if (result != MDAOPUS_SUCCESS) {
                return (result == MDAOPUS_END_OF_FILE) ? MDAOPUS_AT_END : result;
            }

            /* If we have a partial packet pending it must continue on this page, otherwise it's lost. */
            if (pOpus->packetIsContinued) {
                if ((pOpus->pageHeader.headerType & MDAOPUS_OGG_HEADER_CONTINUED) == 0) {
                    pOpus->packetDataSize = 0;
                    pOpus->packetIsContinued = MDAOPUS_FALSE;
                }
            } else {
                /* A continued fragment at the start of a page without a pending packet can't be decoded. Skip it. */
                if ((pOpus->pageHeader.headerType & MDAOPUS_OGG_HEADER_CONTINUED) != 0) {
                    while (pOpus->pageSegmentIndex < pOpus->pageHeader.segmentCount) {
                        mdaopus_uint8 lacing = pOpus->pageHeader.segmentTable[pOpus->pageSegmentIndex];
                        pOpus->pageDataReadPos += lacing;
                        pOpus->pageSegmentIndex += 1;
                        if (lacing < 255) {
                            break;
                        }
                    }
                    continue;
                }
            }
        }

        /* Consume segments. */
        while (pOpus->pageSegmentIndex < pOpus->pageHeader.segmentCount) {
            mdaopus_uint8 lacing = pOpus->pageHeader.segmentTable[pOpus->pageSegmentIndex];

            if (!mdaopus__packet_buffer_reserve(pOpus, pOpus->packetDataSize + lacing)) {
                return MDAOPUS_OUT_OF_MEMORY;
            }
            MDAOPUS_COPY_MEMORY(pOpus->pPacketData + pOpus->packetDataSize, pOpus->pPageData + pOpus->pageDataReadPos, lacing);
            pOpus->packetDataSize += lacing;
            pOpus->pageDataReadPos += lacing;
            pOpus->pageSegmentIndex += 1;

            if (lacing < 255) {
                /* Packet complete. Is it the last to complete on this page? */
                mdaopus_uint32 i;
                *pIsLastOnPage = MDAOPUS_TRUE;
                for (i = pOpus->pageSegmentIndex; i < pOpus->pageHeader.segmentCount; i++) {
                    if (pOpus->pageHeader.segmentTable[i] < 255) {
                        *pIsLastOnPage = MDAOPUS_FALSE;
                        break;
                    }
                }
                pOpus->packetIsContinued = MDAOPUS_FALSE;
                return MDAOPUS_SUCCESS;
            }
        }

        /* Reached the end of the page in the middle of a packet. It continues on the next page. */
        pOpus->packetIsContinued = MDAOPUS_TRUE;
    }
}


/***********************************
Decoding
************************************/
/* Returns the number of PCM frames of all complete, non-continued packets on the current page starting from the current segment index. */
static mdaopus_uint32 mdaopus__count_pcm_frames_on_page(mdaopus* pOpus)
{
    mdaopus_uint32 total = 0;
    mdaopus_uint32 segIndex = pOpus->pageSegmentIndex;
    mdaopus_uint32 readPos = pOpus->pageDataReadPos;

    /* Skip an initial continued fragment. */
    if ((pOpus->pageHeader.headerType & MDAOPUS_OGG_HEADER_CONTINUED) != 0 && segIndex == 0) {
        while (segIndex < pOpus->pageHeader.segmentCount) {
            mdaopus_uint8 lacing = pOpus->pageHeader.segmentTable[segIndex];
            readPos += lacing;
            segIndex += 1;
            if (lacing < 255) {
                break;
            }
        }
    }

    while (segIndex < pOpus->pageHeader.segmentCount) {
        mdaopus_uint32 packetStart = readPos;
        mdaopus_uint32 packetSize = 0;
        mdaopus_bool32 complete = MDAOPUS_FALSE;
        while (segIndex < pOpus->pageHeader.segmentCount) {
            mdaopus_uint8 lacing = pOpus->pageHeader.segmentTable[segIndex];
            packetSize += lacing;
            readPos += lacing;
            segIndex += 1;
            if (lacing < 255) {
                complete = MDAOPUS_TRUE;
                break;
            }
        }
        if (complete && packetSize > 0) {
            mdaopus_uint32 frames = 0;
            if (mdaopus_packet_get_pcm_frame_count(pOpus->pPageData + packetStart, packetSize, &frames) == MDAOPUS_SUCCESS) {
                total += frames;
            }
        }
    }

    return total;
}

static void mdaopus__reset_decoders(mdaopus* pOpus)
{
    mdaopus_uint32 i;
    for (i = 0; i < pOpus->streamCount; i++) {
        mdaopus_stream_reset(&pOpus->pStreams[i]);
    }
    pOpus->pcmCacheCount = 0;
    pOpus->pcmCacheReadPos = 0;
}

/* Decodes the packet in pPacketData into the PCM cache. Handles multistream mapping and the output gain. */
static mdaopus_result mdaopus__decode_packet_to_cache(mdaopus* pOpus)
{
    mdaopus_result result;
    mdaopus_uint32 s;
    mdaopus_uint32 c;
    mdaopus_uint32 i;
    mdaopus_uint32 frameCount = 0;
    const mdaopus_uint8* pData = pOpus->pPacketData;
    mdaopus_int32 len = (mdaopus_int32)pOpus->packetDataSize;

    pOpus->pcmCacheCount = 0;
    pOpus->pcmCacheReadPos = 0;

    if (len == 0) {
        /* An empty packet. Treat as a lost packet of the previous duration. We don't know the duration so just skip it. */
        return MDAOPUS_SUCCESS;
    }

    /* A multistream packet must have at least one byte per stream, plus self-delimiting lengths. */
    if (len < 2 * (mdaopus_int32)pOpus->streamCount - 1) {
        return MDAOPUS_BAD_DATA;
    }

    for (s = 0; s < pOpus->streamCount; s++) {
        mdaopus_stream* pStream = &pOpus->pStreams[s];
        mdaopus_uint32 streamFrameCount = 0;
        mdaopus_int32 bytesConsumed = 0;
        mdaopus_bool32 selfDelimited = (s != (mdaopus_uint32)pOpus->streamCount - 1);

        if (len <= 0) {
            return MDAOPUS_BAD_DATA;
        }

        result = mdaopus_stream_decode_packet_ex(pStream, pData, (size_t)len, selfDelimited, pOpus->pPCMScratch, &streamFrameCount, &bytesConsumed);
        if (result != MDAOPUS_SUCCESS) {
            return result;
        }

        pData += bytesConsumed;
        len -= bytesConsumed;

        if (s == 0) {
            frameCount = streamFrameCount;
        } else if (streamFrameCount != frameCount) {
            return MDAOPUS_BAD_DATA;
        }

        /* Copy to the channels this stream maps to. */
        for (c = 0; c < pOpus->channels; c++) {
            mdaopus_uint8 idx = pOpus->channelMapping[c];
            mdaopus_uint32 srcChannel;
            if (idx == 255) {
                continue;
            }
            if (idx < 2 * pOpus->coupledStreamCount) {
                if ((mdaopus_uint32)(idx / 2) != s) {
                    continue;
                }
                srcChannel = idx & 1;
            } else {
                if ((mdaopus_uint32)(idx - pOpus->coupledStreamCount) != s) {
                    continue;
                }
                srcChannel = 0;
            }
            for (i = 0; i < frameCount; i++) {
                pOpus->pPCMCache[i * pOpus->channels + c] = pOpus->pPCMScratch[i * pStream->channels + srcChannel];
            }
        }
    }

    /* Muted channels. */
    for (c = 0; c < pOpus->channels; c++) {
        if (pOpus->channelMapping[c] == 255) {
            for (i = 0; i < frameCount; i++) {
                pOpus->pPCMCache[i * pOpus->channels + c] = 0;
            }
        }
    }

    /* Output gain. */
    if (pOpus->outputGainQ8 != 0) {
        for (i = 0; i < frameCount * pOpus->channels; i++) {
            pOpus->pPCMCache[i] *= pOpus->outputGain;
        }
    }

    pOpus->pcmCacheCount = frameCount;
    return MDAOPUS_SUCCESS;
}

/*
Reads and decodes the next packet into the cache, applying pre-skip and granule based end trimming. Returns MDAOPUS_AT_END at the end of the stream.
*/
static mdaopus_result mdaopus__decode_next_packet(mdaopus* pOpus)
{
    mdaopus_result result;
    mdaopus_bool32 isLastOnPage;

    for (;;) {
        result = mdaopus__ogg_read_packet(pOpus, &isLastOnPage);
        if (result != MDAOPUS_SUCCESS) {
            return result;
        }

        result = mdaopus__decode_packet_to_cache(pOpus);
        if (result != MDAOPUS_SUCCESS) {
            /* Corrupt packet. Skip it. */
            pOpus->pcmCacheCount = 0;
            continue;
        }

        pOpus->decodedPCMFrameCount += pOpus->pcmCacheCount;

        /* End trimming based on the granule position of the final page. RFC 7845 - Section 4.4 */
        if (isLastOnPage && pOpus->pageHeader.granulePosition >= 0) {
            mdaopus_uint64 granule = (mdaopus_uint64)pOpus->pageHeader.granulePosition;
            mdaopus_uint64 position = (mdaopus_uint64)pOpus->firstGranuleOffset + pOpus->decodedPCMFrameCount;
            if ((pOpus->pageHeader.headerType & MDAOPUS_OGG_HEADER_EOS) != 0 && position > granule) {
                mdaopus_uint64 excess = position - granule;
                if (excess >= pOpus->pcmCacheCount) {
                    pOpus->decodedPCMFrameCount -= pOpus->pcmCacheCount;
                    pOpus->pcmCacheCount = 0;
                } else {
                    pOpus->pcmCacheCount -= (mdaopus_uint32)excess;
                    pOpus->decodedPCMFrameCount -= excess;
                }
            }
        }

        /* Pre-skip. */
        if (pOpus->preSkipRemaining > 0) {
            mdaopus_uint32 skip = (mdaopus_uint32)MDAOPUS_MIN(pOpus->preSkipRemaining, pOpus->pcmCacheCount);
            pOpus->pcmCacheReadPos += skip;
            pOpus->preSkipRemaining -= skip;
        }

        if (pOpus->pcmCacheReadPos < pOpus->pcmCacheCount) {
            return MDAOPUS_SUCCESS;
        }

        /* Everything in this packet was skipped. Move on to the next. */
    }
}


/***********************************
Initialization
************************************/
static mdaopus_result mdaopus__parse_opus_head(mdaopus* pOpus, const mdaopus_uint8* pData, size_t dataSize)
{
    mdaopus_uint8 version;
    mdaopus_uint32 i;

    if (dataSize < 19 || memcmp(pData, "OpusHead", 8) != 0) {
        return MDAOPUS_INVALID_FILE;
    }

    version = pData[8];
    if ((version >> 4) != 0) {   /* Only major version 0 is understood. */
        return MDAOPUS_INVALID_FILE;
    }

    pOpus->channels        = pData[9];
    pOpus->preSkip         = mdaopus__read_le16(pData + 10);
    pOpus->inputSampleRate = mdaopus__read_le32(pData + 12);
    pOpus->outputGainQ8    = (mdaopus_int16)mdaopus__read_le16(pData + 16);
    pOpus->mappingFamily   = pData[18];
    pOpus->sampleRate      = MDAOPUS_SAMPLE_RATE;

    if (pOpus->channels == 0) {
        return MDAOPUS_INVALID_FILE;
    }

    if (pOpus->mappingFamily == 0) {
        if (pOpus->channels > 2) {
            return MDAOPUS_INVALID_FILE;
        }
        pOpus->streamCount        = 1;
        pOpus->coupledStreamCount = (mdaopus_uint8)(pOpus->channels - 1);
        pOpus->channelMapping[0]  = 0;
        pOpus->channelMapping[1]  = 1;
    } else {
        if (dataSize < 21u + pOpus->channels) {
            return MDAOPUS_INVALID_FILE;
        }
        pOpus->streamCount        = pData[19];
        pOpus->coupledStreamCount = pData[20];
        if (pOpus->streamCount == 0 || pOpus->coupledStreamCount > pOpus->streamCount || (mdaopus_uint32)pOpus->streamCount + pOpus->coupledStreamCount > 255) {
            return MDAOPUS_INVALID_FILE;
        }
        for (i = 0; i < pOpus->channels; i++) {
            pOpus->channelMapping[i] = pData[21 + i];
            if (pOpus->channelMapping[i] != 255 && pOpus->channelMapping[i] >= (mdaopus_uint32)pOpus->streamCount + pOpus->coupledStreamCount) {
                return MDAOPUS_INVALID_FILE;
            }
        }
    }

    pOpus->outputGain = (float)pow(10.0, pOpus->outputGainQ8 / (20.0 * 256.0));

    return MDAOPUS_SUCCESS;
}

static mdaopus_result mdaopus_init_internal(mdaopus* pOpus, mdaopus_read_proc onRead, mdaopus_seek_proc onSeek, void* pUserData, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    mdaopus_result result;
    mdaopus_bool32 isLastOnPage;
    mdaopus_uint32 i;

    MDAOPUS_ASSERT(pOpus != NULL);

    /* Must always have an onRead callback. */
    if (onRead == NULL) {
        return MDAOPUS_INVALID_ARGS;
    }

    pOpus->onRead              = onRead;
    pOpus->onSeek              = onSeek;
    pOpus->pUserData           = pUserData;
    pOpus->allocationCallbacks = mdaopus__copy_allocation_callbacks_or_defaults(pAllocationCallbacks);
    pOpus->isSeekable          = onSeek != NULL;

    /* Basic validation for allocation callbacks. free() and at least one of malloc() or realloc() must be set. */
    if (pOpus->allocationCallbacks.onFree == NULL || (pOpus->allocationCallbacks.onMalloc == NULL && pOpus->allocationCallbacks.onRealloc == NULL)) {
        return MDAOPUS_INVALID_ARGS;
    }

    mdaopus__ogg_crc_init(pOpus->crcTable);

    pOpus->pPageData = (mdaopus_uint8*)mdaopus__malloc_from_callbacks(255 * 255, &pOpus->allocationCallbacks);
    if (pOpus->pPageData == NULL) {
        return MDAOPUS_OUT_OF_MEMORY;
    }

    /* Find the OpusHead. It must be the first packet of a BOS page. Other logical streams may come first in a multiplexed file. */
    pOpus->hasSerialNumber = MDAOPUS_FALSE;
    for (;;) {
        result = mdaopus__ogg_read_page(pOpus, 0);
        if (result != MDAOPUS_SUCCESS) {
            mdaopus_uninit(pOpus);
            return MDAOPUS_INVALID_FILE;
        }
        if ((pOpus->pageHeader.headerType & MDAOPUS_OGG_HEADER_BOS) == 0) {
            /* Not a BOS page. All BOS pages come first in an Ogg stream, so if we get here without finding an OpusHead this isn't an Opus file. */
            mdaopus_uninit(pOpus);
            return MDAOPUS_INVALID_FILE;
        }
        if (pOpus->pageDataSize >= 8 && memcmp(pOpus->pPageData, "OpusHead", 8) == 0) {
            pOpus->serialNumber = pOpus->pageHeader.serialNumber;
            pOpus->hasSerialNumber = MDAOPUS_TRUE;
            break;
        }
    }

    /* The OpusHead packet should be the only packet on its page. */
    result = mdaopus__ogg_read_packet(pOpus, &isLastOnPage);
    if (result != MDAOPUS_SUCCESS) {
        mdaopus_uninit(pOpus);
        return MDAOPUS_INVALID_FILE;
    }
    result = mdaopus__parse_opus_head(pOpus, pOpus->pPacketData, pOpus->packetDataSize);
    if (result != MDAOPUS_SUCCESS) {
        mdaopus_uninit(pOpus);
        return result;
    }

    /* OpusTags. We don't do anything with it, but it must be skipped. */
    result = mdaopus__ogg_read_packet(pOpus, &isLastOnPage);
    if (result != MDAOPUS_SUCCESS) {
        mdaopus_uninit(pOpus);
        return MDAOPUS_INVALID_FILE;
    }
    if (pOpus->packetDataSize < 8 || memcmp(pOpus->pPacketData, "OpusTags", 8) != 0) {
        mdaopus_uninit(pOpus);
        return MDAOPUS_INVALID_FILE;
    }

    /* Audio data starts on the next page. */
    pOpus->firstAudioPageByteOffset = pOpus->nextPageByteOffset;
    pOpus->firstGranuleOffset = 0;

    /* Allocate decoders. */
    pOpus->pStreams = (mdaopus_stream*)mdaopus__malloc_from_callbacks(sizeof(mdaopus_stream) * pOpus->streamCount, &pOpus->allocationCallbacks);
    if (pOpus->pStreams == NULL) {
        mdaopus_uninit(pOpus);
        return MDAOPUS_OUT_OF_MEMORY;
    }
    for (i = 0; i < pOpus->streamCount; i++) {
        mdaopus_stream_init(&pOpus->pStreams[i], (i < pOpus->coupledStreamCount) ? 2 : 1);
    }

    pOpus->pPCMCache = (float*)mdaopus__malloc_from_callbacks(sizeof(float) * MDAOPUS_MAX_PCM_FRAMES_PER_PACKET * pOpus->channels, &pOpus->allocationCallbacks);
    pOpus->pPCMScratch = (float*)mdaopus__malloc_from_callbacks(sizeof(float) * MDAOPUS_MAX_PCM_FRAMES_PER_PACKET * 2, &pOpus->allocationCallbacks);
    if (pOpus->pPCMCache == NULL || pOpus->pPCMScratch == NULL) {
        mdaopus_uninit(pOpus);
        return MDAOPUS_OUT_OF_MEMORY;
    }

    pOpus->preSkipRemaining     = pOpus->preSkip;
    pOpus->decodedPCMFrameCount = 0;
    pOpus->currentPCMFrame      = 0;
    pOpus->totalPCMFrameCount   = 0;
    pOpus->atEnd                = MDAOPUS_FALSE;

    /* The total frame count requires scanning to the end. Only do it when seeking is available. */
    if (pOpus->isSeekable) {
        pOpus->totalPCMFrameCount = mdaopus_get_pcm_frame_count(pOpus);
    }

    return MDAOPUS_SUCCESS;
}

MDAOPUS_API mdaopus_result mdaopus_init(mdaopus* pOpus, mdaopus_read_proc onRead, mdaopus_seek_proc onSeek, void* pUserData, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    if (pOpus == NULL) {
        return MDAOPUS_INVALID_ARGS;
    }

    MDAOPUS_ZERO_OBJECT(pOpus);

    return mdaopus_init_internal(pOpus, onRead, onSeek, pUserData, pAllocationCallbacks);
}

MDAOPUS_API void mdaopus_uninit(mdaopus* pOpus)
{
    if (pOpus == NULL) {
        return;
    }

    mdaopus__free_from_callbacks(pOpus->pStreams,    &pOpus->allocationCallbacks);
    mdaopus__free_from_callbacks(pOpus->pPageData,   &pOpus->allocationCallbacks);
    mdaopus__free_from_callbacks(pOpus->pPacketData, &pOpus->allocationCallbacks);
    mdaopus__free_from_callbacks(pOpus->pPCMCache,   &pOpus->allocationCallbacks);
    mdaopus__free_from_callbacks(pOpus->pPCMScratch, &pOpus->allocationCallbacks);
    pOpus->pStreams    = NULL;
    pOpus->pPageData   = NULL;
    pOpus->pPacketData = NULL;
    pOpus->pPCMCache   = NULL;
    pOpus->pPCMScratch = NULL;

#ifndef MDA_OPUS_NO_STDIO
    /* Since mda_opus manages the stdio FILE object make sure it's closed on uninitialization. */
    if (pOpus->pFile != NULL) {
        fclose((FILE*)pOpus->pFile);
        pOpus->pFile = NULL;
    }
#endif
}


/***********************************
Reading
************************************/
/* Reads frames from the cache, decoding more packets as required. `pBufferOut` may be NULL to skip. */
static mdaopus_uint64 mdaopus__read_pcm_frames(mdaopus* pOpus, mdaopus_uint64 framesToRead, float* pBufferOutF32, mdaopus_int16* pBufferOutS16)
{
    mdaopus_uint64 totalFramesRead = 0;

    if (pOpus == NULL || pOpus->pStreams == NULL) {
        return 0;
    }

    while (totalFramesRead < framesToRead) {
        mdaopus_uint32 framesAvailable;
        mdaopus_uint32 framesToCopy;
        mdaopus_uint32 i;
        const float* pSrc;

        if (pOpus->pcmCacheReadPos >= pOpus->pcmCacheCount) {
            mdaopus_result result;
            if (pOpus->atEnd) {
                break;
            }
            result = mdaopus__decode_next_packet(pOpus);
            if (result != MDAOPUS_SUCCESS) {
                pOpus->atEnd = MDAOPUS_TRUE;
                break;
            }
        }

        framesAvailable = pOpus->pcmCacheCount - pOpus->pcmCacheReadPos;
        framesToCopy = (mdaopus_uint32)MDAOPUS_MIN(framesAvailable, framesToRead - totalFramesRead);
        pSrc = pOpus->pPCMCache + pOpus->pcmCacheReadPos * pOpus->channels;

        if (pBufferOutF32 != NULL) {
            MDAOPUS_COPY_MEMORY(pBufferOutF32 + totalFramesRead * pOpus->channels, pSrc, framesToCopy * pOpus->channels * sizeof(float));
        } else if (pBufferOutS16 != NULL) {
            mdaopus_int16* pDst = pBufferOutS16 + totalFramesRead * pOpus->channels;
            for (i = 0; i < framesToCopy * pOpus->channels; i++) {
                pDst[i] = mdaopus_f32_to_s16(pSrc[i]);
            }
        }

        pOpus->pcmCacheReadPos += framesToCopy;
        pOpus->currentPCMFrame += framesToCopy;
        totalFramesRead += framesToCopy;
    }

    return totalFramesRead;
}

MDAOPUS_API mdaopus_uint64 mdaopus_read_pcm_frames_f32(mdaopus* pOpus, mdaopus_uint64 framesToRead, float* pBufferOut)
{
    return mdaopus__read_pcm_frames(pOpus, framesToRead, pBufferOut, NULL);
}

MDAOPUS_API mdaopus_uint64 mdaopus_read_pcm_frames_s16(mdaopus* pOpus, mdaopus_uint64 framesToRead, mdaopus_int16* pBufferOut)
{
    return mdaopus__read_pcm_frames(pOpus, framesToRead, NULL, pBufferOut);
}


/***********************************
Seeking and Total Frame Count
************************************/
/* Determines the size of the stream in bytes. Requires seeking. */
static mdaopus_uint64 mdaopus__get_stream_size(mdaopus* pOpus)
{
    mdaopus_uint64 size;
    mdaopus_uint8 buffer[4096];

    if (pOpus->streamSize != 0) {
        return pOpus->streamSize;
    }
    if (!pOpus->isSeekable) {
        return 0;
    }

#ifndef MDA_OPUS_NO_STDIO
    if (pOpus->pFile != NULL) {
        FILE* pFile = (FILE*)pOpus->pFile;
    #if defined(_MSC_VER) && _MSC_VER >= 1400
        __int64 cur = _ftelli64(pFile);
        __int64 end;
        _fseeki64(pFile, 0, SEEK_END);
        end = _ftelli64(pFile);
        _fseeki64(pFile, cur, SEEK_SET);
        if (end > 0) {
            pOpus->streamSize = (mdaopus_uint64)end;
            return pOpus->streamSize;
        }
    #else
        long cur = ftell(pFile);
        long end;
        fseek(pFile, 0, SEEK_END);
        end = ftell(pFile);
        fseek(pFile, cur, SEEK_SET);
        if (end > 0) {
            pOpus->streamSize = (mdaopus_uint64)end;
            return pOpus->streamSize;
        }
    #endif
    }
#endif

    if (pOpus->memory.pData != NULL) {
        pOpus->streamSize = pOpus->memory.dataSize;
        return pOpus->streamSize;
    }

    /* Generic callbacks: read to the end counting bytes, then restore the position. */
    if (!mdaopus__seek_to(pOpus, pOpus->nextPageByteOffset)) {
        return 0;
    }
    size = pOpus->nextPageByteOffset;
    for (;;) {
        size_t bytesRead = pOpus->onRead(pOpus->pUserData, buffer, sizeof(buffer));
        size += bytesRead;
        if (bytesRead < sizeof(buffer)) {
            break;
        }
    }
    mdaopus__seek_to(pOpus, pOpus->nextPageByteOffset);

    pOpus->streamSize = size;
    return size;
}

/* Positions the stream at `byteOffset` and prepares to read pages from there. The current page is discarded. */
static mdaopus_bool32 mdaopus__seek_to_byte_offset(mdaopus* pOpus, mdaopus_uint64 byteOffset)
{
    if (!mdaopus__seek_to(pOpus, byteOffset)) {
        return MDAOPUS_FALSE;
    }
    pOpus->nextPageByteOffset = byteOffset;
    pOpus->hasPage = MDAOPUS_FALSE;
    pOpus->pageSegmentIndex = 0;
    pOpus->pageDataReadPos = 0;
    pOpus->packetDataSize = 0;
    pOpus->packetIsContinued = MDAOPUS_FALSE;
    return MDAOPUS_TRUE;
}

/* Finds the last page of the Opus stream with a valid granule position. Returns the granule position or -1. */
static mdaopus_int64 mdaopus__find_last_granule(mdaopus* pOpus)
{
    mdaopus_uint64 streamSize = mdaopus__get_stream_size(pOpus);
    mdaopus_uint64 window = 65536 * 2;
    mdaopus_int64 lastGranule = -1;
    mdaopus_uint64 savedOffset = pOpus->nextPageByteOffset;

    if (streamSize == 0) {
        return -1;
    }

    for (;;) {
        mdaopus_uint64 start = (streamSize > window) ? streamSize - window : 0;
        if (start < pOpus->firstAudioPageByteOffset) {
            start = pOpus->firstAudioPageByteOffset;
        }

        if (!mdaopus__seek_to_byte_offset(pOpus, start)) {
            break;
        }

        for (;;) {
            mdaopus_result result = mdaopus__ogg_read_stream_page(pOpus, 0);
            if (result != MDAOPUS_SUCCESS) {
                break;
            }
            if (pOpus->pageHeader.granulePosition >= 0) {
                lastGranule = pOpus->pageHeader.granulePosition;
            }
        }

        if (lastGranule >= 0 || start == pOpus->firstAudioPageByteOffset) {
            break;
        }

        window *= 4;
    }

    /* Restore the previous position. */
    mdaopus__seek_to_byte_offset(pOpus, savedOffset);

    return lastGranule;
}

MDAOPUS_API mdaopus_uint64 mdaopus_get_pcm_frame_count(mdaopus* pOpus)
{
    mdaopus_int64 lastGranule;
    mdaopus_uint64 savedCurrentPCMFrame;
    mdaopus_uint64 savedDecoded;
    mdaopus_uint32 savedCacheCount;
    mdaopus_uint32 savedCacheReadPos;
    mdaopus_uint64 savedPreSkip;
    mdaopus_ogg_page_header savedHeader;
    mdaopus_bool32 savedHasPage;
    mdaopus_uint32 savedPageDataSize;
    mdaopus_uint32 savedPageDataReadPos;
    mdaopus_uint32 savedPageSegmentIndex;
    mdaopus_uint64 savedNextPageByteOffset;
    mdaopus_uint64 savedPageStartByteOffset;
    mdaopus_uint8* pSavedPageData;

    if (pOpus == NULL) {
        return 0;
    }
    if (pOpus->totalPCMFrameCount != 0) {
        return pOpus->totalPCMFrameCount;
    }
    if (!pOpus->isSeekable) {
        return 0;
    }

    /* Scanning the end of the file disturbs the page reader state, so save and restore it. The page body also needs to survive. */
    savedCurrentPCMFrame     = pOpus->currentPCMFrame;
    savedDecoded             = pOpus->decodedPCMFrameCount;
    savedCacheCount          = pOpus->pcmCacheCount;
    savedCacheReadPos        = pOpus->pcmCacheReadPos;
    savedPreSkip             = pOpus->preSkipRemaining;
    savedHeader              = pOpus->pageHeader;
    savedHasPage             = pOpus->hasPage;
    savedPageDataSize        = pOpus->pageDataSize;
    savedPageDataReadPos     = pOpus->pageDataReadPos;
    savedPageSegmentIndex    = pOpus->pageSegmentIndex;
    savedNextPageByteOffset  = pOpus->nextPageByteOffset;
    savedPageStartByteOffset = pOpus->pageStartByteOffset;
    pSavedPageData = (mdaopus_uint8*)mdaopus__malloc_from_callbacks(255 * 255, &pOpus->allocationCallbacks);
    if (pSavedPageData != NULL) {
        MDAOPUS_COPY_MEMORY(pSavedPageData, pOpus->pPageData, 255 * 255);
    }

    /* A packet split across pages would be lost by the scan, so a pending partial packet also needs saving. We simply disallow this case by requiring the caller not be mid-packet, which mdaopus__ogg_read_packet guarantees between packets. */
    lastGranule = mdaopus__find_last_granule(pOpus);

    /* Restore. */
    pOpus->currentPCMFrame      = savedCurrentPCMFrame;
    pOpus->decodedPCMFrameCount = savedDecoded;
    pOpus->pcmCacheCount        = savedCacheCount;
    pOpus->pcmCacheReadPos      = savedCacheReadPos;
    pOpus->preSkipRemaining     = savedPreSkip;
    pOpus->pageHeader           = savedHeader;
    pOpus->hasPage              = savedHasPage;
    pOpus->pageDataSize         = savedPageDataSize;
    pOpus->pageDataReadPos      = savedPageDataReadPos;
    pOpus->pageSegmentIndex     = savedPageSegmentIndex;
    pOpus->pageStartByteOffset  = savedPageStartByteOffset;
    pOpus->nextPageByteOffset   = savedNextPageByteOffset;
    pOpus->packetDataSize       = 0;
    pOpus->packetIsContinued    = MDAOPUS_FALSE;
    if (pSavedPageData != NULL) {
        MDAOPUS_COPY_MEMORY(pOpus->pPageData, pSavedPageData, 255 * 255);
        mdaopus__free_from_callbacks(pSavedPageData, &pOpus->allocationCallbacks);
    }
    mdaopus__seek_to(pOpus, savedNextPageByteOffset);

    if (lastGranule < 0) {
        return 0;
    }

    {
        mdaopus_uint64 total = (mdaopus_uint64)lastGranule;
        mdaopus_uint64 skip = (mdaopus_uint64)pOpus->firstGranuleOffset + pOpus->preSkip;
        if (total <= skip) {
            return 0;
        }
        pOpus->totalPCMFrameCount = total - skip;
    }

    return pOpus->totalPCMFrameCount;
}

/* Restarts decoding from the very beginning of the audio data. */
static mdaopus_bool32 mdaopus__seek_to_start(mdaopus* pOpus)
{
    if (!mdaopus__seek_to_byte_offset(pOpus, pOpus->firstAudioPageByteOffset)) {
        return MDAOPUS_FALSE;
    }
    mdaopus__reset_decoders(pOpus);
    pOpus->preSkipRemaining     = pOpus->preSkip;
    pOpus->decodedPCMFrameCount = 0;
    pOpus->currentPCMFrame      = 0;
    pOpus->atEnd                = MDAOPUS_FALSE;
    return MDAOPUS_TRUE;
}

MDAOPUS_API mdaopus_bool32 mdaopus_seek_to_pcm_frame(mdaopus* pOpus, mdaopus_uint64 pcmFrameIndex)
{
    mdaopus_uint64 targetGranule;      /* Target position in the granule domain (includes pre-skip). */
    mdaopus_uint64 searchGranule;
    mdaopus_uint64 streamSize;
    mdaopus_uint64 lo, hi;
    mdaopus_uint64 bestOffset;
    mdaopus_bool32 haveBest = MDAOPUS_FALSE;
    int iterations;

    if (pOpus == NULL || pOpus->pStreams == NULL) {
        return MDAOPUS_FALSE;
    }

    if (pcmFrameIndex == pOpus->currentPCMFrame) {
        return MDAOPUS_TRUE;
    }

    /* Forward seeking within the current cache is trivial. */
    if (pcmFrameIndex > pOpus->currentPCMFrame && pcmFrameIndex - pOpus->currentPCMFrame <= (pOpus->pcmCacheCount - pOpus->pcmCacheReadPos)) {
        mdaopus_uint32 delta = (mdaopus_uint32)(pcmFrameIndex - pOpus->currentPCMFrame);
        pOpus->pcmCacheReadPos += delta;
        pOpus->currentPCMFrame += delta;
        return MDAOPUS_TRUE;
    }

    if (!pOpus->isSeekable) {
        /* Can only seek forward by decoding. */
        if (pcmFrameIndex < pOpus->currentPCMFrame) {
            return MDAOPUS_FALSE;
        }
        return mdaopus__read_pcm_frames(pOpus, pcmFrameIndex - pOpus->currentPCMFrame, NULL, NULL) == pcmFrameIndex - pOpus->currentPCMFrame;
    }

    if (pOpus->totalPCMFrameCount != 0 && pcmFrameIndex > pOpus->totalPCMFrameCount) {
        return MDAOPUS_FALSE;
    }

    targetGranule = pcmFrameIndex + pOpus->preSkip + (mdaopus_uint64)pOpus->firstGranuleOffset;
    searchGranule = (targetGranule > MDAOPUS_OGG_PREROLL) ? targetGranule - MDAOPUS_OGG_PREROLL : 0;

    streamSize = mdaopus__get_stream_size(pOpus);
    if (streamSize == 0) {
        return MDAOPUS_FALSE;
    }

    /* Bisect the file for the last page whose granule position is <= searchGranule. */
    lo = pOpus->firstAudioPageByteOffset;
    hi = streamSize;
    bestOffset = pOpus->firstAudioPageByteOffset;
    for (iterations = 0; iterations < 64 && hi > lo; iterations++) {
        mdaopus_uint64 mid = lo + (hi - lo) / 2;
        mdaopus_result result;

        if (!mdaopus__seek_to_byte_offset(pOpus, mid)) {
            return MDAOPUS_FALSE;
        }

        /* Find the first page of our stream at or after mid, but before hi. */
        result = mdaopus__ogg_read_stream_page(pOpus, hi);
        if (result != MDAOPUS_SUCCESS) {
            /* No page between mid and hi. Everything in [mid, hi) is uninteresting. */
            hi = mid;
            continue;
        }

        if (pOpus->pageHeader.granulePosition >= 0 && (mdaopus_uint64)pOpus->pageHeader.granulePosition > searchGranule) {
            hi = pOpus->pageStartByteOffset;
        } else {
            bestOffset = pOpus->pageStartByteOffset;
            haveBest = MDAOPUS_TRUE;
            lo = pOpus->nextPageByteOffset;
        }

        if (hi - lo < 1) {
            break;
        }
    }

    if (!haveBest) {
        /* The target is within the pre-roll of the start. Restart from the beginning. */
        if (!mdaopus__seek_to_start(pOpus)) {
            return MDAOPUS_FALSE;
        }
    } else {
        mdaopus_result result;
        mdaopus_uint32 framesOnPage;
        mdaopus_int64 pageGranule;

        /* Read the page we're starting from. The complete packets on this page end at its granule position. */
        if (!mdaopus__seek_to_byte_offset(pOpus, bestOffset)) {
            return MDAOPUS_FALSE;
        }
        result = mdaopus__ogg_read_stream_page(pOpus, 0);
        if (result != MDAOPUS_SUCCESS) {
            return MDAOPUS_FALSE;
        }
        pageGranule = pOpus->pageHeader.granulePosition;
        if (pageGranule < 0) {
            /* No packet completes on this page which makes it useless as a starting point. Fall back to the start. */
            if (!mdaopus__seek_to_start(pOpus)) {
                return MDAOPUS_FALSE;
            }
        } else {
            framesOnPage = mdaopus__count_pcm_frames_on_page(pOpus);
            mdaopus__reset_decoders(pOpus);
            pOpus->atEnd = MDAOPUS_FALSE;
            pOpus->preSkipRemaining = 0;

            /* The first complete packet on this page starts at (granule - framesOnPage). */
            if ((mdaopus_uint64)pageGranule >= (mdaopus_uint64)framesOnPage + (mdaopus_uint64)pOpus->firstGranuleOffset) {
                pOpus->decodedPCMFrameCount = (mdaopus_uint64)pageGranule - framesOnPage - (mdaopus_uint64)pOpus->firstGranuleOffset;
            } else {
                pOpus->decodedPCMFrameCount = 0;
            }

            if (pOpus->decodedPCMFrameCount <= pOpus->preSkip) {
                /* We're still inside the pre-skip region. Easier to restart. */
                if (!mdaopus__seek_to_start(pOpus)) {
                    return MDAOPUS_FALSE;
                }
            } else {
                pOpus->currentPCMFrame = pOpus->decodedPCMFrameCount - pOpus->preSkip;
            }
        }
    }

    /* Now decode forward until we reach the target. The pre-roll decoded along the way warms up the decoder state. */
    if (pcmFrameIndex > pOpus->currentPCMFrame) {
        mdaopus_uint64 framesToSkip = pcmFrameIndex - pOpus->currentPCMFrame;
        if (mdaopus__read_pcm_frames(pOpus, framesToSkip, NULL, NULL) != framesToSkip) {
            return MDAOPUS_FALSE;
        }
    }

    return pOpus->currentPCMFrame == pcmFrameIndex;
}
#ifndef MDA_OPUS_NO_STDIO
#include <errno.h>
static mdaopus_result mdaopus_result_from_errno(int e)
{
    switch (e)
    {
        case 0: return MDAOPUS_SUCCESS;
    #ifdef EPERM
        case EPERM: return MDAOPUS_INVALID_OPERATION;
    #endif
    #ifdef ENOENT
        case ENOENT: return MDAOPUS_DOES_NOT_EXIST;
    #endif
    #ifdef ESRCH
        case ESRCH: return MDAOPUS_DOES_NOT_EXIST;
    #endif
    #ifdef EINTR
        case EINTR: return MDAOPUS_INTERRUPT;
    #endif
    #ifdef EIO
        case EIO: return MDAOPUS_IO_ERROR;
    #endif
    #ifdef ENXIO
        case ENXIO: return MDAOPUS_DOES_NOT_EXIST;
    #endif
    #ifdef E2BIG
        case E2BIG: return MDAOPUS_INVALID_ARGS;
    #endif
    #ifdef ENOEXEC
        case ENOEXEC: return MDAOPUS_INVALID_FILE;
    #endif
    #ifdef EBADF
        case EBADF: return MDAOPUS_INVALID_FILE;
    #endif
    #ifdef ECHILD
        case ECHILD: return MDAOPUS_ERROR;
    #endif
    #ifdef EAGAIN
        case EAGAIN: return MDAOPUS_UNAVAILABLE;
    #endif
    #ifdef ENOMEM
        case ENOMEM: return MDAOPUS_OUT_OF_MEMORY;
    #endif
    #ifdef EACCES
        case EACCES: return MDAOPUS_ACCESS_DENIED;
    #endif
    #ifdef EFAULT
        case EFAULT: return MDAOPUS_BAD_ADDRESS;
    #endif
    #ifdef ENOTBLK
        case ENOTBLK: return MDAOPUS_ERROR;
    #endif
    #ifdef EBUSY
        case EBUSY: return MDAOPUS_BUSY;
    #endif
    #ifdef EEXIST
        case EEXIST: return MDAOPUS_ALREADY_EXISTS;
    #endif
    #ifdef EXDEV
        case EXDEV: return MDAOPUS_ERROR;
    #endif
    #ifdef ENODEV
        case ENODEV: return MDAOPUS_DOES_NOT_EXIST;
    #endif
    #ifdef ENOTDIR
        case ENOTDIR: return MDAOPUS_NOT_DIRECTORY;
    #endif
    #ifdef EISDIR
        case EISDIR: return MDAOPUS_IS_DIRECTORY;
    #endif
    #ifdef EINVAL
        case EINVAL: return MDAOPUS_INVALID_ARGS;
    #endif
    #ifdef ENFILE
        case ENFILE: return MDAOPUS_TOO_MANY_OPEN_FILES;
    #endif
    #ifdef EMFILE
        case EMFILE: return MDAOPUS_TOO_MANY_OPEN_FILES;
    #endif
    #ifdef ENOTTY
        case ENOTTY: return MDAOPUS_INVALID_OPERATION;
    #endif
    #ifdef ETXTBSY
        case ETXTBSY: return MDAOPUS_BUSY;
    #endif
    #ifdef EFBIG
        case EFBIG: return MDAOPUS_TOO_BIG;
    #endif
    #ifdef ENOSPC
        case ENOSPC: return MDAOPUS_NO_SPACE;
    #endif
    #ifdef ESPIPE
        case ESPIPE: return MDAOPUS_BAD_SEEK;
    #endif
    #ifdef EROFS
        case EROFS: return MDAOPUS_ACCESS_DENIED;
    #endif
    #ifdef EMLINK
        case EMLINK: return MDAOPUS_TOO_MANY_LINKS;
    #endif
    #ifdef EPIPE
        case EPIPE: return MDAOPUS_BAD_PIPE;
    #endif
    #ifdef EDOM
        case EDOM: return MDAOPUS_OUT_OF_RANGE;
    #endif
    #ifdef ERANGE
        case ERANGE: return MDAOPUS_OUT_OF_RANGE;
    #endif
    #ifdef EDEADLK
        case EDEADLK: return MDAOPUS_DEADLOCK;
    #endif
    #ifdef ENAMETOOLONG
        case ENAMETOOLONG: return MDAOPUS_PATH_TOO_LONG;
    #endif
    #ifdef ENOLCK
        case ENOLCK: return MDAOPUS_ERROR;
    #endif
    #ifdef ENOSYS
        case ENOSYS: return MDAOPUS_NOT_IMPLEMENTED;
    #endif
    #ifdef ENOTEMPTY
        case ENOTEMPTY: return MDAOPUS_DIRECTORY_NOT_EMPTY;
    #endif
    #ifdef ELOOP
        case ELOOP: return MDAOPUS_TOO_MANY_LINKS;
    #endif
    #ifdef ENOMSG
        case ENOMSG: return MDAOPUS_NO_MESSAGE;
    #endif
    #ifdef EIDRM
        case EIDRM: return MDAOPUS_ERROR;
    #endif
    #ifdef ECHRNG
        case ECHRNG: return MDAOPUS_ERROR;
    #endif
    #ifdef EL2NSYNC
        case EL2NSYNC: return MDAOPUS_ERROR;
    #endif
    #ifdef EL3HLT
        case EL3HLT: return MDAOPUS_ERROR;
    #endif
    #ifdef EL3RST
        case EL3RST: return MDAOPUS_ERROR;
    #endif
    #ifdef ELNRNG
        case ELNRNG: return MDAOPUS_OUT_OF_RANGE;
    #endif
    #ifdef EUNATCH
        case EUNATCH: return MDAOPUS_ERROR;
    #endif
    #ifdef ENOCSI
        case ENOCSI: return MDAOPUS_ERROR;
    #endif
    #ifdef EL2HLT
        case EL2HLT: return MDAOPUS_ERROR;
    #endif
    #ifdef EBADE
        case EBADE: return MDAOPUS_ERROR;
    #endif
    #ifdef EBADR
        case EBADR: return MDAOPUS_ERROR;
    #endif
    #ifdef EXFULL
        case EXFULL: return MDAOPUS_ERROR;
    #endif
    #ifdef ENOANO
        case ENOANO: return MDAOPUS_ERROR;
    #endif
    #ifdef EBADRQC
        case EBADRQC: return MDAOPUS_ERROR;
    #endif
    #ifdef EBADSLT
        case EBADSLT: return MDAOPUS_ERROR;
    #endif
    #ifdef EBFONT
        case EBFONT: return MDAOPUS_INVALID_FILE;
    #endif
    #ifdef ENOSTR
        case ENOSTR: return MDAOPUS_ERROR;
    #endif
    #ifdef ENODATA
        case ENODATA: return MDAOPUS_NO_DATA_AVAILABLE;
    #endif
    #ifdef ETIME
        case ETIME: return MDAOPUS_TIMEOUT;
    #endif
    #ifdef ENOSR
        case ENOSR: return MDAOPUS_NO_DATA_AVAILABLE;
    #endif
    #ifdef ENONET
        case ENONET: return MDAOPUS_NO_NETWORK;
    #endif
    #ifdef ENOPKG
        case ENOPKG: return MDAOPUS_ERROR;
    #endif
    #ifdef EREMOTE
        case EREMOTE: return MDAOPUS_ERROR;
    #endif
    #ifdef ENOLINK
        case ENOLINK: return MDAOPUS_ERROR;
    #endif
    #ifdef EADV
        case EADV: return MDAOPUS_ERROR;
    #endif
    #ifdef ESRMNT
        case ESRMNT: return MDAOPUS_ERROR;
    #endif
    #ifdef ECOMM
        case ECOMM: return MDAOPUS_ERROR;
    #endif
    #ifdef EPROTO
        case EPROTO: return MDAOPUS_ERROR;
    #endif
    #ifdef EMULTIHOP
        case EMULTIHOP: return MDAOPUS_ERROR;
    #endif
    #ifdef EDOTDOT
        case EDOTDOT: return MDAOPUS_ERROR;
    #endif
    #ifdef EBADMSG
        case EBADMSG: return MDAOPUS_BAD_MESSAGE;
    #endif
    #ifdef EOVERFLOW
        case EOVERFLOW: return MDAOPUS_TOO_BIG;
    #endif
    #ifdef ENOTUNIQ
        case ENOTUNIQ: return MDAOPUS_NOT_UNIQUE;
    #endif
    #ifdef EBADFD
        case EBADFD: return MDAOPUS_ERROR;
    #endif
    #ifdef EREMCHG
        case EREMCHG: return MDAOPUS_ERROR;
    #endif
    #ifdef ELIBACC
        case ELIBACC: return MDAOPUS_ACCESS_DENIED;
    #endif
    #ifdef ELIBBAD
        case ELIBBAD: return MDAOPUS_INVALID_FILE;
    #endif
    #ifdef ELIBSCN
        case ELIBSCN: return MDAOPUS_INVALID_FILE;
    #endif
    #ifdef ELIBMAX
        case ELIBMAX: return MDAOPUS_ERROR;
    #endif
    #ifdef ELIBEXEC
        case ELIBEXEC: return MDAOPUS_ERROR;
    #endif
    #ifdef EILSEQ
        case EILSEQ: return MDAOPUS_INVALID_DATA;
    #endif
    #ifdef ERESTART
        case ERESTART: return MDAOPUS_ERROR;
    #endif
    #ifdef ESTRPIPE
        case ESTRPIPE: return MDAOPUS_ERROR;
    #endif
    #ifdef EUSERS
        case EUSERS: return MDAOPUS_ERROR;
    #endif
    #ifdef ENOTSOCK
        case ENOTSOCK: return MDAOPUS_NOT_SOCKET;
    #endif
    #ifdef EDESTADDRREQ
        case EDESTADDRREQ: return MDAOPUS_NO_ADDRESS;
    #endif
    #ifdef EMSGSIZE
        case EMSGSIZE: return MDAOPUS_TOO_BIG;
    #endif
    #ifdef EPROTOTYPE
        case EPROTOTYPE: return MDAOPUS_BAD_PROTOCOL;
    #endif
    #ifdef ENOPROTOOPT
        case ENOPROTOOPT: return MDAOPUS_PROTOCOL_UNAVAILABLE;
    #endif
    #ifdef EPROTONOSUPPORT
        case EPROTONOSUPPORT: return MDAOPUS_PROTOCOL_NOT_SUPPORTED;
    #endif
    #ifdef ESOCKTNOSUPPORT
        case ESOCKTNOSUPPORT: return MDAOPUS_SOCKET_NOT_SUPPORTED;
    #endif
    #ifdef EOPNOTSUPP
        case EOPNOTSUPP: return MDAOPUS_INVALID_OPERATION;
    #endif
    #ifdef EPFNOSUPPORT
        case EPFNOSUPPORT: return MDAOPUS_PROTOCOL_FAMILY_NOT_SUPPORTED;
    #endif
    #ifdef EAFNOSUPPORT
        case EAFNOSUPPORT: return MDAOPUS_ADDRESS_FAMILY_NOT_SUPPORTED;
    #endif
    #ifdef EADDRINUSE
        case EADDRINUSE: return MDAOPUS_ALREADY_IN_USE;
    #endif
    #ifdef EADDRNOTAVAIL
        case EADDRNOTAVAIL: return MDAOPUS_ERROR;
    #endif
    #ifdef ENETDOWN
        case ENETDOWN: return MDAOPUS_NO_NETWORK;
    #endif
    #ifdef ENETUNREACH
        case ENETUNREACH: return MDAOPUS_NO_NETWORK;
    #endif
    #ifdef ENETRESET
        case ENETRESET: return MDAOPUS_NO_NETWORK;
    #endif
    #ifdef ECONNABORTED
        case ECONNABORTED: return MDAOPUS_NO_NETWORK;
    #endif
    #ifdef ECONNRESET
        case ECONNRESET: return MDAOPUS_CONNECTION_RESET;
    #endif
    #ifdef ENOBUFS
        case ENOBUFS: return MDAOPUS_NO_SPACE;
    #endif
    #ifdef EISCONN
        case EISCONN: return MDAOPUS_ALREADY_CONNECTED;
    #endif
    #ifdef ENOTCONN
        case ENOTCONN: return MDAOPUS_NOT_CONNECTED;
    #endif
    #ifdef ESHUTDOWN
        case ESHUTDOWN: return MDAOPUS_ERROR;
    #endif
    #ifdef ETOOMANYREFS
        case ETOOMANYREFS: return MDAOPUS_ERROR;
    #endif
    #ifdef ETIMEDOUT
        case ETIMEDOUT: return MDAOPUS_TIMEOUT;
    #endif
    #ifdef ECONNREFUSED
        case ECONNREFUSED: return MDAOPUS_CONNECTION_REFUSED;
    #endif
    #ifdef EHOSTDOWN
        case EHOSTDOWN: return MDAOPUS_NO_HOST;
    #endif
    #ifdef EHOSTUNREACH
        case EHOSTUNREACH: return MDAOPUS_NO_HOST;
    #endif
    #ifdef EALREADY
        case EALREADY: return MDAOPUS_IN_PROGRESS;
    #endif
    #ifdef EINPROGRESS
        case EINPROGRESS: return MDAOPUS_IN_PROGRESS;
    #endif
    #ifdef ESTALE
        case ESTALE: return MDAOPUS_INVALID_FILE;
    #endif
    #ifdef EUCLEAN
        case EUCLEAN: return MDAOPUS_ERROR;
    #endif
    #ifdef ENOTNAM
        case ENOTNAM: return MDAOPUS_ERROR;
    #endif
    #ifdef ENAVAIL
        case ENAVAIL: return MDAOPUS_ERROR;
    #endif
    #ifdef EISNAM
        case EISNAM: return MDAOPUS_ERROR;
    #endif
    #ifdef EREMOTEIO
        case EREMOTEIO: return MDAOPUS_IO_ERROR;
    #endif
    #ifdef EDQUOT
        case EDQUOT: return MDAOPUS_NO_SPACE;
    #endif
    #ifdef ENOMEDIUM
        case ENOMEDIUM: return MDAOPUS_DOES_NOT_EXIST;
    #endif
    #ifdef EMEDIUMTYPE
        case EMEDIUMTYPE: return MDAOPUS_ERROR;
    #endif
    #ifdef ECANCELED
        case ECANCELED: return MDAOPUS_CANCELLED;
    #endif
    #ifdef ENOKEY
        case ENOKEY: return MDAOPUS_ERROR;
    #endif
    #ifdef EKEYEXPIRED
        case EKEYEXPIRED: return MDAOPUS_ERROR;
    #endif
    #ifdef EKEYREVOKED
        case EKEYREVOKED: return MDAOPUS_ERROR;
    #endif
    #ifdef EKEYREJECTED
        case EKEYREJECTED: return MDAOPUS_ERROR;
    #endif
    #ifdef EOWNERDEAD
        case EOWNERDEAD: return MDAOPUS_ERROR;
    #endif
    #ifdef ENOTRECOVERABLE
        case ENOTRECOVERABLE: return MDAOPUS_ERROR;
    #endif
    #ifdef ERFKILL
        case ERFKILL: return MDAOPUS_ERROR;
    #endif
    #ifdef EHWPOISON
        case EHWPOISON: return MDAOPUS_ERROR;
    #endif
        default: return MDAOPUS_ERROR;
    }
}

static mdaopus_result mdaopus_fopen(FILE** ppFile, const char* pFilePath, const char* pOpenMode)
{
#if defined(_MSC_VER) && _MSC_VER >= 1400
    errno_t err;
#endif

    if (ppFile != NULL) {
        *ppFile = NULL;  /* Safety. */
    }

    if (pFilePath == NULL || pOpenMode == NULL || ppFile == NULL) {
        return MDAOPUS_INVALID_ARGS;
    }

#if defined(_MSC_VER) && _MSC_VER >= 1400
    err = fopen_s(ppFile, pFilePath, pOpenMode);
    if (err != 0) {
        return mdaopus_result_from_errno(err);
    }
#else
#if defined(_WIN32) || defined(__APPLE__)
    *ppFile = fopen(pFilePath, pOpenMode);
#else
    #if defined(_FILE_OFFSET_BITS) && _FILE_OFFSET_BITS == 64 && defined(_LARGEFILE64_SOURCE)
        *ppFile = fopen64(pFilePath, pOpenMode);
    #else
        *ppFile = fopen(pFilePath, pOpenMode);
    #endif
#endif
    if (*ppFile == NULL) {
        mdaopus_result result = mdaopus_result_from_errno(errno);
        if (result == MDAOPUS_SUCCESS) {
            result = MDAOPUS_ERROR;   /* Just a safety check to make sure we never ever return success when pFile == NULL. */
        }

        return result;
    }
#endif

    return MDAOPUS_SUCCESS;
}

/*
_wfopen() isn't always available in all compilation environments.

    * Windows only.
    * MSVC seems to support it universally as far back as VC6 from what I can tell (haven't checked further back).
    * MinGW-64 (both 32- and 64-bit) seems to support it.
    * MinGW wraps it in !defined(__STRICT_ANSI__).

This can be reviewed as compatibility issues arise. The preference is to use _wfopen_s() and _wfopen() as opposed to the wcsrtombs()
fallback, so if you notice your compiler not detecting this properly I'm happy to look at adding support.
*/
#if defined(_WIN32)
    #if defined(_MSC_VER) || defined(__MINGW64__) || !defined(__STRICT_ANSI__)
        #define MDAOPUS_HAS_WFOPEN
    #endif
#endif

static mdaopus_result mdaopus_wfopen(FILE** ppFile, const wchar_t* pFilePath, const wchar_t* pOpenMode, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    if (ppFile != NULL) {
        *ppFile = NULL;  /* Safety. */
    }

    if (pFilePath == NULL || pOpenMode == NULL || ppFile == NULL) {
        return MDAOPUS_INVALID_ARGS;
    }

#if defined(MDAOPUS_HAS_WFOPEN)
    {
        /* Use _wfopen() on Windows. */
    #if defined(_MSC_VER) && _MSC_VER >= 1400
        errno_t err = _wfopen_s(ppFile, pFilePath, pOpenMode);
        if (err != 0) {
            return mdaopus_result_from_errno(err);
        }
    #else
        *ppFile = _wfopen(pFilePath, pOpenMode);
        if (*ppFile == NULL) {
            return mdaopus_result_from_errno(errno);
        }
    #endif
        (void)pAllocationCallbacks;
    }
#else
    /*
    Use fopen() on anything other than Windows. Requires a conversion. This is annoying because fopen() is locale specific. The only real way I can
    think of to do this is with wcsrtombs(). Note that wcstombs() is apparently not thread-safe because it uses a static global mbstate_t object for
    maintaining state. I've checked this with -std=c89 and it works, but if somebody get's a compiler error I'll look into improving compatibility.
    */
    {
        mbstate_t mbs;
        size_t lenMB;
        const wchar_t* pFilePathTemp = pFilePath;
        char* pFilePathMB = NULL;
        char pOpenModeMB[32] = {0};

        /* Get the length first. */
        MDAOPUS_ZERO_OBJECT(&mbs);
        lenMB = wcsrtombs(NULL, &pFilePathTemp, 0, &mbs);
        if (lenMB == (size_t)-1) {
            return mdaopus_result_from_errno(errno);
        }

        pFilePathMB = (char*)mdaopus__malloc_from_callbacks(lenMB + 1, pAllocationCallbacks);
        if (pFilePathMB == NULL) {
            return MDAOPUS_OUT_OF_MEMORY;
        }

        pFilePathTemp = pFilePath;
        MDAOPUS_ZERO_OBJECT(&mbs);
        wcsrtombs(pFilePathMB, &pFilePathTemp, lenMB + 1, &mbs);

        /* The open mode should always consist of ASCII characters so we should be able to do a trivial conversion. */
        {
            size_t i = 0;
            for (;;) {
                if (pOpenMode[i] == 0) {
                    pOpenModeMB[i] = '\0';
                    break;
                }

                pOpenModeMB[i] = (char)pOpenMode[i];
                i += 1;
            }
        }

        *ppFile = fopen(pFilePathMB, pOpenModeMB);

        mdaopus__free_from_callbacks(pFilePathMB, pAllocationCallbacks);
    }

    if (*ppFile == NULL) {
        return MDAOPUS_ERROR;
    }
#endif

    return MDAOPUS_SUCCESS;
}



static size_t mdaopus_on_read_stdio(void* pUserData, void* pBufferOut, size_t bytesToRead)
{
    return fread(pBufferOut, 1, bytesToRead, (FILE*)pUserData);
}

static mdaopus_bool32 mdaopus_on_seek_stdio(void* pUserData, int offset, mdaopus_seek_origin origin)
{
#if defined(_MSC_VER) && _MSC_VER >= 1400
    return _fseeki64((FILE*)pUserData, offset, (origin == mdaopus_seek_origin_current) ? SEEK_CUR : SEEK_SET) == 0;
#else
    return fseek((FILE*)pUserData, offset, (origin == mdaopus_seek_origin_current) ? SEEK_CUR : SEEK_SET) == 0;
#endif
}

MDAOPUS_API mdaopus_result mdaopus_init_file(mdaopus* pOpus, const char* pFilePath, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    mdaopus_result result;
    FILE* pFile;

    if (pOpus == NULL) {
        return MDAOPUS_INVALID_ARGS;
    }

    MDAOPUS_ZERO_OBJECT(pOpus);

    if (pFilePath == NULL || pFilePath[0] == '\0') {
        return MDAOPUS_INVALID_ARGS;
    }

    result = mdaopus_fopen(&pFile, pFilePath, "rb");
    if (result != MDAOPUS_SUCCESS) {
        return result;
    }

    pOpus->pFile = (void*)pFile;

    result = mdaopus_init_internal(pOpus, mdaopus_on_read_stdio, mdaopus_on_seek_stdio, (void*)pFile, pAllocationCallbacks);
    if (result != MDAOPUS_SUCCESS) {
        /* mdaopus_init_internal() may already have closed the file via mdaopus_uninit(). */
        if (pOpus->pFile != NULL) {
            fclose(pFile);
            pOpus->pFile = NULL;
        }
        return result;
    }

    return MDAOPUS_SUCCESS;
}

MDAOPUS_API mdaopus_result mdaopus_init_file_w(mdaopus* pOpus, const wchar_t* pFilePath, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    mdaopus_result result;
    FILE* pFile;

    if (pOpus == NULL) {
        return MDAOPUS_INVALID_ARGS;
    }

    MDAOPUS_ZERO_OBJECT(pOpus);

    if (pFilePath == NULL || pFilePath[0] == '\0') {
        return MDAOPUS_INVALID_ARGS;
    }

    result = mdaopus_wfopen(&pFile, pFilePath, L"rb", pAllocationCallbacks);
    if (result != MDAOPUS_SUCCESS) {
        return result;
    }

    pOpus->pFile = (void*)pFile;

    result = mdaopus_init_internal(pOpus, mdaopus_on_read_stdio, mdaopus_on_seek_stdio, (void*)pFile, pAllocationCallbacks);
    if (result != MDAOPUS_SUCCESS) {
        /* mdaopus_init_internal() may already have closed the file via mdaopus_uninit(). */
        if (pOpus->pFile != NULL) {
            fclose(pFile);
            pOpus->pFile = NULL;
        }
        return result;
    }

    return MDAOPUS_SUCCESS;
}
#endif  /* MDA_OPUS_NO_STDIO */

static size_t mdaopus_on_read_memory(void* pUserData, void* pBufferOut, size_t bytesToRead)
{
    size_t bytesRemaining;
    mdaopus* pOpus = (mdaopus*)pUserData;

    MDAOPUS_ASSERT(pOpus != NULL);
    MDAOPUS_ASSERT(pOpus->memory.dataSize >= pOpus->memory.currentReadPos);

    bytesRemaining = pOpus->memory.dataSize - pOpus->memory.currentReadPos;
    if (bytesToRead > bytesRemaining) {
        bytesToRead = bytesRemaining;
    }

    if (bytesToRead > 0) {
        MDAOPUS_COPY_MEMORY(pBufferOut, pOpus->memory.pData + pOpus->memory.currentReadPos, bytesToRead);
        pOpus->memory.currentReadPos += bytesToRead;
    }

    return bytesToRead;
}

static mdaopus_bool32 mdaopus_on_seek_memory(void* pUserData, int byteOffset, mdaopus_seek_origin origin)
{
    mdaopus* pOpus = (mdaopus*)pUserData;
    MDAOPUS_ASSERT(pOpus != NULL);

    if (origin == mdaopus_seek_origin_current) {
        if (byteOffset > 0) {
            if (pOpus->memory.currentReadPos + byteOffset > pOpus->memory.dataSize) {
                byteOffset = (int)(pOpus->memory.dataSize - pOpus->memory.currentReadPos);  /* Trying to seek too far forward. */
            }
        } else {
            if (pOpus->memory.currentReadPos < (size_t)-byteOffset) {
                byteOffset = -(int)pOpus->memory.currentReadPos;  /* Trying to seek too far backwards. */
            }
        }

        /* This will never underflow thanks to the clamps above. */
        pOpus->memory.currentReadPos += byteOffset;
    } else {
        if ((mdaopus_uint32)byteOffset <= pOpus->memory.dataSize) {
            pOpus->memory.currentReadPos = byteOffset;
        } else {
            pOpus->memory.currentReadPos = pOpus->memory.dataSize;  /* Trying to seek too far forward. */
        }
    }

    return MDAOPUS_TRUE;
}

MDAOPUS_API mdaopus_result mdaopus_init_memory(mdaopus* pOpus, const void* pData, size_t dataSize, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    if (pOpus == NULL) {
        return MDAOPUS_INVALID_ARGS;
    }

    MDAOPUS_ZERO_OBJECT(pOpus);

    if (pData == NULL || dataSize == 0) {
        return MDAOPUS_INVALID_ARGS;
    }

    pOpus->memory.pData = (const mdaopus_uint8*)pData;
    pOpus->memory.dataSize = dataSize;
    pOpus->memory.currentReadPos = 0;
    pOpus->streamSize = dataSize;

    return mdaopus_init_internal(pOpus, mdaopus_on_read_memory, mdaopus_on_seek_memory, pOpus, pAllocationCallbacks);
}


/***********************************
Open-and-Read Helpers
************************************/
static void* mdaopus__full_read_and_close(mdaopus* pOpus, mdaopus_uint32* pChannels, mdaopus_uint32* pSampleRate, mdaopus_uint64* pTotalPCMFrameCount, mdaopus_bool32 asS16)
{
    void* pSamples = NULL;
    mdaopus_uint64 totalFrames;
    size_t sampleSize = asS16 ? sizeof(mdaopus_int16) : sizeof(float);

    MDAOPUS_ASSERT(pOpus != NULL);

    totalFrames = pOpus->totalPCMFrameCount;
    if (totalFrames != 0) {
        /* Known size. Read it all in one go. */
        mdaopus_uint64 dataSize = totalFrames * pOpus->channels * sampleSize;
        mdaopus_uint64 framesRead;
        if (dataSize > MDAOPUS_SIZE_MAX) {
            goto on_error;
        }
        pSamples = mdaopus__malloc_from_callbacks((size_t)dataSize, &pOpus->allocationCallbacks);
        if (pSamples == NULL) {
            goto on_error;
        }
        framesRead = asS16 ? mdaopus_read_pcm_frames_s16(pOpus, totalFrames, (mdaopus_int16*)pSamples) : mdaopus_read_pcm_frames_f32(pOpus, totalFrames, (float*)pSamples);
        totalFrames = framesRead;
    } else {
        /* Unknown size. Read in chunks, growing the buffer. */
        mdaopus_uint64 capFrames = 0;
        mdaopus_uint8 chunk[4096 * sizeof(float)];
        mdaopus_uint32 chunkFrames = (mdaopus_uint32)(sizeof(chunk) / (pOpus->channels * sampleSize));
        totalFrames = 0;
        for (;;) {
            mdaopus_uint64 framesRead = asS16 ? mdaopus_read_pcm_frames_s16(pOpus, chunkFrames, (mdaopus_int16*)chunk) : mdaopus_read_pcm_frames_f32(pOpus, chunkFrames, (float*)chunk);
            if (framesRead == 0) {
                break;
            }
            if (totalFrames + framesRead > capFrames) {
                mdaopus_uint64 newCap = MDAOPUS_MAX(capFrames * 2, totalFrames + framesRead);
                void* pNew;
                if (newCap * pOpus->channels * sampleSize > MDAOPUS_SIZE_MAX) {
                    goto on_error;
                }
                pNew = mdaopus__realloc_from_callbacks(pSamples, (size_t)(newCap * pOpus->channels * sampleSize), (size_t)(capFrames * pOpus->channels * sampleSize), &pOpus->allocationCallbacks);
                if (pNew == NULL) {
                    goto on_error;
                }
                pSamples = pNew;
                capFrames = newCap;
            }
            MDAOPUS_COPY_MEMORY((mdaopus_uint8*)pSamples + totalFrames * pOpus->channels * sampleSize, chunk, (size_t)(framesRead * pOpus->channels * sampleSize));
            totalFrames += framesRead;
        }
    }

    if (pChannels != NULL) {
        *pChannels = pOpus->channels;
    }
    if (pSampleRate != NULL) {
        *pSampleRate = pOpus->sampleRate;
    }
    if (pTotalPCMFrameCount != NULL) {
        *pTotalPCMFrameCount = totalFrames;
    }

    mdaopus_uninit(pOpus);
    return pSamples;

on_error:
    mdaopus__free_from_callbacks(pSamples, &pOpus->allocationCallbacks);
    mdaopus_uninit(pOpus);
    return NULL;
}

MDAOPUS_API float* mdaopus_open_and_read_pcm_frames_f32(mdaopus_read_proc onRead, mdaopus_seek_proc onSeek, void* pUserData, mdaopus_uint32* pChannels, mdaopus_uint32* pSampleRate, mdaopus_uint64* pTotalPCMFrameCount, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    mdaopus opus;
    if (pChannels) { *pChannels = 0; }
    if (pSampleRate) { *pSampleRate = 0; }
    if (pTotalPCMFrameCount) { *pTotalPCMFrameCount = 0; }
    if (mdaopus_init(&opus, onRead, onSeek, pUserData, pAllocationCallbacks) != MDAOPUS_SUCCESS) {
        return NULL;
    }
    return (float*)mdaopus__full_read_and_close(&opus, pChannels, pSampleRate, pTotalPCMFrameCount, MDAOPUS_FALSE);
}

MDAOPUS_API mdaopus_int16* mdaopus_open_and_read_pcm_frames_s16(mdaopus_read_proc onRead, mdaopus_seek_proc onSeek, void* pUserData, mdaopus_uint32* pChannels, mdaopus_uint32* pSampleRate, mdaopus_uint64* pTotalPCMFrameCount, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    mdaopus opus;
    if (pChannels) { *pChannels = 0; }
    if (pSampleRate) { *pSampleRate = 0; }
    if (pTotalPCMFrameCount) { *pTotalPCMFrameCount = 0; }
    if (mdaopus_init(&opus, onRead, onSeek, pUserData, pAllocationCallbacks) != MDAOPUS_SUCCESS) {
        return NULL;
    }
    return (mdaopus_int16*)mdaopus__full_read_and_close(&opus, pChannels, pSampleRate, pTotalPCMFrameCount, MDAOPUS_TRUE);
}

#ifndef MDA_OPUS_NO_STDIO
MDAOPUS_API float* mdaopus_open_file_and_read_pcm_frames_f32(const char* pFilePath, mdaopus_uint32* pChannels, mdaopus_uint32* pSampleRate, mdaopus_uint64* pTotalPCMFrameCount, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    mdaopus opus;
    if (pChannels) { *pChannels = 0; }
    if (pSampleRate) { *pSampleRate = 0; }
    if (pTotalPCMFrameCount) { *pTotalPCMFrameCount = 0; }
    if (mdaopus_init_file(&opus, pFilePath, pAllocationCallbacks) != MDAOPUS_SUCCESS) {
        return NULL;
    }
    return (float*)mdaopus__full_read_and_close(&opus, pChannels, pSampleRate, pTotalPCMFrameCount, MDAOPUS_FALSE);
}

MDAOPUS_API mdaopus_int16* mdaopus_open_file_and_read_pcm_frames_s16(const char* pFilePath, mdaopus_uint32* pChannels, mdaopus_uint32* pSampleRate, mdaopus_uint64* pTotalPCMFrameCount, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    mdaopus opus;
    if (pChannels) { *pChannels = 0; }
    if (pSampleRate) { *pSampleRate = 0; }
    if (pTotalPCMFrameCount) { *pTotalPCMFrameCount = 0; }
    if (mdaopus_init_file(&opus, pFilePath, pAllocationCallbacks) != MDAOPUS_SUCCESS) {
        return NULL;
    }
    return (mdaopus_int16*)mdaopus__full_read_and_close(&opus, pChannels, pSampleRate, pTotalPCMFrameCount, MDAOPUS_TRUE);
}
#endif

MDAOPUS_API float* mdaopus_open_memory_and_read_pcm_frames_f32(const void* pData, size_t dataSize, mdaopus_uint32* pChannels, mdaopus_uint32* pSampleRate, mdaopus_uint64* pTotalPCMFrameCount, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    mdaopus opus;
    if (pChannels) { *pChannels = 0; }
    if (pSampleRate) { *pSampleRate = 0; }
    if (pTotalPCMFrameCount) { *pTotalPCMFrameCount = 0; }
    if (mdaopus_init_memory(&opus, pData, dataSize, pAllocationCallbacks) != MDAOPUS_SUCCESS) {
        return NULL;
    }
    return (float*)mdaopus__full_read_and_close(&opus, pChannels, pSampleRate, pTotalPCMFrameCount, MDAOPUS_FALSE);
}

MDAOPUS_API mdaopus_int16* mdaopus_open_memory_and_read_pcm_frames_s16(const void* pData, size_t dataSize, mdaopus_uint32* pChannels, mdaopus_uint32* pSampleRate, mdaopus_uint64* pTotalPCMFrameCount, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    mdaopus opus;
    if (pChannels) { *pChannels = 0; }
    if (pSampleRate) { *pSampleRate = 0; }
    if (pTotalPCMFrameCount) { *pTotalPCMFrameCount = 0; }
    if (mdaopus_init_memory(&opus, pData, dataSize, pAllocationCallbacks) != MDAOPUS_SUCCESS) {
        return NULL;
    }
    return (mdaopus_int16*)mdaopus__full_read_and_close(&opus, pChannels, pSampleRate, pTotalPCMFrameCount, MDAOPUS_TRUE);
}


/************************************************************************************************************************************************************

Utilities

************************************************************************************************************************************************************/
MDAOPUS_API const char* mdaopus_result_description(mdaopus_result result)
{
    switch (result)
    {
        case MDAOPUS_SUCCESS:                       return "No error";
        case MDAOPUS_ERROR:                         return "Unknown error";
        case MDAOPUS_INVALID_ARGS:                  return "Invalid argument";
        case MDAOPUS_INVALID_OPERATION:             return "Invalid operation";
        case MDAOPUS_OUT_OF_MEMORY:                 return "Out of memory";
        case MDAOPUS_OUT_OF_RANGE:                  return "Out of range";
        case MDAOPUS_ACCESS_DENIED:                 return "Permission denied";
        case MDAOPUS_DOES_NOT_EXIST:                return "Resource does not exist";
        case MDAOPUS_ALREADY_EXISTS:                return "Resource already exists";
        case MDAOPUS_TOO_MANY_OPEN_FILES:           return "Too many open files";
        case MDAOPUS_INVALID_FILE:                  return "Invalid file";
        case MDAOPUS_TOO_BIG:                       return "Too large";
        case MDAOPUS_PATH_TOO_LONG:                 return "Path too long";
        case MDAOPUS_NAME_TOO_LONG:                 return "Name too long";
        case MDAOPUS_NOT_DIRECTORY:                 return "Not a directory";
        case MDAOPUS_IS_DIRECTORY:                  return "Is a directory";
        case MDAOPUS_DIRECTORY_NOT_EMPTY:           return "Directory not empty";
        case MDAOPUS_END_OF_FILE:                   return "End of file";
        case MDAOPUS_NO_SPACE:                      return "No space available";
        case MDAOPUS_BUSY:                          return "Device or resource busy";
        case MDAOPUS_IO_ERROR:                      return "Input/output error";
        case MDAOPUS_INTERRUPT:                     return "Interrupted";
        case MDAOPUS_UNAVAILABLE:                   return "Resource unavailable";
        case MDAOPUS_ALREADY_IN_USE:                return "Resource already in use";
        case MDAOPUS_BAD_ADDRESS:                   return "Bad address";
        case MDAOPUS_BAD_SEEK:                      return "Illegal seek";
        case MDAOPUS_BAD_PIPE:                      return "Broken pipe";
        case MDAOPUS_DEADLOCK:                      return "Deadlock";
        case MDAOPUS_TOO_MANY_LINKS:                return "Too many links";
        case MDAOPUS_NOT_IMPLEMENTED:               return "Not implemented";
        case MDAOPUS_NO_MESSAGE:                    return "No message of desired type";
        case MDAOPUS_BAD_MESSAGE:                   return "Invalid message";
        case MDAOPUS_NO_DATA_AVAILABLE:             return "No data available";
        case MDAOPUS_INVALID_DATA:                  return "Invalid data";
        case MDAOPUS_TIMEOUT:                       return "Timeout";
        case MDAOPUS_NO_NETWORK:                    return "Network unavailable";
        case MDAOPUS_NOT_UNIQUE:                    return "Not unique";
        case MDAOPUS_NOT_SOCKET:                    return "Socket operation on non-socket";
        case MDAOPUS_NO_ADDRESS:                    return "Destination address required";
        case MDAOPUS_BAD_PROTOCOL:                  return "Protocol wrong type for socket";
        case MDAOPUS_PROTOCOL_UNAVAILABLE:          return "Protocol not available";
        case MDAOPUS_PROTOCOL_NOT_SUPPORTED:        return "Protocol not supported";
        case MDAOPUS_PROTOCOL_FAMILY_NOT_SUPPORTED: return "Protocol family not supported";
        case MDAOPUS_ADDRESS_FAMILY_NOT_SUPPORTED:  return "Address family not supported";
        case MDAOPUS_SOCKET_NOT_SUPPORTED:          return "Socket type not supported";
        case MDAOPUS_CONNECTION_RESET:              return "Connection reset";
        case MDAOPUS_ALREADY_CONNECTED:             return "Already connected";
        case MDAOPUS_NOT_CONNECTED:                 return "Not connected";
        case MDAOPUS_CONNECTION_REFUSED:            return "Connection refused";
        case MDAOPUS_NO_HOST:                       return "No host";
        case MDAOPUS_IN_PROGRESS:                   return "Operation in progress";
        case MDAOPUS_CANCELLED:                     return "Operation cancelled";
        case MDAOPUS_MEMORY_ALREADY_MAPPED:         return "Memory already mapped";
        case MDAOPUS_AT_END:                        return "Reached end of collection";

        /* mda_opus specific result codes. */
        case MDAOPUS_CRC_MISMATCH:                  return "CRC mismatch";
        case MDAOPUS_BAD_DATA:                      return "Bad data";

        default:                                   return "Unknown error";
    }
}

MDAOPUS_API void* mdaopus_malloc(size_t sz, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    if (pAllocationCallbacks == NULL) {
        return mdaopus__malloc_default(sz, NULL);
    } else {
        return mdaopus__malloc_from_callbacks(sz, pAllocationCallbacks);
    }
}

MDAOPUS_API void* mdaopus_realloc(void* p, size_t sz, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    if (pAllocationCallbacks == NULL) {
        return mdaopus__realloc_default(p, sz, NULL);
    } else {
        /*
        We need to do an explicit check for onRealloc because mdaopus__realloc_from_callbacks() will fall back to a malloc based emulation if onRealloc is missing
        which we do not want to do mdaopus_realloc().
        */
        if (pAllocationCallbacks->onRealloc == NULL) {
            return NULL;
        }

        return mdaopus__realloc_from_callbacks(p, sz, /*szOld*/ 0, pAllocationCallbacks);  /* Safe to pass 0 for szOld thanks to the onRealloc check above. */
    }
}

MDAOPUS_API void mdaopus_free(void* p, const mdaopus_allocation_callbacks* pAllocationCallbacks)
{
    if (pAllocationCallbacks == NULL) {
        mdaopus__free_default(p, NULL);
    } else {
        mdaopus__free_from_callbacks(p, pAllocationCallbacks);
    }
}
#endif  /* MDA_OPUS_IMPLEMENTATION */


/*
This software is available as a choice of the following licenses. Choose
whichever you prefer.

===============================================================================
ALTERNATIVE 1 - Public Domain (www.unlicense.org)
===============================================================================
This is free and unencumbered software released into the public domain.

Anyone is free to copy, modify, publish, use, compile, sell, or distribute this
software, either in source code form or as a compiled binary, for any purpose,
commercial or non-commercial, and by any means.

In jurisdictions that recognize copyright laws, the author or authors of this
software dedicate any and all copyright interest in the software to the public
domain. We make this dedication for the benefit of the public at large and to
the detriment of our heirs and successors. We intend this dedication to be an
overt act of relinquishment in perpetuity of all present and future rights to
this software under copyright law.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN
ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

For more information, please refer to <http://unlicense.org/>

===============================================================================
ALTERNATIVE 2 - MIT No Attribution
===============================================================================
Copyright 2020 David Reid
Copyright 2026 MarcroSoft

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/
