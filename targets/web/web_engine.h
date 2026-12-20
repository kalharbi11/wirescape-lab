// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
// C surface for the browser demo (one thread: commands and renders interleave).
extern "C" {
int wsw_init(double sample_rate);
const char *wsw_catalogue();
// Protocol v0 command object (type + fields). Returns {"ok":bool,"gen":"N"[,"code","message"][,"result"]};
// "result" is present only for commands whose reply carries data (applyGraph).
const char *wsw_command(const char *json);
const char *wsw_telemetry();
// {"transport":{bpm,playing,beat}, "outputGainDb"?}: the engine half of a protocol status push.
const char *wsw_status();
// Frees finished edit tails (wsw_telemetry does this too); for a page that skips telemetry while hidden.
void wsw_settle();
// The current graph generation (the replies' "gen"), as a double so JS reads it without BigInt.
double wsw_generation();
// Sound Field's recordings buffer in a web build that fetches them (wirescape-recordings.bin, filled by the
// page before a patch uses the module), and its size in bytes; null and 0 when they are compiled in.
int16_t *wsw_recordings();
uint32_t wsw_recordings_bytes();
// Renders frames (<= 1024) and returns the left buffer; wsw_right() is the right buffer.
float *wsw_render(uint32_t frames);
float *wsw_right();
float wsw_peak();
// Web MIDI: one MIDI 1.0 message (bytes packed status | data1 << 8 | data2 << 16, size 1..3) from an
// input the page listed with the "web.midiSources" command. size 0 releases that input's notes.
// Returns 1 when the message reached at least one midi.in / host.keyboard route, else 0.
int wsw_midi(uint32_t source, uint32_t bytes, uint32_t size);
char *wsw_alloc(uint32_t bytes);
void wsw_free(char *);
#ifndef __EMSCRIPTEN__
// Native tests only (never exported to the worklet): destroy the engine so wsw_init can start
// a fresh one in the same process, and reach the live engine to read its meter.
struct AppEngine;
void wsw_shutdown();
AppEngine *wsw_live_engine();
// Milliseconds in the last commit: execution, telemetry plan, build, replan, reconcile (5 doubles).
const double *wsw_profile();
// Live edits skip module prepare for kept instances (default on); off builds every candidate in full.
void wsw_reuse_prepared(bool on);
#endif
}
