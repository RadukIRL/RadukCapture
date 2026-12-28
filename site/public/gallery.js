/* /gallery: draws the list in the gallery bucket's manifest.json
   (tools/cloud_publish.py writes it; cloud/storage/README.md). No key or
   token here. Every value from the manifest is checked before use and set
   as text, never as HTML. An entry of kind "video" (an MP4 animation from
   Elminster) plays muted on a loop over its poster image; its thumbnail is
   a still, like any other. If the bucket is closed (the budget guard), the
   page says the gallery is paused. */
(function () {
  'use strict';
  var FILE_RE = /^(thumb|web|full|poster)\/[A-Za-z0-9._-]+\.(jpg|png|gif|mp4)$/;
  var IMAGE_RE = /\.(jpg|png|gif)$/;
  var VIDEO_RE = /^(web|full)\/[A-Za-z0-9._-]+\.mp4$/;
  var ASTROBIN_RE = /^https:\/\/(app\.|www\.)?astrobin\.com\/[A-Za-z0-9\/_?=&.-]+$/;
  var BASE_RE = /^https:\/\/storage\.googleapis\.com\/[a-z0-9][a-z0-9._-]{1,61}[a-z0-9]$/;
  var grid = document.getElementById('grid');
  var msg = document.getElementById('msg');
  var filters = document.getElementById('filters');
  var view = document.getElementById('view');
  var big = document.getElementById('big');
  var clip = document.getElementById('clip');
  var cap = document.getElementById('cap');
  var links = document.getElementById('links');
  var base = '';
  var images = [];
  var TARGET_RE = /^[A-Z][A-Za-z0-9 -]{0,30}$/;
  // /gallery?planet=Jupiter opens one planet's gallery; the home page's
  // planet photos link here, and any target in the manifest works the same.
  var asked = (new URLSearchParams(location.search).get('planet') || '');
  asked = asked.charAt(0).toUpperCase() + asked.slice(1).toLowerCase();
  var shown = TARGET_RE.test(asked) ? asked : 'All';

  function say(text) { msg.textContent = text; msg.style.display = text ? 'block' : 'none'; }
  function str(v) { return typeof v === 'string' ? v : ''; }
  function url(path) { return FILE_RE.test(str(path)) ? base + '/' + path : ''; }
  // A picture's address only if it is a picture: an .mp4 never goes in an <img>.
  function pic(path) { return IMAGE_RE.test(str(path)) ? url(path) : ''; }
  function isVideo(e) { return e.kind === 'video' && VIDEO_RE.test(str(e.files && e.files.web)); }
  function el(tag, text) { var e = document.createElement(tag); if (text) e.textContent = text; return e; }

  function when(iso) {
    var m = /^(\d{4})-(\d{2})-(\d{2})T(\d{2}):(\d{2})/.exec(str(iso));
    return m ? m[1] + '-' + m[2] + '-' + m[3] + ' ' + m[4] + ':' + m[5] + ' UT' : '';
  }

  function link(text, href) {
    var a = el('a', text);
    a.href = href; a.target = '_blank'; a.rel = 'noopener';
    return a;
  }

  function stopClip() {
    clip.pause();
    clip.removeAttribute('src');
    clip.removeAttribute('poster');
    clip.load();
    clip.hidden = true;
  }

  function open(e) {
    var video = isVideo(e);
    var web = video ? url(e.files.web) : pic(e.files && e.files.web);
    if (!web) return;
    if (video) {
      big.hidden = true; big.removeAttribute('src');
      var poster = pic(e.files.poster);
      if (poster) clip.poster = poster; else clip.removeAttribute('poster');
      clip.src = web;
      clip.setAttribute('aria-label', str(e.title));
      clip.hidden = false;
      var p = clip.play();
      if (p && p.catch) p.catch(function () {});
    } else {
      stopClip();
      big.hidden = false;
      big.src = web;
    }
    big.alt = str(e.title);
    cap.textContent = '';
    cap.appendChild(el('h2', str(e.title)));
    var t = el('table');
    var c = e.capture || {};
    var rows = [
      ['Target', str(e.target)],
      ['Date and time', when(e.date_ut)],
      ['Telescope', str(c.telescope)],
      ['Camera', str(c.camera)],
      ['Capture', ['RadukCapture', str(c.roi), c.bits ? c.bits + '-bit' : ''].filter(Boolean).join(', ')],
      ['Length', video && typeof e.duration_s === 'number' && e.duration_s > 0 && e.duration_s < 3600
        ? e.duration_s.toFixed(1) + ' s, on a loop' : ''],
      ['Processing', Array.isArray(e.processing) ? e.processing.map(str).filter(Boolean).join(', ') : ''],
      ['Location', str(e.location)]
    ];
    rows.forEach(function (r) {
      if (!r[1]) return;
      var tr = el('tr'); tr.appendChild(el('td', r[0])); tr.appendChild(el('td', r[1])); t.appendChild(tr);
    });
    cap.appendChild(t);
    links.textContent = '';
    var full = url(e.files && e.files.full);
    if (full) links.appendChild(link(video ? 'Download the MP4' : 'Full size', full));
    if (ASTROBIN_RE.test(str(e.astrobin))) links.appendChild(link('View on AstroBin', e.astrobin));
    if (view.showModal) view.showModal(); else view.setAttribute('open', '');
  }

  function draw() {
    grid.textContent = '';
    var list = images.filter(function (e) { return shown === 'All' || e.target === shown; });
    list.forEach(function (e) {
      var thumb = pic(e.files && e.files.thumb);
      if (!thumb) return;
      var b = el('button'); b.type = 'button'; b.className = 'tile';
      var img = el('img'); img.src = thumb; img.alt = str(e.title); img.loading = 'lazy';
      var s = el('span', str(e.title));
      s.appendChild(el('br'));
      s.appendChild(el('small', when(e.date_ut) + (e.kind === 'animation' || e.kind === 'video' ? ' · animation' : '')));
      b.appendChild(img); b.appendChild(s);
      b.addEventListener('click', function () { open(e); });
      grid.appendChild(b);
    });
    say(list.length ? '' : (shown === 'All' ? 'No images here yet.' : 'No ' + shown + ' images here yet.'));
    document.title = shown === 'All' ? 'RadukCapture gallery' : shown + ' gallery: RadukCapture';
  }

  function drawFilters() {
    var targets = ['All'];
    images.forEach(function (e) { if (e.target && targets.indexOf(e.target) < 0) targets.push(e.target); });
    filters.textContent = '';
    if (shown !== 'All' && targets.indexOf(shown) < 0) targets.push(shown);
    if (targets.length < 3 && shown === 'All') return;
    targets.forEach(function (t) {
      var b = el('button', t); b.type = 'button';
      b.setAttribute('aria-pressed', String(t === shown));
      b.addEventListener('click', function () {
        shown = t;
        history.replaceState(null, '', t === 'All' ? '/gallery' : '/gallery?planet=' + encodeURIComponent(t));
        drawFilters(); draw();
      });
      filters.appendChild(b);
    });
  }

  document.getElementById('close').addEventListener('click', function () { if (view.close) view.close(); else { view.removeAttribute('open'); stopClip(); } });
  // However the viewer closes (the button, Esc, a click outside), a playing clip stops.
  view.addEventListener('close', stopClip);
  view.addEventListener('click', function (ev) { if (ev.target === view && view.close) view.close(); });

  fetch('/gallery-config.json', { cache: 'no-store' })
    .then(function (r) { return r.json(); })
    .then(function (c) {
      base = str(c && c.base).replace(/\/+$/, '');
      if (!BASE_RE.test(base)) throw new Error('config');
      return fetch(base + '/manifest.json', { cache: 'no-cache' });
    })
    .then(function (r) {
      if (r.status === 401 || r.status === 403) { say('The gallery is paused for now.'); return null; }
      if (r.status === 404) { say('No images here yet.'); return null; }
      if (!r.ok) throw new Error(String(r.status));
      return r.json();
    })
    .then(function (m) {
      if (!m) return;
      images = (Array.isArray(m.images) ? m.images : []).filter(function (e) { return e && typeof e === 'object'; });
      images.sort(function (a, b) { return str(b.date_ut).localeCompare(str(a.date_ut)); });
      drawFilters();
      draw();
    })
    .catch(function () { say('The gallery could not be loaded just now.'); });
})();
