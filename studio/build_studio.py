#!/usr/bin/env python3
"""Build the offline 320x240 FieldCam Studio preview with the camera's clue catalogue."""

from __future__ import annotations

import argparse
import base64
import json
from pathlib import Path


def encode_png_data_uri(path: Path) -> str:
    b64 = base64.b64encode(path.read_bytes()).decode("ascii")
    mime = "image/jpeg" if path.suffix.lower() in (".jpg", ".jpeg") else "image/png"
    return f"data:{mime};base64,{b64}"


def load_menu_icons(menu_dir: Path | None) -> dict[str, str]:
    icons: dict[str, str] = {}
    if not menu_dir or not menu_dir.is_dir():
        return icons
    file_map = {
        "shoot": "shoot",
        "video": "video_camcorder",
        "quest": "quest",
        "album": "album",
        "music": "music",
        "arcade": "arcade",
        "settings": "settings",
    }
    for key, stem in file_map.items():
        for ext in (".png", ".jpg", ".jpeg"):
            p = menu_dir / f"{stem}{ext}"
            if p.is_file():
                icons[key] = encode_png_data_uri(p)
                break
    return icons


def load_frame_overlays(frames_dir: Path | None) -> dict[str, str]:
    frames: dict[str, str] = {}
    if not frames_dir or not frames_dir.is_dir():
        return frames
    mapping = {
        "POLAROID": "01_polaroid",
        "FIELD_JOURNAL": "02_field_journal",
        "BOTANICAL": "03_botanical",
        "SPACE_VISOR": "04_space_visor",
        "COMIC_STRIP": "05_comic_strip",
    }
    for key, stem in mapping.items():
        for ext in (".png", ".jpg", ".jpeg"):
            p = frames_dir / f"{stem}{ext}"
            if p.is_file():
                frames[key] = encode_png_data_uri(p)
                break
    return frames


def load_card_images(cards_dir: Path | None) -> tuple[dict[str, str], dict[str, str]]:
    """Deduplicate card URIs (saves ~1.45 MB): store once by ID + tiny label->ID alias map."""
    cards: dict[str, str] = {}
    aliases: dict[str, str] = {}
    if not cards_dir or not cards_dir.is_dir():
        return cards, aliases
    for p in sorted(cards_dir.iterdir()):
        if not p.is_file() or p.suffix.lower() not in (".png", ".jpg", ".jpeg"):
            continue
        parts = p.stem.split("_", 1)
        uri = encode_png_data_uri(p)
        key = str(int(parts[0])) if parts[0].isdigit() else p.stem.upper()
        cards[key] = uri
        aliases[parts[-1].upper()] = key
    return cards, aliases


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
            cur["items"].append(
                {
                    "dexId": int(sid),
                    "spriteId": str(int(sid)),
                    "label": label,
                    "swatch": "#" + swatch,
                }
            )
    return packs


