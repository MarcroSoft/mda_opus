# mda_opus

A single file, public domain (or MIT-0) Opus audio decoder in C, in the style of
[dr_libs](https://github.com/mackron/dr_libs). It implements RFC 6716 (Opus), the decoder updates of RFC 8251 and
RFC 7845 (Ogg Opus) without any dependency on libopus.

```c
#define MDA_OPUS_IMPLEMENTATION
#include "mda_opus.h"

mdaopus opus;
if (mdaopus_init_file(&opus, "song.opus", NULL) != MDAOPUS_SUCCESS) { /* error */ }
float* pSamples = malloc(opus.totalPCMFrameCount * opus.channels * sizeof(float));
mdaopus_read_pcm_frames_f32(&opus, opus.totalPCMFrameCount, pSamples);
mdaopus_uninit(&opus);
```

See the top of `mda_opus.h` for the full documentation. Both a high level Ogg Opus file API (with seeking, pre-skip,
output gain, end trimming and multistream/surround support) and a low level per-packet API are provided. Output is
always 48 kHz, as 32-bit float or 16-bit integer.

## Provenance and license

The decoder was written from the text of RFC 6716, RFC 8251 and RFC 7845. No code from the reference implementation
in RFC 6716 Appendix A or from libopus was used, so the file carries no BSD license text and is offered as public
domain or MIT-0, your choice.

- All codec tables are transcribed from the tables printed in the RFC by `tools/gen_tables_from_rfc.py`, which parses
  the RFC text itself. The RFC grants the right to make derivative works from its text.
- A few CELT constants are not printed in the RFC, which instead tells implementations to share them with the
  reference decoder (the Laplace model of the coarse energy, the inter-frame energy prediction coefficients, the
  per-band mean energies, the PVQ codebook cost table, the allocation caps and the Hadamard sequency order). These
  are reproduced as plain numbers and are marked as such in the header.
- Where the RFC prose leaves normative behaviour to the reference decoder (mainly the Laplace coder and the details of
  the CELT bit allocation and split decoding), the behaviour was established by black-box testing against the output
  of the reference decoder, not by reading its code.
- The SILK resampler is non-normative, but the conformance test (`opus_compare`) needs the output to line up with the
  reference decoder to within a sample or two, and the reference resampler's group delay is not flat. Its filters are
  therefore least-squares fits to the response of the reference decoder's resampler, measured from the outside by
  sending an impulse through it (`tools/measure_reference_resampler.c`, `tools/reference_resampler_response_*.txt`,
  `tools/design_resampler.py`). No code or coefficient tables of the reference were used.
- The packet loss concealment, which the specification leaves to the implementation, is mda_opus' own design.

## miniaudio

`extras/miniaudio_mdaopus.h` is a [miniaudio](https://miniaud.io) decoding backend. Plug it into `ma_decoder` and
`.opus` files open exactly like the built-in WAV, FLAC and MP3 formats (and therefore also through `ma_engine` and
`ma_resource_manager`):

```c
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
ma_decoder_init_file("song.opus", &config, &decoder);
```

The backend also works with miniaudio's `dev-0.12` branch, whose data source and decoding backend interfaces are
different; it detects which one it is compiled against. In `dev-0.12` the list goes in `ppBackendVTables` and
`backendCount` and replaces the built-in decoders, so list the ones you want after `ma_decoding_backend_mdaopus`.
Anything that doesn't start with an Ogg page is rejected after its first 27 bytes, so putting mda_opus first does not
slow down other formats, and an endless non-Ogg stream such as MP3 internet radio is handed on at once.

`tests/mda_opus_play.c` is a small player built on this. It plays any file miniaudio or mda_opus can open:

```
clang -O2 -o mda_opus_play tests/mda_opus_play.c
./mda_opus_play song.opus              # also .flac, .mp3, .wav
./mda_opus_play song.opus --seek 30    # start 30 seconds in
./mda_opus_play song.opus --null       # no sound card needed (miniaudio null backend)
```

A copy of miniaudio (v0.11.22) is included in `external/miniaudio/` for the test program.

## Layout

- `mda_opus.h` - the library.
- `extras/miniaudio_mdaopus.h` - the miniaudio decoding backend (requires miniaudio.h and mda_opus.h to be included first).
- `tools/gen_tables_from_rfc.py` - regenerates the codec tables from the text of RFC 6716.
- `tools/design_resampler.py` - regenerates the SILK resampler filters from the measured response of the reference
  resampler (`tools/reference_resampler_response_{nb,mb,wb}.txt`, produced by `tools/measure_reference_resampler.c`
  built against the reference implementation).
- `tests/mda_opus_play.c` - plays a file on the default audio device through miniaudio.
- `tests/mda_opus_decode.c` - decodes an Ogg Opus file to a float WAV file. Optionally writes the final range decoder
  state of each packet, which can be compared against `opusdec --save-range` to verify bit-exact bitstream parsing.
- `tests/mda_opus_seek_test.c` - exercises seeking, the memory API, the 16-bit output path and the convenience
  "open and read" helpers.
- `tests/verify.py` - end-to-end verification against the reference decoder (needs opus-tools, optionally ffmpeg).

Build the tests with any C compiler, for example:

```
clang -O2 -o mda_opus_decode tests/mda_opus_decode.c
clang -O2 -o mda_opus_seek_test tests/mda_opus_seek_test.c
clang -O2 -o mda_opus_play tests/mda_opus_play.c
```

## Verification

Conformance was tested with the official Opus test vectors and the `opus_compare` tool of RFC 6716 (a decoder passes a
vector when the quality metric is at least 0 %; the reference decoder itself scores 100 %). The twelve vectors of
RFC 8251 (`opus_newvectors`) all pass, decoded both to stereo and to mono:

| vector | content | stereo | mono |
|---|---|---|---|
| 01 | CELT, fullband, all frame sizes | 99.9 % | 98.4 % |
| 02 | SILK narrowband | 90.7 % | 90.7 % |
| 03 | SILK mediumband | 80.1 % | 79.9 % |
| 04 | SILK wideband | 87.3 % | 87.0 % |
| 05 | Hybrid, super-wideband | 73.2 % | 72.9 % |
| 06 | Hybrid, fullband | 68.6 % | 68.4 % |
| 07 | CELT, fullband | 99.9 % | 98.1 % |
| 08 | CELT, all bandwidths and frame sizes | 97.3 % | 96.5 % |
| 09 | CELT with SILK start, mode switching | 96.3 % | 96.5 % |
| 10 | CELT and Hybrid switching with redundancy | 87.7 % | 95.9 % |
| 11 | CELT, fullband, 20 ms | 99.8 % | 98.4 % |
| 12 | SILK bandwidth switching and Hybrid | 87.3 % | 87.3 % |

Of the original RFC 6716 vectors (`opus_testvectors`) the same nine pass with the same scores; 05, 06 and 12 fail
because their reference output predates the hybrid folding change of RFC 8251, which mda_opus implements (RFC 8251
Section 11: an implementation is compliant when it passes either set). The final range decoder state matches the
encoder's value stored in the vector files for every packet of every vector, which proves that the bitstream parsing
(range decoder, SILK parameters, CELT allocation and shapes) is bit-exact.

CELT content matches the reference output to roughly 100 to 160 dB SNR. SILK content uses the floating point synthesis
described in RFC 6716 Section 4.2.7.9, which the specification allows to differ from the fixed-point reference, and
matches to roughly 40 to 50 dB; the long-term predictor amplifies the last few bits of difference in voiced speech,
which is what keeps the SILK and Hybrid vectors below 90 %. The decoder was also verified against libopus 1.6.1 (via
`opusdec`) with `tests/verify.py` on streams covering every mode, bandwidth and frame size, mono/stereo/5.1,
multi-frame packets, FEC and DTX. Packet loss concealment was exercised with simulated losses under
AddressSanitizer. The header compiles cleanly as C89, C99 and C++ with clang and GCC.

## Credits

Thanks to the Xiph.Org Foundation and everyone who built Opus, and to the authors of RFC 6716 (Jean-Marc Valin, Koen
Vos and Timothy B. Terriberry), RFC 8251 (Jean-Marc Valin and Koen Vos) and RFC 7845 (Timothy B. Terriberry, Ron Lee
and Ralph Giles), which this decoder was written from. The official test vectors and `opus_compare` are what it was
checked against.

Thanks to David Reid (mackron) for [dr_libs](https://github.com/mackron/dr_libs), whose style mda_opus follows. The
scaffolding of `mda_opus.h` - the sized types, the allocation and I/O callbacks, the result codes and the outline of
the init functions - comes from the unreleased dr_opus on the `opus` branch of dr_libs. The decoder itself is new,
and he is not responsible for it: report problems with it to MarcroSoft, not to him.

mda_opus was written by MarcroSoft together with Claude (Anthropic).
