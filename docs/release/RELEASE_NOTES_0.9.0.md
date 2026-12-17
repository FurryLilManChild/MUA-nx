# mua-nx 0.9.0

## Fixes

- Loading-screen freezes between levels (seen going into the next part of Murderworld and into Mephisto's Realm).
  The game's memory pools ask for a lock before every change, but in the shipped game that lock does nothing. On the
  Switch, the loading thread and the main thread could change the same pool at once, break it, and hang the loading
  screen. The pools now get a real lock, for every level. Saves made before the freeze are fine.

## New

- Third-person camera (experimental), in the port menu ((+) and (-) together): a camera close behind the heroes that
  you turn with the right stick, with Near, Medium and Far distances, Low, Medium and High heights, and normal or
  inverted up/down. Off by default (the game's own camera). Cutscenes always use the game's camera, and the camera
  does not stop at walls yet.

## Install or update

- **New install:** use the web installer as before (see README.md). It makes the whole package from your own disc.
- **Update from 0.8.0:** download `mua-nx-0.9.0-update.zip` from this release and unzip it to the root of your SD
  card, replacing the files. It holds only `switch/mua-nx/mua-nx.nro` and `switch/mua-nx/mua.toml`; your game files
  and shader files stay as they are. The new `mua.toml` resets the port menu's options (button layout, remapping,
  and so on) to the defaults. To keep yours, skip `mua.toml` and copy only `mua-nx.nro`.
  A Sphaira forwarder keeps working: it starts the updated NRO.

## Known issues

- Rumble is off.
- English only for now.
- Four cores only from a Sphaira forwarder, from its second start; title takeover runs on three.
- Busy scenes with many shadow-casting lights can drop below 30 fps at stock clocks.
- The third-person camera is experimental: it can pass through walls, and some areas may frame badly.

See README.md for the install steps.
