# Syncing with renut_nx_ultimate_base

The base commit this port's code last took everything from, for `tools/ult_port_sync.py`.

| Date | Base commit | Ports | Branch |
| --- | --- | --- | --- |
| 2026-12-04 | f78a0420 | up to 545 (start: files only, no history, commit 4b4c2779) | main |
| 2026-12-13 | c6a1beaa | 546-757 (39 base commits) | gold-base757 |

## How the 2026-12-13 sync was done

- `tools/ult_port_sync.py` with a PORTS.json listing all 39 commits: its `--range` reads only "Port N:" subjects and
  misses the base's batch commits ("Ports N-M:"). Result: 490 merged, 345 copied, 7 conflicts in 6 files (by hand),
  16 per-XDK Direct3D hook changes (three-way merged onto this port's files; 13 clean, 2 by hand).
- Skipped by the tool, as the base's rebasing prompt says: Katamari's own lists (indirect promotions, hot edges and
  functions, localized lists, the memory predictor's prefetch_ahead.txt and silent_stores.txt), PGO profiles, tomls.
- Per-game work after the sync:
  - app/src/mua_keys.cpp stands in for the base's katamari_keys.cpp: take that file's changes by hand (this time
    ports 698 and 742: renut_limiter_spin_hint and g_renut_lsfg_hold_fps).
  - Device offsets new in the sync: grep the merged diff for `constexpr u32 k...Offset = <number>` and check each
    against d3d_native.h (this time kTextureFetchDeviceOffset, 0x480 -> 0x400).
  - Rebuild the host uam tool (out/deko3d_tools/uam-build) from this worktree's app/thirdparty/uam when its
    PATCHES.md changed.
  - Game-code batch 1 from this port's console PGO profile: tools/pgo_hot_edges.py, tools/hot_layout.py
    --make-list-pgo, tools/switch_hot_bulk.py --merge, then post_codegen again.
- Still open: the memory predictor's rules (docs in the base: memory-predictor.md) and the PC census runs.
