#pragma once
// Local (board-only) zone settings and the cached copy of the panel's
// configuration. Nothing here is ever written to the panel.
//
// Each zone has:
//   - a custom name (empty = use the label programmed in the panel)
//   - a mode: Auto (follow the panel, see zoneAutoShown()),
//             Enabled (always shown) or Disabled (always hidden)

#include <Arduino.h>

#include "paradox.h"

enum class ZoneMode : uint8_t { Auto = 0, Enabled = 1, Disabled = 2 };
const char* zoneModeName(ZoneMode m);

// How the zone is presented to Home Assistant / Homebridge / Homey.
enum class ZoneSensor : uint8_t { Contact = 0, Motion = 1 };
const char* zoneSensorName(ZoneSensor s);  // "contact" / "motion"

constexpr size_t kCustomLabelLen = 32;

// Loads local settings + cached panel config, applies the cache to the panel,
// and hooks the panel so a fresh configuration read updates the cache.
void zonesBegin(paradox::Panel& panel);

const char* zoneName(int zone);           // 0-based; custom name or panel label
const char* zoneCustomLabel(int zone);
ZoneMode zoneMode(int zone);
ZoneSensor zoneSensor(int zone);
// What Auto does. Hidden until the panel was read. Then: shown if the panel has the zone enabled;
// if this panel model's zone definitions can't be read, shown if the zone has a name of its own.
bool zoneAutoShown(int zone);
bool zonesRetrieved();                    // names or definitions were read (now or cached)
bool zoneEnabled(int zone);               // effective: mode + panel definition

// PGM outputs: name and mode on the bridge, like zones. Auto: hidden until the panel was read,
// then the outputs on the panel's own board are shown, and any other (wireless module) that has
// a name of its own or has reported a signal.
const char* pgmName(int pgm);             // 0-based; custom name or panel label
const char* pgmCustomLabel(int pgm);
ZoneMode pgmMode(int pgm);
bool pgmAutoShown(int pgm);
bool pgmEnabled(int pgm);
bool pgmSet(int pgm, const String& customLabel, ZoneMode mode);  // saves to flash

bool zoneSet(int zone, const String& customLabel, ZoneMode mode, ZoneSensor sensor);  // saves to flash
// Bumped whenever a zone's name / mode / sensor type changes (MQTT discovery refresh).
uint32_t zonesRevision();
void zonesResetLocal();                   // clear all custom names and modes, also of the PGM outputs

// A partition is in use if any enabled zone is assigned to it (area 1 always is).
bool partitionInUse(int partition);

bool panelConfigCached();                 // a snapshot from the panel is stored
void panelConfigForget();                 // erase the cached snapshot
