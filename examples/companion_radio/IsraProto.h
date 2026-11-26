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
static const uint8_t OP_STATE        = 0x11;   // firmware -> host push: state flags, advert policy
static const uint8_t OP_SENT_DM      = 0x20;   // queued: a DM composed on the device
static const uint8_t OP_SENT_CHANNEL = 0x21;   // queued: a channel post composed on the device
static const uint8_t OP_SENT_STATUS  = 0x22;   // queued: the delivery state of such a DM

static const uint8_t REVISION = 2;

// caps (HELLO, u32), the same bits both ways
static const uint32_t CAP_SENT_MSGS = 1UL << 0;   // reads SENT_DM/SENT_CHANNEL/SENT_STATUS
static const uint32_t CAP_PHONE_POS = 1UL << 1;   // answers position requests
static const uint32_t FW_CAPS = CAP_SENT_MSGS | CAP_PHONE_POS;   // what this firmware can do

// device state flags (HELLO reply [7])
static const uint8_t STATE_PHONE_LOC = 0x01;   // "Phone pos" is on
static const uint8_t STATE_GPS_ON    = 0x02;   // GPS master is on
static const uint8_t STATE_GPS_DUTY  = 0x04;   // GPS power saving (GPS pwr) is on

static const int PHONE_POS_LEN = 19;
static const int HELLO_REPLY_LEN = 9;
static const int STATE_LEN = 4;

// HELLO reply: [0] 0xE1, [1] 0x00, [2..5] firmware caps, [6] revision,
// [7] device state flags, [8] advert location policy
inline int buildHelloReply(uint8_t* f, uint8_t state, uint8_t policy) {
  int i = 0;
  f[i++] = CMD;
  f[i++] = OP_HELLO;
  const uint32_t fw = FW_CAPS;
  memcpy(&f[i], &fw, 4);
  i += 4;
  f[i++] = REVISION;
  f[i++] = state;
  f[i++] = policy;
  return i;
}

// The caps in effect on each link (host & firmware). Cleared when the BLE link
// drops and on CMD_APP_START from that link; CMD_DEVICE_QUERY keeps them.
// Each link's app_target_ver (CMD_DEVICE_QUERY) too, for the frames a host
// without SENT_MSGS gets instead of SENT_DM/SENT_CHANNEL.
struct LinkCaps {
  static const int MAX_LINKS = 4;   // MultiSerialInterface's MAX_INTERFACES
  uint32_t caps[MAX_LINKS] = {};
  uint8_t  ver[MAX_LINKS] = {};
  uint8_t  ver_known = 0;           // bit per link
  uint32_t conn_seen[MAX_LINKS] = {};   // each link's connect count at the last look

  static bool valid(int link) { return link >= 0 && link < MAX_LINKS; }
  uint32_t set(int link, uint32_t host) {
    if (!valid(link)) return 0;
    return caps[link] = host & FW_CAPS;
  }
  bool has(int link, uint32_t cap) const { return valid(link) && (caps[link] & cap) != 0; }
  void clear(int link) { if (valid(link)) caps[link] = 0; }
  // The caps go with the connection: cleared when a link that reports drops
  // (Bluetooth) has no host, or when its connect count moved since the last
  // look (a drop and a reconnect in between, which the first check misses).
  void track(int link, bool reports_drops, bool connected, uint32_t conn_count) {
    if (!valid(link)) return;
    if ((reports_drops && !connected) || conn_count != conn_seen[link]) caps[link] = 0;
    conn_seen[link] = conn_count;
  }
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

// STATE push: to each link with caps, when the state flags or the advert
// policy differ from what that link was last told (HELLO reply or STATE), once
// a second at most per link.
struct StatePush {
  static const uint32_t MIN_GAP_MS = 1000;
  uint8_t  flags[LinkCaps::MAX_LINKS] = {};
  uint8_t  policy[LinkCaps::MAX_LINKS] = {};
  uint32_t last_ms[LinkCaps::MAX_LINKS] = {};

