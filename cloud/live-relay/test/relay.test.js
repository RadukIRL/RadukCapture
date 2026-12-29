'use strict';
// LV1a acceptance (docs/LIVE-VIEW-SPEC.md 11.3), against a relay on a
// loopback port and a fake publisher: the token, the JPEG checks, the
// rate guard, viewers that can only watch, the cap, and live -> captured
// -> nothing.

const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const path = require('path');
const WebSocket = require('ws');
const { createRelay, config, checkJpeg, takeTelemetry, cleanSite, cleanStrip, mergeFeed } = require('../server.js');
const { execFileSync } = require('child_process');

const SAMPLE = fs.readFileSync(path.join(__dirname, 'fixtures', 'sample.jpg'));
const TOKEN = 'a'.repeat(64);

async function start(over = {}, opts = {}) {
  const cfg = { ...config({}), publishToken: TOKEN, minPublishMs: 0, minTelemetryMs: 0, ...over };
  const relay = createRelay(cfg, opts);
  await new Promise((r) => relay.server.listen(0, '127.0.0.1', r));
  const base = `http://127.0.0.1:${relay.server.address().port}`;
  relay.base = base;
  relay.stop = () => new Promise((r) => {
    for (const ws of relay.wss.clients) ws.terminate();
    relay.server.close(r);
    relay.server.closeAllConnections && relay.server.closeAllConnections();
  });
  return relay;
}

function publish(base, body, token = TOKEN) {
  return fetch(base + '/publish', {
    method: 'POST',
    headers: { Authorization: 'Bearer ' + token, 'Content-Type': 'image/jpeg' },
    body,
  });
}

function viewer(base, q = '') {
  const ws = new WebSocket(base.replace('http', 'ws') + '/watch' + q);
  ws.msgs = [];
  ws.on('message', (d, isBinary) => ws.msgs.push(isBinary ? Buffer.from(d) : JSON.parse(d.toString())));
  ws.closed = new Promise((r) => ws.on('close', (code) => r(code)));
  ws.opened = new Promise((r, j) => { ws.on('open', r); ws.on('error', j); });
  return ws;
}

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

test('a publish without the right token is refused', async () => {
  const r = await start();
  try {
    assert.strictEqual((await publish(r.base, SAMPLE, 'wrong')).status, 401);
    assert.strictEqual((await publish(r.base, SAMPLE, '')).status, 401);
    const none = await start({ publishToken: '' });
    assert.strictEqual((await publish(none.base, SAMPLE, '')).status, 401, 'no token configured refuses all');
    await none.stop();
  } finally { await r.stop(); }
});

test('only a plain JPEG within the size limit is taken', async () => {
  const r = await start({ maxBytes: 20000 });
  try {
    assert.strictEqual((await publish(r.base, Buffer.from('hello'))).status, 415);
    assert.strictEqual((await publish(r.base, Buffer.alloc(30000, 1))).status, 413);
    // An APP1 (EXIF) segment straight after SOI: could carry a location.
    const exif = Buffer.concat([Buffer.from([0xff, 0xd8, 0xff, 0xe1, 0x00, 0x08]), Buffer.from('Exif\0\0'), SAMPLE.subarray(2)]);
    assert.strictEqual(checkJpeg(exif), 'metadata segment');
    assert.strictEqual((await publish(r.base, exif)).status, 415);
    const ok = await publish(r.base, SAMPLE);
    assert.strictEqual(ok.status, 204);
    assert.strictEqual(ok.headers.get('x-viewers'), '0');
  } finally { await r.stop(); }
});

test('publishing faster than the guard is told to slow down', async () => {
  const r = await start({ minPublishMs: 500 });
  try {
    assert.strictEqual((await publish(r.base, SAMPLE)).status, 204);
    assert.strictEqual((await publish(r.base, SAMPLE)).status, 429);
  } finally { await r.stop(); }
});

test('status goes live, then captured, then nothing', async () => {
  const r = await start({ liveForMs: 150, capturedForMs: 400 });
  try {
    const st = async () => (await (await fetch(r.base + '/status.json')).json()).state;
    assert.strictEqual(await st(), 'nothing');
    await publish(r.base, SAMPLE);
    assert.strictEqual(await st(), 'live');
    await sleep(250);
    assert.strictEqual(await st(), 'captured');
    await sleep(300);
    assert.strictEqual(await st(), 'nothing');
  } finally { await r.stop(); }
});

