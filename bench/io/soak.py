# SPDX-License-Identifier: GPL-3.0-only
"""OB-g1: device-off OSC endurance, localhost only, null-audio sidecar."""
from __future__ import annotations

import argparse
from collections import deque
import json
import math
import os
from pathlib import Path
import platform
import queue
import re
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parents[2]
HOST = "127.0.0.1"
TIERS = {"L0": 60, "L1": 600, "L2": 3600, "L3": 14400, "L4": 43200, "L5": 86400}
PROFILES = ("osc-gates", "osc-heavy", "osc-stress", "midi-m8", "mixed")
MIDI_PROFILES = frozenset(("midi-m8", "mixed"))
OSC_LOAD_PROFILES = frozenset(("osc-heavy", "osc-stress", "mixed"))
EDIT_MODES = {"config-edits": "loadGraph", "config-edits-apply": "applyGraph"}
POST_FAULT_MS = 1000
OSC_OUT_MODULE = 2
MIDI_STOP_FIELDS = ("dropped", "ring_full", "malformed", "send_fail", "release_panics")
A2_FAILURES = ("missing_echo", "missing_gate_edge", "stuck_gate",
               "gate_edge_order", "unexpected_gate_edge")


class Stop(Exception):
    def __init__(self, check, detail, witness=None):
        self.check, self.detail, self.witness = check, detail, witness
        super().__init__(f"{check}: {detail}")


def is_edit_mode(mode):
    return mode in EDIT_MODES


def edit_command(mode):
    return EDIT_MODES[mode]


def apply_edit_record(serial, reply):
    """Facts from an applyGraph reply: path, replaced IDs, unapplied count.

    Anything missing or of the wrong type stays None (unobserved), never guessed.
    """
    result = reply.get("result") if isinstance(reply, dict) else None
    result = result if isinstance(result, dict) else {}
    path = result.get("path")
    replaced = result.get("replaced")
    unapplied = result.get("unapplied")
    if not (isinstance(replaced, list) and
            all(type(i) is int and i >= 0 for i in replaced)):
        replaced = None
    else:
        replaced = sorted(set(replaced))
    if path not in ("live", "restart"):
        path = None
    return {"edit": serial, "path": path, "replaced": replaced,
            "unapplied": len(unapplied) if isinstance(unapplied, list) else None,
            "observed": path is not None and replaced is not None}


def edit_replaced_vs_kept(attribution, edits):
    """Per edit: replaced IDs, path and per-route drop columns tagged replaced/kept.

    Events come from osc_drop_attribution and are tied to their nearest edit
    window. Diagnostic only; unobserved replacement leaves the flags None.
    """
    rows = []
    for edit in edits:
        replaced = edit.get("replaced")
        routes = {}
        for event in attribution.get("events", []):
            if event.get("edit") != edit["edit"]:
                continue
            col = routes.setdefault(event["route"], {
                "dropped": 0, "budget": 0, "enqueue": 0,
                "replaced": None if replaced is None else
                    (event["route"].isdigit() and int(event["route"]) in replaced)})
            col["dropped"] += event["delta"]
            for name, key in (("budget", "budget_delta"), ("enqueue", "enqueue_delta")):
                if event.get(key) is None or col[name] is None:
                    col[name] = None
                else:
                    col[name] += event[key]
        known = replaced is not None
        rows.append({
            "edit": edit["edit"], "path": edit.get("path"), "replaced": replaced,
            "unapplied": edit.get("unapplied"), "routes": routes,
            "dropped_on_replaced": sum(c["dropped"] for c in routes.values() if c["replaced"]) if known else None,
            "dropped_on_kept": sum(c["dropped"] for c in routes.values() if not c["replaced"]) if known else None})
    return rows


def osc_string(value):
    data = value.encode("ascii") + b"\0"
    return data + b"\0" * (-len(data) % 4)


def encode(address, value):
    if not address.startswith("/") or not math.isfinite(value) or not 0 <= value <= 1:
        raise ValueError("invalid OSC address/value")
    return osc_string(address) + osc_string(",f") + struct.pack(">f", value)


def decode(packet):
    def read(pos):
        end = packet.find(b"\0", pos)
        if end < 0:
            raise ValueError("unterminated OSC string")
        return packet[pos:end].decode("ascii"), (end + 4) & ~3
    address, pos = read(0)
    tags, pos = read(pos)
    if not address.startswith("/") or tags != ",f" or pos + 4 > len(packet):
        raise ValueError("unexpected OSC packet")
    return address, struct.unpack_from(">f", packet, pos)[0]


def row(address, kind="cv"):
    return {"pattern": address, "argument": 0, "kind": kind,
            "input_min": 0, "input_max": 1, "output_min": 0, "output_max": 1,
            "smoothing_ms": 0, "timeout_ms": 0, "stale": "hold"}


