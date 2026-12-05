/*
Simple test program for mda_opus. Decodes an Ogg Opus file to a 32-bit float WAV file and optionally writes the final range decoder
values of each packet to a file for comparison against the reference decoder (opusdec --save-range).

Usage: mda_opus_decode input.opus output.wav [range_output.txt]
*/
#define MDA_OPUS_IMPLEMENTATION
#include "../mda_opus.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void write_u32(FILE* f, mdaopus_uint32 v) { mdaopus_uint8 b[4] = { (mdaopus_uint8)v, (mdaopus_uint8)(v >> 8), (mdaopus_uint8)(v >> 16), (mdaopus_uint8)(v >> 24) }; fwrite(b, 1, 4, f); }
static void write_u16(FILE* f, mdaopus_uint16 v) { mdaopus_uint8 b[2] = { (mdaopus_uint8)v, (mdaopus_uint8)(v >> 8) }; fwrite(b, 1, 2, f); }

int main(int argc, char** argv)
{
    mdaopus opus;
    mdaopus_result result;
    FILE* pOut;
    FILE* pRange = NULL;
    mdaopus_uint64 totalFrames = 0;
    float* pBuffer;
    const mdaopus_uint32 chunkFrames = 4096;

    if (argc < 3) {
        printf("Usage: mda_opus_decode input.opus output.wav [range_output.txt]\n");
        return 1;
    }

    result = mdaopus_init_file(&opus, argv[1], NULL);
    if (result != MDAOPUS_SUCCESS) {
        printf("Failed to open %s: %s\n", argv[1], mdaopus_result_description(result));
        return 1;
    }

    printf("channels=%u sampleRate=%u inputSampleRate=%u preSkip=%u gainQ8=%d mappingFamily=%u streams=%u coupled=%u totalPCMFrameCount=%llu\n",
        opus.channels, opus.sampleRate, opus.inputSampleRate, opus.preSkip, opus.outputGainQ8, opus.mappingFamily, opus.streamCount, opus.coupledStreamCount, (unsigned long long)opus.totalPCMFrameCount);

    pOut = fopen(argv[2], "wb");
    if (pOut == NULL) {
        printf("Failed to open output.\n");
        return 1;
    }

    if (argc >= 4) {
        pRange = fopen(argv[3], "w");
    }

    /* WAV header, patched at the end. */
    fwrite("RIFF", 1, 4, pOut); write_u32(pOut, 0); fwrite("WAVE", 1, 4, pOut);
    fwrite("fmt ", 1, 4, pOut); write_u32(pOut, 16); write_u16(pOut, 3); write_u16(pOut, (mdaopus_uint16)opus.channels); write_u32(pOut, opus.sampleRate);
    write_u32(pOut, opus.sampleRate * opus.channels * 4); write_u16(pOut, (mdaopus_uint16)(opus.channels * 4)); write_u16(pOut, 32);
    fwrite("data", 1, 4, pOut); write_u32(pOut, 0);

    pBuffer = (float*)malloc(chunkFrames * opus.channels * sizeof(float));

    if (pRange != NULL) {
        /* Decode packet by packet so we can report the range value of each. We do this by reading exactly one packet's worth at a time. */
        for (;;) {
            mdaopus_uint64 framesRead;
            /* Force a decode of the next packet by reading when the cache is empty. */
            if (opus.pcmCacheReadPos >= opus.pcmCacheCount) {
                mdaopus_uint32 before = opus.pcmCacheCount;
                framesRead = mdaopus_read_pcm_frames_f32(&opus, 1, pBuffer);
                (void)before;
                if (framesRead == 0) {
                    break;
                }
                /* One value per Opus stream, in the same order opusdec prints them for multistream files. */
                {
                    mdaopus_uint32 s;
                    for (s = 0; s < opus.streamCount; s++) {
                        fprintf(pRange, "%s%u", (s > 0) ? ", " : "", mdaopus_stream_get_final_range(&opus.pStreams[s]));
                    }
                    fprintf(pRange, "\n");
                }
                fwrite(pBuffer, sizeof(float), (size_t)(framesRead * opus.channels), pOut);
                totalFrames += framesRead;
            }
            framesRead = mdaopus_read_pcm_frames_f32(&opus, opus.pcmCacheCount - opus.pcmCacheReadPos, pBuffer);
            if (framesRead == 0) {
                break;
            }
            fwrite(pBuffer, sizeof(float), (size_t)(framesRead * opus.channels), pOut);
            totalFrames += framesRead;
        }
    } else {
        for (;;) {
            mdaopus_uint64 framesRead = mdaopus_read_pcm_frames_f32(&opus, chunkFrames, pBuffer);
            if (framesRead == 0) {
                break;
            }
            fwrite(pBuffer, sizeof(float), (size_t)(framesRead * opus.channels), pOut);
            totalFrames += framesRead;
        }
    }

    /* Patch sizes. */
    {
        mdaopus_uint32 dataSize = (mdaopus_uint32)(totalFrames * opus.channels * 4);
        fseek(pOut, 4, SEEK_SET);  write_u32(pOut, 36 + dataSize);
        fseek(pOut, 40, SEEK_SET); write_u32(pOut, dataSize);
    }

    printf("Decoded %llu PCM frames.\n", (unsigned long long)totalFrames);

    fclose(pOut);
    if (pRange) fclose(pRange);
    free(pBuffer);
    mdaopus_uninit(&opus);
    return 0;
}
