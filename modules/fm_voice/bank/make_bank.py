# SPDX-License-Identifier: GPL-3.0-only
# The FM Voice factory bank: 32 original six-operator voices, written for this module from FM theory (not edited
# from any factory, cartridge or archive patch). The voice data (the PATCHES table below and the files generated
# from it) is dedicated to the public domain under CC0 1.0; the script itself is GPL-3.0-only like the module.
#
# Run from app/:  python modules/fm_voice/bank/make_bank.py
# Writes modules/fm_voice/bank.h (the bank compiled into the module), the "patch" choices in
# modules/fm_voice/presentation.json, and modules/fm_voice/bank/wirescape-fm-voice.syx (a standard DX7 32-voice
# cartridge, for any DX7-compatible synth or emulator).
#
# Patch indices are saved in the owner's patches: append new voices at the end, never reorder or remove.
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
MODULE = os.path.dirname(HERE)

CATEGORIES = ["Keys", "Bells", "Pads", "Strings", "Brass", "Organ", "Bass", "Plucked", "Lead", "Texture"]


def ratio(r):
    """Frequency ratio to DX7 coarse/fine (ratio mode)."""
    if r < 1.0:
        return 0, max(0, min(99, round((r / 0.5 - 1.0) * 100)))
    c = min(31, int(r))
    return c, max(0, min(99, round((r / c - 1.0) * 100)))


def op(r=1.0, lvl=99, vel=0, rates=(99, 99, 99, 99), levels=(99, 99, 99, 0), det=7, rs=0, ams=0,
       bp=39, ld=0, rd=0, lc=0, rc=0):
    """One operator. Curves: 0 -LIN, 1 -EXP, 2 +EXP, 3 +LIN. det 7 = centre."""
    return dict(r=r, lvl=lvl, vel=vel, rates=rates, levels=levels, det=det, rs=rs, ams=ams,
                bp=bp, ld=ld, rd=rd, lc=lc, rc=rc)


OFF = op(lvl=0, levels=(0, 0, 0, 0))


def patch(name, cat, alg, ops, fb=0, sync=0, lfo=(35, 0, 0, 0, 4, 0, 0), peg=None, transpose=24, gain=1.0,
          label=None):
    """ops: dict {1..6: op(...)}, DX numbering. lfo: (rate, delay, pmd, amd, wave, pms, sync).
    peg: ((r1..r4), (l1..l4)), 50 = no shift. gain: output trim after measuring loudness."""
    full = {i: ops.get(i, OFF) for i in range(1, 7)}
    return dict(name=name, cat=cat, alg=alg, ops=full, fb=fb, sync=sync, lfo=lfo,
                peg=peg or ((99, 99, 99, 99), (50, 50, 50, 50)), transpose=transpose, gain=gain,
                label=label or name)


