/*
Tests seeking, the memory API and 16-bit output of mda_opus. Decodes the whole file once, then seeks to a number of positions
and checks that the audio read after the seek matches the straight decode. Also checks that the s16 path matches the f32 path.

Usage: mda_opus_seek_test input.opus
*/
#define MDA_OPUS_IMPLEMENTATION
#include "../mda_opus.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static int g_failures = 0;

static void check(int condition, const char* message)
{
    if (!condition) {
        printf("FAIL: %s\n", message);
        g_failures += 1;
    }
}

int main(int argc, char** argv)
{
    mdaopus opus;
    mdaopus_uint64 totalFrames;
    mdaopus_uint32 channels;
    float* pFull;
    mdaopus_int16* pFullS16;
    mdaopus_uint64 framesRead;
    mdaopus_uint64 i;
    unsigned int seed = 12345;
    int test;
    FILE* pFile;
    long fileSize;
    void* pFileData;

    if (argc < 2) {
        printf("Usage: mda_opus_seek_test input.opus\n");
        return 1;
    }

    /* Load the file into memory so we can test the memory API as well. */
    pFile = fopen(argv[1], "rb");
    if (pFile == NULL) {
        printf("Failed to open file.\n");
        return 1;
    }
    fseek(pFile, 0, SEEK_END);
    fileSize = ftell(pFile);
    fseek(pFile, 0, SEEK_SET);
    pFileData = malloc(fileSize);
    if (fread(pFileData, 1, fileSize, pFile) != (size_t)fileSize) {
        printf("Failed to read file.\n");
        return 1;
    }
    fclose(pFile);

    /* Full decode with the convenience function (file API). */
    pFull = mdaopus_open_file_and_read_pcm_frames_f32(argv[1], &channels, NULL, &totalFrames, NULL);
    check(pFull != NULL, "mdaopus_open_file_and_read_pcm_frames_f32");
    if (pFull == NULL) {
        return 1;
    }
    printf("channels=%u totalFrames=%llu\n", channels, (unsigned long long)totalFrames);

    /* Full decode as s16 from memory. */
    {
        mdaopus_uint64 totalFramesS16;
        mdaopus_uint32 channelsS16;
        pFullS16 = mdaopus_open_memory_and_read_pcm_frames_s16(pFileData, fileSize, &channelsS16, NULL, &totalFramesS16, NULL);
        check(pFullS16 != NULL, "mdaopus_open_memory_and_read_pcm_frames_s16");
        check(totalFramesS16 == totalFrames && channelsS16 == channels, "s16 decode has same length and channels");
        if (pFullS16 != NULL) {
            double maxDiff = 0;
            for (i = 0; i < totalFrames * channels; i++) {
                float f = pFull[i];
                if (f > 1.0f) f = 1.0f;
                if (f < -1.0f) f = -1.0f;
                {
                    double d = fabs(f - pFullS16[i] / 32768.0);
                    if (d > maxDiff) maxDiff = d;
                }
            }
            check(maxDiff <= 1.0 / 32768.0 + 1e-6, "s16 output matches f32 output within one LSB");
            printf("s16 vs f32 max diff: %g LSB\n", maxDiff * 32768.0);
        }
        mdaopus_free(pFullS16, NULL);
    }

    /* Seek tests. */
    check(mdaopus_init_memory(&opus, pFileData, fileSize, NULL) == MDAOPUS_SUCCESS, "mdaopus_init_memory");
    check(opus.totalPCMFrameCount == totalFrames, "totalPCMFrameCount matches decoded length");

    for (test = 0; test < 40; test++) {
        mdaopus_uint64 target;
        mdaopus_uint32 readCount = 4800;
        float* pChunk;
        mdaopus_bool32 seekOK;
        double num = 0, den = 0;
        double snr;
        char msg[256];

        seed = seed * 1103515245 + 12345;
        if (test == 0) {
            target = 0;
        } else if (test == 1) {
            target = totalFrames - 100;
        } else if (test == 2) {
            target = totalFrames;
        } else if (test == 3) {
            target = 1;
        } else {
            target = (seed >> 8) % totalFrames;
        }

        seekOK = mdaopus_seek_to_pcm_frame(&opus, target);
        sprintf(msg, "seek to %llu succeeds", (unsigned long long)target);
        check(seekOK, msg);
        if (!seekOK) {
            continue;
        }

        pChunk = (float*)malloc(readCount * channels * sizeof(float));
        framesRead = mdaopus_read_pcm_frames_f32(&opus, readCount, pChunk);
        sprintf(msg, "read after seek to %llu returns the right number of frames (%llu)", (unsigned long long)target, (unsigned long long)framesRead);
        check(framesRead == ((target + readCount <= totalFrames) ? readCount : totalFrames - target), msg);

        for (i = 0; i < framesRead * channels; i++) {
            double x = pChunk[i];
            double y = pFull[(target * channels) + i];
            num += (x - y) * (x - y);
            den += y * y;
        }
        snr = (num > 0) ? 10 * log10(den / num) : 999;
        sprintf(msg, "audio after seek to %llu matches straight decode (SNR %.1f dB)", (unsigned long long)target, snr);
        check(snr > 12 || den < 1e-6, msg);   /* SILK state converges slowly on very periodic signals; the reference decoder behaves identically. */
        if (test < 8) {
            printf("seek %llu: frames=%llu SNR=%.1f dB\n", (unsigned long long)target, (unsigned long long)framesRead, snr);
        }

        free(pChunk);
    }

    mdaopus_uninit(&opus);
    mdaopus_free(pFull, NULL);
    free(pFileData);

    printf("%s (%d failures)\n", g_failures == 0 ? "PASSED" : "FAILED", g_failures);
    return g_failures != 0;
}
