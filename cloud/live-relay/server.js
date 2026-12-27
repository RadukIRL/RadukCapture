'use strict';
// ============================================================
// cloud/live-relay/server.js -- RadukCapture live view relay (LV1a)
//
// One picture stream in from StarMachine, copies out to viewers.
// docs/LIVE-VIEW-SPEC.md section 4.4. Runs on Cloud Run with
// max-instances 1, so "the newest frame" is just a variable here.
//
//   POST /publish      StarMachine only: Bearer publish token, one JPEG
//   POST /telemetry    StarMachine only: the same token, the Telemetry
//                      deck's data every 5 s (2026-12-27). Drawn here with
//                      the app's own deck code (deck/render.cpp) while
//                      someone watches, and sent to viewers as a picture
//                      with its text; the site line goes as text.
//   GET  /             the viewer page (from public/, nothing else)
//   GET  /status.json  live | captured | nothing, and the viewer count
//   GET  /public-status.json  for the site (radukcapture.com): whether a
//                      public live view is on now, with CORS for the
//                      site's origins only. No key, nothing else in it.
//   WS   /watch        newest frame, read-only; any message closes it
//   GET  /healthz      for Cloud Run
//
// What it never does: send StarMachine anything but a status code and
// a viewer count; keep more than the newest frame; accept a JPEG that
// carries metadata (APP1: EXIF/XMP, which can hold a location); read a
// path from a request.
//
// VIEWER_KEY, when set, is required on the page, status and socket
// (?key=...): a private test before the page is public. Unset = public.
// SITE_ORIGINS: the pages that may read /public-status.json and open the
// socket from another origin (comma-separated). A socket from any other
// web page is refused; scripts and the relay's own page are not affected.
// ============================================================

const http = require('http');
const crypto = require('crypto');
const fs = require('fs');
const path = require('path');
const { spawn } = require('child_process');
const { WebSocketServer } = require('ws');
const jpeg = require('jpeg-js');

function config(env = process.env) {
  const num = (v, d) => (v !== undefined && v !== '' && !isNaN(Number(v)) ? Number(v) : d);
  return {
    port: num(env.PORT, 8080),
    publishToken: (env.PUBLISH_TOKEN || '').trim(),
    viewerKey: (env.VIEWER_KEY || '').trim(),
    maxViewers: num(env.MAX_VIEWERS, 25),
    maxPerAddress: num(env.MAX_PER_ADDRESS, 3),
    maxFps: num(env.MAX_FPS, 2),
    maxBytes: num(env.MAX_BYTES, 512 * 1024),
    minPublishMs: num(env.MIN_PUBLISH_MS, 200),
    liveForMs: num(env.LIVE_FOR_MS, 15000),
    capturedForMs: num(env.CAPTURED_FOR_MS, 10 * 60 * 1000),
    telemetryMaxBytes: num(env.TELEMETRY_MAX_BYTES, 512 * 1024),
    minTelemetryMs: num(env.MIN_TELEMETRY_MS, 2000),
    deckFreshMs: num(env.DECK_FRESH_MS, 60000),
    deckWidth: num(env.DECK_WIDTH, 1600),
    deckHeight: num(env.DECK_HEIGHT, 900),
    deckQuality: num(env.DECK_QUALITY, 80),
    deckRender: env.DECK_RENDER || path.join(__dirname, 'deck', 'render'),
    siteOrigins: (env.SITE_ORIGINS ||
      'https://radukcapture.com,https://www.radukcapture.com,https://radukcapture.web.app,https://radukcapture.firebaseapp.com')
      .split(',').map((o) => o.trim()).filter(Boolean),
  };
}

function safeEqual(a, b) {
  const x = Buffer.from(String(a || ''));
  const y = Buffer.from(String(b || ''));
  if (x.length === 0 || x.length !== y.length) return false;
  return crypto.timingSafeEqual(x, y);
}

