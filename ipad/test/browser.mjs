// The browser the page tests run in: Chromium by default, or WebKit with BROWSER=webkit (Safari's engine: CI runs the
// tests in it on a Mac, the nearest thing to an iPad short of one). Fingers: touch(type, points) takes what Chromium's
// Input.dispatchTouchEvent takes (touchStart, touchMove, touchEnd, touchCancel, with every finger still down listed each
// time; a finger no longer listed has lifted). WebKit has no such call, so there the fingers are made in the page the way
// an iPad sends them: a pointer event, then the touch event, to the element the finger landed on.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import { createRequire } from 'module';
const pw = createRequire(import.meta.url)('playwright');
export const NAME = process.env.BROWSER || 'chromium';
export const WEBKIT = NAME === 'webkit';
const MADE = WEBKIT || process.env.FINGERS === 'page';   // fingers made in the page (FINGERS=page tries that in Chromium)
if (NAME !== 'chromium' && NAME !== 'webkit') throw new Error('BROWSER is chromium or webkit');

export const launch = () => pw[NAME].launch(WEBKIT ? {} : { args: ['--autoplay-policy=no-user-gesture-required'] });

// a screen the size of the 12.9" iPad's, with touch
export async function context(browser, opts = {}) {
  const ctx = await browser.newContext({ viewport: { width: 1366, height: 1024 }, hasTouch: true, deviceScaleFactor: 1, ...opts });
  if (MADE) await ctx.addInitScript(fingers);
  return ctx;
}

export async function toucher(ctx, page) {
  if (!MADE) {
    const cdp = await ctx.newCDPSession(page);
    return (type, pts) => cdp.send('Input.dispatchTouchEvent', { type, touchPoints: pts });
  }
  return (type, pts) => page.evaluate(([t, p]) => window.__fingers(t, p), [type, pts]);
}

// in the page (WebKit): window.__fingers(type, points)
function fingers() {
  const down = new Map();                       // finger id -> { target, x, y, rx, ry }
  const ID = 1000;                              // pointer ids of made-up fingers (a real pointer is never one of these)
  for (const name of ['setPointerCapture', 'releasePointerCapture']) {   // (a made-up pointer can't be captured)
    const f = Element.prototype[name];
    Element.prototype[name] = function (id) { if (id >= ID) return; return f.call(this, id); };
  }
  const hasCap = Element.prototype.hasPointerCapture;
  Element.prototype.hasPointerCapture = function (id) { return id >= ID ? false : hasCap.call(this, id); };
  const finger = (id, f) => ({ identifier: id, target: f.target, clientX: f.x, clientY: f.y, pageX: f.x + scrollX, pageY: f.y + scrollY,
    screenX: f.x, screenY: f.y, radiusX: f.rx, radiusY: f.ry, rotationAngle: 0, force: 0, touchType: 'direct' });
  const pointer = (type, id, f) => f.target.dispatchEvent(new PointerEvent(type, {
    bubbles: true, cancelable: type !== 'pointercancel', composed: true, pointerId: ID + id, pointerType: 'touch', isPrimary: f.primary,
    clientX: f.x, clientY: f.y, screenX: f.x, screenY: f.y, width: 2 * f.rx, height: 2 * f.ry,
    pressure: type === 'pointerup' || type === 'pointercancel' ? 0 : 0.5, button: type === 'pointermove' ? -1 : 0,
    buttons: type === 'pointerup' || type === 'pointercancel' ? 0 : 1 }));
  const touches = (type, changed) => {          // the touch event, one per element touched (iPads send both kinds)
    if (!('ontouchstart' in window)) return;
    const all = [...down].map(([id, f]) => finger(id, f)), by = new Map();
    for (const [id, f] of changed) { if (!by.has(f.target)) by.set(f.target, []); by.get(f.target).push(finger(id, f)); }
    for (const [target, list] of by) {
      const e = new Event(type, { bubbles: true, cancelable: type !== 'touchcancel', composed: true });
      Object.defineProperty(e, 'changedTouches', { value: list });
      Object.defineProperty(e, 'touches', { value: all });
      Object.defineProperty(e, 'targetTouches', { value: all.filter((t) => t.target === target) });
      target.dispatchEvent(e);
    }
  };
  window.__fingers = (type, pts) => {
    const now = new Map(pts.map((p) => [p.id, p])), cancel = type === 'touchCancel';
    const lifted = [...down].filter(([id]) => !now.has(id));
    for (const [id, f] of lifted) { down.delete(id); pointer(cancel ? 'pointercancel' : 'pointerup', id, f); }
    if (lifted.length) touches(cancel ? 'touchcancel' : 'touchend', lifted);
    const landed = [], moved = [];
    for (const [id, p] of now) {
      const rx = p.radiusX || 1, ry = p.radiusY || rx;
      const f = down.get(id);
      if (!f) {
        const target = document.elementFromPoint(p.x, p.y) || document.body, nf = { target, x: p.x, y: p.y, rx, ry, primary: down.size === 0 };
        down.set(id, nf); pointer('pointerdown', id, nf); landed.push([id, nf]);
      } else if (f.x !== p.x || f.y !== p.y || f.rx !== rx || f.ry !== ry) {
        Object.assign(f, { x: p.x, y: p.y, rx, ry }); pointer('pointermove', id, f); moved.push([id, f]);
      }
    }
    if (landed.length) touches('touchstart', landed);
    if (moved.length) touches('touchmove', moved);
    return { touch: 'ontouchstart' in window, down: down.size };
  };
}
