# SPDX-License-Identifier: GPL-3.0-only
"""Process conformance: pipes, null sink and an explicitly fake device catalogue."""
import atexit
import json
import math
import os
import queue
import re
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

BINARY, EXAMPLES = sys.argv[1:3]


def strict_object(pairs):
    result = {}
    for key, value in pairs:
        assert key not in result, f'duplicate output key {key}'
        result[key] = value
    return result


class Engine:
    def __init__(self, settings, *extra):
        self.process = subprocess.Popen([BINARY, '--null-audio', '--settings', str(settings), *extra],
                                        stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        stderr=subprocess.PIPE)
        self.messages = queue.Queue()
        self.errors = []
        self.serial = 0
        self.last_gen = '0'
        self.pushes = []

        def read():
            # Record a bad line and keep draining: a dead reader would block the engine's
            # stdout and hide the real problem behind its write watchdog.
            for line in self.process.stdout:
                try:
                    assert len(line.rstrip(b'\n')) <= 2097152
                    assert line.endswith(b'\n')
                    self.messages.put(json.loads(line, object_pairs_hook=strict_object))
                except Exception as error:
                    self.errors.append(f'{type(error).__name__}: {error}; line: {line[:300]!r}')
        # Drain stderr continuously: an undrained pipe (about 4 KiB on Windows) blocks the
        # engine's diagnostics and with them the whole process.
        self.stderr_tail = bytearray()

        def drain():
            for chunk in iter(lambda: self.process.stderr.read1(4096), b''):
                self.stderr_tail.extend(chunk)
                del self.stderr_tail[:-8192]
        atexit.register(lambda: self.process.kill() if self.process.poll() is None else None)
        self.reader = threading.Thread(target=read, daemon=True)
        self.reader.start()
        self.drainer = threading.Thread(target=drain, daemon=True)
        self.drainer.start()
        try:
            self.hello = self.messages.get(timeout=10)
        except queue.Empty as error:
            exit_code = self.process.poll()
            if exit_code is None:
                raise AssertionError(f'engine is still running but emitted no hello within 10s; stderr: {self.stderr()}') from error
            stderr = self.stderr()
            raise AssertionError(f'engine exited {exit_code} without hello; stderr: {stderr}') from error
        assert self.hello['type'] == 'hello' and self.hello['protocol'] == 0
        self.session = self.hello['session']
        assert self.session and self.hello['v'] == 0
        assert self.hello['engine']['version'] == '1.0.0'  # release version (#593)
        assert 'setOsc' not in self.hello['capabilities']
        ids = {module['id'] for module in self.hello['catalogue']['modules']}
        assert {'essentials.output', 'essentials.vco', 'midi.in', 'midi.cc_to_cv'} <= ids
        for module in self.hello['catalogue']['modules']:
            assert {'id', 'name', 'category', 'ports', 'parameters'} <= module.keys()
            for port in module['ports']:
                assert {'id', 'name', 'direction', 'kind', 'hint', 'poly', 'stereo_pair'} <= port.keys()

    def stderr(self):
        self.drainer.join(timeout=1) if self.process.poll() is not None else None
        tail = bytes(self.stderr_tail).decode(errors='replace')[-4096:]
        return f'{tail}; reader errors: {self.errors[:3]}'

    def receive(self):
        try:
            message = self.messages.get(timeout=10)
        except queue.Empty as error:
            exit_code = self.process.poll()
            if exit_code is None:
                raise AssertionError(f'engine is still running but emitted no reply within 10s; stderr: {self.stderr()}') from error
            stderr = self.stderr()
            raise AssertionError(f'engine exited {exit_code} before reply; stderr: {stderr}') from error
        assert message['session'] == self.session and message['v'] == 0
        if message.get('type') != 'hello':
            assert isinstance(message['gen'], str) and message['gen'].isdigit()
        return message

    def reply(self, request_id):
        while True:
            message = self.receive()
            if 're' in message:
                assert 'type' not in message
                assert message['re'] == request_id, message
                self.last_gen = message['gen']
                return message
            assert 're' not in message
            self.pushes.append(message)

    def raw(self, data, request_id=None):
        self.process.stdin.write(data)
        self.process.stdin.flush()
        return self.reply(request_id)

    def call(self, method, expected=True, **payload):
        self.serial += 1
        request_id = f'r{self.serial}'
        command = dict(v=0, id=request_id, type=method, **payload)
        result = self.raw(json.dumps(command).encode() + b'\n', request_id)
        assert result['ok'] == expected, result
        if not expected:
            assert result['code'] and result['message']
        return result

    def close(self, unfinished=b''):
        self.process.stdin.write(unfinished)
        self.process.stdin.close()
        try:
            assert self.process.wait(timeout=10) == 0, self.stderr()
        finally:
            if self.process.poll() is None:
                self.process.kill()
            self.reader.join(timeout=5)
        assert not self.errors, self.errors



def telemetry_when(engine, gen, predicate, timeout=8.0):
    """Read a same-generation complete snapshot satisfying a render-backed condition."""
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        message = engine.pushes.pop(0) if engine.pushes else engine.receive()
        if message.get('type') == 'telemetry' and message['gen'] == gen:
            data = message['telemetry']
            assert all(isinstance(data[key], dict)
                       for key in ('effective', 'phase', 'envelope', 'eventActivity', 'effective_pitch'))
            if predicate(data):
                return data
    raise AssertionError(f'no matching telemetry at gen {gen}: {engine.stderr()}')


def learn_status_when(engine, predicate, timeout=4):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        message = engine.pushes.pop(0) if engine.pushes else engine.receive()
        if message.get('type') == 'status' and predicate(message['status']['midi']):
            return message['status']['midi']
    raise AssertionError('No matching MIDI Learn status')


def minimal():
    return dict(format='wirescape.native.patch', version=2,
                modules=[dict(id=7, module='essentials.output')], connections=[],
                ui=dict(labels={'7': 'Out'}, opaque={'unchanged': True}))


def edge(kind, source, output, dest, port, **extra):
    return dict(kind=kind, **{'from': dict(module=source, port=output),
                            'to': dict(module=dest, port=port)}, **extra)


# P1-f/g: a signal must terminate with stdin still open, using EOF teardown.
# The bench summary is emitted only after the null render sink has joined.
if os.name == 'posix':
    import signal

    def shutdown_preferences(directory, sig=None):
        settings = Path(directory) / 'settings.json'
        engine = Engine(settings, '--bench-summary')
        try:
            audio = engine.call('listAudioDevices')['result']['devices']
            engine.call('selectAudioDevice', deviceId=audio[0]['id'])
            midi = engine.call('listMidiDevices')['result']['devices']
            engine.call('setMidiEnabled', deviceId=midi[0]['id'], on=True)
            if sig is None:
                engine.close()
            else:
                engine.process.send_signal(sig)
                # Keep the writer open until the process exits: EOF must not
                # rescue a signal path that is blocked waiting for input.
                assert engine.process.wait(timeout=10) == 0, engine.stderr()
                engine.reader.join(timeout=5)
                assert not engine.reader.is_alive() and not engine.errors
            assert 'bench blocks=' in engine.stderr(), engine.stderr()
            assert not settings.with_suffix('.json.tmp').exists()
            saved = json.loads(settings.read_text())
            assert saved['audioDeviceId'] == audio[0]['id']
            assert any(d['enabled'] and d['name'] == midi[0]['name']
                       and d['system_name'] == midi[0]['system_name']
                       for d in saved['devices'])
            return saved
        finally:
            if engine.process.poll() is None:
                engine.process.kill()
                engine.process.wait(timeout=5)
            if not engine.process.stdin.closed:
                engine.process.stdin.close()

    with tempfile.TemporaryDirectory() as directory:
        baseline = shutdown_preferences(directory)
    for sig in (signal.SIGTERM, signal.SIGINT):
        with tempfile.TemporaryDirectory() as directory:
            assert shutdown_preferences(directory, sig) == baseline, sig
    with tempfile.TemporaryDirectory() as directory:
        result = subprocess.run([str(Path(BINARY).resolve()), '--null-audio',
                                 '--settings', 'relative.json'],
                                cwd=directory, stdin=subprocess.DEVNULL,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=10)
        # Existing bad-argument launch refusals return 1, not protocol replies.
        assert result.returncode == 1, result
        assert b'absolute' in result.stderr.lower() and b'--settings' in result.stderr, result
        assert not result.stdout and not (Path(directory) / 'relative.json').exists()


# OUT-N: the owner-edited audio.outputChannels survives a command that rewrites settings.
with tempfile.TemporaryDirectory() as keep_dir:
    keep_settings = Path(keep_dir) / 'settings.json'
    keep_settings.write_text(json.dumps({'audio': {'outputChannels': 4}}))
    keeper = Engine(keep_settings)
    try:
        keeper.call('setBufferFrames', frames=128)
    finally:
        keeper.close()
    saved = json.loads(keep_settings.read_text())
    assert saved['audio']['outputChannels'] == 4, saved
    assert saved['audio']['bufferFrames'] == 128, saved


# Capability outputChannels over the wire (null audio): accepted and persisted, no
# stream opened, gen unchanged; out-of-range is invalid; the next launch keeps it.
with tempfile.TemporaryDirectory() as ch_dir:
    ch_settings = Path(ch_dir) / 'settings.json'
    channels = Engine(ch_settings)
    try:
        assert 'outputChannels' in channels.hello['capabilities']
        gen = channels.call('panic')['gen']
        accepted = channels.call('setOutputChannels', channels=8)
        assert accepted['gen'] == gen and 'result' not in accepted, accepted
        for bad in (1, 17, '8', 8.5):
            assert channels.call('setOutputChannels', False, channels=bad)['code'] == 'invalid'
        assert json.loads(ch_settings.read_text())['audio']['outputChannels'] == 8
    finally:
        channels.close()
    again = Engine(ch_settings)
    try:
        assert 'outputChannels' not in again.hello['audio'], again.hello['audio']  # null audio opens nothing
        again.call('setBufferFrames', frames=128)
    finally:
        again.close()
    assert json.loads(ch_settings.read_text())['audio'] == {'outputChannels': 8, 'sampleRate': 48000,
                                                          'bufferFrames': 128}


# Capability outputGain over the wire (workshop): a live value, gen unchanged, persisted, reported in
# status.audio.outputGainDb only when not 0, restored by the next launch.
with tempfile.TemporaryDirectory() as gain_dir:
    gain_settings = Path(gain_dir) / 'settings.json'
    level = Engine(gain_settings)
    try:
        assert 'outputGain' in level.hello['capabilities']
        assert 'outputGainDb' not in level.hello['audio'], level.hello['audio']
        gen = level.call('panic')['gen']
        accepted = level.call('setOutputGain', db=-3)
        assert accepted['gen'] == gen and 'result' not in accepted, accepted
        for bad in (-40.5, 13, '0', None):
            assert level.call('setOutputGain', False, db=bad)['code'] == 'invalid'
        assert json.loads(gain_settings.read_text())['audio']['outputGainDb'] == -3
    finally:
        level.close()
    again = Engine(gain_settings)
    try:
        assert again.hello['audio']['outputGainDb'] == -3, again.hello['audio']
    finally:
        again.close()


# A44 / ER6: only saved-patch loading normalizes duplicate modulation.
with tempfile.TemporaryDirectory() as a44_dir:
    a44 = Engine(Path(a44_dir) / 'settings.json')
    try:
        patch = minimal()
        patch['modules'] += [dict(id=9, module='essentials.vco'),
                             dict(id=10, module='essentials.lfo')]
        signal = edge('signal', 9, 'audio', 7, 'audio')
        first = edge('modulation', 10, 'control', 9, 'frequency',
                     amount=0.7, opaque='first')
        second = {**first, 'amount': 0.6, 'opaque': 'second'}
        patch['connections'] = [first, signal, second]
        clean = {**patch, 'connections': [signal]}
        gen = a44.call('loadGraph', patch=clean)['gen']
        refused = a44.call('applyGraph', False, patch=patch)
        assert refused['code'] == 'duplicate' and refused['gen'] == gen
        connected = a44.call('connect', connection=first)['gen']
        refused = a44.call('connect', False, connection=second)
        assert refused['code'] == 'duplicate' and refused['gen'] == connected
        refused = a44.call('loadGraph', False,
                           patch={**clean, 'connections': [signal, signal]})
        assert refused['code'] == 'duplicate' and refused['gen'] == connected
        # The load result reports only the normalization warning.
        loaded = a44.call('loadGraph', patch=patch)
        assert loaded['gen'] != connected
        result = loaded['result']
        assert set(result) == {'warnings'}, result
        warnings = result['warnings']
        assert len(warnings) == 1, warnings
        assert all(token in warnings[0] for token in
                   ('10', 'control', '9', 'frequency')), warnings
    finally:
        a44.close()