test('a viewer gets the frame and the viewer count reaches the publisher', async () => {
  const r = await start();
  try {
    const v = viewer(r.base);
    await v.opened;
    await publish(r.base, SAMPLE);
    for (let i = 0; i < 40 && !v.msgs.some(Buffer.isBuffer); i++) await sleep(50);
    const frame = v.msgs.find(Buffer.isBuffer);
    assert.ok(frame && frame.equals(SAMPLE), 'the same bytes arrive');
    assert.ok(v.msgs.some((m) => !Buffer.isBuffer(m) && m.viewers === 1));
    const res = await publish(r.base, SAMPLE);
    assert.strictEqual(res.headers.get('x-viewers'), '1');
    v.close();
  } finally { await r.stop(); }
});

test('the relay counts tonight\'s visits, visitors and peak, and starts a new night after a break', async () => {
  const r = await start({ liveForMs: 100, capturedForMs: 300, maxPerAddress: 5 });
  try {
    const st = async () => (await (await fetch(r.base + '/status.json')).json());
    await publish(r.base, SAMPLE);
    const a = viewer(r.base), b = viewer(r.base);
    await a.opened; await b.opened;
    a.close();
    await a.closed;
    await sleep(30);
    const c = viewer(r.base);
    await c.opened;
    const s1 = await st();
    assert.strictEqual(s1.viewers, 2);
    assert.strictEqual(s1.tonight.visits, 3, 'three sockets taken tonight');
    assert.strictEqual(s1.tonight.visitors, 1, 'all from one address: one visitor');
    assert.strictEqual(s1.tonight.peak, 2, 'never more than two at once');
    assert.ok(s1.tonight.peakAt && s1.tonight.startedAt);
    assert.strictEqual(s1.sinceStart.visits, 3);
    assert.ok(!JSON.stringify(s1).includes('127.0.0.1'), 'no address is shown');
    // The publisher hears tonight's numbers with each picture.
    const res = await publish(r.base, SAMPLE);
    assert.strictEqual(res.headers.get('x-viewers'), '2');
    assert.strictEqual(res.headers.get('x-viewer-visits'), '3');
    assert.strictEqual(res.headers.get('x-viewer-visitors'), '1');
    assert.strictEqual(res.headers.get('x-viewer-peak'), '2');
    b.close(); c.close();
    await b.closed; await c.closed;
    // No picture for longer than CAPTURED_FOR_MS: the next one starts a new night.
    await sleep(400);
    await publish(r.base, SAMPLE);
    const s2 = await st();
    assert.strictEqual(s2.tonight.visits, 0, 'a new night starts at zero');
    assert.strictEqual(s2.tonight.peak, 0);
    assert.notStrictEqual(s2.tonight.startedAt, s1.tonight.startedAt);
    assert.strictEqual(s2.sinceStart.visits, 3, 'the total since the relay started stays');
    assert.strictEqual(s2.sinceStart.peak, 2);
    // The site's public status still says only whether it is live.
    const pub = await (await fetch(r.base + '/public-status.json')).json();
    assert.deepStrictEqual(Object.keys(pub), ['live']);
  } finally { await r.stop(); }
});

test('a viewer that sends anything is closed', async () => {
  const r = await start();
  try {
    const v = viewer(r.base);
    await v.opened;
    v.send('{"cmd":"mount_slew"}');
    assert.strictEqual(await v.closed, 1008);
    await sleep(50);
    assert.strictEqual(r.state.viewers.size, 0);
  } finally { await r.stop(); }
});

test('the viewer cap and the per-address cap hold', async () => {
  const r = await start({ maxViewers: 2, maxPerAddress: 5 });
  try {
    const a = viewer(r.base), b = viewer(r.base);
    await a.opened; await b.opened;
    const c = viewer(r.base);
    assert.strictEqual(await c.closed, 4409);
    a.close(); b.close();
  } finally { await r.stop(); }
  const r2 = await start({ maxViewers: 10, maxPerAddress: 1 });
  try {
    const a = viewer(r2.base);
    await a.opened;
    const b = viewer(r2.base);
    assert.strictEqual(await b.closed, 4409);
    a.close();
  } finally { await r2.stop(); }
});

