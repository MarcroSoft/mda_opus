/*
miniaudio decoding backend for mda_opus. Public domain or MIT-0, same as mda_opus. See the license at the end of mda_opus.h.

This implements a miniaudio data source that decodes Ogg Opus files with mda_opus. It can be plugged into any
`ma_data_source_*()` API and, more usefully, into `ma_decoder` as a custom decoding backend so that `.opus` files
open exactly like the built-in WAV, FLAC and MP3 formats. Because `ma_engine` and `ma_resource_manager` use
`ma_decoder` internally, this also makes Opus available there.

Usage
=====
Include miniaudio.h and mda_opus.h before this file. The implementation is compiled in the same translation unit
that defines MINIAUDIO_IMPLEMENTATION (or MA_IMPLEMENTATION):

    #define MINIAUDIO_IMPLEMENTATION
    #include "miniaudio.h"
    #define MDA_OPUS_IMPLEMENTATION
    #include "mda_opus.h"
    #include "miniaudio_mdaopus.h"

    ma_decoding_backend_vtable* pCustomBackendVTables[] = { ma_decoding_backend_mdaopus };

    ma_decoder_config config = ma_decoder_config_init_default();
    config.ppCustomBackendVTables = pCustomBackendVTables;
    config.customBackendCount     = 1;

    ma_decoder decoder;
    ma_decoder_init_file("song.opus", &config, &decoder);   // Also works for .flac, .mp3 and .wav as before.

Custom backends are tried before the built-in ones, and mda_opus rejects anything that doesn't start with an Ogg page
after reading its first 27 bytes, so listing it does not slow down loading of other formats.

miniaudio's dev-0.12 branch replaces `ppCustomBackendVTables`/`customBackendCount` with `ppBackendVTables`/`backendCount`,
which replace the built-in list instead of adding to it. List the built-in backends you want after mda_opus:

    ma_decoding_backend_vtable* pBackendVTables[] = { ma_decoding_backend_mdaopus, ma_decoding_backend_wav, ma_decoding_backend_flac, ma_decoding_backend_mp3 };

    ma_decoder_config config = ma_decoder_config_init_default();
    config.ppBackendVTables = pBackendVTables;
    config.backendCount     = sizeof(pBackendVTables) / sizeof(pBackendVTables[0]);

Notes
=====
- Output is 48000 Hz (the native Opus rate) in f32 or, if `preferredFormat` in the decoding backend config is
  `ma_format_s16`, in s16. `ma_decoder` converts to whatever the application asked for.
- Multichannel files (3 or more channels) are delivered in miniaudio's default channel order, which is also what
  the built-in FLAC and WAV decoders report, so `ma_decoder` needs no channel conversion. mda_opus itself outputs
  the Ogg Opus order (FL FC FR BL BR LFE for 5.1); this backend remaps to FL FR FC LFE SL SR, where the Opus back
  channels take the side channel slots of miniaudio's 5.1 layout, exactly like a 5.1 FLAC or WAV file does.
- Compatible with miniaudio 0.11.x and with the dev-0.12 branch. The two have different data source and decoding
  backend interfaces; which one to use is detected from miniaudio.h, so nothing needs to be configured.
*/
#ifndef miniaudio_mdaopus_h
#define miniaudio_mdaopus_h

#ifndef miniaudio_h
#error "miniaudio_mdaopus.h requires miniaudio.h to be included first."
#endif
#ifndef mda_opus_h
#error "miniaudio_mdaopus.h requires mda_opus.h to be included first."
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    ma_data_source_base ds;     /* The mda_opus decoder can be used independently as a data source. */
    ma_read_proc onRead;
    ma_seek_proc onSeek;
    ma_tell_proc onTell;
    void* pReadSeekTellUserData;
    ma_format format;           /* Will be either f32 or s16. */
    ma_bool32 reorderChannels;  /* True when the Opus channel order is remapped to miniaudio's default order (3+ channels). */
    ma_uint8 channelOrder[8];   /* channelOrder[outputChannel] = Opus channel. Only used when reorderChannels is true. */
    mdaopus opus;                /* The mda_opus decoder. */
} ma_mdaopus;