def patch(profile, port_in, port_out):
    if profile not in PROFILES:
        raise ValueError(profile)
    modules = [
        {"id": 1, "module": "osc.in", "version": 1,
         "config": {"version": 1, "port": port_in, "lan": False,
                    "rows": [row("/io/seq"), row("/io/gate", "gate")]}},
        {"id": 2, "module": "osc.out", "version": 1,
         "config": {"version": 1, "port": port_out, "rate_hz": 500,
                    "rows": [{"address": "/io/echo", "kind": "cv", "deadband": 0},
                             {"address": "/io/edge", "kind": "gate", "deadband": 0}]}},
        {"id": 90, "module": "essentials.output", "version": 2}]
    if profile in OSC_LOAD_PROFILES:
        # Each OSC In module permits 8 configured rows, not 64.
        for group in range(8):
            modules.append({"id": 10 + group, "module": "osc.in", "version": 1,
                            "config": {"version": 1, "port": port_in, "lan": False,
                                       "rows": [row(f"/io/load/{group * 8 + i:02d}",
                                                    "gate" if (group * 8 + i) % 2 else "cv")
                                                for i in range(8)]}})
    connections = [{"kind": "signal",
                    "from": {"module": 1, "port": f"row{i}"},
                    "to": {"module": 2, "port": f"row{i}"}} for i in (1, 2)]
    if profile in MIDI_PROFILES:
        modules.extend([
            {"id": 80, "module": "midi.in", "version": 1,
             "config": {"endpoint": "all_enabled"}},
            {"id": 81, "module": "midi.to_cv", "version": 1,
             "parameters": {"voice_count": 4}},
        ])
        connections.append({"kind": "event",
                            "from": {"module": 80, "port": "midi"},
                            "to": {"module": 81, "port": "midi"}})
    return {"format": "wirescape.native.patch", "version": 2,
            "settings": {"sample_rate": 48000, "max_block_frames": 128,
                         "max_channels": 16, "seed": 305},
            "modules": modules,
            "connections": connections,
            "outputs": [{"module": 90, "port": "audio", "bus_channel": i}
                        for i in (0, 1)]}


def sidecar_args(engine, settings, profile):
    if profile not in PROFILES:
        raise ValueError(profile)
    flags = [str(engine), "--null-audio", "--bench-summary", "--settings", str(settings)]
    if profile in MIDI_PROFILES:
        flags.append("--scripted-midi")
    return flags


