#include "ui/EffectChainText.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace snotes::ui
{
namespace
{

// Tests run in German (GermanTestLanguage).

TEST(EffectChainTextTest, FFX01_WindowTitleNamesTheVoice)
{
    EXPECT_EQ(effectWindowTitle("Gitarre"), "Effekte · Gitarre");
}

TEST(EffectChainTextTest, FFX01_HeadingsNameTheSignalOfTheChain)
{
    EXPECT_EQ(effectChainHeading(model::Signal::di),
              "DI-Kette: bearbeitet das DI-Signal, z. B. mit einer Amp-Simulation");
    EXPECT_EQ(effectChainHeading(model::Signal::processed),
              "Kette „bearbeitet“: läuft auf dem bearbeiteten Signal");
}

TEST(EffectChainTextTest, FFX06_MissingPluginsAreMarked)
{
    EXPECT_EQ(effectRowLabel({.id = "e1", .name = "Amp"}), "Amp");
    EXPECT_EQ(effectRowLabel({.id = "e1", .name = "Amp", .missing = true}), "Amp (nicht installiert)");
}

TEST(EffectChainTextTest, FFX03_ShowsTheLatencyWithOneDecimal)
{
    EXPECT_EQ(effectLatencyText(0.04), "Keine Latenz");
    EXPECT_EQ(effectLatencyText(2.66),
              "Latenz 2,7 ms: bei der Wiedergabe ausgeglichen, beim Mithören hörbar");
}

TEST(EffectChainTextTest, FFX04_GroupsPluginsByManufacturer)
{
    const auto groups = pluginMenu({{.id = "3", .name = "zeta", .manufacturer = "Beta"},
                                    {.id = "1", .name = "Hall", .manufacturer = ""},
                                    {.id = "2", .name = "Amp", .manufacturer = "beta"},
                                    {.id = "4", .name = "Delay", .manufacturer = "Alpha"}});

    ASSERT_EQ(groups.size(), 3U);
    EXPECT_EQ(groups[0].manufacturer, "Alpha");
    EXPECT_EQ(groups[1].manufacturer, "Andere");
    EXPECT_EQ(groups[2].manufacturer, "beta");
    ASSERT_EQ(groups[2].plugins.size(), 2U);
    EXPECT_EQ(groups[2].plugins[0].name, "Amp");
    EXPECT_EQ(groups[2].plugins[1].name, "zeta");
    EXPECT_TRUE(pluginMenu({}).empty());
}

} // namespace
} // namespace snotes::ui