MA_API ma_result ma_mdaopus_init(ma_read_proc onRead, ma_seek_proc onSeek, ma_tell_proc onTell, void* pReadSeekTellUserData, const ma_decoding_backend_config* pConfig, const ma_allocation_callbacks* pAllocationCallbacks, ma_mdaopus* pOpus);
MA_API ma_result ma_mdaopus_init_file(const char* pFilePath, const ma_decoding_backend_config* pConfig, const ma_allocation_callbacks* pAllocationCallbacks, ma_mdaopus* pOpus);
MA_API ma_result ma_mdaopus_init_file_w(const wchar_t* pFilePath, const ma_decoding_backend_config* pConfig, const ma_allocation_callbacks* pAllocationCallbacks, ma_mdaopus* pOpus);
MA_API ma_result ma_mdaopus_init_memory(const void* pData, size_t dataSize, const ma_decoding_backend_config* pConfig, const ma_allocation_callbacks* pAllocationCallbacks, ma_mdaopus* pOpus);
MA_API void ma_mdaopus_uninit(ma_mdaopus* pOpus, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_result ma_mdaopus_read_pcm_frames(ma_mdaopus* pOpus, void* pFramesOut, ma_uint64 frameCount, ma_uint64* pFramesRead);
MA_API ma_result ma_mdaopus_seek_to_pcm_frame(ma_mdaopus* pOpus, ma_uint64 frameIndex);
MA_API ma_result ma_mdaopus_get_data_format(ma_mdaopus* pOpus, ma_format* pFormat, ma_uint32* pChannels, ma_uint32* pSampleRate, ma_channel* pChannelMap, size_t channelMapCap);
MA_API ma_result ma_mdaopus_get_cursor_in_pcm_frames(ma_mdaopus* pOpus, ma_uint64* pCursor);
MA_API ma_result ma_mdaopus_get_length_in_pcm_frames(ma_mdaopus* pOpus, ma_uint64* pLength);

/* Decoding backend vtable. This is what you plug into ma_decoder_config.ppCustomBackendVTables. No user data required. */
extern ma_decoding_backend_vtable* ma_decoding_backend_mdaopus;

#ifdef __cplusplus
}
#endif
#endif  /* miniaudio_mdaopus_h */


/************************************************************************************************************************************************************

 IMPLEMENTATION

************************************************************************************************************************************************************/
#if defined(MINIAUDIO_IMPLEMENTATION) || defined(MA_IMPLEMENTATION)
#ifndef miniaudio_mdaopus_c
#define miniaudio_mdaopus_c

#include <string.h> /* For memset(). */

/*
miniaudio's dev-0.12 branch reworked the interfaces this backend implements: a data source answers queries for its format,
cursor and length through a single onProp callback and reports its size and destructor, the decoding backend vtable gained
onInfo and dropped the file entry points (miniaudio opens files itself and hands over read/seek/tell callbacks), and the
seek origins were renamed. MA_DATA_SOURCE_GET_DATA_FORMAT only exists there, which is how the two are told apart.

Later dev-0.12 (commit 58f96bcd, "API CHANGE: Add ma_data_source_read_pcm_frames_ex()") gave the data source onRead a
fifth parameter, ma_data_source_break_type* pBreakType. There is no macro to test for it (it is an enum), so on dev-0.12
the new signature is assumed: dev-0.12 older than that commit is not supported. The parameter is left alone, as
miniaudio's docs say most backends may: a short read or MA_AT_END is turned into ma_data_source_break_type_end by
miniaudio itself, and Opus has no loop points of its own to report.
*/
#if defined(MA_DATA_SOURCE_GET_DATA_FORMAT)
    #define MA_MDAOPUS_DEV_0_12
#endif

#if defined(MA_MDAOPUS_DEV_0_12)
static ma_result ma_mdaopus_ds_read(ma_data_source* pDataSource, void* pFramesOut, ma_uint64 frameCount, ma_uint64* pFramesRead, ma_data_source_break_type* pBreakType)
{
    (void)pBreakType;
    return ma_mdaopus_read_pcm_frames((ma_mdaopus*)pDataSource, pFramesOut, frameCount, pFramesRead);
}
#else
static ma_result ma_mdaopus_ds_read(ma_data_source* pDataSource, void* pFramesOut, ma_uint64 frameCount, ma_uint64* pFramesRead)
{
    return ma_mdaopus_read_pcm_frames((ma_mdaopus*)pDataSource, pFramesOut, frameCount, pFramesRead);
}
#endif

static ma_result ma_mdaopus_ds_seek(ma_data_source* pDataSource, ma_uint64 frameIndex)
{
    return ma_mdaopus_seek_to_pcm_frame((ma_mdaopus*)pDataSource, frameIndex);
}

#if defined(MA_MDAOPUS_DEV_0_12)
static size_t ma_mdaopus_ds_sizeof(void)
{
    return sizeof(ma_mdaopus);
}

static void ma_mdaopus_ds_uninit(ma_data_source* pDataSource)
{
    ma_mdaopus_uninit((ma_mdaopus*)pDataSource, NULL);
}