with tempfile.TemporaryDirectory() as directory:
    settings = Path(directory) / 'settings.json'
    engine = Engine(settings, '--confirm-audio', '--confirm-midi', '--confirm-lan')  # null overrides audio/MIDI; no OSC routes
    assert 'midiLearn' in engine.hello['capabilities']
    assert 'learn' not in engine.hello['midi']
    assert engine.call('midiLearn', armed=True)['result'] == {'armed': True}
    assert learn_status_when(engine, lambda m: m.get('learn') == {'armed': True})['learn'] == {'armed': True}
    assert engine.call('midiLearn', False, armed='yes')['code'] == 'invalid'
    assert engine.call('midiLearn', armed=False)['result'] == {'armed': False}
    assert 'learn' not in learn_status_when(engine, lambda m: 'learn' not in m)
    assert engine.call('midiLearn', armed=True)['result'] == {'armed': True}
    assert engine.call('midiLearn', armed=True)['result'] == {'armed': True}  # rearm resets timeout/observation
    assert engine.call('midiLearn', armed=False)['result'] == {'armed': False}
    patch = minimal()
    original = json.dumps(patch)
    assert engine.call('loadGraph', patch=patch)['gen'] == '1'
    expected_commits = [('d5', '1')]
    assert json.dumps(patch) == original
    refused = engine.call('addModule', False, moduleId=8, moduleType='absent.vco')
    assert refused['code'] == 'unknown-module' and refused['gen'] == '1'
    assert engine.call('addModule', moduleId=9, moduleType='essentials.vco', params={'frequency': 220})['gen'] == '2'
    cable = edge('signal', 9, 'audio', 7, 'audio')
    assert engine.call('connect', connection=cable)['gen'] == '3'
    assert engine.call('connect', False, connection={**cable, 'opaque': 'ignored'})['code'] == 'duplicate'
    engine.call('disconnect', connection={**cable, 'amount': 0.9, 'opaque': 'ignored'})
    engine.call('connect', connection=cable)
    invalid = engine.call('connect', False, connection=edge('event', 9, 'audio', 7, 'audio'))
    assert invalid['code'] == 'kind-mismatch' and invalid['gen'] == '5'
    assert engine.call('setParam', moduleId=9, paramId='frequency', value=440)['gen'] == '5'
    assert engine.call('setParam', False, moduleId=9, paramId='absent', value=440)['code'] == 'not-found'
    engine.call('noteOn', note=60, velocity=0.8)
    engine.call('noteOff', note=60)
    assert engine.call('panic')['gen'] == '5'
    engine.call('addModule', moduleId=10, moduleType='essentials.lfo')
    modulation = edge('modulation', 10, 'control', 9, 'frequency', amount=0.2)
    mod_gen = engine.call('connect', connection=modulation)['gen']
    # E6 / ER6: amount is not part of a cable's identity. A second cable is
    # refused even if its amount differs, and an amount edit must not swap.
    duplicate = engine.call('connect', False, connection={**modulation, 'amount': -0.5})
    assert duplicate['code'] == 'duplicate' and duplicate['gen'] == mod_gen
    changed = engine.call('setModAmount', connection={**modulation, 'amount': 'ignored'}, amount=-0.5)
    assert changed['gen'] == mod_gen, 'E6 setModAmount must not advance graph generation'
    engine.call('addModule', moduleId=12, moduleType='midi.cc_to_cv')
    engine.call('ccMap.set', moduleId=12, row=0, mapping=dict(channel=0, controller=21, fourteen_bit=False, bipolar=False, smoothing_ms=10))
    assert engine.call('ccMap.set', False, moduleId=12, row=8, mapping={})['code'] == 'limit'
    assert engine.call('ccMap.set', False, moduleId=7, row=0, mapping={})['code'] == 'not-found'
    engine.call('removeModule', moduleId=10)
    assert engine.call('addModule', False, moduleId=10, moduleType='essentials.lfo')['code'] == 'duplicate'
    generation = engine.last_gen
    # Every refusal preserves the committed graph and generation.
    for changed in [dict(outputs=[]), dict(outputs=[dict(module=999, port='audio', bus_channel=0)]),
                    dict(modules=[dict(id=7, module='absent.module')]),
                    dict(modules=[dict(id=7, module='essentials.output'), dict(id=7, module='essentials.vco')]),
                    dict(modules=[dict(id=i+1, module='essentials.output') for i in range(65)])]:
        assert engine.call('loadGraph', False, patch={**minimal(), **changed})['gen'] == generation
    assert engine.call('setOsc', False, cfg={'enabled': True})['code'] == 'unavailable'
    audio = engine.call('listAudioDevices')['result']['devices']
    assert audio[0]['id'] == audio[0]['name'] == 'USB Stereo'
    engine.call('selectAudioDevice', deviceId=audio[0]['id'])
    midi = engine.call('listMidiDevices')['result']['devices']
    assert midi[0]['id'] == midi[0]['name'] + '|' + midi[0]['system_name']
    engine.call('setMidiEnabled', deviceId=midi[0]['id'], on=True)
    engine.call('setMidiEnabled', deviceId=midi[0]['id'], on=False)
    # Windows on→off→on regression: teardown must always return a terminal reply.
    engine.call('setMidiEnabled', deviceId=midi[0]['id'], on=True)
    engine.call('setMidiEnabled', deviceId=midi[0]['id'], on=False)
    assert engine.call('listMidiDevices')['result']['devices'][0]['enabled'] is False
    assert json.loads(settings.read_text())['audioDeviceId'] == 'USB Stereo'
    for data in [b'{"v":0,"id":"bad",BROKEN\n', b'{"v":0,"v":0,"id":"duplicate","type":"panic"}\n',
                 b'{"v":0,"id":"nested","type":"loadGraph","patch":{"a":1,"a":2}}\n',
                 b'[]\n', b'\xef\xbb\xbf{}\n', b'{"a":"\xff"}\n', b'{"a":NaN}\n',
                 b'{"a":' + b'['*65 + b'0' + b']'*65 + b'}\n']:
        result = engine.raw(data)
        assert result['code'] == 'invalid' and result['gen'] == generation
    result = engine.raw(b'x' * 2097153 + b'\n')
    assert result['code'] == 'limit'
    assert engine.call('panic')['gen'] == generation
    # 1000 parameter commands: ordering, bounded backpressure, process survives.
    pending = []
    for index in range(1000):
        request_id = f'rapid{index}'
        pending.append(request_id)
        engine.process.stdin.write(json.dumps(dict(v=0, id=request_id, type='setParam', moduleId=9,
                                                   paramId='frequency', value=220 + index % 100)).encode() + b'\n')
        if index % 50 == 49:
            engine.process.stdin.flush()
            for request_id in pending:
                response = engine.reply(request_id)
                assert response['gen'] == generation
                assert response['ok'] or response['code'] == 'busy'
            pending.clear()
    # A rejected graph still renders the original oscillator; only observed meters.
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        message = engine.receive()
        if message.get('type') == 'telemetry':
            telemetry = message['telemetry']
            assert all(isinstance(telemetry[key], dict)
                       for key in ['effective', 'phase', 'envelope', 'scope', 'eventActivity'])
            assert telemetry['phase'] == {} and telemetry['scope'] == {}
            if telemetry['meters'].get('7', [0])[0] > 0:
                break
    else:
        raise AssertionError('no measured null-sink output')
    # Owner v1: stereo patches route one Output per side; both meters must be observed.
    stereo = dict(format='wirescape.native.patch', version=2,
                  modules=[dict(id=1, module='essentials.vco', parameters=dict(frequency=220)),
                           dict(id=2, module='essentials.vco', parameters=dict(frequency=330)),
                           dict(id=8, module='essentials.output'), dict(id=9, module='essentials.output')],
                  connections=[edge('signal', 1, 'audio', 8, 'audio'), edge('signal', 2, 'audio', 9, 'audio')],
                  outputs=[dict(module=8, port='audio', bus_channel=0),
                           dict(module=9, port='audio', bus_channel=1)])
    engine.call('loadGraph', patch=stereo)
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        message = engine.receive()
        if message.get('type') == 'telemetry':
            meters = message['telemetry']['meters']
            if all(meters.get(key, [0, 0])[0] > 0 and meters[key][1] > 0 for key in ('8', '9')):
                break
    else:
        raise AssertionError('stereo Output meters not observed')
    for path in sorted(Path(EXAMPLES).glob('class_demo_*.json')):
        engine.call('loadGraph', patch=json.loads(path.read_text()))
        engine.call('noteOn', note=60, velocity=0.8)
    # Successful loadGraph resets the incremental ID namespace.
    loaded = engine.call('loadGraph', patch=minimal())
    expected_commits.append(('d5', loaded['gen']))
    engine.call('addModule', moduleId=10, moduleType='essentials.lfo')
    # Exercise the D7 sidecar seam with the fake MIDI worker running. No device opens.
    fake_midi = engine.call('listMidiDevices')['result']['devices'][0]
    engine.call('setMidiEnabled', deviceId=fake_midi['id'], on=True)
    old_session = engine.session
    live_edge = edge('event', 20, 'midi', 21, 'midi')
    for method, payload in [
        ('addModule', dict(moduleId=20, moduleType='midi.in')),
        ('addModule', dict(moduleId=21, moduleType='midi.to_cv')),
        ('connect', dict(connection=live_edge)),
        ('disconnect', dict(connection=live_edge)),
        ('connect', dict(connection=live_edge)),
        ('removeModule', dict(moduleId=20)),
        ('removeModule', dict(moduleId=21)),
    ]:
        prior = int(engine.last_gen)
        result = engine.call(method, **payload)
        assert int(result['gen']) == prior + 1
        expected_commits.append(('live', result['gen']))
        assert engine.session == old_session and engine.process.poll() is None
    # A refused live edit must not advance gen or tear down the running session.
    prior = engine.last_gen
    assert engine.call('addModule', False, moduleId=20, moduleType='midi.in')['gen'] == prior
    assert 'stop' not in engine.stderr().lower(), engine.stderr()
    engine.call('setMidiEnabled', deviceId=fake_midi['id'], on=False)
    engine.close(b'{"unfinished":')
    # After EOF the stderr drainer has joined: assert one path per accepted gen.
    # This fails if an incremental edit silently takes D5, or a refusal logs a commit.
    commits = [line for line in engine.stderr().splitlines() if line.startswith('commit path=')]
    for path, gen in expected_commits:
        assert [line for line in commits if line.endswith(f' gen={gen}')] == [
            f'commit path={path} gen={gen}'], engine.stderr()
    # A2: true rendered taps, complete snapshots, and first-burst cursor reset.
    observed = Engine(Path(directory) / 'telemetry.json')
    tap_patch = minimal()
    tap_patch['modules'] += [
        dict(id=9, module='essentials.vco', parameters=dict(frequency=440)),
        dict(id=10, module='essentials.lfo'),
        dict(id=12, module='host.keyboard'),
        dict(id=14, module='essentials.adsr'),
    ]
    mod = edge('modulation', 10, 'control', 9, 'frequency', amount=0.25)
    tap_patch['connections'] = [edge('signal', 9, 'audio', 7, 'audio'), mod,
                                edge('signal', 12, 'gate', 14, 'gate'),
                                edge('signal', 14, 'envelope', 9, 'fm')]
    first = observed.call('loadGraph', patch=tap_patch)['gen']
    telemetry_when(observed, first, lambda t:
                   'frequency' in t['effective'].get('9', {}) and
                   abs(t['effective']['9']['frequency'] - 440) > 0.01)
    # B-wire: real channel-0 LFO phase must advance in the bounded range.
    first_phase = telemetry_when(observed, first, lambda t:
        isinstance(t['phase'].get('10'), (int, float)) and
        0 <= t['phase']['10'] < 1)['phase']['10']
    telemetry_when(observed, first, lambda t:
        isinstance(t['phase'].get('10'), (int, float)) and
        0 <= t['phase']['10'] < 1 and
        abs(t['phase']['10'] - first_phase) > 0.005)
    observed.call('noteOn', note=60, velocity=0.8)
    telemetry_when(observed, first, lambda t: t['eventActivity'].get('12:notes') == 1)
    telemetry_when(observed, first, lambda t: t['envelope'].get('14', 0) > 0)
    telemetry_when(observed, first, lambda t:
                   0.05 <= t['eventActivity'].get('12:notes', 0) < 1)
    # Engine2 restarts counts at zero on replan; the next one-event burst may
    # equal the old count, so stale cursors would silently suppress the pulse.
    edited = observed.call('addModule', moduleId=13, moduleType='essentials.vco')['gen']
    observed.call('noteOn', note=61, velocity=0.8)
    telemetry_when(observed, edited, lambda t: t['eventActivity'].get('12:notes') == 1)
    # Full D5 graph replacement must reset the same cursors and pulse decay too.
    replaced = observed.call('loadGraph', patch=tap_patch)['gen']
    observed.call('noteOn', note=62, velocity=0.8)
    telemetry_when(observed, replaced, lambda t: t['eventActivity'].get('12:notes') == 1)
    telemetry_when(observed, replaced, lambda t: t['envelope'].get('14', 0) > 0)
    observed.call('noteOff', note=62)
    telemetry_when(observed, replaced, lambda t: t['envelope'].get('14', 1) <= 0.01)
    disconnected = observed.call('disconnect', connection=mod)['gen']
    telemetry_when(observed, disconnected, lambda t: t['effective'] == {})
    # Replacing the graph must remove phase immediately, even with reused IDs.
    no_lfo = observed.call('loadGraph', patch=minimal())['gen']
    telemetry_when(observed, no_lfo, lambda t: t['phase'] == {})
    # OSC-3 nominal pitch on the same render-backed map, including unpatched
    # oscillators and unpitched Plaits models (nominal ≠ audible fundamental).
    pitch_patch = minimal()
    pitch_patch['modules'] += [
        dict(id=9, module='essentials.vco', parameters=dict(frequency=440)),
        dict(id=8, module='ports.macro_oscillator', parameters=dict(coarse=9)),
    ]
    pitch_gen = observed.call('loadGraph', patch=pitch_patch)['gen']
    observed_pitch = telemetry_when(observed, pitch_gen, lambda t:
        '9' in t['effective_pitch'] and '8' in t['effective_pitch'])
    assert abs(observed_pitch['effective_pitch']['9'] - 69) < 0.02
    assert abs(observed_pitch['effective_pitch']['8'] - 69) < 0.02
    # Successful graph replacements must evict the previous instance values.
    blank_gen = observed.call('loadGraph', patch=minimal())['gen']
    telemetry_when(observed, blank_gen, lambda t: t['effective_pitch'] == {})
    # Same-generation Groove tuples and typed tracks are one uncabled render snapshot.
    assert 'telemetry.playhead' in observed.hello['capabilities']
    groove_patch = minimal()
    groove_patch['modules'].append(dict(id=1, module='sequencing.groove',
        config=dict(version=1, bpm=300, tracks=[dict(steps=[dict(kind='note', key=60, velocity=1)])])))
    groove_gen = observed.call('loadGraph', patch=groove_patch)['gen']
    stopped = telemetry_when(observed, groove_gen, lambda t: t['playhead'].get('1') == [-1, -1])
    assert stopped['groove']['1'][0] == dict(step=-1, loop=1, playing=False, fired=False)
    observed.call('setParam', moduleId=1, paramId='run', value=1)
    playing = telemetry_when(observed, groove_gen, lambda t: t['groove'].get('1', [{}])[0].get('playing'))
    for track, position in zip(playing['groove']['1'], playing['playhead']['1']):
        assert track['step'] == position and track['playing'] == (position >= 0)
        assert isinstance(track['loop'], int) and isinstance(track['fired'], bool)
    observed.call('setParam', moduleId=1, paramId='stop', value=1)
    telemetry_when(observed, groove_gen, lambda t: t['playhead'].get('1') == [-1, -1])
    # Reused node IDs after a replacement cannot retain the old Groove entry.
    cleared_gen = observed.call('loadGraph', patch=minimal())['gen']
    telemetry_when(observed, cleared_gen, lambda t: t['playhead'] == {} and t['groove'] == {})
    observed.close()
    restarted = Engine(settings)
    assert restarted.session != old_session
    assert restarted.call('loadGraph', patch=minimal())['gen'] == '1'
    restarted.close()
    # sidecar_bench_summary: opt-in stderr only, once after clean EOF teardown.
    bench = Engine(Path(directory) / 'bench.json', '--bench-summary')
    bench.call('loadGraph', patch=minimal())
    time.sleep(1.0)
    bench.close()
    bench.drainer.join(timeout=5)
    lines = [line for line in bytes(bench.stderr_tail).decode(errors='replace').splitlines()
             if line.startswith('bench ')]
    assert len(lines) == 1, lines
    match = re.fullmatch(
        r'bench blocks=(\d+) p50=(\d+) p99=(\d+) max=(\d+(?:\.\d+)?(?:e[+-]?\d+)?) overruns=(\d+) faults=(\d+) '
        r'overrun_render_count=(\d+) overrun_render_max_us=([0-9.e+-]+) '
        r'overrun_wake_count=(\d+) overrun_wake_max_us=([0-9.e+-]+)',
        lines[0])
    assert match, lines[0]
    blocks, p50, p99, maximum, overruns, faults = map(float, match.groups()[:6])
    assert blocks > 0 and 0 <= p50 <= p99 <= maximum and overruns >= 0 and faults == 0
    render_count, render_max_us, wake_count, wake_max_us = map(float, match.groups()[6:])
    assert 0 <= render_count <= overruns and 0 <= wake_count <= overruns
    assert 0 <= render_max_us < float('inf') and 0 <= wake_max_us < float('inf')
    # Long block periods cannot delay hello or EOF teardown. 8 kHz x 4096 frames is the
    # longest supported period (~512 ms); the engine refuses rates below 8 kHz.
    started = time.monotonic()
    slow = Engine(Path(directory) / 'slow.json', '--rate', '8000', '--block', '4096')
    assert time.monotonic() - started < 2.0, 'hello waited on block-paced work'
    slow.call('loadGraph', patch=minimal())
    closing = time.monotonic()
    slow.close()
    assert time.monotonic() - closing < 2.0, 'EOF teardown waited on block-paced work'
    # D5 phase sweep: real device-off 512 ms render periods and repeated replacements.
    # Deliberately vary the request phase; the unchanged gap budget must not reject
    # a replacement merely because the first faded callback is late in its period.
    phases = Engine(Path(directory) / 'd5-phases.json', '--rate', '8000', '--block', '4096')
    for generation, offset in enumerate((0, 0.061, 0.137, 0.229, 0.313, 0.407, 0.491, 0.077), start=1):
        if offset:
            time.sleep(offset)  # vary the request phase, not a retry on refusal
        result = phases.call('loadGraph', patch=minimal())
        assert result['gen'] == str(generation), result
    phases.close()
    for flags in [('--unknown',), ('--rate', '0'), ('--block', '4097'), ('--device',), ('--bench-summary',)]:
        result = subprocess.run([BINARY, *flags], input=b'', capture_output=True, timeout=10)
        assert result.returncode != 0 and not result.stdout
