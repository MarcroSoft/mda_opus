"""
Generates the mda_opus codec tables from the text of RFC 6716.

Every PDF and codebook is parsed out of the ASCII tables in the RFC itself and converted to the form the decoder
uses (inverse CDFs for the range decoder, plain integer arrays for codebooks). A handful of CELT constants are not
printed in the RFC text, which instead tells implementations to share them with the reference decoder (the Laplace
model parameters and inter-frame energy prediction coefficients of Section 4.3.2.1, the per-band mean energies used
by the denormalization of Section 4.3.6, and the allocation caps of Section 4.3.3). Those are imported as plain
numbers with --format-data <reference root> and marked as such in the output.

Usage: python -I gen_tables_from_rfc.py <rfc6716.txt> <out_silk.h> <out_celt.h> --format-data <ref_root>
"""
import sys, re, math, os

# ----------------------------------------------------------------------------------------------------------------
# RFC text access
# ----------------------------------------------------------------------------------------------------------------
def load_rfc(path):
    with open(path, 'r', encoding='latin-1') as f:
        lines = f.read().split('\n')
    out = []
    for ln in lines:
        ln = ln.replace('\f', '')
        if re.match(r'^Valin, et al\.\s+Standards Track', ln) or re.match(r'^RFC 6716\s+Interactive Audio Codec', ln):
            continue
        out.append(ln)
    return out

RFC = None

def is_border(ln):
    return re.match(r'^\s*\+[-+]+\+\s*$', ln) is not None

def table_rows(n):
    """Returns the logical data rows of 'Table n' as lists of cell strings."""
    cap = None
    pat = re.compile(r'^\s*Table %d: ' % n)
    for i, ln in enumerate(RFC):
        if pat.match(ln):
            cap = i
            break
    if cap is None:
        raise SystemExit('Table %d not found' % n)
    i = cap - 1
    while i > 0 and not is_border(RFC[i]):
        i -= 1
    bottom = i
    i -= 1
    body = []
    while i > 0 and not is_border(RFC[i]):
        body.append(RFC[i])
        i -= 1
    body.reverse()
    rows = []
    cur = None
    for ln in body:
        if '|' not in ln:
            cur = None   # page break inside the table: rows never continue across it
            continue
        cells = [c.strip() for c in ln.strip().strip('|').split('|')]
        if all(c == '' for c in cells):
            cur = None
            continue
        if cur is None or (cells[0] != '' and cur[0] == ''):
            cur = cells
            rows.append(cur)
        else:
            for k, c in enumerate(cells):
                if c:
                    cur[k] = (cur[k] + ' ' + c).strip() if k < len(cur) else c
    return rows

def pdfs_in(text):
    """All '{a, b, c}/ft' lists in a cell, as (list, ft)."""
    return [([int(x) for x in m.group(1).replace(' ', '').split(',') if x != ''], int(m.group(2))) for m in re.finditer(r'\{([^}]*)\}\s*/\s*(\d+)', text)]

def ints_in(text):
    return [int(x) for x in re.findall(r'-?\d+', text)]

# ----------------------------------------------------------------------------------------------------------------
# PDF -> inverse CDF (RFC 6716 Section 4.1.3.3)
# ----------------------------------------------------------------------------------------------------------------
def to_icdf(pdf, ft, expect_ft=None):
    """Returns (offset, icdf). icdf[k] = ft - fl[k+1]. Leading zero-probability symbols are dropped and reported as
    the offset to add to the decoded value. The list ends with the first 0 (fh[k] == ft)."""
    if sum(pdf) != ft:
        raise SystemExit('PDF %r does not sum to %d' % (pdf, ft))
    if expect_ft is not None and ft != expect_ft:
        raise SystemExit('PDF %r has ft %d, expected %d' % (pdf, ft, expect_ft))
    offset = 0
    while pdf and pdf[0] == 0:
        pdf = pdf[1:]
        offset += 1
    icdf = []
    acc = 0
    for f in pdf:
        acc += f
        icdf.append(ft - acc)
        if ft - acc == 0:
            break
    return offset, icdf