static ma_result ma_mdaopus_ds_prop(ma_data_source* pDataSource, int prop, void* pData)
{
    ma_mdaopus* pOpus = (ma_mdaopus*)pDataSource;

    switch (prop)
    {
        case MA_DATA_SOURCE_GET_DATA_FORMAT:
        {
            ma_data_source_data_format* pDataFormat = (ma_data_source_data_format*)pData;
            return ma_mdaopus_get_data_format(pOpus, &pDataFormat->format, &pDataFormat->channels, &pDataFormat->sampleRate, NULL, 0);
        }

        case MA_DATA_SOURCE_GET_CHANNEL_MAP:
        {
            return ma_mdaopus_get_data_format(pOpus, NULL, NULL, NULL, (ma_channel*)pData, MA_MAX_CHANNELS);
        }

        case MA_DATA_SOURCE_GET_CURSOR:
        {
            return ma_mdaopus_get_cursor_in_pcm_frames(pOpus, (ma_uint64*)pData);
        }

        case MA_DATA_SOURCE_GET_LENGTH:
        {
            return ma_mdaopus_get_length_in_pcm_frames(pOpus, (ma_uint64*)pData);   /* 0 if unknown, as for miniaudio's own decoders. */
        }

        default: break;
    }

    return MA_NOT_IMPLEMENTED;
}

static ma_data_source_vtable g_ma_mdaopus_ds_vtable =
{
    ma_mdaopus_ds_sizeof,
    ma_mdaopus_ds_uninit,
    NULL,   /* onCopy. Copying is not supported. */
    ma_mdaopus_ds_read,
    ma_mdaopus_ds_seek,
    ma_mdaopus_ds_prop
};
#else
static ma_result ma_mdaopus_ds_get_data_format(ma_data_source* pDataSource, ma_format* pFormat, ma_uint32* pChannels, ma_uint32* pSampleRate, ma_channel* pChannelMap, size_t channelMapCap)
{
    return ma_mdaopus_get_data_format((ma_mdaopus*)pDataSource, pFormat, pChannels, pSampleRate, pChannelMap, channelMapCap);
}

static ma_result ma_mdaopus_ds_get_cursor(ma_data_source* pDataSource, ma_uint64* pCursor)
{
    return ma_mdaopus_get_cursor_in_pcm_frames((ma_mdaopus*)pDataSource, pCursor);
}

static ma_result ma_mdaopus_ds_get_length(ma_data_source* pDataSource, ma_uint64* pLength)
{
    return ma_mdaopus_get_length_in_pcm_frames((ma_mdaopus*)pDataSource, pLength);
}

static ma_data_source_vtable g_ma_mdaopus_ds_vtable =
{
    ma_mdaopus_ds_read,
    ma_mdaopus_ds_seek,
    ma_mdaopus_ds_get_data_format,
    ma_mdaopus_ds_get_cursor,
    ma_mdaopus_ds_get_length,
    NULL,   /* onSetLooping */
    0       /* flags */
};
#endif


/* Bridges from the mda_opus callbacks to the miniaudio callbacks. */
static size_t ma_mdaopus_callback__read(void* pUserData, void* pBufferOut, size_t bytesToRead)
{
    ma_mdaopus* pOpus = (ma_mdaopus*)pUserData;
    ma_result result;
    size_t bytesRead = 0;

    result = pOpus->onRead(pOpus->pReadSeekTellUserData, pBufferOut, bytesToRead, &bytesRead);
    if (result != MA_SUCCESS && result != MA_AT_END) {
        return 0;
    }

    return bytesRead;
}

static mdaopus_bool32 ma_mdaopus_callback__seek(void* pUserData, int offset, mdaopus_seek_origin origin)
{
    ma_mdaopus* pOpus = (ma_mdaopus*)pUserData;
    ma_result result;

#if defined(MA_MDAOPUS_DEV_0_12)
    result = pOpus->onSeek(pOpus->pReadSeekTellUserData, (ma_int64)offset, (origin == mdaopus_seek_origin_start) ? MA_SEEK_SET : MA_SEEK_CUR);
#else
    result = pOpus->onSeek(pOpus->pReadSeekTellUserData, (ma_int64)offset, (origin == mdaopus_seek_origin_start) ? ma_seek_origin_start : ma_seek_origin_current);
#endif
    if (result != MA_SUCCESS) {
        return MDAOPUS_FALSE;
    }

    return MDAOPUS_TRUE;
}

