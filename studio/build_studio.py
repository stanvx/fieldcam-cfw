#!/usr/bin/env python3
"""Build the self-contained 320x240 FieldCam CFW Studio HTML simulator.

Embeds the REAL compiled ASSETS.PAK palette/sprites and QUESTS.TXT packs so
parents and kids can test-drive the viewfinder HUD, Peek Card, 2x3 Quest Board,
Film Roll mode, 3-second Parent Gatekeeper, and On-Device Parent Settings
(including live kid-name & mode customization + CONFIG.TXT export) in any browser.
"""

from __future__ import annotations

import argparse
import base64
import json
from pathlib import Path
import struct


def load_pak(pak_path: Path) -> dict:
    data = pak_path.read_bytes()
    magic, ver, count, pal_off, dir_off = struct.unpack_from("<4sHHII", data, 0)
    if magic != b"WPAK":
        raise ValueError(f"Bad ASSETS.PAK magic: {magic!r}")
    palette = []
    for i in range(256):
        r, g, b = struct.unpack_from("<BBB", data, pal_off + i * 3)
        palette.append([r, g, b])
    sprites = {}
    for i in range(count):
        sid, flags, name_raw, off24, off64, _ = struct.unpack_from(
            "<HH8sIII", data, dir_off + i * 24
        )
        name = name_raw.rstrip(b"\x00").decode("ascii")
        px24 = base64.b64encode(data[off24 : off24 + 24 * 24]).decode("ascii")
        px64 = base64.b64encode(data[off64 : off64 + 64 * 64]).decode("ascii")
        sprites[str(sid)] = {"id": sid, "name": name, "flags": flags, "px24": px24, "px64": px64}
    return {"version": ver, "palette": palette, "sprites": sprites}


def load_quests(txt_path: Path) -> list[dict]:
    packs: list[dict] = []
    cur: dict | None = None
    for raw in txt_path.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("[") and line.endswith("]"):
            cur = {"name": line[1:-1], "items": []}
            packs.append(cur)
        elif cur is not None:
            sid, label, swatch = [p.strip() for p in line.split(",", 2)]
            cur["items"].append({"spriteId": str(int(sid)), "label": label, "swatch": "#" + swatch})
    return packs


