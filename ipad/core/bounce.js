// BOUNCE for the iPad pages: what plays, into a WAV file (16-bit stereo at the iPad's own rate, engine.js keeps it as it
// plays): tap to start, tap to stop, tap to save. An iPad offers the share sheet (Save to Files, AirDrop, another app);
// a computer downloads it. Shared by the iPad apps.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
const mmss = (x) => Math.floor(x / 60) + ':' + String(Math.floor(x % 60)).padStart(2, '0');
const stamp = () => { const d = new Date(), p = (x) => String(x).padStart(2, '0'); return `${d.getFullYear()}-${p(d.getMonth() + 1)}-${p(d.getDate())} ${p(d.getHours())}${p(d.getMinutes())}`; };

export async function saveFile(blob, name) {     // -> true once it went somewhere
  const file = new File([blob], name, { type: blob.type || 'application/octet-stream' });
  if (navigator.canShare && navigator.share) {
    try { if (navigator.canShare({ files: [file] })) { await navigator.share({ files: [file], title: name }); return true; } }
    catch (e) { if (e && e.name === 'AbortError') return false; }      // (the share sheet closed: keep it)
  }
  const a = document.createElement('a'); a.href = URL.createObjectURL(file); a.download = name;
  document.body.appendChild(a); a.click(); a.remove(); setTimeout(() => URL.revokeObjectURL(a.href), 60000);
  return true;
}

// the button: BOUNCE, then ■ 0:12 while it runs, then SAVE 0:12 until it is saved
export function bounceButton(eng, b, app) {
  let file = null, timer = 0;
  const show = () => {
    b.classList.toggle('on', eng.bouncing); b.classList.toggle('ready', !!file);
    b.textContent = eng.bouncing ? '■ ' + mmss(eng.bounceSecs) + (eng.cap && eng.cap.full ? ' FULL' : '') : file ? 'SAVE ' + mmss(file.secs) : 'BOUNCE';
  };
  async function stop() {
    clearInterval(timer);
    const secs = eng.bounceSecs, blob = await eng.bounceStop();
    file = blob ? { blob, secs, name: `${app} ${stamp()}.wav` } : null;
    show();
    return file;
  }
  b.onclick = async () => {
    if (!eng.running) return;
    if (file) { if (await saveFile(file.blob, file.name)) file = null; show(); return; }
    if (eng.bouncing) { await stop(); return; }
    if (eng.bounceStart()) { timer = setInterval(show, 250); show(); }
  };
  show();
  return { get file() { return file; }, stop };
}
