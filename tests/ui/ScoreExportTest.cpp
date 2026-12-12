#include "ui/ScoreExport.h"

#include "i18n/Translate.h"
#include "io/MockFileSystem.h"
#include "io/Utf8Path.h"
#include "model/Project.h"
#include "model/ProjectFactory.h"
#include "ui/FakeDocumentView.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <optional>

namespace snotes::ui
{
namespace
{

namespace fs = std::filesystem;
using ::testing::_;
using ::testing::HasSubstr;
using ::testing::NiceMock;
using ::testing::Return;
using ::testing::StartsWith;

/// Records what it prints and answers with a stand-in PDF.
class FakePdfPrinter final : public IPdfPrinter
{
public:
    std::string print(const std::vector<std::string>& svgPages, const std::string& title) override
    {
        pages = svgPages;
        printedTitle = title;
        return "%PDF";
    }

    std::vector<std::string> pages;
    std::string printedTitle;
};

/// A MusicXML of bars bars of sixteenths on the low E string.
std::string musicXml(int bars)
{
    std::string measures;
    for (int bar = 1; bar <= bars; ++bar)
    {
        measures += "<measure number=\"" + std::to_string(bar) + "\">";
        for (int note = 0; note < 16; ++note)
            measures += "<note><pitch><step>E</step><octave>3</octave></pitch><duration>1</duration>"
                        "<type>16th</type></note>";
        measures += "</measure>";
    }
    return R"(<?xml version="1.0" encoding="UTF-8"?>
<score-partwise version="4.0"><part-list><score-part id="P1"><part-name>Gitarre</part-name></score-part>
</part-list><part id="P1"><measure number="0"><attributes><divisions>4</divisions>
<time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>
</measure>)" +
           measures + "</part></score-partwise>";
}

/// A project "Probe: 1/2" whose notes were detected, so its folder holds the score.
class ScoreExportTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        project.setName("Probe: 1/2");
        project.beatGrid().setScoreFile("score.musicxml");
        ON_CALL(fileSystem, exists(_)).WillByDefault(Return(true));
        ON_CALL(fileSystem, copyFile(_, _)).WillByDefault(Return(true));
    }

    fs::path folder = fs::path{"projects"} / "Probe";
    std::optional<fs::path> currentFolder = folder;
    juce::ValueTree tree = model::ProjectFactory::createDefault("Probe");
    model::Project project{tree, nullptr};
    NiceMock<io::MockFileSystem> fileSystem;
    FakeDocumentView view;
    FakePdfPrinter printer;
    ScoreExport scoreExport{
        tree, fileSystem, view, [this] { return currentFolder; }, printer, SNOTES_VEROVIO_DATA_DIR};
};

TEST_F(ScoreExportTest, FEX01_CopiesTheMidiFileOfTheScoreWhereTheUserWants)
{
    view.fileToExport = fs::path{"export"} / "Riff.mid";
    EXPECT_CALL(fileSystem, copyFile(folder / "score.mid", fs::path{"export"} / "Riff.mid"))
        .WillOnce(Return(true));

    scoreExport.exportAs(ExportFormat::midi);

    ASSERT_EQ(view.suggestedExports.size(), 1U);
    EXPECT_EQ(view.suggestedExports.front(), folder / "Probe_ 1_2.mid");
    EXPECT_EQ(view.exportPatterns.front(), "*.mid");
    EXPECT_TRUE(view.messages.empty());
}

TEST_F(ScoreExportTest, FEX02_CopiesTheMusicXmlAndAddsTheExtension)
{
    view.fileToExport = fs::path{"export"} / "Riff";
    EXPECT_CALL(fileSystem, copyFile(folder / "score.musicxml", fs::path{"export"} / "Riff.musicxml"))
        .WillOnce(Return(true));

    scoreExport.exportAs(ExportFormat::musicXml);

    EXPECT_EQ(view.exportPatterns.front(), "*.musicxml");
}

TEST_F(ScoreExportTest, FEX01_NothingHappensWhenTheUserCancels)
{
    EXPECT_CALL(fileSystem, copyFile(_, _)).Times(0);

    scoreExport.exportAs(ExportFormat::midi);

    EXPECT_EQ(view.suggestedExports.size(), 1U);
    EXPECT_TRUE(view.messages.empty());
}

TEST_F(ScoreExportTest, FEX01_ReportsAFileThatCannotBeWritten)
{
    view.fileToExport = fs::path{"export"} / "Riff.mid";
    EXPECT_CALL(fileSystem, copyFile(_, _)).WillOnce(Return(false));

    scoreExport.exportAs(ExportFormat::midi);

    ASSERT_EQ(view.messages.size(), 1U);
    EXPECT_EQ(
        view.messages.front().text,
        i18n::tr("The score could not be written to %1.", io::utf8FromPath(fs::path{"export"} / "Riff.mid")));
}

TEST_F(ScoreExportTest, FEX01_AProjectWithoutANameSuggestsScore)
{
    project.setName("");

    scoreExport.exportAs(ExportFormat::midi);

    ASSERT_EQ(view.suggestedExports.size(), 1U);
    EXPECT_EQ(view.suggestedExports.front(), folder / "score.mid");
}

