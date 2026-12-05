/* Measures the impulse response of the RFC 6716 reference decoder's SILK resampler (8, 12 and 16 kHz to 48 kHz)
   through its public entry points, as a black box. Build against the silk/ directory of the reference tarball:
     cc -I<ref>/silk -I<ref>/celt -I<ref>/include measure_reference_resampler.c <ref>/silk/resampler*.c -o measure_reference_resampler
   Writes one text file per bandwidth: a header line "fs R n0 amplitude first" followed by the 48 kHz output samples
   from output index "first" (shortly before the impulse) to 60 input samples after it; everything else is zero. */
#include <stdio.h>
#include <string.h>
#include "SigProc_FIX.h"

int main(int argc, char** argv)
{
    const int fs[3] = { 8000, 12000, 16000 };
    const char* names[3] = { "nb", "mb", "wb" };
    const char* dir = (argc > 1) ? argv[1] : ".";
    int b;
    for (b = 0; b < 3; b += 1) {
        silk_resampler_state_struct S;
        opus_int16 in[160];
        opus_int16 out[160 * 6];
        int R = 48000 / fs[b];
        int blocks = 12, i, n0 = 200, amp = 16000;
        char path[512];
        FILE* f;
        sprintf(path, "%s/reference_resampler_response_%s.txt", dir, names[b]);
        f = fopen(path, "w");
        memset(&S, 0, sizeof(S));
        silk_resampler_init(&S, fs[b], 48000, 0);
        fprintf(f, "%d %d %d %d %d", fs[b], R, n0, amp, (n0 - 2) * R);
        fputc(10, f);
        for (i = 0; i < blocks; i += 1) {
            int k;
            memset(in, 0, sizeof(in));
            if (n0 >= i * 160 && n0 < (i + 1) * 160) in[n0 - i * 160] = (opus_int16)amp;
            silk_resampler(&S, out, in, 160);
            for (k = 0; k < 160 * R; k += 1) {
                int m = i * 160 * R + k;
                if (m < (n0 - 2) * R || m >= (n0 + 60) * R) continue;
                fprintf(f, "%d", out[k]);
                fputc(10, f);
            }
        }
        fclose(f);
    }
    return 0;
}