/* The two allocation callback structures have identical function signatures so they can be copied across. */
static void ma_mdaopus_allocation_callbacks(const ma_allocation_callbacks* pMAAllocationCallbacks, mdaopus_allocation_callbacks* pMDAOpusAllocationCallbacks, mdaopus_allocation_callbacks** ppResult)
{
    *ppResult = NULL;

    if (pMAAllocationCallbacks != NULL && (pMAAllocationCallbacks->onMalloc != NULL || pMAAllocationCallbacks->onRealloc != NULL) && pMAAllocationCallbacks->onFree != NULL) {
        pMDAOpusAllocationCallbacks->pUserData = pMAAllocationCallbacks->pUserData;
        pMDAOpusAllocationCallbacks->onMalloc  = pMAAllocationCallbacks->onMalloc;
        pMDAOpusAllocationCallbacks->onRealloc = pMAAllocationCallbacks->onRealloc;
        pMDAOpusAllocationCallbacks->onFree    = pMAAllocationCallbacks->onFree;
        *ppResult = pMDAOpusAllocationCallbacks;
    }
}

static ma_result ma_mdaopus_result_from_mdaopus(mdaopus_result result)
{
    switch (result)
    {
        case MDAOPUS_SUCCESS:        return MA_SUCCESS;
        case MDAOPUS_INVALID_ARGS:   return MA_INVALID_ARGS;
        case MDAOPUS_OUT_OF_MEMORY:  return MA_OUT_OF_MEMORY;
        case MDAOPUS_DOES_NOT_EXIST: return MA_DOES_NOT_EXIST;
        case MDAOPUS_ACCESS_DENIED:  return MA_ACCESS_DENIED;
        case MDAOPUS_INVALID_FILE:   return MA_INVALID_FILE;
        case MDAOPUS_BAD_DATA:       return MA_INVALID_FILE;
        case MDAOPUS_AT_END:         return MA_AT_END;
        default:                    return MA_ERROR;
    }
}

/*
miniaudio's default 5.1 layout uses side speakers where Ogg Opus uses back speakers. They occupy the same slots in practice, and this is also
how miniaudio's built-in FLAC and WAV decoders report 5.1, so treat them as equivalent when remapping.
*/
static ma_bool32 ma_mdaopus_channel_positions_match(ma_channel a, ma_channel b)
{
    if (a == b) {
        return MA_TRUE;
    }
    if ((a == MA_CHANNEL_BACK_LEFT  && b == MA_CHANNEL_SIDE_LEFT)  || (a == MA_CHANNEL_SIDE_LEFT  && b == MA_CHANNEL_BACK_LEFT)) {
        return MA_TRUE;
    }
    if ((a == MA_CHANNEL_BACK_RIGHT && b == MA_CHANNEL_SIDE_RIGHT) || (a == MA_CHANNEL_SIDE_RIGHT && b == MA_CHANNEL_BACK_RIGHT)) {
        return MA_TRUE;
    }
    return MA_FALSE;
}

/*
Works out how to remap the Ogg Opus channel order to miniaudio's default order. Called after the mda_opus decoder has been initialized. If
every position of the default map can be found in the Opus map (always the case for 1 to 8 channels) the output is remapped, otherwise the
channels are passed through unchanged and the Opus order is reported instead.
*/
static void ma_mdaopus_init_channel_order(ma_mdaopus* pOpus)
{
    ma_channel opusMap[8];
    ma_channel defaultMap[8];
    ma_uint32 channels = pOpus->opus.channels;
    ma_uint32 iOut;
    ma_uint32 iIn;

    pOpus->reorderChannels = MA_FALSE;

    if (channels < 3 || channels > 8) {
        return;
    }

    ma_channel_map_init_standard(ma_standard_channel_map_vorbis,  opusMap,    8, channels);
    ma_channel_map_init_standard(ma_standard_channel_map_default, defaultMap, 8, channels);

    for (iOut = 0; iOut < channels; iOut++) {
        /* Prefer an exact match, then fall back to the equivalent back/side position. */
        for (iIn = 0; iIn < channels; iIn++) {
            if (opusMap[iIn] == defaultMap[iOut]) {
                break;
            }
        }
        if (iIn == channels) {
            for (iIn = 0; iIn < channels; iIn++) {
                if (ma_mdaopus_channel_positions_match(opusMap[iIn], defaultMap[iOut])) {
                    break;
                }
            }
        }
        if (iIn == channels) {
            return; /* Position not found. Leave the order alone. */
        }
        pOpus->channelOrder[iOut] = (ma_uint8)iIn;
    }

    for (iOut = 0; iOut < channels; iOut++) {
        if (pOpus->channelOrder[iOut] != iOut) {
            pOpus->reorderChannels = MA_TRUE;
        }
    }
}

