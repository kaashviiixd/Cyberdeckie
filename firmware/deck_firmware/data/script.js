'use strict';

/* =========================================================
   1. ESP32 API: the only code that talks to the hardware
   ========================================================= */
const AuraAPI = {
  base: '',          // '' = same address the page was loaded from
  timeoutMs: 4000,

  // Returns { status, data }. status 0 means no answer at all.
  async get(path) {
    if (location.protocol === 'file:') return { status: 404, data: null };
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), this.timeoutMs);
    try {
      const response = await fetch(this.base + path, { cache: 'no-store', signal: controller.signal });
      const data = await response.json().catch(() => null);
      return { status: response.status, data };
    } catch (error) {
      return { status: 0, data: null };
    } finally {
      clearTimeout(timer);
    }
  },

  status() { return this.get('/api/status'); },
  spotify() { return this.get('/api/spotify'); },
  setWallpaper(id) { return this.get('/api/wallpaper?id=' + encodeURIComponent(id)); }
};

/* =========================================================
   2. Wallpaper artwork (original SVG, 240 x 240)
   ========================================================= */
let artCount = 0; // keeps gradient ids unique

// Same "random" numbers every time, so the art never jumps around
function seeded(seed) {
  return () => (seed = (seed * 16807) % 2147483647) / 2147483647;
}

function stars(seed, count, colour) {
  const random = seeded(seed);
  let out = '';
  for (let i = 0; i < count; i++) {
    out += `<circle cx="${(random() * 240).toFixed(1)}" cy="${(random() * 240).toFixed(1)}" r="${(0.4 + random() * 1.3).toFixed(1)}" fill="${colour}" opacity="${(0.35 + random() * 0.65).toFixed(2)}"/>`;
  }
  return out;
}

const sparkle = (x, y, s, colour) =>
  `<path transform="translate(${x} ${y}) scale(${s})" d="M0-10Q1.5-1.5 10 0Q1.5 1.5 0 10Q-1.5 1.5-10 0Q-1.5-1.5 0-10Z" fill="${colour}"/>`;

const glow = (id, x, y, r, colour, opacity) =>
  `<radialGradient id="${id}"><stop offset="0" stop-color="${colour}" stop-opacity="${opacity}"/><stop offset="1" stop-color="${colour}" stop-opacity="0"/></radialGradient><circle cx="${x}" cy="${y}" r="${r}" fill="url(#${id})"/>`;

function butterfly(x, y, size, colour) {
  const rows = ['XX...XX', 'XXX.XXX', 'XXXXXXX', '.XXXXX.', '..XXX..', '.XX.XX.', '.X...X.'];
  let out = '';
  rows.forEach((row, r) => [...row].forEach((cell, c) => {
    if (cell === 'X') {
      out += `<rect x="${x + c * size}" y="${y + r * size}" width="${size}" height="${size}" fill="${c === 3 ? '#fff' : colour}"/>`;
    }
  }));
  return out;
}