# OSC B: no physical devices and no LAN bind. An unconfirmed per-route
# lan:true still accepts the patch and listens only on 127.0.0.1.
with tempfile.TemporaryDirectory() as osc_dir:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as occupied:
        occupied.bind(('127.0.0.1', 0))
        port = occupied.getsockname()[1]
        osc_engine = Engine(Path(osc_dir) / 'settings.json')
        assert osc_engine.hello['capabilities'] == ['midiLearn', 'telemetry.playhead',
                                                    'telemetry.monitor', 'setSampleRate',
                                                    'setBufferFrames', 'osc', 'osc.out',
                                                    'applyGraph', 'configDeferred', 'audio.renderLiveness',
                                                    'controllerStream', 'controllerStream.controlPort',
                                                    'transport', 'telemetry.readouts', 'outputChannels', 'outputGain']
        osc_patch = minimal()
        osc_patch['modules'].append(dict(id=9, module='osc.in',
                                         config=dict(port=port, lan=True,
                                                     rows=[dict(pattern='/pico1/knob/1', kind='cv',
                                                                smoothing_ms=0)])))
        # SC2: the no-OSC status payload is unchanged, including its serialized keys.
        empty_osc = None
        deadline = time.monotonic() + 8
        while time.monotonic() < deadline:
            message = osc_engine.pushes.pop(0) if osc_engine.pushes else osc_engine.receive()
            if message.get('type') == 'status' and message.get('gen') == '0':
                empty_osc = json.dumps(message['status']['osc'], separators=(',', ':'))
                break
        assert empty_osc == '{"bind":"127.0.0.1","enabled":false,"lan":false,"out":[],"port":0,"routes":[]}', empty_osc
        gen = osc_engine.call('loadGraph', patch=osc_patch)['gen']

        def osc_route_when(predicate):
            until = time.monotonic() + 8
            while time.monotonic() < until:
                message = osc_engine.pushes.pop(0) if osc_engine.pushes else osc_engine.receive()
                if message.get('type') != 'status' or message.get('gen') != osc_engine.last_gen:
                    continue
                osc = message['status']['osc']
                assert {'enabled', 'bind', 'port', 'lan', 'routes'} <= osc.keys()
                assert osc['port'] == port and osc['bind'] == '127.0.0.1'
                assert osc['lan'] is False
                routes = osc['routes']
                if len(routes) == 1 and predicate(routes[0]):
                    assert osc['enabled'] == (routes[0]['state'] != 'port-busy')
                    assert (osc.get('last_error') == 'port-busy') == (
                        routes[0]['state'] == 'port-busy')
                    return routes[0]
            raise AssertionError('No matching OSC route status: ' + osc_engine.stderr())

        failure = osc_route_when(lambda route: route['state'] == 'port-busy')
        assert failure['port'] == port and failure['received'] == 0 and failure['dropped'] == 0
        assert failure['module'] == '9'
        assert failure['rows'] == [dict(received=0, ageMs=None)] * 8, failure
        invalid = json.loads(json.dumps(osc_patch))
        invalid['modules'][1]['config']['port'] = 65536
        assert osc_engine.call('loadGraph', False, patch=invalid)['gen'] == gen
        # A refusal must retain the same committed busy route and generation.
        assert osc_route_when(lambda route: route['state'] == 'port-busy')['module'] == '9'
        occupied.close()
        # Recommit must clean up the old listener and retry the same port.
        osc_engine.call('loadGraph', patch=minimal())
        osc_engine.call('loadGraph', patch=osc_patch)
        listening = osc_route_when(lambda route: route['state'] == 'lan-not-confirmed')
        assert listening['bind'] == '127.0.0.1' and listening['port'] == port
        packet = b'/pico1/knob/1\0'
        packet += b'\0' * ((-len(packet)) % 4)
        packet += b',f\0\0' + struct.pack('>f', 0.5)
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sender:
            sender.sendto(packet, ('127.0.0.1', port))
        matched = osc_route_when(lambda route: route['received'] > 0)
        assert matched['received'] >= 1
        assert len(matched['rows']) == 8 and matched['rows'][0]['received'] == 1, matched
        assert matched['rows'][1:] == [dict(received=0, ageMs=None)] * 7, matched
        assert isinstance(matched['rows'][0]['ageMs'], (int, float)) and matched['rows'][0]['ageMs'] >= 0, matched
        # Successful live edits must restart ingress against the newly committed
        # generation. The same listener remains localhost-only and usable.
        edited_gen = osc_engine.call('addModule', moduleId=11, moduleType='essentials.vco')['gen']
        assert edited_gen != gen
        restarted = osc_route_when(lambda route: route['state'] == 'lan-not-confirmed')
        assert restarted['port'] == port
        assert restarted['rows'] == [dict(received=0, ageMs=None)] * 8, restarted

        # Removing the source must retire the worker/port before graph disposal.
        removed_gen = osc_engine.call('removeModule', moduleId=9)['gen']
        assert removed_gen != edited_gen
        deadline = time.monotonic() + 8
        while time.monotonic() < deadline:
            message = osc_engine.pushes.pop(0) if osc_engine.pushes else osc_engine.receive()
            if message.get('type') == 'status' and message['gen'] == removed_gen:
                assert message['status']['osc'] == dict(
                    enabled=False, bind='127.0.0.1', port=0, lan=False, routes=[], out=[])
                assert json.dumps(message['status']['osc'], separators=(',', ':')) == empty_osc
                break
        else:
            raise AssertionError('OSC source removal did not clear status')
        # Repeated accepted reload/remove cycles must release the same port and
        # fence the prior worker generation. No non-loopback socket is opened.
        for cycle in range(4):
            reloaded_gen = osc_engine.call('loadGraph', patch=osc_patch)['gen']
            assert reloaded_gen != removed_gen
            assert osc_route_when(lambda route: route['state'] == 'lan-not-confirmed')['port'] == port
            removed_gen = osc_engine.call('loadGraph', patch=minimal())['gen']
            deadline = time.monotonic() + 8
            while time.monotonic() < deadline:
                message = osc_engine.pushes.pop(0) if osc_engine.pushes else osc_engine.receive()
                if message.get('type') == 'status' and message['gen'] == removed_gen:
                    assert message['status']['osc']['routes'] == []
                    break
            else:
                raise AssertionError('OSC reload churn left stale routes')
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as released:
            released.bind(('127.0.0.1', port))  # packet worker was joined/closed
        osc_engine.close()
        # The null-sink test mode additionally forces loopback even if the
        # launcher forwards --confirm-lan and the patch sets lan:true.
        confirmed = Engine(Path(osc_dir) / 'null-consent.json', '--confirm-lan')
        confirmed.call('loadGraph', patch=osc_patch)
        deadline = time.monotonic() + 8
        while time.monotonic() < deadline:
            message = confirmed.pushes.pop(0) if confirmed.pushes else confirmed.receive()
            if message.get('type') != 'status' or message['gen'] != confirmed.last_gen:
                continue
            osc = message['status']['osc']
            if len(osc['routes']) == 1 and osc['routes'][0]['state'] == 'lan-not-confirmed':
                assert osc['enabled'] is True and osc['lan'] is False
                assert osc['bind'] == '127.0.0.1'
                assert osc['routes'][0]['bind'] == '127.0.0.1'
                break
        else:
            raise AssertionError('Null sink did not enforce loopback-only OSC ingress')
        confirmed.close()
        # #612: a module with every row `enabled:false` ("Clear") binds no socket
        # and reports state "disabled" (not an error); one enabled row keeps it listening.
        rows_off = minimal()
        rows_off['modules'].append(dict(id=9, module='osc.in', config=dict(
            port=port, rows=[dict(pattern='/pico1/knob/%d' % (i + 1), enabled=False) for i in range(8)])))
        rows_off['modules'].append(dict(id=10, module='monitor'))
        rows_off['connections'] = [edge('event', 9, 'messages', 10, 'events')]
        # End-to-end CV check: an enabled OSC row controls a running VCA and
        # thus moves a real null-sink output meter, not only the route counter.
        rows_off['modules'] += [
            dict(id=11, module='essentials.vco', parameters=dict(frequency=220)),
            dict(id=12, module='essentials.vca', parameters=dict(gain=1)),
        ]
        rows_off['connections'] += [
            edge('signal', 11, 'audio', 12, 'audio'),
            edge('signal', 9, 'row2', 12, 'gain_cv'),
            edge('signal', 12, 'audio', 7, 'audio'),
        ]
        rows_off['outputs'] = [dict(module=7, port='audio', bus_channel=0)]
        cleared = Engine(Path(osc_dir) / 'cleared.json')
        assert 'telemetry.monitor' in cleared.hello['capabilities']
        cleared.call('loadGraph', patch=rows_off)

        def cleared_route(state):
            until = time.monotonic() + 8
            while time.monotonic() < until:
                message = cleared.pushes.pop(0) if cleared.pushes else cleared.receive()
                if message.get('type') != 'status' or message.get('gen') != cleared.last_gen:
                    continue
                osc = message['status']['osc']
                if len(osc['routes']) == 1 and osc['routes'][0]['state'] == state:
                    return osc
            raise AssertionError('No OSC route in state ' + state + ': ' + cleared.stderr())

        osc = cleared_route('disabled')
        assert osc['enabled'] is False and 'last_error' not in osc
        assert osc['routes'][0]['module'] == '9' and osc['routes'][0]['port'] == port
        idle = telemetry_when(cleared, cleared.last_gen, lambda t: '7' in t['meters'])
        assert idle['meters']['7'][0] == 0, 'all disabled OSC rows must hold VCA at zero'
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as free:
            free.bind(('127.0.0.1', port))  # a cleared module holds no listener
        rows_off['modules'][1]['config']['rows'][1]['enabled'] = True
        cleared.call('loadGraph', patch=rows_off)
        assert cleared_route('listening')['enabled'] is True

        def osc_float(address):
            data = address.encode() + b'\0'
            data += b'\0' * ((-len(data)) % 4)
            return data + b',f\0\0' + struct.pack('>f', 0.5)

        def received_at_least(count):
            until = time.monotonic() + 8
            while True:
                seen = cleared_route('listening')['routes'][0]['received']
                if seen >= count:
                    return seen
                assert time.monotonic() < until, 'Partially enabled OSC module stopped receiving'

        # Ingress filter: row1 (disabled) is dropped on the worker before any engine
        # event or Monitor capture; row2 (enabled) and unmatched addresses still pass.
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sender:
            sender.sendto(osc_float('/pico1/knob/1'), ('127.0.0.1', port))
            sender.sendto(osc_float('/pico1/knob/2'), ('127.0.0.1', port))
            assert received_at_least(1) == 1
            active = telemetry_when(cleared, cleared.last_gen,
                                    lambda t: t['meters'].get('7', [0])[0] > 0.05)
            assert active['meters']['7'][0] > 0.05, 'enabled OSC row must drive native VCA output'
            time.sleep(0.3)
            assert received_at_least(1) == 1, 'disabled-only OSC address reached the engine'
            sender.sendto(osc_float('/not/a/row'), ('127.0.0.1', port))
            assert received_at_least(2) == 2

            # Filter each bundle child independently: an allowed sibling must
            # never carry a disabled-only message through ingress capture.
            children = [osc_float('/pico1/knob/1'), osc_float('/pico1/knob/2'),
                        osc_float('/not/a/bundle-row'), osc_float('/pico1/knob/3')]
            bundle = b'#bundle\0' + struct.pack('>Q', 1)
            bundle += b''.join(struct.pack('>I', len(child)) + child for child in children)
            sender.sendto(bundle, ('127.0.0.1', port))
            assert received_at_least(4) == 4

        captured = telemetry_when(
            cleared, cleared.last_gen,
            lambda t: len(t.get('monitor', {}).get('10', [])) >= 4)
        entries = captured['monitor']['10']
        assert [entry['address'] for entry in entries] == [
            '/pico1/knob/2', '/not/a/row', '/pico1/knob/2', '/not/a/bundle-row'], entries
        assert all(entry['kind'] == 'osc' and entry['args'] == [0.5] for entry in entries)
        # The following status is after the telemetry wait and catches a
        # delayed leak without accepting a stale, earlier snapshot.
        assert received_at_least(4) == 4, 'disabled bundle child reached the engine'
        cleared.close()

        # A61 / #457: prove the wire exposes real nonzero listener budget
        # drops, once per physical listener and on each enabled shared route.
        # A bounded localhost bundle is a diagnostic, not a soak load change.
        split_patch = minimal()
        for node in (9, 10):
            split_patch['modules'].append(dict(id=node, module='osc.in', config=dict(
                port=port, rows=[dict(pattern='/a', enabled=True)] +
                [dict(pattern='/unused/%d' % i, enabled=False) for i in range(7)])))
        split = Engine(Path(osc_dir) / 'split-status.json')
        split.call('loadGraph', patch=split_patch)

        def split_routes():
            while True:
                message = split.pushes.pop(0) if split.pushes else split.receive()
                if message.get('type') == 'status' and message.get('gen') == split.last_gen:
                    return message['status']['osc']['routes']

        until = time.monotonic() + 8
        while True:
            routes = split_routes()
            if len(routes) == 2 and all(r['state'] == 'listening' for r in routes):
                break
            assert time.monotonic() < until, 'shared OSC listener did not start'
        child = osc_float('/a')
        budget_bundle = b'#bundle\0' + struct.pack('>Q', 1) + (
            struct.pack('>I', len(child)) + child) * 80
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sender:
            sender.sendto(budget_bundle, ('127.0.0.1', port))
        until = time.monotonic() + 8
        while True:
            routes = split_routes()
            if (len(routes) == 2 and all(r['received'] + r['dropped'] == 80
                                        for r in routes)):
                break
            assert time.monotonic() < until, ('incomplete OSC bundle', routes)
        assert {r['module'] for r in routes} == {'9', '10'}
        fields = ('budget_dropped', 'enqueue_dropped',
                  'listener_budget_dropped', 'listener_enqueue_dropped')
        for route in routes:
            assert all(k in route for k in fields), ('missing OSC drop split', route)
            assert all(type(route[k]) is int and route[k] >= 0 for k in fields), route
        # Atomics are observational; if the first completed legacy sample was
        # read between increments, allow the next status, not a new packet.
        until = time.monotonic() + 8
        while True:
            enqueue = sum(r['enqueue_dropped'] for r in routes)
            if all(r['budget_dropped'] == 16 and
                   r['listener_budget_dropped'] == 16 and
                   r['dropped'] == r['budget_dropped'] + r['enqueue_dropped'] and
                   r['listener_enqueue_dropped'] == enqueue and
                   r['received'] + r['enqueue_dropped'] == 64
                   for r in routes):
                break
            assert time.monotonic() < until, ('incorrect OSC drop split', routes)
            routes = split_routes()
        split.close()

        # #657: the same real OSC worker accepts future additive keys,
        # diagnoses only those keys once per successful graph load, and keeps
        # #612's known enabled:false behavior and strict authored version gate.
        tolerant = Engine(Path(osc_dir) / 'tolerant.json')
        future_patch = json.loads(json.dumps(rows_off))
        cfg = future_patch['modules'][1]['config']
        cfg['futureOption'] = dict(nested=1)
        cfg['rows'][1]['futureField'] = [1, 2]
        loaded_gen = tolerant.call('loadGraph', patch=future_patch)['gen']
        assert loaded_gen != '0'
        cfg.pop('futureOption')
        cfg['rows'][1].pop('futureField')
        cfg['version'] = 1
        accepted_gen = tolerant.call('loadGraph', patch=future_patch)['gen']
        assert accepted_gen != loaded_gen
        for unsupported_version in (0, 2, '1', 1.5, None):
            cfg['version'] = unsupported_version
            refusal = tolerant.call('loadGraph', expected=False, patch=future_patch)
            # The sidecar intentionally uses a generic public refusal; the native parser
            # asserts the specific version diagnostic in runtime_module_config_tests.
            assert refusal['code'] == 'refused' and refusal['message'] == 'Graph configuration or state refused', refusal
            assert refusal['gen'] == accepted_gen, 'refused OSC version committed a graph'
        tolerant.close()
        diagnostics = tolerant.stderr()
        assert diagnostics.count('OSC load ignored unknown config keys:') == 1, diagnostics
        assert 'osc.in#9.futureOption' in diagnostics, diagnostics
        assert 'osc.in#9.rows[1].futureField' in diagnostics, diagnostics
        assert 'osc.in#9.rows[1].enabled' not in diagnostics, diagnostics

