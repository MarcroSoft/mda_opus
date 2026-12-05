/*
Plays an audio file through miniaudio using mda_opus as a custom decoding backend. Opus files are decoded by mda_opus;
WAV, FLAC and MP3 files are handled by miniaudio's built-in decoders, so the same program plays all of them.

Usage: mda_opus_play <file> [--null] [--s16] [--seek <seconds>]

  --null   Use miniaudio's null backend (no sound). Useful for testing without an audio device.
  --s16    Ask the decoder for 16-bit output instead of 32-bit float.
  --seek   Start playback at the given position.

Build (from the project root):

  clang -O2 -o mda_opus_play tests/mda_opus_play.c
  gcc   -O2 -o mda_opus_play tests/mda_opus_play.c -lpthread -lm -ldl
*/
#define MINIAUDIO_IMPLEMENTATION
#include "../external/miniaudio/miniaudio.h"

#define MDA_OPUS_IMPLEMENTATION
#include "../mda_opus.h"

#include "../extras/miniaudio_mdaopus.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct
{
    ma_decoder decoder;
    MA_ATOMIC(4, ma_bool32) atEnd;
} player_state;

static void data_callback(ma_device* pDevice, void* pOutput, const void* pInput, ma_uint32 frameCount)
{
    player_state* pState = (player_state*)pDevice->pUserData;
    ma_uint64 framesRead = 0;
    ma_result result;

    result = ma_decoder_read_pcm_frames(&pState->decoder, pOutput, frameCount, &framesRead);
    if (result != MA_SUCCESS || framesRead < frameCount) {
        /* The remainder of the buffer must be silence. */
        ma_silence_pcm_frames(ma_offset_pcm_frames_ptr(pOutput, framesRead, pDevice->playback.format, pDevice->playback.channels), frameCount - framesRead, pDevice->playback.format, pDevice->playback.channels);
        ma_atomic_exchange_32(&pState->atEnd, MA_TRUE);
    }

    (void)pInput;
}

static const char* format_to_string(ma_format format)
{
    switch (format) {
        case ma_format_u8:  return "u8";
        case ma_format_s16: return "s16";
        case ma_format_s24: return "s24";
        case ma_format_s32: return "s32";
        case ma_format_f32: return "f32";
        default: return "unknown";
    }
}

int main(int argc, char** argv)
{
    const char* pFilePath = NULL;
    ma_bool32 useNullBackend = MA_FALSE;
    ma_bool32 useS16 = MA_FALSE;
    double seekSeconds = 0;
    int i;
    ma_result result;
    ma_decoding_backend_vtable* pCustomBackendVTables[1];
    ma_decoder_config decoderConfig;
    ma_context context;
    ma_device_config deviceConfig;
    ma_device device;
    player_state state;
    ma_uint64 lengthInFrames = 0;
    ma_uint64 cursor;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--null") == 0) {
            useNullBackend = MA_TRUE;
        } else if (strcmp(argv[i], "--s16") == 0) {
            useS16 = MA_TRUE;
        } else if (strcmp(argv[i], "--seek") == 0 && i + 1 < argc) {
            seekSeconds = atof(argv[++i]);
        } else {
            pFilePath = argv[i];
        }
    }

    if (pFilePath == NULL) {
        printf("Usage: mda_opus_play <file> [--null] [--s16] [--seek <seconds>]\n");
        return 1;
    }

    /* Register mda_opus as a custom decoding backend. It is tried first and the built-in WAV/FLAC/MP3 decoders are used as fallbacks. */
    pCustomBackendVTables[0] = ma_decoding_backend_mdaopus;

    decoderConfig = ma_decoder_config_init(useS16 ? ma_format_s16 : ma_format_f32, 0, 0);  /* Keep the file's channel count and sample rate. */
    decoderConfig.ppCustomBackendVTables = pCustomBackendVTables;
    decoderConfig.customBackendCount     = ma_countof(pCustomBackendVTables);

    memset(&state, 0, sizeof(state));
    result = ma_decoder_init_file(pFilePath, &decoderConfig, &state.decoder);
    if (result != MA_SUCCESS) {
        printf("Failed to open \"%s\": %s\n", pFilePath, ma_result_description(result));
        return 1;
    }

    ma_decoder_get_length_in_pcm_frames(&state.decoder, &lengthInFrames);
    printf("%s\n", pFilePath);
    printf("  backend: %s\n", (state.decoder.pBackendVTable == ma_decoding_backend_mdaopus) ? "mda_opus" : "miniaudio built-in");
    printf("  format:  %s, %u channels, %u Hz\n", format_to_string(state.decoder.outputFormat), state.decoder.outputChannels, state.decoder.outputSampleRate);
    if (lengthInFrames > 0) {
        printf("  length:  %.2f seconds (%llu PCM frames)\n", (double)lengthInFrames / state.decoder.outputSampleRate, (unsigned long long)lengthInFrames);
    } else {
        printf("  length:  unknown\n");
    }

    if (seekSeconds > 0) {
        ma_uint64 targetFrame = (ma_uint64)(seekSeconds * state.decoder.outputSampleRate);
        result = ma_decoder_seek_to_pcm_frame(&state.decoder, targetFrame);
        if (result != MA_SUCCESS) {
            printf("Failed to seek: %s\n", ma_result_description(result));
            ma_decoder_uninit(&state.decoder);
            return 1;
        }
        printf("  seeked to %.2f seconds\n", seekSeconds);
    }

    /* Context. The null backend lets this program run on machines without an audio device (CI, servers). */
    {
        ma_backend backends[1];
        ma_backend* pBackends = NULL;
        ma_uint32 backendCount = 0;
        if (useNullBackend) {
            backends[0] = ma_backend_null;
            pBackends = backends;
            backendCount = 1;
        }
        result = ma_context_init(pBackends, backendCount, NULL, &context);
        if (result != MA_SUCCESS) {
            printf("Failed to initialize audio context: %s\n", ma_result_description(result));
            ma_decoder_uninit(&state.decoder);
            return 1;
        }
    }

    deviceConfig = ma_device_config_init(ma_device_type_playback);
    deviceConfig.playback.format   = state.decoder.outputFormat;
    deviceConfig.playback.channels = state.decoder.outputChannels;
    deviceConfig.sampleRate        = state.decoder.outputSampleRate;
    deviceConfig.dataCallback      = data_callback;
    deviceConfig.pUserData         = &state;

    result = ma_device_init(&context, &deviceConfig, &device);
    if (result != MA_SUCCESS) {
        printf("Failed to open playback device: %s\n", ma_result_description(result));
        ma_context_uninit(&context);
        ma_decoder_uninit(&state.decoder);
        return 1;
    }

    printf("  device:  %s (%s)\n", device.playback.name, ma_get_backend_name(context.backend));

    result = ma_device_start(&device);
    if (result != MA_SUCCESS) {
        printf("Failed to start playback device: %s\n", ma_result_description(result));
        ma_device_uninit(&device);
        ma_context_uninit(&context);
        ma_decoder_uninit(&state.decoder);
        return 1;
    }

    /* Wait until the whole file has been played, printing the position as we go. */
    while (ma_atomic_load_32(&state.atEnd) == MA_FALSE) {
        ma_decoder_get_cursor_in_pcm_frames(&state.decoder, &cursor);
        printf("\r  playing: %6.2f s", (double)cursor / state.decoder.outputSampleRate);
        fflush(stdout);
        ma_sleep(100);
    }
    printf("\r  done.             \n");

    ma_device_uninit(&device);
    ma_context_uninit(&context);
    ma_decoder_uninit(&state.decoder);

    return 0;
}
