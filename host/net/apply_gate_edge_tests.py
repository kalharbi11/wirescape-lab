# SPDX-License-Identifier: GPL-3.0-only
"""Q2-e (#842, A138): no OSC gate edge across an applyGraph that the sender did not send.

Device-free: the real sidecar on --null-audio, OSC on 127.0.0.1 only, a temporary
settings file. The OB-g7 sentinel gate route (OSC In row 2 -> OSC Out row 2) is held
high while the graph is edited. Every /io/edge datagram the OSC Out side emits is
recorded across the edit.

  (a) applyGraph of the identical graph: replaces only `osc.out` (ENGINE_PROTOCOL:
      OSC Out is always replaced). No level change may reach the receiver.
  (b) setData of the identical routes: the instance and its bus are kept (no-op kept edit).
      No level change may reach the receiver.
  (c) applyGraph that renames the gate row's address while high: the old address must
      still get its release (0) and the new address its current level (1). This guards
      the fix against suppressing a release the patch did produce.

After each edit the route must still follow the sender (fall, then rise).
"""
import json
import queue
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

BINARY = sys.argv[1]
HOST = "127.0.0.1"
# Strict expected failure until the fix lands (#842 step 1). Site: host/sidecar/session.cpp,
# applyGraph live commit, `osc_out_->retire()` releases the held gate (0) on the old
# sender and the new OutHost (engine/control/osc_out_host.cpp) then sends its first level (1).
EXPECTED_FAILURE = {"a_apply_replaces_osc_out"}


def osc_string(value):
    data = value.encode("ascii") + b"\0"
    return data + b"\0" * (-len(data) % 4)


def encode(address, value):
    return osc_string(address) + osc_string(",f") + struct.pack(">f", value)


def decode(packet):
    def read(pos):
        end = packet.find(b"\0", pos)
        return packet[pos:end].decode("ascii"), (end + 4) & ~3
    address, pos = read(0)
    tags, pos = read(pos)
    if tags != ",f":
        return address, None
    return address, struct.unpack_from(">f", packet, pos)[0]


def in_row(address, kind="cv"):
    return {"pattern": address, "argument": 0, "kind": kind,
            "input_min": 0, "input_max": 1, "output_min": 0, "output_max": 1,
            "smoothing_ms": 0, "timeout_ms": 0, "stale": "hold"}


def graph(port_in, port_out, edge_address="/io/edge"):
    """The OB-g7 osc-gates sentinel patch (bench/io/soak.py `patch`)."""
    return {"format": "wirescape.native.patch", "version": 2,
            "settings": {"sample_rate": 48000, "max_block_frames": 128,
                         "max_channels": 16, "seed": 305},
            "modules": [
                {"id": 1, "module": "osc.in", "version": 1,
                 "config": {"version": 1, "port": port_in, "lan": False,
                            "rows": [in_row("/io/seq"), in_row("/io/gate", "gate")]}},
                {"id": 2, "module": "osc.out", "version": 1,
                 "config": {"version": 1, "port": port_out, "rate_hz": 500,
                            "rows": [{"address": "/io/echo", "kind": "cv", "deadband": 0},
                                     {"address": edge_address, "kind": "gate", "deadband": 0}]}},
                {"id": 90, "module": "essentials.output", "version": 2}],
            "connections": [{"kind": "signal", "from": {"module": 1, "port": f"row{i}"},
                             "to": {"module": 2, "port": f"row{i}"}} for i in (1, 2)],
            "outputs": [{"module": 90, "port": "audio", "bus_channel": i} for i in (0, 1)]}


def free_udp_port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.bind((HOST, 0))
        return s.getsockname()[1]


class Engine:
    def __init__(self, settings):
        self.process = subprocess.Popen([BINARY, "--null-audio", "--settings", str(settings)],
                                        stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        stderr=subprocess.PIPE)
        self.messages = queue.Queue()
        self.serial = 0
        self.stderr_tail = bytearray()

        def read():
            for line in self.process.stdout:
                self.messages.put(json.loads(line))

        def drain():
            for chunk in iter(lambda: self.process.stderr.read1(4096), b""):
                self.stderr_tail.extend(chunk)
                del self.stderr_tail[:-16384]
        threading.Thread(target=read, daemon=True).start()
        self.drainer = threading.Thread(target=drain, daemon=True)
        self.drainer.start()
        hello = self.messages.get(timeout=10)
        assert hello["type"] == "hello", hello

    def stderr(self):
        return bytes(self.stderr_tail).decode(errors="replace")

    def call(self, method, **payload):
        self.serial += 1
        request_id = f"q2e{self.serial}"
        line = json.dumps(dict(v=0, id=request_id, type=method, **payload)).encode() + b"\n"
        self.process.stdin.write(line)
        self.process.stdin.flush()
        deadline = time.monotonic() + 10
        while time.monotonic() < deadline:
            try:
                message = self.messages.get(timeout=.5)
            except queue.Empty:
                continue
            if message.get("re") == request_id:
                assert message["ok"] is True, (method, message, self.stderr()[-2000:])
                return message
        raise AssertionError(f"{method}: no reply; stderr: {self.stderr()[-2000:]}")

    def close(self):
        self.process.stdin.close()
        assert self.process.wait(timeout=10) == 0, self.stderr()[-2000:]
        self.drainer.join(timeout=5)


