#pragma once

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <helpers/UTF8Helpers.h>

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
static const uint32_t CAP_SENT_MSGS = 1UL << 0;   // reads frames 30/31/32
static const uint32_t CAP_PHONE_POS = 1UL << 1;   // answers position requests
static const uint32_t FW_CAPS = CAP_SENT_MSGS | CAP_PHONE_POS;   // what this firmware can do

// device state flags (HELLO reply [7])
static const uint8_t STATE_PHONE_LOC = 0x01;   // "Phone pos" is on
static const uint8_t STATE_GPS_ON    = 0x02;   // GPS master is on
static const uint8_t STATE_GPS_DUTY  = 0x04;   // GPS power saving (GPS pwr) is on

static const int PHONE_POS_LEN = 19;

// The caps in effect on each link (host & firmware). Cleared when the BLE link
// drops and on CMD_APP_START from that link; CMD_DEVICE_QUERY keeps them.
// Each link's app_target_ver (CMD_DEVICE_QUERY) too, for the frames a host
// without SENT_MSGS gets instead of 30/31.
struct LinkCaps {
  static const int MAX_LINKS = 4;   // MultiSerialInterface's MAX_INTERFACES
  uint32_t caps[MAX_LINKS] = {};
  uint8_t  ver[MAX_LINKS] = {};
  uint8_t  ver_known = 0;           // bit per link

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
  void setAppVer(int link, uint8_t v) {
    if (!valid(link)) return;
    ver[link] = v;
    ver_known |= (uint8_t)(1 << link);
  }
  uint8_t appVer(int link, uint8_t fallback) const {
    return valid(link) && (ver_known & (1 << link)) ? ver[link] : fallback;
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

// ── Messages sent from the device (section 3) ──────────────────────────────
// Frames 30/31 are queued for every message composed on the device, 32 for a
// delivery-state change of such a DM. A host with SENT_MSGS reads them as they
// are; any other gets 30/31 as an ordinary received message ending in a tag
// (convertSentFrame()), and no 32.

static const uint8_t RESP_CONTACT_MSG_SENT = 30;
static const uint8_t RESP_CHANNEL_MSG_SENT = 31;
static const uint8_t RESP_SENT_MSG_STATUS  = 32;

// frame 30 [1], frame 32 [11]
static const uint8_t SENT_PENDING   = 0;   // sent, awaiting the ACK
static const uint8_t SENT_DELIVERED = 1;
static const uint8_t SENT_RETRYING  = 2;
static const uint8_t SENT_FAILED    = 3;

// The received-message frames (MyMesh.cpp's RESP_CODE_*_MSG_RECV[_V3]).
static const uint8_t RECV_CONTACT    = 7;
static const uint8_t RECV_CHANNEL    = 8;
static const uint8_t RECV_CONTACT_V3 = 16;
static const uint8_t RECV_CHANNEL_V3 = 17;

static const int CONTACT_SENT_HDR = 16;   // frame 30: text from [16]
static const int CHANNEL_SENT_HDR = 11;   // frame 31: text from [11]
static const int SENT_STATUS_LEN  = 17;

// What a host without SENT_MSGS sees at the end of such a message.
#define ISRA_SENT_TAG " \xC2\xB7 enviada pelo Wio"   // " · enviada pelo Wio"

inline bool isSentFrame(uint8_t code) {
  return code == RESP_CONTACT_MSG_SENT || code == RESP_CHANNEL_MSG_SENT || code == RESP_SENT_MSG_STATUS;
}

// text (NUL-terminated) into f[i..max), cut at a whole UTF-8 character when
// it doesn't fit, plus tag_len bytes kept free for a tag; the new end.
inline int putText(uint8_t* f, int i, int max, const char* text, int tag_len = 0) {
  int tlen = (int)strlen(text);
  if (i + tlen + tag_len > max) tlen = (int)mesh::validUtf8PrefixLength(text, max - i - tag_len);
  memcpy(&f[i], text, tlen);
  return i + tlen;
}

// [0] 30, [1] status, [2] attempt, [3] 0, [4..9] recipient prefix,
// [10] path_len (0xFF), [11] txt_type, [12..15] timestamp, [16..] text
inline int buildContactSent(uint8_t* f, int max, const uint8_t* prefix6, uint8_t txt_type, uint32_t ts,
                            const char* text) {
  int i = 0;
  f[i++] = RESP_CONTACT_MSG_SENT;
  f[i++] = SENT_PENDING;
  f[i++] = 0;   // attempt
  f[i++] = 0;
  memcpy(&f[i], prefix6, 6); i += 6;
  f[i++] = 0xFF;
  f[i++] = txt_type;
  memcpy(&f[i], &ts, 4); i += 4;
  return putText(f, i, max, text);
}

// [0] 31, [1..3] 0, [4] channel, [5] path_len (0xFF), [6] txt_type,
// [7..10] timestamp, [11..] text: the body only, without "name: "
inline int buildChannelSent(uint8_t* f, int max, uint8_t channel_idx, uint8_t txt_type, uint32_t ts,
                            const char* text) {
  int i = 0;
  f[i++] = RESP_CHANNEL_MSG_SENT;
  f[i++] = 0; f[i++] = 0; f[i++] = 0;
  f[i++] = channel_idx;
  f[i++] = 0xFF;
  f[i++] = txt_type;
  memcpy(&f[i], &ts, 4); i += 4;
  return putText(f, i, max, text);
}

// [0] 32, [1..6] recipient prefix, [7..10] timestamp, [11] status,
// [12] attempt, [13..16] round trip ms (delivered), else 0
inline int buildSentStatus(uint8_t* f, const uint8_t* prefix6, uint32_t ts, uint8_t status, uint8_t attempt,
                           uint32_t rtt_ms) {
  int i = 0;
  f[i++] = RESP_SENT_MSG_STATUS;
  memcpy(&f[i], prefix6, 6); i += 6;
  memcpy(&f[i], &ts, 4); i += 4;
  f[i++] = status;
  f[i++] = attempt;
  memcpy(&f[i], &rtt_ms, 4); i += 4;
  return i;
}

// A status change for a frame 30 still in the queue is written into it
// ([1] status, [2] attempt) instead of queuing a 32. The DM is found by the
// first prefix_len bytes of the recipient's key and its timestamp. True when
// this frame is that one.
inline bool patchSentFrame(uint8_t* f, int len, const uint8_t* prefix, int prefix_len, uint32_t ts,
                           uint8_t status, uint8_t attempt) {
  if (len < CONTACT_SENT_HDR || f[0] != RESP_CONTACT_MSG_SENT) return false;
  if (memcmp(&f[4], prefix, prefix_len) != 0 || memcmp(&f[12], &ts, 4) != 0) return false;
  f[1] = status;
  f[2] = attempt;
  return true;
}

// A frame 30/31 as an ordinary received message, for a host without SENT_MSGS:
// 16/17 when its app_target_ver is 3 or more, else 7/8; the text ends in the
// tag, and a channel post reads "name: text" as it does on air. A 32 (or
// anything else) gives 0: not for this host.
inline int convertSentFrame(const uint8_t* in, int len, uint8_t* out, int max, uint8_t app_ver,
                            const char* node_name) {
  static const char TAG[] = ISRA_SENT_TAG;
  const int tag_len = (int)sizeof(TAG) - 1;
  char text[256];
  int i = 0;
  if (in[0] == RESP_CONTACT_MSG_SENT && len >= CONTACT_SENT_HDR) {
    int n = len - CONTACT_SENT_HDR;
    if (n > (int)sizeof(text) - 1) n = sizeof(text) - 1;
    memcpy(text, &in[CONTACT_SENT_HDR], n);
    text[n] = 0;
    if (app_ver >= 3) { out[i++] = RECV_CONTACT_V3; out[i++] = 0; out[i++] = 0; out[i++] = 0; }
    else out[i++] = RECV_CONTACT;
    memcpy(&out[i], &in[4], 6); i += 6;   // filed under the recipient's chat
    out[i++] = in[10];                    // path_len
    out[i++] = in[11];                    // txt_type
    memcpy(&out[i], &in[12], 4); i += 4;  // timestamp
  } else if (in[0] == RESP_CHANNEL_MSG_SENT && len >= CHANNEL_SENT_HDR) {
    int n = len - CHANNEL_SENT_HDR;
    int at = snprintf(text, sizeof(text), "%s: ", node_name ? node_name : "");
    if (at < 0) at = 0;
    if (at > (int)sizeof(text) - 1) at = sizeof(text) - 1;
    if (n > (int)sizeof(text) - 1 - at) n = sizeof(text) - 1 - at;
    memcpy(&text[at], &in[CHANNEL_SENT_HDR], n);
    text[at + n] = 0;
    if (app_ver >= 3) { out[i++] = RECV_CHANNEL_V3; out[i++] = 0; out[i++] = 0; out[i++] = 0; }
    else out[i++] = RECV_CHANNEL;
    out[i++] = in[4];                     // channel
    out[i++] = in[5];                     // path_len
    out[i++] = in[6];                     // txt_type
    memcpy(&out[i], &in[7], 4); i += 4;   // timestamp
  } else {
    return 0;
  }
  i = putText(out, i, max, text, tag_len);
  memcpy(&out[i], TAG, tag_len);
  return i + tag_len;
}

// The DMs composed on the device that still wait for their ACK: where frame
// 32 and the live ACK push find them. The key is the recipient's prefix and
// the timestamp (a resend keeps it, while its ACK code changes).
struct SentDmTable {
  static const int SIZE = 8;
  struct Entry {
    uint8_t  prefix[6];
    uint32_t ts;
    uint32_t sent_ms;   // the latest attempt, for the round trip
    bool     used;
  };
  Entry e[SIZE] = {};
  int   next = 0;

  void add(const uint8_t* prefix6, uint32_t ts, uint32_t now_ms) {   // the oldest goes when full
    Entry& x = e[next];
    memcpy(x.prefix, prefix6, 6);
    x.ts = ts; x.sent_ms = now_ms; x.used = true;
    next = (next + 1) % SIZE;
  }
  Entry* find(const uint8_t* prefix, int prefix_len, uint32_t ts) {
    for (int i = 0; i < SIZE; i++) {
      if (e[i].used && e[i].ts == ts && memcmp(e[i].prefix, prefix, prefix_len) == 0) return &e[i];
    }
    return nullptr;
  }
};

}  // namespace isra
