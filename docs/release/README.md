# Marvel: Ultimate Alliance for Nintendo Switch (mua-nx) 0.9.0

A homebrew port of the Xbox 360 game Marvel: Ultimate Alliance (Gold Edition) to the Nintendo Switch, made with
ReXGlue static recompilation and the Renut renderer on deko3d (the renut_nx_ultimate_base). It runs at 30 fps at
stock clocks in most of the game.

No game files are included. You need your own copy of the Xbox 360 Gold Edition disc. The web installer makes the
whole Switch package from it on your own computer, in your browser, including the game's shaders.

## What you need

- A Switch that runs custom firmware (Atmosphere).
- Your own Xbox 360 disc of Marvel: Ultimate Alliance Gold Edition, as an `.iso` or the folder it was extracted to
  (with `default.xex`, `z/assetsfb.zip`, `muadlc_titleupdate.zip` and `muadlc_content.zip`).
- About 6 GB free on the SD card.
- A desktop browser for the installer (Chrome or Edge recommended).

## Install

1. Open the installer page (link on the release page) and choose your disc image or game folder.
2. Let it check your copy and build the package. It makes the shaders from your files, then writes a zip.
3. Unzip it to the root of your SD card. You get `switch/mua-nx/` with `mua-nx.nro`, the shader files and
   `game_root/` (the game's files).
4. Recommended: make a home-menu forwarder for `switch/mua-nx/mua-nx.nro` with Sphaira and start the game from it.
   The first start writes the forwarder's four-core setting (an NPDM in `atmosphere/contents/<its id>/exefs/`); from
   the second start on, the game runs on four CPU cores, which it needs to hold 30 fps in busy scenes.
5. Or start it from the Homebrew Menu through title takeover (hold R while opening any installed game, then choose
   mua-nx). It runs on three cores that way. Starting it from the Album gives the game too little memory.

At the first start the port writes its settings file, `switch/mua-nx/mua.toml`.

## Update from an earlier version

If you already have mua-nx installed, you do not need the installer again. Download the release's
`mua-nx-<version>-update.zip` and unzip it to the root of your SD card, replacing the files. It holds only
`switch/mua-nx/mua-nx.nro` and `switch/mua-nx/mua.toml`; your game files and shader files stay. The new `mua.toml`
resets the port menu's options to the defaults: to keep yours, copy only `mua-nx.nro`.

## The port menu

Press (+) and (-) together in game to open it. Changes apply at once; "Save and close" keeps them.

- **Shadow light 1 to 4**: each of the up to four lights that cast shadows in the scene you are in, on or off. All
  are on by default (the game's own picture). The label shows the light's colour and whether it is in view. The game
  picks and orders these lights itself as you move, so the same row can be a different light in another spot or
  level.
- **FPS counter**, button layout (Xbox or Nintendo), Joy-Con sideways play, button remapping, the menu's colour, font
  and background.
- **Frame generation (LSFG)**: experimental, see below.
- **Third-person camera**: experimental. A camera close behind the heroes that you turn with the right stick, with its
  distance, height and up/down direction. Off by default (the game's own camera). Cutscenes always use the game's
  camera, and it does not stop at walls yet.

### Shadows and performance

Shadows are the biggest cost in busy scenes. If you hit a busy area where the frame rate drops, try turning some
shadows off. Play with the shadow toggles to find what you like in that level: some lights matter a lot to the look of
a scene and others barely show.

## Frame generation (experimental)

The port can use Lossless Scaling's frame generation (LSFG, through blacklight_reswitch's work). It needs your own
copy of Lossless Scaling (Steam): its shaders are prepared on your PC from your own `Lossless.dll` and copied to
`config/lsfg/Cache/Deko3D/` on the SD card (the `Performance` and `Quality` folders). The port never includes them.
It is off by default.

## Known issues

- Rumble is off: the game's rumble reaches the controller but is not felt yet.
- English only for now (the port menu and the game).
- Four cores only from a Sphaira forwarder, and only from its second start (see Install): through title takeover the
  game has three cores and busy scenes run slower.
- Busy scenes with many shadow-casting lights can drop below 30 fps at stock clocks (see "Shadows and performance").

## Credits and licences

The recompiler (ReXGlue), the SDK and the Switch layer, the Renut renderer (reNut by masterspike52, through banjo-nx,
sa2-nx and the renut_nx_ultimate_base), the shader translator (XenosRecomp by hedge-dev), plume, uam and deko3d
(devkitPro), and the web installer (renut_nx_ultimate_installer). See the source repository for each project's
licence and NOTICES.

Marvel: Ultimate Alliance is a trademark of Marvel and Activision. This project is not affiliated with or endorsed by
Marvel, Activision, Microsoft or Nintendo. Running homebrew requires custom firmware, which violates Nintendo's terms
of service.
