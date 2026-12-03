# SkellyTune offline Blender artwork

The approved UI geometry is unchanged. This draft adds an original, procedural Blender production asset pipeline, not a third-party model or a real-time Blender/GPU dependency. The script models three-dimensional skull sockets, mandible and teeth, curved ribs, vertebrae, pelvis, paired long bones, anatomical joint masses, and a staged mannequin morph. It bakes nine orthographically registered body and head states, an emerald glass chamber, and a turned-metal cap. The live JUCE editor retains the independent head bounce, bounded lightning, activity response and reduced-motion behavior. The 20-tile atlas is decoded once and only Humanize changes require interpolating two sprites; no DSP changes.

## Reproduce
```sh
blender -b -t 4 --python-exit-code 1 --python scripts/bake_skellytune.py -- reports/blender
python3 scripts/assemble_skellytune_atlas.py reports/blender
mkdir -p Assets/Blender
cp reports/blender/atlas.png Assets/Blender/
cmake -S . -B build -DSKELLYTUNE_REQUIRE_BLENDER_ASSETS=ON
```
Blender 3.4+ / Python Pillow required for authoring, not for running the VST3. CI caches the baked output by script hashes, validates alpha bounds and dimensions, uploads editable .blend scenes and assembles the actual Windows plugin with the atlas required. Offline developers without baked assets retain the legacy renderer explicitly. The current MetaTune linked-source distribution hold stays intact; no preview ZIP or release assets are authorized. Native visual inspection and performance measurement are required before approving the artwork. This is a procedural anatomical stylization, not medical anatomy or physically simulated flesh. A sprite interpolation is used for the runtime morph.

CI renderer note: distro Blender on Ubuntu 24.04 is built without OpenImageDenoise; the first bake failed explicitly. CI now selects 96 adaptive samples without OIDN; the verified official local Blender 4.5.17 runtime uses 48 adaptive samples and CPU denoising. Pixel outputs may differ between Blender versions. Local authoring source is archived separately for reproduction.

Second bake: actual local Blender 4.5.17 renders exposed detached ankles/wrists, premature facial coverage, round bright reflections and segmented flesh. Added joint geometry, softer rib profile, gradual facial/body growth, voxel fusion/smoothing of the later soft-tissue meshes, higher-resolution glass and strip studio lights. Re-rendered all 20 local tiles and passed atlas validation. The first Blender-integrated Windows CI run 47051342222 passed native captures and DSP/pluginval; its screenshots exposed the lamp-reflection issue. New exact-head CI must be inspected separately. Runtime figure uses registered baked head/body layers and whole-body sway/independent head bounce; the old individual limb-scatter animation is not yet reproduced in baked mode. Full Humanize remains stylized rather than a photoreal anatomy simulation.