class Receiver:
    """Every gate datagram the OSC Out side emits, in arrival order."""

    def __init__(self, sock):
        self.sock = sock
        self.log = []  # (monotonic, address, value)

    def pump(self, seconds):
        deadline = time.monotonic() + seconds
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                return
            self.sock.settimeout(min(remaining, .01))
            try:
                packet, peer = self.sock.recvfrom(2048)
            except (socket.timeout, BlockingIOError):
                continue
            assert peer[0] == HOST, peer
            address, value = decode(packet)
            if value is not None and address.startswith("/io/edge"):
                self.log.append((time.monotonic(), address, value))

    def level(self, address):
        for _, a, v in reversed(self.log):
            if a == address:
                return int(v >= .5)
        return None

    def wait_level(self, address, level, seconds=2.0):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            self.pump(.01)
            if self.level(address) == level:
                return True
        return False

    def since(self, t0):
        return [(a, int(v >= .5)) for t, a, v in self.log if t >= t0]


def changes(levels, start):
    """Level changes in a sequence of (address, level) for one address."""
    out, current = [], start
    for _, level in levels:
        if level != current:
            out.append(level)
            current = level
    return out


def hold_high(rx, tx, port_in):
    tx.sendto(encode("/io/gate", 1.0), (HOST, port_in))
    assert rx.wait_level("/io/edge", 1), f"held gate never echoed high: {rx.log[-8:]}"
    rx.pump(.2)  # settle: the sender only sends once per level


def follows_sender(rx, tx, port_in, address):
    for level in (0, 1, 0):
        tx.sendto(encode("/io/gate", float(level)), (HOST, port_in))
        assert rx.wait_level(address, level), \
            f"{address} did not follow the sender to {level} after the edit: {rx.log[-8:]}"


def run_case(name, edit, check):
    port_in, port_out = free_udp_port(), free_udp_port()
    with tempfile.TemporaryDirectory(prefix="wlab-q2e-") as temp, \
         socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as rx_sock, \
         socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as tx:
        rx_sock.bind((HOST, port_out))
        tx.bind((HOST, 0))
        rx = Receiver(rx_sock)
        engine = Engine(Path(temp) / "settings.json")
        try:
            engine.call("loadGraph", patch=graph(port_in, port_out))
            assert rx.wait_level("/io/edge", 0), f"{name}: initial level never reported: {rx.log}"
            hold_high(rx, tx, port_in)
            t0 = time.monotonic()
            reply = edit(engine, port_in, port_out)
            rx.pump(.4)
            emitted = rx.since(t0)
            print(json.dumps({"case": name, "reply": reply.get("result"), "emitted": emitted},
                             sort_keys=True))
            result = check(name, emitted, rx, tx, port_in)
            engine.close()
            return result
        except BaseException:
            engine.process.kill()
            raise


def case_a(engine, port_in, port_out):
    reply = engine.call("applyGraph", patch=graph(port_in, port_out))
    result = reply["result"]
    assert result["path"] == "live" and result["replaced"] == [2], result
    return reply


def case_b(engine, port_in, port_out):
    # The identical slot value: the two authored rows plus the legacy defaults the
    # document migration materialised for rows 3-8 (modules/osc_out/config.h).
    routes = {"rows": [{"address": "/io/echo", "kind": "cv", "deadband": 0, "enabled": True},
                       {"address": "/io/edge", "kind": "gate", "deadband": 0, "enabled": True}] +
                      [{"address": f"/ws/row/{n}", "kind": "cv", "deadband": .001, "enabled": True}
                       for n in range(3, 9)],
              "notes_address": "/ws/note", "notes_enabled": False}
    return engine.call("setData", moduleId=2, slot="routes", value=routes)


def case_c(engine, port_in, port_out):
    reply = engine.call("applyGraph", patch=graph(port_in, port_out, "/io/edge2"))
    assert reply["result"]["path"] == "live", reply
    return reply


def held_level_unchanged(name, emitted, rx, tx, port_in):
    """(a), (b): the held level must reach the receiver unchanged across the edit."""
    spurious = changes([e for e in emitted if e[0] == "/io/edge"], 1)
    follows_sender(rx, tx, port_in, "/io/edge")
    return f"{name}: gate level changes nobody sent: {spurious} (emitted {emitted})" if spurious else None


def renamed_route_released(name, emitted, rx, tx, port_in):
    """(c): a real route change still releases the old address and reports the new one."""
    old = [lvl for a, lvl in emitted if a == "/io/edge"]
    new = [lvl for a, lvl in emitted if a == "/io/edge2"]
    follows_sender(rx, tx, port_in, "/io/edge2")
    if old != [0]:
        return f"{name}: old address must get exactly one release (0): {emitted}"
    if not new or new[-1] != 1 or 0 in new:
        return f"{name}: new address must report the held level (1) only: {emitted}"
    return None


def main():
    cases = (("a_apply_replaces_osc_out", case_a, held_level_unchanged),
             ("b_setdata_kept", case_b, held_level_unchanged),
             ("c_apply_renames_gate", case_c, renamed_route_released))
    failures = [(name, f) for name, f in
                ((name, run_case(name, edit, check)) for name, edit, check in cases) if f]
    for name, failure in failures:
        print("XFAIL" if name in EXPECTED_FAILURE else "FAIL", failure)
    failed = {name for name, _ in failures}
    if failed != EXPECTED_FAILURE:
        for name in EXPECTED_FAILURE - failed:
            print("FAIL unexpected pass (strict expected failure):", name)
        sys.exit(1)
    print("Q2-e apply gate-edge tests passed" +
          (f" (strict expected failure: {sorted(EXPECTED_FAILURE)})" if EXPECTED_FAILURE else ""))


if __name__ == "__main__":
    main()