class Sidecar:
    def __init__(self, engine, settings, profile="osc-gates"):
        self.messages = queue.Queue()
        self.errors = deque(maxlen=300)
        self.proc = subprocess.Popen(
            sidecar_args(engine, settings, profile),
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        threading.Thread(target=self._read, daemon=True).start()
        threading.Thread(target=self._err, daemon=True).start()
        try:
            self.hello = self.messages.get(timeout=10)
            if self.hello.get("type") != "hello":
                raise Stop("engine_hello", str(self.hello))
        except Exception:
            self.close()
            raise

    def _read(self):
        try:
            for line in self.proc.stdout:
                try:
                    self.messages.put(json.loads(line))
                except (UnicodeDecodeError, ValueError):
                    self.messages.put({"type": "invalid_stdout"})
        except OSError:
            pass

    def _err(self):
        for line in self.proc.stderr:
            self.errors.append(line.decode(errors="replace").strip())

    def load(self, graph, serial, command="loadGraph"):
        token = f"io-load-{serial}"
        self.last_reply = None
        try:
            self.proc.stdin.write((json.dumps(
                {"v": 0, "id": token, "type": command, "patch": graph},
                separators=(",", ":")) + "\n").encode())
            self.proc.stdin.flush()
        except OSError as exc:
            raise Stop("engine_exit", str(exc)) from exc
        pending = []
        deadline = time.monotonic() + 10
        while time.monotonic() < deadline:
            try:
                msg = self.messages.get(timeout=min(.1, max(.001, deadline - time.monotonic())))
            except queue.Empty:
                if self.proc.poll() is not None:
                    raise Stop("engine_exit", f"exit={self.proc.returncode}")
                continue
            if msg.get("re") == token:
                if msg.get("ok") is not True:
                    raise Stop(command, str(msg))
                self.last_reply = msg
                return pending
            pending.append(msg)
        raise Stop(f"{command}_timeout", token)

    def close(self):
        try:
            if self.proc.stdin and not self.proc.stdin.closed:
                self.proc.stdin.close()
        except OSError:
            pass
        try:
            code = self.proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            code = self.proc.wait(timeout=5)
        return code, "\n".join(self.errors)


def counters(message):
    state = message.get("status", message)
    result = {}
    osc = state.get("osc", {})
    for kind in ("routes", "out"):
        for i, route in enumerate(osc.get(kind, [])):
            for name in ("dropped", "malformed", "truncated"):
                if type(route.get(name)) is int:
                    result[f"osc.{kind}.{route.get('module', i)}.{name}"] = route[name]
    midi = state.get("midi", {})
    observed = midi.get("counters", midi)
    for name in (*MIDI_STOP_FIELDS, "release_panic"):
        if type(observed.get(name)) is int:
            result[f"midi.{name}"] = observed[name]
    return result


def osc_drop_diagnostics(status):
    """Preserve optional OSC attribution fields without affecting stop gates.

    Listener snapshots repeat across routes on a shared port. Deduplicate
    identical observations, but retain disagreements: relaxed atomic reads
    are observational, not one transactional service snapshot.
    """
    routes, listeners = {}, {}
    for i, route in enumerate(status.get("osc", {}).get("routes", [])):
        port = route.get("port")
        split = {name: route[name] for name in ("budget_dropped", "enqueue_dropped")
                 if type(route.get(name)) is int}
        if split:
            if type(port) is int:
                split["port"] = port
            routes[str(route.get("module", i))] = split
        observed = {name: route["listener_" + name]
                    for name in ("budget_dropped", "enqueue_dropped")
                    if type(route.get("listener_" + name)) is int}
        if observed and type(port) is int:
            snapshots = listeners.setdefault(str(port), [])
            if observed not in snapshots:
                snapshots.append(observed)
    return {"routes": routes, "listeners": listeners}


def osc_drop_attribution(samples, edits):
    """Diagnostic only: per-route drop split and each drop's time vs edit windows.

    `samples` is [(monotonic_s, status)] in order; `edits` carries
    started_at/completed_at. Event time is the status sample that first showed
    the rise, so it is an upper bound at the status cadence. Fields the engine
    does not expose stay None. Never read by a stop gate or classification.
    """
    def window(now):
        best = None
        for edit in edits:
            start, end = edit["started_at"], edit.get("completed_at")
            end = start if end is None else end
            if start <= now <= end:
                return "inside", edit["serial"], 0.0
            off = (now - start) if now < start else (now - end)
            if best is None or abs(off) < abs(best[2]):
                best = ("before" if now < start else "after", edit["serial"], off)
        return best or ("none", None, None)
    routes, events, last = {}, [], {}
    for now, status in samples:
        for i, route in enumerate(status.get("osc", {}).get("routes", [])):
            key = str(route.get("module", i))
            if type(route.get("dropped")) is not int:
                continue
            cur = {n: route[n] if type(route.get(n)) is int else None
                   for n in ("dropped", "budget_dropped", "enqueue_dropped")}
            prev = last.get(key, {"dropped": 0, "budget_dropped": 0, "enqueue_dropped": 0})
            if cur["dropped"] > prev["dropped"]:
                where, serial, off = window(now)
                events.append({
                    "route": key, "at_s": now, "delta": cur["dropped"] - prev["dropped"],
                    "budget_delta": None if cur["budget_dropped"] is None else
                        cur["budget_dropped"] - (prev["budget_dropped"] or 0),
                    "enqueue_delta": None if cur["enqueue_dropped"] is None else
                        cur["enqueue_dropped"] - (prev["enqueue_dropped"] or 0),
                    "window": where, "edit": serial,
                    "offset_ms": None if off is None else off * 1000})
            last[key] = {n: (v if v is not None else prev.get(n)) for n, v in cur.items()}
            routes[key] = dict(cur)
    for row in routes.values():
        split = (row["budget_dropped"], row["enqueue_dropped"])
        row["unattributed"] = None if None in split else row["dropped"] - sum(split)
    return {"routes": routes, "events": events}


def midi_received(status):
    details = status.get("midi", {}).get("counters")
    if not isinstance(details, dict) or any(
            type(details.get(name)) is not int for name in ("received", *MIDI_STOP_FIELDS)):
        raise Stop("midi_counters_unavailable", "scripted Host counters absent or invalid")
    return details["received"]


def check_counters(before, after):
    for name, value in after.items():
        if name in before:
            if value > before[name]:
                raise Stop("counter_rise", f"{name}: {before[name]} -> {value}")
            if value < before[name]:
                raise Stop("counter_reset", f"{name}: {before[name]} -> {value}")


def record_counters(result, baseline, current):
    """Keep the actual failing sample and include fresh-service stop counters.

    OSC route/out counters start at zero when the graph creates the service.
    MIDI hello supplies the pre-load baseline for its own counters. A newly
    exposed OSC key (including mixed profiles) must not hide early losses.
    """
    for name in current:
        baseline.setdefault(name, 0)
    result["counters_before"] = dict(baseline)
    result["counters_after"] = dict(current)
    check_counters(baseline, current)


def record_midi_received(result, received):
    """Retain the observed sample even when the monotonicity check fails."""
    previous = result["midi_received_after"]
    result["midi_received_after"] = received
    if received < previous:
        raise Stop("midi_counter_reset", f"received count decreased: {previous} -> {received}")
    return received > previous


def percentile(values, percent):
    if not values:
        return None
    return sorted(values)[max(0, math.ceil(len(values) * percent / 100) - 1)]


def rss_bytes(pid):
    if sys.platform.startswith("linux"):
        try:
            match = re.search(r"^VmRSS:\s+(\d+)\s+kB",
                              Path(f"/proc/{pid}/status").read_text(), re.M)
            return int(match.group(1)) * 1024 if match else None
        except (OSError, ValueError):
            return None
    if sys.platform == "win32":
        try:
            import ctypes
            from ctypes import wintypes
            class PMC(ctypes.Structure):
                _fields_ = [("cb", wintypes.DWORD), ("PageFaultCount", wintypes.DWORD),
                            ("PeakWorkingSetSize", ctypes.c_size_t),
                            ("WorkingSetSize", ctypes.c_size_t),
                            ("QuotaPeakPagedPoolUsage", ctypes.c_size_t),
                            ("QuotaPagedPoolUsage", ctypes.c_size_t),
                            ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t),
                            ("QuotaNonPagedPoolUsage", ctypes.c_size_t),
                            ("PagefileUsage", ctypes.c_size_t),
                            ("PeakPagefileUsage", ctypes.c_size_t)]
            handle = ctypes.windll.kernel32.OpenProcess(0x1000 | 0x0400, False, pid)
            if handle:
                try:
                    data = PMC()
                    data.cb = ctypes.sizeof(data)
                    if ctypes.windll.psapi.GetProcessMemoryInfo(handle, ctypes.byref(data), data.cb):
                        return int(data.WorkingSetSize)
                finally:
                    ctypes.windll.kernel32.CloseHandle(handle)
        except (OSError, AttributeError, ImportError):
            pass
    return None


