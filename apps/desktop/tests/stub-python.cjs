// SPDX-License-Identifier: GPL-3.0-only
// Device-free stand-in for `python -I wsrun.py serve`: answers the version probe, then echoes
// each NDJSON request as a reply. Never opens devices or network sockets.
const fs = require('node:fs');
const readline = require('node:readline');
const args = process.argv.slice(2);
if (args.includes('-c')) { process.stdout.write('3.12\n'); process.exit(0); }
if (process.env.STUB_PY_PID_FILE) fs.appendFileSync(process.env.STUB_PY_PID_FILE, process.pid + '\n');
if (process.env.STUB_PY_ARGS_FILE) fs.writeFileSync(process.env.STUB_PY_ARGS_FILE, JSON.stringify(args));
const send = o => process.stdout.write(JSON.stringify(o) + '\n');
const input = readline.createInterface({ input: process.stdin, crlfDelay: Infinity });
input.on('line', line => {
  let m; try { m = JSON.parse(line); } catch { return; }
  send({ type: 'reply', re: m.id, ok: true, echo: m.type });
});
input.once('close', () => process.exit(0));
