#include "engine/CallbackLoad.h"

#include <gtest/gtest.h>

namespace snotes::engine
{
namespace
{

// 128 samples at 48 kHz last 2.667 ms; 0.5 s are 187.5 such buffers.
constexpr double kRate = 48000.0;
constexpr int kBuffer = 128;
constexpr double kBufferSeconds = kBuffer / kRate;
constexpr int kBuffersPerWindow = 188;

TEST(CallbackLoadTest, Q03_NothingIsKnownBeforeTheFirstWindow)
{
    CallbackLoad load;
    load.prepare(kRate);
    load.add(kBufferSeconds / 2, kBuffer);

    EXPECT_EQ(load.lateCallbacks(), 0);
    EXPECT_DOUBLE_EQ(load.meanLoad(), -1.0);
    EXPECT_DOUBLE_EQ(load.peakLoad(), -1.0);
}

TEST(CallbackLoadTest, Q03_PublishesMeanAndPeakOfAWindow)
{
    CallbackLoad load;
    load.prepare(kRate);
    for (int block = 0; block < kBuffersPerWindow - 1; ++block)
        load.add(kBufferSeconds * 0.2, kBuffer);
    load.add(kBufferSeconds * 0.8, kBuffer);

    EXPECT_NEAR(load.meanLoad(), ((0.2 * 187) + 0.8) / 188, 1e-9);
    EXPECT_NEAR(load.peakLoad(), 0.8, 1e-9);
    EXPECT_EQ(load.lateCallbacks(), 0);
}

TEST(CallbackLoadTest, Q03_TheNextWindowStartsAfresh)
{
    CallbackLoad load;
    load.prepare(kRate);
    load.add(kBufferSeconds * 0.9, kBuffer);
    for (int block = 1; block < kBuffersPerWindow; ++block)
        load.add(kBufferSeconds * 0.1, kBuffer);
    for (int block = 0; block < kBuffersPerWindow; ++block)
        load.add(kBufferSeconds * 0.1, kBuffer);

    EXPECT_NEAR(load.meanLoad(), 0.1, 1e-9);
    EXPECT_NEAR(load.peakLoad(), 0.1, 1e-9);
}

TEST(CallbackLoadTest, Q03_CountsCallbacksLongerThanTheirBuffer)
{
    CallbackLoad load;
    load.prepare(kRate);
    load.add(kBufferSeconds * 1.5, kBuffer);
    load.add(kBufferSeconds, kBuffer);
    load.add(kBufferSeconds * 3.0, kBuffer);

    EXPECT_EQ(load.lateCallbacks(), 2);
}

TEST(CallbackLoadTest, Q03_PrepareStartsFromZero)
{
    CallbackLoad load;
    load.prepare(kRate);
    load.add(kBufferSeconds * 2.0, kBuffer);
    for (int block = 0; block < kBuffersPerWindow; ++block)
        load.add(kBufferSeconds * 0.5, kBuffer);

    load.prepare(kRate);

    EXPECT_EQ(load.lateCallbacks(), 0);
    EXPECT_DOUBLE_EQ(load.meanLoad(), -1.0);
    EXPECT_DOUBLE_EQ(load.peakLoad(), -1.0);
}

TEST(CallbackLoadTest, Q03_IgnoresCallbacksWithoutSampleRateOrSamples)
{
    CallbackLoad load;
    load.add(1.0, kBuffer);
    load.prepare(kRate);
    load.add(1.0, 0);

    EXPECT_EQ(load.lateCallbacks(), 0);
}

} // namespace
} // namespace snotes::engine
