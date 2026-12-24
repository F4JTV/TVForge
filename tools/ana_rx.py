#!/usr/bin/env python3
"""Independent receiver for TVForge analogue TV IQ recordings (cs8, 16 Msps,
HackRF tuned to the vision carrier; 20 Msps for FM-ATV). Written from the
standards (ITU-R BT.470 / BT.1700, EN 300 163 NICAM 728, EN 300 294 WSS,
EN 300 706 teletext, ITU-R F.405-1 FM video pre-emphasis), not from hacktv.
Checks carriers and levels, sync structure, colour bars, WSS, teletext, the
FM/AM sound and decodes NICAM 728; for FM-ATV, the deviation, pre-emphasis
and sound subcarrier.

usage: ana_rx.py file.cs8 pal|secam|fm [--inverted] [--nicam] [--teletext]
                 [--wss TEXT] [--tones L,R] [--no-bars] [--start s] [--secs s]
                 [--fm-deviation Hz] [--subcarrier Hz]

The colour bar and level checks expect the TVForge test pattern (use
--no-bars with another picture); the sound checks expect continuous tones
(the test pattern with "Continuous tone", or a file with one tone per
channel, given with --tones). "fm" decodes FM-ATV (20 Msps), with the video
deviation per volt and the sound subcarrier of the transmission. Needs numpy
and scipy.
"""
import argparse
import math
import sys

import numpy as np
from scipy import signal

FS = 16e6
FM_OFFSET = 0.0
CHECK_LEVELS = True
NICAM_PERR = (0, 0)
LINE = 1024              # samples per line (64 us)
FRAME = 625 * LINE
US = FS / 1e6            # samples per microsecond

results = []


def check(name, ok, detail=""):
    results.append((name, bool(ok)))
    print(f"  [{'OK' if ok else 'FAIL'}] {name}{': ' + detail if detail else ''}")


def fft_filter(x, resp):
    """Filters x with the frequency response resp(f in Hz) (zero phase)."""
    n = len(x)
    f = np.fft.fftfreq(n, 1 / FS)
    return np.fft.ifft(np.fft.fft(x) * resp(f))


def raised_edge(f, f0, f1):
    """0 below f0, 1 above f1, raised cosine in between."""
    t = np.clip((f - f0) / (f1 - f0), 0, 1)
    return 0.5 - 0.5 * np.cos(np.pi * t)


# ---------------------------------------------------------------------------
# RF: carrier frequencies and power ratios


def band_power(x, lo, hi):
    y = fft_filter(x, lambda f: ((f >= lo) & (f <= hi)).astype(float))
    return np.mean(np.abs(y) ** 2)


def tone_freq(x, f0, span=200e3):
    """Frequency of the strongest line near f0 (Welch, 61 Hz bins, parabolic)."""
    f, p = signal.welch(x, FS, nperseg=1 << 18, return_onesided=False, scaling="spectrum")
    f = np.fft.fftshift(f)
    p = np.fft.fftshift(p)
    sel = np.where(np.abs(f - f0) < span)[0]
    i = sel[np.argmax(p[sel])]
    a, b, c = np.log(p[i - 1:i + 2] + 1e-30)
    d = 0.5 * (a - c) / (a - 2 * b + c)
    return f[i] + d * (f[1] - f[0])


# ---------------------------------------------------------------------------
# Video


def demod_video(x, secam, nicam):
    """Synchronous detection with a receiver Nyquist slope (+/-0.5 MHz)."""
    if secam:
        top = (4.9e6, 5.3e6) if nicam else (5.7e6, 6.1e6)
    else:
        top = (4.8e6, 5.2e6)

    def resp(f):
        nyq = np.clip(0.5 + f / 1.0e6, 0, 1)
        return nyq * (1 - raised_edge(f, *top))

    return 2 * np.real(fft_filter(x, resp))