class Watch:
    def __init__(self):
        self.sequence = 0
        self.expected_seq = deque()
        self.expected_edges = deque()
        self.latencies_ms = []
        self.last_gate = 0
        self.gate_seen = False
        self.fall_at = None
        self.high_edge = None
        self.edit = None
        self.edit_windows = []
        self.last_edge = None
        self.events = deque(maxlen=20000)

    def note(self, now, event):
        self.events.append((now, event))

    def begin_edit(self, serial, now, command="loadGraph"):
        """Pin only the specific sends/edges already in flight at edit start."""
        self.edit = {
            "serial": serial, "command": command, "started_at": now, "completed_at": None,
            "sequences": tuple(self.expected_seq),
            "edges": tuple(self.expected_edges),
            "active_high": self.high_edge if self.last_gate == 1 else None,
        }
        self.edit_windows.append(self.edit)
        self.note(now, f"{command} start id={serial} seq={len(self.edit['sequences'])} "
                  f"edges={len(self.edit['edges'])} high={self.edit['active_high'] is not None}")

    def end_edit(self, now):
        if self.edit is not None:
            self.edit["completed_at"] = now
            self.note(now, f"{self.edit.get('command', 'loadGraph')} end id={self.edit['serial']}")

    def attribute_fault(self, failure, now):
        """Return an A2 witness only for a pre-edit in-flight sentinel.

        A later failure with the same check name is never made expected merely
        because an older config edit occurred. At most 350ms after the actual
        loadGraph response is attributable (250ms OSC echo budget + margin).
        """
        edit = self.edit
        if (edit is None or edit["completed_at"] is None or
                not edit["started_at"] <= now <= edit["completed_at"] + .350):
            return None
        witness = failure.witness
        if failure.check == "missing_echo":
            matched = witness in edit["sequences"]
            kind = "sequence"
        elif failure.check in ("missing_gate_edge", "gate_edge_order"):
            matched = witness in edit["edges"]
            kind = "edge"
        elif failure.check == "stuck_gate":
            matched = witness is not None and (
                witness == edit["active_high"] or witness in edit["edges"])
            kind = "high_edge"
        else:
            return None
        if not matched:
            return None
        return {
            "edit_id": edit["serial"],
            "started_at": edit["started_at"],
            "completed_at": edit["completed_at"],
            "observed_at": now,
            "pending_at_edit": {"sequences": len(edit["sequences"]),
                                "edges": len(edit["edges"]),
                                "active_high": edit["active_high"] is not None},
            "witness": {"kind": kind, "value": witness[0], "sent_at": witness[1]},
            "fault": {"check": failure.check, "detail": failure.detail},
        }

    def send_seq(self, now):
        self.sequence += 1
        value = (self.sequence % 1023 + 1) / 1024
        self.expected_seq.append((value, now))
        self.note(now, f"seq {self.sequence} value={value:.6f}")
        return "/io/seq", value

    def send_gate(self, now, high):
        value = int(high)
        self.expected_edges.append((value, now))
        if not high:
            self.fall_at = now
        self.note(now, f"gate_out {value}")
        return "/io/gate", float(value)

    def receive(self, now, address, value):
        if not math.isfinite(value):
            raise Stop("malformed_echo", address)
        self.note(now, f"osc_out {address}={value:.6f}")
        if address == "/io/echo":
            if self.expected_seq and abs(value - self.expected_seq[0][0]) <= .0005:
                _, start = self.expected_seq.popleft()
                self.latencies_ms.append((now - start) * 1000)
        elif address == "/io/edge":
            level = int(value >= .5)
            if not self.gate_seen:
                self.gate_seen = True
                if not level:
                    return
            if level == self.last_gate:
                return
            self.last_gate = level
            self.last_edge = {"value": level, "at": now}
            if not self.expected_edges:
                raise Stop("unexpected_gate_edge", str(level))
            expected, _ = self.expected_edges.popleft()
            if level != expected:
                raise Stop("gate_edge_order", f"expected={expected} actual={level}",
                           (expected, _))
            if level:
                self.high_edge = (expected, _)
            else:
                self.high_edge = None
                self.fall_at = None

    def check(self, now):
        if self.fall_at is not None and self.last_gate == 1 and now - self.fall_at > .050:
            raise Stop("stuck_gate", "gate >50ms after scheduled fall", self.high_edge)
        if self.expected_edges and now - self.expected_edges[0][1] > .050:
            raise Stop("missing_gate_edge", str(self.expected_edges[0][0]),
                       self.expected_edges[0])
        if self.expected_seq and now - self.expected_seq[0][1] > .250:
            raise Stop("missing_echo", f"seq value={self.expected_seq[0][0]:.6f}",
                       self.expected_seq[0])


def bench_line(stderr):
    for line in reversed(stderr.splitlines()):
        if line.startswith("bench "):
            try:
                return {k: float(v) if any(c in v for c in ".eE") else int(v)
                        for k, v in re.findall(r"([a-z_0-9]+)=([0-9.eE+\-]+)", line)}
            except ValueError:
                return None
    return None


BENCH_STOP_FIELDS = ("overruns", "faults", "overrun_render_count", "overrun_wake_count")


def check_bench(bench):
    if bench is None:
        raise Stop("bench_missing", "expected --bench-summary on shutdown")
    for key in BENCH_STOP_FIELDS:
        if key not in bench or not isinstance(bench[key], (float, int)):
            raise Stop("bench_missing", f"missing/invalid bench field: {key}")
        if not math.isfinite(bench[key]) or bench[key] < 0:
            raise Stop("bench_missing", f"invalid bench field: {key}={bench[key]}")
        if bench[key] > 0:
            raise Stop("bench_fault", f"{key}={bench[key]}")


def apply_shutdown_checks(result, exit_code, stderr):
    """XFAIL retains its A2 witness, but cannot hide bench faults or engine exit."""
    result["bench"] = bench_line(stderr)
    if result["status"] not in ("passed", "xpass", "xfail"):
        return
    try:
        if exit_code != 0:
            raise Stop("engine_exit", f"shutdown exit={exit_code}")
        check_bench(result["bench"])
    except Stop as exc:
        result["status"] = "failed"
        result["first_failure"] = {"check": exc.check, "detail": exc.detail}


def source_sha():
    try:
        return subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT,
                                       stderr=subprocess.DEVNULL, timeout=4).decode().strip()
    except (OSError, subprocess.CalledProcessError, subprocess.TimeoutExpired):
        return "unknown"


def check_previous(path, tier, source, profile, mode):
    previous_tier = list(TIERS)[list(TIERS).index(tier) - 1]
    doc = json.loads(path.read_text(encoding="utf-8"))
    if (doc.get("status") != "passed" or doc.get("tier") != previous_tier or
            doc.get("source_sha") != source or doc.get("profile") != profile or
            doc.get("edit_mode") != mode):
        raise Stop("tier_prerequisite", f"passing same-SHA {previous_tier} needed")