# OSC C2: direct Monitor ingress capture, bounded chronological telemetry, and reset.
# The sidecar is always --null-audio; all packets stay on 127.0.0.1.
with tempfile.TemporaryDirectory() as monitor_dir:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as available:
        available.bind(('127.0.0.1', 0))
        monitor_port = available.getsockname()[1]

    def monitor_packet(address, values):
        name = (address if isinstance(address, bytes) else address.encode()) + b'\0'
        name += b'\0' * (-len(name) % 4)
        tags = b',' + b'f' * len(values) + b'\0'
        tags += b'\0' * (-len(tags) % 4)
        return name + tags + b''.join(struct.pack('>f', value) for value in values)

    monitor_engine = Engine(Path(monitor_dir) / 'monitor.json')
    assert 'telemetry.monitor' in monitor_engine.hello['capabilities']
    monitor_patch = minimal()
    monitor_patch['modules'] += [
        dict(id=31, module='osc.in',
             config=dict(port=monitor_port, lan=False,
                         rows=[dict(pattern='/observe/*', kind='cv', smoothing_ms=0)])),
        dict(id=32, module='monitor'),
        dict(id=33, module='host.keyboard'),
        dict(id=34, module='essentials.chord'),
        dict(id=35, module='monitor'),
    ]
    monitor_patch['connections'] = [
        edge('event', 31, 'messages', 32, 'events'),
        edge('event', 33, 'notes', 34, 'notes'),
        edge('event', 34, 'notes', 35, 'events'),
    ]
    monitor_gen = monitor_engine.call('loadGraph', patch=monitor_patch)['gen']
    telemetry_when(monitor_engine, monitor_gen,
                   lambda t: not t.get('monitor'))

    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sender:
        for index in range(40):
            sender.sendto(monitor_packet(f'/observe/{index:02d}', [index / 40.]),
                          ('127.0.0.1', monitor_port))
            time.sleep(0.02)
        # Invalid UTF-8, and a valid multibyte codepoint crossing byte 64.
        sender.sendto(monitor_packet(b'/\xff/x', [0.125]), ('127.0.0.1', monitor_port))
        sender.sendto(monitor_packet('/' + 'x' * 62 + 'é', [0.25]), ('127.0.0.1', monitor_port))
        sender.sendto(monitor_packet('/observe/long/' + 'x' * 75, [0.25]),
                      ('127.0.0.1', monitor_port))
        sender.sendto(monitor_packet('/observe/finite', [0.1, 0.2, 0.3, 0.4, 0.5]),
                      ('127.0.0.1', monitor_port))
        sender.sendto(monitor_packet('/observe/nonfinite', [float('nan'), 0.75]),
                      ('127.0.0.1', monitor_port))
    entries_snapshot = telemetry_when(
        monitor_engine, monitor_gen,
        lambda t: any(row.get('address') == '/observe/nonfinite'
                      for row in t.get('monitor', {}).get('32', [])))
    entries = entries_snapshot['monitor']['32']
    assert len(entries) == 32 and entries == sorted(entries, key=lambda entry: entry['t'])
    assert all(entry['kind'] == 'osc' and len(entry['args']) <= 4 for entry in entries)
    assert all(len(entry['address'].encode()) <= 64 for entry in entries)
    assert entries[-5]['address'] == '/?/x'
    assert entries[-4]['address'] == '/' + 'x' * 62 + '?'
    assert entries[-3]['address'] == ('/observe/long/' + 'x' * 75)[:64]
    assert entries[-2]['address'] == '/observe/finite' and len(entries[-2]['args']) == 4
    assert entries[-1]['address'] == '/observe/nonfinite' and entries[-1]['args'] == [0.75]
    assert '35' not in entries_snapshot['monitor'], 'indirect Monitor must not capture'

    # An event reaches the indirect keyboard -> chord -> Monitor route, but
    # ingress-only capture must still omit that Monitor.
    monitor_engine.call('noteOn', note=60, velocity=0.8)
    monitor_engine.call('noteOff', note=60)
    no_indirect = telemetry_when(
        monitor_engine, monitor_gen,
        lambda t: len(t.get('monitor', {}).get('32', [])) == 32)
    assert '35' not in no_indirect.get('monitor', {})

    # Commit resets the old ring and its per-node generation. No new packet is sent.
    new_gen = monitor_engine.call('loadGraph', patch=monitor_patch)['gen']
    assert new_gen != monitor_gen
    reset = telemetry_when(monitor_engine, new_gen, lambda t: not t.get('monitor'))
    assert 'monitor' not in reset or not reset['monitor']
    monitor_engine.close()

