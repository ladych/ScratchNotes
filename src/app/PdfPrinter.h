#pragma once

#include "ui/IPdfPrinter.h"

#include <string>
#include <vector>

namespace snotes::app
{

/// Draws Verovio's SVG pages with juce::Drawable into a vector PDF (F-EX-03): a graphics context that
/// writes JUCE's paths, rectangles and glyph outlines as filled shapes into a notation::PdfDocument.
class PdfPrinter final : public ui::IPdfPrinter
{
public:
    [[nodiscard]] std::string print(const std::vector<std::string>& svgPages,
                                    const std::string& title) override;
};

} // namespace snotes::app
