#include "notation/PdfDocument.h"

#include <juce_core/juce_core.h>

#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace snotes::notation
{
namespace
{

/// A4 portrait in points.
constexpr double kA4Width = 595.276;
constexpr double kA4Height = 841.89;

/// A number with at most two decimals and without trailing zeros, independent of the locale.
std::string formatNumber(double value)
{
    auto rounded = std::round(value * 100.0) / 100.0;
    if (rounded == 0.0)
        rounded = 0.0; // no "-0"
    std::array<char, 32> text{};
    const auto result =
        std::to_chars(text.data(), text.data() + text.size(), rounded, std::chars_format::fixed, 2);
    std::string number{text.data(), result.ptr};
    while (number.back() == '0')
        number.pop_back();
    if (number.back() == '.')
        number.pop_back();
    return number;
}

std::string deflate(const std::string& text)
{
    juce::MemoryOutputStream compressed;
    {
        juce::GZIPCompressorOutputStream zlib{compressed, 9};
        zlib.write(text.data(), text.size());
    }
    return {static_cast<const char*>(compressed.getData()), compressed.getDataSize()};
}

/// A PDF text string: UTF-16BE with byte order mark, in hex.
std::string textString(const std::string& utf8)
{
    std::string hex = "<FEFF";
    const auto utf16 = juce::String::fromUTF8(utf8.c_str()).toUTF16();
    for (auto pointer = utf16; *pointer != 0; ++pointer)
        hex += juce::String::toHexString(static_cast<int>(*pointer))
                   .paddedLeft('0', 4)
                   .toUpperCase()
                   .toStdString();
    return hex + ">";
}

/// Writes the numbered objects and the cross reference table.
class PdfWriter
{
public:
    /// The next object; numbers count from 1 in the order of the calls.
    void object(const std::string& body)
    {
        offsets_.push_back(bytes_.size());
        bytes_ += std::to_string(offsets_.size()) + " 0 obj\n" + body + "\nendobj\n";
    }

    void stream(const std::string& data)
    {
        object("<< /Length " + std::to_string(data.size()) + " /Filter /FlateDecode >>\nstream\n" + data +
               "\nendstream");
    }

    std::string finish(int infoObject)
    {
        const auto xref = bytes_.size();
        bytes_ += "xref\n0 " + std::to_string(offsets_.size() + 1) + "\n0000000000 65535 f \n";
        for (const auto offset : offsets_)
        {
            auto text = std::to_string(offset);
            bytes_ += std::string(10 - text.size(), '0') + text + " 00000 n \n";
        }
        bytes_ += "trailer\n<< /Size " + std::to_string(offsets_.size() + 1) + " /Root 1 0 R /Info " +
                  std::to_string(infoObject) + " 0 R >>\nstartxref\n" + std::to_string(xref) + "\n%%EOF\n";
        return std::move(bytes_);
    }

private:
    std::string bytes_ = "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n";
    std::vector<std::size_t> offsets_;
};

} // namespace

void PdfDocument::setTitle(std::string title)
{
    title_ = std::move(title);
}

void PdfDocument::beginPage(double width, double height)
{
    pages_.push_back(Page{width, height, {}});
}

PdfDocument::Page& PdfDocument::current()
{
    if (pages_.empty())
        beginPage(kA4Width, kA4Height);
    return pages_.back();
}

void PdfDocument::number(double value)
{
    current().content += formatNumber(value) + ' ';
}

void PdfDocument::point(double x, double y)
{
    number(x);
    number(current().height - y);
}

void PdfDocument::setFill(PdfColour colour)
{
    for (const auto channel : {colour.red, colour.green, colour.blue})
        number(channel / 255.0);
    current().content += "rg\n";
}

void PdfDocument::moveTo(double x, double y)
{
    point(x, y);
    current().content += "m\n";
}

void PdfDocument::lineTo(double x, double y)
{
    point(x, y);
    current().content += "l\n";
}

void PdfDocument::curveTo(double x1, double y1, double x2, double y2, double x3, double y3)
{
    point(x1, y1);
    point(x2, y2);
    point(x3, y3);
    current().content += "c\n";
}

void PdfDocument::closePath()
{
    current().content += "h\n";
}

void PdfDocument::fill(bool nonZero)
{
    current().content += nonZero ? "f\n" : "f*\n";
}

void PdfDocument::pushClip()
{
    current().content += "q\n";
}

void PdfDocument::clip(bool nonZero)
{
    current().content += nonZero ? "W n\n" : "W* n\n";
}

void PdfDocument::popClip()
{
    current().content += "Q\n";
}

std::string PdfDocument::toBytes() const
{
    auto pages = pages_;
    if (pages.empty())
        pages.push_back(Page{kA4Width, kA4Height, {}});

    // 1 catalog, 2 page tree, 3 info, then per page its page object and its content stream.
    constexpr int kFirstPage = 4;
    PdfWriter writer;
    writer.object("<< /Type /Catalog /Pages 2 0 R >>");
    std::string kids;
    for (std::size_t index = 0; index < pages.size(); ++index)
        kids += std::to_string(kFirstPage + (2 * static_cast<int>(index))) + " 0 R ";
    writer.object("<< /Type /Pages /Kids [ " + kids + "] /Count " + std::to_string(pages.size()) + " >>");
    writer.object("<< /Title " + textString(title_) + " /Producer (Scratch Notes) >>");
    for (std::size_t index = 0; index < pages.size(); ++index)
    {
        const auto& page = pages[index];
        const int pageObject = kFirstPage + (2 * static_cast<int>(index));
        writer.object("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " + formatNumber(page.width) + " " +
                      formatNumber(page.height) + "] /Resources << >> /Contents " +
                      std::to_string(pageObject + 1) + " 0 R >>");
        writer.stream(deflate(page.content));
    }
    return writer.finish(3);
}

} // namespace snotes::notation