# OSC Out O2: localhost only, an OS-chosen receiver, real graph render and
# notes from the fake host keyboard. Never opens a physical audio/MIDI device.
with tempfile.TemporaryDirectory() as outgoing_dir:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as receiver:
        receiver.bind(('127.0.0.1', 0))
        receiver.settimeout(0.1)
        output_port = receiver.getsockname()[1]
        out_engine = Engine(Path(outgoing_dir) / 'out.json')
        assert 'osc.out' in out_engine.hello['capabilities']
        assert 'osc.out' in {m['id'] for m in out_engine.hello['catalogue']['modules']}
        outgoing_patch = minimal()
        outgoing_patch['modules'] += [
            dict(id=19, module='osc.out', config=dict(
                port=output_port, rate_hz=20,
                rows=[dict(address='/ws/row/1', kind='cv', deadband=0),
                      dict(address='/ws/row/2', kind='gate')] +
                     [dict(enabled=False) for _ in range(6)],
                notes=dict(address='/ws/note', enabled=True))),
            dict(id=20, module='essentials.lfo'),
            dict(id=21, module='host.keyboard'),
            # OSC Out reads FIRST (channel 0); use one voice so the second
            # keyboard attack cannot rotate to an unobserved voice lane.
            dict(id=22, module='essentials.notes_to_cv', parameters=dict(voices=1))
        ]
        outgoing_patch['connections'] += [
            edge('signal', 20, 'control', 19, 'row1'),
            edge('event', 21, 'notes', 19, 'notes'),
            edge('event', 21, 'notes', 22, 'notes'),
            edge('signal', 22, 'gate', 19, 'row2')
        ]
        outgoing_gen = out_engine.call('loadGraph', patch=outgoing_patch)['gen']

        def unpack_outgoing(packet):
            def field(at):
                end = packet.find(b'\0', at)
                assert end >= at, packet
                value = packet[at:end].decode('ascii')
                return value, (end + 4) & ~3
            address, at = field(0)
            tags, at = field(at)
            assert tags and tags[0] == ','
            values = []
            for tag in tags[1:]:
                assert tag in 'if' and at + 4 <= len(packet)
                values.append(struct.unpack('>i' if tag == 'i' else '>f', packet[at:at + 4])[0])
                at += 4
            assert at == len(packet)
            return address, tags, values

        # Gate-free CV should send its initial value and never exceed the
        # configured 20 Hz by more than one datagram per whole second.
        row_samples = []
        received_notes = []
        gate_samples = []
        started = time.monotonic()
        while time.monotonic() - started < 0.6:
            try:
                payload, source = receiver.recvfrom(1500)
            except socket.timeout:
                continue
            assert source[0] == '127.0.0.1'
            address, tags, values = unpack_outgoing(payload)
            if address == '/ws/row/1':
                assert tags == ',f' and len(values) == 1
                row_samples.append((time.monotonic(), values[0]))
            elif address == '/ws/row/2':
                assert tags == ',f' and values[0] in (0, 1)
                gate_samples.append(values[0])
            else:
                assert address == '/ws/note', address
                received_notes.append(values)
        assert 1 <= len(row_samples) <= 14, row_samples
        assert len({round(value, 4) for _, value in row_samples}) >= 2, row_samples
        assert not received_notes
        for left, right in zip(row_samples, row_samples[1:]):
            assert right[0] - left[0] >= 0.035, row_samples

        out_engine.call('noteOn', note=64, velocity=0.8)
        time.sleep(0.06)  # render several null-sink blocks with a high gate
        out_engine.call('noteOff', note=64)
        deadline = time.monotonic() + 2.0
        while (len(received_notes) < 2 or 1 not in gate_samples or gate_samples[-1] != 0) and time.monotonic() < deadline:
            try:
                payload, _ = receiver.recvfrom(1500)
            except socket.timeout:
                continue
            address, tags, values = unpack_outgoing(payload)
            if address == '/ws/note':
                assert tags == ',ifi'
                received_notes.append(values)
            elif address == '/ws/row/2':
                assert tags == ',f' and values[0] in (0, 1)
                gate_samples.append(values[0])
        assert len(received_notes) >= 2, received_notes
        assert [row[0] for row in received_notes[:2]] == [64, 64], received_notes
        assert received_notes[0][1] > 0 and received_notes[1][1] == 0, received_notes
        assert 1 in gate_samples and gate_samples.index(1) < len(gate_samples) - 1
        assert gate_samples[-1] == 0, gate_samples

        # Runtime status is bounded and never contains OSC packet contents.
        observed_out = None
        status_deadline = time.monotonic() + 3
        while time.monotonic() < status_deadline:
            message = out_engine.pushes.pop(0) if out_engine.pushes else out_engine.receive()
            if message.get('type') != 'status' or message['gen'] != outgoing_gen:
                continue
            routes = message['status']['osc']['out']
            if len(routes) == 1 and routes[0]['sent'] >= len(received_notes):
                observed_out = routes[0]
                break
        assert observed_out is not None
        assert (observed_out['module'] == '19' and observed_out['port'] == output_port
                and observed_out['state'] == 'sending' and observed_out['dropped'] >= 0)
        assert 'payload' not in observed_out and 'address' not in observed_out

        # OB-h2 r2.13: actually deliver a high gate, then retire the graph
        # without a noteOff. The old address must receive exactly one zero.
        # Do not infer a release from the graph ACK or disappearance in status.
        out_engine.call('noteOn', note=65, velocity=0.8)
        held = False
        until = time.monotonic() + 2.0
        while time.monotonic() < until and not held:
            try:
                payload, _ = receiver.recvfrom(1500)
            except socket.timeout:
                continue
            address, tags, values = unpack_outgoing(payload)
            if address == '/ws/row/2':
                assert tags == ',f' and values in ([0.0], [1.0])
                held = values == [1.0]
        assert held, 'OB-h2 held gate never reached the loopback receiver'
        # A91 refusal is not retirement: even with a held high, a malformed
        # destination must leave the old graph and its delivered gate intact.
        malformed = json.loads(json.dumps(outgoing_patch))
        malformed['modules'][1]['config'].update(version=2, host='127.0.0.256')
        refused = out_engine.call('loadGraph', expected=False, patch=malformed)
        assert refused['gen'] == outgoing_gen, refused
        until = time.monotonic() + 0.3
        while time.monotonic() < until:
            try:
                payload, _ = receiver.recvfrom(1500)
            except socket.timeout:
                continue
            address, tags, values = unpack_outgoing(payload)
            if address == '/ws/row/2':
                assert tags == ',f' and values == [1.0], ('refusal released held gate', values)
        clean_gen = out_engine.call('loadGraph', patch=minimal())['gen']
        assert clean_gen != outgoing_gen
        released = []
        # Successful swap retires and joins the old sender before replying.
        # Drain its already-enqueued datagrams; no other graph sends here.
        until = time.monotonic() + 2.0
        while time.monotonic() < until:
            try:
                payload, _ = receiver.recvfrom(1500)
            except socket.timeout:
                break
            address, tags, values = unpack_outgoing(payload)
            if address == '/ws/row/2':
                assert tags == ',f'
                released.extend(values)
        assert released == [0.0], ('OB-h2 retired gate must release exactly once', released)
        # No sender remains after replan, and EOF must join worker before exit.
        saw_clear = False
        until = time.monotonic() + 3
        while time.monotonic() < until:
            message = out_engine.pushes.pop(0) if out_engine.pushes else out_engine.receive()
            if (message.get('type') == 'status' and message['gen'] == clean_gen and
                    message['status']['osc']['out'] == []):
                saw_clear = True
                break
        assert saw_clear
        # A configured but entirely disabled OSC Out module must never start
        # the UDP sender. Drain old-generation datagrams before this assertion.
        while True:
            try:
                receiver.recvfrom(1500)
            except socket.timeout:
                break
        disabled_patch = json.loads(json.dumps(outgoing_patch))
        disabled_cfg = disabled_patch['modules'][1]['config']
        for row in disabled_cfg['rows']:
            row['enabled'] = False
        disabled_cfg['notes']['enabled'] = False
        disabled_gen = out_engine.call('loadGraph', patch=disabled_patch)['gen']
        saw_disabled = False
        until = time.monotonic() + 3
        while time.monotonic() < until:
            message = out_engine.pushes.pop(0) if out_engine.pushes else out_engine.receive()
            if message.get('type') != 'status' or message['gen'] != disabled_gen:
                continue
            routes = message['status']['osc']['out']
            if routes and routes[0]['state'] == 'disabled' and routes[0]['sent'] == 0:
                saw_disabled = True
                break
        assert saw_disabled
        try:
            payload, _ = receiver.recvfrom(1500)
            assert False, f'disabled OSC output unexpectedly sent: {payload[:64]!r}'
        except socket.timeout:
            pass

        # Unconnected UDP has no receiver-delivery guarantee. A free port with
        # no listener must not crash/block the engine; drops are not asserted.
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as free_port:
            free_port.bind(('127.0.0.1', 0))
            no_listener_port = free_port.getsockname()[1]
        no_listener_patch = json.loads(json.dumps(outgoing_patch))
        no_listener_patch['modules'][1]['config']['port'] = no_listener_port
        no_listener_gen = out_engine.call('loadGraph', patch=no_listener_patch)['gen']
        saw_no_listener = False
        until = time.monotonic() + 3
        while time.monotonic() < until:
            message = out_engine.pushes.pop(0) if out_engine.pushes else out_engine.receive()
            if message.get('type') != 'status' or message['gen'] != no_listener_gen:
                continue
            routes = message['status']['osc']['out']
            if len(routes) == 1 and routes[0]['port'] == no_listener_port:
                assert routes[0]['state'] in ('sending', 'error')
                saw_no_listener = True
                break
        assert saw_no_listener

        # Terminal EOF is distinct from a graph swap: leave a delivered gate
        # high, close stdin without noteOff, and observe the old destination
        # after the sender has joined. The destructor must not release twice.
        out_engine.call('loadGraph', patch=outgoing_patch)
        out_engine.call('noteOn', note=66, velocity=0.8)
        held = False
        until = time.monotonic() + 2.0
        while time.monotonic() < until and not held:
            try:
                payload, _ = receiver.recvfrom(1500)
            except socket.timeout:
                continue
            address, tags, values = unpack_outgoing(payload)
            if address == '/ws/row/2':
                assert tags == ',f' and values in ([0.0], [1.0])
                held = values == [1.0]
        assert held, 'OB-h2 terminal gate never reached the loopback receiver'
        out_engine.close()
        terminal = []
        until = time.monotonic() + 2.0
        while time.monotonic() < until:
            try:
                payload, _ = receiver.recvfrom(1500)
            except socket.timeout:
                break
            address, tags, values = unpack_outgoing(payload)
            if address == '/ws/row/2':
                assert tags == ',f'
                terminal.extend(values)
        assert terminal == [0.0], ('OB-h2 EOF must release exactly once', terminal)

