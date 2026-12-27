// ============================================================
// site/public/deck.js -- the Telemetry deck on the live page (2026-12-27)
//
// The owner: "Recreate the same telemetry panels though, and from here
// forward I want those maintained as the same. This way when I am at a
// star party I can just give people my website."
//
// The panels are not drawn here. The relay draws them in the cloud with
// RadukCapture's own deck code (cloud/live-relay/deck/render.cpp, built
// from src/core) and sends the picture with its layout and words. This
// file only puts the words over the picture the way the app's Telemetry
// window does (gui/TelemetryDeck.h, and tools/deck_mockup.py, which
// draws the mock-ups the same way): the same fonts, sizes and colours.
// So a panel changed in the app changes here with the next relay deploy.
//
// window.RadukDeck.show(msg) takes the relay's {"type":"deck"} message.
// ============================================================
(function () {
  'use strict';

  var FONTS = [
    ['RCMono', '/fonts/SpaceMono-Regular.ttf', '400'],
    ['RCMono', '/fonts/SpaceMono-Bold.ttf', '700'],
    ['RCCond', '/fonts/BarlowCondensed-Regular.ttf', '400'],
    ['RCCond', '/fonts/BarlowCondensed-Bold.ttf', '700'],
  ];
  var fontsReady = null;
  function loadFonts() {
    if (fontsReady) return fontsReady;
    if (!window.FontFace || !document.fonts) { fontsReady = Promise.resolve(); return fontsReady; }
    fontsReady = Promise.all(FONTS.map(function (f) {
      var ff = new FontFace(f[0], 'url(' + f[1] + ')', { weight: f[2] });
      return ff.load().then(function (x) { document.fonts.add(x); }, function () {});
    }));
    return fontsReady;
  }

  function rgb(hex, a) {
    var v = parseInt(hex, 16) || 0;
    return 'rgba(' + ((v >> 16) & 255) + ',' + ((v >> 8) & 255) + ',' + (v & 255) + ',' + (a === undefined ? 1 : a) + ')';
  }

  // The words, over the cloud's picture. m is the renderer's layout.
  function drawText(ctx, m) {
    var pad = m.pad, titlePx = m.titlePx;
    var body = '400 ' + m.textPx + 'px RCMono';
    var small = '400 ' + titlePx + 'px RCMono';
    var big = '700 ' + m.bigPx + 'px RCMono';
    var title = '700 ' + (titlePx * 1.25) + 'px RCCond';
    ctx.textBaseline = 'middle';

    // The header: TELEMETRY, the clock, REC and its timer (or LIVE).
    var hx = m.header[0], hy = m.header[1], hh = m.header[3];
    var x = hx + pad * 1.6, cy = hy + hh / 2;
    (m.head || []).forEach(function (h) {
      ctx.font = h.big ? big : title;
      if (h.dot) {
        var r = m.bigPx * 0.22;
        ctx.fillStyle = rgb(h.rgb);
        ctx.beginPath(); ctx.arc(x + r, cy, r, 0, Math.PI * 2); ctx.fill();
        x += 2 * r + pad;
      }
      ctx.fillStyle = rgb(h.rgb);
      ctx.textAlign = 'left';
      ctx.fillText(h.text, x, cy);
      x += ctx.measureText(h.text).width + pad * 3;
    });

    ctx.textBaseline = 'top';
    (m.scenes || []).forEach(function (s) {
      var sx = s.box[0], sy = s.box[1], sw = s.box[2];
      var vx = s.view[0], vy = s.view[1];
      // The title and its key; the ribbons carry the dock's lines along it.
      var t = s.key + '  ' + s.title;
      ctx.font = title; ctx.textAlign = 'left'; ctx.fillStyle = rgb('8E9096');
      ctx.fillText(t, sx + pad * 1.4, sy + pad * 0.7);
      if (s.key === '1' && m.lines && m.lines.length) {
        var lx = sx + pad * 1.4 + ctx.measureText(t).width + pad * 3;
        ctx.font = small;
        for (var i = 0; i < m.lines.length; i++) {
          var w = ctx.measureText(m.lines[i].text).width;
          if (lx + w > sx + sw - pad) break;
          ctx.fillStyle = rgb(m.lines[i].rgb);
          ctx.fillText(m.lines[i].text, lx, sy + pad * 0.7 + titlePx * 0.15);
          lx += w + pad * 3;
        }
      }
      // The scene's own labels, with the window's dark halo under them.
      (s.labels || []).forEach(function (l) {
        var f = l[5] === 1 ? small : l[5] === 2 ? '700 ' + s.big + 'px RCMono' : body;
        ctx.font = f;
        ctx.textAlign = l[4] === 1 ? 'center' : l[4] === 2 ? 'right' : 'left';
        var ax = vx + l[0], ay = vy + l[1];
        ctx.fillStyle = 'rgba(8,9,11,0.78)';
        ctx.fillText(l[6], ax - 1, ay); ctx.fillText(l[6], ax + 1, ay);
        ctx.fillText(l[6], ax, ay - 1); ctx.fillText(l[6], ax, ay + 1);
        ctx.fillStyle = rgb(l[2], l[3]);
        ctx.fillText(l[6], ax, ay);
      });
    });
  }

  function siteLine(s) {
    if (!s || !s.name) return '';
    var parts = [s.name];
    if (typeof s.lat === 'number' && typeof s.lon === 'number')
      parts.push(Math.abs(s.lat).toFixed(2) + '\u00B0 ' + (s.lat < 0 ? 'S' : 'N') + ', ' +
                 Math.abs(s.lon).toFixed(2) + '\u00B0 ' + (s.lon < 0 ? 'W' : 'E'));
    if (typeof s.elev_m === 'number')
      parts.push(s.elev_m.toLocaleString('en-US') + ' m (' + Math.round(s.elev_m * 3.28084 / 10) * 10 + ' ft)');
    if (typeof s.bortle === 'number') parts.push('Bortle ' + s.bortle);
    return parts.join('  \u00B7  ');
  }

  var shownAt = 0, url = null;
  function show(msg) {
    var box = document.getElementById('deck');
    var canvas = document.getElementById('deckcanvas');
    var site = document.getElementById('site');
    if (!box || !canvas) return;
    var line = siteLine(msg.site);
    if (site) { site.textContent = line; site.style.display = line ? 'block' : 'none'; }
    shownAt = Date.now();
    if (!msg.meta || !msg.jpeg) { box.style.display = line ? 'block' : 'none'; canvas.style.display = 'none'; return; }
    var bytes = atob(msg.jpeg), arr = new Uint8Array(bytes.length);
    for (var i = 0; i < bytes.length; i++) arr[i] = bytes.charCodeAt(i);
    var u = URL.createObjectURL(new Blob([arr], { type: 'image/jpeg' }));
    var img = new Image();
    img.onload = function () {
      loadFonts().then(function () {
        var m = msg.meta;
        canvas.width = m.W; canvas.height = m.H;
        var ctx = canvas.getContext('2d');
        ctx.drawImage(img, 0, 0, m.W, m.H);
        drawText(ctx, m);
        canvas.style.display = 'block';
        box.style.display = 'block';
        if (url) URL.revokeObjectURL(url);
        url = u;
      });
    };
    img.src = u;
  }
  function hideIfStale(maxAgeMs) {
    var box = document.getElementById('deck');
    if (box && shownAt && Date.now() - shownAt > maxAgeMs) { box.style.display = 'none'; shownAt = 0; }
  }

  window.RadukDeck = { show: show, hideIfStale: hideIfStale, siteLine: siteLine };
})();
