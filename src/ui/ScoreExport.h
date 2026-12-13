#pragma once

#include "io/IFileSystem.h"
#include "ui/IDocumentView.h"
#include "ui/IPdfPrinter.h"

#include <juce_data_structures/juce_data_structures.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace snotes::ui
{

/// The formats of the menu "Datei": "Als MIDI exportieren…" (F-EX-01), "Als MusicXML exportieren…"
/// (F-EX-02), "Als PDF exportieren…" and "Als SVG exportieren…" (F-EX-03).
enum class ExportFormat : std::uint8_t
{
    midi,
    musicXml,
    pdf,
    svg,
};

/// Exports the score written by the last note detection (ui::kMidiFile, ui::kScoreFile) to a file the user
/// chooses, suggested as "<project name>.mid", ".musicxml", ".pdf" or ".svg" in the project folder. MIDI and
/// MusicXML are copies; PDF and SVG are printed on A4 pages with the project name as title, the SVG as one
/// file per page ("Name-1.svg", "Name-2.svg", ... if there is more than one).
class ScoreExport
{
public:
    using FolderProvider = std::function<std::optional<std::filesystem::path>()>;

    /// verovioData is the resource directory of notation::ScoreRenderer.
    ScoreExport(juce::ValueTree project,
                io::IFileSystem& fileSystem,
                IDocumentView& view,
                FolderProvider folder,
                IPdfPrinter& printer,
                std::filesystem::path verovioData);

    /// Tells the user to detect the notes first if there is no score yet.
    void exportAs(ExportFormat format);

private:
    /// Writes the export to target, which gets extension_ if the user left it out.
    void exportTo(std::filesystem::path target);
    /// Verovio's A4 pages of the score; none if it cannot be read.
    [[nodiscard]] std::vector<std::string> printedPages() const;
    [[nodiscard]] bool writePages(const std::filesystem::path& target, const std::vector<std::string>& pages);

    juce::ValueTree project_;
    io::IFileSystem& fileSystem_;
    IDocumentView& view_;
    FolderProvider folder_;
    IPdfPrinter& printer_;
    std::filesystem::path verovioData_;
    ExportFormat format_ = ExportFormat::midi;
    std::filesystem::path source_;
    std::string extension_;
    std::string title_;
};

} // namespace snotes::ui
