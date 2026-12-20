// SPDX-License-Identifier: GPL-3.0-only
/**
 * Web demo entry: a one-click splash (browsers need a gesture before audio),
 * then the WebBridge stands in for Electron's preload before Studio boots.
 */
import { WebBridge } from './WebBridge';

declare global { interface Window { __wirescapeWeb?: WebBridge } }

export function startWeb(): Promise<void> {
  const base = import.meta.env.BASE_URL;
  const splash = document.createElement('div');
  splash.className = 'web-splash';
  splash.dataset.testid = 'web-splash';
  splash.innerHTML = `
    <div class="web-splash-card">
      <h1>Wirescape</h1>
      <p>A modular synth in your browser. Patch cables between modules, turn knobs, and play notes
        with your computer keyboard (A–K) or the on-screen keys.</p>
      <p class="muted">Every module works except OSC (desktop and Pi only). MIDI keyboards and controllers work in Chrome,
        Edge and Firefox-based browsers (Settings › MIDI › Connect MIDI; Firefox first asks to add a site-permission
        add-on); Safari has no Web MIDI. SHARE copies a link to your patch. Use headphones or speakers.</p>
      <p class="muted web-splash-narrow">Best on a computer, in Chrome, Edge or Firefox.</p>
      <button type="button" data-testid="web-start">Start with sound</button>
      <p class="web-splash-error" data-testid="web-error" hidden></p>
    </div>`;
  const style = document.createElement('style');
  style.textContent = `
    .web-splash{position:fixed;inset:0;z-index:10000;display:flex;align-items:center;justify-content:center;
      box-sizing:border-box;overflow-y:auto;overscroll-behavior:contain;
      padding:calc(16px + env(safe-area-inset-top,0px)) max(16px,env(safe-area-inset-right,0px))
        calc(16px + env(safe-area-inset-bottom,0px)) max(16px,env(safe-area-inset-left,0px));
      background:rgba(14,14,16,.92);font-family:"IBM Plex Sans",system-ui,sans-serif;color:#e8e6e1}
    .web-splash-card{box-sizing:border-box;flex:0 1 30rem;width:100%;min-width:0;margin:auto 0;
      padding:clamp(1rem,4vw,2rem);border:1px solid #333;border-radius:10px;background:#18181b}
    .web-splash-card h1{margin:0 0 .75rem;font:500 1.6rem "IBM Plex Mono",monospace;letter-spacing:.05em}
    .web-splash-card p{line-height:1.5;margin:.5rem 0}.web-splash-card .muted{opacity:.7;font-size:.9rem}
    .web-splash-card button{margin-top:1rem;padding:.7rem 1.4rem;font:500 1rem "IBM Plex Sans",sans-serif;
      border-radius:6px;border:0;background:#e8b04a;color:#111;cursor:pointer}
    .web-splash-error{color:#ff8a7a;overflow-wrap:anywhere}
    .web-splash-narrow{display:none}@media(max-width:700px){.web-splash-narrow{display:block}}
    @media(max-height:500px){.web-splash-card{padding:1rem}.web-splash-card .muted{font-size:.8rem}}
    .web-audio-paused{position:fixed;left:50%;top:calc(12px + env(safe-area-inset-top,0px));transform:translateX(-50%);
      z-index:10001;max-width:calc(100vw - 32px);box-sizing:border-box;padding:.6rem 1rem;border:0;border-radius:6px;
      background:#e8b04a;color:#111;font:500 .9rem "IBM Plex Sans",system-ui,sans-serif;cursor:pointer;
      box-shadow:0 2px 10px rgba(0,0,0,.3)}`;
  document.head.append(style);
  document.body.append(splash);
  const bridge = new WebBridge();
  showPausedAudio(bridge);
  bridge.onNotice(text => {
    const note = document.createElement('button');
    note.type = 'button';
    note.className = 'web-audio-paused';
    note.dataset.testid = 'web-notice';
    note.textContent = text;
    note.addEventListener('click', () => note.remove());
    document.body.append(note);
    setTimeout(() => note.remove(), 10_000);
  });
  window.wirescape = bridge;
  window.__wirescapeWeb = bridge;
  const button = splash.querySelector('button')!;
  const error = splash.querySelector<HTMLElement>('[data-testid="web-error"]')!;
  return new Promise(resolve => {
    button.addEventListener('click', () => {
      button.disabled = true;
      button.textContent = 'Starting…';
      bridge.start(base, (window as unknown as { __wirescapeWebTest?: { readyTimeoutMs?: number; processorUrl?: string } })
        .__wirescapeWebTest ?? {}).then(() => { splash.remove(); resolve(); }, (e: unknown) => {
        button.disabled = false;
        button.textContent = 'Try again';
        error.hidden = false;
        error.textContent = 'Could not start audio: ' + (e instanceof Error ? e.message : String(e)) +
          '. Try a current browser with WebAssembly and AudioWorklet, then tap Try again.';
      });
    });
  });
}

/** A notice while the browser has paused audio; any tap resumes it (WebBridge.keepRunning). */
function showPausedAudio(bridge: WebBridge): void {
  const note = document.createElement('button');
  note.type = 'button';
  note.className = 'web-audio-paused';
  note.dataset.testid = 'web-audio-paused';
  note.textContent = 'Sound paused by the browser. Tap to resume.';
  // Short delay: a pause the bridge undoes by itself should not flash a notice.
  let timer: ReturnType<typeof setTimeout> | undefined;
  bridge.onAudioState(running => {
    clearTimeout(timer);
    if (running) note.remove(); else timer = setTimeout(() => document.body.append(note), 400);
  });
}
