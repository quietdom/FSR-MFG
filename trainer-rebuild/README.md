# trainer-rebuild (experimental, WIP)

Clean-room reconstruction of a Larp trainer's non-aimbot,
non-ESP features, built from static analysis of the original DLL
(139 subsystems / ~950 settings features inventoried from its strings
and config keys).

Current state:

- Signature scanner: 214 extracted patterns, all resolve live in the
  `larp-image` module (verified in-game, log in `mods\`).
- External MENYOO-style menu (Insert, arrows + Enter toggles) —
  overlay only for now; the original's in-game menu is preferred
  where it loads.
- Feature implementations are in progress via the native-hash
  resolver route (descriptor table lives in a title-image section;
  proof scanner semantics decoded). God/TP effects land with that.

Not tested features are marked as such in the menu. This is a
research build, not a release trainer.
