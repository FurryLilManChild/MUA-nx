# mua-nx 0.8.0

The first release of Marvel: Ultimate Alliance (Gold Edition) for the Nintendo Switch. It is 0.8.0, not 1.0, because
the game has not yet been played through from start to finish on this port.

## Highlights

- The whole game, recompiled to native Switch code (ReXGlue), drawn with the Renut renderer on deko3d.
- 30 fps at stock clocks in most of the game, with four-core mode from a Sphaira forwarder.
- A web installer that makes the package from your own disc, game shaders included: the release carries no game
  data.
- Shaders compiled ahead: the installer compiles every shader variant recorded in console play, so the game starts
  without compile stutters in the places tested.
- Port menu ((+) and (-) together): per-light shadow toggles, FPS counter, button layout and remapping, Joy-Con
  sideways play, experimental LSFG frame generation, menu look.

## Shadows

Each of the up to four shadow-casting lights in a scene has its own toggle, all on by default. If you hit a busy area,
try turning some shadows off. Play with the shadow toggles to find what you like in that level.

## Known issues

- Rumble is off.
- English only for now.
- Four cores only from a Sphaira forwarder, from its second start; title takeover runs on three.
- Busy scenes with many shadow-casting lights can drop below 30 fps at stock clocks.

See README.md for the install steps.
