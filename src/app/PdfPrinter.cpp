#include "app/PdfPrinter.h"

#include "notation/PdfDocument.h"
#include "notation/SvgForJuce.h"

#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace snotes::app
{
namespace
{

/// A4 portrait in points.
constexpr float kPageWidth = 595.276F;
constexpr float kPageHeight = 841.89F;

/// A juce::Graphics target that fills everything as paths into a PDF page; images are left out.
class PdfContext final : public juce::LowLevelGraphicsContext
{
public:
    explicit PdfContext(notation::PdfDocument& document) : document_(document) {}

    [[nodiscard]] bool isVectorDevice() const override { return true; }

    void setOrigin(juce::Point<int> origin) override
    {
        state().transform =
            juce::AffineTransform::translation(origin.toFloat()).followedBy(state().transform);
    }

    void addTransform(const juce::AffineTransform& transform) override
    {
        state().transform = transform.followedBy(state().transform);
    }

    [[nodiscard]] float getPhysicalPixelScaleFactor() const override { return 1.0F; }

    bool clipToRectangle(const juce::Rectangle<int>& area) override
    {
        juce::Path path;
        path.addRectangle(area);
        clipToPath(path, {});
        return true;
    }

    bool clipToRectangleList(const juce::RectangleList<int>& areas) override
    {
        juce::Path path;
        for (const auto& area : areas)
            path.addRectangle(area);
        clipToPath(path, {});
        return true;
    }

    void excludeClipRectangle(const juce::Rectangle<int>& /*area*/) override {}

    void clipToPath(const juce::Path& path, const juce::AffineTransform& transform) override
    {
        if (!writePath(path, transform))
            return;
        document_.clip(path.isUsingNonZeroWinding());
    }

    void clipToImageAlpha(const juce::Image& /*image*/, const juce::AffineTransform& /*transform*/) override
    {
    }

    bool clipRegionIntersects(const juce::Rectangle<int>& /*area*/) override { return true; }

    [[nodiscard]] juce::Rectangle<int> getClipBounds() const override
    {
        // The whole page, in the coordinates of the current transform.
        return juce::Rectangle<float>{kPageWidth, kPageHeight}
            .transformedBy(states_.back().transform.inverted())
            .getSmallestIntegerContainer();
    }

    [[nodiscard]] bool isClipEmpty() const override { return false; }

    void saveState() override
    {
        states_.push_back(states_.back());
        document_.pushClip();
    }

    void restoreState() override
    {
        if (states_.size() <= 1)
            return;
        states_.pop_back();
        document_.popClip();
    }

    void beginTransparencyLayer(float opacity) override
    {
        saveState();
        state().opacity *= opacity;
    }

    void endTransparencyLayer() override { restoreState(); }

    void setFill(const juce::FillType& fill) override { state().fill = fill; }
    void setOpacity(float opacity) override { state().opacity = opacity; }
    void setInterpolationQuality(juce::Graphics::ResamplingQuality /*quality*/) override {}

    void fillRect(const juce::Rectangle<int>& area, bool /*replaceExistingContents*/) override
    {
        fillRect(area.toFloat());
    }

    void fillRect(const juce::Rectangle<float>& area) override
    {
        juce::Path path;
        path.addRectangle(area);
        fillPath(path, {});
    }

    void fillRectList(const juce::RectangleList<float>& areas) override
    {
        juce::Path path;
        for (const auto& area : areas)
            path.addRectangle(area);
        fillPath(path, {});
    }

    void fillPath(const juce::Path& path, const juce::AffineTransform& transform) override
    {
        const auto colour = fillColour();
        if (!colour || !writePath(path, transform))
            return;
        document_.setFill(*colour);
        document_.fill(path.isUsingNonZeroWinding());
    }

    void drawImage(const juce::Image& /*image*/, const juce::AffineTransform& /*transform*/) override {}

    void drawLine(const juce::Line<float>& line) override
    {
        juce::Path path;
        path.addLineSegment(line, 1.0F);
        fillPath(path, {});
    }

    void setFont(const juce::Font& font) override { state().font = font; }
    const juce::Font& getFont() override { return state().font; }

    void drawGlyphs(juce::Span<const std::uint16_t> glyphs,
                    juce::Span<const juce::Point<float>> positions,
                    const juce::AffineTransform& transform) override
    {
        const auto& font = state().font;
        const auto typeface = font.getTypefacePtr();
        if (typeface == nullptr)
            return;
        const auto height = font.getHeight();
        for (std::size_t index = 0; index < glyphs.size(); ++index)
        {
            juce::Path outline;
            typeface->getOutlineForGlyph(font.getMetricsKind(), glyphs[index], outline);
            fillPath(outline,
                     juce::AffineTransform::scale(height * font.getHorizontalScale(), height)
                         .translated(positions[index])
                         .followedBy(transform));
        }
    }

    [[nodiscard]] std::unique_ptr<juce::ImageType> getPreferredImageTypeForTemporaryImages() const override
    {
        return std::make_unique<juce::SoftwareImageType>();
    }

    [[nodiscard]] std::uint64_t getFrameId() const override { return 0; }

private:
    struct State
    {
        juce::AffineTransform transform;
        juce::FillType fill{juce::Colours::black};
        float opacity = 1.0F;
        juce::Font font{juce::FontOptions{}};
    };

    State& state() { return states_.back(); }

    /// The colour of the fill on white paper; none if nothing would show. Gradients take their first colour.
    [[nodiscard]] std::optional<notation::PdfColour> fillColour() const
    {
        const auto& current = states_.back();
        auto colour = current.fill.colour;
        if (current.fill.isGradient() && current.fill.gradient->getNumColours() > 0)
            colour = current.fill.gradient->getColour(0);
        const auto alpha = colour.getFloatAlpha() * current.fill.getOpacity() * current.opacity;
        if (alpha <= 0.0F)
            return std::nullopt;
        const auto onPaper = juce::Colours::white.interpolatedWith(colour, alpha);
        return notation::PdfColour{onPaper.getRed(), onPaper.getGreen(), onPaper.getBlue()};
    }

    /// Writes the path in page coordinates; false if it is empty.
    bool writePath(const juce::Path& path, const juce::AffineTransform& transform)
    {
        if (path.isEmpty())
            return false;
        const auto full = transform.followedBy(state().transform);
        juce::Path::Iterator segment{path};
        juce::Point<float> last;
        while (segment.next())
            last = writeSegment(segment, last, full);
        return true;
    }

    /// Writes one segment of a path; returns where it ends, in the coordinates of the path.
    juce::Point<float> writeSegment(const juce::Path::Iterator& segment,
                                    juce::Point<float> last,
                                    const juce::AffineTransform& transform)
    {
        const juce::Point<float> p1{segment.x1, segment.y1};
        const juce::Point<float> p2{segment.x2, segment.y2};
        const juce::Point<float> p3{segment.x3, segment.y3};
        switch (segment.elementType)
        {
        case juce::Path::Iterator::startNewSubPath:
            moveTo(p1.transformedBy(transform));
            return p1;
        case juce::Path::Iterator::lineTo:
            lineTo(p1.transformedBy(transform));
            return p1;
        case juce::Path::Iterator::quadraticTo:
            // The quadratic curve as a cubic one with control points 2/3 of the way to its control point.
            curveTo((last + ((p1 - last) * 2.0F / 3.0F)).transformedBy(transform),
                    (p2 + ((p1 - p2) * 2.0F / 3.0F)).transformedBy(transform),
                    p2.transformedBy(transform));
            return p2;
        case juce::Path::Iterator::cubicTo:
            curveTo(p1.transformedBy(transform), p2.transformedBy(transform), p3.transformedBy(transform));
            return p3;
        case juce::Path::Iterator::closePath:
            break;
        }
        document_.closePath();
        return last;
    }

    void moveTo(juce::Point<float> point) { document_.moveTo(point.x, point.y); }
    void lineTo(juce::Point<float> point) { document_.lineTo(point.x, point.y); }
    void curveTo(juce::Point<float> c1, juce::Point<float> c2, juce::Point<float> end)
    {
        document_.curveTo(c1.x, c1.y, c2.x, c2.y, end.x, end.y);
    }

    notation::PdfDocument& document_;
    std::vector<State> states_{State{}};
};

} // namespace

std::string PdfPrinter::print(const std::vector<std::string>& svgPages, const std::string& title)
{
    notation::PdfDocument document;
    document.setTitle(title);
    for (const auto& svg : svgPages)
    {
        document.beginPage(kPageWidth, kPageHeight);
        const auto xml = notation::svgForJuce(svg, "#000000");
        if (xml == nullptr)
            continue;
        const auto drawable = juce::Drawable::createFromSVG(*xml);
        if (drawable == nullptr)
            continue;
        // The page is as wide as the SVG says in pixels; JUCE's bounds of a drawable ignore the scaled group
        // of Verovio's content, so the page is scaled by its width instead of fitted to its bounds.
        const auto svgWidth =
            xml->getStringAttribute("width").upToFirstOccurrenceOf("px", false, false).getFloatValue();
        if (svgWidth <= 0.0F)
            continue;
        PdfContext context{document};
        juce::Graphics graphics{context};
        drawable->draw(graphics, 1.0F, juce::AffineTransform::scale(kPageWidth / svgWidth));
    }
    return document.toBytes();
}

} // namespace snotes::app
