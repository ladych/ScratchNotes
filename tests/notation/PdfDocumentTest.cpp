#include "notation/PdfDocument.h"

#include <juce_core/juce_core.h>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstddef>
#include <regex>
#include <string>
#include <vector>

namespace snotes::notation
{
namespace
{

using ::testing::HasSubstr;
using ::testing::Not;

/// The uncompressed content streams of a PDF, in the order of the file.
std::vector<std::string> contents(const std::string& pdf)
{
    std::vector<std::string> streams;
    const std::string start = "stream\n";
    const std::string end = "\nendstream";
    for (auto at = pdf.find(start); at != std::string::npos; at = pdf.find(start, at))
    {
        at += start.size();
        const auto stop = pdf.find(end, at);
        juce::MemoryInputStream compressed{pdf.data() + at, stop - at, false};
        juce::GZIPDecompressorInputStream zlib{
            &compressed, false, juce::GZIPDecompressorInputStream::zlibFormat};
        streams.push_back(zlib.readEntireStreamAsString().toStdString());
        at = stop + end.size();
    }
    return streams;
}

TEST(PdfDocumentTest, FEX03_EachPageHasItsSizeInPoints)
{
    PdfDocument pdf;
    pdf.beginPage(595.276, 841.89);
    pdf.beginPage(200.0, 100.5);

    const auto bytes = pdf.toBytes();

    EXPECT_EQ(pdf.pages(), 2);
    EXPECT_THAT(bytes, HasSubstr("/Count 2"));
    EXPECT_THAT(bytes, HasSubstr("/MediaBox [0 0 595.28 841.89]"));
    EXPECT_THAT(bytes, HasSubstr("/MediaBox [0 0 200 100.5]"));
    EXPECT_EQ(contents(bytes).size(), 2U);
}

TEST(PdfDocumentTest, FEX03_IsAPdfWithAValidCrossReferenceTable)
{
    PdfDocument pdf;
    pdf.beginPage(100.0, 100.0);
    pdf.moveTo(10.0, 10.0);
    pdf.lineTo(20.0, 10.0);
    pdf.fill(true);

    const auto bytes = pdf.toBytes();

    EXPECT_EQ(bytes.rfind("%PDF-1.4\n", 0), 0U);
    EXPECT_EQ(bytes.substr(bytes.size() - 6), "%%EOF\n");
    // Every entry of the table points to the start of its object.
    const std::regex startxref{"startxref\n([0-9]+)\n"};
    std::smatch match;
    ASSERT_TRUE(std::regex_search(bytes, match, startxref));
    const auto table = std::stoul(match[1]);
    EXPECT_EQ(bytes.compare(table, 5, "xref\n"), 0);
    const std::regex entry{"([0-9]{10}) 00000 n "};
    int object = 1;
    for (auto it =
             std::sregex_iterator(bytes.begin() + static_cast<std::ptrdiff_t>(table), bytes.end(), entry);
         it != std::sregex_iterator();
         ++it, ++object)
    {
        const auto offset = std::stoul((*it)[1]);
        const auto header = std::to_string(object) + " 0 obj\n";
        EXPECT_EQ(bytes.compare(offset, header.size(), header), 0) << "object " << object;
    }
    EXPECT_EQ(object, 6); // catalog, pages, info, page, content
    EXPECT_THAT(bytes, HasSubstr("/Size 6 /Root 1 0 R /Info 3 0 R"));
}

TEST(PdfDocumentTest, FEX03_YCountsDownFromTheTopOfThePage)
{
    PdfDocument pdf;
    pdf.beginPage(100.0, 200.0);
    pdf.moveTo(10.0, 0.0);
    pdf.lineTo(20.25, 50.0);
    pdf.curveTo(1.0, 2.0, 3.0, 4.0, 5.0, 6.004);
    pdf.closePath();
    pdf.fill(true);

    const auto content = contents(pdf.toBytes()).front();

    EXPECT_EQ(content, "10 200 m\n20.25 150 l\n1 198 3 196 5 194 c\nh\nf\n");
}

TEST(PdfDocumentTest, FEX03_FillsInTheColourWithTheWindingRule)
{
    PdfDocument pdf;
    pdf.beginPage(10.0, 10.0);
    pdf.setFill({255, 0, 51});
    pdf.fill(false);

    EXPECT_EQ(contents(pdf.toBytes()).front(), "1 0 0.2 rg\nf*\n");
}

TEST(PdfDocumentTest, FEX03_ClipsUntilTheClipIsRestored)
{
    PdfDocument pdf;
    pdf.beginPage(10.0, 10.0);
    pdf.pushClip();
    pdf.clip(true);
    pdf.clip(false);
    pdf.popClip();

    EXPECT_EQ(contents(pdf.toBytes()).front(), "q\nW n\nW* n\nQ\n");
}

TEST(PdfDocumentTest, FEX03_ShapesBeforeTheFirstPageStartAnA4Page)
{
    PdfDocument pdf;
    pdf.moveTo(0.0, -0.001);

    const auto bytes = pdf.toBytes();

    EXPECT_EQ(pdf.pages(), 1);
    EXPECT_THAT(bytes, HasSubstr("/MediaBox [0 0 595.28 841.89]"));
    EXPECT_EQ(contents(bytes).front(), "0 841.89 m\n");
}

TEST(PdfDocumentTest, FEX03_ADocumentWithoutPagesHasOneEmptyPage)
{
    const PdfDocument pdf;

    const auto bytes = pdf.toBytes();

    EXPECT_EQ(pdf.pages(), 0);
    EXPECT_THAT(bytes, HasSubstr("/Count 1"));
    EXPECT_EQ(contents(bytes), std::vector<std::string>{""});
}

TEST(PdfDocumentTest, FEX03_TheTitleIsUtf16InTheProperties)
{
    PdfDocument pdf;
    pdf.setTitle("Ä1");

    const auto bytes = pdf.toBytes();

    EXPECT_THAT(bytes, HasSubstr("/Title <FEFF00C40031>"));
    EXPECT_THAT(bytes, HasSubstr("/Producer (Scratch Notes)"));
    EXPECT_THAT(bytes, Not(HasSubstr("Ä")));
}

} // namespace
} // namespace snotes::notation