static ma_result ma_mdaopus_init_internal(const ma_decoding_backend_config* pConfig, ma_mdaopus* pOpus)
{
    ma_result result;
    ma_data_source_config dataSourceConfig;

    if (pOpus == NULL) {
        return MA_INVALID_ARGS;
    }

    memset(pOpus, 0, sizeof(*pOpus));
    pOpus->format = ma_format_f32;    /* f32 by default. */

    if (pConfig != NULL && (pConfig->preferredFormat == ma_format_f32 || pConfig->preferredFormat == ma_format_s16)) {
        pOpus->format = pConfig->preferredFormat;
    } else {
        /* Getting here means something other than f32 and s16 was specified. Just leave this unset to use the default format. */
    }

    dataSourceConfig = ma_data_source_config_init();
#if defined(MA_MDAOPUS_DEV_0_12)
    dataSourceConfig.pVTable = &g_ma_mdaopus_ds_vtable;
    result = ma_data_source_base_init(&dataSourceConfig, &pOpus->ds);
#else
    dataSourceConfig.vtable = &g_ma_mdaopus_ds_vtable;
    result = ma_data_source_init(&dataSourceConfig, &pOpus->ds);
#endif
    if (result != MA_SUCCESS) {
        return result;  /* Failed to initialize the base data source. */
    }

    return MA_SUCCESS;
}

static void ma_mdaopus_uninit_data_source(ma_mdaopus* pOpus)
{
#if defined(MA_MDAOPUS_DEV_0_12)
    ma_data_source_base_uninit(&pOpus->ds);
#else
    ma_data_source_uninit(&pOpus->ds);
#endif
}

MA_API ma_result ma_mdaopus_init(ma_read_proc onRead, ma_seek_proc onSeek, ma_tell_proc onTell, void* pReadSeekTellUserData, const ma_decoding_backend_config* pConfig, const ma_allocation_callbacks* pAllocationCallbacks, ma_mdaopus* pOpus)
{
    ma_result result;
    mdaopus_result mdaopusResult;
    mdaopus_allocation_callbacks mdaopusAllocationCallbacks;
    mdaopus_allocation_callbacks* pMDAOpusAllocationCallbacks;

    result = ma_mdaopus_init_internal(pConfig, pOpus);
    if (result != MA_SUCCESS) {
        return result;
    }

    if (onRead == NULL) {
        return MA_INVALID_ARGS; /* onRead is mandatory. onSeek is optional, but without it seeking and the length are unavailable. */
    }

    pOpus->onRead = onRead;
    pOpus->onSeek = onSeek;
    pOpus->onTell = onTell;
    pOpus->pReadSeekTellUserData = pReadSeekTellUserData;

    ma_mdaopus_allocation_callbacks(pAllocationCallbacks, &mdaopusAllocationCallbacks, &pMDAOpusAllocationCallbacks);

    mdaopusResult = mdaopus_init(&pOpus->opus, ma_mdaopus_callback__read, (onSeek != NULL) ? ma_mdaopus_callback__seek : NULL, pOpus, pMDAOpusAllocationCallbacks);
    if (mdaopusResult != MDAOPUS_SUCCESS) {
        ma_mdaopus_uninit_data_source(pOpus);
        return ma_mdaopus_result_from_mdaopus(mdaopusResult);
    }

    ma_mdaopus_init_channel_order(pOpus);

    return MA_SUCCESS;
}

MA_API ma_result ma_mdaopus_init_file(const char* pFilePath, const ma_decoding_backend_config* pConfig, const ma_allocation_callbacks* pAllocationCallbacks, ma_mdaopus* pOpus)
{
#ifndef MDA_OPUS_NO_STDIO
    ma_result result;
    mdaopus_result mdaopusResult;
    mdaopus_allocation_callbacks mdaopusAllocationCallbacks;
    mdaopus_allocation_callbacks* pMDAOpusAllocationCallbacks;

    result = ma_mdaopus_init_internal(pConfig, pOpus);
    if (result != MA_SUCCESS) {
        return result;
    }

    ma_mdaopus_allocation_callbacks(pAllocationCallbacks, &mdaopusAllocationCallbacks, &pMDAOpusAllocationCallbacks);

    mdaopusResult = mdaopus_init_file(&pOpus->opus, pFilePath, pMDAOpusAllocationCallbacks);
    if (mdaopusResult != MDAOPUS_SUCCESS) {
        ma_mdaopus_uninit_data_source(pOpus);
        return ma_mdaopus_result_from_mdaopus(mdaopusResult);
    }

    ma_mdaopus_init_channel_order(pOpus);

    return MA_SUCCESS;
#else
    (void)pFilePath;
    (void)pConfig;
    (void)pAllocationCallbacks;
    (void)pOpus;
    return MA_NOT_IMPLEMENTED;
#endif
}

