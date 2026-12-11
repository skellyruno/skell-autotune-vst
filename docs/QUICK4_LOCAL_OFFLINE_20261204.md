# Local Quick4 source cache

Do not replace SkellyTune's JUCE 8.0.4 with the shared 8.0.12 SDK.
The source-cache workflow exports the exact four active dependency revisions and their SHA-256
manifest, plus a tracked project snapshot. It does not upload a plugin binary or alter DSP.
Reuse the artifacts locally. New commits can be applied to the same source directory
while preserving unchanged file contents, build objects and dependency extraction.
Use the verified Debian 13 development overlay and validated Blender atlas/rig assets
matching the current artwork revision. Never silently use stale generated assets.

Run:
```
python scripts/quick4_local_build.py --dependencies CACHE --project-snapshot SNAPSHOT \
  --artwork VALIDATED_ASSETS --work /mnt/data/skelly-cache/skellytune-local --jobs 2
```

This compiles the real source-linked JUCE editor and executes its Quick4 smoke/capture
under Xvfb. It is distinct from a hosted VST3 test. For the packaged Linux VST3,
build HumHouseVocalTune_VST3 in the same directory and use the verified V3
Quick4ExternalHost. Windows and physical FL Studio tests are still required.
The cache workflow and local script have previously been exercised. A successful
cache export alone is not proof that a new revision of the local editor built.

The editor target now supports Linux independently from the Windows-only SDK hosts. The local script enables an explicit Linux-only -O1/no-LTO mode for low-memory visual QA; shipping builds retain their original configuration. Do not compare this build's CPU performance with the shipping VST3.
