# SPDX-License-Identifier: GPL-3.0-only
# Measures every bank voice with the render tool and writes bank/gains.json, so the voices play at matching
# loudness: held sounds at -22 dB RMS, struck and plucked sounds at a 0.3 peak (C4, velocity 0.8), and no voice
# above a 0.9 peak at C2, C4 or C6. Then re-runs make_bank.py. Low enough that a four-note chord stays near 0 dBFS.
# Run from app/ after building fm_voice_render:  python modules/fm_voice/bank/calibrate.py
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
EXE = os.path.join(APP, "build", "native", "Release", "fm_voice_render" + (".exe" if os.name == "nt" else ""))
HELD = {"Pads", "Strings", "Brass", "Organ", "Lead", "Texture"}

sys.path.insert(0, HERE)
import make_bank  # noqa: E402

out = subprocess.run([EXE, "measure"], capture_output=True, text=True, check=True).stdout
rows = [json.loads(line) for line in out.splitlines() if line.strip()]
gains_path = os.path.join(HERE, "gains.json")
old = json.load(open(gains_path, encoding="utf-8")) if os.path.exists(gains_path) else {}
cat = {p["name"]: p["cat"] for p in make_bank.PATCHES}
labels = {p["label"]: p["name"] for p in make_bank.PATCHES}
new = {}
for name in labels:
    mine = [r for r in rows if r["name"] == name]
    ref = next(r for r in mine if r["note"] == 60 and abs(r["vel"] - 0.8) < 1e-6)
    if cat[labels[name]] in HELD:
        factor = 10 ** ((-22.0 - ref["rms_db"]) / 20)
    else:
        factor = 0.3 / ref["peak"]
    factor = min(factor, 0.9 / max(r["peak"] for r in mine))
    new[labels[name]] = round(old.get(labels[name], 1.0) * factor, 4)
with open(gains_path, "w", encoding="utf-8", newline="\n") as f:
    json.dump(new, f, indent=1)
    f.write("\n")
make_bank.main()
for k, v in new.items():
    print(f"{k:16} {v}")
