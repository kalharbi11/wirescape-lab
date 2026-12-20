// SPDX-License-Identifier: GPL-3.0-only

/**
 * Keeps the app's bars on screen. iOS (Safari and Chrome, both WebKit) can come back from the
 * background with the page shifted, zoomed by a focused field, or laid out for a viewport height it
 * no longer has: the menus sit off screen until the phone is rotated. On return, do what the rotation
 * did: undo any shift and lay the app out again from the window's current height.
 */
export function guardViewport(root: HTMLElement): void {
  const html = document.documentElement;
  const height = (): number | null => {
    // A pinch-zoomed page reports the zoomed height on iOS: leave the layout as it is.
    const zoomed = (window.visualViewport?.scale ?? 1) > 1.01;
    return zoomed || !window.innerHeight ? null : window.innerHeight;
  };
  const apply = (h: number) => html.style.setProperty('--app-h', `${h}px`);
  // iOS scrolls a focused field into view above the keyboard: leave that scroll alone.
  const typing = (): boolean => {
    const a = document.activeElement;
    return a instanceof HTMLTextAreaElement ||
      (a instanceof HTMLInputElement && !['range', 'checkbox', 'radio', 'button'].includes(a.type));
  };
  const settle = (returning?: unknown): void => {
    const h = height();
    if (h === null) return;
    apply(h);
    if (returning !== true && typing()) return;
    if (window.scrollX || window.scrollY) window.scrollTo(0, 0);
    for (const e of [html, document.body, root]) { e.scrollTop = 0; e.scrollLeft = 0; }
  };
  /** A changed height and a synchronous read force a new layout, as a rotation would. */
  const relayout = (): void => {
    const h = height();
    if (h === null) return;
    apply(h - 1);
    void root.offsetHeight;
    settle(true);
  };
  // iOS reports the new size some time after the page is shown again, so look more than once.
  const resume = (): void => { for (const ms of [0, 250, 1000]) setTimeout(relayout, ms); };

  settle();
  window.addEventListener('resize', settle);
  window.addEventListener('orientationchange', resume);
  window.visualViewport?.addEventListener('resize', settle);
  window.addEventListener('pageshow', resume);
  document.addEventListener('visibilitychange', () => { if (document.visibilityState === 'visible') resume(); });
  // The keyboard closing can leave the page scrolled up.
  document.addEventListener('focusout', () => setTimeout(settle, 100));

  // iOS zooms the page into any focused field with text under 16 px and does not zoom back out.
  // maximum-scale stops that there, and iOS still lets fingers zoom; other browsers would not.
  const ios = /iPad|iPhone|iPod/.test(navigator.userAgent) ||
    (navigator.platform === 'MacIntel' && navigator.maxTouchPoints > 1);
  const meta = document.querySelector<HTMLMetaElement>('meta[name="viewport"]');
  if (ios && meta) meta.content += ',maximum-scale=1';
}
