#include "ui/ScoreExport.h"

#include "i18n/Translate.h"
#include "io/Utf8Path.h"
#include "model/Project.h"
#include "notation/MusicXml.h"
#include "notation/ScoreRenderer.h"
#include "ui/RhythmUpdate.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace snotes::ui
{
namespace
{

constexpr std::string_view kRefusedCharacters = "<>:\"/\\|?*";

/// A file name without characters that file systems refuse; "score" for none.
std::string fileNameOf(std::string name)
{
    std::ranges::replace_if(
        name,
        [](char character) { return kRefusedCharacters.find(character) != std::string_view::npos; },
        '_');
    if (name.empty())
        return "score";
    return name;
}

const char* sourceOf(ExportFormat format)
{
    if (format == ExportFormat::midi)
        return kMidiFile;
    return kScoreFile;
}

/// In the order of ExportFormat.
constexpr std::array<const char*, 4> kExtensions{".mid", ".musicxml", ".pdf", ".svg"};

const char* extensionOf(ExportFormat format)
{
    return kExtensions.at(static_cast<std::size_t>(format));
}

} // namespace

ScoreExport::ScoreExport(juce::ValueTree project,
                         io::IFileSystem& fileSystem,
                         IDocumentView& view,
                         FolderProvider folder,
                         IPdfPrinter& printer,
                         std::filesystem::path verovioData)
    : project_(std::move(project)), fileSystem_(fileSystem), view_(view), folder_(std::move(folder)),
      printer_(printer), verovioData_(std::move(verovioData))
{
}

void ScoreExport::exportAs(ExportFormat format)
{
    const model::Project project{project_, nullptr};
    const auto folder = folder_();
    const bool detected = !project.beatGrid().scoreFile().empty();
    std::filesystem::path source;
    if (folder && detected)
        source = *folder / sourceOf(format);
    if (source.empty() || !fileSystem_.exists(source))
    {
        view_.showMessage(i18n::tr("Export"), i18n::tr("There is no score yet. Detect the notes first."));
        return;
    }
    // The dialog may answer later; the source and the extension wait for it.
    format_ = format;
    source_ = source;
    extension_ = extensionOf(format);
    title_ = project.name();
    const auto suggested = source.parent_path() / io::pathFromUtf8(fileNameOf(project.name()) + extension_);
    view_.chooseExportFile(suggested,
                           "*" + extension_,
                           [this](const std::optional<std::filesystem::path>& chosen)
                           {
                               if (chosen)
                                   exportTo(*chosen);
                           });
}

void ScoreExport::exportTo(std::filesystem::path target)
{
    if (target.extension() != extension_)
        target += extension_;
    bool written = false;
    if (format_ == ExportFormat::midi || format_ == ExportFormat::musicXml)
        written = fileSystem_.copyFile(source_, target);
    else if (const auto pages = printedPages(); !pages.empty())
        written = writePages(target, pages);
    if (!written)
        view_.showMessage(i18n::tr("Export"),
                          i18n::tr("The score could not be written to %1.", io::utf8FromPath(target)));
}

std::vector<std::string> ScoreExport::printedPages() const
{
    const auto musicXml = fileSystem_.readText(source_);
    if (!musicXml)
        return {};
    notation::ScoreRenderer renderer{verovioData_};
    renderer.setPrintPages();
    const auto count = renderer.load(notation::withTitle(*musicXml, title_)).value_or(0);
    std::vector<std::string> pages;
    for (int page = 1; page <= count; ++page)
        pages.push_back(renderer.page(page));
    return pages;
}

bool ScoreExport::writePages(const std::filesystem::path& target, const std::vector<std::string>& pages)
{
    if (format_ == ExportFormat::pdf)
        return fileSystem_.writeText(target, printer_.print(pages, title_));
    if (pages.size() == 1)
        return fileSystem_.writeText(target, pages.front());
    for (std::size_t index = 0; index < pages.size(); ++index)
    {
        auto file = target;
        file.replace_filename(
            io::pathFromUtf8(io::utf8FromPath(target.stem()) + "-" + std::to_string(index + 1) + ".svg"));
        if (!fileSystem_.writeText(file, pages[index]))
            return false;
    }
    return true;
}

} // namespace snotes::ui