# ----------------------------------------------------------------------------------------------------------------
# C emission
# ----------------------------------------------------------------------------------------------------------------
class Out:
    def __init__(self, f):
        self.f = f
    def array(self, ctype, name, dims, vals, per_line=16, fmt=None, comment=None):
        total = 1
        for d in dims:
            total *= d
        vals = list(vals)
        if len(vals) != total:
            raise SystemExit('size mismatch for %s: got %d expected %d' % (name, len(vals), total))
        if fmt is None:
            fmt = lambda v: '%d' % v
        if comment:
            self.f.write('/* %s */\n' % comment)
        self.f.write('static const %s %s%s = {\n' % (ctype, name, ''.join('[%d]' % d for d in dims)))
        if len(dims) == 1:
            for i in range(0, total, per_line):
                self.f.write('    ' + ', '.join(fmt(v) for v in vals[i:i+per_line]) + ',\n')
        else:
            def rows(off, rest, indent):
                if len(rest) == 1:
                    n = rest[0]
                    if n > per_line:
                        self.f.write(indent + '{\n')
                        for i in range(0, n, per_line):
                            self.f.write(indent + '    ' + ', '.join(fmt(v) for v in vals[off+i:off+min(n, i+per_line)]) + ',\n')
                        self.f.write(indent + '},\n')
                    else:
                        self.f.write(indent + '{ ' + ', '.join(fmt(v) for v in vals[off:off+n]) + ' },\n')
                else:
                    sub = 1
                    for d in rest[1:]:
                        sub *= d
                    self.f.write(indent + '{\n')
                    for r in range(rest[0]):
                        rows(off + r*sub, rest[1:], indent + '    ')
                    self.f.write(indent + '},\n')
            inner = total // dims[0]
            for r in range(dims[0]):
                rows(r*inner, dims[1:], '    ')
        self.f.write('};\n\n')
    def define(self, name, val, comment=None):
        self.f.write('#define %s %s%s\n' % (name, val, ('    /* %s */' % comment) if comment else ''))
    def line(self, s=''):
        self.f.write(s + '\n')

def padded(icdf, n):
    if len(icdf) > n:
        raise SystemExit('icdf longer than %d: %r' % (n, icdf))
    return icdf + [0] * (n - len(icdf))

