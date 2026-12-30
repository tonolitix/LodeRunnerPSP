# Lode Runner PSP (procedural, no external assets)

A Lode-Runner-style 2D puzzle-platformer for PSP (tested target: PSP-3008,
480x272), built with PSPSDK in plain C. All graphics (bricks, monolith,
ladders, poles, gold, player/enemy silhouettes) are drawn procedurally
with `pspgu` colored rectangles — no PNGs, no font files, no external data.

## Build

Locally (with PSPSDK installed and `PSPDEV`/`psp-config` on PATH):

```sh
make
```

This produces `EBOOT.PBP` in the repository root.

Via GitHub Actions: pushing to `main`/`master` (or opening a PR) runs
`.github/workflows/build.yml`, which builds inside the official
`pspdev/pspdev:latest` Docker image and uploads `EBOOT.PBP` as a build
artifact named `LodeRunnerPSP-EBOOT`.

## Controls

- D-Pad LEFT/RIGHT: run (remembers last facing direction)
- D-Pad UP/DOWN: climb ladders; DOWN at a ledge/ladder-top drops down
- TRIANGLE: dig the brick diagonally below in the direction you're facing
  (regenerates after 4.5s; traps/kills whoever is inside when it closes)
- CROSS: confirm on menus / start game
- START: pause (RESUME / RESTART / MENU)

## Save data

Highest level reached is stored in binary at
`ms0:/PSP/GAME/LodeRunnerPSP/save.dat` (a single 4-byte int).

## On the 100 levels — please read

Hand-designing 100 individually tuned, "no two levels alike" puzzle maps
line-by-line (as the original 1983 Lode Runner's level pack was) is a huge
content-authoring effort on its own. What's implemented in `src/levels.c`
is a **deterministic procedural generator**, keyed by level index, that:

- builds a guaranteed-connected ladder/floor skeleton per level (so every
  level is always completable — gold and the exit are always reachable),
- layers in tier-appropriate obstacles matching the four difficulty bands
  you specified (cascading-dig floors → monolith/buried gold → phantom-trap
  gold → dense enemy pressure with more floors), varying floor count, gap
  positions, ladder offsets, gold placement and enemy count/spawns as a
  function of the level index (not a copy-shifted template),
- never places a phantom-topped gold without a guaranteed overhead drop
  path, and never places buried gold without an adjacent diggable brick
  face.

It is **not** a hand-authored puzzle set with bespoke "aha" routes per
level the way the prompt's tier descriptions imply (e.g. specific forced
dig-order traps on levels 36-65). If you want genuinely hand-crafted
levels, the generator in `generate_level()` is meant as a structural
starting point: swap its output for literal 16-row string tables (one
`const char *` per row) per level — the data format (`Level.rows`,
`'0'`-`'8'` tile characters) is already exactly what `game.c` expects, so
hand-written maps drop in without touching any other file.

## Known simplifications

- Enemy AI is a straightforward grid-chase (horizontal pursuit + nearest
  vertical ladder bias), not the more elaborate pathfinding some Lode
  Runner clones use.
- There's no dedicated title/icon image for the EBOOT (PSP_EBOOT_TITLE
  text only), in keeping with "no external assets."
