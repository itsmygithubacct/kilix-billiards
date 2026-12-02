# Render asset provenance

Table, rail, cushion, pocket, cue, ball and room geometry is built
procedurally by `src/scene.c`. Ball liveries (colors, stripes and number
discs) are generated at runtime by `src/ball_texture.c`, and all menu and HUD
text is drawn with the original stroke font in `src/font.c`. Production
OpenGL shaders are embedded in the pinned `kilix-render-3d` provider source.

The PNG files below are optional surface art. When any of them is missing
the game falls back to procedural textures, so a scalar or GPU build never
depends on them to run. Every file is installed under
`share/kilix-billiards/assets/graphics/`.

## Generated images

All seven images are original artwork created for Kilix Billiards with the
built-in image generation tool and released under the repository MIT license.
The exact prompts and export settings are recorded in `prompts.json`.

All files are non-interlaced 8-bit sRGB PNGs saved with level 9 compression.

- `felt.png` (512 × 512 RGB, 217,379 bytes). Converted to neutral gray centered at sRGB 200, flattened broad lighting variation, blended overlapping edges in both axes, and offset the resized tile by half its width and height.
- `wood.png` (1024 × 256 RGB, 284,814 bytes). Cropped to a wide strip, blended the overlapping horizontal edges to carry the grain across the join, and resized.
- `cue.png` (1024 × 64 RGB, 82,792 bytes). Split the generated atlas at material boundaries, resized each section to the requested proportion rounded to whole pixels, and assembled the strip.
- `title.png` (1600 × 900 RGB, 1,331,278 bytes). Center-cropped to a 16:9 frame and resized.
- `emblem.png` (512 × 512 RGBA, 238,555 bytes). Cleaned stray alpha pixels, normalized the generated alpha while preserving antialiased edges, then resized and centered the badge on a transparent canvas.
- `room.png` (2048 × 512 RGB, 713,885 bytes). Cropped vertically to frame the horizon, blended overlapping horizontal edges, resized, and added a light Gaussian blur.
- `floor.png` (512 × 512 RGB, 367,532 bytes). Cropped to an aligned pattern repeat, blended overlapping edges in both axes, resized, applied slight wrap-aware smoothing, and rounded channels to two-value steps to fit the size budget.
