#include <gtest/gtest.h>
#include <string>

// The isra protocol's pure pieces (examples/companion_radio/IsraProto.h,
// docs/isra-protocol.md): caps per link, PHONE_POS checks, the position
// request's rate limit, and the device-sent message frames.
#include "../../examples/companion_radio/IsraProto.h"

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