TEST_F(ScoreExportTest, FEX01_WithoutDetectedNotesThereIsNothingToExport)
{
    project.beatGrid().setScoreFile("");

    scoreExport.exportAs(ExportFormat::midi);

    EXPECT_TRUE(view.suggestedExports.empty());
    ASSERT_EQ(view.messages.size(), 1U);
    EXPECT_EQ(view.messages.front().text, i18n::tr("There is no score yet. Detect the notes first."));
}

TEST_F(ScoreExportTest, FEX01_AnUnsavedProjectHasNoScore)
{
    currentFolder.reset();

    scoreExport.exportAs(ExportFormat::musicXml);

    EXPECT_TRUE(view.suggestedExports.empty());
    EXPECT_EQ(view.messages.size(), 1U);
}

TEST_F(ScoreExportTest, FEX01_AScoreFileThatIsGoneCannotBeExported)
{
    EXPECT_CALL(fileSystem, exists(folder / "score.mid")).WillOnce(Return(false));

    scoreExport.exportAs(ExportFormat::midi);

    EXPECT_TRUE(view.suggestedExports.empty());
    EXPECT_EQ(view.messages.size(), 1U);
}

TEST_F(ScoreExportTest, FEX03_PrintsTheScoreWithTheProjectNameAsPdf)
{
    view.fileToExport = fs::path{"export"} / "Riff";
    EXPECT_CALL(fileSystem, readText(folder / "score.musicxml")).WillOnce(Return(musicXml(2)));
    EXPECT_CALL(fileSystem, writeText(fs::path{"export"} / "Riff.pdf", "%PDF")).WillOnce(Return(true));

    scoreExport.exportAs(ExportFormat::pdf);

    EXPECT_EQ(view.suggestedExports.front(), folder / "Probe_ 1_2.pdf");
    EXPECT_EQ(view.exportPatterns.front(), "*.pdf");
    ASSERT_EQ(printer.pages.size(), 1U);
    EXPECT_THAT(printer.pages.front(), HasSubstr("height=\"2970px\""));
    EXPECT_THAT(printer.pages.front(), HasSubstr(">Probe: 1/2<"));
    EXPECT_EQ(printer.printedTitle, "Probe: 1/2");
    EXPECT_TRUE(view.messages.empty());
}

TEST_F(ScoreExportTest, FEX03_OnePageIsOneSvgFile)
{
    view.fileToExport = fs::path{"export"} / "Riff.svg";
    EXPECT_CALL(fileSystem, readText(_)).WillOnce(Return(musicXml(2)));
    EXPECT_CALL(fileSystem, writeText(fs::path{"export"} / "Riff.svg", StartsWith("<svg")))
        .WillOnce(Return(true));

    scoreExport.exportAs(ExportFormat::svg);

    EXPECT_EQ(view.exportPatterns.front(), "*.svg");
    EXPECT_TRUE(printer.pages.empty());
    EXPECT_TRUE(view.messages.empty());
}

TEST_F(ScoreExportTest, FEX03_EveryPageIsItsOwnSvgFile)
{
    view.fileToExport = fs::path{"export"} / "Riff.svg";
    EXPECT_CALL(fileSystem, readText(_)).WillOnce(Return(musicXml(60)));
    EXPECT_CALL(fileSystem, writeText(_, StartsWith("<svg"))).WillRepeatedly(Return(true));
    EXPECT_CALL(fileSystem, writeText(fs::path{"export"} / "Riff-1.svg", HasSubstr(">Probe: 1/2<")))
        .WillOnce(Return(true));
    EXPECT_CALL(fileSystem, writeText(fs::path{"export"} / "Riff-2.svg", StartsWith("<svg")))
        .WillOnce(Return(true));

    scoreExport.exportAs(ExportFormat::svg);

    EXPECT_TRUE(view.messages.empty());
}

TEST_F(ScoreExportTest, FEX03_StopsAtTheFirstSvgFileThatCannotBeWritten)
{
    view.fileToExport = fs::path{"export"} / "Riff.svg";
    EXPECT_CALL(fileSystem, readText(_)).WillOnce(Return(musicXml(60)));
    EXPECT_CALL(fileSystem, writeText(_, _)).WillOnce(Return(false));

    scoreExport.exportAs(ExportFormat::svg);

    ASSERT_EQ(view.messages.size(), 1U);
    EXPECT_EQ(
        view.messages.front().text,
        i18n::tr("The score could not be written to %1.", io::utf8FromPath(fs::path{"export"} / "Riff.svg")));
}

TEST_F(ScoreExportTest, FEX03_AScoreThatCannotBeReadIsNotPrinted)
{
    view.fileToExport = fs::path{"export"} / "Riff.pdf";
    EXPECT_CALL(fileSystem, readText(_)).WillOnce(Return(std::nullopt)).WillOnce(Return("keine Noten"));
    EXPECT_CALL(fileSystem, writeText(_, _)).Times(0);

    scoreExport.exportAs(ExportFormat::pdf);
    scoreExport.exportAs(ExportFormat::pdf);

    EXPECT_EQ(view.messages.size(), 2U);
    EXPECT_TRUE(printer.pages.empty());
}

} // namespace
} // namespace snotes::ui