// A baseline or progressive JPEG with no APP1..APP15 segment (EXIF, XMP,
// ICC and friends). APP0 (JFIF) is allowed: WIC writes it.
function checkJpeg(buf) {
  if (!buf || buf.length < 4) return 'empty';
  if (buf[0] !== 0xff || buf[1] !== 0xd8) return 'not a JPEG';
  if (buf[buf.length - 2] !== 0xff || buf[buf.length - 1] !== 0xd9) return 'truncated JPEG';
  let i = 2;
  while (i + 4 <= buf.length) {
    if (buf[i] !== 0xff) return 'bad marker';
    const m = buf[i + 1];
    if (m === 0xda) return null;                 // start of scan: header done
    if (m >= 0xe1 && m <= 0xef) return 'metadata segment';
    if (m === 0xfe) return 'comment segment';
    const len = buf.readUInt16BE(i + 2);
    if (len < 2) return 'bad segment';
    i += 2 + len;
  }
  return 'no image data';
}

// The reading's site line: only these keys, of these kinds. Anything else
// in the reading's top level is dropped too (see takeTelemetry).
function cleanSite(s) {
  if (!s || typeof s !== 'object' || Array.isArray(s)) return null;
  const name = typeof s.name === 'string' ? s.name.replace(/[^\x20-\x7e]/g, '').replace(/["\\<>]/g, '').trim().slice(0, 40) : '';
  if (!name) return null;
  const out = { name };
  const fin = (v, lo, hi) => typeof v === 'number' && Number.isFinite(v) && v >= lo && v <= hi;
  // Two decimal places at most, whatever arrives (the app sends no more).
  if (fin(s.lat, -90, 90)) out.lat = Math.round(s.lat * 100) / 100;
  if (fin(s.lon, -180, 180)) out.lon = Math.round(s.lon * 100) / 100;
  if (fin(s.elev_m, -500, 9000)) out.elev_m = Math.round(s.elev_m / 10) * 10;
  if (Number.isInteger(s.bortle) && s.bortle >= 1 && s.bortle <= 9) out.bortle = s.bortle;
  return out;
}

// What StarMachine posts: {"v":2,"utc":...,"site":{...},"deck":{...}}.
// Returns null for anything else.
function takeTelemetry(text) {
  let o;
  try { o = JSON.parse(text); } catch (e) { return null; }
  if (!o || typeof o !== 'object' || Array.isArray(o) || o.v !== 2) return null;
  if (o.deck !== undefined && (typeof o.deck !== 'object' || o.deck === null || Array.isArray(o.deck))) return null;
  return {
    utc: typeof o.utc === 'string' && /^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ$/.test(o.utc) ? o.utc : null,
    site: cleanSite(o.site),
    deck: o.deck ? JSON.stringify(o.deck) : null,
  };
}

// The app's deck code, run once: the reading in, the layout and labels
// (JSON) and the picture (RGB) out. Resolves null on any failure.
function runRenderer(cfg, deckJson) {
  return new Promise((resolve) => {
    let child;
    try {
      child = spawn(cfg.deckRender, [String(cfg.deckWidth), String(cfg.deckHeight)], { stdio: ['pipe', 'pipe', 'pipe'] });
    } catch (e) { return resolve(null); }
    const want = cfg.deckWidth * cfg.deckHeight * 3;
    const chunks = [];
    let size = 0, err = '';
    const timer = setTimeout(() => { child.kill('SIGKILL'); }, 10000);
    child.on('error', () => { clearTimeout(timer); resolve(null); });
    child.stderr.on('data', (c) => { if (err.length < 500) err += c.toString(); });
    child.stdout.on('data', (c) => {
      size += c.length;
      if (size > want + 4 * 1024 * 1024) { child.kill('SIGKILL'); return; }
      chunks.push(c);
    });
    child.on('close', (code) => {
      clearTimeout(timer);
      if (code !== 0) { if (err) console.warn(`[relay] deck renderer: ${err.trim().slice(0, 200)}`); return resolve(null); }
      const buf = Buffer.concat(chunks);
      const nl = buf.indexOf(10);
      if (nl < 0 || buf.length - nl - 1 !== want) return resolve(null);
      let meta;
      try { meta = JSON.parse(buf.subarray(0, nl).toString('utf8')); } catch (e) { return resolve(null); }
      const rgb = buf.subarray(nl + 1);
      const rgba = Buffer.alloc(cfg.deckWidth * cfg.deckHeight * 4);
      for (let i = 0, j = 0; i < rgb.length; i += 3, j += 4) {
        rgba[j] = rgb[i]; rgba[j + 1] = rgb[i + 1]; rgba[j + 2] = rgb[i + 2]; rgba[j + 3] = 255;
      }
      const img = jpeg.encode({ data: rgba, width: cfg.deckWidth, height: cfg.deckHeight }, cfg.deckQuality);
      resolve({ meta, jpeg: img.data });
    });
    child.stdin.on('error', () => {});
    child.stdin.end(deckJson);
  });
}

function clientAddress(req) {
  // Cloud Run's front end puts the viewer first in X-Forwarded-For.
  const xff = (req.headers['x-forwarded-for'] || '').split(',')[0].trim();
  return xff || (req.socket && req.socket.remoteAddress) || '?';
}

function createRelay(cfg = config(), opts = {}) {
  const page = fs.readFileSync(path.join(__dirname, 'public', 'index.html'));
  const render = opts.render || ((deckJson) => runRenderer(cfg, deckJson));
  const state = {
    frame: null, frameAt: 0, version: 0, lastPublishAt: 0,
    viewers: new Map(),  // ws -> address
    counts: { published: 0, refused: 0, viewersRefused: 0, telemetry: 0, rendered: 0, renderFailed: 0 },
    // The newest reading, and the deck drawn from it (a viewer message).
    telemetry: null, telemetryAt: 0, telemetryVersion: 0, lastTelemetryAt: 0,
    deckMsg: null, deckAt: 0, deckVersion: 0, rendering: false, renderedVersion: 0,
  };

  // Draw the newest reading, if anyone is watching and it is not drawn yet.
  // One at a time; a reading that lands meanwhile is drawn next.
  function maybeRender() {
    if (state.rendering || !state.telemetry || state.viewers.size === 0) return;
    if (state.renderedVersion === state.telemetryVersion) return;
    const v = state.telemetryVersion;
    const t = state.telemetry;
    if (!t.deck) {
      // A site line with no deck: still something to show.
      state.renderedVersion = v;
      state.deckMsg = JSON.stringify({ type: 'deck', at: new Date(state.telemetryAt).toISOString(), utc: t.utc, site: t.site });
      state.deckAt = Date.now();
      state.deckVersion++;
      return;
    }
    state.rendering = true;
    const done = (out) => {
      state.rendering = false;
      state.renderedVersion = v;
      if (out && out.meta && out.jpeg) {
        state.counts.rendered++;
        state.deckMsg = JSON.stringify({
          type: 'deck', at: new Date(state.telemetryAt).toISOString(), utc: t.utc, site: t.site,
          meta: out.meta, jpeg: Buffer.from(out.jpeg).toString('base64'),
        });
        state.deckAt = Date.now();
        state.deckVersion++;
      } else {
        state.counts.renderFailed++;
      }
      maybeRender();
    };
    Promise.resolve(render(t.deck)).then(done, () => done(null));
  }
  function deckFresh(now = Date.now()) {
    return state.deckMsg && now - state.telemetryAt <= cfg.deckFreshMs;
  }

  function stateName(now = Date.now()) {
    if (!state.frame) return 'nothing';
    const age = now - state.frameAt;
    if (age <= cfg.liveForMs) return 'live';
    if (age <= cfg.capturedForMs) return 'captured';
    return 'nothing';
  }
  function status() {
    const now = Date.now();
    const s = stateName(now);
    return {
      state: s,
      frameAt: s === 'nothing' ? null : new Date(state.frameAt).toISOString(),
      viewers: state.viewers.size,
      maxViewers: cfg.maxViewers,
      telemetryAt: state.telemetryAt ? new Date(state.telemetryAt).toISOString() : null,
    };
  }
  function keyOk(url) {
    if (!cfg.viewerKey) return true;
    return safeEqual(cfg.viewerKey, url.searchParams.get('key'));
  }

  const headers = {
    'Cache-Control': 'no-store',
    'X-Content-Type-Options': 'nosniff',
    'Referrer-Policy': 'no-referrer',
  };
  function send(res, code, body, type = 'application/json', extra = {}) {
    res.writeHead(code, { ...headers, 'Content-Type': type, ...extra });
    res.end(body);
  }

  function authorized(req, what) {
    const auth = req.headers['authorization'] || '';
    const token = auth.toLowerCase().startsWith('bearer ') ? auth.slice(7).trim() : '';
    if (cfg.publishToken && safeEqual(cfg.publishToken, token)) return true;
    state.counts.refused++;
    // For `gcloud run services logs read`: why, never the token itself.
    console.warn(`[relay] ${what} refused 401: ${!cfg.publishToken ? 'no PUBLISH_TOKEN set' : !token ? 'no Bearer token sent' : `token does not match (sent ${token.length} characters, expected ${cfg.publishToken.length})`}`);
    return false;
  }

  const server = http.createServer((req, res) => {
    let url;
    try { url = new URL(req.url, 'http://relay'); } catch (e) { return send(res, 400, '{}'); }

    if (req.method === 'GET' && url.pathname === '/healthz') return send(res, 200, '{"ok":true}');

    if (req.method === 'POST' && url.pathname === '/telemetry') {
      if (!authorized(req, 'telemetry')) { req.resume(); return send(res, 401, '{"error":"publish token"}'); }
      const now = Date.now();
      if (now - state.lastTelemetryAt < cfg.minTelemetryMs) {
        req.resume();
        return send(res, 429, '{"error":"too fast"}', 'application/json', { 'Retry-After': '2' });
      }
      const chunks = [];
      let size = 0, over = false;
      req.on('data', (c) => {
        size += c.length;
        if (size > cfg.telemetryMaxBytes) { over = true; return; }
        chunks.push(c);
      });
      req.on('end', () => {
        if (over) {
          console.warn(`[relay] telemetry refused 413: ${size} bytes, the limit is ${cfg.telemetryMaxBytes}`);
          return send(res, 413, '{"error":"too large"}');
        }
        const t = takeTelemetry(Buffer.concat(chunks).toString('utf8'));
        if (!t) {
          console.warn('[relay] telemetry refused 400: not a version 2 reading');
          return send(res, 400, '{"error":"reading"}');
        }
        state.telemetry = t;
        state.telemetryAt = Date.now();
        state.lastTelemetryAt = state.telemetryAt;
        state.telemetryVersion++;
        state.counts.telemetry++;
        if (state.counts.telemetry === 1) console.log('[relay] first telemetry reading taken');
        maybeRender();
        send(res, 204, '', 'text/plain', { 'X-Viewers': String(state.viewers.size) });
      });
      return;
    }

    if (req.method === 'POST' && url.pathname === '/publish') {
      if (!authorized(req, 'publish')) {
        req.resume();
        return send(res, 401, '{"error":"publish token"}');
      }
      const now = Date.now();
      if (now - state.lastPublishAt < cfg.minPublishMs) {
        req.resume();
        return send(res, 429, '{"error":"too fast"}', 'application/json', { 'Retry-After': '1' });
      }
      const chunks = [];
      let size = 0, over = false;
      req.on('data', (c) => {
        size += c.length;
        if (size > cfg.maxBytes) { over = true; return; }
        chunks.push(c);
      });
      req.on('end', () => {
        if (over) {
          state.counts.refused++;
          console.warn(`[relay] publish refused 413: ${size} bytes, the limit is ${cfg.maxBytes}`);
          return send(res, 413, '{"error":"too large"}');
        }
        const buf = Buffer.concat(chunks);
        const why = checkJpeg(buf);
        if (why) {
          state.counts.refused++;
          console.warn(`[relay] publish refused 415: ${why}`);
          return send(res, 415, JSON.stringify({ error: why }));
        }
        state.frame = buf;
        state.frameAt = Date.now();
        state.lastPublishAt = state.frameAt;
        state.version++;
        state.counts.published++;
        if (state.counts.published === 1) console.log('[relay] first picture taken');
        // The only thing StarMachine hears back: a status and a number.
        send(res, 204, '', 'text/plain', { 'X-Viewers': String(state.viewers.size) });
      });
      return;
    }

    if (req.method === 'GET' && (url.pathname === '/' || url.pathname === '/index.html')) {
      if (!keyOk(url)) return send(res, 403, 'This link is not valid.', 'text/plain');
      return send(res, 200, page, 'text/html; charset=utf-8', {
        'Content-Security-Policy':
          "default-src 'none'; img-src blob:; style-src 'unsafe-inline'; " +
          "script-src 'unsafe-inline'; connect-src 'self'; base-uri 'none'; form-action 'none'",
        'X-Robots-Tag': 'noindex, nofollow',
      });
    }

    if (req.method === 'GET' && url.pathname === '/public-status.json') {
      // The site's question: is there a live view anyone may watch now?
      // "live" only when a frame is fresh AND no viewer key is required,
      // so a private test never shows on the public site.
      const origin = req.headers.origin || '';
      const extra = cfg.siteOrigins.includes(origin)
        ? { 'Access-Control-Allow-Origin': origin, Vary: 'Origin' } : { Vary: 'Origin' };
      const live = stateName() === 'live' && !cfg.viewerKey;
      return send(res, 200, JSON.stringify({ live }), 'application/json', extra);
    }

    if (req.method === 'GET' && url.pathname === '/status.json') {
      if (!keyOk(url)) return send(res, 403, '{"error":"key"}');
      return send(res, 200, JSON.stringify(status()));
    }

    send(res, 404, '{"error":"not found"}');
  });

  const wss = new WebSocketServer({ noServer: true, maxPayload: 1024 });
  server.on('upgrade', (req, socket, head) => {
    let url;
    try { url = new URL(req.url, 'http://relay'); } catch (e) { socket.destroy(); return; }
    if (url.pathname !== '/watch') { socket.destroy(); return; }
    // A browser says which page opened the socket. Our own page (same
    // host) and the site may; any other web page may not. No Origin: a
    // script, not a browser page.
    const origin = req.headers.origin || '';
    const sameHost = origin && (() => { try { return new URL(origin).host === req.headers.host; } catch (e) { return false; } })();
    if (origin && !sameHost && !cfg.siteOrigins.includes(origin)) {
      socket.write('HTTP/1.1 403 Forbidden\r\n\r\n');
      socket.destroy();
      return;
    }
    wss.handleUpgrade(req, socket, head, (ws) => {
      if (!keyOk(url)) return ws.close(4403, 'key');
      const addr = clientAddress(req);
      if (state.viewers.size >= cfg.maxViewers) {
        state.counts.viewersRefused++;
        return ws.close(4409, 'full');
      }
      let same = 0;
      for (const a of state.viewers.values()) if (a === addr) same++;
      if (same >= cfg.maxPerAddress) {
        state.counts.viewersRefused++;
        return ws.close(4409, 'too many from this address');
      }
      state.viewers.set(ws, addr);
      serveViewer(ws);
    });
  });

  function serveViewer(ws) {
    let sentVersion = -1;
    let sentDeck = -1;
    let lastStatus = 0;
    maybeRender();   // someone is watching now: draw the newest reading
    const period = Math.max(50, Math.round(1000 / Math.max(0.1, cfg.maxFps)));
    const done = () => { clearInterval(timer); state.viewers.delete(ws); };
    // A viewer can send nothing: anything at all ends it.
    ws.on('message', () => ws.close(1008, 'view only'));
    ws.on('close', done);
    ws.on('error', done);
    const tick = () => {
      if (ws.readyState !== ws.OPEN) return;
      // A viewer that cannot keep up skips frames; nobody waits for it.
      if (ws.bufferedAmount > cfg.maxBytes * 2) return;
      const now = Date.now();
      if (now - lastStatus >= 5000) {
        ws.send(JSON.stringify(status()));
        lastStatus = now;
      }
      if (state.frame && state.version !== sentVersion && stateName(now) !== 'nothing') {
        sentVersion = state.version;
        ws.send(state.frame, { binary: true });
      }
      // The deck, each time a new one is drawn, while its reading is fresh.
      if (state.deckVersion !== sentDeck && deckFresh(now)) {
        sentDeck = state.deckVersion;
        ws.send(state.deckMsg);
      }
    };
    const timer = setInterval(tick, period);
    tick();
  }

  return { server, state, status, cfg, wss };
}

if (require.main === module) {
  const cfg = config();
  if (!cfg.publishToken) console.warn('[relay] PUBLISH_TOKEN is not set: every publish will be refused');
  const { server } = createRelay(cfg);
  server.listen(cfg.port, () => {
    console.log(`[relay] listening on ${cfg.port}, viewer key ${cfg.viewerKey ? 'required' : 'not required (public)'}`);
  });
}

module.exports = { createRelay, config, checkJpeg, safeEqual, takeTelemetry, cleanSite, runRenderer };