# Envelope shorthands: (rates), (levels). Rates: 99 instant; ~60 = 0.5 s and ~40 = 4 s for a full fade;
# attacks: 60 = 5 ms, 40 = 40 ms, 20 = 0.4 s, 5 = 2 s.
PATCHES = [
    # ---------------------------------------------------------------- Keys
    patch("Tine Piano", "Keys", 5, sync=1, fb=4, ops={
        1: op(1, 99, vel=3, rs=3, rates=(96, 40, 20, 48), levels=(99, 86, 0, 0), rd=8, rc=0),
        2: op(1, 78, vel=6, rs=3, rates=(95, 48, 26, 48), levels=(99, 72, 0, 0), rd=24, rc=1),
        3: op(1, 86, vel=3, rs=3, rates=(97, 52, 22, 48), levels=(99, 78, 0, 0), det=9, rd=6),
        4: op(14, 62, vel=4, rs=3, rates=(99, 72, 40, 48), levels=(99, 0, 0, 0), rd=30, rc=1),
        5: op(1, 78, vel=1, rs=3, rates=(96, 40, 20, 48), levels=(99, 86, 0, 0), det=4, rd=8),
        6: op(1, 52, vel=3, rs=3, rates=(95, 50, 30, 48), levels=(99, 70, 0, 0), rd=20, rc=1),
    }),
    patch("Soft Tines", "Keys", 5, sync=1, fb=2, ops={
        1: op(1, 99, vel=1, rs=2, rates=(90, 36, 18, 48), levels=(99, 88, 0, 0), rd=6),
        2: op(1, 62, vel=5, rs=2, rates=(80, 40, 24, 48), levels=(99, 70, 0, 0), rd=20, rc=1),
        3: op(1, 80, vel=2, rs=2, rates=(92, 45, 20, 48), levels=(99, 80, 0, 0), det=10, rd=6),
        4: op(7, 44, vel=3, rs=2, rates=(99, 62, 40, 48), levels=(99, 0, 0, 0), rd=24, rc=1),
        5: op(2, 62, vel=1, rs=2, rates=(92, 45, 22, 48), levels=(99, 70, 0, 0), det=5, rd=6),
        6: op(1, 40, vel=3, rs=2, rates=(90, 50, 30, 48), levels=(99, 60, 0, 0), rd=16, rc=1),
    }, lfo=(30, 0, 0, 10, 4, 0, 0)),
    patch("Glass Keys", "Keys", 5, sync=1, fb=3, ops={
        1: op(1, 99, vel=3, rs=3, rates=(96, 38, 20, 48), levels=(99, 85, 0, 0), rd=8),
        2: op(3, 66, vel=5, rs=3, rates=(96, 46, 26, 48), levels=(99, 60, 0, 0), rd=26, rc=1),
        3: op(2, 78, vel=2, rs=3, rates=(97, 48, 24, 48), levels=(99, 70, 0, 0), det=10, rd=10),
        4: op(7, 52, vel=4, rs=3, rates=(99, 66, 40, 48), levels=(99, 0, 0, 0), rd=30, rc=1),
        5: op(4, 64, vel=2, rs=3, rates=(98, 56, 28, 48), levels=(99, 60, 0, 0), det=4, rd=14),
        6: op(1, 44, vel=3, rs=3, rates=(95, 55, 30, 48), levels=(99, 60, 0, 0), rd=20),
    }),
    patch("Reed Keys", "Keys", 5, sync=1, fb=5, ops={
        1: op(1, 99, vel=3, rs=3, rates=(95, 44, 24, 48), levels=(99, 84, 0, 0), rd=8),
        2: op(1, 78, vel=7, rs=3, rates=(94, 52, 30, 48), levels=(99, 66, 0, 0), rd=26, rc=1),
        3: op(1, 84, vel=3, rs=3, rates=(95, 48, 24, 48), levels=(99, 80, 0, 0), det=10, rd=8),
        4: op(3, 62, vel=6, rs=3, rates=(96, 60, 34, 48), levels=(99, 50, 0, 0), rd=30, rc=1),
        5: op(1, 70, vel=1, rs=3, rates=(95, 44, 24, 48), levels=(99, 84, 0, 0), det=4, rd=8),
        6: op(2, 58, vel=5, rs=3, rates=(94, 56, 30, 48), levels=(99, 50, 0, 0), rd=24, rc=1),
    }, lfo=(34, 0, 0, 18, 4, 0, 0)),
    # ---------------------------------------------------------------- Bells and mallets
    patch("Crystal Bell", "Bells", 5, fb=2, ops={
        1: op(1, 99, vel=2, rs=2, rates=(98, 30, 24, 40), levels=(99, 80, 0, 0), rd=8),
        2: op(3.5, 70, vel=5, rs=2, rates=(98, 34, 26, 44), levels=(99, 60, 0, 0), rd=20, rc=1),
        3: op(1, 88, vel=2, rs=2, rates=(98, 30, 24, 40), levels=(99, 80, 0, 0), det=10, rd=8),
        4: op(3.5, 66, vel=5, rs=2, rates=(98, 34, 26, 44), levels=(99, 60, 0, 0), det=4, rd=20, rc=1),
        5: op(2, 72, vel=2, rs=2, rates=(99, 44, 30, 46), levels=(99, 60, 0, 0), det=5, rd=12),
        6: op(7.07, 56, vel=4, rs=2, rates=(99, 50, 36, 50), levels=(99, 30, 0, 0), rd=24, rc=1),
    }),
    patch("Tubular Bell", "Bells", 5, fb=0, ops={
        1: op(1, 99, vel=2, rs=1, rates=(99, 26, 20, 36), levels=(99, 78, 0, 0), rd=6),
        2: op(3.5, 76, vel=4, rs=1, rates=(99, 30, 22, 40), levels=(99, 58, 0, 0), rd=16, rc=1),
        3: op(2, 82, vel=2, rs=1, rates=(99, 30, 22, 38), levels=(99, 70, 0, 0), det=9, rd=8),
        4: op(5.19, 58, vel=4, rs=1, rates=(99, 38, 26, 42), levels=(99, 40, 0, 0), rd=18, rc=1),
        5: op(0.5, 76, vel=1, rs=1, rates=(99, 24, 18, 34), levels=(99, 80, 0, 0), det=5, rd=6),
        6: op(1.41, 48, vel=3, rs=1, rates=(99, 34, 24, 40), levels=(99, 50, 0, 0), rd=16),
    }),
    patch("Marimba", "Bells", 5, sync=1, fb=0, ops={
        1: op(1, 99, vel=2, rs=3, rates=(99, 52, 36, 58), levels=(99, 60, 0, 0), rd=8),
        2: op(1, 62, vel=5, rs=3, rates=(99, 70, 50, 70), levels=(99, 0, 0, 0), rd=20, rc=1),
        3: op(4, 74, vel=3, rs=3, rates=(99, 66, 46, 66), levels=(99, 0, 0, 0), det=8, rd=14),
        4: op(1, 40, vel=3, rs=3, rates=(99, 76, 50, 70), levels=(99, 0, 0, 0), rd=16),
        5: op(10, 58, vel=4, rs=3, rates=(99, 80, 60, 75), levels=(99, 0, 0, 0), rd=30, rc=1),
    }),
    patch("Soft Vibes", "Bells", 5, sync=1, fb=0, lfo=(31, 0, 0, 40, 4, 0, 0), ops={
        1: op(1, 99, vel=2, rs=2, ams=2, rates=(98, 40, 26, 46), levels=(99, 80, 0, 0), rd=8),
        2: op(4, 60, vel=5, rs=2, rates=(99, 58, 40, 56), levels=(99, 20, 0, 0), rd=24, rc=1),
        3: op(4, 70, vel=2, rs=2, ams=2, rates=(99, 50, 36, 52), levels=(99, 40, 0, 0), det=9, rd=14),
        4: op(1, 36, vel=3, rs=2, rates=(99, 60, 40, 56), levels=(99, 0, 0, 0), rd=14),
        5: op(1, 80, vel=1, rs=2, ams=2, rates=(98, 40, 26, 46), levels=(99, 80, 0, 0), det=5, rd=8),
    }),
    patch("Kalimba", "Bells", 5, sync=1, fb=0, ops={
        1: op(1, 99, vel=2, rs=3, rates=(99, 46, 32, 54), levels=(99, 70, 0, 0), rd=8),
        2: op(1, 70, vel=6, rs=3, rates=(99, 66, 46, 64), levels=(99, 10, 0, 0), rd=24, rc=1),
        3: op(5.04, 64, vel=4, rs=3, rates=(99, 64, 44, 60), levels=(99, 0, 0, 0), det=8, rd=20),
        4: op(1, 38, vel=3, rs=3, rates=(99, 70, 50, 66), levels=(99, 0, 0, 0), rd=16),
        5: op(1, 76, vel=2, rs=3, rates=(99, 50, 34, 54), levels=(99, 66, 0, 0), det=5, rd=8),
        6: op(8, 48, vel=5, rs=3, rates=(99, 78, 56, 70), levels=(99, 0, 0, 0), rd=28, rc=1),
    }),
    patch("Glass Chimes", "Bells", 32, fb=0, transpose=36, ops={
        1: op(1, 99, vel=2, rs=2, rates=(99, 30, 24, 38), levels=(99, 76, 0, 0), rd=10),
        2: op(2.76, 88, vel=3, rs=2, rates=(99, 36, 28, 42), levels=(99, 66, 0, 0), rd=14),
        3: op(5.4, 80, vel=4, rs=2, rates=(99, 44, 32, 46), levels=(99, 50, 0, 0), rd=18),
        4: op(8.93, 72, vel=5, rs=2, rates=(99, 52, 38, 50), levels=(99, 36, 0, 0), rd=22),
        5: op(1, 84, vel=2, rs=2, rates=(99, 30, 24, 38), levels=(99, 76, 0, 0), det=11, rd=10),
        6: op(2.76, 70, vel=3, rs=2, rates=(99, 36, 28, 42), levels=(99, 66, 0, 0), det=3, rd=14),
    }),
    # ---------------------------------------------------------------- Pads
    patch("Warm Pad", "Pads", 5, fb=3, lfo=(22, 30, 4, 0, 0, 3, 0), ops={
        1: op(1, 96, vel=1, rates=(22, 30, 30, 36), levels=(99, 92, 90, 0)),
        2: op(1, 66, vel=2, rates=(14, 24, 25, 36), levels=(99, 88, 84, 0), rd=12),
        3: op(1, 92, vel=1, rates=(20, 30, 30, 36), levels=(99, 92, 90, 0), det=10),
        4: op(1, 60, vel=2, rates=(12, 22, 25, 36), levels=(99, 90, 84, 0), rd=12),
        5: op(0.5, 84, vel=0, rates=(24, 30, 30, 36), levels=(99, 94, 92, 0), det=4),
        6: op(2, 46, vel=1, rates=(10, 20, 25, 36), levels=(99, 92, 86, 0), rd=16),
    }),
    patch("Glass Pad", "Pads", 5, fb=1, lfo=(8, 0, 0, 26, 4, 0, 0), ops={
        1: op(1, 96, vel=1, rates=(26, 30, 30, 36), levels=(99, 94, 92, 0)),
        2: op(3, 56, vel=2, rates=(16, 26, 25, 38), levels=(99, 86, 80, 0), rd=16, rc=1),
        3: op(2, 80, vel=1, ams=1, rates=(18, 30, 30, 36), levels=(99, 94, 92, 0), det=10),
        4: op(1, 52, vel=2, rates=(14, 24, 25, 38), levels=(99, 88, 82, 0)),
        5: op(1, 88, vel=0, ams=1, rates=(22, 30, 30, 36), levels=(99, 94, 92, 0), det=4),
        6: op(7, 44, vel=1, rates=(10, 20, 22, 38), levels=(99, 90, 84, 0), rd=24, rc=1),
    }),
    patch("Air Choir", "Pads", 22, fb=2, lfo=(33, 45, 6, 0, 4, 3, 0), ops={
        1: op(1, 96, vel=1, rates=(24, 30, 30, 38), levels=(99, 94, 92, 0)),
        2: op(1, 54, vel=2, rates=(18, 26, 26, 38), levels=(99, 90, 86, 0), rd=14),
        3: op(1, 88, vel=0, rates=(22, 30, 30, 38), levels=(99, 94, 92, 0), det=10),
        4: op(3, 72, vel=1, rates=(20, 30, 30, 38), levels=(99, 92, 90, 0), det=5, rd=20, rc=0),
        5: op(2, 78, vel=1, rates=(20, 30, 30, 38), levels=(99, 92, 90, 0), det=6, rd=10),
        6: op(1, 46, vel=1, rates=(16, 26, 26, 38), levels=(99, 90, 86, 0), rd=16),
    }),
    patch("Dark Drift", "Pads", 5, fb=4, lfo=(6, 0, 0, 34, 0, 0, 0), ops={
        1: op(0.5, 97, vel=1, rates=(24, 30, 30, 34), levels=(99, 94, 92, 0)),
        2: op(1, 60, vel=2, ams=2, rates=(10, 18, 24, 34), levels=(99, 86, 78, 0), rd=12),
        3: op(1, 86, vel=1, rates=(20, 30, 30, 34), levels=(99, 94, 92, 0), det=4),
        4: op(1, 54, vel=2, ams=3, rates=(8, 16, 24, 34), levels=(99, 88, 76, 0), rd=12),
        5: op(1, 82, vel=0, rates=(20, 30, 30, 34), levels=(99, 94, 92, 0), det=11),
        6: op(0.5, 50, vel=1, ams=1, rates=(8, 16, 24, 34), levels=(99, 88, 76, 0)),
    }),
    patch("Shimmer Pad", "Pads", 32, fb=0, lfo=(10, 0, 0, 30, 0, 0, 0), ops={
        1: op(1, 96, vel=1, rates=(24, 30, 30, 34), levels=(99, 96, 94, 0)),
        2: op(1, 90, vel=1, rates=(22, 30, 30, 34), levels=(99, 96, 94, 0), det=11),
        3: op(2, 80, vel=1, ams=1, rates=(16, 28, 30, 34), levels=(99, 94, 90, 0), det=3),
        4: op(3, 70, vel=2, ams=2, rates=(12, 26, 28, 34), levels=(99, 92, 86, 0), det=10, rd=10),
        5: op(4, 64, vel=2, ams=2, rates=(10, 24, 28, 34), levels=(99, 90, 84, 0), det=5, rd=14),
        6: op(6, 56, vel=2, ams=3, rates=(8, 22, 26, 34), levels=(99, 88, 80, 0), det=9, rd=18),
    }),
    patch("Slow Bloom", "Pads", 5, fb=2, lfo=(20, 50, 3, 0, 0, 3, 0), ops={
        1: op(1, 98, vel=2, rs=1, rates=(40, 30, 28, 34), levels=(99, 92, 88, 0)),
        2: op(1, 70, vel=3, rs=1, rates=(6, 14, 22, 34), levels=(99, 90, 80, 0), rd=14),
        3: op(1, 90, vel=1, rs=1, rates=(36, 30, 28, 34), levels=(99, 92, 88, 0), det=10),
        4: op(3, 54, vel=3, rs=1, rates=(4, 12, 22, 34), levels=(99, 88, 78, 0), rd=18, rc=1),
        5: op(2, 72, vel=1, rs=1, rates=(30, 30, 28, 34), levels=(99, 90, 86, 0), det=4),
        6: op(1, 48, vel=2, rs=1, rates=(5, 12, 22, 34), levels=(99, 88, 78, 0)),
    }),
    patch("Halo Pad", "Pads", 31, fb=3, lfo=(14, 0, 2, 20, 0, 2, 0), ops={
        1: op(1, 95, vel=1, ams=1, rates=(22, 30, 30, 32), levels=(99, 96, 94, 0)),
        2: op(1, 90, vel=1, ams=1, rates=(20, 30, 30, 32), levels=(99, 96, 94, 0), det=11),
        3: op(2, 76, vel=1, ams=2, rates=(16, 28, 30, 32), levels=(99, 94, 90, 0), det=3),
        4: op(0.5, 82, vel=0, rates=(24, 30, 30, 32), levels=(99, 96, 94, 0), det=6),
        5: op(3, 62, vel=2, ams=2, rates=(12, 26, 28, 32), levels=(99, 92, 86, 0), det=9, rd=12),
        6: op(1, 44, vel=2, rates=(10, 20, 26, 32), levels=(99, 90, 84, 0)),
    }),
    # ---------------------------------------------------------------- Strings
    patch("Soft Strings", "Strings", 5, fb=5, lfo=(33, 60, 7, 0, 4, 3, 0), ops={
        1: op(1, 95, vel=1, rates=(36, 30, 30, 44), levels=(99, 94, 92, 0)),
        2: op(1, 72, vel=2, rates=(32, 26, 26, 44), levels=(99, 88, 84, 0), rd=16, rc=1),
        3: op(1, 92, vel=1, rates=(34, 30, 30, 44), levels=(99, 94, 92, 0), det=11),
        4: op(1, 70, vel=2, rates=(30, 26, 26, 44), levels=(99, 88, 84, 0), rd=16, rc=1),
        5: op(1, 90, vel=1, rates=(34, 30, 30, 44), levels=(99, 94, 92, 0), det=3),
        6: op(1, 66, vel=2, rates=(30, 26, 26, 44), levels=(99, 88, 84, 0), rd=16, rc=1),
    }),
    patch("String Haze", "Strings", 5, fb=4, lfo=(30, 70, 6, 0, 4, 3, 0), ops={
        1: op(1, 95, vel=1, rates=(22, 28, 30, 36), levels=(99, 94, 92, 0)),
        2: op(1, 66, vel=2, rates=(18, 24, 26, 36), levels=(99, 88, 84, 0), rd=18, rc=1),
        3: op(1, 92, vel=1, rates=(20, 28, 30, 36), levels=(99, 94, 92, 0), det=12),
        4: op(1, 64, vel=2, rates=(16, 24, 26, 36), levels=(99, 88, 84, 0), rd=18, rc=1),
        5: op(0.5, 86, vel=1, rates=(20, 28, 30, 36), levels=(99, 94, 92, 0), det=2),
        6: op(1, 60, vel=2, rates=(16, 24, 26, 36), levels=(99, 88, 84, 0), rd=18, rc=1),
    }),
    # ---------------------------------------------------------------- Brass
    patch("Soft Brass", "Brass", 22, fb=6, lfo=(33, 55, 5, 0, 4, 3, 0),
          peg=((70, 50, 50, 50), (50, 50, 50, 47)), ops={
        1: op(1, 96, vel=2, rates=(62, 40, 30, 52), levels=(99, 92, 90, 0)),
        2: op(1, 74, vel=5, rates=(52, 36, 30, 52), levels=(99, 82, 78, 0), rd=18, rc=1),
        3: op(1, 88, vel=2, rates=(60, 40, 30, 52), levels=(99, 92, 90, 0), det=10),
        4: op(1, 86, vel=2, rates=(58, 40, 30, 52), levels=(99, 92, 90, 0), det=4),
        5: op(1, 84, vel=2, rates=(60, 40, 30, 52), levels=(99, 92, 90, 0), det=8),
        6: op(1, 72, vel=5, rates=(50, 34, 30, 52), levels=(99, 80, 76, 0), rd=18, rc=1),
    }),
    patch("Brass Pad", "Brass", 22, fb=5, lfo=(30, 60, 4, 0, 4, 3, 0), ops={
        1: op(1, 96, vel=1, rates=(30, 30, 30, 38), levels=(99, 94, 92, 0)),
        2: op(1, 66, vel=3, rates=(22, 24, 28, 38), levels=(99, 88, 84, 0), rd=16, rc=1),
        3: op(1, 88, vel=1, rates=(28, 30, 30, 38), levels=(99, 94, 92, 0), det=11),
        4: op(1, 86, vel=1, rates=(28, 30, 30, 38), levels=(99, 94, 92, 0), det=3),
        5: op(0.5, 80, vel=1, rates=(30, 30, 30, 38), levels=(99, 94, 92, 0), det=7),
        6: op(1, 64, vel=3, rates=(20, 24, 28, 38), levels=(99, 86, 82, 0), rd=16, rc=1),
    }),
    # ---------------------------------------------------------------- Organ
    patch("Drawbar Organ", "Organ", 32, fb=0, ops={
        1: op(0.5, 92, rates=(99, 99, 99, 80), levels=(99, 99, 99, 0)),
        2: op(1, 94, rates=(99, 99, 99, 80), levels=(99, 99, 99, 0)),
        3: op(1.5, 84, rates=(99, 99, 99, 80), levels=(99, 99, 99, 0)),
        4: op(2, 84, rates=(99, 99, 99, 80), levels=(99, 99, 99, 0)),
        5: op(3, 74, rates=(99, 99, 99, 80), levels=(99, 99, 99, 0), rd=10),
        6: op(4, 72, rates=(99, 99, 99, 80), levels=(99, 99, 99, 0), rd=14),
    }),
    patch("Flute Organ", "Organ", 32, fb=0, lfo=(34, 0, 3, 0, 4, 2, 0), ops={
        1: op(1, 96, rates=(60, 99, 99, 60), levels=(99, 99, 99, 0)),
        2: op(1, 80, rates=(58, 99, 99, 60), levels=(99, 99, 99, 0), det=10),
        3: op(2, 84, rates=(56, 99, 99, 60), levels=(99, 99, 99, 0), det=5),
        4: op(4, 68, rates=(54, 99, 99, 60), levels=(99, 99, 99, 0), rd=10),
        5: op(0.5, 78, rates=(60, 99, 99, 60), levels=(99, 99, 99, 0)),
    }),
    # ---------------------------------------------------------------- Bass
    patch("Round Bass", "Bass", 5, sync=1, fb=4, ops={
        1: op(1, 99, vel=2, rs=1, rates=(99, 40, 30, 66), levels=(99, 90, 80, 0)),
        2: op(1, 74, vel=5, rs=1, rates=(99, 50, 36, 66), levels=(99, 70, 60, 0), rd=10),
        3: op(0.5, 88, vel=1, rs=1, rates=(99, 40, 30, 66), levels=(99, 92, 84, 0)),
        5: op(1, 66, vel=2, rs=1, rates=(99, 46, 30, 66), levels=(99, 84, 76, 0), det=9),
        6: op(1, 56, vel=4, rs=1, rates=(99, 56, 40, 66), levels=(99, 60, 50, 0)),
    }),
    patch("Pluck Bass", "Bass", 5, sync=1, fb=5, ops={
        1: op(1, 99, vel=2, rs=2, rates=(99, 50, 34, 66), levels=(99, 80, 0, 0)),
        2: op(1, 82, vel=6, rs=2, rates=(99, 66, 44, 70), levels=(99, 50, 0, 0), rd=12),
        3: op(0.5, 90, vel=1, rs=2, rates=(99, 46, 32, 66), levels=(99, 84, 0, 0)),
        4: op(1, 50, vel=4, rs=2, rates=(99, 60, 40, 70), levels=(99, 30, 0, 0)),
        5: op(3, 60, vel=4, rs=2, rates=(99, 72, 50, 70), levels=(99, 0, 0, 0), rd=10),
        6: op(1, 60, vel=5, rs=2, rates=(99, 74, 50, 70), levels=(99, 0, 0, 0)),
    }),
    patch("Sub Bass", "Bass", 5, sync=1, fb=0, ops={
        1: op(0.5, 99, vel=1, rates=(90, 40, 30, 62), levels=(99, 96, 94, 0)),
        2: op(1, 54, vel=4, rates=(99, 50, 36, 62), levels=(99, 60, 50, 0)),
        3: op(1, 70, vel=1, rates=(90, 40, 30, 62), levels=(99, 90, 86, 0), det=8),
    }),
    # ---------------------------------------------------------------- Plucked
    patch("Harp", "Plucked", 5, sync=1, fb=0, ops={
        1: op(1, 99, vel=2, rs=3, rates=(99, 42, 26, 44), levels=(99, 76, 0, 0), rd=6),
        2: op(1, 66, vel=5, rs=3, rates=(99, 60, 36, 50), levels=(99, 30, 0, 0), rd=20, rc=1),
        3: op(2, 76, vel=2, rs=3, rates=(99, 48, 30, 44), levels=(99, 60, 0, 0), det=9, rd=10),
        4: op(1, 48, vel=4, rs=3, rates=(99, 64, 40, 50), levels=(99, 0, 0, 0), rd=16),
        5: op(1, 84, vel=1, rs=3, rates=(99, 42, 26, 44), levels=(99, 76, 0, 0), det=5, rd=6),
        6: op(4, 42, vel=4, rs=3, rates=(99, 72, 46, 56), levels=(99, 0, 0, 0), rd=24, rc=1),
    }),
    patch("Bright Pluck", "Plucked", 5, sync=1, fb=5, ops={
        1: op(1, 99, vel=2, rs=3, rates=(99, 48, 30, 52), levels=(99, 70, 0, 0), rd=8),
        2: op(3, 74, vel=6, rs=3, rates=(99, 66, 44, 56), levels=(99, 20, 0, 0), rd=24, rc=1),
        3: op(1, 86, vel=2, rs=3, rates=(99, 50, 30, 52), levels=(99, 66, 0, 0), det=10, rd=8),
        4: op(1, 70, vel=5, rs=3, rates=(99, 70, 46, 58), levels=(99, 10, 0, 0), rd=20, rc=1),
        5: op(2, 70, vel=2, rs=3, rates=(99, 56, 34, 52), levels=(99, 50, 0, 0), det=4, rd=12),
        6: op(5, 52, vel=5, rs=3, rates=(99, 78, 54, 60), levels=(99, 0, 0, 0), rd=28, rc=1),
    }),
    patch("Nylon Pluck", "Plucked", 5, sync=1, fb=2, ops={
        1: op(1, 99, vel=2, rs=3, rates=(99, 46, 30, 54), levels=(99, 74, 0, 0), rd=8),
        2: op(1, 70, vel=5, rs=3, rates=(99, 62, 40, 58), levels=(99, 30, 0, 0), rd=20, rc=1),
        3: op(2, 74, vel=2, rs=3, rates=(99, 54, 34, 54), levels=(99, 50, 0, 0), det=9, rd=10),
        4: op(5, 46, vel=4, rs=3, rates=(99, 74, 50, 60), levels=(99, 0, 0, 0), rd=24, rc=1),
        5: op(1, 80, vel=1, rs=3, rates=(99, 46, 30, 54), levels=(99, 74, 0, 0), det=5, rd=8),
        6: op(1, 44, vel=4, rs=3, rates=(99, 66, 44, 58), levels=(99, 0, 0, 0), rd=16),
    }),
    # ---------------------------------------------------------------- Lead
    patch("Soft Flute", "Lead", 5, fb=6, lfo=(34, 55, 8, 0, 4, 3, 0), ops={
        1: op(1, 99, vel=2, rates=(56, 40, 40, 56), levels=(99, 94, 92, 0)),
        2: op(1, 54, vel=3, rates=(60, 40, 40, 56), levels=(99, 84, 80, 0), rd=16, rc=1),
        3: op(2, 66, vel=1, rates=(50, 40, 40, 56), levels=(99, 90, 88, 0), det=9),
        5: op(1, 46, vel=2, rates=(70, 50, 40, 56), levels=(99, 70, 60, 0)),
        6: op(1, 70, vel=2, rates=(80, 56, 40, 56), levels=(99, 50, 40, 0)),
    }),
    patch("Clarinet Lead", "Lead", 5, fb=2, lfo=(34, 50, 7, 0, 4, 3, 0), ops={
        1: op(1, 99, vel=2, rates=(62, 40, 40, 58), levels=(99, 94, 92, 0)),
        2: op(2, 72, vel=4, rates=(58, 38, 36, 58), levels=(99, 86, 82, 0), rd=20, rc=1),
        3: op(1, 82, vel=1, rates=(60, 40, 40, 58), levels=(99, 94, 92, 0), det=10),
        4: op(2, 64, vel=4, rates=(56, 38, 36, 58), levels=(99, 84, 80, 0), rd=20, rc=1),
    }),
    # ---------------------------------------------------------------- Texture
    patch("Bowed Glass", "Texture", 5, fb=1, lfo=(12, 0, 2, 24, 0, 2, 0), ops={
        1: op(1, 96, vel=1, rates=(18, 30, 30, 33), levels=(99, 94, 92, 0)),
        2: op(1.41, 58, vel=2, ams=2, rates=(10, 20, 24, 33), levels=(99, 88, 82, 0), rd=14, rc=1),
        3: op(2.76, 70, vel=1, rates=(14, 28, 30, 33), levels=(99, 92, 90, 0), det=10, rd=10),
        4: op(1, 48, vel=2, rates=(8, 20, 24, 33), levels=(99, 86, 80, 0)),
        5: op(1, 84, vel=0, ams=1, rates=(16, 30, 30, 33), levels=(99, 94, 92, 0), det=4),
        6: op(3.5, 46, vel=2, ams=3, rates=(6, 18, 22, 33), levels=(99, 86, 78, 0), rd=16, rc=1),
    }),
]


