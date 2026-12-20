// SPDX-License-Identifier: GPL-3.0-only

/**
 * Touch equivalents for mouse gestures. iOS (WebKit) sends no `contextmenu` on a long press and no
 * reliable `dblclick` where `touch-action` is off, so both are recognised from pointer events here.
 * Mouse behaviour is left to the browser's own events.
 */

const HOLD_MS = 500;
/** Finger travel (px) that turns a press into a drag. */
const SLOP = 8;
const DOUBLE_MS = 400;
const DOUBLE_PX = 32;

let lastPointer = '';
window.addEventListener('pointerdown', e => { lastPointer = e.pointerType; }, true);

/** True while the person is using their fingers: the last press was a touch, or nothing was pressed
 * yet on a touch screen. */
export const usingTouch = (): boolean =>
  lastPointer ? lastPointer === 'touch' : matchMedia('(pointer: coarse)').matches;

export interface MenuAt {
  clientX: number;
  clientY: number;
  /** The element the menu gesture is registered on. */
  currentTarget: Element;
  target: Element;
  touch: boolean;
  preventDefault(): void;
  stopPropagation(): void;
}

export interface MenuOptions {
  /** False leaves the press alone (no menu there), so holding does not end a drag. */
  when?(target: Element): boolean;
  /** Ignore the mouse's right-click: the gesture exists for fingers only. */
  touchOnly?: boolean;
}

/** Open a menu on right-click, and on a finger held still on `el`. */
export function onMenu(el: Element, open: (at: MenuAt) => void, o: MenuOptions = {}): void {
  let firedAt = -1e9;
  let abort: (() => void) | null = null;
  const run = (target: Element, x: number, y: number, touch: boolean) => open({
    clientX: x, clientY: y, currentTarget: el, target, touch,
    preventDefault() {}, stopPropagation() {},
  });

  el.addEventListener('pointerdown', ev => {
    const e = ev as PointerEvent;
    abort?.();
    if (e.pointerType === 'mouse' || !e.isPrimary) return;
    const target = e.target as Element;
    // Holding inside a text box is the system's text selection.
    if (target.closest('input,textarea') || (o.when && !o.when(target))) return;
    const x = e.clientX, y = e.clientY;
    const move = (m: PointerEvent) => {
      if (m.pointerId === e.pointerId && Math.hypot(m.clientX - x, m.clientY - y) > SLOP) stop();
    };
    const end = (m: PointerEvent) => { if (m.pointerId === e.pointerId) stop(); };
    // A second finger is a pinch, not a hold.
    const other = (m: PointerEvent) => { if (m.pointerId !== e.pointerId) stop(); };
    const stop = () => {
      window.clearTimeout(timer);
      window.removeEventListener('pointermove', move, true);
      window.removeEventListener('pointerup', end, true);
      window.removeEventListener('pointercancel', end, true);
      window.removeEventListener('pointerdown', other, true);
      abort = null;
    };
    const timer = window.setTimeout(() => {
      stop();
      if (!target.isConnected) return;
      firedAt = performance.now();
      // End whatever the press started (a knob drag, a cable, a pan) before the menu opens.
      target.dispatchEvent(new PointerEvent('pointercancel',
        { bubbles: true, pointerId: e.pointerId, pointerType: e.pointerType, clientX: x, clientY: y }));
      swallowClick();
      run(target, x, y, true);
    }, HOLD_MS);
    window.addEventListener('pointermove', move, true);
    window.addEventListener('pointerup', end, true);
    window.addEventListener('pointercancel', end, true);
    window.addEventListener('pointerdown', other, true);
    abort = stop;
  }, true);

  el.addEventListener('contextmenu', ev => {
    const e = ev as PointerEvent;
    const touch = e.pointerType === 'touch' || e.pointerType === 'pen';
    if (!touch && o.touchOnly) return;
    if (o.when && !o.when(e.target as Element)) return;
    e.preventDefault(); e.stopPropagation();
    // Android sends its own contextmenu for the same hold.
    if (performance.now() - firedAt < 1000) return;
    abort?.();
    if (touch) { firedAt = performance.now(); swallowClick(); }
    run(e.target as Element, e.clientX, e.clientY, touch);
  });
}

/** Drop the click that lifting a held finger may send to whatever is under it. */
function swallowClick(): void {
  const off = () => {
    window.removeEventListener('click', swallow, true);
    window.removeEventListener('pointerdown', off, true);
  };
  const swallow = (e: Event) => { e.preventDefault(); e.stopImmediatePropagation(); off(); };
  window.addEventListener('click', swallow, true);
  window.addEventListener('pointerdown', off, true);
}

/**
 * Run `act` on a double-click or a double tap, once. Returns a test for "this pointerup completed the
 * double tap", so a control whose single tap does something else can leave that tap alone.
 */
export function onDoubleActivate(el: HTMLElement, act: () => void): (e: Event) => boolean {
  let last: { at: number; x: number; y: number } | null = null;
  let fired: Event | null = null;
  let firedAt = -1e9;

  el.addEventListener('pointerdown', e => {
    if (e.pointerType === 'mouse' || !e.isPrimary) { last = null; return; }
    const x = e.clientX, y = e.clientY, down = e.timeStamp;
    // On the window: a drag handler may move the pointer capture to another element.
    const done = (u: PointerEvent) => {
      if (u.pointerId !== e.pointerId) return;
      window.removeEventListener('pointerup', done, true);
      window.removeEventListener('pointercancel', done, true);
      if (u.type !== 'pointerup' || u.timeStamp - down > HOLD_MS || Math.hypot(u.clientX - x, u.clientY - y) > SLOP) {
        last = null;
      } else if (last && down - last.at < DOUBLE_MS && Math.hypot(x - last.x, y - last.y) < DOUBLE_PX) {
        last = null;
        fired = u;
        firedAt = u.timeStamp;
        // After the control's own pointerup handlers, which would otherwise write over the result.
        window.setTimeout(act, 0);
      } else {
        last = { at: u.timeStamp, x, y };
      }
    };
    window.addEventListener('pointerup', done, true);
    window.addEventListener('pointercancel', done, true);
  }, true);

  el.addEventListener('dblclick', e => {
    e.preventDefault(); e.stopPropagation();
    // Some touch browsers send dblclick too: the double tap has already acted.
    if (e.timeStamp - firedAt < 700) return;
    act();
  });
  return e => e === fired;
}
