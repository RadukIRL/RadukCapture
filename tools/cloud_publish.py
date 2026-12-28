#!/usr/bin/env python3
"""cloud_publish.py - the gallery on radukcapture.com and the SER archive in Google Cloud Storage.

The owner, 2026-12-28, choosing the self-hosted gallery and a cold-storage
SER archive: "lets do this myself so I can save more images and even SERs",
and on the SERs: "I would rarely pull them. the point is to have them so
that as software gets better at stacking we can go through older images".
Plan: the Claude Doc "RadukCapture gallery and SER archive plan"; buckets,
access and the budget guard: cloud/storage/setup.sh and its README.

Two buckets, made by cloud/storage/setup.sh:
  radukcapture-gallery      public read of named files (no listing), Standard
  radukcapture-ser-archive  private, Archive class, this tool may add but never delete

    Publish a finished image to /gallery (Elminster, after AutoStakkert and waveSharp):
      python tools\\cloud_publish.py gallery D:\\Stacks\\2026-12-12_jupiter.png ^
          --title "Jupiter and the Great Red Spot" --target Jupiter ^
          --date-ut 2026-12-12T11:07:42Z --roi 640x480 --bits 16 ^
          --astrobin https://app.astrobin.com/i/xxxxx

    Take an image off the gallery (the files stay; only the list changes):
      python tools\\cloud_publish.py gallery --remove 2026-12-12_jupiter-great-red-spot

    Archive a night's SERs (StarMachine or Elminster, after culling noise-only runs):
      python tools\\cloud_publish.py archive E:\\captures\\2026-12-27 [--skip-list noise.txt]
          [--golden "flash" FILE.ser ...] [--no-crop] [--dry-run]

    Crop one SER to its planet, locally, to see what the archive would keep:
      python tools\\cloud_publish.py crop D:\\captures\\x.ser --out D:\\tmp\\x_crop.ser

    python tools\\cloud_publish.py --self-test

Uploads go through gcloud (Google's own CLI), signed in as you with
`gcloud auth login` and acting as the publisher service account
(--impersonate-service-account), so no key file sits on any disk.

What it guarantees:
  * Nothing public carries a location. Gallery copies are re-encoded with no
    metadata at all, and the publish stops if a GPS or site field survives.
    SERs and their sidecars (whose _observation.txt holds site_lat_deg and
    site_lon_deg) only ever go to the private archive bucket.
  * The archive is add-only: every SER upload is made with
    --if-generation-match=0, so an object that is already there is never
    replaced, and the publisher account has no delete right.
  * Parallel composite uploads are off for the archive: gcloud's temporary
    parts would each bill a full year of Archive storage when deleted.
  * A crop keeps the native frames: one fixed window, the same for every
    frame, covering the planet in every frame where it was found plus a
    margin, starting on even pixels so the Bayer pattern is unchanged. The
    trailer's timestamps are copied as they are. A run where the planet is
    missing from many frames, or where the window would keep most of the
    frame anyway, is archived whole. A golden run is never cropped: a
    satellite or an airplane crosses the whole frame.
"""
import argparse
import csv
import datetime
import hashlib
import io
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

PROJECT = "radukcapture"
GALLERY_BUCKET = "radukcapture-gallery"
ARCHIVE_BUCKET = "radukcapture-ser-archive"
PUBLISHER = "radukcapture-publisher@%s.iam.gserviceaccount.com" % PROJECT
LOCATION = "Anthem, AZ"           # the owner's words, 2026-12-26: town, never the site

SER_HEADER = 178
WEB_EDGE = 2048
THUMB_EDGE = 480
IMMUTABLE = "public, max-age=31536000, immutable"
MANIFEST_CACHE = "public, max-age=60"

CROP_STEP = 16           # detection samples every 16th pixel and row
CROP_MARGIN = 1.6        # window side >= planet extent x this
CROP_PAD = 32            # and at least this many pixels round the extreme centres
CROP_MAX_MISSING = 0.2   # more frames than this without a planet: archive whole
CROP_MAX_AREA = 0.6      # window keeps more than this share of the frame: archive whole

GOLDEN_REASONS = ("flash", "moon-transit", "grs-excellent", "satellite", "airplane", "neo", "other")
ASTROBIN_RE = re.compile(r"^https://(app\.|www\.)?astrobin\.com/[A-Za-z0-9/_?=&.-]+$")
ID_RE = re.compile(r"^[a-z0-9][a-z0-9-]{0,80}$")
SITE_WORDS = re.compile(rb"(GPS|site_lat|site_lon|latitude|longitude)", re.I)


def _utcnow(ts=None):
    """UTC as a naive datetime (now, or from a POSIX time)."""
    tz = datetime.timezone.utc
    d = datetime.datetime.now(tz) if ts is None else datetime.datetime.fromtimestamp(ts, tz)
    return d.replace(tzinfo=None)


# ── SER reading, planet finding and the crop ────────────────────

def ser_geometry(path):
    """(header bytes, width, height, planes, bytes per sample, frames, has trailer)."""
    size = os.path.getsize(path)
    with open(path, "rb") as f:
        hdr = f.read(SER_HEADER)
    if len(hdr) < SER_HEADER or hdr[:14] != b"LUCAM-RECORDER":
        raise ValueError("%s is not a SER file" % path)
    _lu, colour, _le, w, h, depth, count = struct.unpack_from("<7i", hdr, 14)
    if w <= 0 or h <= 0 or not 1 <= depth <= 16:
        raise ValueError("%s: implausible header %dx%d %d-bit" % (path, w, h, depth))
    planes = 3 if colour in (100, 101) else 1
    bps = 2 if depth > 8 else 1
    frame_bytes = w * h * planes * bps
    whole = (size - SER_HEADER) // frame_bytes
    frames = count if 0 < count <= whole else whole
    trailer = size >= SER_HEADER + frames * frame_bytes + 8 * frames and 0 < count <= whole
    return bytes(hdr), w, h, planes, bps, frames, trailer