# OB-h2 A91 permission: a nonloopback destination is refused without
# consent and under --null-audio even with consent. The TEST-NET host
# is only configured, never contacted. A localhost receiver detects a
# forbidden silent fallback. This does not open an audio/MIDI/LAN device.
with tempfile.TemporaryDirectory() as refused_dir:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as fallback:
        fallback.bind(('127.0.0.1', 0))
        fallback.settimeout(0.2)
        port = fallback.getsockname()[1]
        for flags, name in (((), 'unconfirmed'), (('--confirm-lan',), 'null-confirmed')):
            denied = Engine(Path(refused_dir) / (name + '.json'), *flags)
            try:
                patch = minimal()
                patch['modules'].append(dict(id=19, module='osc.out',
                    config=dict(version=2, host='192.0.2.17', port=port,
                                rows=[dict(address='/a91/refused', kind='cv')] +
                                     [dict(enabled=False) for _ in range(7)])))
                generation = denied.call('loadGraph', patch=patch)['gen']
                until = time.monotonic() + 3
                while time.monotonic() < until:
                    message = denied.pushes.pop(0) if denied.pushes else denied.receive()
                    if message.get('type') != 'status' or message['gen'] != generation:
                        continue
                    routes = message['status']['osc']['out']
                    if len(routes) == 1:
                        route = routes[0]
                        assert route['module'] == '19' and route['port'] == port, route
                        assert route['state'] == 'lan-refused' and route['sent'] == 0, route
                        break
                else:
                    raise AssertionError('A91 missing denied route status')
                try:
                    payload, _ = fallback.recvfrom(1500)
                    raise AssertionError(f'A91 silent localhost fallback: {payload!r}')
                except socket.timeout:
                    pass
            finally:
                denied.close()

# OB-h2 A91: two independent module destinations using only loopback sockets.
# The explicit v2 localhost config must load and deliver, while the legacy
# v1 route stays independent. A single shared destination cannot pass.
with tempfile.TemporaryDirectory() as destinations_dir:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as first, \
         socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as second:
        for receiver in (first, second):
            receiver.bind(('127.0.0.1', 0))
            receiver.settimeout(2.0)
        ports = [receiver.getsockname()[1] for receiver in (first, second)]
        assert ports[0] != ports[1]
        destinations = Engine(Path(destinations_dir) / 'settings.json')
        try:
            patch = minimal()
            for node, port, address, version in (
                    (19, ports[0], '/a91/first', 1),
                    (20, ports[1], '/a91/second', 2)):
                config = dict(version=version, port=port, rate_hz=100,
                              rows=[dict(address=address, kind='cv')] +
                                   [dict(enabled=False) for _ in range(7)])
                if version == 2:
                    config['host'] = '127.0.0.1'
                patch['modules'].append(dict(id=node, module='osc.out', config=config))
            generation = destinations.call('loadGraph', patch=patch)['gen']
            for receiver, expected in ((first, '/a91/first'), (second, '/a91/second')):
                packet, source = receiver.recvfrom(1500)
                assert source[0] == '127.0.0.1', source
                address, tags, values = unpack_outgoing(packet)
                assert address == expected and tags == ',f' and len(values) == 1, (address, tags, values)
            until = time.monotonic() + 3
            while time.monotonic() < until:
                message = destinations.pushes.pop(0) if destinations.pushes else destinations.receive()
                if message.get('type') != 'status' or message['gen'] != generation:
                    continue
                routes = message['status']['osc']['out']
                if len(routes) == 2 and all(route['sent'] >= 1 for route in routes):
                    assert {route['module']: route['port'] for route in routes} == {'19': ports[0], '20': ports[1]}
                    assert all(route['state'] == 'sending' for route in routes)
                    break
            else:
                raise AssertionError('A91 did not observe both independent sending routes')
        finally:
            destinations.close()


# P1-e2 A111: no launch flag means no control route; either LAN flag alone
# must leave the listener on localhost. Never request both flags in CI.
with tempfile.TemporaryDirectory() as consent_dir:
    def first_status(engine):
        while True:
            message = engine.pushes.pop(0) if engine.pushes else engine.receive()
            if message.get('type') == 'status':
                return message['status']['osc']
    no_control = Engine(Path(consent_dir) / 'off.json')
    try:
        assert 'controllerStream.controlPort' in no_control.hello['capabilities']
        status = first_status(no_control)
        assert status['routes'] == [] and not status['enabled'], status
    finally:
        no_control.close()
    for i, flag in enumerate(('--confirm-lan', '--control-osc-lan')):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as reserve:
            reserve.bind(('127.0.0.1', 0))
            consent_port = reserve.getsockname()[1]
        consent = Engine(Path(consent_dir) / f'consent-{i}.json',
                         '--control-osc-port', str(consent_port), flag)
        try:
            status = first_status(consent)
            route = next(r for r in status['routes'] if r['module'] == 'control')
            assert route['port'] == consent_port and route['bind'] == '127.0.0.1', route
            assert route['state'] in ('listening', 'lan-not-confirmed'), route
            assert status['bind'] == '127.0.0.1' and not status['lan'], status
        finally:
            consent.close()

# P1-e2 #672: out-of-range decimal values use the normal startup refusal.
for port_arg in ('1023', '65536', '99999999999999999999'):
    result = subprocess.run([str(Path(BINARY).resolve()), '--null-audio',
                             '--control-osc-port', port_arg],
                            stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, timeout=10)
    assert result.returncode == 1 and not result.stdout, result
    assert b'Control OSC port outside 1024..65535' in result.stderr, result


# P1-e2 #672, 0025 §3.5 row 6: patch-independent OSC control listener.
with tempfile.TemporaryDirectory() as control_dir:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as reserve:
        reserve.bind(('127.0.0.1', 0))
        control_port = reserve.getsockname()[1]
    control = Engine(Path(control_dir) / 'settings.json', '--control-osc-port', str(control_port))
    try:
        assert 'controllerStream.controlPort' in control.hello['capabilities'], control.hello['capabilities']
        def control_next(kind, predicate):
            deadline = time.monotonic() + 8
            while time.monotonic() < deadline:
                message = control.pushes.pop(0) if control.pushes else control.receive()
                if message.get('type') == kind and predicate(message):
                    return message
            raise AssertionError(f'P1-e2 missing {kind}: {control.stderr()}')

        def control_route(message):
            routes = message['status']['osc']['routes']
            return next((r for r in routes if r['module'] == 'control'), None)

        initial = control_next('status', lambda m: control_route(m) is not None and
                               control_route(m)['state'] == 'listening')
        route = control_route(initial)
        assert initial['gen'] == '0', initial
        assert route['port'] == control_port and route['bind'] == '127.0.0.1', route
        assert route['received'] == 0 and route['dropped'] == 0, route
        assert 'rows' not in route, route  # SC2: launch-only control route is excluded.
        assert control.call('controllerStream', kinds=['osc'], oscUnmatched=False)['gen'] == '0'
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sender:
            def send_control(address):
                encoded = address.encode() + b'\0'
                encoded += b'\0' * ((-len(encoded)) % 4)
                sender.sendto(encoded + b',f\0\0' + struct.pack('>f', 0.5),
                              ('127.0.0.1', control_port))

            def witness(address, gen):
                send_control(address)
                push = control_next('controller', lambda m: any(
                    e.get('address') == address for e in m['events']))
                assert push['gen'] == gen, push
                events = [e for e in push['events'] if e.get('address') == address]
                assert len(events) == 1, events
                event = events[0]
                assert event['kind'] == 'osc' and event['port'] == control_port, event
                assert event['matched'] is False and event['args'] == [0.5], event

            witness('/control/before', '0')
            counted = control_next('status', lambda m: control_route(m) is not None and
                                   control_route(m)['received'] >= 1)
            assert control_route(counted)['dropped'] == 0, counted
            # The launch-only listener must survive replacing the patch.
            gen = control.call('loadGraph', patch=minimal())['gen']
            control_next('status', lambda m: m['gen'] == gen and control_route(m) is not None
                         and control_route(m)['state'] == 'listening')
            witness('/control/after', gen)
            shared = minimal()
            shared['modules'].append(dict(id=9, module='osc.in', config=dict(
                port=control_port, rows=[dict(pattern='/control/matched', enabled=True),
                                        dict(pattern='/control/disabled', enabled=False),
                                        dict(pattern='/control/matched', enabled=True),
                                        dict(pattern='/control/matched', enabled=False)])))
            gen = control.call('loadGraph', patch=shared)['gen']
            control_next('status', lambda m: m['gen'] == gen and control_route(m) is not None
                         and control_route(m)['state'] == 'listening' and any(
                             r['module'] == '9' and r['state'] == 'listening'
                             for r in m['status']['osc']['routes']))
            witness('/control/disabled', gen)
            witness('/control/unmatched', gen)
            send_control('/control/matched')
            push = control_next('controller', lambda m: any(
                e.get('address') == '/control/matched' for e in m['events']))
            events = [e for e in push['events'] if e.get('address') == '/control/matched']
            assert len(events) == 1 and events[0]['matched'] is True, push
            def graph_activity(message):
                return next((r['rows'] for r in message['status']['osc']['routes'] if r['module'] == '9'), [])

            def counts(expected):
                status = control_next('status', lambda m: m['gen'] == gen and graph_activity(m)
                                      and graph_activity(m)[0]['received'] >= expected)
                rows = graph_activity(status)
                assert len(rows) == 8 and [r['received'] for r in rows] == [expected, 0, expected, 0, 0, 0, 0, 0], rows
                assert rows[0]['ageMs'] >= 0 and rows[2]['ageMs'] >= 0, rows
                assert all(r['ageMs'] is None for i, r in enumerate(rows) if i not in (0, 2)), rows
                assert 'rows' not in control_route(status), status
                return rows

            counts(1)
            # Same address is a cache hit. A missing argument still counts, and
            # disabling the controller subscriber cannot disable graph telemetry.
            assert control.call('controllerStream', kinds=[])['gen'] == gen
            encoded = b'/control/matched\0'
            encoded += b'\0' * ((-len(encoded)) % 4)
            sender.sendto(encoded + b',\0\0\0', ('127.0.0.1', control_port))
            counts(2)
            # A valid string argument is not a numeric CV argument; it still matches.
            sender.sendto(encoded + b',s\0\0' + b'bad\0', ('127.0.0.1', control_port))
            counts(3)
            # An accepted graph commit resets all rows, not the launch control route.
            gen = control.call('loadGraph', patch=shared)['gen']
            reset = control_next('status', lambda m: m['gen'] == gen and graph_activity(m))
            assert graph_activity(reset) == [dict(received=0, ageMs=None)] * 8, reset
            assert 'rows' not in control_route(reset), reset
    finally:
        control.close()

