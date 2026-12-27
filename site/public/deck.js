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

  // ── The viewer's status strip, under the picture (2026-12-27) ──
  // The owner: "the viewer on the website should be just like the viewer on
  // my monitor. Show the name of the planet and telemetry from the capture
  // at the bottom of the view." The fields, their colours and priorities
  // come from the app (core/StatusLine.h, colours from its Theme); this
  // draws them the way gui/StatusBar.h does: the green light, fields with a
  // separator between, the clock and the [planet] at the right, and the
  // least important given up first when the strip is too narrow
  // (core/StatusFit.h FitByPriority).
  var strip = null, stripOffset = null;
  var STRIP_GAP = 18, STRIP_ID_CLOCK = 11, STRIP_ID_MODE = 1;
  function fitByPriority(widths, prio, gap, avail) {
    var keep = widths.map(function () { return true; });
    function total() {
      var t = 0, k = 0;
      for (var i = 0; i < widths.length; i++) if (keep[i]) { t += widths[i]; k++; }
      return t + (k > 1 ? gap * (k - 1) : 0);
    }
    while (total() > avail) {
      var drop = -1;
      for (var i = 0; i < widths.length; i++) {
        if (!keep[i]) continue;
        if (drop < 0 || prio[i] >= prio[drop]) drop = i;
      }
      if (drop < 0) break;
      keep[drop] = false;
    }
    return keep;
  }
  function pad2(n) { return (n < 10 ? '0' : '') + n; }
  // core/ClockText.h ClockLineFrom, at the PC's offset, ticking here.
  function clockLine(offsetMin) {
    var now = new Date();
    var l = new Date(now.getTime() + offsetMin * 60000);
    return pad2(l.getUTCHours()) + ':' + pad2(l.getUTCMinutes()) + ':' + pad2(l.getUTCSeconds()) +
           '  \u00B7  ' + pad2(now.getUTCHours()) + ':' + pad2(now.getUTCMinutes()) + ' UTC';
  }
  function drawStrip() {
    var c = document.getElementById('stripcanvas');
    if (!c) return;
    if (!strip || !strip.length) { c.style.display = 'none'; return; }
    var cssW = c.clientWidth || c.parentNode.clientWidth || 800;
    var dpr = window.devicePixelRatio || 1, H = 32;
    c.width = Math.round(cssW * dpr); c.height = Math.round(H * dpr);
    var ctx = c.getContext('2d');
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.fillStyle = '#191B1F'; ctx.fillRect(0, 0, cssW, H);
    ctx.strokeStyle = '#2B2E33'; ctx.lineWidth = 1;
    ctx.beginPath(); ctx.moveTo(0, 0.5); ctx.lineTo(cssW, 0.5); ctx.stroke();
    ctx.font = '400 14px RCMono';
    ctx.textBaseline = 'middle';
    var fields = strip.map(function (f) {
      var text = f[4] === STRIP_ID_CLOCK && stripOffset !== null ? clockLine(stripOffset) : f[0];
      return { text: text, rgb: '#' + f[1], prio: f[2], right: f[3], id: f[4] };
    });
    // The light: green, or amber in the emulator (the mode field's colour).
    var mode = fields.filter(function (f) { return f.id === STRIP_ID_MODE; })[0];
    var x = 8;
    ctx.fillStyle = mode ? mode.rgb : '#7DB38E';
    ctx.beginPath(); ctx.arc(x + 5, H / 2, 4, 0, Math.PI * 2); ctx.fill();
    x += 14;
    var widths = fields.map(function (f) { return ctx.measureText(f.text).width + 2; });
    var keep = fitByPriority(widths, fields.map(function (f) { return f.prio; }), STRIP_GAP, (cssW - 8) - x);
    var rx = cssW - 8;
    for (var i = fields.length - 1; i >= 0; i--) {
      if (!keep[i] || !fields[i].right) continue;
      rx -= widths[i];
      ctx.fillStyle = fields[i].rgb; ctx.fillText(fields[i].text, rx, H / 2);
      rx -= STRIP_GAP;
    }
    var first = true;
    for (var j = 0; j < fields.length; j++) {
      if (!keep[j] || fields[j].right) continue;
      if (!first) {
        var sx = x + STRIP_GAP / 2 - 4 + 4;
        ctx.strokeStyle = '#2B2E33';
        ctx.beginPath(); ctx.moveTo(sx + 0.5, 6); ctx.lineTo(sx + 0.5, H - 6); ctx.stroke();
        x += STRIP_GAP;
      }
      ctx.fillStyle = fields[j].rgb; ctx.fillText(fields[j].text, x, H / 2);
      x += widths[j];
      first = false;
    }
    c.style.display = 'block';
  }
  setInterval(function () { if (strip) loadFonts().then(drawStrip); }, 1000);
  window.addEventListener('resize', function () { if (strip) drawStrip(); });

  var shownAt = 0, url = null;
  function show(msg) {
    var box = document.getElementById('deck');
    var canvas = document.getElementById('deckcanvas');
    var site = document.getElementById('site');
    if (!box || !canvas) return;
    strip = Array.isArray(msg.strip) ? msg.strip : null;
    stripOffset = typeof msg.offsetMin === 'number' ? msg.offsetMin : null;
    loadFonts().then(drawStrip);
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
    if (box && shownAt && Date.now() - shownAt > maxAgeMs) {
      box.style.display = 'none'; shownAt = 0;
      strip = null; drawStrip();
    }
  }

  window.RadukDeck = { show: show, hideIfStale: hideIfStale, siteLine: siteLine };
})();