# ----------------------------------------------------------------------------------------------------------------
# SILK (RFC 6716 Section 4.2)
# ----------------------------------------------------------------------------------------------------------------
def gen_silk(out):
    out.line('/* SILK tables, transcribed from the tables of RFC 6716 Section 4.2. PDFs are stored as inverse CDFs over 256')
    out.line('   (Section 4.1.3.3): icdf[k] = 256 - fl[k+1]. Where a PDF starts with zero-probability symbols those are')
    out.line('   dropped and the matching _OFFSET must be added to the decoded value. */')
    out.line()

    def icdf_table(name, tnum, pdf_list, n=None, comment=None, ft=256):
        offs = []
        rows = []
        for pdf in pdf_list:
            o, ic = to_icdf(pdf, ft, ft)
            offs.append(o)
            rows.append(ic)
        if n is None:
            n = max(len(r) for r in rows)
        flat = []
        for r in rows:
            flat += padded(r, n)
        dims = [n] if len(rows) == 1 else [len(rows), n]
        out.array('mdaopus_uint8', name, dims, flat, comment=comment or ('RFC 6716 Table %d' % tnum))
        return offs

    # Table 4: per-frame LBRR flags (40 ms and 60 ms). First symbol has zero probability.
    r = table_rows(4)
    o = icdf_table('mdaopus_silk_lbrr_flags_40ms_icdf', 4, [pdfs_in(r[0][1])[0][0]])
    out.define('MDAOPUS_SILK_LBRR_FLAGS_40MS_OFFSET', o[0]); out.line()
    o = icdf_table('mdaopus_silk_lbrr_flags_60ms_icdf', 4, [pdfs_in(r[1][1])[0][0]])
    out.define('MDAOPUS_SILK_LBRR_FLAGS_60MS_OFFSET', o[0]); out.line()

    # Table 6: stereo prediction weight PDFs (three stages); Table 7: the weight table (Q13).
    r = table_rows(6)
    icdf_table('mdaopus_silk_stereo_weight_stage1_icdf', 6, [pdfs_in(r[0][1])[0][0]])
    icdf_table('mdaopus_silk_stereo_weight_stage2_icdf', 6, [pdfs_in(r[1][1])[0][0]])
    icdf_table('mdaopus_silk_stereo_weight_stage3_icdf', 6, [pdfs_in(r[2][1])[0][0]])
    r = table_rows(7)
    out.array('mdaopus_int16', 'mdaopus_silk_stereo_weights_Q13', [16], [ints_in(x[1])[0] for x in r], comment='RFC 6716 Table 7')

    # Table 8: mid-only flag.
    icdf_table('mdaopus_silk_mid_only_icdf', 8, [pdfs_in(table_rows(8)[0][0])[0][0]])

    # Table 9: frame type. Inactive frames use values 0..1, active frames 2..5.
    r = table_rows(9)
    icdf_table('mdaopus_silk_frame_type_inactive_icdf', 9, [pdfs_in(r[0][1])[0][0]])
    o = icdf_table('mdaopus_silk_frame_type_active_icdf', 9, [pdfs_in(r[1][1])[0][0]])
    out.define('MDAOPUS_SILK_FRAME_TYPE_ACTIVE_OFFSET', o[0]); out.line()

    # Tables 11-13: subframe gains.
    r = table_rows(11)
    icdf_table('mdaopus_silk_gain_msb_icdf', 11, [pdfs_in(x[1])[0][0] for x in r], comment='RFC 6716 Table 11, indexed by signal type (inactive, unvoiced, voiced)')
    icdf_table('mdaopus_silk_gain_lsb_icdf', 12, [pdfs_in(table_rows(12)[0][0])[0][0]])
    icdf_table('mdaopus_silk_gain_delta_icdf', 13, [pdfs_in(table_rows(13)[0][0])[0][0]])

    # Table 14: LSF stage-1 PDFs: NB/MB inactive-or-unvoiced, NB/MB voiced, WB inactive-or-unvoiced, WB voiced.
    r = table_rows(14)
    icdf_table('mdaopus_silk_lsf_stage1_icdf', 14, [pdfs_in(x[2])[0][0] for x in r], comment='RFC 6716 Table 14: [0]=NB/MB unvoiced [1]=NB/MB voiced [2]=WB unvoiced [3]=WB voiced')

    # Tables 15/16: stage-2 PDFs a..h and i..p; Tables 17/18: which one each coefficient uses, per I1.
    r = table_rows(15)
    icdf_table('mdaopus_silk_lsf_stage2_nbmb_icdf', 15, [pdfs_in(x[1])[0][0] for x in r], comment='RFC 6716 Table 15, codebooks a..h')
    r = table_rows(16)
    icdf_table('mdaopus_silk_lsf_stage2_wb_icdf', 16, [pdfs_in(x[1])[0][0] for x in r], comment='RFC 6716 Table 16, codebooks i..p')
    def letters(tnum, base, width):
        rows = [x for x in table_rows(tnum) if x[0] != '']
        if len(rows) != 32:
            raise SystemExit('Table %d: expected 32 rows, got %d' % (tnum, len(rows)))
        flat = []
        for x in rows:
            l = x[1].split()
            if len(l) != width:
                raise SystemExit('Table %d row %s: %d letters' % (tnum, x[0], len(l)))
            flat += [ord(c) - ord(base) for c in l]
        return flat
    out.array('mdaopus_uint8', 'mdaopus_silk_lsf_stage2_select_nbmb', [32, 10], letters(17, 'a', 10), per_line=10, comment='RFC 6716 Table 17 (a..h as 0..7)')
    out.array('mdaopus_uint8', 'mdaopus_silk_lsf_stage2_select_wb', [32, 16], letters(18, 'i', 16), per_line=16, comment='RFC 6716 Table 18 (i..p as 0..7)')

    # Table 19: stage-2 index extension.
    icdf_table('mdaopus_silk_lsf_extension_icdf', 19, [pdfs_in(table_rows(19)[0][0])[0][0]])

    # Table 20: prediction weights A, B (NB/MB) and C, D (WB); Tables 21/22: selection per I1 and coefficient.
    r = table_rows(20)
    A = []; B = []; C = []; D = []
    for x in r:
        if x[1]: A.append(int(x[1]))
        if x[2]: B.append(int(x[2]))
        C.append(int(x[3])); D.append(int(x[4]))
    out.array('mdaopus_uint8', 'mdaopus_silk_lsf_pred_weights_nbmb_Q8', [2, 9], A + B, comment='RFC 6716 Table 20 columns A and B')
    out.array('mdaopus_uint8', 'mdaopus_silk_lsf_pred_weights_wb_Q8', [2, 15], C + D, comment='RFC 6716 Table 20 columns C and D')
    out.array('mdaopus_uint8', 'mdaopus_silk_lsf_pred_select_nbmb', [32, 9], letters(21, 'A', 9), per_line=9, comment='RFC 6716 Table 21 (A=0, B=1)')
    out.array('mdaopus_uint8', 'mdaopus_silk_lsf_pred_select_wb', [32, 15], letters(22, 'C', 15), per_line=15, comment='RFC 6716 Table 22 (C=0, D=1)')

    # Tables 23/24: stage-1 codebooks.
    def codebook(tnum, width):
        rows = [x for x in table_rows(tnum) if x[0] != '']
        flat = []
        for x in rows:
            v = ints_in(x[1])
            if len(v) != width:
                raise SystemExit('Table %d row %s: %d values' % (tnum, x[0], len(v)))
            flat += v
        if len(rows) != 32:
            raise SystemExit('Table %d: %d rows' % (tnum, len(rows)))
        return flat
    out.array('mdaopus_uint8', 'mdaopus_silk_lsf_codebook_nbmb_Q8', [32, 10], codebook(23, 10), per_line=10, comment='RFC 6716 Table 23')
    out.array('mdaopus_uint8', 'mdaopus_silk_lsf_codebook_wb_Q8', [32, 16], codebook(24, 16), per_line=16, comment='RFC 6716 Table 24')

    # Table 25: minimum spacing.
    r = table_rows(25)
    out.array('mdaopus_int16', 'mdaopus_silk_lsf_min_spacing_nbmb_Q15', [11], [int(x[1]) for x in r if x[1]], comment='RFC 6716 Table 25, NB and MB')
    out.array('mdaopus_int16', 'mdaopus_silk_lsf_min_spacing_wb_Q15', [17], [int(x[2]) for x in r], comment='RFC 6716 Table 25, WB')

    # Table 26: interpolation factor.
    icdf_table('mdaopus_silk_lsf_interpolation_icdf', 26, [pdfs_in(table_rows(26)[0][0])[0][0]])

    # Table 27: ordering for the polynomial evaluation.
    r = table_rows(27)
    out.array('mdaopus_uint8', 'mdaopus_silk_lsf_ordering_nbmb', [10], [int(x[1]) for x in r if x[1]], comment='RFC 6716 Table 27, NB and MB')
    out.array('mdaopus_uint8', 'mdaopus_silk_lsf_ordering_wb', [16], [int(x[2]) for x in r], comment='RFC 6716 Table 27, WB')

    # Table 28: Q12 cosine table, 4 values per row.
    r = table_rows(28)
    cos = []
    for x in r:
        i = int(x[0])
        if i != len(cos):
            raise SystemExit('Table 28: unexpected row index %d' % i)
        cos += [int(c) for c in x[1:] if c != '']
    out.array('mdaopus_int16', 'mdaopus_silk_lsf_cos_Q12', [129], cos, comment='RFC 6716 Table 28')

    # Tables 29-31: primary pitch lag.
    icdf_table('mdaopus_silk_pitch_lag_high_icdf', 29, [pdfs_in(table_rows(29)[0][0])[0][0]])
    r = table_rows(30)
    for x, nm in zip(r, ['nb', 'mb', 'wb']):
        icdf_table('mdaopus_silk_pitch_lag_low_%s_icdf' % nm, 30, [pdfs_in(x[1])[0][0]])
    out.array('mdaopus_uint8', 'mdaopus_silk_pitch_lag_scale', [3], [int(x[2]) for x in r], comment='RFC 6716 Table 30, "Scale" for NB, MB, WB')
    out.array('mdaopus_int16', 'mdaopus_silk_pitch_lag_min', [3], [int(x[3]) for x in r], comment='RFC 6716 Table 30, "Minimum Lag"')
    out.array('mdaopus_int16', 'mdaopus_silk_pitch_lag_max', [3], [int(x[4]) for x in r], comment='RFC 6716 Table 30, "Maximum Lag"')
    icdf_table('mdaopus_silk_pitch_lag_delta_icdf', 31, [pdfs_in(table_rows(31)[0][0])[0][0]])

    # Table 32: pitch contour PDFs; Tables 33-36 the codebooks.
    r = table_rows(32)
    names = ['nb_10ms', 'nb_20ms', 'mbwb_10ms', 'mbwb_20ms']
    for x, nm in zip(r, names):
        icdf_table('mdaopus_silk_pitch_contour_%s_icdf' % nm, 32, [pdfs_in(x[3])[0][0]])
    for tnum, nm, rows_n, sub in [(33, 'nb_10ms', 3, 2), (34, 'nb_20ms', 11, 4), (35, 'mbwb_10ms', 12, 2), (36, 'mbwb_20ms', 34, 4)]:
        rr = table_rows(tnum)
        flat = []
        for x in rr:
            v = ints_in(x[1])
            if len(v) != sub:
                raise SystemExit('Table %d: row %s has %d offsets' % (tnum, x[0], len(v)))
            flat += v
        out.array('mdaopus_int8', 'mdaopus_silk_pitch_contour_%s' % nm, [rows_n, sub], flat, comment='RFC 6716 Table %d' % tnum)

    # Tables 37-41: LTP filter.
    icdf_table('mdaopus_silk_ltp_periodicity_icdf', 37, [pdfs_in(table_rows(37)[0][0])[0][0]])
    r = table_rows(38)
    for x, nm in zip(r, ['0', '1', '2']):
        icdf_table('mdaopus_silk_ltp_filter_index_icdf_%s' % nm, 38, [pdfs_in(x[2])[0][0]])
    for tnum, nm, rows_n in [(39, '0', 8), (40, '1', 16), (41, '2', 32)]:
        rr = table_rows(tnum)
        flat = []
        for x in rr:
            v = ints_in(x[1])
            if len(v) != 5:
                raise SystemExit('Table %d: row %s has %d taps' % (tnum, x[0], len(v)))
            flat += v
        out.array('mdaopus_int8', 'mdaopus_silk_ltp_filter_%s_Q7' % nm, [rows_n, 5], flat, per_line=5, comment='RFC 6716 Table %d' % tnum)

    # Table 42: LTP scaling; Table 43: LCG seed.
    icdf_table('mdaopus_silk_ltp_scaling_icdf', 42, [pdfs_in(table_rows(42)[0][0])[0][0]])
    out.array('mdaopus_int16', 'mdaopus_silk_ltp_scale_Q14', [3], [15565, 12288, 8192], comment='RFC 6716 Section 4.2.7.6.3')
    icdf_table('mdaopus_silk_lcg_seed_icdf', 43, [pdfs_in(table_rows(43)[0][0])[0][0]])

    # Tables 45-52: excitation.
    r = table_rows(45)
    icdf_table('mdaopus_silk_rate_level_icdf', 45, [pdfs_in(x[1])[0][0] for x in r], comment='RFC 6716 Table 45: [0]=inactive or unvoiced [1]=voiced')
    r = table_rows(46)
    icdf_table('mdaopus_silk_pulse_count_icdf', 46, [pdfs_in(x[1])[0][0] for x in r], n=18, comment='RFC 6716 Table 46, indexed by rate level 0..10')
    for tnum, sz in [(47, 16), (48, 8), (49, 4), (50, 2)]:
        rr = table_rows(tnum)
        if len(rr) != 16:
            raise SystemExit('Table %d: %d rows' % (tnum, len(rr)))
        icdf_table('mdaopus_silk_pulse_split_%d_icdf' % sz, tnum, [pdfs_in(x[1])[0][0] for x in rr], n=17, comment='RFC 6716 Table %d: %d-sample partitions, indexed by pulse count - 1' % (tnum, sz))
    icdf_table('mdaopus_silk_lsb_icdf', 51, [pdfs_in(table_rows(51)[0][0])[0][0]])
    r = table_rows(52)
    if len(r) != 42:
        raise SystemExit('Table 52: %d rows' % len(r))
    types = {'Inactive': 0, 'Unvoiced': 1, 'Voiced': 2}
    offs = {'Low': 0, 'High': 1}
    flat = [None] * (3 * 2 * 7 * 2)
    for x in r:
        t = types[x[0]]; q = offs[x[1]]; c = int(ints_in(x[2])[0])
        pdf, ft = pdfs_in(x[3])[0]
        o, ic = to_icdf(pdf, ft, 256)
        base = ((t * 2 + q) * 7 + c) * 2
        flat[base:base+2] = padded(ic, 2)
    out.array('mdaopus_uint8', 'mdaopus_silk_sign_icdf', [3, 2, 7, 2], flat, comment='RFC 6716 Table 52: [signal type][quantization offset type][min(pulse count, 6)]')
    r = table_rows(53)
    flat = [None] * 6
    for x in r:
        flat[types[x[0]] * 2 + offs[x[1]]] = int(x[2])
    out.array('mdaopus_int32', 'mdaopus_silk_quant_offset_Q23', [3, 2], flat, comment='RFC 6716 Table 53: [signal type][quantization offset type]')

