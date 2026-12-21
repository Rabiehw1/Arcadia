# Power On renderer

Arcadia supplies the existing launch arguments and static texture banks under `assets/branding/renderer`. Each emulator contains its own copy of the worker code and the two GLSL scenes it needs. Gekko and Broadway share a binary and select the scene from the product name. There is no Python runtime dependency or separate playback process.

A delegated game launch reads both original soundtracks with Media Foundation. The worker uses an invisible Windows OpenGL context, an offscreen framebuffer and a bounded CPU queue. The existing game presenter receives 1280 × 720 frames at 30 fps. Frame 120 resets the shader clock for the emulator opening. Input release, skip, the audio clock and the game boot gate stay with the host. Standalone launches without the shared assets keep their existing video behavior.

Both scenes are warmed before the first frame. A missing texture bank, OpenGL initialization failure, shader failure or a sampled frame over 25 ms selects movie playback. This short check does not guarantee sustained performance. A failure during playback follows the host's existing error path to the game. Use `ARCADIA_FORCE_VIDEO=1` to compare on a given machine. Keep the original movies in the installation.

## Build and verification

Build Arcadia and the matching emulator repositories using their existing Windows build instructions. The checked-in headers and texture banks are ready for those builds. The launcher installation gains approximately 118 MiB uncompressed. A worker loads only the selected bank, between 3 and 17 MiB plus graphics resources and frame buffers.

The following commands run from this directory. To regenerate the headers, place sibling repositories under the names in `generate.py`. The script only writes to present source directories. Regenerate the texture banks only when changing the source artwork. The packer uses the extracted v4 asset collection, NumPy, OpenCV, Skia Python and Liberation Sans. The headless tests use ModernGL, Mesa EGL and NumPy.

```sh
python3 pack.py /path/to/Rendering-Assets-v4
python3 generate.py
python3 generate.py --check
python3 test_scenes.py
```

Power On reconstructs the original launch movie. The other shaders use the supplied artwork, layer masks and reconstructed timing. Lighting, geometry, particles and motion differ from the encoded references. The original tracks are decoded from the installed movies. For live game and display tests use the [Windows checklist](../../tests/power-on.md).
