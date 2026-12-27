#pragma once
// ============================================================
//  GrsMeasureTool.h -- phase 215.1: grs_measure, the Red Spot measured
//  from the owner's own stacks, as a command-line tool
//
//    RadukCapture.exe --tool grs_measure <stack or captures folder> ...
//                     [--mirrored yes|no] [--write] [--data <folder>]
//
//  Finds Jupiter stacks (AutoStakkert's output beside each recording,
//  <recording>_AS\AS_Pnn\<image>, the one nearest 25% for each recording,
//  sharpened copies left out), or takes the images named. The moment is
//  the UT midpoint phase 108 puts in front of every recording's name
//  ("2026-12-27-0835_2-Jupiter_..."); an image without one is skipped and
//  said so. Each stack is measured by sky/GrsMeasure.h; stacks within 3
//  hours of each other are one session, and a session's run settles
//  whether the images are mirrored. Otherwise, in order: --mirrored (or
//  rig.ini GrsImageMirrored), the terminator (on a gibbous disc the limb
//  fits markedly better with the dark side left out for one reading than
//  for the other), the published fit. A stack whose reading stays open is
//  reported and not written.
//
//  Every measurement is compared with the fit from the JUPOS table
//  (grs_measurements.csv, phase 225), which the tool reads but never
//  changes. --write keeps the measurements in grs_own_images.csv beside
//  it (source "image"), replacing an earlier row of the same stack; the
//  app's Red Spot fit reads that file on its next load (core/GrsDesk.h).
//
//  Pure: no Windows. tests/grs_measure.cpp.
// ============================================================

#include "core/ImageRead.h"
#include "sky/GrsData.h"
#include "sky/GrsMeasure.h"
#include "sky/JupiterEvents.h"
#include "sky/SkyObject.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace raduk::core::grstool {

// Filled by the app before a run (main.cpp): where the Red Spot table is
// kept, and rig.ini's GrsImageMirrored ("yes", "no" or empty).
struct Defaults {
    std::string dataFolder;
    std::string mirrored;
};
inline Defaults& AppDefaults() { static Defaults d; return d; }

inline std::string OwnImagesFile(const std::string& folder) { return folder + "/grs_own_images.csv"; }
inline std::string TableFile(const std::string& folder)     { return folder + "/grs_measurements.csv"; }

inline std::string Lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
inline bool IsImageExt(const std::string& ext) {
    const std::string e = Lower(ext);
    return e == ".tif" || e == ".tiff" || e == ".png" || e == ".fit" || e == ".fits";
}
// "yes"/"no" (and the usual spellings) to a parity; Unknown otherwise.
inline raduk::sky::grs::Parity ParseMirrored(const std::string& s) {
    const std::string v = Lower(s);
    if (v == "yes" || v == "true" || v == "1" || v == "mirrored") return raduk::sky::grs::Parity::Mirrored;
    if (v == "no" || v == "false" || v == "0" || v == "sky") return raduk::sky::grs::Parity::Sky;
    return raduk::sky::grs::Parity::Unknown;
}

struct Item { std::string path; double jd = 0; };

// The stacks to measure. Folders are searched for AutoStakkert's output of
// Jupiter recordings, one image a recording (nearest 25%); a file named
// directly is taken as it is.
inline std::vector<Item> Collect(const std::vector<std::string>& roots, std::vector<std::string>& skipped) {
    namespace fs = std::filesystem;
    std::vector<Item> out;
    struct Best { std::string path; int dist = 1000; };
    std::map<std::string, Best> perRecording;
    for (const auto& root : roots) {
        std::error_code ec;
        if (fs::is_regular_file(root, ec)) {
            if (!IsImageExt(fs::path(root).extension().string())) { skipped.push_back(root + ": not an image (.tif, .png, .fit)"); continue; }
            perRecording[root] = { root, 0 };
            continue;
        }
        if (!fs::is_directory(root, ec)) { skipped.push_back(root + ": not found"); continue; }
        for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; it != end; it.increment(ec)) {
            if (ec) break;
            if (!it->is_regular_file(ec)) continue;
            const fs::path p = it->path();
            if (!IsImageExt(p.extension().string())) continue;
            const std::string low = Lower(p.string());
            if (low.find("jupiter") == std::string::npos) continue;
            const std::string fn = Lower(p.filename().string());
            if (fn.find("_conv") != std::string::npos || fn.find("sharp") != std::string::npos) continue;
            const std::string sub = p.parent_path().filename().string();
            const std::string asDir = p.parent_path().parent_path().filename().string();
            if (sub.size() < 5 || sub.rfind("AS_P", 0) != 0) continue;
            if (asDir.size() < 3 || asDir.substr(asDir.size() - 3) != "_AS") continue;
            const int pct = std::atoi(sub.c_str() + 4);
            const int dist = std::abs(pct - 25);
            const std::string key = p.parent_path().parent_path().string();
            auto f = perRecording.find(key);
            if (f == perRecording.end() || dist < f->second.dist ||
                (dist == f->second.dist && p.string() < f->second.path))
                perRecording[key] = { p.string(), dist };
        }
    }
    for (const auto& kv : perRecording) {
        const std::string& path = kv.second.path;
        const double jd = raduk::sky::grs::JdFromWinJuposStamp(path);
        if (jd <= 0) { skipped.push_back(path + ": no UT stamp in the name (yyyy-mm-dd-hhmm_t, phase 108)"); continue; }
        out.push_back({ path, jd });
    }
    std::sort(out.begin(), out.end(), [](const Item& a, const Item& b) { return a.jd < b.jd; });
    return out;
}

