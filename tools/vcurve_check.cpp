// ============================================================
// vcurve_check.cpp -- the Focus tab's V-curve against every recorded run
// ============================================================
//
// Phase 238.0. The owner: "Check it against all AF telemetry on
// StarMachine, not a couple of dates." Reads every source of autofocus
// points there is, builds each run's View with core/VCurve.h, draws it with
// gui/VCurvePanel.h (the Focus tab's own code) into a PNG, and prints one
// line per run with its shape verdict, then a summary.
//
//   vcurve_check.exe <outdir> [--jsonl FILE]... [--db FILE]... [--log FILE]... [@ARGFILE]
//
//   --jsonl  focus_history.jsonl copies: sweeps (HFD) and fine passes
//   --db     telemetry.db copies: fine-tunes and nudges (focus_point,
//            focus_decision), joined to focus_sweep for the rig
//   --log    raduk_log files: hardware fine-tunes from before the database
//            kept their probes ([REFINE] lines), hardware builds only
//
// Runs are de-duplicated by id across copies. sqlite3.dll must sit beside
// the exe (copy it from build\Release). Builds with cl /std:c++20 /EHsc
// /I src ... gdiplus.lib gdi32.lib user32.lib.
// ============================================================

#include <windows.h>
#include <gdiplus.h>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "core/VCurve.h"
#include "core/TelemetrySqlite.h"
#include "gui/VCurvePanel.h"

namespace vc = raduk::core::vcurve;
namespace afrun = raduk::core::afrun;
namespace fs = std::filesystem;

static std::string ReadAll(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
    return ss.str();
}

static int PngClsid(CLSID* id) {
    UINT n = 0, sz = 0;
    Gdiplus::GetImageEncodersSize(&n, &sz);
    std::vector<BYTE> buf(sz);
    auto* enc = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buf.data());
    Gdiplus::GetImageEncoders(n, sz, enc);
    for (UINT i = 0; i < n; ++i)
        if (wcscmp(enc[i].MimeType, L"image/png") == 0) { *id = enc[i].Clsid; return 1; }
    return 0;
}

static void Render(const vc::View& v, const std::string& path, int W, int H) {
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, W, H);
    HGDIOBJ old = SelectObject(dc, bmp);
    RECT rc{ 0, 0, W, H };
    raduk::gui::vcurvepanel::Draw(dc, rc, v);
    SelectObject(dc, old);
    {
        Gdiplus::Bitmap b(bmp, nullptr);
        CLSID id;
        if (PngClsid(&id)) b.Save(raduk::core::ToWide(path).c_str(), &id, nullptr);
    }
    DeleteObject(bmp); DeleteDC(dc); ReleaseDC(nullptr, screen);
}

struct Item { std::string id, source; vc::View v; };

