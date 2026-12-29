#pragma once
// ============================================================
// MapLayers.h -- phase 237.0: which moving layers the sky maps draw
//
// The owner, 2026-12-28: "We need the ability to turn off items in the map
// either on the display or on the shift+M popup. these should be little
// check boxes that allow you to turn off the Rocket, NEO, Satellite and
// Flight data. We can take advantage of the same space that already
// displays these additonal features. Also provide for the ability to turn
// these off in Preferences".
//
// Four switches, all on by default:
//
//   Rockets     spent rocket stages in orbit, a launch on the horizon and
//               the wall map's next-launch card
//   NEOs        the near-Earth objects (orange diamonds)
//   Satellites  everything in satellites.tle that is not a rocket body
//   Flights     the aircraft and their contrails
//
// One set for both maps: a box ticked in either map's legend, or in PREFS,
// changes all three places and is saved in rig.ini [Rig] (MapRockets,
// MapNeos, MapSatellites, MapFlights; 1 or 0). A layer that is off is
// neither drawn, clickable nor hoverable, but its feed keeps running and
// the legend keeps counting it, so turning it back on is instant and the
// preview's aircraft warning near the scope (phase 204) never depends on
// the map.
//
// Pure: no Windows. tests/sky_scene.cpp (section 10) gates it.
// ============================================================

#include <cctype>
#include <string>

namespace raduk::sky {

enum class MapLayer { Rockets = 0, Neos = 1, Satellites = 2, Flights = 3 };
constexpr int kMapLayerCount = 4;
constexpr MapLayer kMapLayers[kMapLayerCount] = {
    MapLayer::Rockets, MapLayer::Neos, MapLayer::Satellites, MapLayer::Flights };

struct MapLayers {
    bool rockets = true, neos = true, sats = true, flights = true;

    bool Shown(MapLayer l) const {
        switch (l) {
        case MapLayer::Rockets:    return rockets;
        case MapLayer::Neos:       return neos;
        case MapLayer::Satellites: return sats;
        case MapLayer::Flights:    return flights;
        }
        return true;
    }
    void Set(MapLayer l, bool on) {
        switch (l) {
        case MapLayer::Rockets:    rockets = on; break;
        case MapLayer::Neos:       neos = on;    break;
        case MapLayer::Satellites: sats = on;    break;
        case MapLayer::Flights:    flights = on; break;
        }
    }
    void Toggle(MapLayer l) { Set(l, !Shown(l)); }
    // A satellite record is drawn when its own layer is on: a rocket body
    // belongs to Rockets, everything else in the TLE file to Satellites.
    bool SatShown(bool rocketBody) const { return rocketBody ? rockets : sats; }
    bool AllOn() const { return rockets && neos && sats && flights; }
    bool operator==(const MapLayers& o) const {
        return rockets == o.rockets && neos == o.neos && sats == o.sats && flights == o.flights;
    }
    bool operator!=(const MapLayers& o) const { return !(*this == o); }
};

// The key under rig.ini [Rig].
inline const char* MapLayerIniKey(MapLayer l) {
    switch (l) {
    case MapLayer::Rockets:    return "MapRockets";
    case MapLayer::Neos:       return "MapNeos";
    case MapLayer::Satellites: return "MapSatellites";
    case MapLayer::Flights:    return "MapFlights";
    }
    return "?";
}
// The word on the PREFS button and in the log.
inline const char* MapLayerName(MapLayer l) {
    switch (l) {
    case MapLayer::Rockets:    return "Rockets";
    case MapLayer::Neos:       return "NEOs";
    case MapLayer::Satellites: return "Satellites";
    case MapLayer::Flights:    return "Flights";
    }
    return "?";
}

// A hand-edited value: 0, off, no or false turns a layer off; 1, on, yes or
// true turns it on; anything else (blank, a typo) leaves it on, so a broken
// line can never hide a layer without the owner knowing why.
inline bool ParseMapLayerFlag(const std::string& v) {
    std::string s;
    for (char c : v) if (!std::isspace((unsigned char)c)) s += (char)std::tolower((unsigned char)c);
    return !(s == "0" || s == "off" || s == "no" || s == "false");
}

// From rig.ini: read(key) gives the value under [Rig], empty when absent.
template <class ReadFn>
inline MapLayers LoadMapLayers(ReadFn read) {
    MapLayers m;
    for (MapLayer l : kMapLayers) m.Set(l, ParseMapLayerFlag(read(MapLayerIniKey(l))));
    return m;
}

// "Rockets on, NEOs off, Satellites on, Flights on", for the log.
inline std::string MapLayersText(const MapLayers& m) {
    std::string s;
    for (MapLayer l : kMapLayers) {
        if (!s.empty()) s += ", ";
        s += MapLayerName(l);
        s += m.Shown(l) ? " on" : " off";
    }
    return s;
}

} // namespace raduk::sky