MA_API ma_result ma_mdaopus_init_file_w(const wchar_t* pFilePath, const ma_decoding_backend_config* pConfig, const ma_allocation_callbacks* pAllocationCallbacks, ma_mdaopus* pOpus)
{
#ifndef MDA_OPUS_NO_STDIO
    ma_result result;
    mdaopus_result mdaopusResult;
    mdaopus_allocation_callbacks mdaopusAllocationCallbacks;
    mdaopus_allocation_callbacks* pMDAOpusAllocationCallbacks;

    result = ma_mdaopus_init_internal(pConfig, pOpus);
    if (result != MA_SUCCESS) {
        return result;
    }

    ma_mdaopus_allocation_callbacks(pAllocationCallbacks, &mdaopusAllocationCallbacks, &pMDAOpusAllocationCallbacks);

    mdaopusResult = mdaopus_init_file_w(&pOpus->opus, pFilePath, pMDAOpusAllocationCallbacks);
    if (mdaopusResult != MDAOPUS_SUCCESS) {
        ma_mdaopus_uninit_data_source(pOpus);
        return ma_mdaopus_result_from_mdaopus(mdaopusResult);
    }

    ma_mdaopus_init_channel_order(pOpus);

    return MA_SUCCESS;
#else
    (void)pFilePath;
    (void)pConfig;
    (void)pAllocationCallbacks;
    (void)pOpus;
    return MA_NOT_IMPLEMENTED;
#endif
}

MA_API ma_result ma_mdaopus_init_memory(const void* pData, size_t dataSize, const ma_decoding_backend_config* pConfig, const ma_allocation_callbacks* pAllocationCallbacks, ma_mdaopus* pOpus)
{
    ma_result result;
    mdaopus_result mdaopusResult;
    mdaopus_allocation_callbacks mdaopusAllocationCallbacks;
    mdaopus_allocation_callbacks* pMDAOpusAllocationCallbacks;

    result = ma_mdaopus_init_internal(pConfig, pOpus);
    if (result != MA_SUCCESS) {
        return result;
    }

    ma_mdaopus_allocation_callbacks(pAllocationCallbacks, &mdaopusAllocationCallbacks, &pMDAOpusAllocationCallbacks);

    mdaopusResult = mdaopus_init_memory(&pOpus->opus, pData, dataSize, pMDAOpusAllocationCallbacks);
    if (mdaopusResult != MDAOPUS_SUCCESS) {
        ma_mdaopus_uninit_data_source(pOpus);
        return ma_mdaopus_result_from_mdaopus(mdaopusResult);
    }

    ma_mdaopus_init_channel_order(pOpus);

    return MA_SUCCESS;
}

MA_API void ma_mdaopus_uninit(ma_mdaopus* pOpus, const ma_allocation_callbacks* pAllocationCallbacks)
{
    if (pOpus == NULL) {
        return;
    }

    (void)pAllocationCallbacks;    /* mda_opus remembers the allocation callbacks it was initialized with. */

    mdaopus_uninit(&pOpus->opus);
    ma_mdaopus_uninit_data_source(pOpus);
}

MA_API ma_result ma_mdaopus_read_pcm_frames(ma_mdaopus* pOpus, void* pFramesOut, ma_uint64 frameCount, ma_uint64* pFramesRead)
{
    ma_uint64 framesRead;

    if (pFramesRead != NULL) {
        *pFramesRead = 0;
    }

    if (frameCount == 0) {
        return MA_INVALID_ARGS;
    }

    if (pOpus == NULL) {
        return MA_INVALID_ARGS;
    }

    if (pOpus->format == ma_format_f32) {
        framesRead = mdaopus_read_pcm_frames_f32(&pOpus->opus, frameCount, (float*)pFramesOut);
    } else {
        framesRead = mdaopus_read_pcm_frames_s16(&pOpus->opus, frameCount, (mdaopus_int16*)pFramesOut);
    }

    /* Remap from the Ogg Opus channel order to miniaudio's default order. */
    if (pOpus->reorderChannels) {
        ma_uint32 channels = pOpus->opus.channels;
        ma_uint64 iFrame;
        ma_uint32 iChannel;
        if (pOpus->format == ma_format_f32) {
            float* pFrames = (float*)pFramesOut;
            for (iFrame = 0; iFrame < framesRead; iFrame++) {
                float tmp[8];
                memcpy(tmp, pFrames, sizeof(float) * channels);
                for (iChannel = 0; iChannel < channels; iChannel++) {
                    pFrames[iChannel] = tmp[pOpus->channelOrder[iChannel]];
                }
                pFrames += channels;
            }
        } else {
            ma_int16* pFrames = (ma_int16*)pFramesOut;
            for (iFrame = 0; iFrame < framesRead; iFrame++) {
                ma_int16 tmp[8];
                memcpy(tmp, pFrames, sizeof(ma_int16) * channels);
                for (iChannel = 0; iChannel < channels; iChannel++) {
                    pFrames[iChannel] = tmp[pOpus->channelOrder[iChannel]];
                }
                pFrames += channels;
            }
        }
    }

    if (pFramesRead != NULL) {
        *pFramesRead = framesRead;
    }

    if (framesRead < frameCount) {
        return MA_AT_END;   /* mda_opus only ever returns fewer frames than requested at the end of the stream. */
    }

    return MA_SUCCESS;
}

