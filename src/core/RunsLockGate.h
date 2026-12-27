#pragma once
// ============================================================
//  RunsLockGate -- when RUNS counts the lock as lost (2026-12-27)
//
//  The night of 2026-12-26/27, Jupiter, run 13 of a RUNS session at
//  480x360 under PLANET LOCK:
//    04:16:34  the mount gave no reply to a tracking check, guiding gave
//              up ("corrections were making it worse") and went back to
//              SEARCHING; Jupiter drifted 289 px.
//    04:16-18  run 13 went on recording through the search, about half
//              its frames empty.
//    04:18:25  the search opened the full sensor, 3840x2160.
//    04:18:33  RUNS started run 14 on that frame (its own checklist said
//              "PLANET LOCK is still searching"): 364 MB/s against the
//              disk's 167. The 19 GB write cache reached 95% at 04:20:06
//              and the safety stop ended it; 32.3 GB, mostly sky.
//    04:23:59  locked again.
//
//  The owner, the morning after: "When the app losing tracking and it
//  needs to chase and recenter.. recording immediately stops while this is
//  happening." So RUNS asks this gate every tick. Lost means: no run may
//  record. A run that is recording is closed at once (AutorunRunner cuts
//  it short), and the next one waits until the gate says Held again.
//
//  Lost when any of:
//    - LOCATE or CHASE is moving the mount, or the frame is still open
//      for a search (LOCATE's full frame, or the search's widen): a run
//      must never be recorded on a frame opened to find the planet.
//    - PLANET LOCK is calibrating or centring, or is in its automatic
//      search: the mount is moving to put the planet back.
//    - A lock was held this session and PLANET LOCK has since gone back
//      to SEARCHING or to off: guiding gave up, or the target was lost.
//    - LOCKED, but the lock has not seen the planet for In::confirmSec:
//      the lock is coasting on its rates (8 s for a planet) with nothing
//      to steer by. A blink of seeing shorter than that is not a loss.
//
//  Not lost when PLANET LOCK was never locked this session and is off or
//  in its plain search (the search a GoTo leaves running): that is a
//  session on the hand control's tracking, as before, and RUNS goes on.
//
//  Pure, so every case is reached from tests/runs_lock_gate.cpp.
// ============================================================

namespace raduk::core {

struct RunsLockGate {
    enum class Lock { Off, PlainSearch, Acquiring, Locked };
    struct In {
        Lock lock          = Lock::Off;
        bool targetInLock  = true;    // LOCKED and the lock's last centroid was valid
        bool locating      = false;   // LOCATE or CHASE is running
        bool searchFrame   = false;   // the frame is still open for a search
        // How long LOCKED may go without seeing the planet before it is a
        // loss. 3 s for a planet (rig.ini RunsLockLostSec); the app gives
        // the Moon 10 s at least, whose surface lock can miss frames under
        // a 4K recording's load without going anywhere.
        double confirmSec  = 3.0;
    };
    enum class State { NoLock, Held, Lost };

    void Reset() { m_hadLock = false; m_unseenSince = -1.0; m_why = ""; m_state = State::NoLock; }

    State Update(double now, const In& in) {
        m_state = Decide(now, in);
        if (m_state != State::Lost) m_why = "";
        return m_state;
    }

    State Now() const       { return m_state; }
    bool  Lost() const      { return m_state == State::Lost; }
    bool  HadLock() const   { return m_hadLock; }
    // Why it is lost, for the log; empty when it is not.
    const char* Why() const { return m_why; }

private:
    State Decide(double now, const In& in) {
        if (in.locating) {
            m_unseenSince = -1.0;
            return LostBecause("LOCATE is chasing the planet");
        }
        if (in.searchFrame) {
            m_unseenSince = -1.0;
            return LostBecause("the frame is open to search for the planet");
        }
        switch (in.lock) {
        case Lock::Locked:
            m_hadLock = true;
            if (in.targetInLock) { m_unseenSince = -1.0; return State::Held; }
            if (m_unseenSince < 0.0) m_unseenSince = now;
            if (now - m_unseenSince >= in.confirmSec)
                return LostBecause("the lock lost sight of the planet");
            return State::Held;
        case Lock::Acquiring:
            m_unseenSince = -1.0;
            return LostBecause("PLANET LOCK is centring the planet again");
        case Lock::PlainSearch:
            m_unseenSince = -1.0;
            return m_hadLock ? LostBecause("PLANET LOCK lost the planet and is searching") : State::NoLock;
        case Lock::Off:
        default:
            m_unseenSince = -1.0;
            return m_hadLock ? LostBecause("PLANET LOCK let go of the planet") : State::NoLock;
        }
    }
    State LostBecause(const char* why) { m_why = why; return State::Lost; }

    bool        m_hadLock     = false;
    double      m_unseenSince = -1.0;
    const char* m_why         = "";
    State       m_state       = State::NoLock;
};

} // namespace raduk::core