  void told(int link, uint8_t f, uint8_t p, uint32_t now_ms) {
    if (!LinkCaps::valid(link)) return;
    flags[link] = f; policy[link] = p; last_ms[link] = now_ms;
  }
  // Unsigned subtraction: right across a millis() wrap.
  bool due(int link, uint8_t f, uint8_t p, uint32_t now_ms) const {
    return LinkCaps::valid(link) && (f != flags[link] || p != policy[link]) &&
           (uint32_t)(now_ms - last_ms[link]) >= MIN_GAP_MS;
  }
};

// A device-sent DM's timestamp: unique and odd (a host with SENT_MSGS stamps
// its own even, so the two never share an ACK code). Moved up by taking the
// clock's next unique value, so its unique counter stays past the one used.
template <class C>
inline uint32_t deviceDmTime(C& clock) {
  uint32_t t = clock.getCurrentTimeUnique();
  while ((t & 1) == 0) t = clock.getCurrentTimeUnique();
  return t;
}

// ── Messages sent from the device (section 3) ──────────────────────────────
// SENT_DM/SENT_CHANNEL are queued for every message composed on the device,
// SENT_STATUS for a delivery-state change of such a DM. A host with SENT_MSGS
// reads them as they are; any other gets SENT_DM/SENT_CHANNEL as an ordinary
// received message ending in a tag (convertSentFrame()), and no SENT_STATUS.

// SENT_DM [2], SENT_STATUS [12]
static const uint8_t SENT_PENDING   = 0;   // sent, awaiting the ACK
static const uint8_t SENT_DELIVERED = 1;
static const uint8_t SENT_RETRYING  = 2;
static const uint8_t SENT_FAILED    = 3;

// The received-message frames (MyMesh.cpp's RESP_CODE_*_MSG_RECV[_V3]).
static const uint8_t RECV_CONTACT    = 7;
static const uint8_t RECV_CHANNEL    = 8;
static const uint8_t RECV_CONTACT_V3 = 16;
static const uint8_t RECV_CHANNEL_V3 = 17;

static const int CONTACT_SENT_HDR = 17;   // SENT_DM: text from [17]
static const int CHANNEL_SENT_HDR = 12;   // SENT_CHANNEL: text from [12]
static const int SENT_STATUS_LEN  = 18;

// What a host without SENT_MSGS sees at the end of such a message.
#define ISRA_SENT_TAG " \xC2\xB7 enviada pelo Wio"   // " · enviada pelo Wio"

inline bool isSentOp(const uint8_t* f, int len, uint8_t op) {
  return len >= 2 && f[0] == CMD && f[1] == op;
}
inline bool isSentFrame(const uint8_t* f, int len) {
  return isSentOp(f, len, OP_SENT_DM) || isSentOp(f, len, OP_SENT_CHANNEL) || isSentOp(f, len, OP_SENT_STATUS);
}

// text (NUL-terminated) into f[i..max), cut at a whole UTF-8 character when
// it doesn't fit, plus tag_len bytes kept free for a tag; the new end.
inline int putText(uint8_t* f, int i, int max, const char* text, int tag_len = 0) {
  int tlen = (int)strlen(text);
  if (i + tlen + tag_len > max) tlen = (int)mesh::validUtf8PrefixLength(text, max - i - tag_len);
  memcpy(&f[i], text, tlen);
  return i + tlen;
}

// [0] 0xE1, [1] 0x20, [2] status, [3] attempt, [4] 0, [5..10] recipient
// prefix, [11] path_len (0xFF), [12] txt_type, [13..16] timestamp, [17..] text
inline int buildContactSent(uint8_t* f, int max, const uint8_t* prefix6, uint8_t txt_type, uint32_t ts,
                            const char* text) {
  int i = 0;
  f[i++] = CMD;
  f[i++] = OP_SENT_DM;
  f[i++] = SENT_PENDING;
  f[i++] = 0;   // attempt
  f[i++] = 0;
  memcpy(&f[i], prefix6, 6); i += 6;
  f[i++] = 0xFF;
  f[i++] = txt_type;
  memcpy(&f[i], &ts, 4); i += 4;
  return putText(f, i, max, text);
}

// [0] 0xE1, [1] 0x21, [2..4] 0, [5] channel, [6] path_len (0xFF),
// [7] txt_type, [8..11] timestamp, [12..] text: the body only, without "name: "
inline int buildChannelSent(uint8_t* f, int max, uint8_t channel_idx, uint8_t txt_type, uint32_t ts,
                            const char* text) {
  int i = 0;
  f[i++] = CMD;
  f[i++] = OP_SENT_CHANNEL;
  f[i++] = 0; f[i++] = 0; f[i++] = 0;
  f[i++] = channel_idx;
  f[i++] = 0xFF;
  f[i++] = txt_type;
  memcpy(&f[i], &ts, 4); i += 4;
  return putText(f, i, max, text);
}

// [0] 0xE1, [1] 0x22, [2..7] recipient prefix, [8..11] timestamp, [12] status,
// [13] attempt, [14..17] round trip ms (delivered), else 0
inline int buildSentStatus(uint8_t* f, const uint8_t* prefix6, uint32_t ts, uint8_t status, uint8_t attempt,
                           uint32_t rtt_ms) {
  int i = 0;
  f[i++] = CMD;
  f[i++] = OP_SENT_STATUS;
  memcpy(&f[i], prefix6, 6); i += 6;
  memcpy(&f[i], &ts, 4); i += 4;
  f[i++] = status;
  f[i++] = attempt;
  memcpy(&f[i], &rtt_ms, 4); i += 4;
  return i;
}

// A status change for a SENT_DM still in the queue is written into it
// ([2] status, [3] attempt) instead of queuing a SENT_STATUS. The DM is found
// by the first prefix_len bytes of the recipient's key and its timestamp.
// True when this frame is that one.
inline bool patchSentFrame(uint8_t* f, int len, const uint8_t* prefix, int prefix_len, uint32_t ts,
                           uint8_t status, uint8_t attempt) {
  if (len < CONTACT_SENT_HDR || !isSentOp(f, len, OP_SENT_DM)) return false;
  if (memcmp(&f[5], prefix, prefix_len) != 0 || memcmp(&f[13], &ts, 4) != 0) return false;
  f[2] = status;
  f[3] = attempt;
  return true;
}

// Queue pressure: the entry that makes room for a new one when the app's
// queue is full. The oldest device-sent entry goes first (the app can live
// without a copy of what the device sent), then the oldest channel message as
// upstream does; a SENT_STATUS never pushes anything out. -1: none, the new
// one is dropped. F is the queue's frame (len, buf, isChannelMsg()).
template <class F>
inline int queueVictim(const F* q, int n, const uint8_t* incoming, int incoming_len) {
  if (isSentOp(incoming, incoming_len, OP_SENT_STATUS)) return -1;
  for (int i = 0; i < n; i++) if (isSentFrame(q[i].buf, q[i].len)) return i;
  for (int i = 0; i < n; i++) if (q[i].isChannelMsg()) return i;
  return -1;
}

// A SENT_DM/SENT_CHANNEL as an ordinary received message, for a host without SENT_MSGS:
// 16/17 when its app_target_ver is 3 or more, else 7/8; the text ends in the
// tag, and a channel post reads "name: text" as it does on air. A SENT_STATUS
// (or anything else) gives 0: not for this host.
inline int convertSentFrame(const uint8_t* in, int len, uint8_t* out, int max, uint8_t app_ver,
                            const char* node_name) {
  static const char TAG[] = ISRA_SENT_TAG;
  const int tag_len = (int)sizeof(TAG) - 1;
  char text[256];
  int i = 0;
  if (isSentOp(in, len, OP_SENT_DM) && len >= CONTACT_SENT_HDR) {
    int n = len - CONTACT_SENT_HDR;
    if (n > (int)sizeof(text) - 1) n = sizeof(text) - 1;
    memcpy(text, &in[CONTACT_SENT_HDR], n);
    text[n] = 0;
    if (app_ver >= 3) { out[i++] = RECV_CONTACT_V3; out[i++] = 0; out[i++] = 0; out[i++] = 0; }
    else out[i++] = RECV_CONTACT;
    memcpy(&out[i], &in[5], 6); i += 6;   // filed under the recipient's chat
    out[i++] = in[11];                    // path_len
    out[i++] = in[12];                    // txt_type
    memcpy(&out[i], &in[13], 4); i += 4;  // timestamp
  } else if (isSentOp(in, len, OP_SENT_CHANNEL) && len >= CHANNEL_SENT_HDR) {
    int n = len - CHANNEL_SENT_HDR;
    int at = snprintf(text, sizeof(text), "%s: ", node_name ? node_name : "");
    if (at < 0) at = 0;
    if (at > (int)sizeof(text) - 1) at = sizeof(text) - 1;
    if (n > (int)sizeof(text) - 1 - at) n = sizeof(text) - 1 - at;
    memcpy(&text[at], &in[CHANNEL_SENT_HDR], n);
    text[at + n] = 0;
    if (app_ver >= 3) { out[i++] = RECV_CHANNEL_V3; out[i++] = 0; out[i++] = 0; out[i++] = 0; }
    else out[i++] = RECV_CHANNEL;
    out[i++] = in[5];                     // channel
    out[i++] = in[6];                     // path_len
    out[i++] = in[7];                     // txt_type
    memcpy(&out[i], &in[8], 4); i += 4;   // timestamp
  } else {
    return 0;
  }
  i = putText(out, i, max, text, tag_len);
  memcpy(&out[i], TAG, tag_len);
  return i + tag_len;
}

// The DMs composed on the device that still wait for their ACK: where
// SENT_STATUS and the live ACK push find them. The key is the recipient's prefix and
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