test('with a viewer key, page, status and socket need it', async () => {
  const r = await start({ viewerKey: 'k'.repeat(24) });
  try {
    assert.strictEqual((await fetch(r.base + '/')).status, 403);
    assert.strictEqual((await fetch(r.base + '/status.json?key=nope')).status, 403);
    const page = await fetch(r.base + '/?key=' + 'k'.repeat(24));
    assert.strictEqual(page.status, 200);
    const html = await page.text();
    for (const w of ['<button', '<input', '<form', 'http://', 'https://']) assert.ok(!html.includes(w), w);
    assert.match(page.headers.get('content-security-policy'), /connect-src 'self'/);
    const bad = viewer(r.base, '?key=nope');
    assert.strictEqual(await bad.closed, 4403);
    const good = viewer(r.base, '?key=' + 'k'.repeat(24));
    await good.opened;
    good.close();
  } finally { await r.stop(); }
});

test('nothing else is served', async () => {
  const r = await start();
  try {
    for (const p of ['/../server.js', '/server.js', '/public/index.html', '/publish']) {
      const res = await fetch(r.base + p);
      assert.strictEqual(res.status, 404, p);
    }
    assert.strictEqual((await fetch(r.base + '/healthz')).status, 200);
  } finally { await r.stop(); }
});

test('the site reads a public status that never shows a private test', async () => {
  const site = 'https://radukcapture.com';
  const r = await start({ viewerKey: 'k'.repeat(24), siteOrigins: [site] });
  try {
    await publish(r.base, SAMPLE);
    const res = await fetch(r.base + '/public-status.json', { headers: { Origin: site } });
    assert.strictEqual(res.headers.get('access-control-allow-origin'), site);
    assert.deepStrictEqual(await res.json(), { live: false }, 'keyed relay: not public, so not live');
    const other = await fetch(r.base + '/public-status.json', { headers: { Origin: 'https://evil.example' } });
    assert.strictEqual(other.headers.get('access-control-allow-origin'), null);
  } finally { await r.stop(); }
  const pub = await start({ siteOrigins: [site] });
  try {
    assert.deepStrictEqual(await (await fetch(pub.base + '/public-status.json')).json(), { live: false });
    await publish(pub.base, SAMPLE);
    assert.deepStrictEqual(await (await fetch(pub.base + '/public-status.json')).json(), { live: true });
  } finally { await pub.stop(); }
});

test('a socket from another web page is refused; the site and scripts are not', async () => {
  const site = 'https://radukcapture.com';
  const r = await start({ siteOrigins: [site] });
  try {
    const url = r.base.replace('http', 'ws') + '/watch';
    const bad = new WebSocket(url, { origin: 'https://evil.example' });
    const badResult = await new Promise((res) => { bad.on('error', () => res('refused')); bad.on('open', () => res('open')); });
    assert.strictEqual(badResult, 'refused');
    const good = new WebSocket(url, { origin: site });
    await new Promise((res, rej) => { good.on('open', res); good.on('error', rej); });
    good.close();
    const script = viewer(r.base);
    await script.opened;
    script.close();
  } finally { await r.stop(); }
});

// ── 2026-12-27: the Telemetry deck on the live page ─────────────────

// The sample night as StarMachine sends it (tests/telemetry_deck.cpp
// --feed): the whole night in one reading, and the same night as a first
// reading 5 s short of it and the reading after.
const FULL = fs.readFileSync(path.join(__dirname, 'fixtures', 'full.json'), 'utf8');
const PART_A = fs.readFileSync(path.join(__dirname, 'fixtures', 'a.json'), 'utf8');
const PART_B = fs.readFileSync(path.join(__dirname, 'fixtures', 'b.json'), 'utf8');
const SITE = { name: 'Anthem, AZ', lat: 33.86, lon: -112.12, elev_m: 570, bortle: 6 };

function telemetry(base, body, token = TOKEN) {
  return fetch(base + '/telemetry', {
    method: 'POST',
    headers: { Authorization: 'Bearer ' + token, 'Content-Type': 'application/json' },
    body: typeof body === 'string' ? body : JSON.stringify(body),
  });
}
const STRIP = [['LIVE', '7DB38E', 1, false, 1], ['38.2 FPS', '8FA7C4', 2, false, 4],
               ['22:41:00  \u00B7  05:41 UTC', 'E2E2DF', 2, true, 11], ['[Jupiter]', '8FA7C4', 6, true, 12]];