# P1-e #672: test the new opt-in stream on the real sidecar, devices off.
with tempfile.TemporaryDirectory() as stream_dir:
    stream = Engine(Path(stream_dir) / 'settings.json', '--scripted-midi')
    try:
        def next_push(kind, predicate=lambda message: True):
            deadline = time.monotonic() + 8
            while time.monotonic() < deadline:
                message = stream.pushes.pop(0) if stream.pushes else stream.receive()
                if message.get('type') == kind and predicate(message):
                    return message
            raise AssertionError(f'P1-e missing {kind}: {stream.stderr()}')

        assert 'controllerStream' in stream.hello['capabilities'], 'P1-e capability missing'
        # Observe several complete status intervals with the scripted backend active.
        for _ in range(3):
            while True:
                message = stream.pushes.pop(0) if stream.pushes else stream.receive()
                assert message.get('type') != 'controller', message
                if message.get('type') == 'status':
                    assert 'controller' not in message['status']
                    break
        for kinds in (['unknown'], ['cc', 'cc']):
            refusal = stream.call('controllerStream', False, kinds=kinds)
            assert refusal['code'] == 'invalid', refusal
            assert refusal['gen'] == '0', refusal
        enabled = stream.call('controllerStream', kinds=['note', 'pc', 'cc'])
        assert enabled['gen'] == '0', enabled
        assert enabled['result'] == dict(kinds=['cc', 'note', 'pc'], oscUnmatched=False), enabled
        sequence = next_push('controller', lambda m: m['gen'] == '0' and any(
            e['kind'] == 'pc' and e['channel'] == 16 and e['program'] == 19 for e in m['events']))
        seq = [e for e in sequence['events'] if e['channel'] == 16]
        assert [(e['kind'], e.get('controller', e.get('program', e.get('note'))))
                for e in seq] == [('cc', 4), ('pc', 17), ('cc', 3), ('pc', 18),
                                  ('cc', 5), ('noteOff', 36), ('pc', 19)], seq
        assert [e['value'] for e in seq if e['kind'] == 'cc'] == [20, 99, 30], seq
        assert seq[-2]['velocity'] == 0, seq
        gen = stream.call('loadGraph', patch=minimal())['gen']
        event_push = next_push('controller', lambda m: m['gen'] == gen and any(
            e['kind'] == 'noteOn' for e in m['events']))
        endpoint = next(d for d in stream.hello['midi']['devices']
                        if d['system_name'] == 'scripted:midi-m8:0')
        times = [e['t'] for e in event_push['events']]
        assert all(type(t) is int and t >= 0 for t in times), event_push
        assert times == sorted(times), event_push
        for event in event_push['events']:
            assert event['deviceId'] == endpoint['id'], event
            assert 1 <= event['channel'] <= 16, event
        status = next_push('status', lambda m: m['gen'] == gen and
                           m['status'].get('controller', {}).get('events', 0) > 0)
        assert status['status']['controller']['kinds'] == ['cc', 'note', 'pc'], status
        assert status['status']['controller']['dropped'] == dict(fifo=0, latest=0, oversize=0), status
        disabled = stream.call('controllerStream', kinds=[])
        assert disabled['gen'] == gen and disabled['result']['kinds'] == [], disabled
        # An already-written push may precede the first off-status; after that
        # barrier the stream must remain silent.
        next_push('status', lambda m: 'controller' not in m['status'])
        for _ in range(3):
            while True:
                message = stream.pushes.pop(0) if stream.pushes else stream.receive()
                assert message.get('type') != 'controller', message
                if message.get('type') == 'status':
                    assert 'controller' not in message['status']
                    break
    finally:
        stream.close()

# P1-e #672: only the production loopback socket feeds OSC capture.
with tempfile.TemporaryDirectory() as osc_stream_dir:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as reserve:
        reserve.bind(('127.0.0.1', 0))
        port = reserve.getsockname()[1]
    osc_stream = Engine(Path(osc_stream_dir) / 'settings.json')
    try:
        def osc_next(kind, predicate):
            deadline = time.monotonic() + 8
            while time.monotonic() < deadline:
                message = osc_stream.pushes.pop(0) if osc_stream.pushes else osc_stream.receive()
                if message.get('type') == kind and predicate(message):
                    return message
            raise AssertionError(f'P1-e missing OSC {kind}: {osc_stream.stderr()}')

        def padded(text):
            data = text.encode() + b'\0'
            return data + b'\0' * ((-len(data)) % 4)

        def osc_packet(address, tags=',f', payload=struct.pack('>f', 0.5)):
            return padded(address) + padded(tags) + payload

        def bundle(*packets):
            return b'#bundle\0' + struct.pack('>Q', 1) + b''.join(
                struct.pack('>I', len(packet)) + packet for packet in packets)

        patch = minimal()
        patch['modules'].append(dict(id=9, module='osc.in', config=dict(
            port=port, rows=[dict(pattern='/stream/on', enabled=True),
                             dict(pattern='/stream/off', enabled=False)])))
        gen = osc_stream.call('loadGraph', patch=patch)['gen']
        osc_next('status', lambda m: m['gen'] == gen and any(
            route['port'] == port and route['state'] == 'listening'
            for route in m['status']['osc']['routes']))
        assert osc_stream.call('controllerStream', kinds=['osc'])['gen'] == gen

        def collect_until(address):
            events = []
            deadline = time.monotonic() + 8
            while time.monotonic() < deadline:
                message = osc_stream.pushes.pop(0) if osc_stream.pushes else osc_stream.receive()
                if message.get('type') == 'controller':
                    assert message['gen'] == gen, message
                    events.extend(message['events'])
                    if any(event['address'] == address for event in events):
                        return events
            raise AssertionError(f'P1-e missing OSC sentinel {address}: {osc_stream.stderr()}')

        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sender:
            # The allowed final child is a positive ingress barrier; the
            # disabled-only and unmatched children must not be reported.
            sender.sendto(bundle(osc_packet('/stream/off'), osc_packet('/stream/unmatched'),
                                 osc_packet('/stream/on')), ('127.0.0.1', port))
            events = collect_until('/stream/on')
            assert [event['address'] for event in events] == ['/stream/on'], events
            assert events[0]['matched'] is True and events[0]['args'] == [0.5], events
            assert events[0]['port'] == port and type(events[0]['t']) is int, events
            changed = osc_stream.call('controllerStream', kinds=['osc'], oscUnmatched=True)
            assert changed['gen'] == gen and changed['result']['oscUnmatched'] is True, changed
            # OSC types d/h are numeric; string and a fifth numeric arg are
            # skipped with more=true, not silently treated as zero.
            mixed = osc_packet('/stream/mixed', ',idhTsf',
                               struct.pack('>idq', -2, 0.25, 42) + padded('skip') +
                               struct.pack('>f', 0.75))
            oversized = osc_packet('/' + 'a' * 128)
            sender.sendto(bundle(osc_packet('/stream/off'), oversized, mixed,
                                 osc_packet('/stream/barrier', ',F', b'')), ('127.0.0.1', port))
            events = collect_until('/stream/barrier')
            assert [event['address'] for event in events] == ['/stream/mixed', '/stream/barrier'], events
            assert all(event['matched'] is False for event in events), events
            assert events[0]['args'] == [-2, 0.25, 42, 1] and events[0]['more'] is True, events
            assert events[1]['args'] == [0], events
            status = osc_next('status', lambda m: m['status'].get('controller', {}).get(
                'dropped', {}).get('oversize', 0) >= 1)
            assert status['status']['controller']['dropped'] == dict(fifo=0, latest=0, oversize=1), status

            # The worker has a per-listener 64 decoded-message budget, not
            # merely a datagram budget. One 65-child bundle must not evade it.
            # Use distinct keys and a post-status sentinel to distinguish
            # missing ingress from legitimate latest-wins coalescing.
            def route_status(message):
                return next(r for r in message['status']['osc']['routes']
                            if r['port'] == port)

            budget_before = route_status(status)['listener_budget_dropped']
            burst = bundle(*(osc_packet('/b/%02d' % i) for i in range(65)))
            assert len(burst) <= 2048
            sender.sendto(burst, ('127.0.0.1', port))
            observed = []
            deadline = time.monotonic() + 8
            while True:
                assert time.monotonic() < deadline, 'OSC worker did not report bundle budget'
                message = osc_stream.pushes.pop(0) if osc_stream.pushes else osc_stream.receive()
                if message.get('type') == 'controller':
                    observed.extend(event['address'] for event in message['events'])
                elif message.get('type') == 'status':
                    if route_status(message)['listener_budget_dropped'] > budget_before:
                        assert route_status(message)['listener_budget_dropped'] == budget_before + 1
                        break
            sender.sendto(osc_packet('/stream/budget-done'), ('127.0.0.1', port))
            observed.extend(event['address'] for event in collect_until('/stream/budget-done'))
            assert observed == ['/b/%02d' % i for i in range(64)] + ['/stream/budget-done'], observed

            # Compare cadence on this same graph, with and without 800 ingress
            # events/s. Use 8 children per 10 ms bundle to avoid timer-dependent
            # 1.25 ms sleeps on Windows. Observe pipe arrivals in real time.
            def cadence(load):
                osc_stream.pushes.clear()
                while True:
                    try:
                        osc_stream.messages.get_nowait()
                    except queue.Empty:
                        break
                stamps = {'status': [], 'telemetry': []}
                packet = bundle(*(osc_packet('/stream/load/%d' % i) for i in range(8)))
                # CPython 3.12 on Windows uses GetTickCount64 for monotonic(),
                # whose tick can exceed a 10 ms send interval. perf_counter()
                # uses QueryPerformanceCounter; measure both scheduling and
                # push cadence on this same high-resolution monotonic clock.
                clock = time.perf_counter
                start = clock()
                end = start + 2.0
                sent = 0
                last_send = None
                while True:
                    now = clock()
                    if now >= end:
                        break
                    if load:
                        # Absolute schedule: 200 bundles of eight at 10 ms
                        # intervals, all within the original 2 s window.
                        while sent < 1600 and start + sent / 800 <= now < end:
                            sender.sendto(packet, ('127.0.0.1', port))
                            sent += 8
                            last_send = now - start
                            now = clock()
                    try:
                        msg = osc_stream.messages.get_nowait()
                    except queue.Empty:
                        # Leave the final 1 ms before a due send to the
                        # high-resolution clock rather than an OS wait.
                        # No sleeping past the next scheduled send or end.
                        wake = min(end, start + sent / 800) if load and sent < 1600 else end
                        delay = min(0.0005, wake - clock() - 0.001)
                        if delay > 0:
                            time.sleep(delay)
                        continue
                    if msg.get('type') in stamps:
                        stamps[msg['type']].append(clock())
                if load:
                    diagnostic = (f'sent={sent}/1600 last_send={last_send} '
                                  f'elapsed={clock() - start:.6f} '
                                  f'perf_counter={time.get_clock_info("perf_counter")} '
                                  f'monotonic={time.get_clock_info("monotonic")}')
                    print(f'P1-e cadence driver: {diagnostic}', flush=True)
                    assert sent == 1600, diagnostic
                return stamps

            idle = cadence(False)
            before_load = osc_next('status', lambda m: m['gen'] == gen)
            before_route = route_status(before_load)
            before_attempted = before_route['received'] + before_route['enqueue_dropped']
            before_emitted = before_load['status']['controller']['events']
            busy = cadence(True)
            after_load = osc_next('status', lambda m: m['gen'] == gen and
                                  route_status(m)['received'] + route_status(m)['enqueue_dropped']
                                  >= before_attempted + 1600)
            after_route = route_status(after_load)
            assert after_route['listener_budget_dropped'] == before_route['listener_budget_dropped']
            assert after_load['status']['controller']['events'] > before_emitted
            assert after_load['status']['controller']['dropped'] == before_load['status']['controller']['dropped']
            for stamps in (idle, busy):
                assert len(stamps['status']) >= 18, stamps
                assert max(b - a for a, b in zip(stamps['status'], stamps['status'][1:])) < 0.150, stamps
                assert len(stamps['telemetry']) >= 50, stamps
            # One telemetry interval at each measurement boundary, not a
            # widened status deadline or an altered event rate.
            assert abs(len(idle['telemetry']) - len(busy['telemetry'])) <= 2, (idle, busy)

    finally:
        osc_stream.close()

# OB-g3 / #317: real sidecar and graph-delivery witness during a live MIDI
# endpoint toggle. The opt-in scripted backend has one virtual identity; this
# covers re-enabling it without restarting the running null-audio engine, NOT
# discovery/open of a second physical MIDI device. Never infer delivery from ACK
# or received counters alone: Monitor sees MIDI delivered to midi.in.
with tempfile.TemporaryDirectory() as midi_dir:
    running = Engine(Path(midi_dir) / 'settings.json', '--scripted-midi')
    try:
        scripted = [d for d in running.hello['midi']['devices']
                    if d['system_name'] == 'scripted:midi-m8:0']
        assert len(scripted) == 1, scripted
        device = scripted[0]
        assert device['enabled'] is True, device
        patch = minimal()
        patch['modules'] += [
            dict(id=20, module='midi.in',
                 config=dict(endpoint=device['name'], system_name=device['system_name'])),
            dict(id=21, module='monitor'),
        ]
        patch['connections'] = [edge('event', 20, 'midi', 21, 'events')]
        gen = running.call('loadGraph', patch=patch)['gen']

        def notes(snapshot):
            return [e for e in snapshot.get('monitor', {}).get('21', [])
                    if e.get('kind') == 'midi' and e.get('args', [0])[0] == 9]

        initial = telemetry_when(running, gen, lambda t: bool(notes(t)))
        last_on = max(e['t'] for e in notes(initial))

        # A second advertised scripted input cannot open while the first
        # source is delivering. The production sidecar must refuse this
        # control-thread request (not ACK success and leave a dead endpoint).
        busy = [d for d in running.hello['midi']['devices']
                if d['system_name'] == 'scripted:midi-m8:busy']
        assert len(busy) == 1 and busy[0]['enabled'] is False, busy
        refused = running.call(
            'setMidiEnabled', False, deviceId=busy[0]['id'], on=True)
        assert refused['code'] == 'unavailable', refused
        assert refused['gen'] == gen, refused
        assert running.process.poll() is None, running.stderr()

        # The audio session is already running. A disable is followed by a
        # same-session re-enable, without reloading the graph or restarting.
        off = running.call('setMidiEnabled', deviceId=device['id'], on=False)
        assert off['gen'] == gen, off
        off_status = learn_status_when(
            running, lambda m: any(d['id'] == device['id'] and not d['enabled']
                                   for d in m['devices']))
        assert not next(d for d in off_status['devices']
                        if d['id'] == device['id'])['enabled']
        on = running.call('setMidiEnabled', deviceId=device['id'], on=True)
        assert on['gen'] == gen, on
        # A successful reply means nothing unless this same graph receives
        # a fresh Note On from the re-opened production Host/Service callback.
        delivered = telemetry_when(
            running, gen,
            lambda t: any(e['t'] > last_on and e['args'][0] == 9
                          for e in notes(t)), timeout=8.0)
        assert any(e['t'] > last_on for e in notes(delivered))
        seen = learn_status_when(
            running, lambda m: any(d['id'] == device['id'] and d['enabled']
                                   for d in m['devices']))
        assert next(d for d in seen['devices'] if d['id'] == device['id'])['enabled']
        assert running.process.poll() is None, running.stderr()
    finally:
        running.close()

