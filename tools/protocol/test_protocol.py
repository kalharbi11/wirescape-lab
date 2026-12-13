# SPDX-License-Identifier: GPL-3.0-only
"""Unwired contract corpus and preservation tests; devices/network not opened here."""
from __future__ import annotations

import copy
import json
import re
import unittest

from generate import PRINTABLE_ASCII_PATTERN, validate_schema_patterns
from validate import ROOT, check_schema_subset, json_equal, parse_line, read_schema, validate


SPEC = ROOT / "docs" / "specs" / "ENGINE_PROTOCOL.md"
SIDECAR = ROOT / "host" / "sidecar" / "protocol_tests.py"


class ProtocolV0Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.schema = read_schema()

    def test_schema_uses_restricted_keywords(self):
        check_schema_subset(self.schema)
        self.assertEqual(self.schema["$schema"], "https://json-schema.org/draft/2020-12/schema")
        self.assertEqual(len(self.schema["$defs"]["command"]["oneOf"]), 28)  # +setOutputChannels (outputChannels), +setOutputGain (outputGain)
        self.assertEqual(self.schema["$defs"]["requestId"], {
            "type": "string", "minLength": 1, "maxLength": 64,
            "pattern": PRINTABLE_ASCII_PATTERN,
        })
        validate_schema_patterns(self.schema)

    def test_readouts_contract(self):
        # 0029 section 5 (A166, A173): subscribeReadouts, catalogue readouts, telemetry readouts.
        cmd = {"v": 0, "id": "r1", "type": "subscribeReadouts", "moduleIds": [1, 2]}
        self.assertTrue(validate(cmd, self.schema))
        self.assertTrue(validate({**cmd, "moduleIds": []}, self.schema))
        self.assertTrue(validate({**cmd, "moduleIds": list(range(1, 9))}, self.schema))
        for bad in ({**cmd, "moduleIds": list(range(1, 10))}, {**cmd, "moduleIds": [0]},
                    {**cmd, "moduleIds": ["1"]}, {**cmd, "moduleIds": 1},
                    {k: v for k, v in cmd.items() if k != "moduleIds"}):
            self.assertFalse(validate(bad, self.schema), bad)
        self.assertTrue(validate({"v": 0, "session": "s1", "re": "r1", "ok": True, "gen": "3"}, self.schema))
        readout = {"id": "step", "name": "Step", "unit": "", "minimum": 0, "maximum": 15,
                   "hint": 2, "decimals": 0}
        module = {"id": "test.readouts", "name": "Readouts", "category": "Native",
                  "ports": [], "parameters": [], "readouts": [readout]}
        hello = {"v": 0, "session": "s1", "type": "hello", "protocol": 0,
                 "engine": {"version": "1.0.0", "sha": "abc1234"},
                 "capabilities": ["telemetry.readouts"], "catalogue": {"modules": [module]},
                 "audio": {"state": "no-device", "deviceId": None, "deviceName": None,
                           "sampleRate": 48000, "bufferFrames": 256, "latencyMs": 10.6,
                           "cpuPercent": 0, "dropouts": 0},
                 "midi": {"devices": [], "activity": {}}}
        self.assertTrue(validate(hello, self.schema))
        no_readouts = {k: v for k, v in module.items() if k != "readouts"}
        self.assertTrue(validate({**hello, "catalogue": {"modules": [no_readouts]}}, self.schema))
        for bad in ({**module, "readouts": []}, {**module, "readouts": [readout] * 9},
                    {**module, "readouts": [{**readout, "hint": 4}]},
                    {**module, "readouts": [{**readout, "minimum": "0"}]},
                    {**module, "readouts": [{k: v for k, v in readout.items() if k != "unit"}]}):
            self.assertFalse(validate({**hello, "catalogue": {"modules": [bad]}}, self.schema), bad)
        push = {"v": 0, "session": "s1", "type": "telemetry", "gen": "4",
                "telemetry": {"tick": 1, "readouts": {"5": {"step": 3, "gate": 1.0}}}}
        self.assertTrue(validate(push, self.schema))
        self.assertFalse(validate({**push, "telemetry": {"readouts": [1]}}, self.schema))
        cases = json.loads((ROOT / "tools/protocol/readouts_cases.json").read_text(encoding="utf-8"))
        self.assertGreaterEqual(len(cases), 8)
        for case in cases:
            wire = {**push, "telemetry": {"tick": 1, "readouts": case["readouts"]}}
            self.assertIs(validate(wire, self.schema), case["valid"], case["name"])
        self.assertIn("number", self.schema["$defs"]["push"]["oneOf"][2]["properties"]
                      ["telemetry"]["properties"]["readouts"]["description"])

    def test_additional_properties_schema_form(self):
        # Q-5 (A173): every key not in `properties` must match the schema.
        shape = {"type": "object", "properties": {"name": {"type": "string"}},
                 "additionalProperties": {"type": "number"}}
        self.assertTrue(validate({"name": "a", "x": 1, "y": 2.5}, shape))
        self.assertTrue(validate({}, shape))
        self.assertFalse(validate({"name": "a", "x": "1"}, shape))
        self.assertFalse(validate({"name": 3}, shape))
        nested = {"type": "object", "additionalProperties": shape}
        self.assertTrue(validate({"k": {"x": 1}}, nested))
        self.assertFalse(validate({"k": {"x": "no"}}, nested))
        check_schema_subset(shape)
        for refused in (True, False):
            with self.assertRaises(ValueError):
                check_schema_subset({"type": "object", "additionalProperties": refused})
        # A property literally named additionalProperties is not the keyword.
        check_schema_subset({"properties": {"additionalProperties": {"type": "number"}}})

    def test_controller_stream_contract(self):
        cmd = {"v": 0, "id": "c1", "type": "controllerStream",
               "kinds": ["cc", "pc", "note", "osc"], "oscUnmatched": False}
        self.assertTrue(validate(cmd, self.schema))
        self.assertTrue(validate({**cmd, "kinds": []}, self.schema))
        for bad in ({**cmd, "kinds": ["clock"]}, {**cmd, "kinds": "cc"},
                    {**cmd, "oscUnmatched": 1}, {**cmd, "kinds": ["cc"] * 5}):
            self.assertFalse(validate(bad, self.schema), bad)
        midi = {"deviceId": "Fake MIDI|fake:0", "channel": 1, "t": 81234567}
        events = [
            {**midi, "kind": "cc", "controller": 0, "value": 127},
            {**midi, "kind": "pc", "program": 5},
            {**midi, "kind": "noteOn", "note": 36, "velocity": 100},
            {**midi, "kind": "noteOff", "note": 36, "velocity": 0},
            {"kind": "osc", "t": 81234568, "port": 9000,
             "address": "/test", "args": [1, 0.25], "matched": False},
        ]
        push = {"v": 0, "session": "s1", "type": "controller", "gen": "5",
                "events": events}
        self.assertTrue(validate(push, self.schema))
        for event in ({**events[0], "value": 128}, {**events[1], "channel": 0},
                      {**events[2], "velocity": 0}, {**events[3], "t": -1},
                      {**events[4], "address": "/" + "a" * 128},
                      {**events[4], "args": [0] * 5},
                      {**events[4], "matched": 0}):
            self.assertFalse(validate({**push, "events": [event]}, self.schema), event)
        self.assertFalse(validate({**push, "events": []}, self.schema))
        self.assertFalse(validate({**push, "events": [events[1]] * 385}, self.schema))
        shape = self.schema["$defs"]["status"]["properties"]["controller"]
        status = {"kinds": ["cc", "osc"], "oscUnmatched": True, "events": 1234,
                  "dropped": {"fifo": 0, "latest": 0, "oversize": 0}}
        root = {"$defs": self.schema["$defs"], **shape}
        self.assertTrue(validate(status, root))
        self.assertFalse(validate({**status, "dropped": {"fifo": -1, "latest": 0,
                                                        "oversize": 0}}, root))

    def test_a78_config_deferred_completion_contract(self):
        variants = self.schema["$defs"]["push"]["oneOf"]
        events = [v for v in variants
                  if v.get("properties", {}).get("type", {}).get("const") == "configDeferred"]
        self.assertEqual(len(events), 1, "A78 requires one correlated completion event")
        event = events[0]
        self.assertTrue({"deferId", "moduleId", "outcome", "generation"} <= set(event["required"]))
        self.assertEqual(set(event["properties"]["outcome"]["enum"]),
                         {"applied", "superseded", "failed"})
        refusal = self.schema["$defs"]["reply"]["oneOf"][1]["properties"]
        self.assertEqual(refusal["deferred"], {"const": True})
        self.assertEqual(refusal["deferId"], event["properties"]["deferId"])
        self.assertTrue(validate({"v": 0, "id": "client-hello", "type": "hello",
                                  "capabilities": ["configDeferred"]}, self.schema))

    def test_every_normative_spec_section_10_wire_line(self):
        section = SPEC.read_text(encoding="utf-8").split(
            "## 10. Normative example exchanges", 1
        )[1]
        markers = re.findall(r"\*\*T(\d\d)\b", section)
        self.assertEqual(markers, [f"{n:02d}" for n in range(1, 18)])
        validated = []
        malformed = []
        for line_number, line in enumerate(section.splitlines(), 1):
            match = re.match(r"^([<>@])\s+(\{.*)$", line)
            if not match:
                continue
            marker, raw = match.groups()
            try:
                wire = parse_line(raw, self.schema)
            except (ValueError, json.JSONDecodeError):
                malformed.append((line_number, raw))
                self.assertEqual(marker, ">")
                self.assertIn("BROKEN", raw)
                continue
            validated.append((marker, wire))
        self.assertEqual(len(malformed), 1, malformed)
        self.assertGreaterEqual(len(validated), 35)
        self.assertTrue(any(m.get("type") == "hello" for _, m in validated))
        self.assertTrue(any(m.get("type") == "telemetry" for _, m in validated))
        self.assertTrue(any(m.get("type") == "app.engineExited" for _, m in validated))
        for _, message in validated:
            self.assertEqual(message["v"], 0)
            if "re" in message and "id" not in message:
                self.assertIn("gen", message)

        for request_id in ("r9b", "r10b"):
            found = [m for _, m in validated if m.get("id") == request_id]
            self.assertEqual(len(found), 1)
            self.assertNotEqual(found[0]["id"], found[0]["deviceId"])

    def test_unknown_document_fields_are_retained(self):
        original = {
            "v": 0, "id": "fixture", "type": "loadGraph",
            "patch": {
                "format": "wirescape.native.patch", "version": 2,
                "modules": [{"id": 1, "module": "essentials.output",
                             "config": {"novel": {"deep": [1, "opaque", None]}},
                             "future_module_key": "keep"}],
                "connections": [], "ui": {"other-ui-key": {"alpha": 10}},
                "future_root": {"exact": [True, None, {"unknown": 13}]},
            },
        }
        before = copy.deepcopy(original)
        self.assertTrue(validate(original, self.schema))
        self.assertEqual(original, before)
        self.assertEqual(original["patch"]["future_root"], before["patch"]["future_root"])
        # Payload must not be stripped, coerced or normalized by a validation call.
        self.assertEqual(json.dumps(original), json.dumps(before))

    def test_known_envelope_fields_are_enforced(self):
        good = {"v": 0, "id": "x", "type": "noteOn", "note": 60, "velocity": 0.8}
        self.assertTrue(validate(good, self.schema))
        for bad in [
            {**good, "v": 1}, {**good, "id": ""},
            {**good, "note": 128}, {**good, "velocity": -0.01},
            {**good, "note": 1.2}, {**good, "type": "notACommand"},
            {"v": 0, "re": "x", "ok": False, "gen": "0"},
        ]:
            self.assertFalse(validate(bad, self.schema), bad)

    def test_q13_bus_channel_boundaries_and_applygraph_corpus(self):
        cases = json.loads((ROOT / "tools/protocol/bus_channel_cases.json").read_text(encoding="utf-8"))
        self.assertEqual([case["value"] for case in cases], [0, 15, 16, 63, -1, 1.5])
        self.assertEqual([case["valid"] for case in cases], [True, True, False, False, False, False])
        for case in cases:
            with self.subTest(case=case["name"]):
                patch = {"format": "wirescape.native.patch", "version": 2,
                         "modules": [{"id": 7, "module": "essentials.output"}],
                         "connections": [], "future": {"preserve": [1, None, True]},
                         "outputs": [{"module": 7, "port": "audio",
                                      "bus_channel": case["value"]}]}
                untouched = copy.deepcopy(patch)
                for method in ("loadGraph", "applyGraph"):
                    wire = {"v": 0, "id": "q13", "type": method, "patch": patch}
                    self.assertIs(validate(wire, self.schema), case["valid"])
                self.assertEqual(patch, untouched)

    def test_applygraph_reply_result_and_hello_capability(self):
        patch = {"format": "wirescape.native.patch", "version": 2,
                 "modules": [], "connections": [], "future": {"retained": True}}
        self.assertTrue(validate({"v": 0, "id": "apply", "type": "applyGraph",
                                  "patch": patch}, self.schema))
        self.assertFalse(validate({"v": 0, "id": "apply", "type": "applyGraph"}, self.schema))
        shape = {"$defs": self.schema["$defs"], "$ref": "#/$defs/applyGraphResult"}
        result = {"path": "live", "replaced": [], "unapplied": [], "future": {"kept": 1}}
        self.assertTrue(validate(result, shape))
        self.assertTrue(validate({"v": 0, "re": "apply", "ok": True, "gen": "1",
                                  "result": result}, self.schema))
        for bad in ({"path": "unknown", "replaced": [], "unapplied": []},
                    {"path": "live", "replaced": []},
                    {"path": "live", "replaced": ["7"], "unapplied": []},
                    {"path": "restart", "replaced": [], "unapplied": [{"moduleId": 7}]}):
            self.assertFalse(validate(bad, shape), bad)
        self.assertFalse(validate({"v": 0, "re": "apply", "ok": True, "gen": "1",
                                   "result": {"path": "unknown"}}, self.schema))
        self.assertIn("applyGraph", [variant["properties"]["type"]["const"]
                      for variant in self.schema["$defs"]["command"]["oneOf"]])
        self.assertTrue(validate({"v": 0, "type": "hello", "session": "s1", "protocol": 0,
                                  "engine": {"version": "1", "sha": "a"},
                                  "capabilities": ["applyGraph"],
                                  "catalogue": {"modules": []},
                                  "audio": {"state": "no-device", "sampleRate": 48000,
                                            "bufferFrames": 256, "latencyMs": 0,
                                            "cpuPercent": 0, "dropouts": 0,
                                            "deviceId": None, "deviceName": None},
                                  "midi": {"devices": [], "activity": {}}}, self.schema))

    def test_optional_scripted_midi_counters_and_generated_drift(self):
        # Default S0 MIDI remains valid with no new transport member.
        default = {"devices": [], "activity": {}}
        shape = {"$defs": self.schema["$defs"], "$ref": "#/$defs/midi"}
        self.assertTrue(validate(default, shape))
        counts = {"received": 50, "dropped": 0, "malformed": 0,
                  "oversize": 0, "ring_full": 0, "disconnects": 0,
                  "send_fail": 0, "ignored_rpn": 0, "release_panics": 2,
                  "ports": [{"name": "Scripted MIDI", "system_name": "scripted:midi-m8:0",
                             "received": 50, "online": True}]}
        self.assertTrue(validate({**default, "counters": counts}, shape))
        for invalid in (
            {**counts, "release_panics": -1},
            {**counts, "release_panics": True},
            {**counts, "ports": [{"name": "missing-required"}]},
            {k: v for k, v in counts.items() if k != "send_fail"},
        ):
            self.assertFalse(validate({**default, "counters": invalid}, shape))
        # SR17: source-schema and both generated validator/TS outputs must match.
        from generate import OUTPUTS, render
        for key, rendered in render().items():
            with self.subTest(generated=key):
                self.assertEqual(rendered, OUTPUTS[key].read_text(encoding="utf-8"))

    def test_json_semantic_equality_for_const_and_enum(self):
        # Python bool is a subclass of int; JSON does not equate them.
        self.assertFalse(json_equal(False, 0))
        self.assertFalse(json_equal(True, 1))
        self.assertFalse(json_equal({"nested": [1, False]}, {"nested": [1, 0]}))
        self.assertTrue(json_equal(1, 1.0))
        self.assertTrue(json_equal({"b": True, "a": [1.0]}, {"a": [1], "b": True}))
        self.assertFalse(validate({"v": False, "id": "x", "type": "panic"}, self.schema))
        self.assertFalse(validate({"v": 0, "re": "x", "ok": 1, "gen": "0"}, self.schema))
        self.assertTrue(validate({"v": 0, "re": "x", "ok": True, "gen": "0"}, self.schema))
        custom = {"$defs": {}, "enum": [0, 1]}
        self.assertFalse(validate(False, custom))
        self.assertFalse(validate(True, custom))
        self.assertTrue(validate(1.0, custom))

    def test_non_ascii_length_counts_codepoints_for_other_strings(self):
        generic_string = {"type": "string", "minLength": 1, "maxLength": 64}
        for scalar in ("é", "🙂"):
            self.assertTrue(validate(scalar * 33, generic_string))
            self.assertTrue(validate(scalar * 64, generic_string))
            self.assertFalse(validate(scalar * 65, generic_string))
        self.assertTrue(validate("a" * 64, generic_string))
        self.assertFalse(validate("a" * 65, generic_string))

    def test_q8_printable_ascii_request_id_corpus(self):
        cases = json.loads((ROOT / "tools/protocol/request_id_cases.json").read_text(encoding="utf-8"))
        self.assertGreaterEqual(len(cases), 10)
        for case in cases:
            with self.subTest(case=case["name"]):
                cmd = {"v": 0, "id": case["id"], "type": "panic"}
                self.assertIs(validate(cmd, self.schema), case["valid"])
                raw = json.dumps(cmd, ensure_ascii=False)
                if case["valid"]:
                    self.assertEqual(parse_line(raw, self.schema), cmd)
                else:
                    with self.assertRaises(ValueError):
                        parse_line(raw, self.schema)

    def test_generator_rejects_every_other_pattern_value(self):
        bad = copy.deepcopy(self.schema)
        bad["$defs"]["requestId"]["pattern"] = "^.*$"
        with self.assertRaisesRegex(ValueError, "Unsupported protocol schema pattern"):
            validate_schema_patterns(bad)
        bad = copy.deepcopy(self.schema)
        bad["$defs"]["requestId"]["pattern"] = PRINTABLE_ASCII_PATTERN + " "
        with self.assertRaisesRegex(ValueError, "Unsupported protocol schema pattern"):
            validate_schema_patterns(bad)
        bad = copy.deepcopy(self.schema)
        bad["$defs"]["requestId"]["type"] = "number"
        with self.assertRaisesRegex(ValueError, "Unsupported protocol schema pattern"):
            validate_schema_patterns(bad)

    def test_connection_identity_ignores_nested_amount_only_for_identity_operations(self):
        identity = {
            "kind": "modulation",
            "from": {"module": 10, "port": "control"},
            "to": {"module": 9, "port": "frequency"},
            "amount": "ignored",
        }
        for command_type, extra in [
            ("disconnect", {}),
            ("setModAmount", {"amount": -0.5}),
        ]:
            command = {"v": 0, "id": "x", "type": command_type,
                       "connection": identity, **extra}
            self.assertTrue(validate(command, self.schema), command)
        # A newly created connection does have a meaningful modulation amount.
        self.assertFalse(validate(
            {"v": 0, "id": "x", "type": "connect", "connection": identity},
            self.schema,
        ))

    def test_unknown_fields_do_not_disable_known_field_validation(self):
        command = {"v": 0, "id": "x", "type": "loadGraph",
                   "patch": {"format": "wirescape.native.patch", "version": 2,
                             "modules": [{"id": 3, "module": "essentials.output",
                                          "new_field": {"data": [1, 2]}}],
                             "connections": [], "next_version_data": [1, 2, 3]}}
        self.assertTrue(validate(command, self.schema))
        bad = copy.deepcopy(command)
        bad["patch"]["modules"][0]["id"] = 0
        self.assertFalse(validate(bad, self.schema))

    def test_set_transport_and_status_transport(self):
        # TR1h (0008 decision 2): every field optional; bpm 20..300, beat >= 0.
        for extra in [{}, {"bpm": 20}, {"bpm": 300, "playing": False}, {"beat": 0},
                      {"bpm": 90.5, "playing": True, "beat": 12.25}]:
            command = {"v": 0, "id": "x", "type": "setTransport", **extra}
            self.assertTrue(validate(command, self.schema), command)
        for extra in [{"bpm": 19.9}, {"bpm": 301}, {"bpm": "fast"}, {"playing": 1},
                      {"beat": -1}]:
            command = {"v": 0, "id": "x", "type": "setTransport", **extra}
            self.assertFalse(validate(command, self.schema), command)
        status = {"v": 0, "session": "s1", "type": "status", "gen": "0",
                  "status": {"audio": {"state": "running", "deviceId": "Out", "deviceName": "Out",
                                       "sampleRate": 48000, "bufferFrames": 256, "latencyMs": 10.6667,
                                       "cpuPercent": 2.1, "dropouts": 0},
                             "midi": {"devices": [], "activity": {}},
                             "transport": {"bpm": 120, "playing": True, "beat": 3.5}}}
        self.assertTrue(validate(status, self.schema), status)
        status["status"]["transport"] = {"bpm": 120, "playing": True}
        self.assertFalse(validate(status, self.schema), status)

    def test_strict_ndjson_duplicate_and_bounds(self):
        valid = '{"v":0,"id":"one","type":"panic"}'
        self.assertEqual(parse_line(valid, self.schema)["type"], "panic")
        for raw in [
            '{"v":0,"v":0,"id":"one","type":"panic"}',
            '{"v":0,"id":"one","type":"panic","payload":{"x":1,"x":2}}',
            '{"v":0,"id":"one","type":"panic","bad":NaN}',
            '{"v":0,"id":"one","type":"panic"}' + " " * 2_097_152,
        ]:
            with self.assertRaises((ValueError, json.JSONDecodeError)):
                parse_line(raw, self.schema)

    def test_sidecar_live_corpus_instrumentation_anchors(self):
        source = SIDECAR.read_text(encoding="utf-8")
        # validate_sidecar.py inserts readers in memory; no existing test is edited.
        self.assertEqual(source.count(
            "self.messages.put(json.loads(line, object_pairs_hook=strict_object))"), 1)
        self.assertEqual(source.count(
            "command = dict(v=0, id=request_id, type=method, **payload)"), 1)
        self.assertIn("self.process.stdout", source)
        self.assertIn("def call(self, method, expected=True, **payload):", source)


if __name__ == "__main__":
    unittest.main()
