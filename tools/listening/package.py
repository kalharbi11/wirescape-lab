#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Build a blind, loudness-matched listening package from before/after WAV pairs.

Standard library only. Never writes audio into the repo tree: give --out a
local or temporary folder. No playback, no devices.

Manifest JSON:
  {"items": [{"patch": "apps/studio/patches/x.json", "before": "b.wav",
              "after": "a.wav", "cue": "one question",
              "edit_times": [1.5, 12.25]}]}        # edit_times optional (M4)
Paths are relative to the manifest. With --render, an item without both WAVs may
carry "script" (events JSON) and the package renders them with
--before-render / --after-render (wirescape_render binaries from two builds).

Output: NN-X.wav, NN-Y.wav, cues.md (no key), key.json (separate).
"""
import argparse
import json
import math
import secrets
import struct
import subprocess
import sys
from pathlib import Path
import random
import wave

FULL_SCALE = 1.0


class PackageError(Exception):
    pass


# ---------------------------------------------------------------- WAV I/O
def read_wav(path):
    """Return (rate, channels list of float lists in [-1,1]). PCM 8/16/24/32 or float32."""
    data = Path(path).read_bytes()
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise PackageError(f"not a WAV file: {path}")
    pos, fmt, pcm = 12, None, None
    while pos + 8 <= len(data):
        cid, size = data[pos:pos + 4], struct.unpack("<I", data[pos + 4:pos + 8])[0]
        body = data[pos + 8:pos + 8 + size]
        if cid == b"fmt ":
            tag, ch, rate, _, _, bits = struct.unpack("<HHIIHH", body[:16])
            if tag == 0xFFFE and len(body) >= 26:
                tag = struct.unpack("<H", body[24:26])[0]
            fmt = (tag, ch, rate, bits)
        elif cid == b"data":
            pcm = body
        pos += 8 + size + (size & 1)
    if fmt is None or pcm is None:
        raise PackageError(f"WAV missing fmt or data chunk: {path}")
    tag, ch, rate, bits = fmt
    n = len(pcm) // (bits // 8) // ch * ch
    if tag == 3 and bits == 32:
        vals = list(struct.unpack(f"<{n}f", pcm[:n * 4]))
    elif tag == 1 and bits == 16:
        vals = [v / 32768.0 for v in struct.unpack(f"<{n}h", pcm[:n * 2])]
    elif tag == 1 and bits == 32:
        vals = [v / 2147483648.0 for v in struct.unpack(f"<{n}i", pcm[:n * 4])]
    elif tag == 1 and bits == 24:
        vals = []
        for i in range(n):
            v = int.from_bytes(pcm[3 * i:3 * i + 3], "little", signed=True)
            vals.append(v / 8388608.0)
    elif tag == 1 and bits == 8:
        vals = [(v - 128) / 128.0 for v in pcm[:n]]
    else:
        raise PackageError(f"unsupported WAV format tag={tag} bits={bits}: {path}")
    return rate, [vals[c::ch] for c in range(ch)]


def write_wav(path, rate, channels):
    """Write 24-bit PCM, hard-clamped to full scale."""
    limit = 8388607
    out = bytearray()
    for frame in zip(*channels):
        for s in frame:
            v = max(-limit - 1, min(limit, int(round(s * 8388608.0))))
            out += (v & 0xFFFFFF).to_bytes(3, "little")
    with wave.open(str(path), "wb") as w:
        w.setnchannels(len(channels))
        w.setsampwidth(3)
        w.setframerate(rate)
        w.writeframes(bytes(out))


# ---------------------------------------------------------------- loudness
def _k_weight(x, rate):
    """ITU-R BS.1770-4 K-weighting (shelf + high-pass), coefficients for any rate."""
    f0, g, q = 1681.974450955533, 3.999843853973347, 0.7071752369554196
    k = math.tan(math.pi * f0 / rate)
    vh = 10 ** (g / 20)
    vb = vh ** 0.4996667741545416
    a0 = 1 + k / q + k * k
    b = [(vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0]
    a = [2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0]
    y = _biquad(x, b, a)
    f0, q = 38.13547087602444, 0.5003270373238773
    k = math.tan(math.pi * f0 / rate)
    a0 = 1 + k / q + k * k
    return _biquad(y, [1, -2, 1], [2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0])


def _biquad(x, b, a):
    b0, b1, b2 = b
    a1, a2 = a
    z1 = z2 = 0.0
    y = [0.0] * len(x)
    for i, v in enumerate(x):
        o = b0 * v + z1
        z1 = b1 * v - a1 * o + z2
        z2 = b2 * v - a2 * o
        y[i] = o
    return y


def integrated_loudness(rate, channels):
    """LUFS per BS.1770-4 with 400 ms blocks, 75 % overlap, -70 and -10 LU gates.
    Channels are weighted 1.0 each (mono and stereo). Returns -inf for silence."""
    weighted = [_k_weight(c, rate) for c in channels]
    block, step = int(round(0.4 * rate)), int(round(0.1 * rate))
    n = len(weighted[0]) if weighted else 0
    if n < block:
        block, step = n, max(n, 1)
    if block == 0:
        return -math.inf
    # prefix sums of squares per channel
    prefix = []
    for ch in weighted:
        p = [0.0] * (n + 1)
        acc = 0.0
        for i, v in enumerate(ch):
            acc += v * v
            p[i + 1] = acc
        prefix.append(p)
    powers = []
    for s in range(0, n - block + 1, step):
        powers.append(sum((p[s + block] - p[s]) / block for p in prefix))

    def lufs(z):
        return -0.691 + 10 * math.log10(z) if z > 0 else -math.inf

    kept = [z for z in powers if lufs(z) > -70.0]
    if not kept:
        return -math.inf
    rel = lufs(sum(kept) / len(kept)) - 10.0
    kept = [z for z in kept if lufs(z) > rel]
    return lufs(sum(kept) / len(kept)) if kept else -math.inf


def peak(channels):
    return max((abs(v) for c in channels for v in c), default=0.0)


# ---------------------------------------------------------------- formatting
def fmt_time(seconds):
    """Seconds -> m:ss.mmm."""
    ms = int(round(float(seconds) * 1000))
    if ms < 0:
        raise PackageError(f"negative timestamp: {seconds}")
    m, rem = divmod(ms, 60000)
    return f"{m}:{rem // 1000:02d}.{rem % 1000:03d}"


# ---------------------------------------------------------------- manifest
def load_manifest(path):
    path = Path(path)
    try:
        doc = json.loads(path.read_text())
    except (OSError, ValueError) as e:
        raise PackageError(f"cannot read manifest {path}: {e}")
    items = doc.get("items") if isinstance(doc, dict) else None
    if not items:
        raise PackageError("manifest has no items")
    for i, it in enumerate(items, 1):
        for key in ("patch", "cue"):
            if not it.get(key):
                raise PackageError(f"item {i}: missing '{key}'")
        if "edit_times" in it and not all(isinstance(t, (int, float)) and t >= 0
                                          for t in it["edit_times"]):
            raise PackageError(f"item {i} ({it['patch']}): edit_times must be seconds >= 0")
    return path.parent, items


def render_missing(base, items, args, work):
    for i, it in enumerate(items, 1):
        for side, binary in (("before", args.before_render), ("after", args.after_render)):
            if it.get(side):
                continue
            if not (binary and it.get("script")):
                raise PackageError(f"item {i} ({it['patch']}): no '{side}' WAV and "
                                   f"cannot render (need --{side}-render and 'script')")
            out = work / f"{i:02d}-{side}.wav"
            cmd = [binary, "--patch", str(base / it["patch"]), "--script", str(base / it["script"]),
                   "--out", str(out), "--rate", str(it.get("rate", 48000)),
                   "--block", str(it.get("block", 128)),
                   "--seconds", str(it.get("seconds", 10)), "--seed", str(it.get("seed", 37))]
            subprocess.run(cmd, check=True, timeout=300)
            it[side] = str(out)


# ---------------------------------------------------------------- package
def build(manifest_path, out_dir, seed=None, render=False,
          before_render=None, after_render=None):
    base, items = load_manifest(manifest_path)
    out_dir = Path(out_dir)
    # Refuse before writing anything if any file is missing.
    if render:
        out_dir.mkdir(parents=True, exist_ok=True)
        work = out_dir / ".render"
        work.mkdir(exist_ok=True)
        render_missing(base, items, argparse.Namespace(before_render=before_render,
                                                       after_render=after_render), work)
    for i, it in enumerate(items, 1):
        for side in ("before", "after"):
            p = Path(it.get(side) or "")
            p = p if p.is_absolute() else base / p
            if not it.get(side) or not p.is_file():
                raise PackageError(f"item {i} ({it['patch']}): missing {side} WAV: "
                                   f"{it.get(side)}")
            it[f"_{side}"] = p
    if seed is None:
        seed = secrets.randbelow(2 ** 32)
    rng = random.Random(seed)
    out_dir.mkdir(parents=True, exist_ok=True)
    key = {"seed": seed, "items": {}}
    cues = ["# Listening cues", "",
            "Each pair is X and Y, level-matched. Answer the one question per pair.", ""]
    for i, it in enumerate(items, 1):
        nn = f"{i:02d}"
        clips = {}
        for side in ("before", "after"):
            rate, chans = read_wav(it[f"_{side}"])
            clips[side] = (rate, chans, integrated_loudness(rate, chans))
        if clips["before"][0] != clips["after"][0]:
            raise PackageError(f"item {nn} ({it['patch']}): sample rates differ")
        lb, la = clips["before"][2], clips["after"][2]
        if math.isinf(lb) or math.isinf(la):
            raise PackageError(f"item {nn} ({it['patch']}): a clip is silent; cannot match loudness")
        target = min(lb, la)
        gains = {s: 10 ** ((target - clips[s][2]) / 20) for s in clips}  # <= 1
        top = max(peak(clips[s][1]) * gains[s] for s in clips)
        extra = 1.0 / top if top > FULL_SCALE else 1.0
        if extra < 1.0:
            gains = {s: g * extra for s, g in gains.items()}
        order = ["before", "after"]
        rng.shuffle(order)
        names = dict(zip(("X", "Y"), order))
        for label, side in names.items():
            rate, chans, _ = clips[side]
            write_wav(out_dir / f"{nn}-{label}.wav", rate,
                      [[v * gains[side] for v in c] for c in chans])
        key["items"][nn] = {
            "patch": it["patch"], "X": names["X"], "Y": names["Y"],
            "gain_db": {s: round(20 * math.log10(gains[s]), 4) for s in gains},
            "loudness_lufs": {s: round(clips[s][2], 3) for s in clips},
            "matched_lufs": round(target + 20 * math.log10(extra), 3)}
        cues += [f"## {nn}", "", it["cue"], ""]
        if it.get("edit_times"):
            cues += ["Edit moments: " + ", ".join(fmt_time(t) for t in it["edit_times"]), ""]
    (out_dir / "cues.md").write_text("\n".join(cues))
    (out_dir / "key.json").write_text(json.dumps(key, indent=2) + "\n")
    return key


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("manifest")
    ap.add_argument("--out", required=True, help="output folder (local; never inside the repo)")
    ap.add_argument("--seed", type=int, help="X/Y order seed (default: random, recorded)")
    ap.add_argument("--render", action="store_true")
    ap.add_argument("--before-render", help="wirescape_render of the before build")
    ap.add_argument("--after-render", help="wirescape_render of the after build")
    a = ap.parse_args(argv)
    try:
        key = build(a.manifest, a.out, a.seed, a.render, a.before_render, a.after_render)
    except PackageError as e:
        print(f"error: {e}", file=sys.stderr)
        return 2
    for nn, k in key["items"].items():
        print(f"{nn} {k['patch']}: gain dB {k['gain_db']}")
    print(f"seed {key['seed']}; key in {Path(a.out) / 'key.json'} (keep it unread until done)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