// Hardware fine-tunes from a raduk_log: "[REFINE] start", the baseline, the
// probes and the last word.
static void FromLog(const std::string& path, std::vector<Item>& out, std::set<std::string>& seen) {
    const std::string text = ReadAll(path);
    if (text.find("[STARTUP] Hardware build") == std::string::npos) return;
    const std::string stem = fs::path(path).stem().string();   // raduk_log_20261211-223608
    std::string day;
    if (stem.size() >= 18) day = stem.substr(10, 8);
    std::istringstream in(text);
    std::string line;
    bool open = false;
    int startPos = 0; double baseScore = NAN, baseSpread = NAN;
    std::vector<vc::Probe> probes;
    std::string last, clock, target;
    auto num = [](const std::string& l, const char* key) {
        const size_t a = l.find(key);
        return a == std::string::npos ? NAN : vc::Num(l.substr(a + strlen(key)));
    };
    auto close = [&]() {
        if (!open || probes.empty()) { open = false; return; }
        const std::string id = "log:" + day + "-" + clock + "-" + std::to_string(startPos);
        if (seen.insert(id).second) {
            int64_t t = 0;
            {
                std::tm tm{};
                if (day.size() == 8 && clock.size() >= 8) {
                    tm.tm_year = std::stoi(day.substr(0, 4)) - 1900; tm.tm_mon = std::stoi(day.substr(4, 2)) - 1;
                    tm.tm_mday = std::stoi(day.substr(6, 2)); tm.tm_hour = std::stoi(clock.substr(0, 2));
                    tm.tm_min = std::stoi(clock.substr(3, 2)); tm.tm_sec = std::stoi(clock.substr(6, 2));
                    tm.tm_isdst = -1;
                    t = (int64_t)std::mktime(&tm);
                }
            }
            Item it;
            it.id = id; it.source = fs::path(path).filename().string();
            it.v = vc::FromProbes(probes, startPos, baseScore, baseSpread, startPos, NAN, NAN, last, false,
                                  target, t, true, "hardware");
            out.push_back(it);
        }
        open = false;
    };
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t at = line.find("[REFINE] ");
        if (line.find("[AF] Target ") != std::string::npos || line.find("target=") != std::string::npos) {
            const size_t a = line.find("target=");
            if (a != std::string::npos) { target = line.substr(a + 7); target = target.substr(0, target.find_first_of(" ,")); }
        }
        if (at == std::string::npos) continue;
        const std::string body = line.substr(at + 9);
        if (body.rfind("start pos=", 0) == 0) {
            close();
            open = true; probes.clear(); last.clear(); baseScore = baseSpread = NAN;
            startPos = (int)std::lround(num(body, "start pos="));
            clock = line.substr(0, 8);
        } else if (!open) {
            continue;
        } else if (body.rfind("baseline ", 0) == 0) {
            baseScore = num(body, "score="); baseSpread = num(body, "spread=");
        } else if (body.rfind("probe pos=", 0) == 0) {
            vc::Probe q;
            q.pos = (int)std::lround(num(body, "probe pos="));
            q.score = num(body, "score="); q.spread = num(body, "spread=");
            q.dir = body.find(" outward ") != std::string::npos ? 1 : body.find(" inward ") != std::string::npos ? -1 : 0;
            { const double pk = num(body, "peak="); q.peak = std::isfinite(pk) ? (int)std::lround(pk) : -1; }
            q.kept = body.find(" kept") != std::string::npos;
            probes.push_back(q);
        } else {
            last = body;
            if (last.size() > 90) last = last.substr(0, 90) + "...";
        }
    }
    close();
}

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: vcurve_check <outdir> [--jsonl F]... [--db F]... [--log F]...\n"); return 2; }
    const std::string outDir = argv[1];
    fs::create_directories(outDir);
    std::vector<std::string> jsonls, dbs, logs, args;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a.size() > 1 && a[0] == '@') {   // @FILE: one argument a line (a long list of logs)
            std::istringstream in(ReadAll(a.substr(1)));
            std::string l;
            while (std::getline(in, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); if (!l.empty()) args.push_back(l); }
        } else {
            args.push_back(a);
        }
    }
    for (size_t i = 0; i + 1 < args.size(); i += 2) {
        const std::string& k = args[i];
        if (k == "--jsonl") jsonls.push_back(args[i + 1]);
        else if (k == "--db") dbs.push_back(args[i + 1]);
        else if (k == "--log") logs.push_back(args[i + 1]);
    }
    Gdiplus::GdiplusStartupInput gsi;
    ULONG_PTR tok = 0;
    Gdiplus::GdiplusStartup(&tok, &gsi, nullptr);

    std::vector<Item> items;
    std::set<std::string> seen;
    std::map<std::string, int> noCurve;   // runs with nothing to draw, by kind
    for (const auto& jp : jsonls) {
        const std::string text = ReadAll(jp);
        std::istringstream in(text);
        std::string line;
        while (std::getline(in, line)) {
            if (line.find("\"kind\":\"sweep\"") == std::string::npos) continue;
            raduk::core::replay::J j;
            if (!raduk::core::replay::Reader(line).Parse(j) || j["kind"].s != "sweep") continue;
            const afrun::Run r = afrun::RunFrom(j);
            if (!seen.insert("run:" + r.id).second) continue;
            if (r.curve.empty()) { ++noCurve[(r.rig.empty() ? "hardware" : r.rig) + " " + (r.kind.empty() ? "?" : r.kind)]; continue; }
            Item it; it.id = r.id; it.source = fs::path(jp).parent_path().filename().string() + "/" + fs::path(jp).filename().string();
            it.v = vc::FromSweepLine(j, true);
            if (it.v.valid) items.push_back(it);
        }
    }
    for (const auto& d : dbs) {
        raduk::core::telemetry::SqliteReader rd(d);
        std::string why;
        if (!rd.Open(why)) { std::printf("cannot open %s: %s\n", d.c_str(), why.c_str()); continue; }
        raduk::core::telemetry::Rows dec;
        rd.Rows("SELECT d.refine_id, d.kind, d.pos_before, d.pos_after, d.fit_pos, d.fit_sigma, d.decision, d.target, "
                "d.t_utc_ms, COALESCE(s.rig,'') FROM focus_decision d LEFT JOIN focus_sweep s ON s.id = d.refine_id "
                "WHERE d.kind IN ('refine','nudge','approach') ORDER BY d.t_utc_ms", dec);
        for (const auto& r : dec) {
            if (r.size() < 10 || !seen.insert("db:" + r[0] + ":" + r[1]).second) continue;
            raduk::core::telemetry::Rows pts;
            rd.Rows("SELECT pos, score, spread, kept, why, direction, peak FROM focus_point WHERE refine_id = '" + r[0] + "' ORDER BY id", pts);
            const std::string rig = (r[9].empty() || r[9] == "sky") ? "hardware" : r[9];
            if (pts.empty()) { ++noCurve[rig + " " + r[1] + " (no probes)"]; continue; }
            Item it; it.id = r[0]; it.source = fs::path(d).filename().string();
            it.v = vc::FromRows(std::vector<std::string>(r.begin(), r.begin() + 9), pts, true, rig);
            if (!it.v.valid) { ++noCurve[rig + " " + r[1] + " (rows unreadable)"]; continue; }
            items.push_back(it);
        }
    }
    // The logs' fine-tunes, less those the database has too (same start
    // within two minutes: the database's copy has the target and the fit).
    {
        std::vector<Item> fromLogs;
        for (const auto& l : logs) FromLog(l, fromLogs, seen);
        int dup = 0;
        for (auto& li : fromLogs) {
            bool have = false;
            for (const auto& it : items)
                if (it.v.kind != vc::Kind::Sweep && it.v.haveEnds && it.v.start == li.v.start &&
                    std::llabs(it.v.unixSec - li.v.unixSec) <= 120) { have = true; break; }
            if (have) { ++dup; continue; }
            items.push_back(std::move(li));
        }
        std::printf("log fine-tunes the database also holds, left out: %d\n", dup);
    }
    // The CFZ from the derived 4.06 um a step at f/10 (rig.ini 2032 / 203).
    const vc::Cfz cfz = vc::CfzFor(2032.0 / 203.0, 4.06, false);
    for (auto& it : items) vc::SetCfz(it.v, cfz);

    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.v.unixSec < b.v.unixSec; });
    std::map<std::string, int> byKind, flags;
    int clean = 0, amber = 0, n = 0;
    std::printf("%-4s %-17s %-9s %-14s %-9s %-10s %3s %8s %9s %-11s %s\n", "#", "when", "rig", "kind", "target",
                "status", "pts", "depth/n", "width", "source", "shape");
    for (auto& it : items) {
        ++n;
        const auto& v = it.v;
        char file[64];
        std::snprintf(file, sizeof file, "%03d.png", n);
        Render(v, (fs::path(outDir) / file).string(), 505, 560);
        const std::string kind = vc::KindName(v.kind);
        ++byKind[v.rig + " " + kind];
        const bool fitBad = v.fitLine.ok && !v.fitLine.clean;
        if (v.shape.clean && !fitBad) ++clean; else ++amber;
        if (!v.shape.clean) ++flags["shape " + v.shape.flag.substr(0, v.shape.flag.find(':'))];
        if (fitBad) ++flags["fit " + v.fitLine.flag.substr(0, v.fitLine.flag.find(':'))];
        if (v.clipped) ++flags["clipped steps"];
        if (std::isfinite(v.fitLine.rmsRel)) std::fprintf(stderr, "rmsRel %s %.3f %s\n", vc::KindName(v.kind), v.fitLine.rmsRel, v.target.c_str());
        if (std::isfinite(v.fitLine.ratio)) std::fprintf(stderr, "AB %s %.3f %s\n", vc::KindName(v.kind), v.fitLine.ratio, v.target.c_str());
        char w[32];
        if (std::isfinite(v.shape.width)) std::snprintf(w, sizeof w, "%.0f", v.shape.width);
        else std::snprintf(w, sizeof w, "%s", v.shape.widthOpen ? "open" : "-");
        std::printf("%03d  %-17s %-9s %-14s %-9.9s %-10s %3d %8s %9s %-11.11s %s\n", n,
                    raduk::gui::vcurvepanel::WhenText(v.unixSec).c_str(), v.rig.c_str(), kind.c_str(),
                    v.target.c_str(), v.status.c_str(), (int)v.pts.size(), vc::Times(v.shape.ratio).c_str(), w,
                    it.source.c_str(), ((v.shape.clean ? std::string("clean") : "AMBER " + v.shape.flag) + "  | " + v.fitLine.text +
                    (fitBad ? "  AMBER " + v.fitLine.flag : std::string()) + (v.clipped ? "  clip " + std::to_string(v.clipped) : std::string())).c_str());
    }
    std::printf("\n%d runs drawn: %d clean, %d amber\n", n, clean, amber);
    for (const auto& [k, c] : byKind) std::printf("  %-28s %d\n", k.c_str(), c);
    std::printf("amber, by reason:\n");
    for (const auto& [k, c] : flags) std::printf("  %-28s %d\n", k.c_str(), c);
    std::printf("runs with no points to draw (the keeper, failed or empty runs):\n");
    for (const auto& [k, c] : noCurve) std::printf("  %-28s %d\n", k.c_str(), c);
    Gdiplus::GdiplusShutdown(tok);
    return 0;
}
