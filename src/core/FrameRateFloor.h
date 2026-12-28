#pragma once
// ============================================================
//  FrameRateFloor -- phase 234.0: the exposure below which a shorter
//  frame adds no frames per second
//
//  The owner at the scope, 2026-12-27 3:39 AM: "Auto exposure still needs
//  work. It tends to lower exposure setting and then push gain instead of
//  finding a balance and going for high FPS as a goal."
//
//  A camera delivers frames at whichever is slower: the exposure, or the
//  time it takes to read a frame out and move it over USB. While the
//  exposure is the limit, the frame rate is 1000/exposure and the light
//  collected each second is the same at any exposure: a shorter frame is
//  more frames of the same total light, each one freezing more seeing.
//  Below the read-out time it is no longer free: the frame rate stops
//  rising, and every millisecond cut is light thrown away that gain has to
//  make up. So that read-out time is where auto-exposure should stop
//  shortening the exposure and let gain do the rest.
//
//  It is measured, not assumed (phase 149: no camera model in code). On
//  the reference rig, 2 ms at 480x360 8-bit gave 276.8 fps (REPORT
//  20261220_001934, a 3.6 ms frame), and 640x480 16-bit ran Jupiter at
//  215 fps on 2026-12-11. Other frames, bit depths and USB settings differ.
//
//  How it learns, from the live frame rate and the exposure it was made at:
//    - The same frame format (size, bit depth, USB) and the same exposure
//      for kSteady looks running, so the rate is not a mix of two settings.
//    - A frame period clearly longer than the exposure: the camera is
//      read-out limited, and that period IS the floor.
//    - A period at the exposure: exposure-limited. The floor is at most
//      this exposure. A floor measured earlier that is longer is lowered.
//    - A new frame format forgets it all.
//
//  Pure: tests/frame_rate_floor.cpp.
// ============================================================

#include <cmath>
#include <cstdint>

namespace raduk::core {

struct FrameRateFloor {
    // Looks at one exposure before the rate is believed. At the
    // assistant's 2 Hz with a 1 s rate window, four looks is two seconds:
    // the window has turned over at least once since the setting changed.
    static constexpr int    kSteady        = 4;
    // A period this much longer than the exposure is read-out limited.
    // The drop ledger calls within 15% exposure-limited; the extra 0.05 ms
    // keeps very short exposures from tipping over on timer jitter.
    static constexpr double kReadoutFactor = 1.15;
    static constexpr double kReadoutPadMs  = 0.05;
    // A new period replaces the old one only past this change, so the
    // ladder's knee does not twitch with every second's count.
    static constexpr double kChangeFrac    = 0.08;

    // What one look changed.
    enum class Seen { Nothing, Measured, Lowered, Forgot };

    uint64_t format    = 0;      // the frame format the figures belong to
    bool     measured  = false;  // floorMs is a read-out period seen
    double   floorMs   = 0.0;    // the frame period the camera cannot beat
    bool     bounded   = false;  // an exposure-limited look was seen
    double   boundMs   = 0.0;    // the shortest exposure seen exposure-limited
    double   lastExpMs = -1.0;
    int      steady    = 0;

    // Size, bit depth and USB setting in one key.
    static uint64_t Key(int width, int height, int bitDepth, int usb) {
        return ((uint64_t)(uint32_t)width << 40) ^ ((uint64_t)(uint32_t)height << 20) ^
               ((uint64_t)(uint32_t)bitDepth << 12) ^ (uint64_t)(uint32_t)usb;
    }

    void Forget() {
        measured = false; floorMs = 0.0;
        bounded = false; boundMs = 0.0;
        lastExpMs = -1.0; steady = 0;
    }

    Seen Observe(uint64_t formatKey, double expMs, double fps) {
        Seen seen = Seen::Nothing;
        if (formatKey != format) {
            const bool had = measured || bounded;
            format = formatKey;
            Forget();
            if (had) seen = Seen::Forgot;
        }
        if (!(expMs > 0.0) || !(fps > 0.0)) { steady = 0; return seen; }
        if (lastExpMs < 0.0 || std::fabs(expMs - lastExpMs) > 0.005 * lastExpMs) {
            lastExpMs = expMs;
            steady = 1;
            return seen;
        }
        if (++steady < kSteady) return seen;

        const double periodMs = 1000.0 / fps;
        if (periodMs > expMs * kReadoutFactor + kReadoutPadMs) {
            if (!measured || std::fabs(periodMs - floorMs) > kChangeFrac * floorMs) {
                floorMs  = periodMs;
                measured = true;
                return Seen::Measured;
            }
            return seen;
        }
        // Exposure-limited: the camera keeps up with this exposure.
        if (!bounded || expMs < boundMs) { bounded = true; boundMs = expMs; }
        if (measured && floorMs > expMs * (1.0 + kChangeFrac)) {
            floorMs = expMs;      // it was slower before (USB, a stall): no longer
            return Seen::Lowered;
        }
        return seen;
    }

    // The exposure below which a shorter frame buys no frames, or 0 when
    // that has not been measured on this format.
    double KneeMs() const { return measured ? floorMs : 0.0; }
    // Anything at all seen on this format.
    bool Known() const { return measured || bounded; }
};

} // namespace raduk::core