function reading(seq, base, feed) {
  return '{"v":3,"seq":' + seq + ',"base":' + base + ',"utc":"2026-12-27T05:00:00Z","site":' +
         JSON.stringify(SITE) + ',"strip":' + JSON.stringify(STRIP) + ',"feed":' + feed + '}';
}
const fakeRender = (calls) => async (feedJson) => {
  calls.push(feedJson);
  return { meta: { W: 1600, H: 900, scenes: [] }, jpeg: SAMPLE };
};

test('a reading is about 5 KB after the first', () => {
  assert.ok(PART_B.length < 6 * 1024, `${PART_B.length} bytes`);
  assert.strictEqual(JSON.parse(PART_B).full, false);
  assert.strictEqual(JSON.parse(FULL).full, true);
});

test('a reading needs the publish token, and must be a version 3 reading', async () => {
  const r = await start({}, { render: fakeRender([]) });
  try {
    assert.strictEqual((await telemetry(r.base, reading(1, 0, FULL), 'wrong')).status, 401);
    assert.strictEqual((await telemetry(r.base, 'not json')).status, 400);
    assert.strictEqual((await telemetry(r.base, { v: 2, seq: 1, base: 0 })).status, 400);
    assert.strictEqual((await telemetry(r.base, { v: 3, seq: 0, base: 0 })).status, 400);
    assert.strictEqual((await telemetry(r.base, { v: 3, seq: 1, base: 0, feed: [1] })).status, 400);
    assert.strictEqual((await telemetry(r.base, { v: 3, seq: 1, base: 0, feed: { pts: 'x' } })).status, 400);
    const ok = await telemetry(r.base, reading(1, 0, FULL));
    assert.strictEqual(ok.status, 204);
    assert.strictEqual(ok.headers.get('x-viewers'), '0');
  } finally { await r.stop(); }
});

test('a reading that builds on one the relay lacks is answered 409', async () => {
  const r = await start({}, { render: fakeRender([]) });
  try {
    assert.strictEqual((await telemetry(r.base, reading(2, 1, PART_B))).status, 409, 'nothing held yet');
    assert.strictEqual((await telemetry(r.base, reading(3, 0, PART_A))).status, 204, 'a full reading is always taken');
    assert.strictEqual((await telemetry(r.base, reading(4, 2, PART_B))).status, 409, 'the wrong base');
    assert.strictEqual((await telemetry(r.base, reading(4, 3, PART_B))).status, 204, 'the right base');
    assert.strictEqual(r.state.feedSeq, 4);
  } finally { await r.stop(); }
});

test('readings are size-limited and rate-limited', async () => {
  const r = await start({ telemetryMaxBytes: 1000, minTelemetryMs: 500 }, { render: fakeRender([]) });
  try {
    assert.strictEqual((await telemetry(r.base, reading(1, 0, FULL))).status, 413);
    assert.strictEqual((await telemetry(r.base, { v: 3, seq: 1, base: 0 })).status, 204);
    assert.strictEqual((await telemetry(r.base, { v: 3, seq: 2, base: 1 })).status, 429);
  } finally { await r.stop(); }
});

test('the relay keeps the history within the app\'s caps', () => {
  const kept = mergeFeed({}, { full: true, pts: [[1], [2]], hist: Array(58).fill(['a', 0]), sharp: Array(600).fill(1),
                               trail: [[0, 1, 2]], cap: { fps: 1 } });
  const next = mergeFeed(kept, { full: false, pts: [[3]], hist: Array(5).fill(['b', 0]), sharp: [2, 2, 2],
                                 trail: [[31 * 60000, 1, 2]], cap: { fps: 2 } });
  assert.deepStrictEqual(next.pts, [[1], [2], [3]]);
  assert.strictEqual(next.hist.length, 60);
  assert.strictEqual(next.hist[59][0], 'b');
  assert.strictEqual(next.sharp.length, 600);
  assert.strictEqual(next.sharp[599], 2);
  assert.deepStrictEqual(next.trail, [[31 * 60000, 1, 2]], 'the trail keeps 30 minutes');
  assert.strictEqual(next.cap.fps, 2, 'the numbers of the moment are replaced');
  assert.strictEqual(next.full, true);
});