MA_API ma_result ma_mdaopus_seek_to_pcm_frame(ma_mdaopus* pOpus, ma_uint64 frameIndex)
{
    if (pOpus == NULL) {
        return MA_INVALID_ARGS;
    }

    if (!mdaopus_seek_to_pcm_frame(&pOpus->opus, frameIndex)) {
        if (!pOpus->opus.isSeekable && frameIndex < pOpus->opus.currentPCMFrame) {
            return MA_INVALID_OPERATION;    /* Not seekable. */
        }
        return MA_INVALID_ARGS;
    }

    return MA_SUCCESS;
}

MA_API ma_result ma_mdaopus_get_data_format(ma_mdaopus* pOpus, ma_format* pFormat, ma_uint32* pChannels, ma_uint32* pSampleRate, ma_channel* pChannelMap, size_t channelMapCap)
{
    /* Defaults for safety. */
    if (pFormat != NULL) {
        *pFormat = ma_format_unknown;
    }
    if (pChannels != NULL) {
        *pChannels = 0;
    }
    if (pSampleRate != NULL) {
        *pSampleRate = 0;
    }
    if (pChannelMap != NULL) {
        memset(pChannelMap, 0, sizeof(*pChannelMap) * channelMapCap);
    }

    if (pOpus == NULL) {
        return MA_INVALID_OPERATION;
    }

    if (pFormat != NULL) {
        *pFormat = pOpus->format;
    }
    if (pChannels != NULL) {
        *pChannels = pOpus->opus.channels;
    }
    if (pSampleRate != NULL) {
        *pSampleRate = pOpus->opus.sampleRate;
    }
    if (pChannelMap != NULL) {
        /* mda_opus outputs channels in the order defined by the Ogg Opus specification (the Vorbis order), but this backend remaps to the default order when it can. */
        ma_channel_map_init_standard(pOpus->reorderChannels ? ma_standard_channel_map_default : ma_standard_channel_map_vorbis, pChannelMap, channelMapCap, pOpus->opus.channels);
    }

    return MA_SUCCESS;
}

MA_API ma_result ma_mdaopus_get_cursor_in_pcm_frames(ma_mdaopus* pOpus, ma_uint64* pCursor)
{
    if (pCursor == NULL) {
        return MA_INVALID_ARGS;
    }

    *pCursor = 0;   /* Safety. */

    if (pOpus == NULL) {
        return MA_INVALID_ARGS;
    }

    *pCursor = pOpus->opus.currentPCMFrame;

    return MA_SUCCESS;
}

MA_API ma_result ma_mdaopus_get_length_in_pcm_frames(ma_mdaopus* pOpus, ma_uint64* pLength)
{
    if (pLength == NULL) {
        return MA_INVALID_ARGS;
    }

    *pLength = 0;   /* Safety. */

    if (pOpus == NULL) {
        return MA_INVALID_ARGS;
    }

    *pLength = mdaopus_get_pcm_frame_count(&pOpus->opus);   /* 0 if unknown (not seekable). */

    return MA_SUCCESS;
}


/* Decoding backend vtable. */
#if defined(MA_MDAOPUS_DEV_0_12)
static void ma_decoding_backend_info__mdaopus(void* pUserData, ma_decoding_backend_info* pInfo)
{
    (void)pUserData;

    pInfo->pName          = "Opus";
    pInfo->pLibraryName   = "mda_opus";
    pInfo->pVendor        = "mda_opus";
    pInfo->encodingFormat = ma_encoding_format_opus;
}
#endif

