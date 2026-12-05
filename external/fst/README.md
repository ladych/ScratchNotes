# FST (Free Studio Technology)

`fst.h` is a reverse-engineered VST2 header by IOhannes m zmölnig (IEM), written without the Steinberg
VST2 SDK. Scratch Notes uses it to host VST2 plugins (issue #47); see `cmake/vst2-fst/` for the
small layer that lets JUCE's `VSTPluginFormat` compile against it.

- Upstream: https://git.iem.at/zmoelnig/FST
- Copied from the mirror https://github.com/pierreguillot/FTS, commit b16f9b7ce8ab9675747e413f2d1b51df8df142df
  (10.11.2020), file `fst/fst.h`, unchanged.
- Licence: GPLv3 or later (`LICENSE`), compatible with the AGPLv3 of Scratch Notes (AGPLv3 section 13).