test('only the place name and Bortle reach a viewer: no coordinates (236)', () => {
  const t = takeTelemetry(JSON.stringify({
    v: 3, seq: 1, base: 0, utc: 'yesterday', host: 'STARMACHINE', path: 'D:\\\\x',
    site: { name: 'Anthem, AZ<script>', lat: 33.8560429, lon: -112.1167467, elev_m: 567.84, bortle: 6, station: 'KDVT', street: 'x' },
  }));
  assert.deepStrictEqual(Object.keys(t).sort(), ['base', 'feed', 'seq', 'site', 'strip', 'utc']);
  assert.strictEqual(t.utc, null, 'a utc that is not ISO is dropped');
  assert.deepStrictEqual(t.site, { name: 'Anthem, AZscript', bortle: 6 }, 'an older app\'s coordinates are dropped');
  assert.strictEqual(cleanSite({ name: '' }), null);
  assert.deepStrictEqual(cleanSite({ name: 'X', lat: 20, lon: 30, bortle: 11, elev_m: 500 }), { name: 'X' });
});

test('TEST CONNECTION: /check takes the token and publishes nothing (236)', async () => {
  const r = await start();
  try {
    const check = (token) => fetch(r.base + '/check', { method: 'POST', headers: { Authorization: 'Bearer ' + token } });
    assert.strictEqual((await check('wrong')).status, 401);
    const ok = await check(TOKEN);
    assert.strictEqual(ok.status, 204);
    assert.strictEqual(ok.headers.get('x-viewers'), '0');
    assert.strictEqual(r.state.counts.published, 0, 'nothing published');
    assert.strictEqual((await (await fetch(r.base + '/status.json')).json()).state, 'nothing');
    // What the app falls back to on an older relay: an empty publish is
    // refused after the token is checked (415), and nothing is kept.
    assert.strictEqual((await publish(r.base, Buffer.alloc(0))).status, 415);
    assert.strictEqual((await publish(r.base, Buffer.alloc(0), 'wrong')).status, 401);
    assert.strictEqual(r.state.counts.published, 0);
  } finally { await r.stop(); }
});

test('site origins come from SITE_ORIGINS only, https and no path (236)', () => {
  assert.deepStrictEqual(config({}).siteOrigins, [], 'no built-in site');
  assert.deepStrictEqual(config({ SITE_ORIGINS: 'https://example.com/, https://www.example.com:8443,http://x.com,https://a.com/live,javascript:1' }).siteOrigins,
                         ['https://example.com', 'https://www.example.com:8443']);
});

test('the strip keeps only its own shape', () => {
  assert.deepStrictEqual(cleanStrip(STRIP), STRIP);
  assert.deepStrictEqual(cleanStrip([['a<b>\u0007c', 'E2E2DF', 1, false, 0]]), [['abc', 'E2E2DF', 1, false, 0]]);
  assert.strictEqual(cleanStrip([['x', 'red', 1, false, 0]]), null);
  assert.strictEqual(cleanStrip([['x', 'E2E2DF', 1, 'no', 0]]), null);
  assert.strictEqual(cleanStrip(Array(25).fill(['x', 'E2E2DF', 1, false, 0])), null);
  assert.strictEqual(cleanStrip('LIVE'), null);
});

test('the deck is drawn only while someone watches, and every viewer gets it', async () => {
  const calls = [];
  const r = await start({}, { render: fakeRender(calls) });
  try {
    await telemetry(r.base, reading(1, 0, PART_A));
    await sleep(50);
    assert.strictEqual(calls.length, 0, 'nobody watching: nothing drawn');
    const v = viewer(r.base);
    await v.opened;
    for (let i = 0; i < 40 && !v.msgs.some((m) => m.type === 'deck'); i++) await sleep(50);
    const d = v.msgs.find((m) => m.type === 'deck');
    assert.ok(d, 'the viewer gets the deck');
    assert.strictEqual(calls.length, 1);
    assert.strictEqual(JSON.parse(calls[0]).full, true, 'the renderer gets the whole feed');
    assert.deepStrictEqual(d.site, { name: SITE.name, bortle: SITE.bortle }, 'no coordinates reach a viewer');
    assert.deepStrictEqual(d.strip, STRIP, 'the viewer\'s strip, planet name and all');
    assert.strictEqual(d.offsetMin, -420, 'the PC\'s offset, for the strip\'s clock');
    assert.strictEqual(Buffer.from(d.jpeg, 'base64').equals(SAMPLE), true);
    // The next reading: drawn again from the kept history, and sent again.
    await telemetry(r.base, reading(2, 1, PART_B));
    for (let i = 0; i < 40 && v.msgs.filter((m) => m.type === 'deck').length < 2; i++) await sleep(50);
    assert.strictEqual(v.msgs.filter((m) => m.type === 'deck').length, 2);
    assert.deepStrictEqual(JSON.parse(calls[1]), JSON.parse(JSON.stringify(mergeFeed(JSON.parse(PART_A), JSON.parse(PART_B)))));
    // A late viewer gets the newest deck at once, with no new drawing.
    const late = viewer(r.base);
    await late.opened;
    for (let i = 0; i < 40 && !late.msgs.some((m) => m.type === 'deck'); i++) await sleep(50);
    assert.ok(late.msgs.some((m) => m.type === 'deck'));
    assert.strictEqual(calls.length, 2);
    v.close(); late.close();
  } finally { await r.stop(); }
});

