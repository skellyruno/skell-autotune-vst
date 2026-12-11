# OG key spelling and scale menu (2026-12-08)

Base 468c8e8c72f613f168362c31fab3a50c5a43b07c. UI only: replace the root selector popup with actual JUCE custom menu content, a Flats/Sh​arps tab strip, three columns and four rows, selected note highlighting and a None action. Enharmonic spellings map to the original 12 pitch classes with no normalized parameter changes. Spelling is an editor-local display preference (not automation or persistent state). Default remains unselected, Sharps tab initially active.

Expose eight scales through Phrygian, plus None. Keep all legacy scale definitions and parameter ranges in DSP; restored or automated hidden scales display their legacy name, not a false current selection. No new presets or DSP changes.

Exact RootKeyPicker.h blob 81f21708e82417fde722f126f8b26b0bc75b3811 compiled syntax-only against pinned JUCE headers. Recovered Classic CTest 4/4 passed; current native editor integration and actual menu interaction/captures require Windows build. Added native smoke checks using the production Grid class, both spellings at compact and design sizes, all note callbacks, geometry and eight exposed scales. Quick4 kit hash and internal checksums verified; Linux native GUI build still lacks required dependencies. Do not merge unverified source.
