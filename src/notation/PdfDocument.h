#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace snotes::notation
{

/// A colour of the PDF, each channel 0..255.
struct PdfColour
{
    std::uint8_t red = 0;
    std::uint8_t green = 0;
    std::uint8_t blue = 0;

    bool operator==(const PdfColour&) const = default;
};

/// A vector PDF of filled shapes, the printable score of F-EX-03: pages of paths in a colour, no fonts and
/// no images. Coordinates are points (1/72 inch) from the top left corner of the page, y downwards like in
/// JUCE; the document turns them into PDF coordinates. The content of each page is compressed (Flate).
class PdfDocument
{
public:
    /// The title in the document properties (UTF-8).
    void setTitle(std::string title);

    /// Starts a page; the shapes after it go to this page.
    void beginPage(double width, double height);

    /// The colour of the next fills.
    void setFill(PdfColour colour);

    void moveTo(double x, double y);
    void lineTo(double x, double y);
    void curveTo(double x1, double y1, double x2, double y2, double x3, double y3);
    void closePath();
    /// Fills the path since the last fill: nonZero is the winding rule of JUCE paths, else even-odd.
    void fill(bool nonZero);

    /// Saves the clip, restored by popClip.
    void pushClip();
    /// Limits the following fills to the path since the last fill and starts a new path.
    void clip(bool nonZero);
    void popClip();

    /// Pages so far.
    [[nodiscard]] int pages() const noexcept { return static_cast<int>(pages_.size()); }

    /// The PDF file; a document without pages gets one empty A4 page.
    [[nodiscard]] std::string toBytes() const;

private:
    struct Page
    {
        double width = 0.0;
        double height = 0.0;
        std::string content;
    };

    void point(double x, double y);
    void number(double value);
    Page& current();

    std::string title_;
    std::vector<Page> pages_;
};

} // namespace snotes::notation