def header_utc(hdr):
    """The SER's UTC start (DateTimeUTC, .NET ticks), or None."""
    t = struct.unpack_from("<q", hdr, 170)[0]
    if t <= 0:
        return None
    return datetime.datetime(1, 1, 1) + datetime.timedelta(microseconds=t // 10)


def _row_samples(raw, y, w, planes, bps, swap, step):
    row = w * planes * bps
    seg = raw[y * row:(y + 1) * row]
    if bps == 1:
        return seg[::step * planes]
    import array
    a = array.array("H")
    a.frombytes(seg)
    if swap != (sys.byteorder == "big"):
        a.byteswap()
    return a[::step * planes]


def pick_swap(raw, w, h, planes, bps):
    """16-bit SERs from RadukCapture hold little-endian samples under a 0
    flag (FireCapture's habit). Read both ways; the true order has the
    smaller median, as tools/ser_events.py decides."""
    if bps == 1:
        return False
    meds = []
    for swap in (False, True):
        vals = []
        for y in range(0, h, max(1, h // 32)):
            vals.extend(_row_samples(raw, y, w, planes, bps, swap, CROP_STEP))
        vals.sort()
        meds.append(vals[len(vals) // 2] if vals else 0)
    return meds[1] < meds[0]


def planet_in_frame(raw, w, h, planes, bps, swap, step=CROP_STEP):
    """(cx, cy, extent) of the bright disc, or None when there is none: the
    samples above half way between the frame's median and its maximum, when
    the maximum stands clearly above the median."""
    pts = []
    for y in range(0, h, step):
        for i, v in enumerate(_row_samples(raw, y, w, planes, bps, swap, step)):
            pts.append((i * step, y, v))
    if not pts:
        return None
    vals = sorted(v for _x, _y, v in pts)
    lo, hi = vals[len(vals) // 2], vals[-1]
    full = 65535 if bps == 2 else 255
    if hi - lo < 0.08 * full and hi < 4 * max(1, lo):
        return None
    cut = lo + 0.5 * (hi - lo)
    sx = sy = n = 0
    x0, x1, y0, y1 = w, -1, h, -1
    for x, y, v in pts:
        if v > cut:
            sx += x
            sy += y
            n += 1
            x0, x1, y0, y1 = min(x0, x), max(x1, x), min(y0, y), max(y1, y)
    if n == 0:
        return None
    return sx // n, sy // n, max(x1 - x0, y1 - y0) + step


def crop_window(path, say=None):
    """The fixed window a crop would keep, as a dict: x, y, w, h, the frame
    size, frames with and without a planet, and "keep_whole" with a reason
    when the run should go to the archive uncropped."""
    hdr, w, h, planes, bps, frames, _t = ser_geometry(path)
    frame_bytes = w * h * planes * bps
    found, missing = [], 0
    swap = None
    last = time.time()
    with open(path, "rb") as f:
        for i in range(frames):
            f.seek(SER_HEADER + i * frame_bytes)
            raw = f.read(frame_bytes)
            if swap is None:
                swap = pick_swap(raw, w, h, planes, bps)
            p = planet_in_frame(raw, w, h, planes, bps, swap)
            if p is None:
                missing += 1
            else:
                found.append(p)
            if say and time.time() - last > 15:
                say("  finding the planet in %s: frame %d of %d" % (os.path.basename(path), i + 1, frames))
                last = time.time()
    out = {"frame_w": w, "frame_h": h, "frames": frames, "found": len(found), "missing": missing,
           "x": 0, "y": 0, "w": w, "h": h, "keep_whole": None}
    if frames == 0 or not found:
        out["keep_whole"] = "no planet found"
        return out
    if missing > CROP_MAX_MISSING * frames:
        out["keep_whole"] = "planet missing from %d of %d frames" % (missing, frames)
        return out
    ext = sorted(e for _x, _y, e in found)[len(found) // 2]
    half = max(int(ext * CROP_MARGIN) // 2, ext // 2 + CROP_PAD)
    x0 = min(cx for cx, _cy, _e in found) - half
    x1 = max(cx for cx, _cy, _e in found) + half
    y0 = min(cy for _cx, cy, _e in found) - half
    y1 = max(cy for _cx, cy, _e in found) + half
    x0, y0 = max(0, x0), max(0, y0)
    x0 -= x0 % 2
    y0 -= y0 % 2
    x1, y1 = min(w, x1), min(h, y1)
    cw, ch = x1 - x0, y1 - y0
    cw -= cw % 2
    ch -= ch % 2
    out.update(x=x0, y=y0, w=cw, h=ch)
    if cw * ch > CROP_MAX_AREA * w * h:
        out["keep_whole"] = "the window would keep %d%% of the frame" % (100 * cw * ch // (w * h))
    return out


def write_crop(src, dst, win):
    """Write src cropped to the window win (from crop_window) as dst: the same
    header with the new width and height, every frame cropped to the same
    window, and the trailer copied byte for byte. Written to .part, then
    renamed. Returns the bytes written."""
    hdr, w, h, planes, bps, frames, trailer = ser_geometry(src)
    x0, y0, cw, ch = win["x"], win["y"], win["w"], win["h"]
    if x0 % 2 or y0 % 2 or x0 + cw > w or y0 + ch > h or cw <= 0 or ch <= 0:
        raise ValueError("bad crop window %r for %dx%d" % (win, w, h))
    hdr = bytearray(hdr)
    struct.pack_into("<i", hdr, 26, cw)
    struct.pack_into("<i", hdr, 30, ch)
    struct.pack_into("<i", hdr, 38, frames)
    frame_bytes = w * h * planes * bps
    row = w * planes * bps
    a, b = x0 * planes * bps, (x0 + cw) * planes * bps
    tmp = dst + ".part"
    os.makedirs(os.path.dirname(os.path.abspath(dst)), exist_ok=True)
    with open(src, "rb") as f, open(tmp, "wb") as o:
        o.write(hdr)
        for i in range(frames):
            f.seek(SER_HEADER + i * frame_bytes + y0 * row)
            block = f.read(ch * row)
            o.write(b"".join(block[r * row + a:r * row + b] for r in range(ch)))
        if trailer:
            f.seek(SER_HEADER + frames * frame_bytes)
            o.write(f.read(8 * frames))
    os.replace(tmp, dst)
    return os.path.getsize(dst)


# ── gcloud ──────────────────────────────────────────────────────

class Gcloud:
    """Runs gcloud storage commands as the publisher. run= is swapped in the
    self-test so no command leaves the machine."""

    def __init__(self, impersonate=PUBLISHER, run=None, dry_run=False, say=print):
        self.impersonate = impersonate
        self.dry_run = dry_run
        self.say = say
        self._run = run or self._subprocess
        self.calls = []

    @staticmethod
    def _subprocess(args, env, stdin=None):
        exe = shutil.which("gcloud") or shutil.which("gcloud.cmd")
        if not exe:
            raise RuntimeError("gcloud is not installed or not on PATH (https://cloud.google.com/sdk/docs/install)")
        p = subprocess.run([exe] + args[1:], input=stdin, capture_output=True, env=env)
        return p.returncode, p.stdout, p.stderr

    def run(self, args, archive=False, stdin=None, check=True):
        cmd = ["gcloud"] + args
        if self.impersonate:
            cmd.append("--impersonate-service-account=%s" % self.impersonate)
        env = dict(os.environ)
        if archive:
            env["CLOUDSDK_STORAGE_PARALLEL_COMPOSITE_UPLOAD_ENABLED"] = "False"
        self.calls.append((cmd, archive))
        if self.dry_run:
            self.say("  (dry run) " + " ".join(cmd))
            return 0, b"", b""
        code, out, err = self._run(cmd, env, stdin)
        if check and code != 0:
            raise RuntimeError("gcloud failed (%d): %s\n%s" % (code, " ".join(cmd), err.decode("utf-8", "replace")[-2000:]))
        return code, out, err


def _precondition_failed(err):
    e = err.decode("utf-8", "replace").lower()
    return "precondition" in e or "412" in e


# ── Gallery ─────────────────────────────────────────────────────

def _pil():
    try:
        from PIL import Image  # noqa: F401
        return Image
    except ImportError:
        raise SystemExit("The gallery needs Pillow: python -m pip install pillow")


def has_location(data):
    """True when image bytes carry a GPS block or a site field: an EXIF GPS
    IFD, or GPS/latitude/longitude/site_lat words in a metadata chunk (PNG
    text, JPEG comment or XMP, GIF comment). A file Pillow cannot read
    counts as carrying it, so the publish stops rather than guesses."""
    Image = _pil()
    try:
        im = Image.open(io.BytesIO(data))
        ex = im.getexif()
        if ex and ex.get_ifd(0x8825):
            return True
        for k, v in (im.info or {}).items():
            if isinstance(v, str):
                v = v.encode("utf-8", "replace")
            if isinstance(v, bytes) and SITE_WORDS.search(v):
                return True
            if isinstance(k, str) and SITE_WORDS.search(k.encode()):
                return True
        return False
    except Exception:
        return True


def _bare(im):
    """The same pixels in a new image: no info, comment, ICC, XMP or EXIF
    rides along (Pillow's convert() and copy() keep im.info, and its JPEG
    and GIF writers read a comment from it)."""
    Image = _pil()
    out = Image.frombytes(im.mode, im.size, im.tobytes())
    if im.mode == "P" and im.getpalette():
        out.putpalette(im.getpalette())
    return out


def _fit(im, edge):
    w, h = im.size
    s = min(1.0, float(edge) / max(w, h))
    if s >= 1.0:
        return im.copy()
    return im.resize((max(1, int(w * s)), max(1, int(h * s))), 1)  # LANCZOS


def _jpeg(im, quality):
    Image = _pil()
    if im.mode not in ("RGB", "L"):
        if im.mode in ("I;16", "I", "F"):
            im = im.point(lambda v: v / 256.0).convert("L")
        else:
            bg = Image.new("RGB", im.size, (0, 0, 0))
            im = im.convert("RGBA")
            bg.paste(im, mask=im.split()[-1])
            im = bg
    b = io.BytesIO()
    _bare(im).save(b, "JPEG", quality=quality, optimize=True)   # no exif=, no comment: nothing carried
    return b.getvalue()


def gallery_files(src_path):
    """The three copies of an image, as {"full": (name_ext, bytes, type), "web": ..., "thumb": ...},
    every one re-encoded with no metadata, and "kind" still or animation."""
    Image = _pil()
    with open(src_path, "rb") as f:
        data = f.read()
    im = Image.open(io.BytesIO(data))
    animated = getattr(im, "is_animated", False) and getattr(im, "n_frames", 1) > 1
    if animated:
        frames, durations = [], []
        for i in range(im.n_frames):
            im.seek(i)
            frames.append(_bare(_bare(im.convert("RGB")).convert("P", palette=1)))
            durations.append(im.info.get("duration", 100))
        b = io.BytesIO()
        frames[0].save(b, "GIF", save_all=True, append_images=frames[1:], duration=durations,
                       loop=im.info.get("loop", 0), disposal=2)
        full = ("gif", b.getvalue(), "image/gif")
        im.seek(0)
        first = _bare(im.convert("RGB"))
        web = full
        thumb = ("jpg", _jpeg(_fit(first, THUMB_EDGE), 82), "image/jpeg")
        kind = "animation"
    else:
        im.load()
        b = io.BytesIO()
        clean = _bare(im)
        clean.save(b, "PNG", optimize=True)             # no pnginfo=, no exif=: no text chunks
        full = ("png", b.getvalue(), "image/png")
        web = ("jpg", _jpeg(_fit(im, WEB_EDGE), 88), "image/jpeg")
        thumb = ("jpg", _jpeg(_fit(im, THUMB_EDGE), 82), "image/jpeg")
        kind = "still"
    for label, (_e, blob, _t) in (("full", full), ("web", web), ("thumb", thumb)):
        if has_location(blob):
            raise RuntimeError("Stopped: the %s copy still carries location data" % label)
    return {"full": full, "web": web, "thumb": thumb, "kind": kind, "size": im.size}


def slug(text):
    s = re.sub(r"[^a-z0-9]+", "-", text.lower()).strip("-")
    return s[:60] or "image"


PLANETS = ("Mercury", "Venus", "Moon", "Mars", "Jupiter", "Saturn", "Uranus", "Neptune", "Sun")


def planet_tag(target):
    """The target as /gallery?planet= reads it: a known body in its usual
    spelling (jupiter -> Jupiter), or another name with a capital first."""
    t = (target or "").strip()
    for p in PLANETS:
        if t.lower() == p.lower():
            return p
    if not re.match(r"^[A-Za-z][A-Za-z0-9 -]{0,30}$", t):
        raise SystemExit("--target must be a name like Jupiter (letters, digits, spaces, dashes)")
    return t[0].upper() + t[1:].lower()


def make_entry(args, files, names):
    date = args.date_ut
    try:
        dt = datetime.datetime.strptime(date.replace("Z", ""), "%Y-%m-%dT%H:%M:%S")
    except ValueError:
        raise SystemExit("--date-ut must look like 2026-12-12T11:07:42Z")
    if args.astrobin and not ASTROBIN_RE.match(args.astrobin):
        raise SystemExit("--astrobin must be an https://app.astrobin.com/... link")
    if args.golden and args.golden not in GOLDEN_REASONS:
        raise SystemExit("--golden must be one of: " + ", ".join(GOLDEN_REASONS))
    eid = args.id or "%s_%s" % (dt.strftime("%Y-%m-%d"), slug(args.title))
    eid = eid.lower()
    if not ID_RE.match(eid.replace("_", "-")):
        raise SystemExit("bad --id %r" % eid)
    capture = {"telescope": args.telescope, "camera": args.camera}
    if args.roi:
        capture["roi"] = args.roi
    if args.bits:
        capture["bits"] = args.bits
    return {
        "id": eid,
        "title": args.title,
        "target": planet_tag(args.target),
        "date_ut": dt.strftime("%Y-%m-%dT%H:%M:%SZ"),
        "kind": files["kind"],
        "files": names,
        "size": {"w": files["size"][0], "h": files["size"][1]},
        "capture": capture,
        "processing": [p for p in (args.stacking, args.sharpening) if p],
        "location": LOCATION,
        "astrobin": args.astrobin or None,
        "golden": args.golden or None,
    }


def merge_manifest(manifest, entry=None, remove=None, now=None):
    """The manifest with entry added (replacing one with the same id) or
    the id remove taken out, newest first."""
    m = dict(manifest or {})
    images = [e for e in m.get("images", []) if isinstance(e, dict)]
    if entry:
        images = [e for e in images if e.get("id") != entry["id"]] + [entry]
    if remove:
        before = len(images)
        images = [e for e in images if e.get("id") != remove]
        if len(images) == before:
            raise KeyError(remove)
    images.sort(key=lambda e: e.get("date_ut", ""), reverse=True)
    m["version"] = 1
    m["updated"] = (now or _utcnow()).strftime("%Y-%m-%dT%H:%M:%SZ")
    m["images"] = images
    return m


def read_manifest(gc, bucket):
    """(manifest, generation); generation 0 when there is none yet."""
    code, out, err = gc.run(["storage", "objects", "describe", "gs://%s/manifest.json" % bucket,
                             "--format=value(generation)"], check=False)
    if code != 0 or not out.strip():
        if gc.dry_run or b"404" in err or b"not found" in err.lower() or b"No URLs matched" in err:
            return {"version": 1, "images": []}, 0
        raise RuntimeError("could not read the manifest: " + err.decode("utf-8", "replace")[-800:])
    gen = int(out.strip().split()[0])
    _c, body, _e = gc.run(["storage", "cat", "gs://%s/manifest.json#%d" % (bucket, gen)])
    return json.loads(body.decode("utf-8")), gen


def write_manifest(gc, bucket, manifest, gen, tmpdir):
    p = os.path.join(tmpdir, "manifest.json")
    with open(p, "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=1, ensure_ascii=False)
    code, _o, err = gc.run(["storage", "cp", p, "gs://%s/manifest.json" % bucket,
                            "--if-generation-match=%d" % gen,
                            "--cache-control=%s" % MANIFEST_CACHE,
                            "--content-type=application/json"], check=False)
    if code != 0:
        if _precondition_failed(err):
            return False
        raise RuntimeError("could not write the manifest: " + err.decode("utf-8", "replace")[-800:])
    return True


def update_manifest(gc, bucket, entry=None, remove=None, tries=4):
    """Read, merge and write back only if nobody changed it in between."""
    with tempfile.TemporaryDirectory() as td:
        for _ in range(tries):
            m, gen = read_manifest(gc, bucket)
            new = merge_manifest(m, entry=entry, remove=remove)
            if write_manifest(gc, bucket, new, gen, td):
                return new
            time.sleep(1)
    raise RuntimeError("the manifest kept changing under us; try again")


def publish(args, gc, say=print):
    if args.remove:
        update_manifest(gc, args.bucket, remove=args.remove)
        say("Taken off the gallery: %s (its files stay in the bucket)" % args.remove)
        return 0
    for need in ("title", "target", "date_ut"):
        if not getattr(args, need):
            raise SystemExit("--%s is needed" % need.replace("_", "-"))
    files = gallery_files(args.image)
    h = hashlib.sha256(files["full"][1]).hexdigest()[:12]
    names = {}
    with tempfile.TemporaryDirectory() as td:
        entry_stub = make_entry(args, files, {})
        base = "%s-%s" % (entry_stub["id"].replace("_", "-"), h)
        for label in ("full", "web", "thumb"):
            ext, blob, ctype = files[label]
            name = "%s/%s.%s" % (label, base, ext)
            if label == "web" and files["kind"] == "animation":
                names["web"] = names["full"]
                continue
            p = os.path.join(td, "%s.%s" % (label, ext))
            with open(p, "wb") as f:
                f.write(blob)
            gc.run(["storage", "cp", p, "gs://%s/%s" % (args.bucket, name),
                    "--cache-control=%s" % IMMUTABLE, "--content-type=%s" % ctype])
            names[label] = name
            say("  %-5s %s (%d KB)" % (label, name, len(blob) // 1024))
    entry = make_entry(args, files, names)
    update_manifest(gc, args.bucket, entry=entry)
    say("On the gallery: %s, %s" % (entry["title"], entry["id"]))
    return 0


# ── SER archive ─────────────────────────────────────────────────

def companions(ser_path):
    """The SER's sidecars in its folder: <stem>_*.txt and the like (not
    stacking folders, which can be rebuilt)."""
    folder = os.path.dirname(os.path.abspath(ser_path))
    stem = os.path.splitext(os.path.basename(ser_path))[0].lower()
    out = []
    for n in sorted(os.listdir(folder)):
        p = os.path.join(folder, n)
        low = n.lower()
        if os.path.isfile(p) and low != stem + ".ser" and (low.startswith(stem + "_") or low.startswith(stem + ".")) \
                and not low.endswith(".part"):
            out.append(p)
    return out


def obs_of(ser_path):
    stem = os.path.splitext(ser_path)[0]
    p = stem + "_observation.txt"
    kv = {}
    if os.path.exists(p):
        with open(p, encoding="latin-1") as f:
            for line in f:
                if "=" in line and not line.lstrip().startswith("#"):
                    k, v = line.split("=", 1)
                    kv[k.strip()] = v.strip()
    return kv


def target_of(ser_path, obs):
    t = obs.get("target") or ""
    if not t:
        m = re.search(r"(Jupiter|Saturn|Mars|Moon|Venus|Mercury|Uranus|Neptune|Sun)", os.path.basename(ser_path), re.I)
        t = m.group(1) if m else "Other"
    return re.sub(r"[^A-Za-z0-9-]+", "-", t).strip("-") or "Other"


def find_sers(paths):
    out = []
    for p in paths:
        if os.path.isdir(p):
            for dp, _ds, fs in os.walk(p):
                out.extend(os.path.join(dp, f) for f in sorted(fs) if f.lower().endswith(".ser"))
        elif p.lower().endswith(".ser"):
            out.append(p)
    return out


def read_list(path):
    if not path:
        return set()
    with open(path, encoding="utf-8") as f:
        return {os.path.basename(l.strip()).lower() for l in f if l.strip() and not l.startswith("#")}


def archive(args, gc, say=print):
    sers = find_sers(args.paths)
    skip = read_list(args.skip_list)
    golden = {os.path.basename(p).lower(): args.golden for p in (args.golden_files or [])}
    if golden and args.golden not in GOLDEN_REASONS:
        raise SystemExit("--golden must be one of: " + ", ".join(GOLDEN_REASONS))
    rows, done, skipped, already = [], 0, 0, 0
    stamp = _utcnow().strftime("%Y%m%dT%H%M%S.%fZ")
    work = args.work or os.path.join(os.path.dirname(os.path.abspath(sers[0])) if sers else ".", ".archive_tmp")
    nights = set()
    for ser in sers:
        name = os.path.basename(ser)
        if name.lower() in skip:
            skipped += 1
            say("  skip (on the skip list) %s" % name)
            continue
        hdr, w, h, _pl, bps, frames, _t = ser_geometry(ser)
        utc = header_utc(hdr) or _utcnow(os.path.getmtime(ser))
        night = utc.strftime("%Y-%m-%d")
        nights.add(night)
        obs = obs_of(ser)
        target = target_of(ser, obs)
        reason = golden.get(name.lower(), "")
        prefix = "%s/%s/%s/" % (utc.strftime("%Y"), night, target)
        upload, crop_note, win = ser, "", None
        if not args.no_crop and not reason:
            win = crop_window(ser, say=say)
            if win["keep_whole"]:
                crop_note = "whole: " + win["keep_whole"]
            else:
                os.makedirs(work, exist_ok=True)
                upload = os.path.join(work, name)
                if not gc.dry_run:
                    write_crop(ser, upload, win)
                crop_note = "cropped %dx%d at %d,%d from %dx%d" % (win["w"], win["h"], win["x"], win["y"], w, h)
        elif reason:
            crop_note = "whole: golden (%s)" % reason
        else:
            crop_note = "whole: --no-crop"
        meta = "target=%s,date_ut=%s,golden=%s,crop=%s" % (target, utc.strftime("%Y-%m-%dT%H:%M:%SZ"),
                                                          reason or "no", crop_note.replace(",", ";"))
        files = [upload] + companions(ser)
        crop_txt = None
        if win and not win["keep_whole"]:
            crop_txt = os.path.join(work, os.path.splitext(name)[0] + "_crop.txt")
            if not gc.dry_run:
                with open(crop_txt, "w", encoding="ascii") as f:
                    f.write("# cloud_publish.py crop: one window for every frame; trailer copied as is\n")
                    for k in ("x", "y", "w", "h", "frame_w", "frame_h", "frames", "found", "missing"):
                        f.write("%s = %s\n" % (k, win[k]))
            files.append(crop_txt)
        status = "uploaded"
        for p in files:
            dest = "gs://%s/%s%s" % (args.bucket, prefix, os.path.basename(p))
            code, _o, err = gc.run(["storage", "cp", p, dest, "--if-generation-match=0",
                                    "--custom-metadata=%s" % meta], archive=True, check=False)
            if code != 0:
                if _precondition_failed(err):
                    status = "already there"
                    continue
                raise RuntimeError("upload failed for %s: %s" % (p, err.decode("utf-8", "replace")[-800:]))
        if status == "already there":
            already += 1
        else:
            done += 1
        size = os.path.getsize(upload) if os.path.exists(upload) else 0
        rows.append({"object": prefix + name, "bytes": size, "target": target, "date_ut": utc.strftime("%Y-%m-%dT%H:%M:%SZ"),
                     "frames": frames, "bits": 16 if bps == 2 else 8, "original": "%dx%d" % (w, h),
                     "crop": crop_note, "golden": reason, "status": status})
        say("  %s %s -> %s (%s)" % (status, name, prefix, crop_note))
        if upload != ser and os.path.exists(upload) and not args.keep_work:
            os.remove(upload)
        if crop_txt and os.path.exists(crop_txt) and not args.keep_work:
            os.remove(crop_txt)
    if rows:
        b = io.StringIO()
        wr = csv.DictWriter(b, fieldnames=list(rows[0].keys()))
        wr.writeheader()
        wr.writerows(rows)
        idx_name = "index/%s_%s.csv" % ("-".join(sorted(nights)) if len(nights) <= 2 else "multi", stamp)
        with tempfile.TemporaryDirectory() as td:
            p = os.path.join(td, "index.csv")
            with open(p, "w", encoding="utf-8", newline="") as f:
                f.write(b.getvalue())
            gc.run(["storage", "cp", p, "gs://%s/%s" % (args.bucket, idx_name), "--if-generation-match=0",
                    "--content-type=text/csv"], archive=True)
        say("Index: gs://%s/%s" % (args.bucket, idx_name))
    say("Archived %d, already there %d, skipped %d." % (done, already, skipped))
    return 0


# ── Self-test ───────────────────────────────────────────────────

def _synthetic_ser(path, w, h, frames, depth, bayer, centres, radius, missing=(), trailer=True):
    bps = 2 if depth > 8 else 1
    hdr = bytearray(SER_HEADER)
    hdr[:14] = b"LUCAM-RECORDER"
    struct.pack_into("<7i", hdr, 14, 0, 8 if bayer else 0, 0, w, h, depth, frames)
    hdr[42:47] = b"Raduk"
    struct.pack_into("<q", hdr, 170, 639_000_000_000_000_000)   # 2025-12 or so
    bg, fg = (300, 40000) if bps == 2 else (8, 200)
    with open(path, "wb") as f:
        f.write(hdr)
        for i in range(frames):
            cx, cy = centres[i]
            row_vals = []
            for y in range(h):
                for x in range(w):
                    inside = i not in missing and (x - cx) ** 2 + (y - cy) ** 2 <= radius ** 2
                    v = fg if inside else bg + ((x * 7 + y * 3 + i) % 5)
                    row_vals.append(v)
            if bps == 2:
                f.write(struct.pack("<%dH" % len(row_vals), *row_vals))
            else:
                f.write(bytes(row_vals))
        if trailer:
            f.write(struct.pack("<%dq" % frames, *[1000 + 10 * i for i in range(frames)]))


class _FakeRun:
    def __init__(self):
        self.objects = {}     # name -> (generation, bytes)
        self.cmds = []

    def __call__(self, cmd, env, stdin=None):
        self.cmds.append((cmd, env.get("CLOUDSDK_STORAGE_PARALLEL_COMPOSITE_UPLOAD_ENABLED")))
        args = [a for a in cmd[1:] if not a.startswith("--impersonate")]
        if args[:2] == ["storage", "cp"]:
            src, dst = args[2], args[3]
            gm = [a for a in args if a.startswith("--if-generation-match=")]
            cur = self.objects.get(dst, (0, b""))[0]
            if gm and int(gm[0].split("=")[1]) != cur:
                return 1, b"", b"HTTPError 412: Precondition Failed"
            with open(src, "rb") as f:
                self.objects[dst] = (cur + 1, f.read())
            return 0, b"", b""
        if args[:3] == ["storage", "objects", "describe"]:
            o = self.objects.get(args[3])
            return (0, str(o[0]).encode(), b"") if o else (1, b"", b"ERROR: 404 Not Found")
        if args[:2] == ["storage", "cat"]:
            name = args[2].split("#")[0]
            return 0, self.objects[name][1], b""
        return 1, b"", b"unknown command"


def self_test():
    fails = []

    def check(ok, what):
        print(("  ok    " if ok else "  FAIL  ") + what)
        if not ok:
            fails.append(what)

    print("cloud_publish self-test")
    td = tempfile.mkdtemp(prefix="cloudpub_")
    try:
        # 1. A 16-bit Bayer run whose planet drifts: the window covers every frame.
        w, h, n, r = 320, 240, 24, 14
        centres = [(80 + 3 * i, 100 + i) for i in range(n)]
        src = os.path.join(td, "2026-12-27-0412_3-Jupiter.ser")
        _synthetic_ser(src, w, h, n, 16, True, centres, r)
        win = crop_window(src)
        check(win["keep_whole"] is None, "drifting planet: a crop window is found")
        check(win["x"] % 2 == 0 and win["y"] % 2 == 0 and win["w"] % 2 == 0 and win["h"] % 2 == 0,
              "window starts and sizes are even (Bayer phase kept)")
        inside = all(win["x"] <= cx - r and cx + r < win["x"] + win["w"] and
                     win["y"] <= cy - r and cy + r < win["y"] + win["h"] for cx, cy in centres)
        check(inside, "the whole disc is inside the window in every frame")
        dst = os.path.join(td, "out", "crop.ser")
        write_crop(src, dst, win)
        hdr, cw, ch, planes, bps, frames, trailer = ser_geometry(dst)
        check((cw, ch, frames) == (win["w"], win["h"], n), "cropped header: new size, same frame count")
        check(trailer, "cropped file keeps its trailer")
        with open(src, "rb") as f:
            s = f.read()
        with open(dst, "rb") as f:
            d = f.read()
        check(d[:26] == s[:26] and d[42:SER_HEADER] == s[42:SER_HEADER], "header text and times copied")
        check(d[-8 * n:] == s[-8 * n:], "trailer timestamps byte for byte")
        k, y = n - 1, win["y"] + 5
        row = w * 2
        sp = SER_HEADER + k * w * h * 2 + y * row + win["x"] * 2
        dp = SER_HEADER + k * cw * ch * 2 + 5 * cw * 2
        check(s[sp:sp + cw * 2] == d[dp:dp + cw * 2], "pixels are the source's, unchanged")
        check(os.path.getsize(dst) < os.path.getsize(src) / 2, "cropped file is much smaller")

        # 2. Planet missing from many frames (cloud): archived whole.
        src2 = os.path.join(td, "cloudy-Saturn.ser")
        _synthetic_ser(src2, 200, 160, 10, 8, False, [(100, 80)] * 10, 10, missing={2, 3, 4, 5})
        win2 = crop_window(src2)
        check(win2["keep_whole"] is not None and "missing" in win2["keep_whole"], "cloudy run is kept whole")

        # 3. A planet filling the frame: no crop.
        src3 = os.path.join(td, "big-Moon.ser")
        _synthetic_ser(src3, 120, 100, 4, 8, False, [(60, 50)] * 4, 45)
        check(crop_window(src3)["keep_whole"] is not None, "window that keeps most of the frame: kept whole")

        # 4. Archive: add-only uploads, composite off, impersonation, golden whole, skip list, index.
        night = os.path.join(td, "night")
        os.makedirs(night)
        a = os.path.join(night, "2026-12-27-0412_3-Jupiter.ser")
        shutil.copy(src, a)
        with open(os.path.join(night, "2026-12-27-0412_3-Jupiter_observation.txt"), "w") as f:
            f.write("target = Jupiter\nsite_lat_deg = 12.3456\n")
        g = os.path.join(night, "2026-12-27-0420_1-Jupiter.ser")
        shutil.copy(src, g)
        noise = os.path.join(night, "2026-12-27-0430_1-Jupiter.ser")
        shutil.copy(src, noise)
        with open(os.path.join(td, "skip.txt"), "w") as f:
            f.write(os.path.basename(noise) + "\n")
        fake = _FakeRun()
        gc = Gcloud(run=fake, say=lambda *_: None)
        ns = argparse.Namespace(paths=[night], skip_list=os.path.join(td, "skip.txt"), golden="satellite",
                                golden_files=[g], no_crop=False, bucket=ARCHIVE_BUCKET, work=os.path.join(td, "w"),
                                keep_work=False)
        archive(ns, gc, say=lambda *_: None)
        sers = {k: v for k, v in fake.objects.items() if k.endswith(".ser")}
        check(len(sers) == 2, "two SERs uploaded, the skip-listed one left out")
        ga = [v for k, v in sers.items() if k.endswith("0420_1-Jupiter.ser")]
        check(ga and len(ga[0][1]) == os.path.getsize(src), "golden SER uploaded whole")
        ca = [v for k, v in sers.items() if k.endswith("0412_3-Jupiter.ser")]
        check(ca and len(ca[0][1]) < os.path.getsize(src), "ordinary SER uploaded cropped")
        check(any(k.endswith("_observation.txt") for k in fake.objects), "sidecars go with the SER (private bucket)")
        check(any(k.endswith("_crop.txt") for k in fake.objects), "crop record uploaded beside it")
        check(any("/index/" in k and k.endswith(".csv") for k in fake.objects), "night index written as a new object")
        ser_cmds = [(c, e) for c, e in fake.cmds if c[1:3] == ["storage", "cp"]]
        check(all("--if-generation-match=0" in c for c, _e in ser_cmds), "every archive upload is add-only")
        check(all(e == "False" for _c, e in ser_cmds), "parallel composite uploads off for the archive")
        check(all(any(x.startswith("--impersonate-service-account=") for x in c) for c, _e in fake.cmds),
              "every call acts as the publisher account")
        check(all(c[4].startswith("gs://%s/" % ARCHIVE_BUCKET) for c, _e in ser_cmds), "SERs and sidecars only go to the archive bucket")
        check(not os.path.exists(os.path.join(td, "w", "2026-12-27-0412_3-Jupiter.ser")), "temporary crop removed")
        # Run again: nothing is replaced.
        before = dict(fake.objects)
        archive(ns, gc, say=lambda *_: None)
        check(all(fake.objects[k][0] == before[k][0] for k in before), "a second run replaces nothing already there")

        # 5. Manifest merge.
        check(planet_tag("jupiter") == "Jupiter" and planet_tag("SATURN") == "Saturn", "targets spelled as the page's planet galleries read them")
        m = merge_manifest({"images": [{"id": "a", "date_ut": "2026-12-01T00:00:00Z"}]},
                           entry={"id": "b", "date_ut": "2026-12-12T00:00:00Z"})
        check([e["id"] for e in m["images"]] == ["b", "a"], "manifest newest first")
        m = merge_manifest(m, entry={"id": "a", "date_ut": "2026-12-01T00:00:00Z", "title": "new"})
        check(len(m["images"]) == 2 and m["images"][1].get("title") == "new", "same id replaces, never duplicates")
        m = merge_manifest(m, remove="b")
        check([e["id"] for e in m["images"]] == ["a"], "remove takes an entry off")

        # 6. Gallery copies: metadata stripped, location refused (needs Pillow).
        try:
            from PIL import Image, PngImagePlugin
        except ImportError:
            Image = None
            print("  skip  gallery image checks (Pillow not installed)")
        if Image:
            im = Image.new("RGB", (900, 700), (10, 10, 10))
            for x in range(300, 600):
                for yy in range(250, 450):
                    im.putpixel((x, yy), (200, 150, 100))
            info = PngImagePlugin.PngInfo()
            info.add_text("Comment", "site_lat_deg = 33.8 site_lon_deg = -112.1")
            png = os.path.join(td, "in.png")
            im.save(png, pnginfo=info)
            with open(png, "rb") as f:
                check(has_location(f.read()), "a PNG with a site text chunk is caught")
            ex = Image.Exif()
            ex[0x8825] = {1: "N", 2: (33.0, 48.0, 0.0)}
            jpg = os.path.join(td, "in.jpg")
            im.save(jpg, exif=ex, comment=b"latitude 33.8")
            with open(jpg, "rb") as f:
                check(has_location(f.read()), "a JPEG with an EXIF GPS block is caught")
            for p in (png, jpg):
                files = gallery_files(p)
                clean = all(not has_location(files[k][1]) for k in ("full", "web", "thumb"))
                check(clean, "%s: no copy carries location data" % os.path.basename(p))
            thumb = Image.open(io.BytesIO(files["thumb"][1]))
            deep = Image.new("I;16", (300, 200), 500)
            for x in range(100, 200):
                for yy in range(60, 140):
                    deep.putpixel((x, yy), 50000)
            tif = os.path.join(td, "as.tif")
            deep.save(tif)
            fd = gallery_files(tif)
            check(fd["kind"] == "still" and Image.open(io.BytesIO(fd["web"][1])).size == (300, 200),
                  "a 16-bit TIFF from AutoStakkert makes web and thumb copies")
            check(max(thumb.size) <= THUMB_EDGE, "thumbnail fits %d px" % THUMB_EDGE)
            frames = [Image.new("RGB", (100, 80), (i * 40, 0, 0)) for i in range(3)]
            gif = os.path.join(td, "anim.gif")
            frames[0].save(gif, save_all=True, append_images=frames[1:], duration=200, loop=0, comment=b"GPS here")
            fg = gallery_files(gif)
            check(fg["kind"] == "animation" and not has_location(fg["full"][1]), "GIF re-saved without its comment")
            # Publish with the fake bucket: three files, then the manifest.
            fake = _FakeRun()
            gc = Gcloud(run=fake, say=lambda *_: None)
            pa = argparse.Namespace(image=png, remove=None, title="Jupiter and the Great Red Spot", target="Jupiter",
                                    date_ut="2026-12-12T11:07:42Z", roi="640x480", bits=16, id=None,
                                    astrobin="https://app.astrobin.com/i/abc123", golden=None,
                                    telescope="Celestron NexStar 8SE", camera="ZWO ASI678MC",
                                    stacking="AutoStakkert", sharpening="waveSharp", bucket=GALLERY_BUCKET)
            publish(pa, gc, say=lambda *_: None)
            man = json.loads(fake.objects["gs://%s/manifest.json" % GALLERY_BUCKET][1])
            e = man["images"][0]
            check(e["location"] == LOCATION and "site" not in json.dumps(man), "manifest says Anthem, AZ and nothing more")
            check(all("gs://%s/%s" % (GALLERY_BUCKET, e["files"][k]) in fake.objects for k in ("full", "web", "thumb")),
                  "manifest names the uploaded files")
            cps = [c for c, _e in fake.cmds if c[1:3] == ["storage", "cp"] and "/manifest.json" not in c[4]]
            check(all("--cache-control=%s" % IMMUTABLE in c for c in cps), "image files are cached for a year")
            check(all(c[4].startswith("gs://%s/" % GALLERY_BUCKET) for c in cps), "gallery files only go to the gallery bucket")
            publish(pa, gc, say=lambda *_: None)
            man2 = json.loads(fake.objects["gs://%s/manifest.json" % GALLERY_BUCKET][1])
            check(len(man2["images"]) == 1, "publishing again replaces the entry")
            bad = argparse.Namespace(**dict(vars(pa), astrobin="https://evil.example/x"))
            try:
                publish(bad, gc, say=lambda *_: None)
                check(False, "a non-AstroBin link is refused")
            except SystemExit:
                check(True, "a non-AstroBin link is refused")
    finally:
        shutil.rmtree(td, ignore_errors=True)
    print("%s: %d failed" % ("FAILED" if fails else "passed", len(fails)))
    return 1 if fails else 0


# ── Command line ────────────────────────────────────────────────

def main(argv=None):
    if argv is None:
        argv = sys.argv[1:]
    if argv[:1] == ["--self-test"]:
        return self_test()
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--impersonate", default=PUBLISHER,
                    help="service account to act as (default %(default)s); '' to use your own sign-in")
    ap.add_argument("--dry-run", action="store_true", help="print the gcloud commands, upload nothing")
    sub = ap.add_subparsers(dest="cmd", required=True)

    g = sub.add_parser("gallery", help="publish an image to /gallery, or --remove one")
    g.add_argument("image", nargs="?")
    g.add_argument("--remove", metavar="ID")
    g.add_argument("--title")
    g.add_argument("--target")
    g.add_argument("--date-ut", dest="date_ut", help="2026-12-12T11:07:42Z")
    g.add_argument("--roi")
    g.add_argument("--bits", type=int)
    g.add_argument("--astrobin")
    g.add_argument("--golden", choices=GOLDEN_REASONS)
    g.add_argument("--id")
    g.add_argument("--telescope", default="Celestron NexStar 8SE")
    g.add_argument("--camera", default="ZWO ASI678MC")
    g.add_argument("--stacking", default="AutoStakkert")
    g.add_argument("--sharpening", default="waveSharp")
    g.add_argument("--bucket", default=GALLERY_BUCKET)

    a = sub.add_parser("archive", help="archive SERs and their sidecars to the private bucket")
    a.add_argument("paths", nargs="+", help="SER files or folders")
    a.add_argument("--skip-list", help="file of SER names to leave out (noise-only runs)")
    a.add_argument("--golden", choices=GOLDEN_REASONS, help="reason for the --golden-file SERs")
    a.add_argument("--golden-file", dest="golden_files", action="append", help="a golden SER (kept whole)")
    a.add_argument("--no-crop", action="store_true")
    a.add_argument("--work", help="folder for temporary crops (default .archive_tmp beside the SERs)")
    a.add_argument("--keep-work", action="store_true")
    a.add_argument("--bucket", default=ARCHIVE_BUCKET)

    c = sub.add_parser("crop", help="crop one SER locally, uploading nothing")
    c.add_argument("ser")
    c.add_argument("--out", required=True)

    args = ap.parse_args(argv)
    if args.cmd == "crop":
        win = crop_window(args.ser, say=print)
        print(json.dumps(win))
        if win["keep_whole"]:
            print("Would archive whole: %s" % win["keep_whole"])
            return 0
        n = write_crop(args.ser, args.out, win)
        print("Wrote %s (%d MB, from %d MB)" % (args.out, n >> 20, os.path.getsize(args.ser) >> 20))
        return 0
    gc = Gcloud(impersonate=args.impersonate or None, dry_run=args.dry_run)
    if args.cmd == "gallery":
        if not args.remove and not args.image:
            ap.error("gallery needs an image, or --remove ID")
        return publish(args, gc)
    if args.cmd == "archive":
        if args.golden_files and not args.golden:
            ap.error("--golden-file needs --golden REASON")
        return archive(args, gc)
    return 2


if __name__ == "__main__":
    sys.exit(main())
