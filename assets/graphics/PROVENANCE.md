# Render asset provenance

Kilix Billiards 0.2.0 uses no externally sourced visual asset files. Table,
cue, pocket, rail, guide, and UI geometry is constructed deterministically by
the game from the `cube`, `quad`, and `sphere` primitives supplied to the
pinned `kilix-render-3d` provider. Ball, HUD, help, and settings textures are
generated at runtime by repository source code. Production OpenGL shaders are
embedded in the pinned provider source and compiled by its GL backend.

The canonical inventory is `content/render-assets-v1.json`. Its empty
`cooked_meshes` and texture `files` arrays are intentional: cooked mesh support
is an SDK transport capability, not evidence that this procedural scene has
untracked runtime files. Any future file-backed mesh, texture, or shader must
be added to a new reviewed manifest version, given source/license provenance,
installed by the package, and validated by the runtime asset check.