HTML_TEMPLATE = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width,initial-scale=1" />
<title>FieldCam CFW Studio — 320×240 Simulator</title>
<style>
  :root { --bg:#12161f; --panel:#1c2230; --ink:#f4f6fa; --muted:#9aa5b8; --accent:#f5c542; --green:#2ecc71; }
  * { box-sizing:border-box; }
  body { margin:0; font-family:system-ui,-apple-system,sans-serif; background:var(--bg); color:var(--ink); display:flex; justify-content:center; padding:24px; }
  .wrap { max-width:960px; width:100%; display:grid; grid-template-columns:auto 300px; gap:24px; align-items:start; }
  .camera { background:#273043; padding:20px; border-radius:24px; border:2px solid #394660; box-shadow:0 20px 50px rgba(0,0,0,.45); }
  canvas { width:640px; height:480px; image-rendering:pixelated; border-radius:8px; border:3px solid #0b0e14; background:#000; display:block; }
  .controls { display:flex; flex-wrap:wrap; gap:8px; margin-top:14px; justify-content:center; }
  button { background:#33405a; color:var(--ink); border:1px solid #4d5f82; border-radius:10px; padding:10px 14px; font-weight:600; cursor:pointer; user-select:none; }
  button:hover { background:#415273; }
  button.primary { background:var(--accent); color:#151821; border-color:#ffd86b; }
  .panel { background:var(--panel); border:1px solid #2f3a52; border-radius:16px; padding:16px; }
  h1 { font-size:18px; margin:0 0 6px; }
  h2 { font-size:13px; text-transform:uppercase; letter-spacing:.08em; color:var(--muted); margin:16px 0 8px; }
  label { display:block; font-size:12px; color:var(--muted); margin:8px 0 4px; }
  input, select { width:100%; background:#12161f; color:var(--ink); border:1px solid #394660; border-radius:8px; padding:8px; font-size:13px; }
  pre { background:#0e121a; border:1px solid #2b354a; border-radius:8px; padding:10px; font-size:11px; overflow:auto; color:#b8f2d0; }
  .hint { font-size:12px; color:var(--muted); line-height:1.45; }
</style>
</head>
<body>
<div class="wrap">
  <div class="camera">
    <canvas id="lcd" width="320" height="240"></canvas>
    <div class="controls">
      <button class="primary" id="btnShutter">Shutter (Space)</button>
      <button id="btnPeek">Peek (Right)</button>
      <button id="btnUp">Prev (Up)</button>
      <button id="btnDown">Next (Down)</button>
      <button id="btnLeft">HUD (Left)</button>
      <button id="btnMenu">Menu (M)</button>
      <button id="btnBoard">Quest Board (B)</button>
      <button id="btnParent">Hold 3s: Parent Lock</button>
    </div>
  </div>
  <div class="panel">
    <h1>FieldCam CFW Studio</h1>
    <p class="hint">Live 320×240 simulator running real compiled <code>ASSETS.PAK</code> + <code>QUESTS.TXT</code>. Customize identity &amp; modes here without recompiling firmware.</p>
    <h2>Parent Settings (Live)</h2>
    <label>Kid / Owner Name (blank = FIELD CAM)</label>
    <input id="ownerInput" maxlength="12" placeholder="e.g. ALEX" />
    <label>Camera Mode</label>
    <select id="modeSelect">
      <option value="EXPLORER">EXPLORER (Instant Viewfinder + Quest HUD)</option>
      <option value="POINT_AND_SHOOT">POINT &amp; SHOOT (Pure Clean Viewfinder)</option>
      <option value="FILM_ROLL">FILM ROLL (24-Shot Screen-Free Roll)</option>
      <option value="STOCK_MENU">MENU (4-Icon Ribbon)</option>
    </select>
    <label>Games Gatekeeper Policy</label>
    <select id="gamesSelect">
      <option value="QUEST_REWARD">QUEST_REWARD (5 Stars Unlocks Arcade)</option>
      <option value="HIDDEN_HOLD">HIDDEN_HOLD (3s Parent Hold Only)</option>
      <option value="LOCKED_OFF">LOCKED_OFF (Disabled)</option>
      <option value="OPEN">OPEN (Visible on Menu)</option>
    </select>
    <label>Active Quest Pack</label>
    <select id="packSelect"></select>
    <div style="margin-top:10px;display:flex;gap:8px;">
      <button id="btnReset" style="flex:1;">Reset Quest</button>
      <button id="btnBoot" style="flex:1;">Reboot Splash</button>
    </div>
    <h2>Generated /EXPLORER/CONFIG.TXT</h2>
    <pre id="configPreview"></pre>
  </div>
</div>
<script>
const DATA = __PAYLOAD_JSON__;
const canvas = document.getElementById('lcd');
const ctx = canvas.getContext('2d');
const pal = DATA.pak.palette;

function decodeB64(b64) {
  const bin = atob(b64);
  const arr = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) arr[i] = bin.charCodeAt(i);
  return arr;
}
for (const k of Object.keys(DATA.pak.sprites)) {
  DATA.pak.sprites[k].buf24 = decodeB64(DATA.pak.sprites[k].px24);
  DATA.pak.sprites[k].buf64 = decodeB64(DATA.pak.sprites[k].px64);
}

const state = {
  screen: 'BOOT', // BOOT | VIEWFINDER | MENU | BOARD | PARENT
  bootUntil: performance.now() + 1200,
  owner: '',
  mode: 'EXPLORER',
  games: 'QUEST_REWARD',
  packIdx: 0,
  targetIdx: 0,
  stars: 0,
  filmCount: 0,
  filmLimit: 24,
  hudEnabled: true,
  peekUntil: 0,
  toastUntil: 0,
  holdStart: 0,
  thumbs: {},
};

const packSel = document.getElementById('packSelect');
DATA.quests.forEach((p, idx) => {
  const opt = document.createElement('option');
  opt.value = idx;
  opt.textContent = p.name;
  packSel.appendChild(opt);
});

function updateConfigPreview() {
  const lines = [
    state.owner ? `OWNER=${state.owner}` : '# OWNER= (default FIELD CAM)',
    `MODE=${state.mode}`,
    `GAMES=${state.games}`,
    'PHOTO_RES=NATIVE_VGA',
    'SOUND=SOFT',
    'LOOK=NATURAL',
    `FILM_ROLL_LIMIT=${state.filmLimit}`,
  ];
  document.getElementById('configPreview').textContent = lines.join('\\n');
}

function beep(freq, dur) {
  try {
    const ac = new (window.AudioContext || window.webkitAudioContext)();
    const o = ac.createOscillator();
    const g = ac.createGain();
    o.type = 'triangle';
    o.frequency.value = freq;
    g.gain.setValueAtTime(0.08, ac.currentTime);
    g.gain.exponentialRampToValueAtTime(0.001, ac.currentTime + dur);
    o.connect(g); g.connect(ac.destination);
    o.start(); o.stop(ac.currentTime + dur);
  } catch (_) {}
}

function drawSprite(buf, size, dx, dy, silhouette=false) {
  const img = ctx.createImageData(size, size);
  for (let i = 0; i < size * size; i++) {
    const idx = buf[i];
    if (idx === 0) continue;
    const rgb = silhouette ? [95, 108, 128] : pal[idx];
    img.data[i * 4] = rgb[0];
    img.data[i * 4 + 1] = rgb[1];
    img.data[i * 4 + 2] = rgb[2];
    img.data[i * 4 + 3] = 255;
  }
  const tmp = document.createElement('canvas');
  tmp.width = size; tmp.height = size;
  tmp.getContext('2d').putImageData(img, 0, 0);
  ctx.drawImage(tmp, dx, dy);
}

function drawSimulatedScene(t) {
  const g = ctx.createLinearGradient(0, 0, 0, 240);
  g.addColorStop(0, '#6bb8f0');
  g.addColorStop(0.55, '#a8dbf7');
  g.addColorStop(0.56, '#4fa358');
  g.addColorStop(1, '#2f6d38');
  ctx.fillStyle = g;
  ctx.fillRect(0, 0, 320, 240);
  // Subtle drifting cloud + backyard bush
  const cx = ((t * 0.015) % 380) - 40;
  ctx.fillStyle = 'rgba(255,255,255,0.85)';
  ctx.beginPath(); ctx.arc(cx, 62, 18, 0, Math.PI*2); ctx.arc(cx+18, 58, 22, 0, Math.PI*2); ctx.arc(cx+38, 63, 16, 0, Math.PI*2); ctx.fill();
  ctx.fillStyle = '#24592c';
  ctx.beginPath(); ctx.arc(60, 155, 42, 0, Math.PI*2); ctx.arc(265, 162, 48, 0, Math.PI*2); ctx.fill();
}

function bootTitle() {
  return state.owner ? `${state.owner}'S CAM` : 'FIELD CAM';
}

function render(now) {
  if (state.screen === 'BOOT' && now >= state.bootUntil) {
    state.screen = state.mode === 'STOCK_MENU' ? 'MENU' : 'VIEWFINDER';
  }
  ctx.clearRect(0, 0, 320, 240);

  if (state.screen === 'BOOT') {
    ctx.fillStyle = '#141923';
    ctx.fillRect(0, 0, 320, 240);
    ctx.strokeStyle = '#f5c542'; ctx.lineWidth = 3;
    ctx.strokeRect(16, 16, 288, 208);
    ctx.fillStyle = '#f5c542'; ctx.font = 'bold 24px monospace'; ctx.textAlign = 'center';
    ctx.fillText(bootTitle(), 160, 112);
    ctx.fillStyle = '#9aa5b8'; ctx.font = '12px monospace';
    ctx.fillText(`MODE: ${state.mode}`, 160, 142);
  } else if (state.screen === 'VIEWFINDER') {
    drawSimulatedScene(now);
    const pack = DATA.quests[state.packIdx];
    const target = pack.items[state.targetIdx];
    const sp = DATA.pak.sprites[target.spriteId];

    if (state.mode === 'FILM_ROLL') {
      ctx.fillStyle = 'rgba(20,24,33,0.85)';
      ctx.fillRect(0, 0, 320, 26);
      ctx.fillStyle = '#f5c542'; ctx.font = 'bold 13px monospace'; ctx.textAlign = 'left';
      ctx.fillText(`FILM ROLL: ${state.filmCount}/${state.filmLimit}`, 10, 18);
    } else if (state.mode === 'EXPLORER' && state.hudEnabled) {
      // Corner rangefinder brackets (~85% open)
      ctx.fillStyle = 'rgba(255,255,255,0.85)';
      [[12,36,16,2],[12,36,2,16],[292,36,16,2],[306,36,2,16],
       [12,226,16,2],[12,212,2,16],[292,226,16,2],[306,212,2,16]].forEach(r => ctx.fillRect(...r));
      // Compact 28px top bar
      ctx.fillStyle = 'rgba(20,24,33,0.9)';
      ctx.fillRect(0, 0, 320, 28);
      drawSprite(sp.buf24, 24, 6, 2);
      ctx.fillStyle = '#ffffff'; ctx.font = 'bold 14px monospace'; ctx.textAlign = 'left';
      ctx.fillText(target.label, 36, 19);
      // 5 progress stars
      for (let i = 0; i < 5; i++) {
        ctx.fillStyle = (state.stars & (1 << i)) ? '#f5c542' : '#5d6d7e';
        ctx.font = '16px sans-serif';
        ctx.fillText((state.stars & (1 << i)) ? '★' : '○', 214 + i * 20, 20);
      }
      // 2s Peek Card
      if (now < state.peekUntil) {
        ctx.fillStyle = 'rgba(20,24,33,0.95)';
        ctx.fillRect(104, 60, 112, 118);
        ctx.strokeStyle = target.swatch; ctx.lineWidth = 3;
        ctx.strokeRect(104, 60, 112, 118);
        drawSprite(sp.buf64, 64, 128, 70);
        ctx.fillStyle = '#ffffff'; ctx.font = 'bold 18px monospace'; ctx.textAlign = 'center';
        ctx.fillText(target.label, 160, 164);
      }
      // 1.5s GOT IT! toast
      if (now < state.toastUntil) {
        ctx.fillStyle = '#2ecc71';
        ctx.fillRect(96, 192, 128, 28);
        ctx.fillStyle = '#12161f'; ctx.font = 'bold 15px monospace'; ctx.textAlign = 'center';
        ctx.fillText('GOT IT! ★', 160, 211);
      }
    }
  } else if (state.screen === 'BOARD') {
    const pack = DATA.quests[state.packIdx];
    ctx.fillStyle = '#141923'; ctx.fillRect(0, 0, 320, 240);
    ctx.fillStyle = '#f5c542'; ctx.font = 'bold 13px monospace'; ctx.textAlign = 'left';
    ctx.fillText(`${bootTitle()} • ${pack.name}`, 12, 20);
    for (let i = 0; i < 6; i++) {
      const col = i % 3, row = Math.floor(i / 3);
      const x = 14 + col * 100, y = 32 + row * 100;
      if (i < 5) {
        const it = pack.items[i];
        const done = (state.stars & (1 << i)) !== 0;
        ctx.fillStyle = done ? '#1f2b22' : '#1b2130';
        ctx.fillRect(x, y, 92, 90);
        ctx.strokeStyle = done ? '#f5c542' : '#3a465e'; ctx.lineWidth = 2;
        ctx.strokeRect(x, y, 92, 90);
        drawSprite(DATA.pak.sprites[it.spriteId].buf64, 64, x + 14, y + 4, !done);
        ctx.fillStyle = done ? '#f5c542' : '#9aa5b8'; ctx.font = 'bold 11px monospace'; ctx.textAlign = 'center';
        ctx.fillText(it.label, x + 46, y + 83);
      } else {
        const allDone = state.stars === 0x1F;
        ctx.fillStyle = allDone ? '#3a2f12' : '#1b2130';
        ctx.fillRect(x, y, 92, 90);
        ctx.strokeStyle = allDone ? '#f5c542' : '#3a465e'; ctx.lineWidth = 2;
        ctx.strokeRect(x, y, 92, 90);
        ctx.fillStyle = '#f5c542'; ctx.font = 'bold 12px monospace'; ctx.textAlign = 'center';
        ctx.fillText(allDone && state.games === 'QUEST_REWARD' ? 'ARCADE' : 'STARS', x + 46, y + 40);
        ctx.fillText(allDone && state.games === 'QUEST_REWARD' ? 'UNLOCKED!' : `${state.stars.toString(2).replace(/0/g,'').length}/5 ★`, x + 46, y + 60);
      }
    }
  } else if (state.screen === 'MENU') {
    ctx.fillStyle = '#141923'; ctx.fillRect(0, 0, 320, 240);
    ctx.fillStyle = '#f5c542'; ctx.font = 'bold 14px monospace'; ctx.textAlign = 'center';
    ctx.fillText(bootTitle(), 160, 34);
    const items = ['SHOOT', 'QUEST', 'ALBUM', 'MUSIC'];
    if (state.games === 'OPEN' || (state.games === 'QUEST_REWARD' && state.stars === 0x1F)) {
      items.push('ARCADE ★');
    }
    items.forEach((lbl, i) => {
      const x = 18 + (i % 4) * 74, y = i < 4 ? 76 : 148;
      ctx.fillStyle = '#242f45'; ctx.fillRect(x, y, 66, 56);
      ctx.strokeStyle = '#f5c542'; ctx.strokeRect(x, y, 66, 56);
      ctx.fillStyle = '#fff'; ctx.font = 'bold 11px monospace';
      ctx.fillText(lbl, x + 33, y + 33);
    });
    ctx.fillStyle = '#7f8ea8'; ctx.font = '10px monospace';
    ctx.fillText('Hold Shutter 3s for Parent Settings', 160, 224);
  } else if (state.screen === 'PARENT') {
    ctx.fillStyle = '#1a1626'; ctx.fillRect(0, 0, 320, 240);
    ctx.fillStyle = '#f5c542'; ctx.font = 'bold 14px monospace'; ctx.textAlign = 'left';
    ctx.fillText('PARENT SETTINGS (UNLOCKED)', 14, 24);
    ctx.fillStyle = '#fff'; ctx.font = '12px monospace';
    ctx.fillText(`OWNER : ${state.owner || '(FIELD CAM)'}`, 18, 58);
    ctx.fillText(`MODE  : ${state.mode}`, 18, 82);
    ctx.fillText(`GAMES : ${state.games}`, 18, 106);
    ctx.fillText(`PHOTO : NATIVE 640x480`, 18, 130);
    ctx.fillText(`SOUND : SOFT SHUTTER`, 18, 154);
    ctx.fillStyle = '#2ecc71';
    ctx.fillText('Use right panel or press Menu to exit', 18, 214);
  }

  // Parent hold progress ring
  if (state.holdStart > 0) {
    const elapsed = now - state.holdStart;
    if (elapsed >= 3000) {
      state.holdStart = 0;
      state.screen = 'PARENT';
      beep(880, 0.15);
    } else if (elapsed > 600) {
      const pct = (elapsed - 600) / 2400;
      ctx.fillStyle = 'rgba(0,0,0,0.6)'; ctx.fillRect(80, 210, 160, 14);
      ctx.fillStyle = '#f5c542'; ctx.fillRect(82, 212, Math.floor(156 * pct), 10);
    }
  }
  requestAnimationFrame(render);
}

document.getElementById('btnShutter').onclick = () => {
  if (state.screen !== 'VIEWFINDER') { state.screen = 'VIEWFINDER'; return; }
  beep(520, 0.07);
  if (state.mode === 'FILM_ROLL') {
    if (state.filmCount < state.filmLimit) state.filmCount++;
    return;
  }
  if (state.mode === 'EXPLORER') {
    state.stars |= (1 << state.targetIdx);
    state.toastUntil = performance.now() + 1500;
    if (state.stars === 0x1F) beep(987, 0.22);
    for (let s = 1; s <= 5; s++) {
      const cand = (state.targetIdx + s) % 5;
      if (!(state.stars & (1 << cand))) { state.targetIdx = cand; break; }
    }
  }
};
document.getElementById('btnPeek').onclick = () => {
  state.screen = 'VIEWFINDER';
  state.peekUntil = performance.now() + 2000;
  beep(660, 0.05);
};
document.getElementById('btnUp').onclick = () => { state.targetIdx = (state.targetIdx + 4) % 5; };
document.getElementById('btnDown').onclick = () => { state.targetIdx = (state.targetIdx + 1) % 5; };
document.getElementById('btnLeft').onclick = () => { state.hudEnabled = !state.hudEnabled; };
document.getElementById('btnMenu').onclick = () => { state.screen = state.screen === 'MENU' ? 'VIEWFINDER' : 'MENU'; };
document.getElementById('btnBoard').onclick = () => { state.screen = state.screen === 'BOARD' ? 'VIEWFINDER' : 'BOARD'; };

const btnParent = document.getElementById('btnParent');
btnParent.onmousedown = () => { state.holdStart = performance.now(); };
btnParent.onmouseup = btnParent.onmouseleave = () => { state.holdStart = 0; };

document.getElementById('ownerInput').oninput = (e) => {
  state.owner = e.target.value.toUpperCase().replace(/[^A-Z0-9 '-]/g, '').slice(0, 12);
  e.target.value = state.owner;
  updateConfigPreview();
};
document.getElementById('modeSelect').onchange = (e) => { state.mode = e.target.value; updateConfigPreview(); };
document.getElementById('gamesSelect').onchange = (e) => { state.games = e.target.value; updateConfigPreview(); };
packSel.onchange = (e) => { state.packIdx = Number(e.target.value); state.stars = 0; state.targetIdx = 0; };
document.getElementById('btnReset').onclick = () => { state.stars = 0; state.filmCount = 0; state.targetIdx = 0; };
document.getElementById('btnBoot').onclick = () => { state.screen = 'BOOT'; state.bootUntil = performance.now() + 1200; };

window.addEventListener('keydown', (e) => {
  if (document.activeElement.tagName === 'INPUT') return;
  if (e.code === 'Space') { e.preventDefault(); document.getElementById('btnShutter').click(); }
  if (e.code === 'ArrowRight') document.getElementById('btnPeek').click();
  if (e.code === 'ArrowUp') document.getElementById('btnUp').click();
  if (e.code === 'ArrowDown') document.getElementById('btnDown').click();
  if (e.code === 'ArrowLeft') document.getElementById('btnLeft').click();
  if (e.key === 'm' || e.key === 'M') document.getElementById('btnMenu').click();
  if (e.key === 'b' || e.key === 'B') document.getElementById('btnBoard').click();
});

updateConfigPreview();
requestAnimationFrame(render);
</script>
</body>
</html>
"""


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Generate FieldCam CFW Studio HTML simulator")
    parser.add_argument("--pak", type=Path, required=True)
    parser.add_argument("--quests", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args(argv)

    payload = {
        "pak": load_pak(args.pak),
        "quests": load_quests(args.quests),
    }
    html = HTML_TEMPLATE.replace("__PAYLOAD_JSON__", json.dumps(payload))
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(html, encoding="utf-8")
    print(f"Built interactive simulator: {args.out} ({len(html):,} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
