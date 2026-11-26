#include <gtest/gtest.h>

// "Phone pos" (examples/companion_radio/PhonePos.h): a position held until we
// know whether an advert follows it.
#include "../../examples/companion_radio/PhonePos.h"

namespace {

TEST(PhonePos, StartsEmpty) {
  PhonePosHold h;
  EXPECT_FALSE(h.held);
  EXPECT_FALSE(h.within(0));
  EXPECT_FALSE(h.expired(1000000));
}

TEST(PhonePos, AdvertWithinTheWindowFindsItHeld) {
  PhonePosHold h;
  h.hold(38524000, -8893000, 5000);
  EXPECT_TRUE(h.held);
  EXPECT_EQ(h.lat, 38524000);
  EXPECT_EQ(h.lon, -8893000);
  EXPECT_TRUE(h.within(5000));
  EXPECT_TRUE(h.within(5000 + PhonePosHold::WINDOW_MS - 1));
  EXPECT_FALSE(h.expired(5000 + PhonePosHold::WINDOW_MS - 1));
}

TEST(PhonePos, NoAdvertInTheWindowMeansTyped) {
  PhonePosHold h;
  h.hold(1, 2, 5000);
  EXPECT_FALSE(h.within(5000 + PhonePosHold::WINDOW_MS));
  EXPECT_TRUE(h.expired(5000 + PhonePosHold::WINDOW_MS));
}

TEST(PhonePos, ClearedIsNeitherWithinNorExpired) {
  PhonePosHold h;
  h.hold(1, 2, 5000);
  h.clear();
  EXPECT_FALSE(h.within(5001));
  EXPECT_FALSE(h.expired(5000 + PhonePosHold::WINDOW_MS));
}

TEST(PhonePos, RightAcrossAMillisWrap) {
  PhonePosHold h;
  const uint32_t before_wrap = 0xFFFFFFFFu - 2000;
  h.hold(1, 2, before_wrap);
  EXPECT_TRUE(h.within(3000));      // 5001 ms later, after the wrap
  EXPECT_FALSE(h.expired(3000));
  EXPECT_TRUE(h.expired(before_wrap + PhonePosHold::WINDOW_MS));
}

TEST(PhonePos, ANewerPositionReplacesTheHeldOne) {
  PhonePosHold h;
  h.hold(1, 2, 5000);
  h.hold(3, 4, 9000);
  EXPECT_EQ(h.lat, 3);
  EXPECT_EQ(h.lon, 4);
  EXPECT_TRUE(h.within(9000 + PhonePosHold::WINDOW_MS - 1));
}

}  // namespace

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
