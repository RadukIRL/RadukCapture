#pragma once
// ============================================================
// DewTelemetry.h -- what the Smart DewHeater 2x reports about its own
// supply and modes, for telemetry.db and the log (backlog 0.14,
// 2026-12-29).
//
// The owner, 2026-12-27: "When I turned down the settings it turned up
// the amps." The DEW tab already showed the supply, but nothing kept it:
// the night's over-current warnings could only be read back from log
// lines about something else. Now each minute's telemetry has the
// controller's volts, amps, over-current flag, its raw voltage status and
// each heater's reported mode and AUTO level (env_sample rows, source
// "dew_controller"; no schema change), and a change of the over-current
// flag or of a heater's mode is logged at once and written at once, so a
// trip that lasts seconds is not lost between two minute rows.
//
// Quantities (one value a row):
//   dew_controller_volts           V     the input, as the controller reads it
//   dew_controller_amps            A
//   dew_controller_overcurrent     0/1   the controller's own flag
//   dew_controller_voltage_status  code  raw; meaning not published
//   dew_heater_N_mode              code  0 MANUAL (OFF is MANUAL at 0 %), 1 AUTO, 2 SHORTED
//   dew_heater_N_auto_level        level 1..10, only while that heater is in AUTO
// The per-heater watts and percent rows stay where they were (main.cpp).
//
// Not yet checked on the owner's own unit (clear-night items 173 and
// 205): the field layout of GET_INPUT_POWER and the mode byte come from
// community work on another 2x (DewHeaterAux.h).
//
// Pure: no Windows, no threads.
// ============================================================

#include "DewHeaterAux.h"

#include <cstdio>
#include <string>
#include <vector>

namespace raduk::core::dew {

struct Sample {
    std::string quantity;
    double value = 0;
    std::string unit;
};

inline int ModeCode(Mode m) { return m == Mode::Auto ? 1 : m == Mode::Shorted ? 2 : 0; }
inline const char* ModeWord(const Heater& h) {
    return h.mode == Mode::Shorted ? "SHORTED" : h.mode == Mode::Auto ? "AUTO" : h.Off() ? "OFF" : "MANUAL";
}

// Everything above, for one snapshot. Nothing when the link is not up:
// a lost controller's last values are not tonight's readings.
inline std::vector<Sample> ControllerSamples(const Snapshot& s) {
    std::vector<Sample> out;
    if (!s.Connected()) return out;
    if (s.input.valid) {
        out.push_back({ "dew_controller_volts", s.input.volts, "V" });
        out.push_back({ "dew_controller_amps", s.input.amps, "A" });
        out.push_back({ "dew_controller_overcurrent", s.input.overCurrent ? 1.0 : 0.0, "0/1" });
        out.push_back({ "dew_controller_voltage_status", (double)s.input.voltageStatus, "code" });
    }
    for (int i = 0; i < kHeaters; ++i) {
        const Heater& h = s.heater[i];
        if (!h.valid) continue;
        const std::string n = std::to_string(i + 1);
        out.push_back({ "dew_heater_" + n + "_mode", (double)ModeCode(h.mode), "code" });
        if (h.mode == Mode::Auto) out.push_back({ "dew_heater_" + n + "_auto_level", (double)h.aggression, "level" });
    }
    return out;
}

// One line of what the controller says now: "supply 12.31 V 1.42 A,
// over current NO; heater 1 MANUAL 60 % 7.1 W; heater 2 AUTO 5 3.0 W".
inline std::string StateLine(const Snapshot& s) {
    std::string line;
    char b[96];
    if (s.input.valid) {
        snprintf(b, sizeof b, "supply %.2f V %.2f A, over current %s, voltage status %d",
                 s.input.volts, s.input.amps, s.input.overCurrent ? "YES" : "NO", s.input.voltageStatus);
        line = b;
    } else line = "supply not reported";
    for (int i = 0; i < kHeaters; ++i) {
        const Heater& h = s.heater[i];
        if (!h.valid) { snprintf(b, sizeof b, "; heater %d not reported", i + 1); line += b; continue; }
        if (h.mode == Mode::Auto) snprintf(b, sizeof b, "; heater %d AUTO %d %.1f W", i + 1, h.aggression, h.watts);
        else if (h.mode == Mode::Manual && !h.Off()) snprintf(b, sizeof b, "; heater %d MANUAL %d %% %.1f W", i + 1, h.Percent(), h.watts);
        else snprintf(b, sizeof b, "; heater %d %s %.1f W", i + 1, ModeWord(h), h.watts);
        line += b;
    }
    return line;
}

// Says when the over-current flag or a heater's mode (MANUAL, OFF, AUTO,
// SHORTED) has changed since the last connected snapshot it was shown.
// The first connected snapshot counts as a change, so every connect
// starts the log with the controller's state. A dropped link forgets,
// so the reconnect is logged again.
class ControllerWatch {
public:
    bool Changed(const Snapshot& s) {
        if (!s.Connected()) { m_have = false; return false; }
        Key k;
        k.over = s.input.valid && s.input.overCurrent;
        for (int i = 0; i < kHeaters; ++i)
            k.mode[i] = !s.heater[i].valid ? -1 : s.heater[i].Off() ? 3 : ModeCode(s.heater[i].mode);
        const bool changed = !m_have || !(k == m_last);
        m_last = k; m_have = true;
        return changed;
    }
private:
    struct Key {
        bool over = false;
        int mode[kHeaters] = {};
        bool operator==(const Key& o) const {
            for (int i = 0; i < kHeaters; ++i) if (mode[i] != o.mode[i]) return false;
            return over == o.over;
        }
    };
    Key m_last;
    bool m_have = false;
};

} // namespace raduk::core::dew
