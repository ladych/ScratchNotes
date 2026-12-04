#include "engine/EffectChain.h"

#include "engine/FakeEffect.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <array>
#include <memory>

namespace snotes::engine
{
namespace
{

using ::testing::ElementsAre;

TEST(EffectChainTest, FFX01_RunsTheEffectsInOrder)
{
    auto first = std::make_shared<FakeEffect>(2.0F, 3.0F);
    auto second = std::make_shared<FakeEffect>(0.5F, 1.0F);
    EffectChain chain{{first, second}};
    std::array<float, 2> left{1.0F, 2.0F};
    std::array<float, 2> right{1.0F, 1.0F};

    chain.process(left.data(), right.data(), 2);

    EXPECT_THAT(left, ElementsAre(1.0F, 2.0F));
    EXPECT_THAT(right, ElementsAre(3.0F, 3.0F));
    EXPECT_THAT(first->blockSizes, ElementsAre(2));
    EXPECT_THAT(second->blockSizes, ElementsAre(2));
}

TEST(EffectChainTest, FFX01_LeavesOutMissingEffects)
{
    const EffectChain chain{{nullptr}};

    EXPECT_TRUE(chain.empty());
    EXPECT_EQ(chain.latencySamples(), 0);
}

TEST(EffectChainTest, FFX03_LatencyIsTheSumOfTheEffects)
{
    const EffectChain chain{
        {std::make_shared<FakeEffect>(1.0F, 1.0F, 64), std::make_shared<FakeEffect>(1.0F, 1.0F, 32)}};

    EXPECT_FALSE(chain.empty());
    EXPECT_EQ(chain.latencySamples(), 96);
}

TEST(EffectChainTest, FFX03_PrepareSetsTheRateAndTakesTheLatencyAgain)
{
    auto effect = std::make_shared<FakeEffect>(1.0F, 1.0F, 64);
    effect->latencyAfterPrepare = 128;
    EffectChain chain{{effect}};

    chain.prepare(96000.0);

    EXPECT_DOUBLE_EQ(effect->preparedRate, 96000.0);
    EXPECT_EQ(effect->preparedBlockSize, EffectChain::kMaxBlockSize);
    EXPECT_EQ(chain.latencySamples(), 128);
}

} // namespace
} // namespace snotes::engine