def pulse_widths(v, thr, sync_low, start, count):
    """Sync pulse width (samples) in each half-line slot from 'start'. A
    pulse may start up to 1 us late (an edge rising straight from white, as
    after the half picture line 623, crosses the threshold later)."""
    w = np.zeros(count)
    for k in range(count):
        s = start + k * LINE // 2
        seg = v[s - 8:s + LINE // 2 - 8]
        m = seg < thr if sync_low else seg > thr
        if not m[2:24].any():
            continue
        b = 2 + int(np.argmax(m[2:24]))
        e = np.argmax(~m[b:]) if (~m[b:]).any() else len(m) - b
        w[k] = e + (b - 8)
    return w


def classify(w):
    out = []
    for x in w:
        if x == 0:
            out.append("-")
        elif abs(x - 4.7 * US) < 0.6 * US:
            out.append("S")
        elif abs(x - 2.35 * US) < 0.5 * US:
            out.append("E")
        elif abs(x - 27.3 * US) < 1.5 * US:
            out.append("B")
        else:
            out.append("?")
    return out


def expected_vsync():
    """Half-line slot classes for lines 1..625 (BT.470, 625 lines)."""
    exp = {}
    for line in range(1, 626):
        exp[(line, 0)] = "S"
        exp[(line, 1)] = "-"

    def put(t, c):
        line = int(t)
        exp[(line, 1 if t - line else 0)] = c

    for t in (623.5, 624, 624.5, 625, 625.5, 3.5, 4, 4.5, 5, 5.5):
        put(t, "E")
    for t in (1, 1.5, 2, 2.5, 3):
        put(t, "B")
    for t in (311, 311.5, 312, 312.5, 313, 316, 316.5, 317, 317.5, 318):
        put(t, "E")
    for t in (313.5, 314, 314.5, 315, 315.5):
        put(t, "B")
    # 625.5 is the first half of line 1 in our numbering: no such slot
    return exp


def analyse_sync(v, sync_low):
    """Levels, line timing and the vertical sync structure. Returns line 1."""
    n = len(v) // LINE * LINE
    if sync_low:   # positive modulation (or FM): sync tips are the lowest level
        tip = np.percentile(v[:n], 0.2)
    else:
        tip = np.percentile(v[:n], 99.8)
    tip_rough = tip
    # horizontal phase: folded sync energy over 2000 lines
    lines = v[:2000 * LINE].reshape(-1, LINE)
    rng = np.percentile(v[:n], 99.8) - np.percentile(v[:n], 0.2)
    near = np.abs(lines - tip) < 0.08 * rng
    occ = near.mean(axis=0)
    # sync occupies ~75 samples: find the start of the run
    k = np.convolve(occ, np.ones(75), "valid")
    h0 = int(np.argmax(k))
    # blanking level: front porch (-1.2..-0.3 us before 0H) and end of back
    # porch (8.5..10.2 us after 0H), on normal lines
    fp = lines[:, (h0 - 19) % LINE:(h0 - 5) % LINE].mean() if h0 >= 19 else None
    bp = lines[:, h0 + int(8.5 * US):h0 + int(10.2 * US)].mean()
    blank = np.median(lines[:, h0 + int(8.5 * US):h0 + int(10.2 * US)])
    tip = np.median(lines[:, h0 + int(1.0 * US):h0 + int(3.7 * US)])
    thr = (tip + blank) / 2
    # leading edges (50 %) of each line sync, interpolated
    edges = []
    for i in range(1, 1500):
        s = i * LINE + h0 - 12
        seg = v[s:s + 24]
        m = seg < thr if sync_low else seg > thr
        j = np.argmax(m)
        if not m[j] or j == 0:
            continue
        a, b = seg[j - 1], seg[j]
        edges.append(s + j - 1 + (thr - a) / (b - a))
    edges = np.array(edges)
    period = np.diff(edges)
    period = period[np.abs(period - LINE) < 5]
    # trailing edges -> sync width
    widths = []
    for e in edges[:400]:
        s = int(np.ceil(e)) + 1
        seg = v[s:s + 120]
        m = seg < thr if sync_low else seg > thr
        j = np.argmax(~m)
        if j == 0:
            continue
        a, b = seg[j - 1], seg[j]
        widths.append(s + j - 1 + (thr - a) / (b - a) - e)
    widths = np.array(widths)
    normal = np.abs(widths - 4.7 * US) < 1 * US
    print(f"  sync tip {tip:+.4f}, blanking {blank:+.4f} (back porch mean {bp:+.4f})")
    check("line period 64 us", abs(period.mean() - LINE) < 0.01 and period.std() < 0.2,
          f"{period.mean():.4f} samples, sd {period.std():.3f}")
    check("line sync width 4.7 +/- 0.2 us", abs(np.median(widths[normal]) / US - 4.7) < 0.2,
          f"{np.median(widths[normal]) / US:.3f} us")
    # vertical structure: classify every half-line slot over 2 frames
    # like a receiver's sync separator, look at the video below 1.5 MHz (the
    # SECAM subcarrier must not reach the sync threshold)
    vs = signal.filtfilt(signal.firwin(63, 1.5e6, fs=FS), [1.0], v[:h0 + (2 * 1250 + 12) * LINE // 2 + LINE])
    w = pulse_widths(vs, thr, sync_low, h0, 2 * 1250 + 10)
    cls = classify(w)
    s = "".join(cls)
    # field 1 starts with 5 broad pulses beginning on a line boundary
    starts = [i for i in range(0, len(s) - 1250) if s.startswith("BBBBB", i) and (i == 0 or s[i - 1] != "B")]
    f1 = [i for i in starts if i % 2 == 0]
    if not f1:
        check("field 1 vertical sync found", False)
        return h0, None, tip, blank
    line1 = h0 + f1[0] * LINE // 2
    exp = expected_vsync()
    bad = 0
    for line in range(1, 626):
        for half in (0, 1):
            k = f1[0] + 2 * (line - 1) + half
            if cls[k] != exp[(line, half)]:
                bad += 1
                if bad <= 5:
                    print(f"    line {line}.{half * 5}: got {cls[k]}, expected {exp[(line, half)]}")
    check("vertical sync structure (1250 half lines)", bad == 0, f"{bad} mismatches")
    return h0, line1, tip, blank


# ---------------------------------------------------------------------------
# Picture: levels from the 75 % bars, colour decoding

BARS = [(1, 1, 1), (1, 1, 0), (0, 1, 1), (0, 1, 0), (1, 0, 1), (1, 0, 0), (0, 0, 1), (0, 0, 0)]
BAR_NAMES = ["white", "yellow", "cyan", "green", "magenta", "red", "blue", "black"]
FSC = 4.43361875e6


def line_start(line1, line):
    """Sample index of 0H of frame line 'line' (1..625)."""
    return line1 + (line - 1) * LINE


def find_active_start(v, line1, blank, white_sign, rows):
    """First sample of the picture: luma step at the left edge of the bars."""
    acc = np.zeros(LINE)
    for ln in rows:
        acc += v[line_start(line1, ln):line_start(line1, ln) + LINE]
    acc /= len(rows)
    lv = white_sign * (acc - blank)
    # 75 % white bar: the edge is where the level crosses half of it
    plateau = np.median(lv[int(12 * US):int(15 * US)])
    j = int(9 * US) + np.argmax(lv[int(9 * US):] > plateau / 2)
    return j, plateau


def cycles_window(lo, hi):
    """Window length in [lo, hi] samples closest to a whole number of PAL
    subcarrier cycles (so that the luma average rejects the chroma)."""
    best = min(range(lo, hi + 1), key=lambda L: abs(L * FSC / FS - round(L * FSC / FS)))
    return best


def bar_centre(a0, width, i):
    """Centre of bar i; the outer bars are measured away from the overscan
    border lines of the test pattern (x = w/20 and w - w/20)."""
    sh = round(20 * FS / 16e6)
    c = a0 + width * i + width / 2 + (sh if i == 0 else -sh if i == 7 else 0)
    return int(c)


def decode_bars(v, line1, blank, white_sign, secam, field_lines, check_name):
    rows = field_lines
    a0, p75 = find_active_start(v, line1, blank, white_sign, rows)
    span = blank - 0 if False else None
    # luma scale: 75 % white bar plateau -> 0.75
    scale = 0.75 / p75
    width = math.ceil(FS * 51.95e-6 - 1e-9) / 8
    print(f"  active picture starts {a0 / US:.2f} us after 0H (sample {a0})")
    if not secam:
        # burst phasor on each line, chroma phasor on each bar
        bursts, chroma, luma = [], [], []
        for ln in rows:
            s = line_start(line1, ln)
            n = np.arange(s, s + LINE)
            y = (v[s:s + LINE] - blank) * white_sign * scale
            ref = np.exp(-2j * np.pi * FSC * n / FS)
            lb = cycles_window(15, 22)
            b0 = int(round(6.725 * US)) - lb // 2
            bursts.append(np.mean(2 * y[b0:b0 + lb] * ref[b0:b0 + lb]))
            row_c, row_y = [], []
            lw = cycles_window(44, 56)
            for i in range(8):
                c = bar_centre(a0, width, i)
                w = slice(c - lw // 2, c - lw // 2 + lw)
                row_c.append(np.mean(2 * y[w] * ref[w]))
                row_y.append(np.mean(y[w]))
            chroma.append(row_c)
            luma.append(row_y)
        bursts = np.array(bursts)
        chroma = np.array(chroma)
        luma = np.array(luma)
        phi = np.angle(np.mean(bursts)) - np.pi
        rot = np.exp(-1j * phi)
        bang = np.degrees(np.angle(bursts * rot)) % 360
        sgn = np.where(bang < 180, 1, -1)          # 135 deg: +V line, 225: -V
        check(f"{check_name}: PAL burst +/-45 deg swing", np.all(np.abs(np.abs(bang - 180) - 45) < 4),
              f"{np.mean(np.abs(bang - 180)):.2f} deg, amplitude {np.mean(np.abs(bursts)):.3f} (0.214 nominal)")
        check(f"{check_name}: PAL burst amplitude 3/14 of white", abs(np.mean(np.abs(bursts)) - 3 / 14) < 0.02)
        U = np.real(chroma * rot)
        V = np.imag(chroma * rot) * sgn[:, None]
        Y = luma.mean(axis=0)
        By = U.mean(axis=0) / 0.493
        Ry = V.mean(axis=0) / 0.877
    else:
        # SECAM: FM subcarriers Db (4.25 MHz) and Dr (4.40625 MHz) on alternate lines
        fdb, fdr, luma, types = [], [], [], []
        bb = signal.firwin(41, 1.3e6, fs=FS)                   # +/-1.25 us
        # SECAM LF de-emphasis (inverse of the 85 kHz / x3 pre-emphasis)
        w1, w2 = 2 * np.pi * 85e3, 2 * np.pi * 255e3
        de_b, de_a = signal.bilinear([1 / w2, 1], [1 / w1, 1], FS)
        for ln in rows:
            s = line_start(line1, ln)
            y = (v[s:s + LINE] - blank) * white_sign * scale
            n = np.arange(LINE)
            z = np.convolve(y * np.exp(-2j * np.pi * 4.33e6 * n / FS), bb, "same")
            inst = np.angle(z[1:] * np.conj(z[:-1])) * FS / (2 * np.pi) + 4.33e6
            centres = [int(a0 + width * i + width / 2) for i in range(8)]
            raw0 = np.mean(inst[centres[0] - 12:centres[0] + 12])
            rest = 4.25e6 if abs(raw0 - 4.25e6) < abs(raw0 - 4.40625e6) else 4.40625e6
            d = inst - rest
            d[:int(6.0 * US)] = 0.0              # no subcarrier during the sync pulse
            d = signal.lfilter(de_b, de_a, d) + rest
            row_f, row_y = [], []
            for i in range(8):
                c = centres[i]
                row_f.append(np.mean(d[c - 12:c + 12]))
                cy = bar_centre(a0, width, i)
                row_y.append(np.mean(y[cy - 23:cy + 24]))
            luma.append(row_y)
            if rest == 4.25e6:
                fdb.append(row_f)
                types.append("B")
            else:
                fdr.append(row_f)
                types.append("R")
        alt = all(types[i] != types[i + 1] for i in range(len(types) - 1) if rows[i + 1] == rows[i] + 1)
        check(f"{check_name}: SECAM Db/Dr line alternation", alt and fdb and fdr,
              f"{len(fdb)} Db lines, {len(fdr)} Dr lines")
        fdb = np.mean(fdb, axis=0)
        fdr = np.mean(fdr, axis=0)
        print("    rest frequencies (white bar): Db %.1f kHz, Dr %.1f kHz" % (fdb[0] / 1e3, fdr[0] / 1e3))
        check(f"{check_name}: SECAM rest frequencies", abs(fdb[0] - 4.25e6) < 3e3 and abs(fdr[0] - 4.40625e6) < 3e3)
        Y = np.mean(luma, axis=0)
        By = (fdb - 4.25e6) / (230e3 * 1.505)
        Ry = -(fdr - 4.40625e6) / (280e3 * 1.902)
    R = Y + Ry
    B = Y + By
    G = (Y - 0.299 * R - 0.114 * B) / 0.587
    worst = 0
    for i in range(8):
        exp = np.array(BARS[i]) * 0.749
        got = np.array([R[i], G[i], B[i]])
        err = np.max(np.abs(got - exp))
        worst = max(worst, err)
        print(f"    {BAR_NAMES[i]:8s} R {R[i]:.3f} G {G[i]:.3f} B {B[i]:.3f}   (expected {exp[0]:.3f} {exp[1]:.3f} {exp[2]:.3f})")
    check(f"{check_name}: 75 % colour bars decoded within 0.04", worst < 0.04, f"worst error {worst:.3f}")
    return a0, scale


# ---------------------------------------------------------------------------
# WSS (EN 300 294): line 23, 5 MHz elements from 11.0 us after 0H

WSS_RUNIN = "11111000111000111000111000111"          # 0x1F1C71C7, 29 elements
WSS_START = "000111100011110000011111"               # 0x1E3C1F, 24 elements
WSS_GROUP1 = {"0001": "4:3 full format", "1000": "14:9 letterbox centre", "0100": "14:9 letterbox top",
              "1101": "16:9 letterbox centre", "0010": "16:9 letterbox top", "1011": ">16:9 letterbox centre",
              "0111": "14:9 full format", "1110": "16:9 full format (anamorphic)"}


def interp(y, t):
    i = np.floor(t).astype(int)
    f = t - i
    return y[i] * (1 - f) + y[i + 1] * f


def decode_wss(v, line1, blank, white_sign, scale):
    s = line_start(line1, 23)
    y = (v[s:s + LINE] - blank) * white_sign * scale
    best = None
    for off in np.arange(-1.5, 1.5, 0.1):
        t = 11.0 * US + off + (np.arange(29 + 24 + 84) + 0.5) * (FS / 5e6)
        lv = interp(y, t)
        bits = "".join("1" if a > 0.357 else "0" for a in lv)
        score = sum(a == b for a, b in zip(bits[:53], WSS_RUNIN + WSS_START))
        margin = np.min(np.abs(lv - 0.357))
        if best is None or (score, margin) > best[:2]:
            best = (score, margin, bits, lv)
    score, margin, bits, lv = best
    # amplitude: mean of the '1' elements (a SECAM subcarrier averages out)
    amp = float(np.mean([a for a, b in zip(lv, bits) if b == "1"]))
    check("WSS run-in and start code", score == 53, f"{score}/53 elements")
    if CHECK_LEVELS:
        check("WSS amplitude 500 mV of 700 mV (+/-5 %)", abs(amp / 0.714 - 1) < 0.05, f"{amp:.3f}")
    data = bits[53:]
    val = []
    ok = True
    for k in range(14):
        e = data[6 * k:6 * k + 6]
        if e == "111000":
            val.append("1")
        elif e == "000111":
            val.append("0")
        else:
            val.append("?")
            ok = False
    g1 = "".join(val[:4])
    check("WSS bi-phase coding", ok, "b0..b13 = " + "".join(val))
    par = g1.count("1") % 2 == 1
    check("WSS group 1 odd parity", par, f"{g1} = {WSS_GROUP1.get(g1, 'unknown')}")
    return WSS_GROUP1.get(g1, "")


# ---------------------------------------------------------------------------
# Teletext (EN 300 706 system B): 6.9375 Mbit/s, LSB first

TT_RATE = 444 * 15625.0
HAM = {}
for d in range(16):
    d1, d2, d3, d4 = d & 1, (d >> 1) & 1, (d >> 2) & 1, (d >> 3) & 1
    p1 = 1 ^ d1 ^ d3 ^ d4
    p2 = 1 ^ d1 ^ d2 ^ d4
    p3 = 1 ^ d1 ^ d2 ^ d3
    p4 = 1 ^ p1 ^ d1 ^ p2 ^ d2 ^ p3 ^ d3 ^ d4
    HAM[p1 | d1 << 1 | p2 << 2 | d2 << 3 | p3 << 4 | d3 << 5 | p4 << 6 | d4 << 7] = d


def tt_line(y):
    """Bytes of one teletext packet, or None."""
    spb = FS / TT_RATE
    best = None
    for t0 in np.arange(9.0 * US, 14.0 * US, 0.25):
        t = t0 + np.arange(24) * spb
        if t[-1] + 2 >= len(y):
            break
        lv = interp(y, t)
        bits = (lv > 0.33).astype(int)
        want = [1, 0] * 8 + [1, 1, 1, 0, 0, 1, 0, 0]
        score = np.sum(bits == want)
        if best is None or score > best[0] or (score == best[0] and np.min(np.abs(lv - 0.33)) > best[2]):
            best = (score, t0, np.min(np.abs(lv - 0.33)))
    if best is None or best[0] < 24:
        return None
    t = best[1] + (24 + np.arange(42 * 8)) * spb
    bits = (interp(y, t) > 0.33).astype(int).reshape(42, 8)
    return [int(np.dot(b, 1 << np.arange(8))) for b in bits]


def decode_teletext(v, line1, blank, white_sign, scale, nframes):
    pkts = []
    ham_err = par_err = 0
    for fr in range(nframes):
        for ln in list(range(7, 23)) + list(range(320, 336)):
            s = line_start(line1, ln) + fr * FRAME
            if s + LINE >= len(v):
                continue
            y = (v[s:s + LINE] - blank) * white_sign * scale
            b = tt_line(y)
            if b is None:
                continue
            if b[0] not in HAM or b[1] not in HAM:
                ham_err += 1
                continue
            x = HAM[b[0]] | HAM[b[1]] << 4
            mag, pkt = x & 7 or 8, x >> 3
            text = ""
            for c in b[2:] if pkt else b[10:]:
                if pkt < 26 and bin(c).count("1") % 2 != 1:
                    par_err += 1
                text += chr(c & 0x7F) if 0x20 <= (c & 0x7F) < 0x7F else " "
            page = None
            if pkt == 0:
                if all(c in HAM for c in b[2:4]):
                    page = mag * 100 + HAM[b[3]] * 10 + HAM[b[2]] if HAM[b[3]] < 10 and HAM[b[2]] < 10 else None
                else:
                    ham_err += 1
            pkts.append((ln, mag, pkt, page, text))
    return pkts, ham_err, par_err


# ---------------------------------------------------------------------------
# Sound carriers


def shift_decimate(x, fc, bw, dec):
    n = np.arange(len(x))
    z = x * np.exp(-2j * np.pi * fc * n / FS)
    return signal.resample_poly(z, 1, dec, window=("kaiser", 8.0)) if dec > 1 else z


def tones(a, fs, freqs):
    """Amplitude (peak) of each tone and the residual (noise + distortion) RMS."""
    a = a - np.mean(a)
    n = len(a)
    t = np.arange(n) / fs
    cols = []
    for f in freqs:
        cols += [np.cos(2 * np.pi * f * t), np.sin(2 * np.pi * f * t)]
    m = np.array(cols).T
    coef, *_ = np.linalg.lstsq(m, a, rcond=None)
    amps = [np.hypot(coef[2 * i], coef[2 * i + 1]) for i in range(len(freqs))]
    res = a - m @ coef
    return amps, np.sqrt(np.mean(res ** 2))


def deemph50(a, fs):
    """50 us de-emphasis (FM, systems B/G)."""
    tau = 50e-6
    b, aa = signal.bilinear([1], [tau, 1], fs)
    return signal.lfilter(b, aa, a)


def fm_sound(x, fc, freqs):
    z = shift_decimate(x, fc, 150e3, 50)             # 320 kHz
    fs = FS / 50
    lp = signal.firwin(129, 120e3, fs=fs)
    z = np.convolve(z, lp, "same")
    dev = np.angle(z[1:] * np.conj(z[:-1])) * fs / (2 * np.pi)
    global FM_OFFSET
    FM_OFFSET = float(np.mean(dev))
    a = deemph50(dev, fs)
    a = signal.resample_poly(a, 1, 10)               # 32 kHz
    a = a[3200:]                                     # filter start-up
    amps, res = tones(a, 32000, freqs)
    return amps, res, np.mean(np.abs(z) ** 2)


def am_sound(x, fc, freqs):
    z = shift_decimate(x, fc, 50e3, 50)
    fs = FS / 50
    lp = signal.firwin(255, 20e3, fs=fs)
    z = np.convolve(z, lp, "same")
    env = np.abs(z)
    a = signal.resample_poly(env, 1, 10)[3200:]
    dc = np.mean(a)
    amps, res = tones(a, 32000, freqs)
    return [x / dc for x in amps], res / dc, dc ** 2


# ---------------------------------------------------------------------------
# NICAM 728 (EN 300 163)

FAW = [0, 1, 0, 0, 1, 1, 1, 0]
SPS = FS / 364e3


def prbs(n):
    """x^9 + x^4 + 1, all ones at the start (EN 300 163 4.1.3)."""
    s = [1] * 9
    out = []
    for _ in range(n):
        b = s[8] ^ s[4]
        out.append(b)
        s = [b] + s[:8]
    return np.array(out, dtype=np.uint8)


def rrc(beta, sps, span):
    t = (np.arange(-span * sps, span * sps + 1)) / sps
    h = np.zeros_like(t)
    for i, x in enumerate(t):
        if abs(x) < 1e-9:
            h[i] = 1 + beta * (4 / np.pi - 1)
        elif abs(abs(x) - 1 / (4 * beta)) < 1e-9:
            h[i] = beta / np.sqrt(2) * ((1 + 2 / np.pi) * np.sin(np.pi / (4 * beta)) +
                                       (1 - 2 / np.pi) * np.cos(np.pi / (4 * beta)))
        else:
            h[i] = (np.sin(np.pi * x * (1 - beta)) + 4 * beta * x * np.cos(np.pi * x * (1 + beta))) / \
                   (np.pi * x * (1 - (4 * beta * x) ** 2))
    return h / np.sum(h)


def nicam(x, fc, beta):
    n = np.arange(len(x))
    z = x * np.exp(-2j * np.pi * fc * n / FS)
    z = signal.fftconvolve(z, rrc(beta, SPS, 8), "same")
    power = np.mean(np.abs(z) ** 2)
    # symbol timing: the phase with the largest mean |y|^2 (exact clocks)
    nsym = int((len(z) - 64) / SPS) - 2
    best = None
    for t0 in np.arange(0, SPS, 0.5):
        t = 16 + t0 + np.arange(0, nsym, 7) * SPS
        e = np.mean(np.abs(interp(z, t)) ** 2)
        if best is None or e > best[0]:
            best = (e, t0)
    t = 16 + best[1] + np.arange(nsym) * SPS
    y = interp(z, t)
    d = np.angle(y[1:] * np.conj(y[:-1]))
    q = np.round(d / (np.pi / 2)).astype(int) % 4          # 0: 0, 1: +90, 2: 180, 3: -90
    perr = np.degrees(np.abs(d - np.round(d / (np.pi / 2)) * np.pi / 2))
    global NICAM_PERR
    NICAM_PERR = (np.sqrt(np.mean(perr ** 2)), np.max(perr))
    # EN 300 163 5.3.2: 00 -> 0, 01 -> -90, 10 -> +90 (-270), 11 -> 180
    dib = {0: (0, 0), 3: (0, 1), 1: (1, 0), 2: (1, 1)}
    bits = np.array([b for s in q for b in dib[s]], dtype=np.uint8)
    # frame alignment
    best = None
    for o in range(728):
        cnt = sum(1 for k in range(0, (len(bits) - o) // 728 - 1)
                  if np.array_equal(bits[o + 728 * k:o + 728 * k + 8], FAW))
        if best is None or cnt > best[0]:
            best = (cnt, o)
    nfr = (len(bits) - best[1]) // 728 - 1
    frames = bits[best[1]:best[1] + 728 * nfr].reshape(nfr, 728)
    faw_ok = sum(np.array_equal(f[:8], FAW) for f in frames)
    pr = prbs(720)
    deint = np.array([(k % 16) * 44 + k // 16 for k in range(704)])
    left, right, ctrl, perrs, flags = [], [], [], 0, []
    for f in frames:
        g = f[8:] ^ pr
        c = g[:5]
        ctrl.append(tuple(c[1:4]))
        flags.append(c[0])
        snd = np.zeros(704, dtype=np.uint8)
        snd[deint] = g[16:]
        w = snd.reshape(64, 11)
        par = w[:, 4:11].sum(axis=1) % 2          # 6 MSBs + parity: even
        val = (w[:, :10] * (1 << np.arange(10))).sum(axis=1)
        val = np.where(val >= 512, val - 1024, val)
        sf = {}
        for ch, first in (("A", 0), ("B", 1)):
            bits3 = []
            for r, off in enumerate((0, 2, 4)):
                idx = [first + off + 6 * k for k in range(9)]
                bits3.append(1 if par[idx].sum() >= 5 else 0)
                par[idx] ^= bits3[-1]
            sf[ch] = bits3
        perrs += int(par.sum())
        # EN 300 163 table 3: R2R1R0 -> coding range 1..5; range n keeps
        # bits (14 - n)..(5 - n) of the 14-bit sample, i.e. a shift of 5 - n
        rng = {(1, 1, 1): 1, (1, 1, 0): 2, (1, 0, 1): 3, (0, 1, 1): 4}
        left.append(val[0::2] * (1 << (5 - rng.get(tuple(sf["A"]), 5))))
        right.append(val[1::2] * (1 << (5 - rng.get(tuple(sf["B"]), 5))))
    L = np.concatenate(left) / 8192.0
    R = np.concatenate(right) / 8192.0
    return dict(power=power, phase_err=np.percentile(perr, 99.9), faw=(faw_ok, nfr), ctrl=ctrl,
                flags=flags, parity_errors=perrs, L=L, R=R)


# ---------------------------------------------------------------------------
# FM-ATV front end


def ccir405_deemphasis(d):
    """Inverse of the CCIR 405-1 625-line pre-emphasis (relative deviation
    10 log[(1 + C f^2) / (1 + B f^2)] - A, f in MHz, A = 11 dB, B = 0.4083,
    C = 10.21), as a minimum-phase network."""
    A, B, C = 11.0, 0.4083, 10.21
    wb, wc = 2 * np.pi * 1e6 / np.sqrt(B), 2 * np.pi * 1e6 / np.sqrt(C)
    k = 10 ** (A / 20)
    b, a = signal.bilinear([k / wb, k], [1 / wc, 1], FS)
    return signal.lfilter(b, a, d)


def fm_front_end(x):
    """Discriminator (Hz), video (5 MHz low-pass, de-emphasised, Hz)."""
    d = np.angle(x[1:] * np.conj(x[:-1])) * FS / (2 * np.pi)
    lp = fft_filter(d, lambda f: 1 - raised_edge(np.abs(f), 5.0e6, 5.4e6)).real
    return d, ccir405_deemphasis(lp)


def fm_subcarrier(d, fsub, freqs):
    """Sound subcarrier of the discriminator output: injection (Hz) and the
    audio tones (deviation in Hz after 50 us de-emphasis)."""
    n = np.arange(len(d))
    z = d * np.exp(-2j * np.pi * fsub * n / FS)
    z = signal.resample_poly(z, 1, 50, window=("kaiser", 8.0))
    fs = FS / 50
    z = np.convolve(z, signal.firwin(129, 120e3, fs=fs), "same")
    inj = 2 * np.median(np.abs(z[200:-200]))
    dev = np.angle(z[1:] * np.conj(z[:-1])) * fs / (2 * np.pi)
    from fractions import Fraction
    r = Fraction(32000, int(fs)).limit_denominator(1000)
    a = signal.resample_poly(deemph50(dev, fs), r.numerator, r.denominator)[3200:]
    amps, res = tones(a, 32000, freqs)
    return inj, amps, res


# ---------------------------------------------------------------------------


def db(x):
    return 10 * np.log10(x)


def dbfs(a):
    """Level of a sine of peak amplitude a (full scale 1.0) in dBFS."""
    return 20 * np.log10(a + 1e-20)


def j17_loss(f):
    """ITU-T J.17 pre-emphasis, 0 dB at high frequencies (dB, negative)."""
    w = 2 * np.pi * f / 3000
    return -10 * np.log10((75 + w * w) / (1 + w * w))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("file")
    ap.add_argument("system", choices=["pal", "secam", "fm"])
    ap.add_argument("--fm-deviation", type=float, default=8e6, help="FM-ATV: Hz per volt at the cross-over")
    ap.add_argument("--subcarrier", type=float, default=6.5e6, help="FM-ATV: sound subcarrier, Hz")
    ap.add_argument("--inverted", action="store_true", help="System L' (spectrum inverted)")
    ap.add_argument("--nicam", action="store_true")
    ap.add_argument("--teletext", action="store_true")
    ap.add_argument("--wss", default="", help="expected WSS group 1 text")
    ap.add_argument("--label", default="TVForge")
    ap.add_argument("--start", type=float, default=1.0)
    ap.add_argument("--secs", type=float, default=0.5)
    ap.add_argument("--tones", default="1000", help="tones in L,R (Hz), e.g. 1000,400")
    ap.add_argument("--no-bars", action="store_true", help="picture is not the TVForge test pattern")
    a = ap.parse_args()
    secam = a.system == "secam"
    tl, tr = (float(t) for t in (a.tones.split(",") + [a.tones])[:2])
    if a.system == "fm":
        global FS, LINE, US, FRAME
        FS, LINE, US = 20e6, 1280, 20.0
        FRAME = 625 * LINE
        return main_fm(a, tl, tr)

    n = int(a.secs * FS)
    raw = np.fromfile(a.file, dtype=np.int8, count=2 * n, offset=2 * int(a.start * FS))
    x = (raw[0::2].astype(np.float32) + 1j * raw[1::2].astype(np.float32)) / 127.0
    print(f"{a.file}: {a.system}{' (L)' if secam and not a.inverted else ''}{' L-prime' if a.inverted else ''}, "
          f"{len(x) / FS:.2f} s from {a.start:.1f} s")
    clip = np.mean((np.abs(raw) >= 127))
    print(f"  peak |I|,|Q| = {np.max(np.abs(raw))}, samples at full scale {clip * 100:.4f} %")

    sound_f = 6.5e6 if secam else 5.5e6
    print("RF")
    # the sound carrier must be on the right side of the vision carrier
    if secam:
        side = tone_freq(x, (-1 if a.inverted else 1) * sound_f)
        check("AM sound carrier %+.3f MHz from vision" % ((-1 if a.inverted else 1) * sound_f / 1e6),
              abs(side - (-1 if a.inverted else 1) * sound_f) < 30, f"{side / 1e6:+.6f} MHz")
    if a.inverted:
        x = np.conj(x)           # L' -> L: a receiver for L' sees the same IF
    p_other = band_power(x, -sound_f - 100e3, -sound_f + 100e3)
    p_snd = band_power(x, sound_f - 150e3, sound_f + 150e3)
    check("no sound carrier on the wrong side", p_other < p_snd * 1e-4, f"{db(p_other / p_snd):.1f} dB")

    print("Video")
    v = demod_video(x, secam, a.nicam)
    h0, line1, tip, blank = analyse_sync(v, secam)
    if line1 is None:
        return
    print(f"  line 1 at sample {line1}")
    white_sign = 1 if secam else -1
    rows1 = list(range(60, 150))
    rows2 = list(range(373, 463))
    global CHECK_LEVELS
    CHECK_LEVELS = not a.no_bars
    if a.no_bars:
        # white from the sync amplitude: sync / picture = 3 / 7 (625 lines)
        scale = 1.0 / (abs(blank - tip) * 7 / 3)
        print("  picture not checked (not the test pattern); white from sync x 7/3")
    else:
        a0, scale = decode_bars(v, line1, blank, white_sign, secam, rows1 + rows2, "bars")
    white = blank + white_sign * 1.0 / scale
    peak = white if secam else tip
    print(f"  RF levels (% of peak carrier): sync {tip / peak * 100:.1f}, blanking {blank / peak * 100:.1f}, "
          f"white {white / peak * 100:.1f}")
    if a.no_bars:
        print("  (white level not measurable on this picture: level checks skipped)")
    elif secam:
        check("System L levels (BT.1701: sync 5 +/- 2 %, blanking 30 +/- 2 %, white 100 %)",
              0.03 <= tip / peak <= 0.07 and abs(blank / peak - 0.30) <= 0.02, "positive modulation")
    else:
        check("System B/G levels (BT.1701: blanking 75 +/- 2.5 %, peak white 10..15 %)",
              0.725 <= blank / peak <= 0.775 and 0.10 <= white / peak <= 0.15, "negative modulation")
    print(f"  sync/picture ratio {abs(blank - tip) / abs(white - blank):.3f} (3/7 = 0.429 in video)")

    if a.wss:
        print("WSS")
        got = decode_wss(v, line1, blank, white_sign, scale)
        check("WSS signals " + a.wss, got == a.wss, got)

    if a.teletext:
        print("Teletext")
        nfr = int((len(v) - line1) // FRAME)
        pk, he, pe = decode_teletext(v, line1, blank, white_sign, scale, nfr)
        heads = [p for p in pk if p[2] == 0]
        pages = sorted({p[3] for p in heads if p[3]})
        print(f"  {len(pk)} packets in {nfr} frames, {len(heads)} headers, pages {pages}")
        check("teletext Hamming / parity", he == 0 and pe == 0, f"{he} Hamming, {pe} parity errors")
        if heads:
            print(f"  header: [{heads[0][4]}]")
        check("teletext header shows the service name", any(a.label in p[4] for p in heads))
        rows = [p for p in pk if 0 < p[2] < 26]
        for p in rows[:4]:
            print(f"    M{p[1]} row {p[2]:2d}: {p[4]}")

    print("Sound")
    p_vis = abs(peak) ** 2
    if secam:
        amps, res, pc = am_sound(x, sound_f, [tl] if tl == tr else [tl, tr])
        want = 16.0 if a.nicam else 10.0
        print(f"  AM: carrier {db(p_vis / pc):.1f} dB below peak vision")
        if not a.no_bars:
            check("AM sound carrier %s (%.0f dB)" % ("40:1" if a.nicam else "10:1", want), abs(db(p_vis / pc) - want) < 0.5)
        print("  modulation depth " + ", ".join(f"{f:.0f} Hz {m * 100:.2f} %" for f, m in zip([tl, tr], amps))
              + f", residual {db(res ** 2 / (sum(m * m for m in amps) / 2)):.1f} dB")
        check("AM sound demodulates the tone(s)", min(amps) > 0.01 and res < 0.1 * max(amps))
    else:
        amps, res, pc = fm_sound(x, sound_f, [tl] if tl == tr else [tl, tr])
        print(f"  FM: carrier {db(p_vis / pc):.1f} dB below peak vision")
        check("FM sound carrier 20:1 (13 dB)", abs(db(p_vis / pc) - 13.0) < 0.5)
        print("  deviation " + ", ".join(f"{f:.0f} Hz {d / 1e3:.2f} kHz" for f, d in zip([tl, tr], amps))
              + f", residual {db(res ** 2 / (sum(d * d for d in amps) / 2)):.1f} dB")
        check("FM sound demodulates the tone(s)", min(amps) > 500 and res < 0.05 * max(amps))
        check("FM carrier at %.1f MHz (mean frequency)" % (sound_f / 1e6), abs(FM_OFFSET) < 50,
              f"{FM_OFFSET:+.1f} Hz")

    if a.nicam:
        print("NICAM 728")
        r = nicam(x, 5.85e6, 0.4)
        want = 27.0 if secam else 20.0
        print(f"  carrier {db(p_vis / r['power']):.1f} dB below peak vision, "
              f"phase error rms {NICAM_PERR[0]:.2f} deg, max {NICAM_PERR[1]:.1f} deg")
        if not (a.no_bars and secam):
            check("NICAM carrier %s (%.0f dB)" % ("500:1" if secam else "100:1", want),
                  abs(db(p_vis / r["power"]) - want) < 0.5)
        check("NICAM frame alignment word every 728 bits", r["faw"][0] == r["faw"][1], "%d/%d frames" % r["faw"])
        check("NICAM stereo mode (C1C2C3 = 000)", all(c == (0, 0, 0) for c in r["ctrl"]))
        fl = r["flags"]
        runs = "".join(str(b) for b in fl)
        check("NICAM frame flag: 8 ones, 8 zeros", "1111111100000000" in runs + runs)
        check("NICAM parity (after scale factor removal)", r["parity_errors"] == 0, f"{r['parity_errors']} errors")
        L, R = r["L"], r["R"]
        al, resl = tones(L[1600:], 32000, [tl, tr] if tl != tr else [tl])
        ar, resr = tones(R[1600:], 32000, [tl, tr] if tl != tr else [tl])
        el, er = -18 + j17_loss(tl), -18 + j17_loss(tr)
        if tl != tr:
            print(f"  left : {tl:.0f} Hz {dbfs(al[0]):.2f} dBFS, {tr:.0f} Hz {dbfs(al[1]):.1f} dBFS")
            print(f"  right: {tl:.0f} Hz {dbfs(ar[0]):.1f} dBFS, {tr:.0f} Hz {dbfs(ar[1]):.2f} dBFS")
            check("NICAM left = %d Hz, right = %d Hz, separation > 60 dB" % (tl, tr),
                  dbfs(al[0]) - dbfs(al[1]) > 60 and dbfs(ar[1]) - dbfs(ar[0]) > 60)
            check("NICAM levels = -18 dBFS + J.17 pre-emphasis (+/-0.3 dB)",
                  abs(dbfs(al[0]) - el) < 0.3 and abs(dbfs(ar[1]) - er) < 0.3,
                  f"expected {el:.2f} / {er:.2f} dBFS")
            sl = db(resl ** 2 / (al[0] ** 2 / 2))
            sr = db(resr ** 2 / (ar[1] ** 2 / 2))
        else:
            print(f"  left {dbfs(al[0]):.2f} dBFS, right {dbfs(ar[0]):.2f} dBFS at {tl:.0f} Hz")
            sl = db(resl ** 2 / (al[0] ** 2 / 2))
            sr = db(resr ** 2 / (ar[0] ** 2 / 2))
            check("NICAM tone on both channels at -18 dBFS + J.17 (+/-0.3 dB)",
                  abs(dbfs(al[0]) - el) < 0.3 and abs(dbfs(ar[0]) - el) < 0.3, f"expected {el:.2f} dBFS")
        # 14-bit coding of a tone of amplitude A: quantisation noise floor
        # 1/sqrt(12) LSB of 1/8192 -> SNR = 20 log(A 8192 / sqrt(2) / 0.289)
        ql = -20 * np.log10(al[0] * 8192 / np.sqrt(2) / 0.2887)
        qr = -20 * np.log10((ar[1] if tl != tr else ar[0]) * 8192 / np.sqrt(2) / 0.2887)
        print(f"  noise + distortion: left {sl:.1f} dB, right {sr:.1f} dB "
              f"(14-bit quantisation floor {ql:.1f} / {qr:.1f} dB)")
        check("NICAM audio at the 14-bit quantisation floor (+3 dB)", sl < ql + 3 and sr < qr + 3)

    nfail = sum(1 for _, ok in results if not ok)
    print(f"RESULT: {len(results) - nfail}/{len(results)} checks passed")
    sys.exit(1 if nfail else 0)


def main_fm(a, tl, tr):
    n = int(a.secs * FS)
    raw = np.fromfile(a.file, dtype=np.int8, count=2 * n, offset=2 * int(a.start * FS))
    x = (raw[0::2].astype(np.float32) + 1j * raw[1::2].astype(np.float32)) / 127.0
    print(f"{a.file}: FM-ATV, {len(x) / FS:.2f} s from {a.start:.1f} s, {a.fm_deviation / 1e6:.1f} MHz/V, "
          f"subcarrier {a.subcarrier / 1e6:.2f} MHz")
    print("RF")
    env = np.abs(x)
    check("constant envelope (FM)", np.std(env) / np.mean(env) < 0.02, f"sd/mean {np.std(env) / np.mean(env):.4f}, "
          f"peak |I|,|Q| {np.max(np.abs(raw))}")
    f, p = signal.welch(x, FS, nperseg=4096, return_onesided=False)
    f, p = np.fft.fftshift(f), np.fft.fftshift(p)
    c = np.cumsum(p) / np.sum(p)
    lo, hi = f[np.searchsorted(c, 0.005)], f[np.searchsorted(c, 0.995)]
    print(f"  99 % power bandwidth {lo / 1e6:+.2f} .. {hi / 1e6:+.2f} MHz ({(hi - lo) / 1e6:.1f} MHz)")
    d, v = fm_front_end(x)
    print("Video (discriminator, CCIR 405-1 de-emphasis; levels in Hz of deviation)")
    h0, line1, tip, blank = analyse_sync(v, True)
    if line1 is None:
        return
    print(f"  line 1 at sample {line1}")
    rows = list(range(60, 150)) + list(range(373, 463))
    a0, scale = decode_bars(v, line1, blank, 1, False, rows, "bars")
    white = blank + 1.0 / scale
    pp = white - tip
    print(f"  sync tip {tip / 1e6:+.3f} MHz, blanking {blank / 1e6:+.3f} MHz, white {white / 1e6:+.3f} MHz")
    check("deviation sync tip to white = %.1f MHz (+/-3 %%)" % (a.fm_deviation / 1e6),
          abs(pp / a.fm_deviation - 1) < 0.03, f"{pp / 1e6:.3f} MHz")
    check("blanking at 30 % of sync to white (3:7)", abs((blank - tip) / pp - 0.3) < 0.02,
          f"{(blank - tip) / pp * 100:.1f} %")
    check("carrier centred (sync and white symmetrical, +/-2 %)", abs((tip + white) / 2) < 0.02 * pp,
          f"{(tip + white) / 2 / 1e3:+.1f} kHz")
    if a.wss:
        print("WSS")
        got = decode_wss(v, line1, blank, 1, scale)
        check("WSS signals " + a.wss, got == a.wss, got)
    if a.teletext:
        print("Teletext")
        nfr = int((len(v) - line1) // FRAME)
        pk, he, pe = decode_teletext(v, line1, blank, 1, scale, nfr)
        heads = [q for q in pk if q[2] == 0]
        pages = sorted({q[3] for q in heads if q[3]})
        print(f"  {len(pk)} packets in {nfr} frames, pages {pages}")
        check("teletext Hamming / parity", he == 0 and pe == 0 and len(pk) > 0, f"{he} Hamming, {pe} parity errors")
        check("teletext header shows the service name", any(a.label in q[4] for q in heads))
    print("Sound subcarrier")
    freqs = [tl] if tl == tr else [tl, tr]
    inj, amps, res = fm_subcarrier(d, a.subcarrier, freqs)
    check("subcarrier injection: main carrier deviation 0.2 x %.2f MHz (+/-5 %%)" % (a.subcarrier / 1e6),
          abs(inj / (0.2 * a.subcarrier) - 1) < 0.05, f"{inj / 1e6:.3f} MHz")
    print("  deviation " + ", ".join(f"{fr:.0f} Hz {dv / 1e3:.2f} kHz" for fr, dv in zip(freqs, amps))
          + f", residual {db(res ** 2 / (sum(dv * dv for dv in amps) / 2)):.1f} dB")
    want = 50e3 * 10 ** (-18 / 20) / (1 if tl == tr else 2)
    check("sound: -18 dBFS tone at +/-%.2f kHz of +/-50 kHz (+/-0.3 dB)" % (want / 1e3),
          all(abs(20 * np.log10(dv / want)) < 0.3 for dv in amps), "")
    check("sound clean (residual < -40 dB)", db(res ** 2 / (sum(dv * dv for dv in amps) / 2)) < -40)
    nfail = sum(1 for _, ok in results if not ok)
    print(f"RESULT: {len(results) - nfail}/{len(results)} checks passed")
    sys.exit(1 if nfail else 0)


if __name__ == "__main__":
    main()
