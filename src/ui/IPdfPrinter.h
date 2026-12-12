#pragma once

#include <string>
#include <vector>

namespace snotes::ui
{

/// Prints the pages of a score into a PDF (F-EX-03). The JUCE implementation draws each page with
/// juce::Drawable into a notation::PdfDocument.
class IPdfPrinter
{
public:
    virtual ~IPdfPrinter() = default;

    /// The PDF file of Verovio's SVG pages, one A4 page each, with title in its properties.
    [[nodiscard]] virtual std::string print(const std::vector<std::string>& svgPages,
                                            const std::string& title) = 0;

protected:
    IPdfPrinter() = default;
    IPdfPrinter(const IPdfPrinter&) = default;
    IPdfPrinter(IPdfPrinter&&) = default;
    IPdfPrinter& operator=(const IPdfPrinter&) = default;
    IPdfPrinter& operator=(IPdfPrinter&&) = default;
};

} // namespace snotes::ui
