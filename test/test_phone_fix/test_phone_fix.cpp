#include <gtest/gtest.h>

// "Phone pos" (src/helpers/sensors/PhoneFix.h): the phone's position and its
// validity windows (docs/isra-protocol.md, section 2).
#include <helpers/sensors/PhoneFix.h>

namespace {

const uint32_t INTERVAL_S = 900;   // GPS pwr 15 min

TEST(PhoneFix, StartsEmpty) {
  PhoneFix p;
  EXPECT_FALSE(p.seen);
  EXPECT_FALSE(p.fresh(0, INTERVAL_S));
  EXPECT_FALSE(p.clear());
  EXPECT_FALSE(p.dropLink());
}

TEST(PhoneFix, NeverZeroZero) {
  PhoneFix p;
  EXPECT_FALSE(p.set(0.0, 0.0, 10.0, true, 0, 1000));
  EXPECT_FALSE(p.seen);
}

TEST(PhoneFix, WindowsAsTheSpecSays) {
  EXPECT_EQ(PhoneFix::linkedWindowMs(INTERVAL_S), 32UL * 60 * 1000);     // 2 x 15 min + 2 min
  EXPECT_EQ(PhoneFix::unlinkedWindowMs(INTERVAL_S), 16UL * 60 * 1000);   // 15 min + 1 min
}

TEST(PhoneFix, AltitudeOnlyWhenValid) {
  PhoneFix p;
  ASSERT_TRUE(p.set(48.86, 2.29, 42.5, true, 0, 1000));
  EXPECT_TRUE(p.alt_valid);
  EXPECT_DOUBLE_EQ(p.alt, 42.5);
  ASSERT_TRUE(p.set(48.86, 2.29, 42.5, false, 0, 2000));
  EXPECT_FALSE(p.alt_valid);
  EXPECT_DOUBLE_EQ(p.alt, 0.0);
}

TEST(PhoneFix, FixTimeBackDatedByItsAge) {
  PhoneFix p;
  const uint32_t now = 10000000;
  ASSERT_TRUE(p.set(48.86, 2.29, 0, false, 120, now));
  EXPECT_EQ(p.fix_ms, now - 120000);
  EXPECT_EQ(p.ageMs(now), 120000u);
  // valid until 32 min from the fix, not from receipt
  const uint32_t win = PhoneFix::linkedWindowMs(INTERVAL_S);
  EXPECT_TRUE(p.fresh(now - 120000 + win - 1, INTERVAL_S));
  EXPECT_FALSE(p.fresh(now - 120000 + win, INTERVAL_S));
}

TEST(PhoneFix, BackDatedRightAfterBoot) {
  PhoneFix p;
  ASSERT_TRUE(p.set(48.86, 2.29, 0, false, 600, 5000));   // fix time before millis() 0
  EXPECT_EQ(p.ageMs(5000), 600000u);
  EXPECT_TRUE(p.fresh(5000, INTERVAL_S));
}

TEST(PhoneFix, AfterTheLinkDropsOneCyclePlusAMinuteFromTheFix) {
  PhoneFix p;
  const uint32_t now = 10000000;
  ASSERT_TRUE(p.set(48.86, 2.29, 0, false, 60, now));
  EXPECT_TRUE(p.dropLink());
  EXPECT_FALSE(p.dropLink());   // once
  EXPECT_TRUE(p.unlinked);
  const uint32_t win = PhoneFix::unlinkedWindowMs(INTERVAL_S);
  EXPECT_TRUE(p.fresh(p.fix_ms + win - 1, INTERVAL_S));
  EXPECT_FALSE(p.fresh(p.fix_ms + win, INTERVAL_S));
  // already older than that when the phone goes: gone at once
  PhoneFix q;
  ASSERT_TRUE(q.set(48.86, 2.29, 0, false, 0, now));
  const uint32_t later = now + win + 1000;
  EXPECT_TRUE(q.fresh(later, INTERVAL_S));
  q.dropLink();
  EXPECT_FALSE(q.fresh(later, INTERVAL_S));
}

TEST(PhoneFix, ANewPositionRelinks) {
  PhoneFix p;
  ASSERT_TRUE(p.set(48.86, 2.29, 0, false, 0, 1000));
  p.dropLink();
  ASSERT_TRUE(p.set(48.87, 2.30, 0, false, 0, 2000));
  EXPECT_FALSE(p.unlinked);
  EXPECT_EQ(p.windowMs(INTERVAL_S), PhoneFix::linkedWindowMs(INTERVAL_S));
}

TEST(PhoneFix, NewerThanAReceiverFix) {
  PhoneFix p;
  ASSERT_TRUE(p.set(48.86, 2.29, 0, false, 30, 100000));   // taken at 70000
  EXPECT_TRUE(p.newerThan(60000));
  EXPECT_FALSE(p.newerThan(70000));
  EXPECT_FALSE(p.newerThan(80000));
}

TEST(PhoneFix, RightAcrossAMillisWrap) {
  PhoneFix p;
  const uint32_t before_wrap = 0xFFFFFFFFu - 1000;
  ASSERT_TRUE(p.set(48.86, 2.29, 0, false, 0, before_wrap));
  EXPECT_TRUE(p.fresh(5000, INTERVAL_S));
  EXPECT_EQ(p.ageMs(5000), 6001u);
  EXPECT_TRUE(p.newerThan(before_wrap - 10));
}

TEST(PhoneFix, ClearOnce) {
  PhoneFix p;
  ASSERT_TRUE(p.set(48.86, 2.29, 0, false, 0, 1000));
  EXPECT_TRUE(p.clear());
  EXPECT_FALSE(p.clear());
  EXPECT_FALSE(p.fresh(1000, INTERVAL_S));
}

}  // namespace

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
