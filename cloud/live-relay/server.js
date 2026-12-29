'use strict';
// ============================================================
// cloud/live-relay/server.js -- RadukCapture live view relay (LV1a)
//
// One picture stream in from StarMachine, copies out to viewers.
// docs/LIVE-VIEW-SPEC.md section 4.4. Runs on Cloud Run with
// max-instances 1, so "the newest frame" is just a variable here.
//
//   POST /publish      StarMachine only: Bearer publish token, one JPEG
//   POST /check        the same token; publishes nothing (PREFS TEST, 236)
//   POST /telemetry    StarMachine only: the same token, the Telemetry
//                      deck's feed every 5 s (2026-12-27): only what is new
//                      (about 5 KB; the first reading is the whole night).
//                      The relay keeps the history with the app's caps,
//                      draws it with the app's own deck code
//                      (deck/render.cpp) while someone watches, and sends
//                      viewers the picture with its text, and the site
//                      line. 409: the relay lacks the reading this one
//                      builds on (it restarted); the app then sends it all.
//   GET  /             the viewer page (from public/, nothing else)
//   GET  /status.json  live | captured | nothing, the viewer count, and
//                      who watched: tonight's visits, distinct visitors
//                      and peak (with its time), and the same since the
//                      relay started. In memory only: Cloud Run stops an
//                      idle relay, so the log lines ("viewer joined",
//                      "night ended") and the app's own log keep the record.
//   GET  /public-status.json  for the owner's site (SITE_ORIGINS): whether a
//                      public live view is on now, with CORS for the
//                      site's origins only. No key, nothing else in it.
//   WS   /watch        newest frame, read-only; any message closes it
//   GET  /healthz      for Cloud Run
//
// What it never does: send StarMachine anything but a status code and
// the viewer numbers (X-Viewers, X-Viewer-Visits, -Visitors, -Peak);
// keep or log a viewer's address (a salted hash only, to count them); keep more than the newest frame; accept a JPEG that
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
    telemetryMaxBytes: num(env.TELEMETRY_MAX_BYTES, 1024 * 1024),
    minTelemetryMs: num(env.MIN_TELEMETRY_MS, 2000),
    deckFreshMs: num(env.DECK_FRESH_MS, 60000),
    deckWidth: num(env.DECK_WIDTH, 1600),
    deckHeight: num(env.DECK_HEIGHT, 900),
    deckQuality: num(env.DECK_QUALITY, 80),
    deckRender: env.DECK_RENDER || path.join(__dirname, 'deck', 'render'),
    // Phase 236: no built-in site. setup.sh sets it from relay.env, so
    // each relay names its own owner's pages.
    siteOrigins: (env.SITE_ORIGINS || '')
      .split(',').map((o) => o.trim().replace(/\/+$/, '')).filter((o) => /^https:\/\/[a-z0-9.-]+(:\d+)?$/i.test(o)),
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
  // No coordinates or elevation, whatever arrives (phase 236: the app no
  // longer sends them; an older app's are dropped here).
  if (Number.isInteger(s.bortle) && s.bortle >= 1 && s.bortle <= 9) out.bortle = s.bortle;
  return out;
}

// The app's caps on the deck's history (core/DeckJson.h kCap*): the relay
// keeps no more than the app does, so the deck drawn here is the app's.
const FEED_CAPS = { pts: 4320, marks: 200, hist: 60, sharp: 600, seeing: 600, writeHist: 60 };
const TRAIL_MS = 30 * 60000;
const FEED_ARRAYS = ['pts', 'marks', 'hist', 'sharp', 'seeing', 'writeHist', 'trail', 'aux', 'lines'];

// The viewer's status strip (core/StatusLine.h ToJson): [[text, "RRGGBB",
// prio, right, id], ...]. Only that shape, short printable text, at most 24
// fields; anything else drops the strip.
function cleanStrip(s) {
  if (!Array.isArray(s) || s.length > 24) return null;
  const out = [];
  for (const f of s) {
    if (!Array.isArray(f) || f.length < 5) return null;
    const [text, rgb, prio, right, id] = f;
    if (typeof text !== 'string' || !/^[0-9A-F]{6}$/.test(rgb) || !Number.isInteger(prio) ||
        typeof right !== 'boolean' || !Number.isInteger(id)) return null;
    const t = text.replace(/[\u0000-\u001f\u007f<>]/g, '').slice(0, 96);
    out.push([t, rgb, prio, right, id]);
  }
  return out;
}

