# NS2xZilla v1.0.2 Glass R2
- Built from the NS2xZilla development source at 9301af998c5cb2d3e1e8e7dc7af71349ecc0297f, with the cumulative Glass preview changes.
- Noto Sans with normal hinting, baked glyphs by actual drawable pixel size, and pixel-aligned drawing in both landscape and rotated orientations. System/custom font support is retained.
- Higher contrast and slightly larger List filenames/metadata. Modern confirmations, copy progress, Properties, context actions and Settings/Themes.
- List icon/mark separation and viewport-aware focus preserved. Existing file/FTP operations, button bindings and settings unchanged.
- Ounce SDK: `make -f switch2/Makefile -j8 DEVKITPRO=/path/to/devkitpro`.
- Host geometry regression: `bash tools/test_glass.sh`. Host previews: `python3 tools/render_glass_preview.py previews` (DEVKITPRO must be set; fonts in previews use host FreeType, not the native SDL_ttf backend).
- Hardware validation pending.