// The geometry at a moment, from the app's own ephemeris.
inline raduk::sky::grs::Moment MomentAt(double jdUt) {
    namespace G = raduk::sky::grs;
    G::Moment m;
    m.cmII = raduk::sky::jupiter::CentralMeridians(jdUt).sysII;
    raduk::sky::PlanetGeo g;
    if (raduk::sky::GeocentricJ2000("Jupiter", jdUt, g)) {
        double pa = 0;
        G::SubEarth(g.raHours, g.decDeg, jdUt + raduk::sky::DELTA_T_SEC / 86400.0, m.deDeg, pa);
        double sra = 0, sdec = 0;
        raduk::sky::SunRADec(jdUt, sra, sdec);
        G::SunOnSky(g.raHours, g.decDeg, sra, sdec, g.distAU, g.helioAU, g.sunAU, m.sunPaDeg, m.phaseDeg);
    }
    return m;
}

inline std::string UtText(double jd) {
    int y, mo, d;
    raduk::sky::jupiter::UtDate(jd, y, mo, d);
    const double frac = jd + 0.5 - std::floor(jd + 0.5);
    const double minutes = frac * 1440.0;
    const int hh = (int)(minutes / 60.0);
    const double mm = minutes - hh * 60.0;
    char b[40];
    std::snprintf(b, sizeof b, "%04d-%02d-%02d %02d:%04.1f UTC", y, mo, d, hh, mm);
    return b;
}

struct Row {
    Item item;
    raduk::sky::grs::Reading r;
    raduk::sky::grs::Moment m;
    raduk::sky::grs::Parity parity = raduk::sky::grs::Parity::Unknown;
    std::string paritySource;
    double lon = 0;
    std::string why;    // when not measured
};

struct Out {
    std::string text;
    void put(const char* fmt, ...) {
        char buf[2048];
        va_list ap; va_start(ap, fmt);
        std::vsnprintf(buf, sizeof buf, fmt, ap);
        va_end(ap);
        text += buf;
    }
};

// The terminator's say for one stack: the reading whose limb fits markedly
// better with that reading's dark side left out. Unknown unless the phase
// is 6 degrees or more and one fit's rms is at most 0.6 of the other's.
inline raduk::sky::grs::Parity ParityFromTerminator(const raduk::sky::grs::Reading& r, double phaseDeg) {
    using raduk::sky::grs::Parity;
    if (!r.ok || std::fabs(phaseDeg) < 6.0) return Parity::Unknown;
    const double lo = (std::min)(r.rmsSky, r.rmsMirrored), hi = (std::max)(r.rmsSky, r.rmsMirrored);
    if (!(hi > 0) || lo > 0.6 * hi) return Parity::Unknown;
    return r.rmsSky < r.rmsMirrored ? Parity::Sky : Parity::Mirrored;
}

// The whole run, measured and decided. Images are read through `read`, so
// the bench can hand them in.
using ReadFn = std::function<bool(const std::string&, raduk::core::imageread::Image&, std::string&)>;

