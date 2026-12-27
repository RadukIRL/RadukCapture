// mars_surface: the emulator's Mars globe shows tonight's face (backlog 1.19).
//
//   1. The middle of the disc is the central meridian and the sub-Earth
//      latitude.
//   2. East (left, north up) carries the larger west longitudes, so a
//      marking comes in on the left and leaves on the right as the
//      meridian grows. Before 1.19 the longitude ran the other way.
//   3. Syrtis Major is left of centre at CM 270 and right of it at CM 310.
//   4. The cap on the pole tipped toward us is the large one: north for
//      the 2027 opposition (+20), south for the old fixed -15.
//   5. The pole's position angle turns the globe: at PA 90 the north cap
//      is on the east (left) side.
#include "core/MarsSurface.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    std::printf("  [%s] %-60s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

// The disc drawn N x N, the colour mid-grey before the surface: how much
// each pixel is darkened (below 1) or whitened (cap).
struct Disc { static const int N = 121; float f[N][N]; bool on[N][N]; };
static void Draw(const MarsView& v, Disc& d) {
    for (int py = 0; py < Disc::N; ++py)
        for (int px = 0; px < Disc::N; ++px) {
            const float x = (px - 60) / 60.0f, y = (py - 60) / 60.0f, r2 = x * x + y * y;
            d.on[py][px] = r2 <= 1.0f;
            d.f[py][px] = 1.0f;
            if (!d.on[py][px]) continue;
            float r = 0.5f, g = 0.3f, b = 0.2f;   // reddish, so a cap shows as blue rising
            MarsSurface(x, y, std::sqrt(1.0f - r2), v, r, g, b);
            d.f[py][px] = b / 0.2f;
        }
}
// Whitened (cap) pixels in a band of rows.
static int CapPixels(const Disc& d, int y0, int y1, int x0 = 0, int x1 = Disc::N) {
    int n = 0;
    for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) if (d.on[y][x] && d.f[y][x] > 1.3f) ++n;
    return n;
}
// The x of the darkest point on the row through the middle band (10 N).
static float DarkestX(const Disc& d, int row) {
    float best = 9, bx = 0;
    for (int x = 0; x < Disc::N; ++x) if (d.on[row][x] && d.f[row][x] < best) { best = d.f[row][x]; bx = (x - 60) / 60.0f; }
    return bx;
}

int main() {
    std::printf("mars_surface\n");
    char det[160];

    // 1. The middle.
    {
        MarsView v; v.cmDeg = 295.1f; v.latDeg = 20.4f; v.polePADeg = 10.6f;
        float lon = 0, lat = 0;
        MarsPointAt(0, 0, 1, v, lon, lat);
        std::snprintf(det, sizeof det, "lon %.2f lat %.2f", lon, lat);
        Check(std::fabs(lon - 295.1f) < 0.01f && std::fabs(lat - 20.4f) < 0.01f, "the middle of the disc is the CM and the tilt", det);
    }
    // 2. East is the larger longitude.
    {
        MarsView v; v.cmDeg = 100.0f; v.latDeg = 0.0f;
        float lonE = 0, lonW = 0, lat = 0;
        MarsPointAt(-0.5f, 0, std::sqrt(0.75f), v, lonE, lat);
        MarsPointAt( 0.5f, 0, std::sqrt(0.75f), v, lonW, lat);
        std::snprintf(det, sizeof det, "left %.1f, right %.1f", lonE, lonW);
        Check(std::fabs(lonE - 130.0f) < 0.1f && std::fabs(lonW - 70.0f) < 0.1f, "left (east) is 30 W more than the CM, right 30 less", det);
    }
    // 3. Syrtis Major crosses from left to right.
    {
        MarsView v; v.latDeg = 0.0f;
        Disc d;
        v.cmDeg = 270.0f; Draw(v, d);
        const int row = 60 - (int)std::lround(60.0 * std::sin(10.0 * 3.14159265 / 180.0));
        const float before = DarkestX(d, row);
        v.cmDeg = 310.0f; Draw(v, d);
        const float after = DarkestX(d, row);
        std::snprintf(det, sizeof det, "x %.2f at CM 270, %.2f at CM 310", before, after);
        Check(before < -0.15f && after > 0.15f, "Syrtis Major comes in on the left and moves right", det);
    }
    // 4. Which cap.
    {
        Disc d;
        MarsView v; v.cmDeg = 295.1f; v.latDeg = 20.4f; v.polePADeg = 0.0f;
        Draw(v, d);
        const int top = CapPixels(d, 0, 40), bottom = CapPixels(d, 81, Disc::N);
        std::snprintf(det, sizeof det, "top %d, bottom %d", top, bottom);
        Check(top > 100 && bottom == 0, "2027: the north cap in view, no south cap", det);
        v.latDeg = -15.0f; Draw(v, d);
        const int top2 = CapPixels(d, 0, 40), bottom2 = CapPixels(d, 81, Disc::N);
        std::snprintf(det, sizeof det, "top %d, bottom %d", top2, bottom2);
        Check(bottom2 > 100 && top2 == 0, "south pole toward us: the south cap, as before 1.19", det);
    }
    // 5. The pole's position angle.
    {
        Disc d;
        MarsView v; v.cmDeg = 0.0f; v.latDeg = 20.0f; v.polePADeg = 90.0f;
        Draw(v, d);
        const int left = CapPixels(d, 0, Disc::N, 0, 40), right = CapPixels(d, 0, Disc::N, 81, Disc::N);
        std::snprintf(det, sizeof det, "left %d, right %d", left, right);
        Check(left > 100 && right == 0, "pole at PA 90: the north cap on the east (left)", det);
    }
    std::printf("\n%s (%d failed)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
