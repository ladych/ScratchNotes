#pragma once

#include "transcription/Note.h"

#include <optional>
#include <string>
#include <vector>

namespace snotes::transcription
{

/// The notes as CSV with the header "start,end,pitch,amplitude,bend,release,slide": times in seconds, pitch
/// as MIDI note, then the technique (F-TX-11): semitones of the bend, 1 for a release and for a slide. The
/// command line tool and the program store transcriptions in this form.
[[nodiscard]] std::string notesToCsv(const std::vector<Note>& notes);
/// Reads what notesToCsv wrote, also without the technique columns of older files; nothing if a line is
/// not a note.
[[nodiscard]] std::optional<std::vector<Note>> notesFromCsv(const std::string& csv);

} // namespace snotes::transcription