def load_baseline(path, source, profile, mode):
    doc = json.loads(path.read_text(encoding="utf-8"))
    if (doc.get("status") != "passed" or doc.get("tier") != "L0" or
            doc.get("source_sha") != source or doc.get("profile") != profile or
            doc.get("edit_mode") != mode or
            not isinstance(doc.get("p99_ms"), (float, int)) or doc["p99_ms"] <= 0):
        raise Stop("L0_baseline", "passing same-SHA L0 report with p99 required")
    return float(doc["p99_ms"])


def observes_after_fault(mode):
    """Only the applyGraph edit mode keeps observing after its first fault."""
    return mode == "config-edits-apply"


def fault_window(edits, now, after_s=POST_FAULT_MS / 1000):
    """The edit window a fault at `now` falls inside or within `after_s` after, else None."""
    for edit in reversed(edits):
        end = edit.get("completed_at")
        end = edit["started_at"] if end is None else end
        if edit["started_at"] <= now <= end + after_s:
            return edit
    return None


def observe_after_fault(child, samples, duration_ms, now=time.monotonic, wait=time.sleep):
    """Read status for `duration_ms` more; append (time, status) to `samples`.

    Observation only: nothing here feeds a stop rule or classification, and it
    never raises. Returns the milliseconds actually spent observing.
    """
    start = now()
    deadline = start + duration_ms / 1000
    try:
        while now() < deadline:
            if child.proc.poll() is not None:
                break
            while True:
                try:
                    msg = child.messages.get_nowait()
                except queue.Empty:
                    break
                if msg.get("type") == "status":
                    samples.append((now(), msg.get("status", {})))
            wait(.002)
    except (OSError, ValueError, AttributeError):
        pass
    return (now() - start) * 1000


def post_fault_observation(before, after, replaced, observed_ms):
    """Per-route drop deltas (budget/enqueue split) seen after the fault, tagged replaced/kept.

    `before` are the samples up to the fault, `after` those read in the window.
    A route's delta is its last post-fault value minus its last pre-fault value
    (0 if never seen). Split or replacement unknown stays None.
    """
    base = {}
    for _, status in before:
        for i, route in enumerate(status.get("osc", {}).get("routes", [])):
            base[str(route.get("module", i))] = route
    last = {}
    for _, status in after:
        for i, route in enumerate(status.get("osc", {}).get("routes", [])):
            if type(route.get("dropped")) is int:
                last[str(route.get("module", i))] = route
    routes = {}
    for key, cur in last.items():
        old = base.get(key, {})
        def delta(name, cur=cur, old=old):
            if type(cur.get(name)) is not int:
                return None
            return cur[name] - (old.get(name) if type(old.get(name)) is int else 0)
        routes[key] = {"dropped": delta("dropped"), "budget": delta("budget_dropped"),
                       "enqueue": delta("enqueue_dropped"),
                       "replaced": None if replaced is None else
                           (key.isdigit() and int(key) in replaced)}
    known = replaced is not None
    return {"observed_ms": observed_ms, "samples": len(after), "routes": routes,
            "dropped_on_replaced": sum(r["dropped"] for r in routes.values() if r["replaced"]) if known else None,
            "dropped_on_kept": sum(r["dropped"] for r in routes.values() if not r["replaced"]) if known else None}


def gate_edge_witness(edge, window, replaced):
    """The last gate edge seen vs the applyGraph window and the pinned sentinels."""
    if edge is None or window is None:
        return None
    start, end = window["started_at"], window.get("completed_at")
    return {
        "edge_value": edge["value"],
        "ms_after_apply_start": (edge["at"] - start) * 1000,
        "ms_after_apply_reply": None if end is None else (edge["at"] - end) * 1000,
        "edit": window["serial"],
        "pinned_edges": [[value, (sent - start) * 1000] for value, sent in window["edges"]],
        "pending_sequences": len(window["sequences"]),
        "active_high_at_edit": window["active_high"] is not None,
        "replaced": replaced,
        "osc_out_module": OSC_OUT_MODULE,
        "osc_out_replaced": None if replaced is None else OSC_OUT_MODULE in replaced,
    }


def classify(edit_mode, e5, failure, a2_observation=None):
    if not is_edit_mode(edit_mode) or e5:
        return ("failed", failure) if failure else ("passed", None)
    if failure is None:
        return "xpass", {"check": "A2_unexpected_pass",
                         "detail": "no measured pre-E5 edit-time disruption"}
    if (a2_observation is not None and failure["check"] in A2_FAILURES and
            a2_observation.get("fault") == failure):
        return "xfail", {"check": "A2_expected_failure",
                         "detail": str(failure),
                         "edit_id": a2_observation["edit_id"]}
    return "failed", failure


def post_edit_observed_ms(samples, edits):
    """Milliseconds of status samples seen after the last edit completed (None if unobserved)."""
    ends = [e["completed_at"] for e in edits if e.get("completed_at") is not None]
    if not ends or not samples:
        return None
    gap = samples[-1][0] - max(ends)
    return gap * 1000 if gap >= 0 else None


def summary_line(result):
    """One stdout line with the per-edit and per-route facts, so CI logs carry them."""
    doc = {
        "edits": result.get("edit_replaced_vs_kept", []),
        "routes": result.get("osc_drop_attribution", {}).get("routes", {}),
        "events": result.get("osc_drop_attribution", {}).get("events", []),
        "sent": result.get("messages_sent_by_route", {}),
        "post_edit_observed_ms": result.get("post_edit_observed_ms"),
        "elapsed_s": result.get("elapsed_s"),
        "first_failure": result.get("first_failure")}
    for key in ("post_fault_observation", "gate_edge_witness"):
        if key in result:  # present only in config-edits-apply runs
            doc[key] = result[key]
    return "SUMMARY " + json.dumps(doc, sort_keys=True, separators=(",", ":"))


