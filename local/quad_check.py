#!/usr/bin/env python3
"""Throwaway headless check for Quad Pan + 4 bus channels (devices off, standard library only).

Runs the engine with --null-audio --capture-null-sink (renders all 16 bus channels), loads a patch,
moves Quad Pan's y (by setParam, or by OSC to 127.0.0.1:9000 with --osc), and checks per-channel
levels on bus 0..3 (FL, FR, RL, RR). Optional --wav writes a 4-channel 16-bit WAV for a DAW.

  python3 local/quad_check.py build/native/wirescape-engine local/quad-check.json
  python3 local/quad_check.py build/native/wirescape-engine local/quad-sensor-test.json --osc --wav quad.wav
"""
import argparse, json, math, os, queue, socket, struct, subprocess, sys, tempfile, threading, time, wave
from array import array

def osc_float(address, value):
    pad = lambda b: b + b"\0" * (4 - len(b) % 4)
    return pad(address.encode()) + pad(b",f") + struct.pack(">f", value)

def read_capture(path):
    data, off, out = open(path, "rb").read(), 0, []
    while off < len(data):
        magic, ver, hdr, rate, ch, block, seg, count = struct.unpack_from("<8sIIIIIIQ", data, off)
        assert magic == b"WSNSCAP1" and ver == 1, "not a capture file"
        off += hdr
        frame_bytes = block * ch * 4
        if count == 0xFFFFFFFFFFFFFFFF: count = (len(data) - off) // frame_bytes
        a = array("f"); a.frombytes(data[off:off + count * frame_bytes]); off += count * frame_bytes
        out.append((rate, ch, block, a))
    return out

def db(v): return 20 * math.log10(max(v, 1e-12))

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("engine"); ap.add_argument("patch")
    ap.add_argument("--osc", action="store_true", help="drive y through OSC /sensor/proximity (0..1) instead of setParam")
    ap.add_argument("--wav", help="also write a 4-channel WAV (WS_OUTPUT_GAIN 0.2 applied)")
    ap.add_argument("--hold", type=float, default=1.0, help="seconds per step")
    a = ap.parse_args()
    patch = json.load(open(a.patch))
    tmp = tempfile.mkdtemp(prefix="quadcheck-")
    cap = os.path.join(tmp, "cap.bin")
    p = subprocess.Popen([os.path.abspath(a.engine), "--null-audio", "--settings", os.path.join(tmp, "settings.json"),
                          "--capture-null-sink", cap], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.PIPE, text=True, encoding="utf-8")
    lines = queue.Queue()
    threading.Thread(target=lambda: [lines.put(l) for l in p.stdout], daemon=True).start()
    err = []
    threading.Thread(target=lambda: [err.append(l) for l in p.stderr], daemon=True).start()
    def wait_for(pred, timeout=10):
        end = time.time() + timeout
        while time.time() < end:
            try: msg = json.loads(lines.get(timeout=0.2))
            except queue.Empty: continue
            except ValueError: continue
            if pred(msg): return msg
        raise SystemExit("timeout waiting for engine; stderr:\n" + "".join(err[-10:]))
    n = [0]
    def send(type_, **kw):
        n[0] += 1; rid = f"r{n[0]}"
        p.stdin.write(json.dumps({"v": 0, "id": rid, "type": type_, **kw}) + "\n"); p.stdin.flush()
        return wait_for(lambda m: m.get("id") == rid or m.get("re") == rid)
    wait_for(lambda m: m.get("type") == "hello")
    r = send("loadGraph", patch=patch)
    if not r.get("ok", False): raise SystemExit(f"loadGraph refused: {json.dumps(r)[:400]}")
    time.sleep(0.5)
    steps = [-1.0, -0.5, 0.0, 0.5, 1.0]
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    marks_before = []
    for y in steps:
        if a.osc:
            marks_before.append(("osc", y))
            sock.sendto(osc_float("/sensor/proximity", (y + 1) / 2), ("127.0.0.1", 9000))
            send("setParam", moduleId=2, paramId="x", value=0)  # a harmless command so FILE.marks records the time
        else:
            marks_before.append(("param", y))
            r = send("setParam", moduleId=2, paramId="y", value=y)
            if not r.get("ok", False): raise SystemExit(f"setParam refused: {json.dumps(r)[:300]}")
        time.sleep(a.hold)
    p.stdin.close(); p.wait(timeout=20)
    time.sleep(0.2)
    print("".join(err[-3:]).strip())
    segs = read_capture(cap)
    rate, ch, block, data = segs[-1]
    marks = [json.loads(l) for l in open(cap + ".marks")]
    step_marks = [m for m in marks if m.get("type") == "setParam"][-len(steps):]
    total_blocks = len(data) // (ch * block)
    settle = int(0.3 * rate / block) + 1  # skip ramp (5 ms) and OSC smoothing (50 ms) generously
    results, failures = [], []
    for i, (m, (_, y)) in enumerate(zip(step_marks, marks_before)):
        b0 = m["b1"] + settle
        b1 = (step_marks[i + 1]["b0"] if i + 1 < len(step_marks) else total_blocks) - 1
        f0, f1 = b0 * block, b1 * block
        rms = []
        for c in range(4):
            s = data[f0 * ch + c:f1 * ch:ch]
            rms.append(math.sqrt(sum(v * v for v in s) / max(len(s), 1)))
        peak = max((abs(v) for v in data[f0 * ch:f1 * ch]), default=0)
        results.append((y, rms, peak))
    ref_power = sum(v * v for v in results[2][1])
    print(f"rate={rate} capture_channels={ch} block={block}  (channels 0..3 = FL FR RL RR)")
    print("    y   |   FL dB    FR dB    RL dB    RR dB | total dB vs centre | peak")
    for y, rms, peak in results:
        power = sum(v * v for v in rms)
        print(f" {y:+.2f}  | " + " ".join(f"{db(v):7.1f} " for v in rms) +
              f"|      {10*math.log10(max(power,1e-24)/max(ref_power,1e-24)):+.2f}         | {peak:.3f}")
        loud = max(rms)
        if y == -1.0 and not (min(rms[0], rms[1]) > 0 and db(max(rms[2], rms[3])) - db(loud) < -60): failures.append("y=-1: rear not silent")
        if y == 1.0 and not (min(rms[2], rms[3]) > 0 and db(max(rms[0], rms[1])) - db(loud) < -60): failures.append("y=+1: front not silent")
        if y == 0.0 and db(max(rms)) - db(min(rms)) > 0.5: failures.append("y=0: channels differ by more than 0.5 dB")
        if abs(10 * math.log10(max(power, 1e-24) / max(ref_power, 1e-24))) > 0.5: failures.append(f"y={y}: total power off by more than 0.5 dB")
        if peak > 5.0: failures.append(f"y={y}: sample over 5.0 (would clip after gain 0.2)")
    if a.wav:
        f0 = step_marks[0]["b0"] * block
        with wave.open(a.wav, "wb") as w:
            w.setnchannels(4); w.setsampwidth(2); w.setframerate(rate)
            buf = bytearray()
            for i in range(f0, len(data) // ch):
                for c in range(4):
                    v = max(-1.0, min(1.0, data[i * ch + c] * 0.2))
                    buf += struct.pack("<h", int(v * 32767))
            w.writeframes(bytes(buf))
        print("wrote", a.wav)
    print("RESULT:", "PASS" if not failures else "FAIL\n  " + "\n  ".join(failures))
    return 0 if not failures else 1

if __name__ == "__main__":
    sys.exit(main())
