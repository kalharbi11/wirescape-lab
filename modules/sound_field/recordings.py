#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Manage the built-in recordings of the Sound Field module.

Run from anywhere (standard library only, Python 3.9+):

  python recordings.py add FILE.wav --id ID --name NAME --author AUTHOR --link URL --licence TEXT
                                    [--what TEXT] [--changes TEXT] [--start S] [--seconds S] [--lowpass HZ]
  python recordings.py sync
  python recordings.py check
  python recordings.py generate --out FILE.cpp          (one file with every recording)
  python recordings.py generate --out-dir DIR           (one .cpp per recording plus the table)
  python recordings.py generate --out FILE.cpp --asset FILE.bin   (web: samples in a separate fetched file)

THE ORDER OF THE LIST IS PERMANENT once a build has shipped: patches store a recording
by its position (source 2 = first recording, 3 = second, ...). Only ever append.
Don't rename ids, remove or reorder entries.

add    reads a WAV (any rate; 8/16/24/32-bit integer or 32-bit float; mono or stereo), mixes to
       mono, low-passes and resamples to 22050 Hz (windowed sinc), high-passes gently (2nd
       order, 90 Hz), sets the level (RMS -26 dBFS, but never above a -1.5 dBFS peak),
       crossfades the end into the start (equal power, 1.5 s, less for clips under 5 s) so that reading can wrap
       without a click, writes recordings/<id>.wav (mono, 16-bit, 22050 Hz), appends to
       recordings/recordings.json and then runs sync. The web app is public: use only
       files that are CC0 or public domain, or that you made yourself.
sync   rewrites recordings.h, the t1..t7 `_source` choices and maximum in presentation.json,
       and the peaks in panel.json (if it exists), all from recordings/recordings.json.
check  exits 1 if sync would change a file, or a WAV is missing or in the wrong format.
generate  writes the C++ data file (kRecordings). Deterministic; leaves the file alone when
       the content is unchanged. CMake calls it at build time.
