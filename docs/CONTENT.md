# Runtime content contract

Kilix Billiards 0.2.0 loads three versioned content documents before opening a
platform window. `physics-v1.json` is a validated physics profile. The rules and
table documents are different: `rules-8ball-v1.json` and
`table-standard-v1.json` are immutable canonical v1 manifests.

`render-assets-v1.json` uses the SDK `kilix-assets` version-1 manifest parser.
Its optional mesh, texture, and material inventories are owned and validated
transactionally by that provider; this release uses procedural meshes and
generated textures, while its eight constant materials carry explicit shader
response and alpha policy. Unknown authoring metadata records those procedural
resources without creating a runtime renderer dependency in `kilix-assets`.

The manifests describe the one ruleset and table geometry implemented by this
release. They are not configuration or tuning surfaces. Every key is required,
unknown and duplicate keys are rejected, and every value must equal the compiled
canonical v1 constants. Changing a value requires a new manifest version and a
corresponding implementation change.

Rules and table identities are domain-separated and include their manifest
version. Their IDs, the physics profile ID, and the combined compatibility ID
bind saves, replays, and authority hashes. A zero identity means the in-memory
manifest is not canonical and must not be used.

The rules key `open_table_eight_wrong_first` states the implemented behavior:
contacting the eight ball first while the table is open is a foul. Mixed solid
and stripe pocketing leaves the table open.

Public C APIs use the `kb_rules_manifest_v1` and `kb_table_manifest_v1` names.
Runtime fields are `rules_manifest` and `table_manifest`; the pre-release
`profile` terminology for these fixed documents is intentionally unsupported.