HTML_TEMPLATE = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width,initial-scale=1" />
<title>FieldCam CFW Studio — 320×240 Simulator</title>
<style>
  :root { --bg:#0f141d; --panel:#18202e; --ink:#f6f4ee; --muted:#9aa6ba; --gold:#f5c542; --cream:#f8f5ec; --green:#2ecc71; }
  * { box-sizing:border-box; }
  body { margin:0; font-family:system-ui,-apple-system,sans-serif; background:var(--bg); color:var(--ink); display:flex; justify-content:center; padding:24px; }
  .wrap { max-width:1020px; width:100%; display:grid; grid-template-columns:auto 320px; gap:24px; align-items:start; }
  .camera { background:linear-gradient(145deg,#2a3447,#1c2331); padding:22px; border-radius:28px; border:2px solid #3c4a66; box-shadow:0 24px 60px rgba(0,0,0,.5); }
  .bezel { background:#0b0e14; padding:10px; border-radius:14px; border:2px solid #394660; }
  canvas { width:640px; height:480px; border-radius:6px; background:#000; display:block; }
  .controls { display:flex; flex-wrap:wrap; gap:8px; margin-top:14px; justify-content:center; }
  button { background:#2d3952; color:var(--ink); border:1px solid #485b80; border-radius:10px; padding:9px 13px; font-weight:600; font-size:13px; cursor:pointer; user-select:none; }
  button:hover { background:#3c4d6e; }
  button.primary { background:var(--gold); color:#151821; border-color:#ffe07d; }
  .panel { background:var(--panel); border:1px solid #2c384f; border-radius:18px; padding:18px; }
  h1 { font-size:18px; margin:0 0 6px; letter-spacing:-0.01em; }
  h2 { font-size:12px; text-transform:uppercase; letter-spacing:.08em; color:var(--muted); margin:16px 0 8px; }
  label { display:block; font-size:12px; color:var(--muted); margin:8px 0 4px; }
  input, select { width:100%; background:#101622; color:var(--ink); border:1px solid #354461; border-radius:8px; padding:8px; font-size:13px; }
  .toggle-row { display:flex; align-items:center; gap:8px; margin-top:10px; font-size:12px; color:var(--ink); }
  .toggle-row input { width:auto; }
  pre { background:#0d111a; border:1px solid #28334a; border-radius:8px; padding:10px; font-size:11px; overflow:auto; color:#b8f2d0; margin:6px 0 0; }
  .hint { font-size:12px; color:var(--muted); line-height:1.45; margin:0; }
</style>
</head>
<body>
<div class="wrap">
  <div class="camera">
    <div class="bezel">
      <canvas id="lcd" width="320" height="240"></canvas>
    </div>
    <div class="controls">
      <button class="primary" id="btnShutter">Shutter (Space)</button>
      <button id="btnPeek">Peek Card (Right)</button>
      <button id="btnUp">Prev (Up)</button>
      <button id="btnDown">Next (Down)</button>
      <button id="btnLeft">HUD (Left)</button>
      <button id="btnMenu">Menu (M)</button>
      <button id="btnDex">Field Dex (B)</button>
      <button id="btnParent">Hold 3s: Parent Settings</button>
    </div>
  </div>
  <div class="panel">
    <h1>FieldCam CFW Studio</h1>
    <p class="hint">320×240 simulator running the Field Dex collection model, tactile illustrated menu, real SD picture cards, and live Parent Settings.</p>
    <h2>Parent Settings (Live)</h2>
    <label>Kid / Owner Name (blank = FIELD CAM)</label>
    <input id="ownerInput" maxlength="12" placeholder="e.g. ALEX" />
    <label>Camera Mode</label>
    <select id="modeSelect">
      <option value="POINT_AND_SHOOT">POINT &amp; SHOOT (Pure Clean Viewfinder)</option>
      <option value="FILM_ROLL">FILM ROLL (24-Shot Screen-Free Roll)</option>
    </select>
    <label>Games Policy (Parent-Controlled)</label>
    <select id="gamesSelect">
      <option value="HIDDEN_HOLD">HIDDEN_HOLD (3s Parent Hold)</option>
      <option value="LOCKED_OFF">LOCKED_OFF (Disabled)</option>
      <option value="OPEN">OPEN (Settings shortcut)</option>
    </select>
    <label>Photo size</label>
    <select id="sizeSelect">
      <option value="NATIVE_VGA">Native 640×480</option>
      <option value="CLEAN_2X">2× enlarged 1280×960</option>
    </select>
    <label>Preview style</label>
    <select id="styleSelect">
      <option value="NATURAL">NATURAL</option>
      <option value="SUNNY_FILM">SUNNY FILM (Warm Kodak)</option>
      <option value="COMIC_POP">COMIC POP (Storybook)</option>
      <option value="GAME_BOY">GAME BOY (Retro Olive)</option>
      <option value="NOIR_BW">NOIR B&amp;W (High Contrast)</option>
      <option value="CYANOTYPE">CYANOTYPE (Explorer Blue)</option>
    </select>
    <label>Preview frame</label>
    <select id="frameSelect">
      <option value="NONE">NONE (Clean Borderless)</option>
      <option value="POLAROID">POLAROID (Warm Cream)</option>
      <option value="FIELD_JOURNAL">FIELD JOURNAL (Brass &amp; Compass)</option>
      <option value="BOTANICAL">BOTANICAL (Storybook Leaves)</option>
      <option value="SPACE_VISOR">SPACE VISOR (Astronaut HUD)</option>
      <option value="COMIC_STRIP">COMIC STRIP (Bold Panel)</option>
    </select>
    <label>Field Dex</label>
    <select id="packSelect"></select>
    <label class="toggle-row">
      <input type="checkbox" id="sdCardsToggle" checked />
      <span>SD card pictures</span>
    </label>
    <div style="margin-top:12px;display:flex;gap:8px;">
      <button id="btnReset" style="flex:1;">Reset Field Dex</button>
      <button id="btnBoot" style="flex:1;">Reboot Splash</button>
    </div>
    <h2>/EXPLORER/CONFIG.TXT</h2>
    <pre id="configPreview"></pre>
  </div>
</div>
<script>
const DATA = __PAYLOAD_JSON__;
const canvas = document.getElementById('lcd');
const ctx = canvas.getContext('2d');

const menuImgs = {};
for (const [k, uri] of Object.entries(DATA.menuIcons || {})) {
  const im = new Image(); im.src = uri; menuImgs[k] = im;
}
const cardImgs = {};
for (const [k, uri] of Object.entries(DATA.cardImages || {})) {
  const im = new Image(); im.src = uri; cardImgs[k] = im;
}
const frameImgs = {};
for (const [k, uri] of Object.entries(DATA.frameOverlays || {})) {
  const im = new Image(); im.src = uri; frameImgs[k] = im;
}

const state = {
  screen: 'BOOT', // BOOT | VIEWFINDER | MENU | DEX | PARENT
  bootUntil: performance.now() + 1100,
  owner: '',
  mode: 'POINT_AND_SHOOT',
  size: 'NATIVE_VGA',
  hunting: false,
  games: 'HIDDEN_HOLD',
  style: 'NATURAL',
  frame: 'NONE',
  packIdx: DATA.quests.length >= 24 ? -1 : 0,
  targetIdx: 0,
  menuSel: 0,
  sdHasCards: true,
  caught: {}, // dexId -> { thumb }
  filmCount: 0,
  filmLimit: 24,
  hudEnabled: true,
  peekUntil: 0,
  toastUntil: 0,
  toastText: '',
  holdStart: 0,
};

const packSel = document.getElementById('packSelect');
const catalogue = DATA.quests.slice(0, 24).flatMap(p => p.items);
if (state.packIdx === -1) packSel.add(new Option('THIS WEEK', '-1'));
DATA.quests.forEach((p, idx) => {
  const opt = document.createElement('option');
  opt.value = idx;
  opt.textContent = p.name;
  packSel.appendChild(opt);
});

function weekNumber(now = new Date()) {
  const midnight = Date.UTC(now.getFullYear(), now.getMonth(), now.getDate());
  return Math.floor(((midnight - Date.UTC(2000, 0, 1)) / 86400000 + 5) / 7);
}
function activePack() {
  if (state.packIdx !== -1) return DATA.quests[state.packIdx];
  const week = weekNumber();
  return { name: 'THIS WEEK', items: [0,5,8,12,16].map((offset, i) =>
    DATA.quests[(week * 7 + offset) % 24].items[i]) };
}
function discovery(item) {
  const entry = state.caught[item.dexId];
  return state.packIdx === -1 && entry?.week !== weekNumber() ? null : entry;
}
function totalDexItems() { return catalogue.length; }
function caughtCount() { return catalogue.filter(it => state.caught[it.dexId]).length; }
function bootTitle() {
  return state.owner ? `${state.owner}'S CAM` : 'FIELD CAM';
}
function getCardImage(item) {
  if (!state.sdHasCards) return null;
  const aliasKey = (DATA.cardAliases || {})[item.label];
  const img = cardImgs[item.spriteId] || (aliasKey ? cardImgs[aliasKey] : null);
  return (img && img.complete && img.naturalWidth > 0) ? img : null;
}

function roundRect(x, y, w, h, r) {
  ctx.beginPath();
  ctx.moveTo(x + r, y);
  ctx.arcTo(x + w, y, x + w, y + h, r);
  ctx.arcTo(x + w, y + h, x, y + h, r);
  ctx.arcTo(x, y + h, x, y, r);
  ctx.arcTo(x, y, x + w, y, r);
  ctx.closePath();
}

function updateConfigPreview() {
  const lines = [
    state.owner ? `OWNER=${state.owner}` : '# OWNER= (default FIELD CAM)',
    `MODE=${state.mode}`,
    `GAMES=${state.games}`,
    `PHOTO_RES=${state.size}`,
    'SOUND=SOFT',
    `STYLE=${state.style}`,
    `FRAME=${state.frame}`,
    `FILM_ROLL_LIMIT=${state.filmLimit}`,
  ];
  document.getElementById('configPreview').textContent = lines.join('\\n');
}

let sharedAudioCtx = null;
function beep(freq, dur) {
  try {
    if (!sharedAudioCtx) sharedAudioCtx = new (window.AudioContext || window.webkitAudioContext)();
    const ac = sharedAudioCtx;
    const o = ac.createOscillator();
    const g = ac.createGain();
    o.type = 'triangle';
    o.frequency.value = freq;
    g.gain.setValueAtTime(0.07, ac.currentTime);
    g.gain.exponentialRampToValueAtTime(0.001, ac.currentTime + dur);
    o.connect(g); g.connect(ac.destination);
    o.start(); o.stop(ac.currentTime + dur);
  } catch (_) {}
}

function styleFilterCss(style) {
  switch (style) {
    case 'SUNNY_FILM': return 'sepia(0.28) saturate(1.35) contrast(1.06) brightness(1.04)';
    case 'COMIC_POP':  return 'saturate(1.65) contrast(1.22)';
    case 'GAME_BOY':   return 'grayscale(1) sepia(0.85) hue-rotate(42deg) saturate(1.4) contrast(1.35)';
    case 'NOIR_BW':    return 'grayscale(1) contrast(1.45)';
    case 'CYANOTYPE':  return 'grayscale(1) sepia(1) hue-rotate(175deg) saturate(2.2) contrast(1.15)';
    default:           return 'none';
  }
}

function drawSimulatedScene(t) {
  ctx.save();
  ctx.filter = styleFilterCss(state.style);
  const g = ctx.createLinearGradient(0, 0, 0, 240);
  g.addColorStop(0, '#6bb8f0');
  g.addColorStop(0.55, '#b6e2fa');
  g.addColorStop(0.56, '#57ab60');
  g.addColorStop(1, '#2f6d38');
  ctx.fillStyle = g;
  ctx.fillRect(0, 0, 320, 240);
  const cx = ((t * 0.014) % 380) - 40;
  ctx.fillStyle = 'rgba(255,255,255,0.9)';
  ctx.beginPath(); ctx.arc(cx, 62, 18, 0, Math.PI*2); ctx.arc(cx+18, 56, 22, 0, Math.PI*2); ctx.arc(cx+38, 63, 16, 0, Math.PI*2); ctx.fill();
  ctx.fillStyle = '#255c2e';
  ctx.beginPath(); ctx.arc(58, 162, 46, 0, Math.PI*2); ctx.arc(266, 168, 50, 0, Math.PI*2); ctx.fill();
  ctx.restore();
  // Overlay selected 30x photo frame if active
  if (state.frame !== 'NONE') {
    const fImg = frameImgs[state.frame];
    if (fImg && fImg.complete && fImg.naturalWidth > 0) {
      ctx.drawImage(fImg, 0, 0, 320, 240);
    }
  }
}

function drawMenuTile(x, y, w, h, key, label, selected) {
  roundRect(x, y, w, h, 12);
  ctx.fillStyle = selected ? '#f8f5ec' : '#1e2738';
  ctx.fill();
  ctx.lineWidth = selected ? 3 : 1.5;
  ctx.strokeStyle = selected ? '#f5c542' : '#33425c';
  ctx.stroke();

  const img = menuImgs[key];
  if (img && img.complete && img.naturalWidth > 0) {
    ctx.drawImage(img, x + (w - 46) / 2, y + 8, 46, 46);
  } else {
    // Clean geometric icon glyph only if menu PNG hasn't been generated yet
    ctx.fillStyle = selected ? '#18202e' : '#f5c542';
    ctx.beginPath(); ctx.arc(x + w / 2, y + 31, 16, 0, Math.PI * 2); ctx.fill();
  }
  ctx.fillStyle = selected ? '#151b26' : '#f0eee8';
  ctx.font = 'bold 11px system-ui, sans-serif';
  ctx.textAlign = 'center';
  ctx.fillText(label, x + w / 2, y + h - 10);
}

function render(now) {
  if (state.screen === 'BOOT' && now >= state.bootUntil) {
    state.hunting = false; state.screen = 'MENU';
  }
  ctx.clearRect(0, 0, 320, 240);

  if (state.screen === 'BOOT') {
    ctx.fillStyle = '#151b26'; ctx.fillRect(0, 0, 320, 240);
    roundRect(18, 18, 284, 204, 16);
    ctx.strokeStyle = '#f5c542'; ctx.lineWidth = 2.5; ctx.stroke();
    ctx.fillStyle = '#f8f5ec'; ctx.font = 'bold 24px system-ui, sans-serif'; ctx.textAlign = 'center';
    ctx.fillText(bootTitle(), 160, 114);
    ctx.fillStyle = '#f5c542'; ctx.font = 'bold 11px monospace';
    ctx.fillText(`FIELD DEX • ${caughtCount()}/${totalDexItems()} DISCOVERED`, 160, 144);
  } else if (state.screen === 'VIEWFINDER') {
    drawSimulatedScene(now);
    const pack = activePack();
    const target = pack.items[state.targetIdx];
    const cardImg = getCardImage(target);

    if (!state.hunting && state.mode === 'FILM_ROLL') {
      ctx.fillStyle = 'rgba(18,22,31,0.88)'; ctx.fillRect(0, 0, 320, 28);
      ctx.fillStyle = '#f5c542'; ctx.font = 'bold 12px monospace'; ctx.textAlign = 'left';
      ctx.fillText(`FILM ROLL  ${String(state.filmCount).padStart(2,'0')} / ${state.filmLimit}`, 12, 18);
    } else if (state.hunting && state.hudEnabled) {
      // Corner rangefinder brackets (~85% unobstructed live scene)
      ctx.fillStyle = 'rgba(255,255,255,0.88)';
      [[12,38,14,2],[12,38,2,14],[294,38,14,2],[306,38,2,14],
       [12,226,14,2],[12,214,2,14],[294,226,14,2],[306,214,2,14]].forEach(r => ctx.fillRect(...r));
      // Compact 30px top bar
      ctx.fillStyle = 'rgba(18,22,31,0.92)'; ctx.fillRect(0, 0, 320, 30);
      let labelX = 10;
      if (cardImg) {
        roundRect(6, 3, 24, 24, 5);
        ctx.save(); ctx.clip(); ctx.drawImage(cardImg, 6, 3, 24, 24); ctx.restore();
        labelX = 36;
      } else {
        // No SD photo -> clean color dot only, no ugly placeholder art
        ctx.fillStyle = target.swatch;
        ctx.beginPath(); ctx.arc(16, 15, 7, 0, Math.PI * 2); ctx.fill();
        labelX = 29;
      }
      ctx.fillStyle = '#f8f5ec'; ctx.font = 'bold 13px system-ui, sans-serif'; ctx.textAlign = 'left';
      ctx.fillText(`#${String(target.dexId).padStart(2,'0')} ${target.label}`, labelX, 19);

      // Progress for the selected hunt
      for (let i = 0; i < pack.items.length; i++) {
        const isCaught = Boolean(discovery(pack.items[i]));
        const isActive = i === state.targetIdx;
        ctx.beginPath();
        for (let j = 0; j < 10; j++) {
          const r = j % 2 ? 3.5 : 8, angle = j * Math.PI / 5 - Math.PI / 2;
          ctx.lineTo(226 + i * 19 + r * Math.cos(angle), 15 + r * Math.sin(angle));
        }
        ctx.closePath();
        ctx.fillStyle = isCaught ? '#f5c542' : '#3a475e';
        ctx.fill();
        if (isActive) { ctx.strokeStyle = '#ffffff'; ctx.lineWidth = 1.5; ctx.stroke(); }
      }

      // 2s Peek Card (real picture-book/photo card if on SD; clean label card if absent)
      if (now < state.peekUntil) {
        if (cardImg) {
          roundRect(96, 48, 128, 144, 14);
          ctx.fillStyle = '#f8f5ec'; ctx.fill();
          ctx.strokeStyle = target.swatch; ctx.lineWidth = 3; ctx.stroke();
          roundRect(108, 58, 104, 96, 8);
          ctx.save(); ctx.clip(); ctx.drawImage(cardImg, 108, 58, 104, 96); ctx.restore();
          ctx.fillStyle = '#151b26'; ctx.font = 'bold 17px system-ui, sans-serif'; ctx.textAlign = 'center';
          ctx.fillText(target.label, 160, 178);
        } else {
          // Cleanly omits picture when absent on SD card
          roundRect(88, 92, 144, 56, 14);
          ctx.fillStyle = '#f8f5ec'; ctx.fill();
          ctx.strokeStyle = target.swatch; ctx.lineWidth = 3; ctx.stroke();
          ctx.fillStyle = '#151b26'; ctx.font = 'bold 18px system-ui, sans-serif'; ctx.textAlign = 'center';
          ctx.fillText(`#${String(target.dexId).padStart(2,'0')} ${target.label}`, 160, 126);
        }
      }

      // 1.5s Discovery / Upgraded Shot toast
      if (now < state.toastUntil) {
        roundRect(74, 194, 172, 28, 14);
        ctx.fillStyle = '#2ecc71'; ctx.fill();
        ctx.fillStyle = '#101622'; ctx.font = 'bold 12px system-ui, sans-serif'; ctx.textAlign = 'center';
        ctx.fillText(state.toastText, 160, 212);
      }
    }
  } else if (state.screen === 'DEX') {
    const pack = activePack();
    ctx.fillStyle = '#141a26'; ctx.fillRect(0, 0, 320, 240);
    ctx.fillStyle = '#f8f5ec'; ctx.font = 'bold 12px system-ui, sans-serif'; ctx.textAlign = 'left';
    ctx.fillText(`FIELD DEX • ${pack.name}`, 12, 20);
    ctx.fillStyle = '#f5c542'; ctx.textAlign = 'right';
    ctx.fillText(`${caughtCount()}/${totalDexItems()} CAUGHT`, 308, 20);

    for (let i = 0; i < 6; i++) {
      const col = i % 3, row = Math.floor(i / 3);
      const x = 12 + col * 100, y = 30 + row * 100;
      if (i < pack.items.length) {
        const it = pack.items[i];
        const entry = discovery(it);
        const refImg = getCardImage(it);
        roundRect(x, y, 94, 92, 10);
        ctx.fillStyle = entry ? '#f8f5ec' : '#1d2536';
        ctx.fill();
        ctx.lineWidth = entry ? 2.5 : 1.2;
        ctx.strokeStyle = entry ? '#f5c542' : '#32405a';
        ctx.stroke();

        if (entry && entry.thumb) {
          roundRect(x + 7, y + 6, 80, 60, 6);
          ctx.save(); ctx.clip(); ctx.drawImage(entry.thumb, x + 7, y + 6, 80, 60); ctx.restore();
        } else if (refImg) {
          roundRect(x + 17, y + 6, 60, 60, 6);
          ctx.save(); ctx.globalAlpha = 0.9; ctx.clip(); ctx.drawImage(refImg, x + 17, y + 6, 60, 60); ctx.restore();
        } else {
          ctx.fillStyle = it.swatch;
          ctx.beginPath(); ctx.arc(x + 47, y + 36, 14, 0, Math.PI * 2); ctx.fill();
        }
        ctx.fillStyle = entry ? '#151b26' : '#9aa6ba';
        ctx.font = 'bold 10px system-ui, sans-serif'; ctx.textAlign = 'center';
        ctx.fillText(`#${String(it.dexId).padStart(2,'0')} ${it.label}`, x + 47, y + 83);
      } else {
        roundRect(x, y, 94, 92, 10);
        ctx.fillStyle = '#1e293d'; ctx.fill();
        ctx.strokeStyle = '#3b4e70'; ctx.lineWidth = 1.5; ctx.stroke();
        ctx.fillStyle = '#f5c542'; ctx.font = 'bold 11px system-ui, sans-serif'; ctx.textAlign = 'center';
        ctx.fillText(pack.items.filter(discovery).length + '/5', x + 47, y + 36);
        ctx.fillStyle = '#f8f5ec'; ctx.font = 'bold 12px system-ui, sans-serif';
        ctx.fillText(pack.name, x + 47, y + 54);
        ctx.fillStyle = '#9aa6ba'; ctx.font = '10px system-ui, sans-serif';
        ctx.fillText('Field Dex →', x + 47, y + 74);
      }
    }
  } else if (state.screen === 'MENU') {
    ctx.fillStyle = '#141a26'; ctx.fillRect(0, 0, 320, 240);
    // Top status pill
    ctx.fillStyle = '#1e2738'; ctx.fillRect(0, 0, 320, 28);
    ctx.fillStyle = '#f8f5ec'; ctx.font = 'bold 12px system-ui, sans-serif'; ctx.textAlign = 'left';
    ctx.fillText(bootTitle(), 12, 18);
    ctx.fillStyle = '#f5c542'; ctx.font = 'bold 11px monospace'; ctx.textAlign = 'right';
    ctx.fillText(`SD • DEX ${caughtCount()}/${totalDexItems()}`, 308, 18);

    const tiles = [
      { key: 'shoot', label: 'SHOOT' },
      { key: 'video', label: 'VIDEO' },
      { key: 'album', label: 'ALBUM' },
      { key: 'settings', label: 'SETTINGS' },
      { key: 'quest', label: 'FIELD DEX' },
      { key: 'music', label: 'MUSIC' },
    ];
    const cols = 3;
    const tw = 92;
    const th = 84;
    const gap = 10;
    const startX = (320 - (cols * tw + (cols - 1) * gap)) / 2;
    tiles.forEach((t, i) => {
      const col = i % cols, row = Math.floor(i / cols);
      drawMenuTile(startX + col * (tw + gap), 40 + row * (th + 10), tw, th, t.key, t.label, i === state.menuSel);
    });
  } else if (['MUSIC','VIDEO','ALBUM'].includes(state.screen)) {
    ctx.fillStyle = '#141a26'; ctx.fillRect(0,0,320,240);
    drawMenuTile(114,70,92,84,state.screen.toLowerCase(),state.screen,true);
  } else if (state.screen === 'PARENT') {
    ctx.fillStyle = '#171b28'; ctx.fillRect(0, 0, 320, 240);
    ctx.fillStyle = '#252c40'; ctx.fillRect(0, 0, 320, 30);
    ctx.fillStyle = '#f5c542'; ctx.font = 'bold 12px system-ui, sans-serif'; ctx.textAlign = 'left';
    ctx.fillText('PARENT SETTINGS (UNLOCKED)', 12, 19);
    const rows = [
      ['OWNER NAME', state.owner || 'FIELD CAM (DEFAULT)'],
      ['CAMERA MODE', state.mode],
      ['GAMES POLICY', state.games],
      ['PHOTO SIZE', state.size === 'CLEAN_2X' ? '2× 1280×960' : 'NATIVE 640×480'],
      ['SOUND', 'SOFT SHUTTER'],
    ];
    rows.forEach(([k, v], i) => {
      const y = 42 + i * 32;
      roundRect(12, y, 296, 26, 6);
      ctx.fillStyle = '#1f2738'; ctx.fill();
      ctx.fillStyle = '#9aa6ba'; ctx.font = 'bold 10px system-ui, sans-serif'; ctx.textAlign = 'left';
      ctx.fillText(k, 20, y + 17);
      ctx.fillStyle = '#f8f5ec'; ctx.textAlign = 'right';
      ctx.fillText(v, 300, y + 17);
    });
  }

  if (state.holdStart > 0) {
    const elapsed = now - state.holdStart;
    if (elapsed >= 3000) {
      state.holdStart = 0; state.screen = 'PARENT'; beep(880, 0.14);
    } else if (elapsed > 600) {
      const pct = (elapsed - 600) / 2400;
      roundRect(80, 212, 160, 14, 7);
      ctx.fillStyle = 'rgba(0,0,0,0.65)'; ctx.fill();
      roundRect(82, 214, Math.max(8, Math.floor(156 * pct)), 10, 5);
      ctx.fillStyle = '#f5c542'; ctx.fill();
    }
  }
  requestAnimationFrame(render);
}

function captureThumbnail() {
  const tmp = document.createElement('canvas');
  tmp.width = 80; tmp.height = 60;
  tmp.getContext('2d').drawImage(canvas, 0, 0, 80, 60);
  const im = new Image(); im.src = tmp.toDataURL('image/png');
  return im;
}

document.getElementById('btnShutter').onclick = () => {
  if (state.screen === 'MENU') {
    state.hunting = state.menuSel === 4;
    state.screen = ['VIEWFINDER', 'VIDEO', 'ALBUM', 'PARENT', 'DEX', 'MUSIC'][state.menuSel];
    return;
  }
  if (state.screen !== 'VIEWFINDER') { state.screen = 'VIEWFINDER'; return; }
  beep(520, 0.06);
  if (!state.hunting && state.mode === 'FILM_ROLL') {
    if (state.filmCount < state.filmLimit) state.filmCount++;
    return;
  }
  if (state.hunting) {
    const pack = activePack();
    const target = pack.items[state.targetIdx];
    const wasCaught = Boolean(discovery(target));
    state.caught[target.dexId] = { thumb: captureThumbnail(), week: weekNumber() };
    state.toastText = wasCaught ? 'UPDATED' : 'NEW FIND';
    state.toastUntil = performance.now() + 1500;
    if (!wasCaught) beep(784, 0.14);
  }
};
document.getElementById('btnPeek').onclick = () => { state.screen = 'VIEWFINDER'; state.peekUntil = performance.now() + 2000; beep(640, 0.05); };
document.getElementById('btnUp').onclick = () => {
  if (state.screen === 'MENU') { state.menuSel = (state.menuSel + 5) % 6; return; }
  state.targetIdx = (state.targetIdx + 4) % 5;
};
document.getElementById('btnDown').onclick = () => {
  if (state.screen === 'MENU') { state.menuSel = (state.menuSel + 1) % 6; return; }
  state.targetIdx = (state.targetIdx + 1) % 5;
};
document.getElementById('btnLeft').onclick = () => { state.hudEnabled = !state.hudEnabled; };
document.getElementById('btnMenu').onclick = () => { state.screen = state.screen === 'MENU' ? 'VIEWFINDER' : 'MENU'; };
document.getElementById('btnDex').onclick = () => { state.hunting = true; state.screen = state.screen === 'DEX' ? 'VIEWFINDER' : 'DEX'; };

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
document.getElementById('sizeSelect').onchange = (e) => { state.size = e.target.value; updateConfigPreview(); };
document.getElementById('styleSelect').onchange = (e) => { state.style = e.target.value; updateConfigPreview(); };
document.getElementById('frameSelect').onchange = (e) => { state.frame = e.target.value; updateConfigPreview(); };
packSel.onchange = (e) => { state.packIdx = Number(e.target.value); state.targetIdx = 0; };
document.getElementById('sdCardsToggle').onchange = (e) => { state.sdHasCards = e.target.checked; };
document.getElementById('btnReset').onclick = () => { state.caught = {}; state.filmCount = 0; state.targetIdx = 0; };
document.getElementById('btnBoot').onclick = () => { state.screen = 'BOOT'; state.bootUntil = performance.now() + 1100; };

window.addEventListener('keydown', (e) => {
  if (document.activeElement.tagName === 'INPUT') return;
  if (e.code === 'Space') { e.preventDefault(); document.getElementById('btnShutter').click(); }
  if (e.code === 'ArrowRight') document.getElementById('btnPeek').click();
  if (e.code === 'ArrowUp') document.getElementById('btnUp').click();
  if (e.code === 'ArrowDown') document.getElementById('btnDown').click();
  if (e.code === 'ArrowLeft') document.getElementById('btnLeft').click();
  if (e.key === 'm' || e.key === 'M') document.getElementById('btnMenu').click();
  if (e.key === 'b' || e.key === 'B') document.getElementById('btnDex').click();
});

updateConfigPreview();
requestAnimationFrame(render);
</script>
</body>
</html>
"""


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Generate FieldCam CFW Studio HTML simulator")
    parser.add_argument("--quests", type=Path, default=Path("build/QUESTS.TXT"))
    parser.add_argument("--menu-dir", type=Path, default=Path("assets/menu"))
    parser.add_argument("--cards-dir", type=Path, default=Path("assets/cards"))
    parser.add_argument("--frames-dir", type=Path, default=Path("assets/frames"))
    parser.add_argument("--out", type=Path, default=Path("build/studio.html"))
    args = parser.parse_args(argv)

    card_images, card_aliases = load_card_images(args.cards_dir)
    payload = {
        "quests": load_quests(args.quests),
        "menuIcons": load_menu_icons(args.menu_dir),
        "cardImages": card_images,
        "cardAliases": card_aliases,
        "frameOverlays": load_frame_overlays(args.frames_dir),
    }
    html = HTML_TEMPLATE.replace("__PAYLOAD_JSON__", json.dumps(payload).replace("</", "<\\/"))
    notice = args.cards_dir / "FLUENT-LICENSE.txt"
    if notice.is_file():
        html = html.replace("</body>", "<!-- Microsoft Fluent Emoji\n" + notice.read_text() + "\n-->\n</body>")
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(html, encoding="utf-8")
    print(
        f"Built interactive simulator: {args.out} ({len(html):,} B; "
        f"{len(payload['menuIcons'])} menu icons, {len(card_images)} unique SD cards, "
        f"{len(payload['frameOverlays'])} 30x frames)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
