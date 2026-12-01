// SPDX-License-Identifier: GPL-3.0-only
// Supervises the vendored script runner (`wsrun.py serve`, NDJSON on stdio). SC3 / 0025 §4.5.
// A runner crash or a missing Python never touches the engine process.
import { spawn, execFile, ChildProcessWithoutNullStreams } from 'node:child_process';

const LIMIT = 2 * 1024 * 1024;
const BACKOFF_INITIAL_MS = 250;
const BACKOFF_MAX_MS = 30_000;
const HEALTHY_RESET_MS = 30_000;
export const MISSING_PYTHON_MESSAGE =
  'Python 3.10 or newer was not found. Install Python 3.10+ (python.org; on Windows the "py" launcher) ' +
  'and restart Wirescape. Scripts are unavailable until then; the engine is not affected.';

export type RunnerPhase = 'starting' | 'running' | 'waiting' | 'missing-interpreter' | 'stopped';
export interface RunnerState {
  type: 'app.scriptingState'; phase: RunnerPhase; restarts: number; delayMs: number; message: string;
}
/** A launch recipe: the program, leading arguments, and the environment to give it. */
export interface Interpreter { command: string; args: string[]; env?: NodeJS.ProcessEnv }
export interface RunnerOptions {
  script: string;                       // path to wsrun.py
  root: string;                         // --root DIR for `serve`
  candidates: () => Interpreter[];      // tried in order
  onState: (state: RunnerState) => void;
  onMessage: (line: string) => void;
}

export function defaultCandidates(platform = process.platform): Interpreter[] {
  return platform === 'win32'
    ? [{ command: 'py', args: ['-3'] }, { command: 'python', args: [] }, { command: 'python3', args: [] }]
    : [{ command: 'python3', args: [] }, { command: 'python', args: [] }];
}

const VERSION_CODE = 'import sys; print("%d.%d" % sys.version_info[:2])';
function reportsModernPython(i: Interpreter): Promise<boolean> {
  return new Promise(resolve => {
    try {
      execFile(i.command, [...i.args, '-I', '-c', VERSION_CODE],
        { timeout: 5000, windowsHide: true, env: i.env ?? process.env }, (error, stdout) => {
          if (error) { resolve(false); return; }
          const m = /^(\d+)\.(\d+)/.exec(String(stdout).trim());
          resolve(!!m && (Number(m[1]) > 3 || (Number(m[1]) === 3 && Number(m[2]) >= 10)));
        });
    } catch { resolve(false); }
  });
}

export class ScriptingRunner {
  private child: ChildProcessWithoutNullStreams | null = null;
  private timer: ReturnType<typeof setTimeout> | null = null;
  private delay = BACKOFF_INITIAL_MS;
  private stopping = false;
  private startedAt = 0;
  private buffer = '';
  state: RunnerState = { type: 'app.scriptingState', phase: 'starting', restarts: 0, delayMs: 0, message: '' };

  constructor(private readonly o: RunnerOptions) {}

  private set(phase: RunnerPhase, patch: Partial<RunnerState> = {}): void {
    this.state = { ...this.state, phase, delayMs: 0, message: '', ...patch };
    this.o.onState(this.state);
  }

  async start(): Promise<void> {
    if (this.child || this.stopping) return;
    this.set('starting');
    let found: Interpreter | null = null;
    for (const c of this.o.candidates()) {
      if (await reportsModernPython(c)) { found = c; break; }
    }
    if (this.stopping) return;
    if (!found) { this.set('missing-interpreter', { message: MISSING_PYTHON_MESSAGE }); return; }
    this.launch(found);
  }

  private launch(i: Interpreter): void {
    let child: ChildProcessWithoutNullStreams;
    try {
      child = spawn(i.command, [...i.args, '-I', this.o.script, 'serve', '--root', this.o.root],
        { windowsHide: true, env: i.env ?? process.env });
    } catch (e) {
      console.error('wirescape-scripting spawn:', e);
      this.scheduleRestart(i);
      return;
    }
    this.child = child;
    this.buffer = '';
    this.startedAt = performance.now();
    this.set('running');
    child.stdout.on('data', (d: Buffer) => this.drain(d.toString('utf8')));
    child.stderr.on('data', (d: Buffer) => console.error('wirescape-scripting:', d.toString('utf8').slice(0, 2048)));
    child.stdin.on('error', () => { /* the close handler restarts */ });
    child.on('error', err => console.error('wirescape-scripting spawn:', err.message));
    child.once('close', (code, signal) => {
      console.error(`scripting-exit code=${code} signal=${signal} expected=${this.stopping}`);
      if (this.child !== child) return;
      this.child = null;
      if (!this.stopping) this.scheduleRestart(i);
    });
  }

  private drain(text: string): void {
    this.buffer += text;
    let at: number;
    while ((at = this.buffer.indexOf('\n')) >= 0) {
      const line = this.buffer.slice(0, at).trim();
      this.buffer = this.buffer.slice(at + 1);
      if (!line || line.length > LIMIT) continue;
      try {
        const v = JSON.parse(line);
        if (v && typeof v === 'object' && !Array.isArray(v)) this.o.onMessage(line);
      } catch { /* not NDJSON: ignore */ }
    }
    if (this.buffer.length > 4 * LIMIT) this.buffer = '';
  }

  private scheduleRestart(i: Interpreter): void {
    if (this.stopping || this.timer) return;
    // A runner that stayed up for 30 s starts the backoff over; otherwise it keeps doubling.
    if (this.startedAt && performance.now() - this.startedAt >= HEALTHY_RESET_MS) this.delay = BACKOFF_INITIAL_MS;
    const delay = this.delay;
    this.delay = Math.min(BACKOFF_MAX_MS, delay * 2);
    this.set('waiting', { restarts: this.state.restarts + 1, delayMs: delay });
    this.timer = setTimeout(() => { this.timer = null; if (!this.stopping && !this.child) this.launch(i); }, delay);
  }

  /** Send one NDJSON message. Returns false when the runner is not running or the message is unfit. */
  send(raw: unknown): boolean {
    if (typeof raw !== 'string' || raw.length > LIMIT || !this.child || this.child.stdin.destroyed) return false;
    try {
      const v = JSON.parse(raw);
      if (!v || typeof v !== 'object' || Array.isArray(v)) return false;
      this.child.stdin.write(JSON.stringify(v) + '\n');
      return true;
    } catch { return false; }
  }

  async stop(): Promise<void> {
    this.stopping = true;
    if (this.timer) clearTimeout(this.timer);
    this.timer = null;
    const child = this.child;
    if (!child) { if (this.state.phase !== 'missing-interpreter') this.set('stopped'); return; }
    if (!child.stdin.destroyed) child.stdin.end(); // EOF is the runner's graceful shutdown.
    await new Promise<void>(resolve => {
      if (child.exitCode !== null || child.signalCode !== null) { resolve(); return; }
      const t = setTimeout(() => { if (!child.killed) child.kill(); }, 3000);
      child.once('close', () => { clearTimeout(t); resolve(); });
    });
    this.set('stopped');
  }
}