def pack(p):
    """128-byte DX7 packed voice (32-voice bulk format). Operator 6 first."""
    out = []
    for n in range(6, 0, -1):
        o = p["ops"][n]
        coarse, fine = ratio(o["r"])
        out += list(o["rates"]) + list(o["levels"])
        out += [o["bp"], o["ld"], o["rd"], (o["rc"] << 2) | o["lc"], (o["det"] << 3) | o["rs"],
                (o["vel"] << 2) | o["ams"], o["lvl"], (coarse << 1) | 0, fine]
    (pr, pl) = p["peg"]
    out += list(pr) + list(pl)
    rate, delay, pmd, amd, wave, pms, lsync = p["lfo"]
    out += [p["alg"] - 1, (p["sync"] << 3) | p["fb"], rate, delay, pmd, amd, (pms << 4) | (wave << 1) | lsync,
            p["transpose"]]
    name = p["name"].upper()[:10].ljust(10)
    out += [ord(c) for c in name]
    assert len(out) == 128, (p["name"], len(out))
    assert all(0 <= b < 128 for b in out), p["name"]
    return out


def check(p):
    for n, o in p["ops"].items():
        assert 0 <= o["lvl"] <= 99 and 0 <= o["vel"] <= 7 and 0 <= o["rs"] <= 7 and 0 <= o["det"] <= 14, (p["name"], n)
        assert all(0 <= v <= 99 for v in o["rates"] + o["levels"]), (p["name"], n)
    assert 1 <= p["alg"] <= 32 and 0 <= p["fb"] <= 7 and p["cat"] in CATEGORIES, p["name"]


