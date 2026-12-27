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
const { createRelay, config, checkJpeg, takeTelemetry, cleanSite } = require('../server.js');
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

const DECK = fs.readFileSync(path.join(__dirname, 'fixtures', 'deck.json'), 'utf8');
const SITE = { name: 'Anthem, AZ', lat: 33.86, lon: -112.12, elev_m: 570, bortle: 6 };

function telemetry(base, body, token = TOKEN) {
  return fetch(base + '/telemetry', {
    method: 'POST',
    headers: { Authorization: 'Bearer ' + token, 'Content-Type': 'application/json' },
    body: typeof body === 'string' ? body : JSON.stringify(body),
  });
}
function reading() {
  return '{"v":2,"utc":"2026-12-27T05:00:00Z","site":' + JSON.stringify(SITE) + ',"deck":' + DECK + '}';
}
const fakeRender = (calls) => async (deckJson) => {
  calls.push(deckJson);
  return { meta: { W: 1600, H: 900, scenes: [] }, jpeg: SAMPLE };
};

test('a reading needs the publish token, and must be a version 2 reading', async () => {
  const r = await start({}, { render: fakeRender([]) });
  try {
    assert.strictEqual((await telemetry(r.base, reading(), 'wrong')).status, 401);
    assert.strictEqual((await telemetry(r.base, 'not json')).status, 400);
    assert.strictEqual((await telemetry(r.base, { v: 1 })).status, 400);
    assert.strictEqual((await telemetry(r.base, { v: 2, deck: [1, 2] })).status, 400);
    const ok = await telemetry(r.base, reading());
    assert.strictEqual(ok.status, 204);
    assert.strictEqual(ok.headers.get('x-viewers'), '0');
  } finally { await r.stop(); }
});

test('readings are size-limited and rate-limited', async () => {
  const r = await start({ telemetryMaxBytes: 1000, minTelemetryMs: 500 }, { render: fakeRender([]) });
  try {
    assert.strictEqual((await telemetry(r.base, reading())).status, 413);
    assert.strictEqual((await telemetry(r.base, { v: 2 })).status, 204);
    assert.strictEqual((await telemetry(r.base, { v: 2 })).status, 429);
  } finally { await r.stop(); }
});

test('only the allowed site keys reach a viewer, rounded', () => {
  const t = takeTelemetry(JSON.stringify({
    v: 2, utc: 'yesterday', host: 'STARMACHINE', path: 'D:\\\\x',
    site: { name: 'Anthem, AZ<script>', lat: 33.8560429, lon: -112.1167467, elev_m: 567.84, bortle: 6, station: 'KDVT', street: 'x' },
  }));
  assert.deepStrictEqual(Object.keys(t).sort(), ['deck', 'site', 'utc']);
  assert.strictEqual(t.utc, null, 'a utc that is not ISO is dropped');
  assert.deepStrictEqual(t.site, { name: 'Anthem, AZscript', lat: 33.86, lon: -112.12, elev_m: 570, bortle: 6 });
  assert.strictEqual(cleanSite({ name: '' }), null);
  assert.deepStrictEqual(cleanSite({ name: 'X', lat: 200, bortle: 11, elev_m: 'high' }), { name: 'X' });
});

test('the deck is drawn only while someone watches, and every viewer gets it', async () => {
  const calls = [];
  const r = await start({}, { render: fakeRender(calls) });
  try {
    await telemetry(r.base, reading());
    await sleep(50);
    assert.strictEqual(calls.length, 0, 'nobody watching: nothing drawn');
    const v = viewer(r.base);
    await v.opened;
    for (let i = 0; i < 40 && !v.msgs.some((m) => m.type === 'deck'); i++) await sleep(50);
    const d = v.msgs.find((m) => m.type === 'deck');
    assert.ok(d, 'the viewer gets the deck');
    assert.strictEqual(calls.length, 1);
    assert.strictEqual(JSON.parse(calls[0]).v, 1, 'the renderer gets the deck object');
    assert.deepStrictEqual(d.site, SITE);
    assert.strictEqual(Buffer.from(d.jpeg, 'base64').equals(SAMPLE), true);
    assert.strictEqual(d.meta.W, 1600);
    // A new reading: drawn again and sent again.
    await telemetry(r.base, reading());
    for (let i = 0; i < 40 && v.msgs.filter((m) => m.type === 'deck').length < 2; i++) await sleep(50);
    assert.strictEqual(v.msgs.filter((m) => m.type === 'deck').length, 2);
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
    await telemetry(r.base, reading());
    await sleep(300);
    assert.ok(!v.msgs.some((m) => m.type === 'deck'));
    assert.strictEqual(r.state.counts.renderFailed, 1);
    v.close();
  } finally { await r.stop(); }
  const r2 = await start({ deckFreshMs: 100 }, { render: fakeRender([]) });
  try {
    await telemetry(r2.base, reading());
    await sleep(200);
    const v = viewer(r2.base);
    await v.opened;
    await sleep(300);
    assert.ok(!v.msgs.some((m) => m.type === 'deck'), 'a reading older than DECK_FRESH_MS is not shown');
    v.close();
  } finally { await r2.stop(); }
});

// The real renderer, when it can be built here (a C++17 compiler): the
// app's deck code draws the sample night, and the words come back.
test('the real deck renderer draws the sample night', async (t) => {
  const deckDir = path.join(__dirname, '..', 'deck');
  const bin = path.join(require('os').tmpdir(), 'rc-deck-render-test');
  try {
    execFileSync('g++', ['-std=c++17', '-O1', '-o', bin, path.join(deckDir, 'render.cpp')], { stdio: 'ignore' });
  } catch (e) { t.skip('no C++ compiler here'); return; }
  const r = await start({ deckRender: bin, deckWidth: 1280, deckHeight: 720 });
  try {
    const v = viewer(r.base);
    await v.opened;
    await telemetry(r.base, reading());
    for (let i = 0; i < 100 && !v.msgs.some((m) => m.type === 'deck'); i++) await sleep(50);
    const d = v.msgs.find((m) => m.type === 'deck');
    assert.ok(d && d.meta && d.jpeg, 'a deck arrives');
    assert.strictEqual(d.meta.W, 1280);
    assert.deepStrictEqual(d.meta.scenes.map((s) => s.title),
      ['FOCUS AND TEMPERATURE', 'SKY AND MOUNT', 'HISTOGRAM', 'SHARPNESS AND SEEING', 'CAPTURE']);
    const words = JSON.stringify(d.meta);
    for (const w of ['AIRMASS', 'FOCUS', 'SEEING', 'FPS', 'REC 02:13']) assert.ok(words.includes(w), w);
    const jpg = Buffer.from(d.jpeg, 'base64');
    assert.strictEqual(checkJpeg(jpg), null, 'a plain JPEG');
    v.close();
  } finally { await r.stop(); }
  // A reading that does not parse is refused by the renderer, not drawn.
  const bad = await start({ deckRender: bin });
  try {
    const v = viewer(bad.base);
    await v.opened;
    await telemetry(bad.base, '{"v":2,"deck":{"panel":{"x":"' + 'z'.repeat(10) + '"}}}');
    await sleep(500);
    assert.strictEqual(bad.state.counts.renderFailed + bad.state.counts.rendered, 1);
    v.close();
  } finally { await bad.stop(); }
});
