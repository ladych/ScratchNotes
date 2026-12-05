// Lets JUCE's VSTPluginFormat compile against FST (external/fst, GPLv3+) instead of the Steinberg VST2
// SDK (issue #47). JUCE includes the SDK headers inside its namespace Vst2.
#pragma once

#define FST2VST 1
// FST marks names it has not worked out as deprecated; JUCE names many of them (surround layouts) in its
// tables. This also gives MSVC a definition of FST_DEPRECATE_UNKNOWN, which this FST version lacks there.
#define FST_DONT_DEPRECATE_UNKNOWN 1
// JUCE forward-declares "struct AEffect"; FST names the struct _fstEffect and typedefs it to AEffect.
#define _fstEffect AEffect // NOLINT
// FST ends VstSpeakerArrangement with an empty array, while JUCE allocates it as if it held eight speakers
// (VstSpeakerConfigurationHolder::allocate) and would write past the end; it gets its own version below.
#define VstSpeakerArrangement VstSpeakerArrangementOfFst
#include <fst.h>
#undef VstSpeakerArrangement
#undef _fstEffect

struct VstSpeakerArrangement
{
    int type;
    int numChannels;
    VstSpeakerProperties speakers[8];
};

// Names JUCE uses that this FST version lacks. Like FST does for opcodes nobody has worked out yet, the
// MIDI key name opcode gets a value no plugin answers; JUCE asks it only for instrument key names.
enum
{
    effGetMidiKeyName = 100066,
    kVstMaxNameLen = 64,
    kPlugCategMaxCount = kPlugCategGenerator + 1
};

struct MidiKeyName
{
    int thisProgramIndex;
    int thisKeyNumber;
    char keyName[kVstMaxNameLen];
    int reserved;
    int flags;
};

using VstSmpteFrameRate = int;