def main():
    # Output trims measured by calibrate.py (gains.json); a voice without one plays at 1.
    gains_path = os.path.join(HERE, "gains.json")
    gains = json.load(open(gains_path, encoding="utf-8")) if os.path.exists(gains_path) else {}
    for p in PATCHES:
        check(p)
        p["gain"] = gains.get(p["name"], p["gain"])
    names = [p["name"] for p in PATCHES]
    assert len(set(names)) == len(names)
    assert len(PATCHES) <= 32 or "--no-syx" in sys.argv
    lines = [
        "// SPDX-License-Identifier: GPL-3.0-only",
        "// Generated by bank/make_bank.py; do not edit. The voice data is original and dedicated to the public",
        "// domain (CC0 1.0), see bank/make_bank.py. Indices are saved in patches: append only.",
        "#pragma once",
        "#include <cstdint>",
        "",
        "namespace fm_voice {",
        "",
        "struct BankEntry { const char *name; const char *category; float gain; uint8_t data[128]; };",
        "",
        "inline constexpr const char *kCategories[] = {" + ", ".join(f'"{c}"' for c in CATEGORIES) + "};",
        "",
        "inline constexpr BankEntry kBank[] = {",
    ]
    for p in PATCHES:
        data = ", ".join(str(b) for b in pack(p))
        lines.append(f'    {{"{p["label"]}", "{p["cat"]}", {p["gain"]:.4f}f, {{{data}}}}},')
    lines += ["};", "", "inline constexpr int kBankSize = int(sizeof(kBank) / sizeof(kBank[0]));", "",
              "} // namespace fm_voice", ""]
    with open(os.path.join(MODULE, "bank.h"), "w", newline="\n") as f:
        f.write("\n".join(lines))

    # DX7 32-voice cartridge (unused slots are silent INIT voices).
    voices = [pack(p) for p in PATCHES]
    while len(voices) < 32:
        voices.append(pack(patch("INIT VOICE", "Keys", 1, ops={1: op()})))
    body = [b for v in voices for b in v]
    checksum = (-sum(body)) & 0x7F
    syx = bytes([0xF0, 0x43, 0x00, 0x09, 0x20, 0x00] + body + [checksum, 0xF7])
    assert len(syx) == 4104
    with open(os.path.join(HERE, "wirescape-fm-voice.syx"), "wb") as f:
        f.write(syx)

    # The patch menu in presentation.json, if it exists yet.
    pres = os.path.join(MODULE, "presentation.json")
    if os.path.exists(pres):
        with open(pres, encoding="utf-8") as f:
            doc = json.load(f)
        for prm in doc["parameters"]:
            if prm["id"] == "patch":
                prm["maximum"] = len(PATCHES) - 1
                prm["choices"] = [{"value": i, "label": f'{p["cat"]}: {p["label"]}'} for i, p in enumerate(PATCHES)]
        with open(pres, "w", encoding="utf-8", newline="\n") as f:
            json.dump(doc, f, indent=1, ensure_ascii=False)
            f.write("\n")
    print(f"{len(PATCHES)} voices written")


if __name__ == "__main__":
    main()