inline std::vector<Row> MeasureAll(const std::vector<Item>& items, raduk::sky::grs::Parity setting,
                                   const std::string& settingName, const raduk::sky::grs::Fit* fit,
                                   const ReadFn& read, Out& o) {
    namespace G = raduk::sky::grs;
    std::vector<Row> rows;
    for (const auto& it : items) {
        Row row; row.item = it;
        raduk::core::imageread::Image im; std::string err;
        if (!read(it.path, im, err)) { row.why = "could not read it: " + err; rows.push_back(row); continue; }
        G::RgbView v{ im.w, im.h, im.channels, im.px.data(), im.maxValue };
        row.m = MomentAt(it.jd);
        row.r = G::MeasureStack(v, row.m);
        if (!row.r.ok) row.why = row.r.why;
        rows.push_back(row);
    }
    // Sessions: stacks within 3 hours of the one before.
    size_t a = 0;
    while (a < rows.size()) {
        size_t b = a + 1;
        while (b < rows.size() && rows[b].item.jd - rows[b - 1].item.jd <= 3.0 / 24.0) ++b;
        std::vector<G::RunReading> run;
        for (size_t i = a; i < b; ++i)
            if (rows[i].r.ok) run.push_back({ rows[i].item.jd, rows[i].r.lonSky, rows[i].r.lonMirrored });
        const G::ParityVerdict pv = G::ParityFromRun(run);
        if (pv.parity != G::Parity::Unknown) {
            char b2[160];
            std::snprintf(b2, sizeof b2, "the run, %d stacks over %.0f min (%+.2f vs %+.2f deg/min)",
                          (int)run.size(), pv.spanMin,
                          pv.parity == G::Parity::Sky ? pv.slopeSky : pv.slopeMirrored,
                          pv.parity == G::Parity::Sky ? pv.slopeMirrored : pv.slopeSky);
            if (setting != G::Parity::Unknown && setting != pv.parity)
                o.put("  note: the run says %s, %s says %s; the run's measurement is used\n",
                      G::ParityName(pv.parity), settingName.c_str(), G::ParityName(setting));
            for (size_t i = a; i < b; ++i) if (rows[i].r.ok) { rows[i].parity = pv.parity; rows[i].paritySource = b2; }
        } else {
            for (size_t i = a; i < b; ++i) {
                if (!rows[i].r.ok) continue;
                Row& r = rows[i];
                if (setting != G::Parity::Unknown) { r.parity = setting; r.paritySource = settingName; continue; }
                const G::Parity t = ParityFromTerminator(r.r, r.m.phaseDeg);
                if (t != G::Parity::Unknown) { r.parity = t; r.paritySource = "the terminator"; continue; }
                if (fit && fit->ok) {
                    const G::Parity f = G::ParityFromFit(r.r.lonSky, r.r.lonMirrored, G::FitLongitude(*fit, r.item.jd));
                    if (f != G::Parity::Unknown) { r.parity = f; r.paritySource = "the published fit (nearer of two readings)"; continue; }
                }
                r.why = std::string("mirrored or not is open: ") + (pv.why.empty() ? "no run" : pv.why) +
                        "; set --mirrored yes|no or rig.ini GrsImageMirrored";
            }
        }
        for (size_t i = a; i < b; ++i) {
            Row& r = rows[i];
            if (r.r.ok && r.parity != G::Parity::Unknown)
                r.lon = r.parity == G::Parity::Mirrored ? r.r.lonMirrored : r.r.lonSky;
        }
        a = b;
    }
    return rows;
}

inline std::vector<raduk::sky::grs::Measure> ReadCsv(const std::string& path) {
    std::vector<raduk::sky::grs::Measure> v;
    std::ifstream in(path);
    std::string line;
    raduk::sky::grs::Measure m;
    while (in && std::getline(in, line))
        if (raduk::sky::grs::ParseCsvLine(line, m)) v.push_back(m);
    return v;
}

inline std::string FileName(const std::string& p) {
    const size_t s = p.find_last_of("/\\");
    std::string n = s == std::string::npos ? p : p.substr(s + 1);
    for (char& c : n) if (c == ',') c = ';';   // the table is comma separated
    return n;
}