def reports(dest, result):
    dest.mkdir(parents=True, exist_ok=True)
    apply_lines = [] if "post_fault_observation" not in result else [
        f"- Post-fault observation (applyGraph only; diagnostic, after the verdict is fixed): {json.dumps(result['post_fault_observation'], sort_keys=True)}",
        f"- Gate-edge witness (applyGraph only): {json.dumps(result['gate_edge_witness'], sort_keys=True)}"]
    (dest / "report.json").write_text(json.dumps(result, indent=2, sort_keys=True) + "\n")
    failure = result.get("first_failure") or {}
    lines = ["<!-- SPDX-License-Identifier: GPL-3.0-only -->", "# I/O endurance — OB-g1/g2", "",
             f"- Status: {result['status']} (advisory, OB r2.4a)",
             f"- Source: {result['source_sha']}; engine: {result['engine_sha']}",
             f"- Profile/mode/tier: {result['profile']}/{result['edit_mode']}/{result['tier']}",
             f"- Duration: {result['elapsed_s']:.3f}s; tier {result['duration_s']}s",
             f"- First failure: {failure.get('check', 'none')}: {failure.get('detail', '')}",
             f"- Counters before: {json.dumps(result['counters_before'], sort_keys=True)}",
             f"- Counters after: {json.dumps(result['counters_after'], sort_keys=True)}",
             f"- OSC drop diagnostics (latest status; absent means unobserved): {json.dumps(result.get('osc_drop_diagnostics', {}), sort_keys=True)}",
             f"- OSC drop attribution (per route; events timed vs loadGraph windows; diagnostic only): {json.dumps(result.get('osc_drop_attribution', {}), sort_keys=True)}",
             f"- Edit replaced vs kept (applyGraph variant; per edit; diagnostic only): {json.dumps(result.get('edit_replaced_vs_kept', []), sort_keys=True)}",
             *apply_lines,
             f"- Messages sent per route (module ids): {json.dumps(result.get('messages_sent_by_route', {}), sort_keys=True)}; received (echo/edge, all): {result['messages_received']}",
             f"- RTT p99 ms: {result['p99_ms']}; L0 baseline ms: {result['l0_p99_ms']}",
             f"- RSS peak bytes: {result['rss_peak_bytes']}; bench: {result['bench']}",
             f"- Counter coverage: {result['counter_visibility']}",
             f"- Scripted MIDI received before/after: {result['midi_received_before']} / {result['midi_received_after']}",
             f"- Qualifying A2 edit observation: {json.dumps(result['a2_observation'], sort_keys=True)}", "",
             "## Last five seconds of events", "", "Events:",
             *result["events_last_5s"], "End events", ""]
    (dest / "report.md").write_text("\n".join(lines))