const WALLPAPERS = [
  {
    id: 'starlight',
    name: 'STARLIGHT',
    description: 'Quiet black sky, white stars, a violet hush.',
    art: (g) => glow(g, 190, 45, 110, '#8b5cf6', 0.45) + glow(g + 'b', 40, 215, 100, '#6d28d9', 0.4) +
      stars(7, 55, '#fff') + sparkle(55, 55, 0.9, '#fff') + sparkle(188, 172, 0.7, '#c4b5fd') + sparkle(168, 38, 0.45, '#c4b5fd')
  },
  {
    id: 'galaxy',
    name: 'GALAXY',
    description: 'Violet nebulae swirling in deep space.',
    art: (g) => `<rect width="240" height="240" fill="#160a33"/>` +
      glow(g, 70, 75, 140, '#a855f7', 0.85) + glow(g + 'b', 180, 180, 130, '#4f46e5', 0.8) + glow(g + 'c', 185, 60, 80, '#ec4899', 0.5) +
      `<g fill="none" stroke="#ddd6fe" transform="rotate(-24 120 120)"><ellipse cx="120" cy="120" rx="112" ry="38" opacity=".35"/><ellipse cx="120" cy="120" rx="96" ry="27" opacity=".18"/></g>` +
      stars(31, 70, '#f5f3ff') + sparkle(200, 118, 0.6, '#fff')
  },
  {
    id: 'lunar',
    name: 'LUNAR',
    description: 'A soft monochrome moon after midnight.',
    art: (g) => stars(99, 30, '#d4d4d8') + glow(g, 160, 165, 125, '#ffffff', 0.22) +
      `<linearGradient id="${g}m" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#f4f4f5"/><stop offset="1" stop-color="#3f3f46"/></linearGradient>` +
      `<g transform="translate(176 204) scale(.75) translate(-165 -178)"><circle cx="165" cy="178" r="78" fill="url(#${g}m)"/>` +
      `<g fill="#27272a" opacity=".22"><circle cx="138" cy="156" r="14"/><circle cx="178" cy="196" r="20"/><circle cx="190" cy="145" r="8"/><circle cx="130" cy="207" r="9"/><circle cx="162" cy="132" r="4"/></g></g>`
  },
  {
    id: 'pixel-dream',
    name: 'PIXEL DREAM',
    description: 'Pixel butterflies drifting through lilac clouds.',
    art: (g) => `<rect width="240" height="240" fill="#1d0f35"/>` +
      glow(g, 120, 235, 160, '#c084fc', 0.7) + glow(g + 'b', 40, 40, 90, '#f0abfc', 0.35) +
      butterfly(42, 34, 5, '#c4b5fd') + butterfly(164, 160, 5, '#f0abfc') + butterfly(172, 50, 3, '#a78bfa') + butterfly(48, 180, 3, '#ddd6fe') +
      [[120, 30], [30, 120], [210, 112], [112, 205], [90, 66], [150, 196], [205, 85]]
        .map(([x, y]) => `<path d="M${x} ${y}h4v4h4v4h-4v4h-4v-4h-4v-4h4z" fill="#f5d0fe" opacity=".8"/>`).join('')
  }
];

function wallpaperSVG(id, extra = '') {
  const paper = findWallpaper(id);
  return `<svg viewBox="0 0 240 240" xmlns="http://www.w3.org/2000/svg" aria-hidden="true"><rect width="240" height="240" fill="#050408"/>${paper.art('g' + ++artCount)}${extra}</svg>`;
}

/* =========================================================
   3. App state (remembered in this browser)
   ========================================================= */
const $ = (selector) => document.querySelector(selector);

function load(key, fallback) {
  try { return localStorage.getItem('aura.' + key) || fallback; } catch (e) { return fallback; }
}
function save(key, value) {
  try { localStorage.setItem('aura.' + key, value); } catch (e) { /* private mode */ }
}
function findWallpaper(id) {
  return WALLPAPERS.find((w) => w.id === id) || WALLPAPERS[0];
}

const state = {
  selected: findWallpaper(load('wallpaper', 'starlight')).id,
  confirmed: null,   // what the ESP32 says it is really showing
  clock: load('clock', '24'),
  brightness: Number(load('brightness', '100')),
  changes: 0         // lets us ignore out-of-date replies
};

/* =========================================================
   4. Drawing the page
   ========================================================= */
function timeParts() {
  const now = new Date();
  let hours = now.getHours();
  const minutes = String(now.getMinutes()).padStart(2, '0');
  let suffix = '';
  if (state.clock === '12') {
    suffix = hours >= 12 ? 'PM' : 'AM';
    hours = hours % 12 || 12;
  } else {
    hours = String(hours).padStart(2, '0');
  }
  const date = now.toLocaleDateString('en-GB', { weekday: 'short', day: 'numeric', month: 'short' }).toUpperCase();
  return { time: `${hours}:${minutes}`, suffix, date };
}

