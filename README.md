<h1 align=center>mua-nx</h1>

<p align=center>Marvel: Ultimate Alliance (Gold Edition) for the Nintendo Switch: a native port of the Xbox 360 game.</p>

The game's Xbox 360 code is recompiled to native Switch code with the [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk),
and its Direct3D calls are drawn with the Renut renderer on deko3d. The port is built on ChanseyIsTheBest's
[renut_nx_ultimate_base](https://github.com/ChanseyIsTheBest/renut_nx_ultimate_base) (its README is kept as
[docs/BASE_README.md](docs/BASE_README.md)).

## Playing it

Use the web installer: **https://furrylilmanchild.github.io/mua-nx-installer/** (source:
[mua-nx-installer](https://github.com/FurryLilManChild/mua-nx-installer)). It makes the whole Switch package from your
own copy of the game, in your browser. The player's guide is [docs/release/README.md](docs/release/README.md), and this
release's notes are [docs/release/RELEASE_NOTES_0.8.0.md](docs/release/RELEASE_NOTES_0.8.0.md).

Current release: **0.8.0**. It is not 1.0 yet because the game has not been played through from start to finish on this
port.

## Building

You need your own copy of the game: this repository holds no game files and no code generated from a game. The build is
the base's: [docs/building.md](docs/building.md) (Windows with LLVM clang and the VS Build Tools for the PC build;
devkitA64, libnx and deko3d from [devkitPro](https://devkitpro.org) for the Switch; Python). Marvel: Ultimate Alliance's
own notes are [docs/mua-notes.md](docs/mua-notes.md), [docs/gold-track.md](docs/gold-track.md) and
[docs/progress-log.md](docs/progress-log.md). The release NRO is built with `-DBANJO_RENUT_RELEASE_SHADERS=ON` (no game
shader inside); the installer makes the shaders from the player's files.

| Folder | Contents |
| --- | --- |
| `app/` | The game layer (hooks, the port menu, MUA's fixes) and the Renut renderer, the shader translator, plume |
| `sdk/` | The ReXGlue SDK with the Horizon layer and the code generator changes |
| `tools/` | Code generation steps, build and test scripts, shader tools, MUA's shader records tool |
| `pgo-inplace/` | The PGO profile (counts of which code ran; no game code or data) |
| `docs/` | The documentation ([docs/README.md](docs/README.md) is the base's index) |

## Credits

- **ChanseyIsTheBest**: renut_nx_ultimate_base, katamari-nx and the ports it gathers; the web installer.
- **[Tom Clay](https://github.com/rexglue/rexglue-sdk)**: the ReXGlue SDK, built on the work of the
  **[Xenia](https://xenia.jp)** team.
- **reNut and [masterspike52](https://github.com/masterspike52/reNut)**: reNut's Direct3D-level renderer (used with its
  author's permission).
- **[StevensND](https://github.com/StevensND/nfsmw-nx)**: nfsmw-nx, the Switch layer of the SDK and much of the method.
- **[nebadasSwifty](https://github.com/nebadasSwifty/masseffect-nx)**: masseffect-nx.
- **[hedge-dev](https://github.com/hedge-dev/XenosRecomp)**: XenosRecomp; **[plume](https://github.com/renderbag/plume)**;
  **[deko3d](https://github.com/devkitPro/deko3d)** and **[uam](https://github.com/devkitPro/uam)** by fincs;
  **[devkitPro](https://devkitpro.org)** and **[switchbrew](https://github.com/switchbrew/libnx)**.
- The full list of ports and libraries is in [docs/BASE_README.md](docs/BASE_README.md) and
  [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Legal

Marvel: Ultimate Alliance is a trademark of Marvel and Activision. Not affiliated with or endorsed by Marvel, Activision,
Microsoft or Nintendo. This repository contains no game files and no code generated from a game; users must provide their
own legally obtained copy. Running homebrew requires custom firmware, which violates Nintendo's terms of service and can
get a console banned.

Source code is provided under the GPL-3.0 License (see [LICENSE](LICENSE)). The SDK keeps its BSD-3-Clause license (see
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)).
