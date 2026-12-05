"""
End-to-end verification of mda_opus against the reference decoder.

Generates synthetic test signals, encodes them with opusenc and (if available) ffmpeg/libopus in a range of modes,
decodes each file with both opusdec (--float, --save-range) and the mda_opus_decode test program, and compares the
output sample by sample as well as the final range decoder state of every packet.

Requirements: python 3, opusenc, opusdec (opus-tools), optionally ffmpeg with libopus, and a C compiler to build
tests/mda_opus_decode.c (pass the path of the built executable).

Usage: python verify.py <mda_opus_decode executable> [work_dir]
"""
import math
import os
import random
import re
import shutil
import struct
import subprocess
import sys


def write_wav(path, channels, data, sr=48000):
    n = len(data[0])
    with open(path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 36 + n * channels * 2) + b'WAVE')
        f.write(b'fmt ' + struct.pack('<IHHIIHH', 16, 1, channels, sr, sr * channels * 2, channels * 2, 16))
        f.write(b'data' + struct.pack('<I', n * channels * 2))
        out = bytearray()
        for i in range(n):
            for c in range(channels):
                v = max(-1.0, min(1.0, data[c][i]))
                out += struct.pack('<h', int(round(v * 32767)))
        f.write(out)


def make_signals(work, seconds=4):
    sr = 48000
    n = sr * seconds
    random.seed(1)
    left = [0.0] * n
    right = [0.0] * n
    y1 = [0.0, 0.0]
    y2 = [0.0, 0.0]
    phase = 0.0

    def resonator(x, st, freq, bw=80):
        r = math.exp(-math.pi * bw / sr)
        c = 2 * r * math.cos(2 * math.pi * freq / sr)
        y = x + c * st[0] - r * r * st[1]
        st[1] = st[0]
        st[0] = y
        return y

    for i in range(n):
        t = i / sr
        f0 = 110 + 40 * math.sin(2 * math.pi * 0.7 * t) + 30 * math.sin(2 * math.pi * 2.3 * t)
        phase += f0 / sr
        exc = 0.0
        if phase >= 1.0:
            phase -= 1.0
            exc = 1.0
        if math.sin(2 * math.pi * 0.9 * t) <= -0.3:
            exc = (random.random() * 2 - 1) * 0.3
        env = 0.5 + 0.5 * math.sin(2 * math.pi * 1.7 * t)
        s = resonator(exc, y1, 500 + 300 * math.sin(2 * math.pi * 0.4 * t)) * 0.4 + resonator(exc, y2, 1500 + 700 * math.sin(2 * math.pi * 0.3 * t + 1)) * 0.25
        s *= env * 0.25
        hf = 0.05 * math.sin(2 * math.pi * (6000 + 3000 * math.sin(2 * math.pi * 0.2 * t)) * t) * env
        left[i] = s + hf
        right[i] = 0.8 * s - hf + 0.03 * math.sin(2 * math.pi * 440 * t)
    write_wav(os.path.join(work, 'speech_st.wav'), 2, [left, right])
    write_wav(os.path.join(work, 'speech_mono.wav'), 1, [left])

    music = [0.0] * n
    music2 = [0.0] * n
    for i in range(n):
        t = i / sr
        s = 0.0
        for k, f in enumerate([220, 277.18, 329.63, 440, 554.37]):
            s += 0.12 * math.sin(2 * math.pi * f * t * (1 + 0.0003 * k)) * (0.6 + 0.4 * math.sin(2 * math.pi * (0.5 + 0.3 * k) * t))
        if (i % (sr // 2)) < 200:
            s += 0.6 * (1 - (i % (sr // 2)) / 200.0) * (random.random() * 2 - 1)
        s += 0.02 * (random.random() * 2 - 1)
        music[i] = s
        music2[i] = s * 0.7 + 0.1 * math.sin(2 * math.pi * 1234 * t) + 0.02 * (random.random() * 2 - 1)
    write_wav(os.path.join(work, 'music_st.wav'), 2, [music, music2])

    six = []
    for c in range(6):
        f = 220 * (1.25 ** c)
        ch = []
        for i in range(n):
            t = i / sr
            env = 0.5 + 0.5 * math.sin(2 * math.pi * (0.3 + 0.2 * c) * t)
            ch.append(0.3 * env * math.sin(2 * math.pi * f * t) + 0.05 * (random.random() * 2 - 1))
        six.append(ch)
    write_wav(os.path.join(work, 'six.wav'), 6, six)


ENCODES = [
    # (name, tool, input, args)
    ('celt_fb_st_96k', 'opusenc', 'speech_st.wav', ['--bitrate', '96', '--music']),
    ('celt_fb_st_128k', 'opusenc', 'music_st.wav', ['--bitrate', '128', '--music']),
    ('celt_2_5ms', 'opusenc', 'music_st.wav', ['--bitrate', '48', '--framesize', '2.5']),
    ('celt_10ms', 'opusenc', 'music_st.wav', ['--bitrate', '64', '--framesize', '10', '--music']),
    ('hyb_fb_st_32k', 'opusenc', 'speech_st.wav', ['--bitrate', '32', '--speech']),
    ('hyb_fb_mono_28k', 'opusenc', 'speech_mono.wav', ['--bitrate', '28', '--speech']),
    ('hyb_60ms', 'opusenc', 'speech_mono.wav', ['--bitrate', '40', '--framesize', '60', '--speech']),
    ('hyb_40ms_st', 'opusenc', 'speech_st.wav', ['--bitrate', '16', '--framesize', '40', '--speech']),
    ('hyb_10ms_st', 'opusenc', 'speech_st.wav', ['--bitrate', '20', '--framesize', '10', '--speech']),
    ('surround_51', 'opusenc', 'six.wav', ['--bitrate', '192']),
    ('silk_wb_mono', 'ffmpeg', 'speech_mono.wav', ['-application', 'voip', '-b:a', '16k', '-cutoff', '8000']),
    ('silk_mb_st', 'ffmpeg', 'speech_st.wav', ['-application', 'voip', '-b:a', '24k', '-cutoff', '6000']),
    ('silk_nb_mono_10ms', 'ffmpeg', 'speech_mono.wav', ['-application', 'voip', '-b:a', '8k', '-cutoff', '4000', '-frame_duration', '10']),
    ('silk_nb_st_60ms', 'ffmpeg', 'speech_st.wav', ['-application', 'voip', '-b:a', '14k', '-cutoff', '4000', '-frame_duration', '60']),
    ('silk_wb_st_40ms', 'ffmpeg', 'speech_st.wav', ['-application', 'voip', '-b:a', '20k', '-cutoff', '8000', '-frame_duration', '40']),
    ('silk_nb_cbr', 'ffmpeg', 'speech_mono.wav', ['-application', 'voip', '-b:a', '10k', '-cutoff', '4000', '-vbr', 'off']),
    ('silk_fec', 'ffmpeg', 'speech_mono.wav', ['-application', 'voip', '-b:a', '16k', '-fec', '1', '-packet_loss', '20']),
    ('silk_dtx', 'ffmpeg', 'speech_mono.wav', ['-application', 'voip', '-b:a', '20k', '-dtx', '1']),
    ('hyb_swb_st', 'ffmpeg', 'speech_st.wav', ['-application', 'voip', '-b:a', '36k', '-cutoff', '12000']),
    ('celt_nb_st', 'ffmpeg', 'music_st.wav', ['-application', 'audio', '-b:a', '24k', '-cutoff', '4000']),
    ('celt_5ms', 'ffmpeg', 'music_st.wav', ['-application', 'lowdelay', '-b:a', '64k', '-frame_duration', '5']),
]


# Variants that contain no SILK frames at all. (celt_nb_st is encoded by ffmpeg with a 4 kHz cutoff and starts out in
# SILK mode before switching to CELT, so it is judged like the SILK streams.)
CELT_ONLY = {'celt_fb_st_96k', 'celt_fb_st_128k', 'celt_2_5ms', 'celt_10ms', 'surround_51', 'celt_5ms'}


def read_wav(path):
    d = open(path, 'rb').read()
    pos = 12
    fmt = None
    data = None
    while pos + 8 <= len(d):
        cid = d[pos:pos + 4]
        sz = struct.unpack('<I', d[pos + 4:pos + 8])[0]
        body = d[pos + 8:pos + 8 + sz]
        if cid == b'fmt ':
            fmt = struct.unpack('<HHIIHH', body[:16])
        elif cid == b'data':
            data = body
        pos += 8 + sz + (sz & 1)
    channels = fmt[1]
    n = len(data) // 4
    return channels, struct.unpack('<%df' % n, data[:n * 4])


def compare(mine, ref, mine_rng, ref_rng, celt_only):
    ch1, s1 = read_wav(mine)
    ch2, s2 = read_wav(ref)
    n1 = len(s1) // ch1
    n2 = len(s2) // ch2
    if ch1 != ch2 or n1 != n2:
        return 'FAIL (channels %d/%d frames %d/%d)' % (ch1, ch2, n1, n2)
    # mda_opus outputs the Ogg Opus (Vorbis) channel order; opusdec writes WAV order.
    perm = list(range(ch1))
    if ch1 == 6:
        perm = [0, 2, 1, 4, 5, 3]
    if ch1 == 8:
        perm = [0, 2, 1, 6, 7, 4, 5, 3]
    worst = float('inf')
    for c in range(ch1):
        num = 0.0
        den = 0.0
        for i in range(n1):
            e = s1[i * ch1 + c] - s2[i * ch2 + perm[c]]
            num += e * e
            den += s2[i * ch2 + perm[c]] ** 2
        snr = 10 * math.log10(den / num) if num > 0 else float('inf')
        worst = min(worst, snr)
    rng_info = ''
    mismatches = 0
    if mine_rng and ref_rng and os.path.exists(ref_rng):
        # Compare the range value of the last stream of every packet (for single stream files there is only one).
        mine_vals = [int(l.split(',')[-1]) for l in open(mine_rng) if l.strip()]
        ref_vals = [int(m.group(1)) for m in (re.search(r'(\d+)\]\s*$', l) for l in open(ref_rng)) if m]
        # The test program only reports packets that produced output, so compare the tail where both exist.
        k = min(len(mine_vals), len(ref_vals))
        mismatches = sum(1 for a, b in zip(mine_vals[-k:], ref_vals[-k:]) if a != b)
        rng_info = ', range mismatches %d/%d' % (mismatches, k)
    # CELT-only streams must match the (floating point) reference almost exactly. Streams with SILK content use the
    # floating point synthesis of RFC 6716 Section 4.2.7.9 and a different resampler, so they are only expected to be
    # close; the real conformance criterion for those is the opus_compare tool. Range decoder mismatches always fail.
    verdict = 'OK' if worst > (100 if celt_only else 15) and not (mine_rng and ref_rng and os.path.exists(ref_rng) and mismatches > 0) else 'FAIL'
    return '%s (min SNR %s dB%s)' % (verdict, 'inf' if worst == float('inf') else '%.1f' % worst, rng_info)


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    decoder = os.path.abspath(sys.argv[1])
    work = os.path.abspath(sys.argv[2] if len(sys.argv) > 2 else 'verify_work')
    os.makedirs(work, exist_ok=True)
    have_ffmpeg = shutil.which('ffmpeg') is not None
    print('Generating test signals...')
    make_signals(work)
    failures = 0
    for name, tool, src, args in ENCODES:
        opus_path = os.path.join(work, name + '.opus')
        if tool == 'opusenc':
            cmd = ['opusenc', '--quiet'] + args + [os.path.join(work, src), opus_path]
        else:
            if not have_ffmpeg:
                print('%-20s skipped (no ffmpeg)' % name)
                continue
            cmd = ['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y', '-i', os.path.join(work, src), '-c:a', 'libopus'] + args + [opus_path]
        if subprocess.call(cmd) != 0:
            print('%-20s encode failed' % name)
            failures += 1
            continue
        ref_wav = os.path.join(work, name + '.ref.wav')
        ref_rng = os.path.join(work, name + '.ref.rng')
        subprocess.check_call(['opusdec', '--quiet', '--float', '--save-range', ref_rng, opus_path, ref_wav])
        my_wav = os.path.join(work, name + '.dr.wav')
        my_rng = os.path.join(work, name + '.dr.rng')
        if subprocess.call([decoder, opus_path, my_wav, my_rng], stdout=subprocess.DEVNULL) != 0:
            print('%-20s mda_opus decode failed' % name)
            failures += 1
            continue
        result = compare(my_wav, ref_wav, my_rng, ref_rng, name in CELT_ONLY)
        if result.startswith('FAIL'):
            failures += 1
        print('%-20s %s' % (name, result))
    print('PASSED' if failures == 0 else 'FAILED (%d)' % failures)
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