# TR1h (0008 decisions 1, 2, 5; K4): capability-gated setTransport, status.transport
# and settings.transport over the production sidecar on the null sink. A synced LFO's
# render-backed phase witnesses that the engine applied the sent beat.
with tempfile.TemporaryDirectory() as transport_dir:
    tr = Engine(Path(transport_dir) / 'settings.json')
    try:
        assert 'transport' in tr.hello['capabilities']

        def transport_when(predicate, timeout=8.0):
            deadline = time.monotonic() + timeout
            while time.monotonic() < deadline:
                message = tr.pushes.pop(0) if tr.pushes else tr.receive()
                if message.get('type') == 'status':
                    state = message['status']['transport']
                    assert set(state) == {'bpm', 'playing', 'beat'}, state
                    if predicate(state):
                        return state
            raise AssertionError(f'no matching transport status: {tr.stderr()}')

        transport_when(lambda t: t['bpm'] == 120 and t['playing'] is True and t['beat'] >= 0)
        synced = minimal()
        synced['modules'].append(dict(id=10, module='essentials.lfo',
                                      parameters=dict(sync=1, beats=4)))
        synced['settings'] = dict(transport=dict(bpm=90, playing=False))
        gen = tr.call('loadGraph', patch=synced)['gen']
        transport_when(lambda t: t == dict(bpm=90, playing=False, beat=0))
        for bad in (dict(bpm=19), dict(bpm=301), dict(bpm='fast'), dict(playing=1),
                    dict(beat=-1), dict(beat='1')):
            refused = tr.call('setTransport', False, **bad)
            assert refused['code'] == 'invalid' and refused['gen'] == gen, refused
        located = tr.call('setTransport', beat=2)
        assert located['gen'] == gen and 'result' not in located, located
        transport_when(lambda t: t == dict(bpm=90, playing=False, beat=2))
        # beat 2 of a 4-beat cycle: the stopped synced LFO sits at phase 0.5.
        telemetry_when(tr, gen, lambda t: abs(t['phase'].get('10', -1) - 0.5) < 1e-3)
        edited = json.loads(json.dumps(synced))
        edited['modules'].append(dict(id=11, module='essentials.vco'))
        edited['settings']['transport'] = dict(bpm=200, playing=True)
        assert tr.call('applyGraph', patch=edited)['ok']
        transport_when(lambda t: t == dict(bpm=90, playing=False, beat=2))
        tr.call('setTransport', bpm=150, playing=True)
        moving = transport_when(lambda t: t['bpm'] == 150 and t['playing'] and t['beat'] > 2.5)
        tr.call('setTransport', playing=False)
        frozen = transport_when(lambda t: not t['playing'])
        assert frozen['beat'] >= moving['beat'] and frozen['bpm'] == 150, frozen
        assert transport_when(lambda t: True) == frozen
        refused = tr.call('loadGraph', False, patch={**minimal(), 'settings': dict(transport=dict(bpm=400))})
        assert refused['code'] == 'refused', refused
        assert transport_when(lambda t: True) == frozen
        restored = tr.call('loadGraph', patch=minimal())['gen']
        assert restored != gen
        transport_when(lambda t: t['bpm'] == 120 and t['playing'] is True)
    finally:
        tr.close()

# 0029 J3 (A166 9.1/9.3, A173): module readouts reach telemetry only for subscribed
# instances, as finite JSON numbers. The test-only module writes level=0.25, a block
# counter and a NaN slot; the SDK witness is step_sequencer (J4).
def readout_values(data):
    """Every pushed readout value is a finite JSON number (A173 non-number check)."""
    readouts = data.get('readouts', {})
    assert isinstance(readouts, dict), readouts
    for node, values in readouts.items():
        assert node.isdigit() and isinstance(values, dict), readouts
        for key, value in values.items():
            assert type(value) in (int, float) and math.isfinite(value), (node, key, value)
    return readouts


with tempfile.TemporaryDirectory() as readout_dir:
    ro = Engine(Path(readout_dir) / 'settings.json', '--test-readout-module')
    try:
        assert 'telemetry.readouts' in ro.hello['capabilities']
        catalogue = {m['id']: m for m in ro.hello['catalogue']['modules']}
        assert catalogue['test.readouts']['readouts'] == [
            dict(id='level', name='Level', unit='', minimum=0, maximum=1, hint=0, decimals=2),
            dict(id='blocks', name='Blocks', unit='', minimum=0, maximum=1e9, hint=2, decimals=0),
            dict(id='broken', name='Broken', unit='', minimum=0, maximum=1, hint=0, decimals=2)]
        assert 'readouts' not in catalogue['essentials.output']
        readout_patch = minimal()
        readout_patch['modules'].append(dict(id=3, module='test.readouts'))
        readout_patch['connections'] = [edge('signal', 3, 'audio', 7, 'audio')]
        gen = ro.call('loadGraph', patch=readout_patch)['gen']
        for _ in range(4):  # rendering, but nobody subscribed: no key
            telemetry_when(ro, gen, lambda t: 'readouts' not in t)
        # Refusals change nothing: unknown id, more than eight ids, invalid id.
        assert ro.call('subscribeReadouts', False, moduleIds=[99])['code'] == 'not-found'
        assert ro.call('subscribeReadouts', False, moduleIds=list(range(1, 10)))['code'] == 'limit'
        assert ro.call('subscribeReadouts', False, moduleIds=[0])['code'] == 'invalid'
        assert ro.call('subscribeReadouts', False, moduleIds=[3, 99])['gen'] == gen
        telemetry_when(ro, gen, lambda t: 'readouts' not in t)
        # A module without readouts (7) is accepted and emits nothing; gen is unchanged.
        assert ro.call('subscribeReadouts', moduleIds=[3, 7])['gen'] == gen
        seen = telemetry_when(ro, gen, lambda t: readout_values(t).get('3', {}).get('blocks', 0) > 1)
        values = seen['readouts']['3']
        assert set(seen['readouts']) == {'3'}, seen['readouts']
        assert values['level'] == 0.25 and 'broken' not in values, values  # NaN omitted, not 0
        later = telemetry_when(ro, gen, lambda t: readout_values(t).get('3', {}).get('blocks', 0) >
                               values['blocks'])
        assert later['readouts']['3']['level'] == 0.25
        # Same 30 Hz cap as every telemetry push.
        times = [telemetry_when(ro, gen, lambda t: readout_values(t) is not None)['time']
                 for _ in range(10)]
        assert (times[-1] - times[0]) / 9 >= 0.033, times
        # Replace with an empty list: the key disappears.
        assert ro.call('subscribeReadouts', moduleIds=[])['gen'] == gen
        for _ in range(4):
            telemetry_when(ro, gen, lambda t: 'readouts' not in t)
        assert ro.call('subscribeReadouts', moduleIds=[3])['gen'] == gen
        telemetry_when(ro, gen, lambda t: 'level' in readout_values(t).get('3', {}))
        # loadGraph is a new document: a new gen and no readouts until the client subscribes.
        reloaded = ro.call('loadGraph', patch=readout_patch)['gen']
        assert reloaded != gen
        for _ in range(4):
            telemetry_when(ro, reloaded, lambda t: 'readouts' not in t)
        assert ro.call('subscribeReadouts', moduleIds=[3])['gen'] == reloaded
        telemetry_when(ro, reloaded, lambda t: readout_values(t).get('3', {}).get('level') == 0.25)
        # A removed instance stops reporting at the edit's gen; nothing stale survives.
        removed = ro.call('removeModule', moduleId=3)['gen']
        assert removed != reloaded
        for _ in range(4):
            telemetry_when(ro, removed, lambda t: readout_values(t) == {})
    finally:
        ro.close()

# 0029 J4 (A166 9.5): the SDK witness. example.step_sequencer declares `step` (count) and
# `gate` (on/off) and writes them each block. A fast clock drives it on null audio; the
# subscribed client sees both through the protocol, capped at 30 Hz like all telemetry.
with tempfile.TemporaryDirectory() as witness_dir:
    wit = Engine(Path(witness_dir) / 'settings.json')
    try:
        catalogue = {m['id']: m for m in wit.hello['catalogue']['modules']}
        assert catalogue['example.step_sequencer']['readouts'] == [
            dict(id='step', name='Step', unit='', minimum=1, maximum=16, hint=2, decimals=0),
            dict(id='gate', name='Gate', unit='', minimum=0, maximum=1, hint=3, decimals=0)]
        witness_patch = minimal()
        witness_patch['modules'] += [
            dict(id=3, module='essentials.clock', parameters=dict(bpm=300, ticks_per_beat=24)),
            dict(id=4, module='example.step_sequencer', parameters=dict(length=4))]
        witness_patch['connections'] = [edge('signal', 3, 'clock', 4, 'clock'),
                                        edge('signal', 4, 'gate', 7, 'audio')]
        gen = wit.call('loadGraph', patch=witness_patch)['gen']
        assert wit.call('subscribeReadouts', moduleIds=[4])['gen'] == gen
        steps, gates, times = set(), set(), []
        for _ in range(40):
            t = telemetry_when(wit, gen, lambda t: '4' in readout_values(t))
            values = t['readouts']['4']
            assert set(values) == {'step', 'gate'}, values
            steps.add(values['step'])
            gates.add(values['gate'])
            times.append(t['time'])
        assert steps <= {1, 2, 3, 4} and len(steps) >= 3, steps   # length=4 wraps; the clock advances
        assert gates == {0, 1}, gates
        assert (times[-1] - times[0]) / 39 >= 0.033, times        # no more than 30 Hz
    finally:
        wit.close()

# Real, short, device-free end-to-end benchmark ingestion on the production sidecar.
harness = Path(__file__).resolve().parents[2] / 'tools' / 'sidecar_edit_soak.py'
smoke = subprocess.run([sys.executable, str(harness), '--engine', BINARY,
                        '--seconds', '2', '--seed', '278'], capture_output=True, text=True, timeout=30)
assert smoke.returncode == 0, smoke.stderr[-4000:] + smoke.stdout[-1200:]
summary = json.loads(smoke.stdout, object_pairs_hook=strict_object)
metrics = summary.get('performance_evidence')
assert summary['status'] == 'passed' and summary['seed'] == 278 and summary['seconds'] == 2
assert isinstance(metrics, dict) and metrics['blocks'] >= 0.9 * 2 * 48000 / 256
assert metrics['faults'] == 0 and metrics['overrun_render_count'] == 0, metrics
if metrics['overruns'] == 0:
    assert 'diagnostics' not in summary, summary
else:
    # A null-sink wake-only overrun is reported, not failed (A211); render overruns stay fatal.
    assert metrics['overruns'] == metrics['overrun_wake_count'] > 0, metrics
    notes = summary.get('diagnostics')
    assert (isinstance(notes, list) and len(notes) == 1 and isinstance(notes[0], str)
            and notes[0].startswith('wake-only overrun: ')), notes
    print(notes[0], file=sys.stderr)  # the subprocess stderr was captured; re-emit for the job log
    step_summary = os.environ.get('GITHUB_STEP_SUMMARY')
    if step_summary:
        with Path(step_summary).open('a', encoding='utf-8') as report:
            print(f"- null-sink soak: wake-only overrun reported (count {metrics['overrun_wake_count']}, "
                  f"max {metrics['overrun_wake_max_us']} us)", file=report)
print('sidecar protocol and two-second measured edit soak passed (null audio, fake MIDI only)')