inline int Run(const std::vector<std::string>& args, Out& o, const ReadFn& readIn = nullptr) {
    namespace G = raduk::sky::grs;
    const char* usage =
        "usage: grs_measure <stack image or captures folder> ... [--mirrored yes|no] [--write] [--data <folder>]\n";
    std::vector<std::string> roots;
    std::string mirroredArg, data = AppDefaults().dataFolder;
    bool write = false;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a == "--mirrored" || a == "--data") {
            if (i + 1 >= args.size()) { o.put("%s needs a value\n", a.c_str()); return 2; }
            (a == "--mirrored" ? mirroredArg : data) = args[++i];
        }
        else if (a == "--write") write = true;
        else if (!a.empty() && a[0] == '-') { o.put("unknown option %s\n%s", a.c_str(), usage); return 2; }
        else roots.push_back(a);
    }
    if (roots.empty()) { o.put("%s", usage); return 2; }
    G::Parity setting = G::Parity::Unknown;
    std::string settingName;
    if (!mirroredArg.empty()) {
        setting = ParseMirrored(mirroredArg);
        if (setting == G::Parity::Unknown) { o.put("--mirrored: yes or no\n"); return 2; }
        settingName = "--mirrored " + mirroredArg;
    } else if (ParseMirrored(AppDefaults().mirrored) != G::Parity::Unknown) {
        setting = ParseMirrored(AppDefaults().mirrored);
        settingName = "rig.ini GrsImageMirrored=" + AppDefaults().mirrored;
    }
    if (write && data.empty()) { o.put("--write needs --data <folder> (the app passes its own)\n"); return 2; }

    std::vector<std::string> skipped;
    const std::vector<Item> items = Collect(roots, skipped);
    o.put("grs_measure: %d Jupiter stack%s\n", (int)items.size(), items.size() == 1 ? "" : "s");
    for (const auto& s : skipped) o.put("  skipped %s\n", s.c_str());
    if (items.empty()) return 1;

    // The published fit, for comparison (and the last word on mirroring).
    G::Fit fit;
    std::string fitWhy = "no table";
    if (!data.empty()) {
        const auto table = ReadCsv(TableFile(data));
        if (!table.empty()) { fit = G::FitDrift(table); fitWhy = fit.ok ? "" : fit.why; }
    }
    const ReadFn read = readIn ? readIn : ReadFn([](const std::string& p, raduk::core::imageread::Image& im, std::string& e) {
        return raduk::core::imageread::Read(p, im, e);
    });
    const std::vector<Row> rows = MeasureAll(items, setting, settingName, fit.ok ? &fit : nullptr, read, o);

    int good = 0;
    std::vector<G::Measure> fresh;
    for (const auto& r : rows) {
        o.put("  %s  %s\n", UtText(r.item.jd).c_str(), FileName(r.item.path).c_str());
        if (!r.r.ok) { o.put("      not measured: %s\n", r.why.c_str()); continue; }
        o.put("      CM II %.1f, phase %.1f deg; disc radius %.1f px (limb rms %.2f px), spot at %.1f deg south, contrast %.3f, s/n %.0f\n",
              r.m.cmII, r.m.phaseDeg, r.r.disc.a, r.r.disc.limbRms, -r.r.latG, r.r.spot.contrast, r.r.spot.snr);
        o.put("      as the sky %.1f, mirrored %.1f\n", r.r.lonSky, r.r.lonMirrored);
        if (r.parity == G::Parity::Unknown) { o.put("      not kept: %s\n", r.why.c_str()); continue; }
        ++good;
        if (fit.ok) {
            const double f = G::FitLongitude(fit, r.item.jd);
            o.put("      Red Spot at System II %.1f (%s, from %s); the published fit says %.1f (%+.1f)\n",
                  r.lon, G::ParityName(r.parity), r.paritySource.c_str(), f, G::Wrap180(r.lon - f));
        } else {
            o.put("      Red Spot at System II %.1f (%s, from %s)\n", r.lon, G::ParityName(r.parity), r.paritySource.c_str());
        }
        G::Measure m;
        m.jd = r.item.jd; m.lon2 = r.lon; m.kind = "centre"; m.source = "image"; m.who = FileName(r.item.path);
        fresh.push_back(m);
    }
    if (!fit.ok) o.put("  (no comparison: %s)\n", fitWhy.c_str());
    if (good >= 2) {
        std::vector<double> lons;
        for (const auto& m : fresh) lons.push_back(m.lon2);
        const double ref = lons[0];
        std::vector<double> d;
        for (double l : lons) d.push_back(G::Wrap180(l - ref));
        o.put("  median of %d: System II %.1f\n", good, G::Norm360d(ref + G::meas::MedianOf(d)));
    }
    if (write && !fresh.empty()) {
        const std::string path = OwnImagesFile(data);
        std::vector<G::Measure> keep;
        for (const auto& m : ReadCsv(path)) {
            bool replaced = false;
            for (const auto& f : fresh) if (f.who == m.who) { replaced = true; break; }
            if (!replaced) keep.push_back(m);
        }
        keep.insert(keep.end(), fresh.begin(), fresh.end());
        std::sort(keep.begin(), keep.end(), [](const G::Measure& x, const G::Measure& y) { return x.jd < y.jd; });
        std::error_code ec;
        std::filesystem::create_directories(data, ec);
        std::ofstream outFile(path, std::ios::trunc);
        if (!outFile) { o.put("  could not write %s\n", path.c_str()); return 1; }
        outFile << "# Great Red Spot System II longitudes measured from this telescope's own stacks (phase 215.1).\n"
                   "jd,date,lon2,kind,source,who\n";
        for (const auto& m : keep) outFile << G::CsvLine(m) << "\n";
        o.put("  wrote %d measurement%s to %s (%d rows in all); the app's Red Spot fit reads it on its next load\n",
              (int)fresh.size(), fresh.size() == 1 ? "" : "s", path.c_str(), (int)keep.size());
    } else if (!fresh.empty()) {
        o.put("  not written: add --write to keep these in the Red Spot table\n");
    }
    return good > 0 ? 0 : 1;
}

}  // namespace raduk::core::grstool