"""
import argparse
import array
import json
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REC_DIR = os.path.join(HERE, "recordings")
MANIFEST = os.path.join(REC_DIR, "recordings.json")
HEADER = os.path.join(HERE, "recordings.h")
PRESENTATION = os.path.join(HERE, "presentation.json")
PANEL = os.path.join(HERE, "panel.json")

RATE = 22050
TARGET_RMS_DB = -26.0   # RMS target of every recording (so they sound about equally loud)
PEAK_CEIL_DB = -1.5     # never louder than this peak
XFADE_S = 1.5
HP_HZ = 90.0
PEAKS_N = 96
TILES = 7
NOTE = ("The order of this list is permanent once shipped: patches store a recording by its "
        "position (source 2 = first, 3 = second, ...). Only append; never rename ids, remove "
        "or reorder. Edit with recordings.py, not by hand. The web app is public: CC0, public "
        "domain or your own recordings only.")


# ---------------------------------------------------------------- WAV in / out
def read_wav(path):
    """Return (rate, channels, list of per-channel float lists in -1..1)."""
    with open(path, "rb") as f:
        b = f.read()
    if len(b) < 12 or b[:4] != b"RIFF" or b[8:12] != b"WAVE":
        raise ValueError("not a RIFF/WAVE file")
    pos, fmt, data = 12, None, None
    while pos + 8 <= len(b):
        cid, size = b[pos:pos + 4], struct.unpack_from("<I", b, pos + 4)[0]
        body = pos + 8
        if cid == b"fmt ":
            fmt = struct.unpack_from("<HHIIHH", b, body)
            if fmt[0] == 0xFFFE and size >= 26:
                fmt = (struct.unpack_from("<H", b, body + 24)[0],) + fmt[1:]
        elif cid == b"data":
            data = b[body:body + size] if size != 0xFFFFFFFF else b[body:]
        pos = body + size + (size & 1)
    if fmt is None or data is None:
        raise ValueError("missing fmt or data chunk")
    tag, ch, rate, _, _, bits = fmt
    if ch < 1 or rate < 1000:
        raise ValueError("bad channel count or rate")
    bps = bits // 8
    n = len(data) // (bps * ch)
    data = data[:n * bps * ch]
    if tag == 1 and bits == 8:
        v = [(x - 128) / 128.0 for x in data]
    elif tag == 1 and bits == 16:
        v = [x / 32768.0 for x in struct.unpack("<%dh" % (n * ch), data)]
    elif tag == 1 and bits == 24:
        raw = array.array("i", [0] * (n * ch))
        v = []
        for i in range(0, len(data), 3):
            x = data[i] | (data[i + 1] << 8) | (data[i + 2] << 16)
            v.append((x - (1 << 24) if x & 0x800000 else x) / 8388608.0)
    elif tag == 1 and bits == 32:
        v = [x / 2147483648.0 for x in struct.unpack("<%di" % (n * ch), data)]
    elif tag == 3 and bits == 32:
        v = list(struct.unpack("<%df" % (n * ch), data))
    elif tag == 3 and bits == 64:
        v = list(struct.unpack("<%dd" % (n * ch), data))
    else:
        raise ValueError("unsupported WAV format (tag %d, %d-bit)" % (tag, bits))
    return rate, ch, [v[c::ch] for c in range(ch)]


def wav_bytes(samples16, rate):
    data = struct.pack("<%dh" % len(samples16), *samples16)
    return (b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVE" +
            b"fmt " + struct.pack("<IHHIIHH", 16, 1, 1, rate, rate * 2, 2, 16) +
            b"data" + struct.pack("<I", len(data)) + data)


def read_pcm16_mono(path):
    """Strict reader for a prepared recording; returns list of ints."""
    with open(path, "rb") as f:
        b = f.read()
    rate, ch, chans = None, None, None
    rate, ch, chans = read_wav(path)
    if rate != RATE or ch != 1:
        raise ValueError("%s: must be mono %d Hz (is %d ch, %d Hz)" % (path, RATE, ch, rate))
    # the 16-bit check: the header's bits field
    if struct.unpack_from("<H", b, 34)[0] != 16 or struct.unpack_from("<H", b, 20)[0] != 1:
        raise ValueError("%s: must be 16-bit PCM" % path)
    return [int(round(x * 32768.0)) for x in chans[0]]


def write_if_changed(path, data):
    """Write bytes (LF endings already) only when different. Returns True if written."""
    try:
        with open(path, "rb") as f:
            if f.read() == data:
                return False
    except OSError:
        pass
    d = os.path.dirname(path)
    if d:
        os.makedirs(d, exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)
    return True


# ---------------------------------------------------------------- DSP
def bessel_i0(x):
    s, t, k = 1.0, 1.0, 1
    while t > 1e-12 * s:
        t *= (x / (2.0 * k)) ** 2
        s += t
        k += 1
    return s


def resample(x, rin, rout, zeros=16, beta=8.0, phases=2048):
    """Kaiser-windowed sinc low-pass + resample, polyphase table with `phases` fractions."""
    if rin == rout:
        return list(x)
    fc = 0.5 * min(1.0, rout / float(rin)) * 0.93        # cycles per input sample
    half = int(math.ceil(zeros / (2.0 * fc)))
    taps = 2 * half
    i0b = bessel_i0(beta)
    table = []
    for p in range(phases):
        frac = p / float(phases)
        row = []
        for k in range(-half + 1, half + 1):
            t = k - frac
            r = t / half
            w = bessel_i0(beta * math.sqrt(max(0.0, 1 - r * r))) / i0b if abs(r) < 1 else 0.0
            a = 2 * fc * t
            s = 1.0 if a == 0 else math.sin(math.pi * a) / (math.pi * a)
            row.append(2 * fc * s * w)
        table.append(row)
    n_out = int(len(x) * rout / float(rin))
    step = rin / float(rout)
    pad = [0.0] * half
    xs = pad + list(x) + [0.0] * (half + 2)
    out = []
    mul = lambda a, b: a * b
    for j in range(n_out):
        pos = j * step
        i = int(pos)
        p = int((pos - i) * phases + 0.5)
        if p == phases:
            p, i = 0, i + 1
        seg = xs[i + 1:i + 1 + taps]           # input samples i-half+1 .. i+half
        out.append(sum(map(mul, seg, table[p])))
    return out


def highpass(x, fc, rate):
    """2nd-order Butterworth high-pass (RBJ biquad), forward only."""
    w0 = 2 * math.pi * fc / rate
    cw, al = math.cos(w0), math.sin(w0) / (2 * 0.70710678)
    b0, b1, b2 = (1 + cw) / 2, -(1 + cw), (1 + cw) / 2
    a0, a1, a2 = 1 + al, -2 * cw, 1 - al
    b0, b1, b2, a1, a2 = b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0
    x1 = x2 = y1 = y2 = 0.0
    # start the state at the first sample so a DC offset does not ring in
    if x:
        x1 = x2 = x[0]
        y1 = y2 = 0.0
    out = []
    for v in x:
        y = b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1, y2, y1 = x1, v, y1, y
        out.append(y)
    return out


def lowpass(x, fc, rate, sections=3):
    """Optional clean-up: cascaded 2nd-order Butterworth low-pass (steep: 18 dB/octave x 2)."""
    w0 = 2 * math.pi * fc / rate
    cw, al = math.cos(w0), math.sin(w0) / (2 * 0.70710678)
    b0, b1, b2 = (1 - cw) / 2, 1 - cw, (1 - cw) / 2
    a0, a1, a2 = 1 + al, -2 * cw, 1 - al
    b0, b1, b2, a1, a2 = b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0
    for _ in range(sections):
        x1 = x2 = y1 = y2 = 0.0
        out = []
        for v in x:
            y = b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
            x2, x1, y2, y1 = x1, v, y1, y
            out.append(y)
        x = out
    return x


def rms_db(x):
    if not x:
        return -120.0
    return 10 * math.log10(max(sum(v * v for v in x) / len(x), 1e-20))


def prepare(path, start=0.0, seconds=None, lowpass_hz=None, log=print):
    rate, ch, chans = read_wav(path)
    n = len(chans[0])
    mono = [sum(c[i] for c in chans) / ch for i in range(n)] if ch > 1 else chans[0]
    a = int(round(start * rate))
    b = n if seconds is None else min(n, a + int(round(seconds * rate)))
    if a >= b:
        raise ValueError("--start/--seconds select nothing (file is %.2f s)" % (n / rate))
    mono = mono[a:b]
    x = resample(mono, rate, RATE)
    x = highpass(x, HP_HZ, RATE)
    if lowpass_hz:
        x = lowpass(x, lowpass_hz, RATE)
    xf = min(int(XFADE_S * RATE), int(0.3 * len(x)))     # shorter clips get a shorter fade (30 % at most)
    if len(x) < 2 * RATE:
        raise ValueError("selection too short: need at least 2 s")
    m = len(x) - xf
    y = x[:m]
    for i in range(xf):                       # equal power: head fades in, the tail past m fades out
        t = (i + 0.5) / xf * math.pi / 2
        y[i] = x[i] * math.sin(t) + x[m + i] * math.cos(t)
    peak = max(abs(v) for v in y) or 1e-9
    gain = 10 ** (TARGET_RMS_DB / 20.0) / (10 ** (rms_db(y) / 20.0))
    ceil = 10 ** (PEAK_CEIL_DB / 20.0)
    limited = peak * gain > ceil
    if limited:
        gain = ceil / peak
    y = [max(-1.0, min(1.0, v * gain)) for v in y]
    log("  %.2f s in, %.2f s out, gain %+.1f dB, RMS %.1f dBFS, peak %.1f dBFS%s" % (
        (b - a) / rate, len(y) / RATE, 20 * math.log10(gain), rms_db(y),
        20 * math.log10(max(abs(v) for v in y) or 1e-9), " (limited by the peak ceiling)" if limited else ""))
    return [int(round(v * 32767.0)) for v in y], limited


# ---------------------------------------------------------------- manifest
def load_manifest():
    with open(MANIFEST, "r", encoding="utf-8") as f:
        return json.load(f)


def dump_json(d):
    return (json.dumps(d, indent=1, ensure_ascii=False) + "\n").encode("utf-8")


def wav_path(rec):
    return os.path.join(REC_DIR, rec["id"] + ".wav")


def peaks_hex(s):
    n = len(s)
    out = []
    raw = []
    for i in range(PEAKS_N):
        a, b = i * n // PEAKS_N, max(i * n // PEAKS_N + 1, (i + 1) * n // PEAKS_N)
        raw.append(max((abs(v) for v in s[a:b]), default=0))
    top = max(raw) or 1
    for v in raw:
        out.append("%02x" % int(round(math.sqrt(v / float(top)) * 255)))
    return "".join(out)


def header_text(count):
    return ("// SPDX-License-Identifier: GPL-3.0-only\n"
            "// Generated by recordings.py sync. Do not edit.\n"
            "#pragma once\n"
            "#include <cstdint>\n"
            "namespace sound_field {\n"
            "constexpr uint32_t kRecordingCount = %d;\n"
            "struct Recording { const char *id, *name; const int16_t *samples; uint32_t frames, rate; };\n"
            "extern const Recording kRecordings[kRecordingCount];\n"
            "}\n" % count).encode()


def presentation_bytes(man):
    with open(PRESENTATION, "rb") as f:
        d = json.loads(f.read().decode("utf-8"))
    choices = [{"value": 0, "label": "Empty"}, {"value": 1, "label": "Live input"}]
    choices += [{"value": 2 + i, "label": r["name"]} for i, r in enumerate(man["recordings"])]
    for p in d["parameters"]:
        if p["id"] in ["t%d_source" % k for k in range(1, TILES + 1)]:
            p["choices"] = [dict(c) for c in choices]
            p["maximum"] = 1 + len(man["recordings"])
    return dump_json(d)


def find_array(text, key):
    """Span (start, end) of the [...] after `"key":` in raw JSON text, or None."""
    k = text.find('"%s"' % key)
    while k >= 0:
        j = k + len(key) + 2
        while j < len(text) and text[j] in " \t\r\n":
            j += 1
        if j < len(text) and text[j] == ":":
            j += 1
            while j < len(text) and text[j] in " \t\r\n":
                j += 1
            if j < len(text) and text[j] == "[":
                depth, i, ins = 0, j, False
                while i < len(text):
                    c = text[i]
                    if ins:
                        if c == "\\":
                            i += 1
                        elif c == '"':
                            ins = False
                    elif c == '"':
                        ins = True
                    elif c == "[":
                        depth += 1
                    elif c == "]":
                        depth -= 1
                        if depth == 0:
                            return j, i + 1
                    i += 1
        k = text.find('"%s"' % key, k + 1)
    return None


def panel_bytes(man, samples):
    """New panel.json bytes, or None when the file doesn't exist.
    Replaces paneOptions.soundfield.recordings in place (the file keeps its hand formatting)."""
    if not os.path.exists(PANEL):
        return None
    with open(PANEL, "rb") as f:
        text = f.read().decode("utf-8")
    items = ['{"name": %s, "seconds": %s, "peaks": "%s"}' % (
        json.dumps(r["name"], ensure_ascii=False), ("%.1f" % (len(s) / float(RATE))), peaks_hex(s))
        for r, s in zip(man["recordings"], samples)]
    new = "[\n" + ",\n".join("    " + it for it in items) + "\n   ]" if items else "[]"
    span = find_array(text, "recordings")
    if span is not None:
        return (text[:span[0]] + new + text[span[1]:]).encode("utf-8")
    d = json.loads(text)
    d.setdefault("paneOptions", {}).setdefault("soundfield", {})["recordings"] = [
        {"name": r["name"], "seconds": round(len(s) / float(RATE), 1), "peaks": peaks_hex(s)}
        for r, s in zip(man["recordings"], samples)]
    return dump_json(d)


def load_all(man):
    return [read_pcm16_mono(wav_path(r)) for r in man["recordings"]]


def outputs(man, samples):
    o = [(HEADER, header_text(len(man["recordings"]))), (PRESENTATION, presentation_bytes(man))]
    pb = panel_bytes(man, samples)
    if pb is not None:
        o.append((PANEL, pb))
    return o


def cmd_sync(args):
    man = load_manifest()
    for path, data in outputs(man, load_all(man)):
        print(("wrote " if write_if_changed(path, data) else "unchanged ") + os.path.relpath(path))
    return 0


def cmd_check(args):
    try:
        man = load_manifest()
        ids = [r["id"] for r in man["recordings"]]
        if len(set(ids)) != len(ids):
            raise ValueError("duplicate ids")
        for r in man["recordings"]:
            if len(r["name"]) > 18:
                raise ValueError("name longer than 18 characters: " + r["name"])
        samples = load_all(man)
    except (OSError, ValueError, KeyError) as e:
        print("check failed:", e)
        return 1
    bad = 0
    for path, data in outputs(man, samples):
        try:
            same = open(path, "rb").read() == data
        except OSError:
            same = False
        if not same:
            print("out of date: " + os.path.relpath(path) + "  (run: python recordings.py sync)")
            bad += 1
    if not bad:
        print("ok: %d recordings" % len(man["recordings"]))
    return 1 if bad else 0


def cmd_add(args):
    import re
    if not re.match(r"^[a-z][a-z0-9_]{0,31}$", args.id):
        print("--id must be lower case letters, digits and _ (starting with a letter, max 32)")
        return 2
    if len(args.name) > 18:
        print("--name must be 18 characters or fewer")
        return 2
    man = load_manifest()
    if any(r["id"] == args.id for r in man["recordings"]):
        print("refused: id '%s' already exists (ids are permanent)" % args.id)
        return 2
    print("Reading %s" % args.file)
    try:
        s16, _ = prepare(args.file, args.start, args.seconds, args.lowpass)
    except (OSError, ValueError) as e:
        print("failed:", e)
        return 1
    changes = ("mixed to mono, low-passed and resampled to 22050 Hz, high-passed at 90 Hz, "
               "level matched (RMS -26 dBFS, peak at most -1.5 dBFS), end crossfaded into the start (up to 1.5 s)")
    if args.start or args.seconds:
        changes = "cut to %s s from %s s; " % (args.seconds if args.seconds else "end", args.start) + changes
    if args.lowpass:
        changes = "low-passed at %g Hz (6th order) to take out hiss; " % args.lowpass + changes
    if args.changes:
        changes = args.changes + "; " + changes
    man["recordings"].append({
        "id": args.id, "name": args.name, "what": args.what or args.name, "author": args.author,
        "link": args.link, "licence": args.licence, "fetched": args.fetched, "changes": changes})
    os.makedirs(REC_DIR, exist_ok=True)
    write_if_changed(os.path.join(REC_DIR, args.id + ".wav"), wav_bytes(s16, RATE))
    write_if_changed(MANIFEST, dump_json(man))
    cmd_sync(args)
    print("REMINDER: the web app is public. Everything in recordings.json (author, link, licence) "
          "is shown and the sound is downloaded by every visitor. Only use CC0, public domain or your own.")
    print("Added '%s' as source %d. Rebuild to hear it." % (args.id, 1 + len(man["recordings"])))
    return 0


def cpp_array(name, s):
    lines = []
    for i in range(0, len(s), 24):
        lines.append(",".join(str(v) for v in s[i:i + 24]))
    return "static const int16_t %s[%d] = {\n%s\n};\n" % (name, len(s), ",\n".join(lines))


def cmd_generate(args):
    man = load_manifest()
    recs = man["recordings"]
    samples = load_all(man)
    head = ("// SPDX-License-Identifier: GPL-3.0-only\n// Generated by recordings.py generate. Do not edit.\n")
    table = ("namespace sound_field {\nconst Recording kRecordings[kRecordingCount] = {\n" +
             "".join('  {%s, %s, %s, %d, %d},\n' % (
                 json.dumps(r["id"]), json.dumps(r["name"]),
                 "kData%d" % i, len(s), RATE) for i, (r, s) in enumerate(zip(recs, samples))) +
             "};\n}\n")
    if args.out and args.asset:
        # Web build: the samples are a separate file the page fetches only for a patch that uses Sound Field.
        # The wasm holds a zeroed buffer (no bytes in the download) that the page fills (wsw_recordings).
        total = sum(len(s) for s in samples)
        blob = b"".join(struct.pack("<%dh" % len(s), *s) for s in samples)
        offsets, at = [], 0
        for s in samples:
            offsets.append(at)
            at += len(s)
        table_asset = ("const Recording kRecordings[kRecordingCount] = {\n" +
                       "".join('  {%s, %s, kAssetSamples + %d, %d, %d},\n' % (
                           json.dumps(r["id"]), json.dumps(r["name"]), o, len(s), RATE)
                           for r, s, o in zip(recs, samples, offsets)) + "};\n")
        txt = (head + '#include "recordings.h"\nnamespace sound_field {\n' +
               "// Filled at run time from %s (little-endian int16, recordings in order).\n" %
               os.path.basename(args.asset) +
               "alignas(4) int16_t kAssetSamples[%d];\nextern const uint32_t kAssetSampleCount = %d;\n" % (total, total) +
               table_asset + "}\n")
        a = write_if_changed(args.out, txt.encode())
        b = write_if_changed(args.asset, blob)
        print(("wrote " if a or b else "unchanged ") + args.out + " + " + args.asset)
        return 0
    if args.out:
        txt = (head + '#include "recordings.h"\nnamespace {\n' +
               "".join(cpp_array("kData%d" % i, s) for i, s in enumerate(samples)) + "}\n" +
               table.replace("kData", "kData"))
        # kData arrays live in an anonymous namespace, so the table (in sound_field) sees them
        print(("wrote " if write_if_changed(args.out, txt.encode()) else "unchanged ") + args.out)
        return 0
    if args.out_dir:
        any_w = False
        for i, s in enumerate(samples):
            txt = head + '#include <cstdint>\nnamespace sound_field_data {\nextern const int16_t kData%d[%d];\n' % (i, len(s)) + \
                  "const int16_t kData%d[%d] = {\n" % (i, len(s)) + \
                  ",\n".join(",".join(str(v) for v in s[j:j + 24]) for j in range(0, len(s), 24)) + "\n};\n}\n"
            any_w |= write_if_changed(os.path.join(args.out_dir, "recording_%d.cpp" % i), txt.encode())
        decl = "".join("extern const int16_t kData%d[%d];\n" % (i, len(s)) for i, s in enumerate(samples))
        txt = (head + '#include "recordings.h"\nnamespace sound_field_data {\n' + decl + "}\n" +
               table.replace("kData", "sound_field_data::kData"))
        any_w |= write_if_changed(os.path.join(args.out_dir, "recordings_table.cpp"), txt.encode())
        print("wrote files in " + args.out_dir if any_w else "unchanged " + args.out_dir)
        return 0
    print("generate needs --out FILE.cpp or --out-dir DIR")
    return 2


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sp = ap.add_subparsers(dest="cmd", required=True)
    a = sp.add_parser("add", help="prepare a WAV and append it (the order is permanent)")
    a.add_argument("file")
    a.add_argument("--id", required=True)
    a.add_argument("--name", required=True, help="display name, 18 characters at most")
    a.add_argument("--author", required=True)
    a.add_argument("--link", required=True, help="page of the file")
    a.add_argument("--licence", required=True, help="the licence wording exactly as the page states it")
    a.add_argument("--what", help="one line: what the recording is")
    a.add_argument("--changes", help="extra changes you made before this tool")
    a.add_argument("--fetched", default=__import__("datetime").date.today().isoformat())
    a.add_argument("--start", type=float, default=0.0, help="seconds into the file")
    a.add_argument("--seconds", type=float, default=None, help="length to use")
    a.add_argument("--lowpass", type=float, default=None, help="optional extra low-pass in Hz (steep), e.g. to take out hiss")
    sp.add_parser("sync", help="rewrite recordings.h, presentation.json choices, panel.json peaks")
    sp.add_parser("check", help="exit 1 if sync would change anything or a WAV is wrong")
    g = sp.add_parser("generate", help="write the C++ data file")
    g.add_argument("--out")
    g.add_argument("--out-dir")
    g.add_argument("--asset", help="with --out: write the samples to this file and leave a zeroed buffer in the C++ (web)")
    args = ap.parse_args(argv)
    return {"add": cmd_add, "sync": cmd_sync, "check": cmd_check, "generate": cmd_generate}[args.cmd](args)


if __name__ == "__main__":
    sys.exit(main())
