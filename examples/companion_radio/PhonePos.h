#pragma once

#include <stdint.h>

// "Phone pos" (Settings > Telemetry): the phone app's position, given to
// location requests while the GPS naps between duty-cycle fixes.
//
// A phone app (MeshCore One) sends CMD_SET_ADVERT_LATLON with the phone's
// position right before it asks for an advert, when its location source is the
// phone. The same command also carries a position typed in (a map, `set
// lat/lon`, a config import), which must never be given out as where we are.
// The only sign telling them apart is what follows: a position followed within
// WINDOW_MS by an advert on the same Bluetooth link is the phone's; otherwise
// it was typed, and is saved as before. Held here, in RAM, until that is known.
struct PhonePosHold {
  static const uint32_t WINDOW_MS = 10000;

  bool     held = false;
  int32_t  lat = 0, lon = 0;   // 1e-6 degrees, as on the wire
  uint32_t at = 0;             // millis() when it came in

  void hold(int32_t la, int32_t lo, uint32_t now) { held = true; lat = la; lon = lo; at = now; }
  // Unsigned subtraction: right across a millis() wrap.
  bool within(uint32_t now) const { return held && (uint32_t)(now - at) < WINDOW_MS; }
  bool expired(uint32_t now) const { return held && (uint32_t)(now - at) >= WINDOW_MS; }
  void clear() { held = false; }
};