static ma_result ma_decoding_backend_init__mdaopus(void* pUserData, ma_read_proc onRead, ma_seek_proc onSeek, ma_tell_proc onTell, void* pReadSeekTellUserData, const ma_decoding_backend_config* pConfig, const ma_allocation_callbacks* pAllocationCallbacks, ma_data_source** ppBackend)
{
    ma_result result;
    ma_mdaopus* pOpus;

    (void)pUserData;

    pOpus = (ma_mdaopus*)ma_malloc(sizeof(*pOpus), pAllocationCallbacks);
    if (pOpus == NULL) {
        return MA_OUT_OF_MEMORY;
    }

    result = ma_mdaopus_init(onRead, onSeek, onTell, pReadSeekTellUserData, pConfig, pAllocationCallbacks, pOpus);
    if (result != MA_SUCCESS) {
        ma_free(pOpus, pAllocationCallbacks);
        return result;
    }

    *ppBackend = pOpus;

    return MA_SUCCESS;
}

#if !defined(MA_MDAOPUS_DEV_0_12)
static ma_result ma_decoding_backend_init_file__mdaopus(void* pUserData, const char* pFilePath, const ma_decoding_backend_config* pConfig, const ma_allocation_callbacks* pAllocationCallbacks, ma_data_source** ppBackend)
{
    ma_result result;
    ma_mdaopus* pOpus;

    (void)pUserData;

    pOpus = (ma_mdaopus*)ma_malloc(sizeof(*pOpus), pAllocationCallbacks);
    if (pOpus == NULL) {
        return MA_OUT_OF_MEMORY;
    }

    result = ma_mdaopus_init_file(pFilePath, pConfig, pAllocationCallbacks, pOpus);
    if (result != MA_SUCCESS) {
        ma_free(pOpus, pAllocationCallbacks);
        return result;
    }

    *ppBackend = pOpus;

    return MA_SUCCESS;
}

static ma_result ma_decoding_backend_init_file_w__mdaopus(void* pUserData, const wchar_t* pFilePath, const ma_decoding_backend_config* pConfig, const ma_allocation_callbacks* pAllocationCallbacks, ma_data_source** ppBackend)
{
    ma_result result;
    ma_mdaopus* pOpus;

    (void)pUserData;

    pOpus = (ma_mdaopus*)ma_malloc(sizeof(*pOpus), pAllocationCallbacks);
    if (pOpus == NULL) {
        return MA_OUT_OF_MEMORY;
    }

    result = ma_mdaopus_init_file_w(pFilePath, pConfig, pAllocationCallbacks, pOpus);
    if (result != MA_SUCCESS) {
        ma_free(pOpus, pAllocationCallbacks);
        return result;
    }

    *ppBackend = pOpus;

    return MA_SUCCESS;
}
#endif

static ma_result ma_decoding_backend_init_memory__mdaopus(void* pUserData, const void* pData, size_t dataSize, const ma_decoding_backend_config* pConfig, const ma_allocation_callbacks* pAllocationCallbacks, ma_data_source** ppBackend)
{
    ma_result result;
    ma_mdaopus* pOpus;

    (void)pUserData;

    pOpus = (ma_mdaopus*)ma_malloc(sizeof(*pOpus), pAllocationCallbacks);
    if (pOpus == NULL) {
        return MA_OUT_OF_MEMORY;
    }

    result = ma_mdaopus_init_memory(pData, dataSize, pConfig, pAllocationCallbacks, pOpus);
    if (result != MA_SUCCESS) {
        ma_free(pOpus, pAllocationCallbacks);
        return result;
    }

    *ppBackend = pOpus;

    return MA_SUCCESS;
}

static void ma_decoding_backend_uninit__mdaopus(void* pUserData, ma_data_source* pBackend, const ma_allocation_callbacks* pAllocationCallbacks)
{
    ma_mdaopus* pOpus = (ma_mdaopus*)pBackend;

    (void)pUserData;

    ma_mdaopus_uninit(pOpus, pAllocationCallbacks);
    ma_free(pOpus, pAllocationCallbacks);
}

static ma_decoding_backend_vtable ma_gDecodingBackendVTable_mdaopus =
{
#if defined(MA_MDAOPUS_DEV_0_12)
    ma_decoding_backend_info__mdaopus,
    ma_decoding_backend_init__mdaopus,
    ma_decoding_backend_init_memory__mdaopus,
    ma_decoding_backend_uninit__mdaopus
#else
    ma_decoding_backend_init__mdaopus,
    ma_decoding_backend_init_file__mdaopus,
    ma_decoding_backend_init_file_w__mdaopus,
    ma_decoding_backend_init_memory__mdaopus,
    ma_decoding_backend_uninit__mdaopus
#endif
};

ma_decoding_backend_vtable* ma_decoding_backend_mdaopus = &ma_gDecodingBackendVTable_mdaopus;

#endif  /* miniaudio_mdaopus_c */
#endif  /* MINIAUDIO_IMPLEMENTATION || MA_IMPLEMENTATION */
