// ============================================================
//  2026-12-27: when RUNS counts the lock as lost (core/RunsLockGate.h).
//
//    1. A session on the hand control's tracking (PLANET LOCK never
//       locked, off or in the search a GoTo leaves) is never held.
//    2. Once locked, SEARCHING again or off is a loss: guiding gave up.
//    3. Calibrating, centring or the automatic search is always a loss.
//    4. LOCATE, CHASE, or a frame still open for a search is a loss.
//    5. LOCKED without the planet: a blink is not a loss; confirmSec is.
//    6. Reset forgets the lock that was held.
// ============================================================

#include "core/RunsLockGate.h"

#include <cstdio>
#include <string>

using namespace raduk::core;
using G = RunsLockGate;

static int g_fail = 0;
static void Check(bool ok, const char* what) {
    if (ok) printf("  ok    %s\n", what);
    else  { printf("  FAIL  %s\n", what); ++g_fail; }
}

static G::In At(G::Lock l, bool seen = true) { G::In in; in.lock = l; in.targetInLock = seen; return in; }

int main() {
    printf("runs lock gate (2026-12-27)\n");
    {
        G g;
        Check(g.Update(0.0, At(G::Lock::Off)) == G::State::NoLock, "no lock at all: not held, runs go on");
        Check(g.Update(1.0, At(G::Lock::PlainSearch, false)) == G::State::NoLock,
              "the search a GoTo leaves running, never locked: not held");
        Check(!g.HadLock(), "and no lock is remembered");
    }
    {
        G g;
        Check(g.Update(0.0, At(G::Lock::Locked)) == G::State::Held, "locked and seeing it: held");
        Check(g.Update(1.0, At(G::Lock::PlainSearch, false)) == G::State::Lost,
              "guiding gave up and went back to SEARCHING: lost");
        Check(std::string(g.Why()).find("searching") != std::string::npos, "and says why");
        Check(g.Update(2.0, At(G::Lock::Off)) == G::State::Lost, "PLANET LOCK off after a lock: lost");
        Check(g.Update(3.0, At(G::Lock::Acquiring)) == G::State::Lost, "relocking: still lost");
        Check(g.Update(4.0, At(G::Lock::Locked)) == G::State::Held, "LOCKED again: held");
        Check(std::string(g.Why()).empty(), "and no reason left over");
    }
    {
        G g;
        Check(g.Update(0.0, At(G::Lock::Acquiring)) == G::State::Lost,
              "calibrating or centring, even before any lock: lost (the mount is moving)");
    }
    {
        G g;
        G::In in = At(G::Lock::Off); in.locating = true;
        Check(g.Update(0.0, in) == G::State::Lost, "LOCATE or CHASE running: lost");
        in = At(G::Lock::PlainSearch, false); in.searchFrame = true;
        Check(g.Update(1.0, in) == G::State::Lost,
              "the frame open for a search (04:18:25, 3840x2160), never locked: lost");
        in = At(G::Lock::Locked); in.searchFrame = true;
        Check(g.Update(2.0, in) == G::State::Lost, "LOCKED but the search's frame not back yet: still lost");
        in.searchFrame = false;
        Check(g.Update(2.5, in) == G::State::Held, "frame back: held");
    }
    {
        G g;
        g.Update(0.0, At(G::Lock::Locked));
        Check(g.Update(1.0, At(G::Lock::Locked, false)) == G::State::Held, "one frame without the planet: held");
        Check(g.Update(3.5, At(G::Lock::Locked, false)) == G::State::Held, "2.5 s: still held (3 s default)");
        Check(g.Update(4.0, At(G::Lock::Locked, false)) == G::State::Lost, "3 s coasting on the rates: lost");
        Check(g.Update(4.5, At(G::Lock::Locked, true)) == G::State::Held, "seen again: held");
        Check(g.Update(5.0, At(G::Lock::Locked, false)) == G::State::Held, "and the clock starts over");
        G::In moon = At(G::Lock::Locked, false); moon.confirmSec = 10.0;
        Check(g.Update(9.0, moon) == G::State::Held, "the Moon's longer limit holds through 4 s");
        Check(g.Update(15.5, moon) == G::State::Lost, "and is lost past 10 s");
    }
    {
        G g;
        g.Update(0.0, At(G::Lock::Locked));
        g.Reset();
        Check(!g.HadLock() && g.Update(1.0, At(G::Lock::Off)) == G::State::NoLock,
              "Reset (a new sequence) forgets the earlier lock");
    }
    printf(g_fail ? "\n%d FAILED\n" : "\nall passed\n", g_fail);
    return g_fail ? 1 : 0;
}