def run_tier(engine, profile, mode, tier, output, in_port, out_port, l0_path, previous, e5):
    source = source_sha()
    started = time.monotonic()
    watch = Watch()
    child = None
    status_samples = []
    edit_records = []
    result = {"schema_version": 1, "profile": profile, "edit_mode": mode, "tier": tier,
              "duration_s": TIERS[tier], "platform": platform.platform(), "source_sha": source,
              "engine_sha": "unknown", "advisory": True, "status": "blocked",
              "first_failure": None, "counters_before": {}, "counters_after": {},
              "counter_visibility": {}, "bench": None, "p99_ms": None, "l0_p99_ms": None,
              "osc_drop_diagnostics": {"routes": {}, "listeners": {}},
              "osc_drop_attribution": {"routes": {}, "events": []},
              "edit_replaced_vs_kept": [], "post_edit_observed_ms": None,
              "messages_sent_by_route": {},
              "rss_peak_bytes": None, "events_last_5s": [], "elapsed_s": 0.0,
              "load_edits": 0, "messages_sent": 0, "messages_received": 0,
              "scripted_midi": profile in MIDI_PROFILES,
              "midi_received_before": None, "midi_received_after": None,
              "a2_observation": None}
    if observes_after_fault(mode):
        result["post_fault_observation"] = result["gate_edge_witness"] = None
    try:
        if not engine.is_file() or not os.access(engine, os.X_OK):
            raise Stop("engine_missing", f"executable unavailable: {engine}")
        if source == "unknown":
            raise Stop("source_unpinned", "run from pinned Git checkout")
        l0 = load_baseline(l0_path, source, profile, mode) if l0_path else None
        if tier != "L0":
            if l0 is None:
                raise Stop("L0_baseline", "--baseline-report required")
            if previous is None:
                raise Stop("tier_prerequisite", "--previous-report required")
            check_previous(previous, tier, source, profile, mode)
        result["l0_p99_ms"] = l0
        graph = patch(profile, in_port, out_port)
        with tempfile.TemporaryDirectory(prefix="wlab-ob-g1-") as temp, \
             socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as rx, \
             socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as tx:
            rx.bind((HOST, out_port))
            rx.setblocking(False)
            tx.bind((HOST, 0))
            child = Sidecar(engine, Path(temp) / "settings.json", profile)
            if profile in MIDI_PROFILES:
                result["midi_received_before"] = midi_received({"midi": child.hello.get("midi", {})})
                result["midi_received_after"] = result["midi_received_before"]
            engine_sha = str(child.hello.get("engine", {}).get("sha", "unknown"))
            result["engine_sha"] = engine_sha
            if engine_sha != "unknown" and len(engine_sha) >= 7 and not source.startswith(engine_sha):
                raise Stop("engine_sha_mismatch", f"checkout={source} engine={engine_sha}")
            unprocessed = child.load(graph, 0)
            start = time.monotonic()
            next_seq = next_load = next_rss = start
            next_fall = None
            next_edit = start + 30
            # MIDI hello provides pre-load counts. Fresh OSC service stop
            # counters have a zero baseline, including before the first status.
            initial = (counters({"status": {"midi": child.hello.get("midi", {})}})
                       if profile in MIDI_PROFILES else {})
            rss_anchor = None
            rss_peak = 0
            load_count = 0
            last_rate = 10
            midi_last_progress = start
            sent_by_route = result["messages_sent_by_route"]
            while time.monotonic() - start < TIERS[tier]:
                now = time.monotonic()
                if child.proc.poll() is not None:
                    raise Stop("engine_exit", f"exit={child.proc.returncode}")
                if now >= next_seq:
                    for addr, val in (watch.send_seq(now), watch.send_gate(now, True)):
                        tx.sendto(encode(addr, val), (HOST, in_port))
                        result["messages_sent"] += 1
                        sent_by_route["1"] = sent_by_route.get("1", 0) + 1
                    next_fall = now + .020
                    next_seq += .100
                    if now - next_seq > .100:
                        raise Stop("sender_overrun", "sentinel generator >100ms late")
                if next_fall is not None and now >= next_fall:
                    addr, val = watch.send_gate(now, False)
                    tx.sendto(encode(addr, val), (HOST, in_port))
                    result["messages_sent"] += 1
                    sent_by_route["1"] = sent_by_route.get("1", 0) + 1
                    next_fall = None
                if profile in OSC_LOAD_PROFILES and now >= next_load:
                    rate = min(1600, 200 * (2 ** int((now - start) // 15))) \
                        if profile == "osc-stress" else 200
                    last_rate = rate
                    for i in range(64):
                        value = ((load_count + i * 17) % 97) / 96 \
                            if i % 2 == 0 else float((load_count + i) % 2)
                        tx.sendto(encode(f"/io/load/{i:02d}", value), (HOST, in_port))
                    result["messages_sent"] += 64
                    for i in range(64):
                        group = str(10 + i // 8)
                        sent_by_route[group] = sent_by_route.get(group, 0) + 1
                    load_count += 1
                    next_load += 1 / rate
                    if now - next_load > .250:
                        raise Stop("sender_overrun", f"cannot sustain {rate} Hz per address")
                try:
                    while True:
                        packet, peer = rx.recvfrom(2048)
                        if peer[0] != HOST:
                            raise Stop("nonloopback_traffic", str(peer))
                        addr, value = decode(packet)
                        if addr in ("/io/echo", "/io/edge"):
                            watch.receive(time.monotonic(), addr, value)
                            result["messages_received"] += 1
                except BlockingIOError:
                    pass
                while unprocessed:
                    unprocessed.pop()
                while True:
                    try:
                        msg = child.messages.get_nowait()
                    except queue.Empty:
                        break
                    if msg.get("type") == "invalid_stdout":
                        raise Stop("malformed_sidecar", "invalid NDJSON")
                    if msg.get("type") == "status":
                        status = msg.get("status", {})
                        result["osc_drop_diagnostics"] = osc_drop_diagnostics(status)
                        status_samples.append((now, status))
                        osc = status.get("osc", {})
                        if osc.get("lan") is True or osc.get("bind") not in (None, HOST):
                            raise Stop("lan_forbidden", str(osc.get("bind")))
                        for route in osc.get("routes", []):
                            if route.get("state") not in ("listening", "lan-not-confirmed"):
                                raise Stop("osc_route_unavailable", str(route))
                        for route in osc.get("out", []):
                            if route.get("state") != "sending":
                                raise Stop("osc_out_unavailable", str(route))
                        current = counters(msg)
                        record_counters(result, initial, current)
                        if profile in MIDI_PROFILES:
                            received = midi_received(status)
                            if record_midi_received(result, received):
                                midi_last_progress = now
                                watch.note(now, f"midi received={received}")
                            if now - midi_last_progress > 2.0:
                                raise Stop("midi_stalled", "no scripted Host receives for >2s")
                if now >= next_rss:
                    mem = rss_bytes(child.proc.pid)
                    if mem is not None:
                        rss_peak = max(rss_peak, mem)
                        if now - start >= 600 and rss_anchor is None:
                            rss_anchor = (now, mem)
                        if rss_anchor and now - rss_anchor[0] >= 60:
                            growth = (mem - rss_anchor[1]) / (1024 * 1024) / \
                                     ((now - rss_anchor[0]) / 3600)
                            if growth > 8:
                                raise Stop("rss_growth", f"{growth:.3f} MiB/hour >8 after 10min")
                        result["rss_peak_bytes"] = rss_peak
                    next_rss = now + .100
                    if l0 is not None and len(watch.latencies_ms) >= 10:
                        p99 = percentile(watch.latencies_ms, 99)
                        if p99 > 2 * l0:
                            raise Stop("p99_regression", f"{p99:.3f} ms > 2x L0 {l0:.3f}ms")
                watch.check(now)
                if is_edit_mode(mode) and now >= next_edit:
                    result["load_edits"] += 1
                    watch.begin_edit(result["load_edits"], time.monotonic(), edit_command(mode))
                    try:
                        unprocessed.extend(child.load(graph, result["load_edits"], edit_command(mode)))
                        if mode == "config-edits-apply":
                            edit_records.append(apply_edit_record(result["load_edits"], child.last_reply))
                    finally:
                        watch.end_edit(time.monotonic())
                    next_edit += 30
                time.sleep(.0002)
            result["rate_hz_per_address"] = last_rate
            if profile in MIDI_PROFILES and result["midi_received_after"] <= result["midi_received_before"]:
                raise Stop("midi_stalled", "no scripted MIDI received during tier")
            until = time.monotonic() + .250
            while time.monotonic() < until and (watch.expected_seq or watch.expected_edges):
                try:
                    packet, peer = rx.recvfrom(2048)
                except BlockingIOError:
                    time.sleep(.001)
                    continue
                if peer[0] != HOST:
                    raise Stop("nonloopback_traffic", str(peer))
                addr, value = decode(packet)
                watch.receive(time.monotonic(), addr, value)
            watch.check(time.monotonic())
            if watch.expected_seq or watch.expected_edges:
                raise Stop("missing_echo", "pending seq/gate at boundary")
            result["status"], result["first_failure"] = classify(mode, e5, None)
    except (Stop, OSError, ValueError, queue.Empty, subprocess.TimeoutExpired) as exc:
        check = exc.check if isinstance(exc, Stop) else type(exc).__name__
        detail = exc.detail if isinstance(exc, Stop) else str(exc)
        failure = {"check": check, "detail": detail}
        observation = watch.attribute_fault(exc, time.monotonic()) if isinstance(exc, Stop) else None
        result["a2_observation"] = observation
        result["status"], result["first_failure"] = classify(
            mode, e5, failure, observation)
        if check in ("engine_missing", "source_unpinned", "L0_baseline", "tier_prerequisite"):
            result["status"] = "blocked"
        # Observation only, after the verdict above is fixed; never changes it.
        if child and observes_after_fault(mode):
            fault_at = time.monotonic()
            window = fault_window(watch.edit_windows, fault_at)
            if window is not None:
                n_before = len(status_samples)
                after = []
                observed_ms = observe_after_fault(child, after, POST_FAULT_MS)
                status_samples.extend(after)
                record = next((r for r in edit_records if r["edit"] == window["serial"]), None)
                replaced = record["replaced"] if record else None
                result["post_fault_observation"] = post_fault_observation(
                    status_samples[:n_before], after, replaced, observed_ms)
                if check in ("unexpected_gate_edge", *A2_FAILURES):
                    result["gate_edge_witness"] = gate_edge_witness(
                        watch.last_edge, window, replaced)
    finally:
        if child:
            exit_code, stderr = child.close()
            apply_shutdown_checks(result, exit_code, stderr)
        result["elapsed_s"] = time.monotonic() - started
        result["osc_drop_attribution"] = osc_drop_attribution(
            status_samples, watch.edit_windows)
        result["post_edit_observed_ms"] = post_edit_observed_ms(status_samples, watch.edit_windows)
        result["edit_replaced_vs_kept"] = edit_replaced_vs_kept(
            result["osc_drop_attribution"], edit_records)
        result["p99_ms"] = percentile(watch.latencies_ms, 99)
        cutoff = time.monotonic() - 5
        result["events_last_5s"] = [f"{t:.6f} {event}" for t, event in watch.events if t >= cutoff]
        result["counter_visibility"] = {
            "available": sorted(result["counters_after"]),
            "unexposed_on_current_engine": ["osc.in.malformed", "osc.in.truncated"] +
                ([] if profile in MIDI_PROFILES else ["midi.counters (requires --scripted-midi)"])}
        reports(output / profile / mode / tier, result)
    return result


def self_test():
    found = []
    class Dead:
        returncode = 137
        def poll(self):
            return 137
    try:
        dead = Dead()
        if dead.poll() is not None:
            raise Stop("engine_exit", f"exit={dead.returncode}")
    except Stop as exc:
        assert exc.check == "engine_exit"
        found.append("engine_exit")
    lost = Watch()
    lost.send_seq(10)
    try:
        lost.check(10.3)
    except Stop as exc:
        assert exc.check == "missing_echo"
        found.append("missing_echo")
    stuck = Watch()
    stuck.send_gate(10, True)
    stuck.receive(10.002, "/io/edge", 1)
    stuck.send_gate(10.020, False)
    try:
        stuck.check(10.071)
    except Stop as exc:
        assert exc.check == "stuck_gate"
        found.append("stuck_gate")
    assert found == ["engine_exit", "missing_echo", "stuck_gate"]
    return found


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path)
    parser.add_argument("--profile", choices=PROFILES, default="osc-gates")
    parser.add_argument("--edit-mode", choices=("still", *EDIT_MODES), default="still")
    choice = parser.add_mutually_exclusive_group()
    choice.add_argument("--tier", choices=TIERS, default="L0")
    choice.add_argument("--ladder", action="store_true")
    parser.add_argument("--baseline-report", type=Path)
    parser.add_argument("--previous-report", type=Path)
    parser.add_argument("--report-dir", type=Path, default=ROOT / "build_reports/io-soak")
    parser.add_argument("--port-in", type=int, default=9000)
    parser.add_argument("--port-out", type=int, default=9001)
    parser.add_argument("--e5-merged", action="store_true")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args(argv)
    if args.self_test:
        print("SELF-TEST PASS: " + ", ".join(self_test()))
        return 0
    if args.engine is None:
        parser.error("--engine is required")
    if not (1 <= args.port_in <= 65535 and 1 <= args.port_out <= 65535
            and args.port_in != args.port_out):
        parser.error("ports must be distinct and 1..65535; host fixed to loopback")
    baseline_path, previous = args.baseline_report, args.previous_report
    for tier in (list(TIERS) if args.ladder else [args.tier]):
        result = run_tier(args.engine.resolve(), args.profile, args.edit_mode, tier,
                          args.report_dir, args.port_in, args.port_out, baseline_path,
                          previous, args.e5_merged)
        path = args.report_dir / args.profile / args.edit_mode / tier / "report.json"
        print(f"{tier} {result['status']}: {result['first_failure']} ({path})", flush=True)
        print(summary_line(result), flush=True)
        if result["status"] != "passed":
            return 0 if result["status"] == "xfail" else 1
        if tier == "L0":
            baseline_path = path
        previous = path
    return 0


if __name__ == "__main__":
    sys.exit(main())