test('a stale deck is not sent, and a failed drawing sends nothing', async () => {
  const r = await start({ deckFreshMs: 100 }, { render: async () => null });
  try {
    const v = viewer(r.base);
    await v.opened;
    await telemetry(r.base, reading(1, 0, FULL));
    await sleep(300);
    assert.ok(!v.msgs.some((m) => m.type === 'deck'));
    assert.strictEqual(r.state.counts.renderFailed, 1);
    v.close();
  } finally { await r.stop(); }
  const r2 = await start({ deckFreshMs: 100 }, { render: fakeRender([]) });
  try {
    await telemetry(r2.base, reading(1, 0, FULL));
    await sleep(200);
    const v = viewer(r2.base);
    await v.opened;
    await sleep(300);
    assert.ok(!v.msgs.some((m) => m.type === 'deck'), 'a reading older than DECK_FRESH_MS is not shown');
    v.close();
  } finally { await r2.stop(); }
});

// The real renderer, when it can be built here (a C++17 compiler): the
// app's deck code draws the sample night, and a night sent as a first
// reading and the next draws the same deck as the night sent whole.
test('the real deck renderer draws the sample night, the same whole or in parts', async (t) => {
  const deckDir = path.join(__dirname, '..', 'deck');
  const bin = path.join(require('os').tmpdir(), 'rc-deck-render-test');
  try {
    execFileSync('g++', ['-std=c++17', '-O1', '-o', bin, path.join(deckDir, 'render.cpp')], { stdio: 'ignore' });
  } catch (e) { t.skip('no C++ compiler here'); return; }
  const draw = async (readings) => {
    const r = await start({ deckRender: bin, deckWidth: 1280, deckHeight: 720 });
    try {
      for (const body of readings) assert.strictEqual((await telemetry(r.base, body)).status, 204);
      const v = viewer(r.base);
      await v.opened;
      for (let i = 0; i < 100 && !v.msgs.some((m) => m.type === 'deck'); i++) await sleep(50);
      v.close();
      return v.msgs.find((m) => m.type === 'deck');
    } finally { await r.stop(); }
  };
  const whole = await draw([reading(1, 0, FULL)]);
  assert.ok(whole && whole.meta && whole.jpeg, 'a deck arrives');
  assert.strictEqual(whole.meta.W, 1280);
  assert.deepStrictEqual(whole.meta.scenes.map((s) => s.title),
    ['FOCUS AND TEMPERATURE', 'SKY AND MOUNT', 'HISTOGRAM', 'SHARPNESS AND SEEING', 'CAPTURE', 'WEATHER']);
  const words = JSON.stringify(whole.meta);
  for (const w of ['AIRMASS', 'FOCUS', 'SEEING', 'FPS', 'REC 02:13']) assert.ok(words.includes(w), w);
  // Phase 240.0: the weather window's reading, as the app's WEATHER scene
  // draws it, and never its REFRESH (the page has no command path).
  const wx = whole.meta.scenes.find((s) => s.title === 'WEATHER');
  const wxWords = JSON.stringify(wx.labels);
  for (const w of ['GO', 'Dew risk', 'elevated', '7Timer', 'Leoben, 4 min old']) assert.ok(wxWords.includes(w), w);
  assert.ok(!words.includes('REFRESH'), 'no REFRESH on the live page');
  assert.strictEqual(checkJpeg(Buffer.from(whole.jpeg, 'base64')), null, 'a plain JPEG');
  const parts = await draw([reading(1, 0, PART_A), reading(2, 1, PART_B)]);
  assert.deepStrictEqual(parts.meta, whole.meta, 'the same words, in the same places');
  assert.ok(Buffer.from(parts.jpeg, 'base64').equals(Buffer.from(whole.jpeg, 'base64')), 'the same picture');
});
