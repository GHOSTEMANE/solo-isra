#pragma once

#include <stdint.h>

// "Phone pos": the phone app's position (isra protocol, 0xE1/0x01; see
// docs/isra-protocol.md), held in RAM apart from node_lat/lon and from the
// receiver's own fix. It is never saved and never goes in an advert. Times
// are passed in (millis()), so the windows can be tested off the device.
struct PhoneFix {
  double   lat = 0, lon = 0;   // degrees
  double   alt = 0;            // metres above mean sea level, when alt_valid
  bool     alt_valid = false;
  uint32_t fix_ms = 0;         // when the phone took the fix: receipt - its age
  bool     seen = false;
  bool     unlinked = false;   // the phone went off Bluetooth since it came in

  // Valid as long as a receiver fix: two GPS intervals plus two minutes. Once
  // the phone has gone, one interval plus a minute from the fix time.
  static uint32_t linkedWindowMs(uint32_t interval_s) { return 2UL * interval_s * 1000UL + 120000UL; }
  static uint32_t unlinkedWindowMs(uint32_t interval_s) { return interval_s * 1000UL + 60000UL; }

  // Never 0,0. The fix time is back-dated by the age the phone reports.
  bool set(double la, double lo, double al, bool al_valid, uint32_t age_s, uint32_t now_ms) {
    if (la == 0.0 && lo == 0.0) return false;
    lat = la; lon = lo; alt = al_valid ? al : 0; alt_valid = al_valid;
    fix_ms = now_ms - age_s * 1000UL;
    seen = true; unlinked = false;
    return true;
  }
  uint32_t windowMs(uint32_t interval_s) const {
    return unlinked ? unlinkedWindowMs(interval_s) : linkedWindowMs(interval_s);
  }
  // Unsigned subtraction: right across a millis() wrap.
  uint32_t ageMs(uint32_t now_ms) const { return now_ms - fix_ms; }
  bool fresh(uint32_t now_ms, uint32_t interval_s) const {
    return seen && ageMs(now_ms) < windowMs(interval_s);
  }
  // Taken by a receiver fix at gps_ms or not.
  bool newerThan(uint32_t gps_ms) const { return (int32_t)(fix_ms - gps_ms) > 0; }
  // Both true when something changed, so the caller wakes the GPS for a fix.
  bool clear() {
    if (!seen) return false;
    seen = false; unlinked = false;
    return true;
  }
  bool dropLink() {   // once: called on every loop while the phone is away
    if (!seen || unlinked) return false;
    unlinked = true;
    return true;
  }
};