function updateClock() {
  const { time, suffix, date } = timeParts();
  $('#clockTime').textContent = time;
  $('#clockSuffix').textContent = suffix;
  $('#clockDate').textContent = date;
}

function renderPreview() {
  const text = 'text-anchor="middle" fill="#fff" font-family="-apple-system, Segoe UI, sans-serif" style="paint-order:stroke" stroke="rgba(0,0,0,.35)"';
  const clock =
    `<text id="clockDate" x="120" y="87" font-size="12" letter-spacing="3" ${text} stroke-width="3"></text>` +
    `<text id="clockTime" x="120" y="137" font-size="52" font-weight="200" ${text} stroke-width="4"></text>` +
    `<text id="clockSuffix" x="120" y="161" font-size="12" letter-spacing="3" ${text} stroke-width="3"></text>`;
  $('#preview').innerHTML = wallpaperSVG(state.selected, clock);
  $('#mini').innerHTML = wallpaperSVG(state.selected);
  updateClock();
}

function renderSelection() {
  renderPreview();
  const paper = findWallpaper(state.selected);
  document.body.dataset.paper = paper.id; // recolours the page (see style.css)
  $('#currentName').textContent = paper.name;
  $('#currentNote').textContent = paper.description;
  $('#syncNote').textContent = state.confirmed === state.selected ? '✓ On your AURA' : 'Preview only';
  $('#wallpaperSelect').value = state.selected;

  document.querySelectorAll('.wall').forEach((card) => {
    const active = card.dataset.id === state.selected;
    const button = card.querySelector('button');
    card.classList.toggle('selected', active);
    button.textContent = active ? '✓ Selected' : 'Apply';
    button.setAttribute('aria-pressed', active);
  });
}

function buildCollection() {
  $('#grid').innerHTML = WALLPAPERS.map((w) => `
    <article class="wall" data-id="${w.id}">
      <div class="thumb">${wallpaperSVG(w.id)}</div>
      <h3>${w.name}</h3>
      <p>${w.description}</p>
      <button type="button" class="button">Apply</button>
    </article>`).join('');

  $('#wallpaperSelect').innerHTML = WALLPAPERS.map((w) => `<option value="${w.id}">${w.name}</option>`).join('');
}

function renderSettings() {
  document.querySelectorAll('[data-clock]').forEach((b) => b.setAttribute('aria-pressed', b.dataset.clock === state.clock));
  $('#brightness').value = state.brightness;
  $('#brightnessValue').textContent = state.brightness + '%';
  $('#dimmer').style.opacity = ((100 - state.brightness) / 100) * 0.9;
}

let toastTimer;
function toast(message) {
  const box = $('#toast');
  box.textContent = message;
  box.classList.add('show');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => box.classList.remove('show'), 3800);
}

function setStatus(kind, label) {
  $('#status').dataset.state = kind;
  $('#statusText').textContent = label;
}

/* =========================================================
   5. Actions
   ========================================================= */
async function applyWallpaper(wallpaperId) {
  const paper = findWallpaper(wallpaperId);
  const change = ++state.changes;

  // Update the screen straight away
  state.selected = paper.id;
  save('wallpaper', paper.id);
  renderSelection();
  $('#syncNote').textContent = 'Sending to AURA…';

  // Then ask the hardware. Only an explicit "ok" counts as success.
  const { status, data } = await AuraAPI.setWallpaper(paper.id);
  if (change !== state.changes) return; // a newer tap replaced this one

  let message;
  if (status === 200 && data && data.ok === true && data.wallpaper === paper.id) {
    state.confirmed = paper.id;
    message = `${paper.name} is now on your AURA`;
  } else if (status === 404) {
    message = 'Preview updated. Device control isn’t set up yet, so your AURA is unchanged.';
  } else if (status === 501) {
    message = 'AURA got the request, but can’t draw this wallpaper yet.';
  } else if (status === 0) {
    state.confirmed = null; // we no longer know what it shows
    message = 'Couldn’t reach AURA, so the change isn’t confirmed. Check your Wi-Fi.';
  } else {
    state.confirmed = null;
    message = 'AURA didn’t confirm the change.';
  }
  renderSelection();
  toast(message);
}

