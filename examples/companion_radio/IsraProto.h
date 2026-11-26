#pragma once

#include <stdint.h>

// The isra companion protocol extensions (docs/isra-protocol.md): one private
// opcode, 0xE1, with a sub-op byte. Replies and pushes use 0xE1 too, and go
// only to a host that set the matching cap on that link, so a stock app never
// sees them. The pieces here hold no Arduino or mesh state, so they can be
// tested off the device.
namespace isra {

static const uint8_t CMD = 0xE1;   // CMD_ISRA, and the code of its replies and pushes

// sub-ops
static const uint8_t OP_HELLO        = 0x00;   // host caps <-> firmware caps
static const uint8_t OP_PHONE_POS    = 0x01;   // host -> firmware: the phone's position
static const uint8_t OP_POS_REQUEST  = 0x10;   // firmware -> host push: send PHONE_POS

static const uint8_t REVISION = 1;

// caps (HELLO, u32), the same bits both ways
static const uint32_t CAP_PHONE_POS = 1UL << 1;   // answers position requests
static const uint32_t FW_CAPS = CAP_PHONE_POS;    // what this firmware can do

// device state flags (HELLO reply [7])
static const uint8_t STATE_PHONE_LOC = 0x01;   // "Phone pos" is on
static const uint8_t STATE_GPS_ON    = 0x02;   // GPS master is on
static const uint8_t STATE_GPS_DUTY  = 0x04;   // GPS power saving (GPS pwr) is on

static const int HELLO_REPLY_LEN = 8;
static const int PHONE_POS_LEN = 19;

// The caps in effect on each link (host & firmware). Cleared when the BLE link
// drops and on CMD_APP_START from that link; CMD_DEVICE_QUERY keeps them.
struct LinkCaps {
  static const int MAX_LINKS = 4;   // MultiSerialInterface's MAX_INTERFACES
  uint32_t caps[MAX_LINKS] = {};

  static bool valid(int link) { return link >= 0 && link < MAX_LINKS; }
  uint32_t set(int link, uint32_t host) {
    if (!valid(link)) return 0;
    return caps[link] = host & FW_CAPS;
  }
  bool has(int link, uint32_t cap) const { return valid(link) && (caps[link] & cap) != 0; }
  void clear(int link) { if (valid(link)) caps[link] = 0; }
  bool any(uint32_t cap) const {
    for (int i = 0; i < MAX_LINKS; i++) if (caps[i] & cap) return true;
    return false;
  }
};

// PHONE_POS arguments (degrees x 1e6, metres, seconds): not 0,0, in range,
// accurate to 1000 m or unknown (0xFFFF), at most 600 s old.
static const uint16_t ACC_UNKNOWN = 0xFFFF;
static const uint16_t ACC_MAX_M = 1000;
static const uint16_t AGE_MAX_S = 600;
inline bool phonePosValid(int32_t lat, int32_t lon, uint16_t acc_m, uint16_t age_s) {
  if (lat == 0 && lon == 0) return false;
  if (lat > 90000000L || lat < -90000000L || lon > 180000000L || lon < -180000000L) return false;
  if (acc_m != ACC_UNKNOWN && acc_m > ACC_MAX_M) return false;
  return age_s <= AGE_MAX_S;
}

// POSITION REQUEST: wanted while there is no valid phone position or it is at
// least one GPS interval old; pushed at most once a minute (plus once right
// after a HELLO that sets the cap, which the caller marks here too).
inline bool positionWanted(bool have_fix, uint32_t age_ms, uint32_t interval_s) {
  return !have_fix || age_ms >= interval_s * 1000UL;
}

struct PosRequestGate {
  static const uint32_t MIN_GAP_MS = 60000;
  uint32_t last_ms = 0;
  bool     sent = false;

  // Unsigned subtraction: right across a millis() wrap.
  bool due(uint32_t now_ms) const { return !sent || (uint32_t)(now_ms - last_ms) >= MIN_GAP_MS; }
  void mark(uint32_t now_ms) { last_ms = now_ms; sent = true; }
};

}  // namespace isra