// What StarMachine posts: {"v":3,"seq":N,"base":M,"utc":...,"site":{...},
// "feed":{...}}. Returns null for anything else. Only these top-level keys
// are kept; the feed is checked for shape here and read field by field by
// the renderer, which ignores anything it does not know.
function takeTelemetry(text) {
  let o;
  try { o = JSON.parse(text); } catch (e) { return null; }
  if (!o || typeof o !== 'object' || Array.isArray(o) || o.v !== 3) return null;
  if (!Number.isSafeInteger(o.seq) || o.seq < 1 || !Number.isSafeInteger(o.base) || o.base < 0) return null;
  const f = o.feed;
  if (f !== undefined) {
    if (!f || typeof f !== 'object' || Array.isArray(f)) return null;
    for (const k of FEED_ARRAYS) if (f[k] !== undefined && !Array.isArray(f[k])) return null;
  }
  return {
    seq: o.seq, base: o.base,
    utc: typeof o.utc === 'string' && /^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ$/.test(o.utc) ? o.utc : null,
    site: cleanSite(o.site),
    strip: cleanStrip(o.strip),
    feed: f || null,
  };
}

// A reading's feed onto the one kept: new history appended within the
// app's caps, the numbers of the moment replaced.
function mergeFeed(kept, add) {
  const out = { ...kept };
  for (const [k, v] of Object.entries(add)) {
    if (k === 'full') continue;
    if (k in FEED_CAPS) {
      const all = (Array.isArray(kept[k]) ? kept[k] : []).concat(v);
      out[k] = all.length > FEED_CAPS[k] ? all.slice(all.length - FEED_CAPS[k]) : all;
    } else if (k === 'trail') {
      const all = (Array.isArray(kept.trail) ? kept.trail : []).concat(v);
      const last = all.length && Array.isArray(all[all.length - 1]) ? Number(all[all.length - 1][0]) : 0;
      out.trail = all.filter((t) => Array.isArray(t) && last - Number(t[0]) <= TRAIL_MS);
    } else {
      out[k] = v;
    }
  }
  out.full = true;
  return out;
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

// The viewer tally: visits (sockets taken), distinct visitors, and the
// most watching at once, with when.
const VISITORS_MAX = 10000;
function newTally(startedAt) {
  return { startedAt, connections: 0, seen: new Set(), peak: 0, peakAt: null };
}
function tallyJson(t) {
  return { startedAt: t.startedAt, visits: t.connections, visitors: t.seen.size, peak: t.peak, peakAt: t.peakAt };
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
    feed: null, feedSeq: 0,   // the deck's feed as kept (whole), and the reading it is at
    deckMsg: null, deckAt: 0, deckVersion: 0, rendering: false, renderedVersion: 0,
    // Who watched (the owner, 2026-12-27: "Add it after 507", a running
    // total and the night's peak). A night starts with the first picture
    // after none for CAPTURED_FOR_MS. Kept in memory until the relay
    // restarts; each join, leave and night's end is also a log line, which
    // Cloud Logging keeps. Addresses are kept only as salted hashes, to
    // count distinct visitors, and never logged or shown.
    night: newTally(null),
    sinceStart: newTally(new Date().toISOString()),
  };
  const salt = crypto.randomBytes(16);
  function visitorKey(addr) {
    return crypto.createHash('sha256').update(salt).update(String(addr)).digest('base64').slice(0, 16);
  }
  function countJoin(addr) {
    const now = new Date().toISOString();
    const n = state.viewers.size;
    for (const t of [state.night, state.sinceStart]) {
      t.connections++;
      if (t.seen.size < VISITORS_MAX) t.seen.add(visitorKey(addr));
      if (n > t.peak) { t.peak = n; t.peakAt = now; }
    }
    console.log(`[relay] viewer joined: ${n} watching; tonight ${state.night.connections} visits, ` +
                `${state.night.seen.size} visitors, peak ${state.night.peak}`);
  }
  function startNight() {
    endNight();
    state.night = newTally(new Date().toISOString());
    console.log('[relay] night started: the first picture after a break');
  }
  function endNight() {
    const t = state.night;
    if (!t.startedAt) return;
    console.log(`[relay] night ended: ${t.connections} visits, ${t.seen.size} visitors, ` +
                `peak ${t.peak}${t.peakAt ? ' at ' + t.peakAt : ''}, started ${t.startedAt}`);
  }
  function viewerHeaders() {
    return {
      'X-Viewers': String(state.viewers.size),
      'X-Viewer-Visits': String(state.night.connections),
      'X-Viewer-Visitors': String(state.night.seen.size),
      'X-Viewer-Peak': String(state.night.peak),
    };
  }

  // Draw the newest reading, if anyone is watching and it is not drawn yet.
  // One at a time; a reading that lands meanwhile is drawn next.
  function maybeRender() {
    if (state.rendering || !state.telemetry || state.viewers.size === 0) return;
    if (state.renderedVersion === state.telemetryVersion) return;
    const v = state.telemetryVersion;
    const t = state.telemetry;
    if (!state.feed) {
      // A site line with no deck: still something to show.
      state.renderedVersion = v;
      state.deckMsg = JSON.stringify({ type: 'deck', at: new Date(state.telemetryAt).toISOString(), utc: t.utc,
                                       site: t.site, strip: t.strip });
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
          strip: t.strip, offsetMin: state.feed && Number.isInteger(state.feed.offsetMin) ? state.feed.offsetMin : null,
          meta: out.meta, jpeg: Buffer.from(out.jpeg).toString('base64'),
        });
        state.deckAt = Date.now();
        state.deckVersion++;
      } else {
        state.counts.renderFailed++;
      }
      maybeRender();
    };
    Promise.resolve(render(JSON.stringify(state.feed))).then(done, () => done(null));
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
      tonight: tallyJson(state.night),
      sinceStart: tallyJson(state.sinceStart),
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
          console.warn('[relay] telemetry refused 400: not a version 3 reading');
          return send(res, 400, '{"error":"reading"}');
        }
        if (t.feed) {
          if (t.feed.full === true) {
            state.feed = mergeFeed({}, t.feed);
          } else if (state.feed && t.base === state.feedSeq) {
            state.feed = mergeFeed(state.feed, t.feed);
          } else {
            // This reading builds on one the relay does not have (it
            // restarted, or one went missing): ask for the whole night.
            console.warn(`[relay] telemetry refused 409: builds on reading ${t.base}, the relay holds ${state.feedSeq}`);
            return send(res, 409, '{"error":"send it all"}');
          }
          state.feedSeq = t.seq;
        }
        state.telemetry = t;
        state.telemetryAt = Date.now();
        state.lastTelemetryAt = state.telemetryAt;
        state.telemetryVersion++;
        state.counts.telemetry++;
        if (state.counts.telemetry === 1) console.log('[relay] first telemetry reading taken');
        maybeRender();
        send(res, 204, '', 'text/plain', viewerHeaders());
      });
      return;
    }

    if (req.method === 'POST' && url.pathname === '/check') {
      // TEST CONNECTION in the app's PREFS (phase 236): the token is
      // checked and nothing else happens. No body is read or kept.
      req.resume();
      if (!authorized(req, 'check')) return send(res, 401, '{"error":"publish token"}');
      return send(res, 204, '', 'text/plain', viewerHeaders());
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
        if (stateName() === 'nothing') startNight();
        state.frame = buf;
        state.frameAt = Date.now();
        state.lastPublishAt = state.frameAt;
        state.version++;
        state.counts.published++;
        if (state.counts.published === 1) console.log('[relay] first picture taken');
        // The only thing StarMachine hears back: a status and a number.
        send(res, 204, '', 'text/plain', viewerHeaders());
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
      countJoin(addr);
      serveViewer(ws);
    });
  });

  function serveViewer(ws) {
    let sentVersion = -1;
    let sentDeck = -1;
    let lastStatus = 0;
    maybeRender();   // someone is watching now: draw the newest reading
    const period = Math.max(50, Math.round(1000 / Math.max(0.1, cfg.maxFps)));
    let left = false;
    const done = () => {
      clearInterval(timer);
      if (left) return;
      left = true;
      state.viewers.delete(ws);
      console.log(`[relay] viewer left: ${state.viewers.size} watching`);
    };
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

  return { server, state, status, cfg, wss, endNight };
}

if (require.main === module) {
  const cfg = config();
  if (!cfg.publishToken) console.warn('[relay] PUBLISH_TOKEN is not set: every publish will be refused');
  const { server, endNight } = createRelay(cfg);
  // Cloud Run stops an idle relay with SIGTERM: say what the night came to.
  process.on('SIGTERM', () => { endNight(); process.exit(0); });
  server.listen(cfg.port, () => {
    console.log(`[relay] listening on ${cfg.port}, viewer key ${cfg.viewerKey ? 'required' : 'not required (public)'}`);
  });
}

module.exports = { createRelay, config, checkJpeg, safeEqual, takeTelemetry, cleanSite, cleanStrip, mergeFeed, runRenderer, FEED_CAPS };
