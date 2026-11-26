#include <gtest/gtest.h>
#include <string>

// The isra protocol's pure pieces (examples/companion_radio/IsraProto.h,
// docs/isra-protocol.md): caps per link and per connection, PHONE_POS checks,
// the position request's rate limit, the device-sent message frames (revision
// 2, under 0xE1) and the queue pressure rules.
#include "../../examples/companion_radio/IsraProto.h"
#include <MeshCore.h>

using namespace isra;

namespace {

const uint8_t PREFIX[6] = { 0xE1, 0x8D, 0x25, 0x44, 0x01, 0x02 };

std::string textOf(const uint8_t* f, int from, int len) {
  return std::string((const char*)&f[from], len - from);
}

// ── caps per link ───────────────────────────────────────────────────────────

TEST(LinkCaps, OnlyWhatBothSidesCanDo) {
  LinkCaps c;
  EXPECT_EQ(c.set(0, 0xFFFFFFFFu), FW_CAPS);
  EXPECT_TRUE(c.has(0, CAP_SENT_MSGS));
  EXPECT_TRUE(c.has(0, CAP_PHONE_POS));
  EXPECT_EQ(c.set(1, CAP_PHONE_POS), CAP_PHONE_POS);
  EXPECT_FALSE(c.has(1, CAP_SENT_MSGS));
}

TEST(LinkCaps, KeptPerLink) {
  LinkCaps c;
  c.set(0, CAP_SENT_MSGS);
  EXPECT_FALSE(c.has(2, CAP_SENT_MSGS));
  EXPECT_TRUE(c.any(CAP_SENT_MSGS));
  EXPECT_FALSE(c.any(CAP_PHONE_POS));
  c.clear(2);                         // another link's APP_START or drop
  EXPECT_TRUE(c.has(0, CAP_SENT_MSGS));
  c.clear(0);
  EXPECT_FALSE(c.has(0, CAP_SENT_MSGS));
  EXPECT_FALSE(c.any(CAP_SENT_MSGS));
}

TEST(LinkCaps, ANewHelloReplacesTheOld) {
  LinkCaps c;
  c.set(0, CAP_SENT_MSGS | CAP_PHONE_POS);
  c.set(0, CAP_PHONE_POS);
  EXPECT_FALSE(c.has(0, CAP_SENT_MSGS));
}

TEST(LinkCaps, NoLinkNoCaps) {
  LinkCaps c;
  EXPECT_EQ(c.set(-1, FW_CAPS), 0u);
  EXPECT_EQ(c.set(LinkCaps::MAX_LINKS, FW_CAPS), 0u);
  EXPECT_FALSE(c.has(-1, CAP_SENT_MSGS));
  EXPECT_FALSE(c.any(FW_CAPS));
}

TEST(LinkCaps, AppVerPerLinkElseTheLastOne) {
  LinkCaps c;
  EXPECT_EQ(c.appVer(0, 9), 9);
  c.setAppVer(1, 2);
  EXPECT_EQ(c.appVer(1, 9), 2);
  EXPECT_EQ(c.appVer(0, 9), 9);
  c.clear(1);                         // caps only
  EXPECT_EQ(c.appVer(1, 9), 2);
}

// ── caps go with the connection (connect counter) ─────────────────────────

TEST(LinkCaps, ClearedWhenTheBluetoothLinkHasNoHost) {
  LinkCaps c;
  c.track(0, true, true, 1);
  c.set(0, FW_CAPS);
  c.track(0, true, true, 1);           // same connection: kept
  EXPECT_TRUE(c.has(0, CAP_SENT_MSGS));
  c.track(0, true, false, 1);          // dropped
  EXPECT_FALSE(c.has(0, CAP_SENT_MSGS));
}

TEST(LinkCaps, DropAndReconnectBetweenTwoLooksClearsThem) {
  LinkCaps c;
  c.track(0, true, true, 1);
  c.set(0, FW_CAPS);
  // the next look: connected again, but a new connection (count 1 -> 2)
  c.track(0, true, true, 2);
  EXPECT_FALSE(c.has(0, CAP_SENT_MSGS));
  EXPECT_FALSE(c.has(0, CAP_PHONE_POS));
  // the new host's HELLO is tracked first, then kept
  c.track(0, true, true, 2);
  c.set(0, CAP_PHONE_POS);
  c.track(0, true, true, 2);
  EXPECT_TRUE(c.has(0, CAP_PHONE_POS));
}

TEST(LinkCaps, AHelloFromTheNewHostBeforeTheLoopLooksIsKept) {
  LinkCaps c;
  c.track(0, true, true, 1);
  c.set(0, FW_CAPS);                   // host A
  // A drops, B connects (count 2) and sends HELLO before israLoop runs:
  c.track(0, true, true, 2);           // HELLO tracks its link first
  c.set(0, CAP_PHONE_POS);             // B's caps
  c.track(0, true, true, 2);           // israLoop afterwards
  EXPECT_TRUE(c.has(0, CAP_PHONE_POS));
  EXPECT_FALSE(c.has(0, CAP_SENT_MSGS));   // nothing of A's
}

TEST(LinkCaps, ALinkWithoutDropsOrCountKeepsThem) {
  LinkCaps c;                          // USB: no disconnect event, count stays 0
  c.set(1, FW_CAPS);
  c.track(1, false, false, 0);
  c.track(1, false, true, 0);
  EXPECT_TRUE(c.has(1, CAP_SENT_MSGS));
  c.track(-1, true, false, 5);         // no such link: nothing happens
  c.track(LinkCaps::MAX_LINKS, true, false, 5);
  EXPECT_TRUE(c.has(1, CAP_SENT_MSGS));
}

TEST(LinkCaps, TrackedPerLink) {
  LinkCaps c;
  c.set(0, FW_CAPS);
  c.set(1, FW_CAPS);
  c.track(0, true, true, 3);           // link 0 had a new host
  EXPECT_FALSE(c.has(0, CAP_SENT_MSGS));
  EXPECT_TRUE(c.has(1, CAP_SENT_MSGS));
}

// ── PHONE_POS ───────────────────────────────────────────────────────────────

TEST(PhonePos, Valid) {
  EXPECT_TRUE(phonePosValid(38524000, -8893000, 12, 5));
  EXPECT_TRUE(phonePosValid(90000000, 180000000, ACC_MAX_M, AGE_MAX_S));
  EXPECT_TRUE(phonePosValid(-90000000, -180000000, ACC_UNKNOWN, 0));
}

TEST(PhonePos, Refused) {
  EXPECT_FALSE(phonePosValid(0, 0, 5, 0));                       // 0,0
  EXPECT_FALSE(phonePosValid(90000001, 0, 5, 0));                // out of range
  EXPECT_FALSE(phonePosValid(1, -180000001, 5, 0));
  EXPECT_FALSE(phonePosValid(38524000, -8893000, 1001, 0));      // worse than 1000 m
  EXPECT_FALSE(phonePosValid(38524000, -8893000, 5, 601));       // older than 600 s
}

// ── POSITION REQUEST ────────────────────────────────────────────────────────

TEST(PositionRequest, WantedWithoutAFixOrAnIntervalOld) {
  EXPECT_TRUE(positionWanted(false, 0, 900));
  EXPECT_FALSE(positionWanted(true, 899999, 900));
  EXPECT_TRUE(positionWanted(true, 900000, 900));
}

TEST(PositionRequest, OnceAMinuteAtMost) {
  PosRequestGate g;
  EXPECT_TRUE(g.due(5000));
  g.mark(5000);
  EXPECT_FALSE(g.due(5000));
  EXPECT_FALSE(g.due(5000 + PosRequestGate::MIN_GAP_MS - 1));
  EXPECT_TRUE(g.due(5000 + PosRequestGate::MIN_GAP_MS));
}

TEST(PositionRequest, RightAcrossAMillisWrap) {
  PosRequestGate g;
  g.mark(0xFFFFFFFFu - 1000);
  EXPECT_FALSE(g.due(30000));
  EXPECT_TRUE(g.due(PosRequestGate::MIN_GAP_MS - 1001));
}

// ── SENT_DM / SENT_CHANNEL / SENT_STATUS (0xE1 0x20 / 0x21 / 0x22) ──────────

TEST(SentFrames, ContactLayout) {
  uint8_t f[176];
  const uint32_t ts = 0x6A5B4C3D;
  int n = buildContactSent(f, sizeof(f), PREFIX, 0, ts, "OK");
  ASSERT_EQ(n, 17 + 2);
  EXPECT_EQ(CONTACT_SENT_HDR, 17);
  EXPECT_EQ(f[0], 0xE1);
  EXPECT_EQ(f[1], 0x20);
  EXPECT_EQ(f[2], SENT_PENDING);
  EXPECT_EQ(f[3], 0);
  EXPECT_EQ(f[4], 0);
  EXPECT_EQ(0, memcmp(&f[5], PREFIX, 6));
  EXPECT_EQ(f[11], 0xFF);
  EXPECT_EQ(f[12], 0);
  uint32_t got;
  memcpy(&got, &f[13], 4);
  EXPECT_EQ(got, ts);
  EXPECT_EQ(textOf(f, 17, n), "OK");
}

TEST(SentFrames, ChannelLayoutHasTheBodyOnly) {
  uint8_t f[176];
  int n = buildChannelSent(f, sizeof(f), 3, 0, 1234, "ola");
  ASSERT_EQ(n, 12 + 3);
  EXPECT_EQ(CHANNEL_SENT_HDR, 12);
  EXPECT_EQ(f[0], 0xE1);
  EXPECT_EQ(f[1], 0x21);
  EXPECT_EQ(f[2], 0);
  EXPECT_EQ(f[3], 0);
  EXPECT_EQ(f[4], 0);
  EXPECT_EQ(f[5], 3);
  EXPECT_EQ(f[6], 0xFF);
  EXPECT_EQ(f[7], 0);
  uint32_t got;
  memcpy(&got, &f[8], 4);
  EXPECT_EQ(got, 1234u);
  EXPECT_EQ(textOf(f, 12, n), "ola");
}

TEST(SentFrames, StatusLayout) {
  uint8_t f[SENT_STATUS_LEN];
  int n = buildSentStatus(f, PREFIX, 77, SENT_DELIVERED, 2, 4321);
  ASSERT_EQ(n, 18);
  EXPECT_EQ(SENT_STATUS_LEN, 18);
  EXPECT_EQ(f[0], 0xE1);
  EXPECT_EQ(f[1], 0x22);
  EXPECT_EQ(0, memcmp(&f[2], PREFIX, 6));
  uint32_t ts, rtt;
  memcpy(&ts, &f[8], 4);
  memcpy(&rtt, &f[14], 4);
  EXPECT_EQ(ts, 77u);
  EXPECT_EQ(f[12], SENT_DELIVERED);
  EXPECT_EQ(f[13], 2);
  EXPECT_EQ(rtt, 4321u);
}

TEST(SentFrames, OnlyTheseAreSentFrames) {
  const uint8_t dm[2] = { 0xE1, 0x20 }, ch[2] = { 0xE1, 0x21 }, st[2] = { 0xE1, 0x22 };
  EXPECT_TRUE(isSentFrame(dm, 2));
  EXPECT_TRUE(isSentFrame(ch, 2));
  EXPECT_TRUE(isSentFrame(st, 2));
  const uint8_t hello[2] = { 0xE1, 0x00 }, req[2] = { 0xE1, 0x10 }, other[2] = { 0xE1, 0x23 };
  EXPECT_FALSE(isSentFrame(hello, 2));
  EXPECT_FALSE(isSentFrame(req, 2));
  EXPECT_FALSE(isSentFrame(other, 2));
  EXPECT_FALSE(isSentFrame(dm, 1));   // too short to tell
  // the old revision-1 codes are ordinary upstream codes now
  const uint8_t r30[2] = { 30, 0 }, r31[2] = { 31, 0 }, r32[2] = { 32, 0 }, r16[2] = { 16, 0 };
  EXPECT_FALSE(isSentFrame(r30, 2));
  EXPECT_FALSE(isSentFrame(r31, 2));
  EXPECT_FALSE(isSentFrame(r32, 2));
  EXPECT_FALSE(isSentFrame(r16, 2));
  EXPECT_TRUE(isSentOp(ch, 2, OP_SENT_CHANNEL));
  EXPECT_FALSE(isSentOp(dm, 2, OP_SENT_CHANNEL));
}

TEST(Hello, RevisionTwo) {
  EXPECT_EQ(REVISION, 2);
}

TEST(Hello, ReplyEndsWithTheAdvertPolicy) {
  uint8_t f[32];
  memset(f, 0xAA, sizeof(f));
  const int n = buildHelloReply(f, STATE_PHONE_LOC | STATE_GPS_DUTY, 2);
  EXPECT_EQ(n, HELLO_REPLY_LEN);
  EXPECT_EQ(n, 9);
  EXPECT_EQ(f[0], CMD);
  EXPECT_EQ(f[1], OP_HELLO);
  uint32_t fw;
  memcpy(&fw, &f[2], 4);
  EXPECT_EQ(fw, FW_CAPS);
  EXPECT_EQ(f[6], REVISION);
  EXPECT_EQ(f[7], STATE_PHONE_LOC | STATE_GPS_DUTY);
  EXPECT_EQ(f[8], 2);
  EXPECT_EQ(f[9], 0xAA);   // nothing past it
}

// ── STATE push ──────────────────────────────────────────────────────────────

TEST(StatePush, NothingRightAfterTheHello) {
  StatePush p;
  p.told(0, STATE_GPS_ON, 0, 5000);
  EXPECT_FALSE(p.due(0, STATE_GPS_ON, 0, 5000));
  EXPECT_FALSE(p.due(0, STATE_GPS_ON, 0, 60000));   // nothing changed
}

TEST(StatePush, AChangeOfEitherValue) {
  StatePush p;
  p.told(0, STATE_GPS_ON, 0, 5000);
  EXPECT_TRUE(p.due(0, STATE_GPS_ON | STATE_GPS_DUTY, 0, 7000));
  EXPECT_TRUE(p.due(0, STATE_GPS_ON, 1, 7000));
}

TEST(StatePush, OnceASecondAtMost) {
  StatePush p;
  p.told(0, 0, 0, 5000);                         // HELLO reply
  EXPECT_FALSE(p.due(0, STATE_PHONE_LOC, 0, 5999));
  EXPECT_TRUE(p.due(0, STATE_PHONE_LOC, 0, 6000));
  p.told(0, STATE_PHONE_LOC, 0, 6000);           // STATE pushed
  EXPECT_FALSE(p.due(0, STATE_PHONE_LOC, 0, 6500));
  EXPECT_FALSE(p.due(0, 0, 0, 6500));            // changed back: wait the second out
  EXPECT_TRUE(p.due(0, 0, 0, 7000));
}

TEST(StatePush, PerLink) {
  StatePush p;
  p.told(0, 0, 0, 5000);
  p.told(1, STATE_GPS_ON, 0, 5000);
  EXPECT_TRUE(p.due(0, STATE_GPS_ON, 0, 6000));
  EXPECT_FALSE(p.due(1, STATE_GPS_ON, 0, 6000));
  EXPECT_FALSE(p.due(-1, STATE_GPS_ON, 0, 6000));
  EXPECT_FALSE(p.due(LinkCaps::MAX_LINKS, STATE_GPS_ON, 0, 6000));
}

TEST(StatePush, RightAcrossAMillisWrap) {
  StatePush p;
  p.told(0, 0, 0, 0xFFFFFF00u);
  EXPECT_FALSE(p.due(0, STATE_GPS_ON, 0, 0x00000010u));   // 0x110 ms later
  EXPECT_TRUE(p.due(0, STATE_GPS_ON, 0, 0x000002F0u));    // 0x3F0 ms later
}

// ── device-sent DM timestamps ───────────────────────────────────────────────

struct FakeClock : mesh::RTCClock {
  uint32_t now = 0;
  uint32_t getCurrentTime() override { return now; }
  void setCurrentTime(uint32_t t) override { now = t; }
};

TEST(DeviceDmTime, OddFromAnEvenSecond) {
  FakeClock c;
  c.now = 1000;
  EXPECT_EQ(deviceDmTime(c), 1001u);
  EXPECT_EQ(c.getCurrentTimeUnique(), 1002u);   // the unique counter moved past it
}

TEST(DeviceDmTime, AnOddSecondAsItIs) {
  FakeClock c;
  c.now = 1001;
  EXPECT_EQ(deviceDmTime(c), 1001u);
}

TEST(DeviceDmTime, UniqueOddAndIncreasingInTheSameSecond) {
  FakeClock c;
  c.now = 2000;
  uint32_t prev = 0;
  for (int k = 0; k < 6; k++) {
    const uint32_t t = deviceDmTime(c);
    EXPECT_EQ(t & 1, 1u);
    EXPECT_GT(t, prev);
    prev = t;
  }
  EXPECT_EQ(prev, 2011u);   // 2001, 2003, ... 2011
}

TEST(DeviceDmTime, StillUniqueWithOtherCallersInBetween) {
  FakeClock c;
  c.now = 3000;
  const uint32_t a = deviceDmTime(c);           // 3001
  const uint32_t other = c.getCurrentTimeUnique();   // a channel post, say: 3002
  const uint32_t b = deviceDmTime(c);           // 3003
  EXPECT_EQ(a, 3001u);
  EXPECT_EQ(other, 3002u);
  EXPECT_EQ(b, 3003u);
  c.now = 3010;                                 // the clock caught up
  EXPECT_EQ(deviceDmTime(c), 3011u);
  c.now = 3013;
  EXPECT_EQ(deviceDmTime(c), 3013u);
  EXPECT_EQ(deviceDmTime(c), 3015u);            // same clock value again
}

// ── status written into a queued SENT_DM ────────────────────────────────────

TEST(SentFrames, StatusPatchedIntoTheQueuedDM) {
  uint8_t f[176];
  int n = buildContactSent(f, sizeof(f), PREFIX, 0, 500, "hi");
  EXPECT_TRUE(patchSentFrame(f, n, PREFIX, 4, 500, SENT_RETRYING, 1));   // a 4-byte prefix, as the UI keeps
  EXPECT_EQ(f[0], 0xE1);
  EXPECT_EQ(f[1], 0x20);
  EXPECT_EQ(f[2], SENT_RETRYING);
  EXPECT_EQ(f[3], 1);
  EXPECT_EQ(f[4], 0);
  EXPECT_EQ(textOf(f, 17, n), "hi");
  EXPECT_TRUE(patchSentFrame(f, n, PREFIX, 6, 500, SENT_DELIVERED, 1));
  EXPECT_EQ(f[2], SENT_DELIVERED);
}

TEST(SentFrames, StatusNotPatchedIntoAStatusFrame) {
  uint8_t s[SENT_STATUS_LEN];
  int n = buildSentStatus(s, PREFIX, 500, SENT_RETRYING, 1, 0);
  EXPECT_FALSE(patchSentFrame(s, n, PREFIX, 4, 500, SENT_FAILED, 3));
  EXPECT_EQ(s[12], SENT_RETRYING);
}

TEST(SentFrames, StatusNotPatchedIntoAnotherOne) {
  uint8_t f[176];
  int n = buildContactSent(f, sizeof(f), PREFIX, 0, 500, "hi");
  const uint8_t other[6] = { 1, 2, 3, 4, 5, 6 };
  EXPECT_FALSE(patchSentFrame(f, n, other, 4, 500, SENT_FAILED, 3));
  EXPECT_FALSE(patchSentFrame(f, n, PREFIX, 4, 501, SENT_FAILED, 3));
  uint8_t c[176];
  int m = buildChannelSent(c, sizeof(c), 0, 0, 500, "hi");
  EXPECT_FALSE(patchSentFrame(c, m, PREFIX, 4, 500, SENT_FAILED, 3));
  EXPECT_EQ(f[2], SENT_PENDING);
}

// ── SENT_DM / SENT_CHANNEL for a host without SENT_MSGS ─────────────────────

TEST(SentFrames, DMToV3ReceivedWithTheTag) {
  uint8_t f[176], out[176];
  int n = buildContactSent(f, sizeof(f), PREFIX, 0, 0x01020304, "OK");
  int m = convertSentFrame(f, n, out, sizeof(out), 3, "Test Node");
  ASSERT_GT(m, 0);
  EXPECT_EQ(out[0], RECV_CONTACT_V3);
  EXPECT_EQ(out[1], 0);   // SNR
  EXPECT_EQ(0, memcmp(&out[4], PREFIX, 6));
  EXPECT_EQ(out[10], 0xFF);
  EXPECT_EQ(out[11], 0);
  EXPECT_EQ(0, memcmp(&out[12], &f[13], 4));
  EXPECT_EQ(textOf(out, 16, m), "OK \xC2\xB7 enviada pelo Wio");
}

TEST(SentFrames, PatchedStatusDoesNotReachTheConvertedFrame) {
  uint8_t f[176], out[176];
  int n = buildContactSent(f, sizeof(f), PREFIX, 0, 0x01020304, "OK");
  patchSentFrame(f, n, PREFIX, 6, 0x01020304, SENT_DELIVERED, 2);
  int m = convertSentFrame(f, n, out, sizeof(out), 3, "Test Node");
  ASSERT_GT(m, 0);
  EXPECT_EQ(out[0], RECV_CONTACT_V3);
  EXPECT_EQ(out[1], 0);
  EXPECT_EQ(out[2], 0);
  EXPECT_EQ(out[3], 0);
  EXPECT_EQ(textOf(out, 16, m), "OK \xC2\xB7 enviada pelo Wio");
}

TEST(SentFrames, DMToOldAppReceivedWithTheTag) {
  uint8_t f[176], out[176];
  int n = buildContactSent(f, sizeof(f), PREFIX, 0, 7, "OK");
  int m = convertSentFrame(f, n, out, sizeof(out), 2, "Test Node");
  ASSERT_GT(m, 0);
  EXPECT_EQ(out[0], RECV_CONTACT);
  EXPECT_EQ(0, memcmp(&out[1], PREFIX, 6));
  EXPECT_EQ(out[7], 0xFF);
  uint32_t ts;
  memcpy(&ts, &out[9], 4);
  EXPECT_EQ(ts, 7u);
  EXPECT_EQ(textOf(out, 13, m), "OK \xC2\xB7 enviada pelo Wio");
}

TEST(SentFrames, ChannelPostReadsAsOnAir) {
  uint8_t f[176], out[176];
  int n = buildChannelSent(f, sizeof(f), 2, 0, 9, "ola");
  int m = convertSentFrame(f, n, out, sizeof(out), 3, "Test Node");
  ASSERT_GT(m, 0);
  EXPECT_EQ(out[0], RECV_CHANNEL_V3);
  EXPECT_EQ(out[4], 2);
  EXPECT_EQ(out[5], 0xFF);
  EXPECT_EQ(textOf(out, 11, m), "Test Node: ola \xC2\xB7 enviada pelo Wio");
  m = convertSentFrame(f, n, out, sizeof(out), 1, "Test Node");
  EXPECT_EQ(out[0], RECV_CHANNEL);
  EXPECT_EQ(out[1], 2);
  EXPECT_EQ(textOf(out, 8, m), "Test Node: ola \xC2\xB7 enviada pelo Wio");
}

TEST(SentFrames, StatusIsDroppedForSuchAHost) {
  uint8_t f[SENT_STATUS_LEN], out[176];
  int n = buildSentStatus(f, PREFIX, 1, SENT_DELIVERED, 0, 100);
  EXPECT_EQ(convertSentFrame(f, n, out, sizeof(out), 3, "Test Node"), 0);
}

TEST(SentFrames, ALongTextIsCutAtACharacterSoTheTagFits) {
  // 150 x "é" (2 bytes each): too long with the tag
  std::string text;
  for (int i = 0; i < 150; i++) text += "\xC3\xA9";
  uint8_t f[176], out[176];
  int n = buildContactSent(f, sizeof(f), PREFIX, 0, 1, text.c_str());
  ASSERT_LE(n, 176);
  EXPECT_EQ((n - 17) % 2, 0);   // never half a character
  int m = convertSentFrame(f, n, out, 176, 3, "Test Node");
  ASSERT_GT(m, 0);
  ASSERT_LE(m, 176);
  const std::string tag = " \xC2\xB7 enviada pelo Wio";
  std::string got = textOf(out, 16, m);
  ASSERT_GE(got.size(), tag.size());
  EXPECT_EQ(got.substr(got.size() - tag.size()), tag);
  EXPECT_EQ((got.size() - tag.size()) % 2, 0u);
  EXPECT_EQ(mesh::validUtf8PrefixLength(got.c_str(), got.size()), got.size());
}

// ── queue pressure ──────────────────────────────────────────────────────────

// The queue's frame as MyMesh keeps it; a channel message is 8/17/27.
struct QFrame {
  uint8_t len;
  uint8_t buf[176];
  bool isChannelMsg() const { return buf[0] == 8 || buf[0] == 17 || buf[0] == 27; }
};

QFrame recvDM() { QFrame q = {}; q.buf[0] = 16; q.len = 20; return q; }
QFrame recvChannel() { QFrame q = {}; q.buf[0] = 17; q.len = 20; return q; }
QFrame sentDM() { QFrame q = {}; q.len = (uint8_t)buildContactSent(q.buf, 176, PREFIX, 0, 1, "a"); return q; }
QFrame sentChannel() { QFrame q = {}; q.len = (uint8_t)buildChannelSent(q.buf, 176, 0, 0, 1, "a"); return q; }
QFrame sentStatus() { QFrame q = {}; q.len = (uint8_t)buildSentStatus(q.buf, PREFIX, 1, SENT_FAILED, 3, 0); return q; }

TEST(QueuePressure, TheOldestDeviceSentEntryGoesFirst) {
  QFrame q[5] = { recvChannel(), recvDM(), sentChannel(), sentDM(), recvChannel() };
  QFrame in = recvDM();
  EXPECT_EQ(queueVictim(q, 5, in.buf, in.len), 2);
  QFrame q2[3] = { recvChannel(), recvDM(), sentStatus() };
  EXPECT_EQ(queueVictim(q2, 3, in.buf, in.len), 2);
  QFrame q3[3] = { recvDM(), sentDM(), sentChannel() };
  QFrame in_ch = recvChannel();
  EXPECT_EQ(queueVictim(q3, 3, in_ch.buf, in_ch.len), 1);
}

TEST(QueuePressure, ThenTheOldestChannelMessage) {
  QFrame q[3] = { recvDM(), recvChannel(), recvChannel() };
  QFrame in = recvDM();
  EXPECT_EQ(queueVictim(q, 3, in.buf, in.len), 1);
  QFrame in_sent = sentDM();          // a device-sent one may push out a channel message too
  EXPECT_EQ(queueVictim(q, 3, in_sent.buf, in_sent.len), 1);
}

TEST(QueuePressure, NothingToEvictDropsTheNewOne) {
  QFrame q[2] = { recvDM(), recvDM() };
  QFrame in = recvDM();
  EXPECT_EQ(queueVictim(q, 2, in.buf, in.len), -1);
}

TEST(QueuePressure, AStatusNeverEvicts) {
  QFrame in = sentStatus();
  QFrame q[3] = { sentDM(), recvChannel(), sentStatus() };
  EXPECT_EQ(queueVictim(q, 3, in.buf, in.len), -1);
  QFrame q2[2] = { recvChannel(), recvDM() };
  EXPECT_EQ(queueVictim(q2, 2, in.buf, in.len), -1);
}

// ── device DMs waiting for their ACK ────────────────────────────────────────

TEST(SentDmTable, FoundByPrefixAndTimestamp) {
  SentDmTable t;
  t.add(PREFIX, 100, 5000);
  SentDmTable::Entry* e = t.find(PREFIX, 4, 100);
  ASSERT_NE(e, nullptr);
  EXPECT_EQ(e->sent_ms, 5000u);
  EXPECT_EQ(0, memcmp(e->prefix, PREFIX, 6));
  EXPECT_EQ(t.find(PREFIX, 4, 101), nullptr);   // the app's DM to the same contact
  e->used = false;
  EXPECT_EQ(t.find(PREFIX, 4, 100), nullptr);
}

TEST(SentDmTable, TheOldestGoesWhenFull) {
  SentDmTable t;
  for (uint32_t i = 0; i < SentDmTable::SIZE + 1; i++) t.add(PREFIX, 1000 + i, i);
  EXPECT_EQ(t.find(PREFIX, 6, 1000), nullptr);
  EXPECT_NE(t.find(PREFIX, 6, 1001), nullptr);
  EXPECT_NE(t.find(PREFIX, 6, 1000 + SentDmTable::SIZE), nullptr);
}

}  // namespace

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