let firstCheck = true;
async function checkDevice() {
  const change = state.changes;
  const [{ status, data }, spotifyResponse] = await Promise.all([
    AuraAPI.status(), AuraAPI.spotify()
  ]);

  const spotifyLink = $('#spotifyLink');
  const spotify = spotifyResponse.data;
  const spotifyStatus = $('#spotifyStatus');
  if (spotifyResponse.status === 200 && spotify) {
    const statusLabel = {
      waiting_for_wifi: 'waiting for Wi-Fi',
      authorization_required: 'needs one-time USB authorization',
      refreshing_token: 'refreshing access',
      token_refresh_failed: 'token refresh failed',
      polling: 'checking playback',
      playing: 'playing',
      paused: 'paused',
      no_playback: 'no playback',
      api_forbidden: 'Spotify API access denied',
      rate_limited: 'waiting after rate limit',
      network_error: 'Spotify network error'
    };
    spotifyStatus.textContent = 'Spotify: ' + (statusLabel[spotify.poll_status] || 'not ready');
  } else {
    spotifyStatus.textContent = 'Spotify: device status unavailable';
  }

  if (spotifyResponse.status === 200 && spotify && spotify.is_playing &&
      typeof spotify.track_url === 'string' && spotify.track_url.startsWith('https://open.spotify.com/track/')) {
    spotifyLink.href = spotify.track_url;
    spotifyLink.textContent = `Open ${spotify.track_name || 'track'} on Spotify`;
    spotifyLink.hidden = false;
  } else {
    spotifyLink.hidden = true;
    spotifyLink.removeAttribute('href');
  }

  if (status === 200 && data && data.device === 'aura') {
    setStatus('connected', 'AURA connected');
    if (change === state.changes) {
      state.confirmed = data.wallpaper || null;
      // When the page opens, show what the device is already wearing
      if (firstCheck && state.confirmed) state.selected = findWallpaper(state.confirmed).id;
      renderSelection();
    }
  } else {
    state.confirmed = null;
    if (status === 0) setStatus('offline', 'AURA not reachable');
    else setStatus('preview', 'Preview mode');
    if (change === state.changes) $('#syncNote').textContent = 'Preview only';
  }
  firstCheck = false;
}

/* =========================================================
   6. Start up
   ========================================================= */
buildCollection();
renderSelection();
renderSettings();

$('#grid').addEventListener('click', (event) => {
  const target = event.target.closest('button, .thumb');
  if (target) applyWallpaper(target.closest('.wall').dataset.id);
});

$('#wallpaperSelect').addEventListener('change', (event) => applyWallpaper(event.target.value));

document.querySelectorAll('[data-clock]').forEach((button) => {
  button.addEventListener('click', () => {
    state.clock = button.dataset.clock;
    save('clock', state.clock);
    renderSettings();
    updateClock();
  });
});

$('#brightness').addEventListener('input', (event) => {
  state.brightness = Number(event.target.value);
  save('brightness', state.brightness);
  renderSettings();
});

// Mini preview appears on phones once the big one scrolls away
$('#mini').addEventListener('click', () => $('#home').scrollIntoView());
if ('IntersectionObserver' in window) {
  new IntersectionObserver(([entry]) => { $('#mini').hidden = entry.isIntersecting; })
    .observe($('.device'));
}

setInterval(updateClock, 1000);
checkDevice();
setInterval(() => { if (!document.hidden) checkDevice(); }, 15000);
