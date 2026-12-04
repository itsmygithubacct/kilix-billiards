# Runtime content contract

Kilix Billiards loads three versioned content documents before opening a
platform window. `physics-v3.json` is the validated physics profile for new
games. The rules and table documents are different: `rules-8ball-v1.json` and
`table-standard-v1.json` are immutable canonical v1 manifests.

## Physics profiles

The physics identity (`physics_id`) is a hash of the profile's values, so each
profile version has its own identity and its own compatibility ID.

| | `physics-v1.json` (0.2) | `physics-v2.json` | `physics-v3.json` (0.3) |
| --- | --- | --- | --- |
| identity | `3ee34294d8063b90` | `91afa167b0a549c3` | `6a5e067c4b0fb43a` |
| `ball_restitution` | 0.93 | 0.95 | 0.95 |
| `cushion_restitution` | 0.78 | 0.80 | 0.80 |
| `rolling_friction` | 0.012 | 0.010 | 0.008 |
| `pocket_radius` | 0.065 m | 0.065 m | 0.070 m |
| `simultaneous_epsilon` | 1e-8 s | 3e-4 s | 3e-4 s |

All other values are equal. `simultaneous_epsilon` is the window within which
contacts count as simultaneous. Contacts in one window are solved together,
in a fixed kind-and-ball order, while contacts are still ordered in time with a
1e-8 s tie tolerance. Under v1, rack contacts 0.2 mm apart resolve strictly one
pair at a time. A full-power break then passes its energy down the edges of
the triangle to the corner balls, so it reaches about 5 cushions and pots
about 0.15 balls. Version 2 widens the window to about the time two balls stay
in contact, which spreads the break through the whole rack: about 10 balls
reach a cushion and a break pots about one ball, with one to three on roughly
two breaks in three, but 35.5% of breaks still pot nothing. Version 3 widens
the pockets by 5 mm in radius, which moves the cushion jaws and the capture
circle with them, and makes the cloth slightly faster. Over the same 200 seeds
25% of breaks pot nothing and a break pots 1.21 balls, with an unchanged 5%
scratch rate. `tests/test_break.c` measures this and checks all three profiles.

Versions 1 and 2 stay installed and loadable. Replays carry the physics identity in
their header, and `--verify-replay` uses the profile that recorded them. The
0.2 save format (`match.kbms`) is bound to v1 and is migrated into a current
game; a saved 0.3 game holds ball positions only and resumes with the current
profile. `tests/fixtures`
holds the reviewed v1 scenario fixtures, and `tests/fixtures/v2` and
`tests/fixtures/v3` the same scenarios under those profiles; all three sets run
in `make test`.
`--physics-profile PATH` reports which canonical version a document is, or
`custom`.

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