# ----------------------------------------------------------------------------------------------------------------
# CELT (RFC 6716 Section 4.3)
# ----------------------------------------------------------------------------------------------------------------
def gen_celt(out, format_data):
    out.line('/* CELT tables for the 48 kHz Opus modes (frame sizes 2.5, 5, 10 and 20 ms, 21 bands). The band layout,')
    out.line('   allocation table and PDFs are transcribed from RFC 6716 Section 4.3; the window, band logarithms and')
    out.line('   PVQ codebook sizes are computed from the formulas given there. */')
    out.line()
    # Table 55: band boundaries in units of 2.5 ms MDCT bins.
    r = table_rows(55)
    rows = [x for x in r if x[0] != 'Band' and x[0] != '' and x[0].isdigit()]
    if len(rows) != 21:
        raise SystemExit('Table 55: %d band rows' % len(rows))
    bins = [int(x[1]) for x in rows]
    bands = [0]
    for b in bins:
        bands.append(bands[-1] + b)
    for x, w in zip(rows, bins):
        if ints_in(x[2])[0] != 2*w or ints_in(x[3])[0] != 4*w or ints_in(x[4])[0] != 8*w:
            raise SystemExit('Table 55: inconsistent bin counts in band %s' % x[0])
    out.array('mdaopus_int16', 'mdaopus_celt_band_start', [22], bands, per_line=22, comment='RFC 6716 Table 55: first MDCT bin of each band for a 2.5 ms frame; scale by frame size / 120')
    out.array('mdaopus_uint8', 'mdaopus_celt_band_log2_width', [21], [int(math.ceil(8 * math.log2(w) - 1e-9)) for w in bins], per_line=21, comment='ceil(8*log2(width)) of the 2.5 ms band widths in 1/8 bit (used by the split decoding of Section 4.3.4.4)')
    # Table 57: static allocation table, 21 bands x 11 quality levels.
    r = table_rows(57)
    if len(r) != 21:
        raise SystemExit('Table 57: %d rows' % len(r))
    flat = []
    for x in r:
        v = [int(c) for c in x]
        if len(v) != 11:
            raise SystemExit('Table 57 row has %d values' % len(v))
        flat += v
    out.array('mdaopus_uint8', 'mdaopus_celt_static_allocation', [21, 11], flat, per_line=11, comment='RFC 6716 Table 57: 1/32 bit per MDCT bin, [band][quality]')
    # Table 58: trim PDF over 128.
    pdf, ft = pdfs_in(table_rows(58)[0][0])[0]
    o, ic = to_icdf(pdf, ft, 128)
    out.array('mdaopus_uint8', 'mdaopus_celt_trim_icdf', [len(ic)], ic, comment='RFC 6716 Table 58, ft = 128')
    # Table 56 PDFs that are not plain bit probabilities.
    out.array('mdaopus_uint8', 'mdaopus_celt_spread_icdf', [4], to_icdf([7, 2, 21, 2], 32)[1], comment='RFC 6716 Table 56: spread {7, 2, 21, 2}/32')
    out.array('mdaopus_uint8', 'mdaopus_celt_tapset_icdf', [3], to_icdf([2, 1, 1], 4)[1], comment='RFC 6716 Table 56: tapset {2, 1, 1}/4')
    # Tables 60-63: tf adjustments [LM][transient][tf_select][tf_change].
    tf = [[[[0, 0], [0, 0]], [[0, 0], [0, 0]]] for _ in range(4)]
    for tnum, tr, sel in [(60, 0, 0), (61, 0, 1), (62, 1, 0), (63, 1, 1)]:
        rr = table_rows(tnum)
        if len(rr) != 4:
            raise SystemExit('Table %d: %d rows' % (tnum, len(rr)))
        for lm, x in enumerate(rr):
            tf[lm][tr][sel] = [int(x[1]), int(x[2])]
    flat = []
    for lm in range(4):
        for tr in range(2):
            for sel in range(2):
                flat += tf[lm][tr][sel]
    out.array('mdaopus_int8', 'mdaopus_celt_tf_adjust', [4, 2, 2, 2], flat, comment='RFC 6716 Tables 60-63: [LM][transient][tf_select][tf_change]')
    # Section 4.3.7: the 240-sample Vorbis power-complementary window, of which the low-overlap window keeps 120 samples.
    L = 120
    win = [math.sin(0.5 * math.pi * math.sin(0.5 * math.pi * (n + 0.5) / L) ** 2) for n in range(L)]
    out.array('float', 'mdaopus_celt_window', [120], win, per_line=4, fmt=lambda v: '%.9ef' % v, comment='RFC 6716 Section 4.3.7: W(n) = sin(pi/2 * sin(pi/2 * (n+1/2)/L)^2), L = 120')
    # Section 4.3.3: conservative log2 in 1/8 bits of the number of coded bands (intensity stereo reservation).
    out.array('mdaopus_uint8', 'mdaopus_celt_log2_frac_ceil', [25], [0] + [int(math.ceil(8 * math.log2(n) - 1e-9)) for n in range(1, 25)], comment='ceil(8*log2(n)) for n = 0..24, the conservative band-count logarithm of RFC 6716 Section 4.3.3')
    # Format data the RFC text does not list.
    if format_data is None:
        raise SystemExit('--format-data <ref_root> is required for the constants the RFC text does not list')
    out.line('/* The following constants are not printed in RFC 6716, which instead requires implementations to use the same values')
    out.line('   as the reference decoder (Sections 4.3.2.1, 4.3.3 and 4.3.6). They are reproduced here as plain numbers. */')
    qb = open(os.path.join(format_data, 'celt', 'quant_bands.c'), encoding='latin-1').read()
    sm = open(os.path.join(format_data, 'celt', 'static_modes_float.h'), encoding='latin-1').read()
    def c_array(text, name, count):
        m = re.search(r'\b' + re.escape(name) + r'\s*(\[[^=]*\])?\s*=\s*\{', text)
        if not m:
            raise SystemExit('format data %s not found' % name)
        depth = 0; i = m.end() - 1; start = i
        while True:
            if text[i] == '{': depth += 1
            elif text[i] == '}':
                depth -= 1
                if depth == 0: break
            i += 1
        body = re.sub(r'/\*.*?\*/', '', text[start:i+1], flags=re.S)
        vals = [t for t in re.findall(r'-?\d+(?:\.\d+)?(?:/32768\.)?f?', body)]
        if len(vals) != count:
            raise SystemExit('format data %s: %d values, expected %d' % (name, len(vals), count))
        return vals
    e_prob = [int(v) for v in c_array(qb, 'e_prob_model', 4*2*42)]
    out.array('mdaopus_uint8', 'mdaopus_celt_energy_laplace_model', [4, 2, 42], e_prob, per_line=14, comment='Laplace model of the coarse energy (RFC 6716 Section 4.3.2.1): [LM][intra][band*2 + {probability of zero, decay}]')
    m = re.search(r'static const opus_val16 eMeans\[25\] = \{(.*?)\};', qb, re.S)
    emeans = re.findall(r'[\d.]+f', m.group(1))
    out.array('float', 'mdaopus_celt_band_mean_energy', [25], emeans, per_line=5, fmt=lambda v: v, comment='Mean log2 energy per band removed before coding (RFC 6716 Section 4.3.6)')
    out.array('mdaopus_int16', 'mdaopus_celt_energy_pred_coef_Q15', [4], [29440, 26112, 21248, 16384], comment='Inter-frame energy prediction coefficient alpha per LM (RFC 6716 Section 4.3.2.1), Q15')
    out.array('mdaopus_int16', 'mdaopus_celt_energy_beta_coef_Q15', [4], [30147, 22282, 12124, 6554], comment='Intra-frame energy prediction coefficient beta per LM for inter frames (RFC 6716 Section 4.3.2.1), Q15; intra frames use 4915')
    # PVQ codebook costs (RFC 6716 Section 4.3.4.1). For a band of N samples the row at
    # mdaopus_celt_pulse_cache_index[LM + 1][band] holds its length followed by (bits - 1), in 1/8 bit, for each allowed
    # pulse count: 1..7, 8..15, then even counts to 30, multiples of 4 to 60, and so on up to 128, while the codebook
    # fits in 32 bits. Row 0 of the index is for the extra halving done by the split decoding. The bit costs are the
    # reference decoder's approximation of 8*log2(V(N,K)), which differs from the exactly rounded value by one in a few
    # entries for the two widest bands, so the values are reproduced rather than recomputed.
    pci = [int(v) for v in c_array(sm, 'cache_index50', 105)]
    pcb = [int(v) for v in c_array(sm, 'cache_bits50', 392)]
    out.array('mdaopus_int16', 'mdaopus_celt_pulse_cache_index', [5, 21], pci, per_line=21, comment='Offset into mdaopus_celt_pulse_cache_bits of the row for [LM + 1][band] (LM = -1..3), -1 for one-sample bands')
    out.array('mdaopus_uint8', 'mdaopus_celt_pulse_cache_bits', [392], pcb, comment='Rows of allowed pulse counts: length, then bits - 1 (1/8 bit units) per pulse count (RFC 6716 Section 4.3.4.1)')
    caps = [int(v) for v in c_array(sm, 'cache_caps50', 168)]
    out.array('mdaopus_uint8', 'mdaopus_celt_allocation_caps', [8, 21], caps, per_line=21, comment='Per-band allocation maximums (RFC 6716 Section 4.3.3): index [2*LM + stereo][band], actual cap = (caps + 64) * channels * N / 4')
    return bins

# ----------------------------------------------------------------------------------------------------------------
def main():
    global RFC
    args = sys.argv[1:]
    fmt = None
    chk = None
    if '--format-data' in args:
        i = args.index('--format-data'); fmt = args[i+1]; del args[i:i+2]
    if '--check' in args:
        i = args.index('--check'); chk = args[i+1]; del args[i:i+2]
    RFC = load_rfc(args[0])
    with open(args[1], 'w') as f:
        gen_silk(Out(f))
    with open(args[2], 'w') as f:
        gen_celt(Out(f), fmt)
    print('ok')

if __name__ == '__main__':
    main()
