#!/usr/bin/env python3
"""mua-nx (2026-12-04): writes the package's tomls from the ultimate base's shipped renut.toml (Katamari's
dist/switch/katamari-nx/renut.toml, read from the base, which this repo no longer carries), with Marvel: Ultimate
Alliance's settings. The method is the base's tools/make_katamari_tomls.py:

  renut.toml       the shipped settings: Renut on deko3d, every exact enhancement as the base ships it, the items measured
                   SLOWER ON THE CONSOLE off (as the base has them), logs on;
  renut_play.toml  renut.toml with the diagnostics off (render-thread diagnostics, the libnx call counter);
  renut_ab.toml    renut.toml with an in-run A/B list of 30 s halves and target 1 (a Vulkan-only key: does nothing on the
                   Switch) as the do-nothing control.
  configs/*.toml   the picture-changing options, each one key away from renut.toml, for the user to decide on.

The NRO reads mua.toml (MUA_BUILTIN_CONFIG on, the default) or renut.toml (off): copy the one wanted over mua.toml.

  python tools/make_mua_tomls.py --base-toml C:/renut-ultimate/base/dist/switch/katamari-nx/renut.toml --out dist/switch/mua-nx
"""
import argparse
import os
import re

HEADER = """# mua-nx (Marvel: Ultimate Alliance on the Switch, Renut's renderer on deko3d): {what}
# Made by tools/make_mua_tomls.py from the ultimate base's shipped renut.toml. Copy over mua.toml next to the NRO, the
# only toml it reads (renut.toml with MUA_BUILTIN_CONFIG off). Credits: reNut's renderer (masterspike52, reuse
# permitted), the ultimate base and the ports its docs/ultimate-fixes.md names, renut-nx, sa2-nx, NetherSX2_nx
# (four-core layout), battd_nx (the GPU arena), bejeweled3-nx and the zuma ports (hot functions).
"""

# Keys of Katamari's own (its hand natives, its DLC packs): not in this port.
DROP = re.compile(r'^\s*katamari_\w+\s*=.*\n?', re.M)

SHIPPED = {
    'banjo_renderer': '"renut"',
    'renut_gpu_backend': '"deko3d"',
    # The base's MSAA default (off, msaa_level 1): the game's own sample count is the user's decision.
    'banjo_renut_dynamic_resolution': 'false',
    'frame_cap': '"Off"',
    'target_refreshRate': '-1',
    'masseffect_renderer_native': 'false',
    'gpu_plugin': '""',
    # Four cores only with this port's own forwarder (none made yet): three cores until then.
    'banjo_forwarder_program_id': '""',
    'banjo_shader_misses': '"sdmc:/switch/mua-nx/shader_misses"',
}
# Step 5's player's toml: the libnx call counter feeds only the 10 s report's libnx line.
PLAY = {'banjo_renut_diag_resolve_trace': 'false', 'banjo_renut_diag_gpu_shaders': 'false',
        'banjo_renut_diag_terrain': 'false', 'switch_perf_count_calls': 'false'}
# The A/B list: until this game's census says which renderer items act on its draws, the renderer's general targets
# (the fast draw 25, pipelines by content 28, whole-buffer copies 22, the setters' touch compare 26, merged draws 33)
# with 1 (a Vulkan-only key, nothing on the Switch) as the control. 30 s halves.
AB = {'banjo_renut_ab_targets': '"25,28,22,26,33,1"', 'banjo_renut_ab_s': '30',
      'banjo_renut_dynamic_resolution': 'false'}
VERIFY = {k: 'true' for k in (
    'banjo_renut_fast_draw_verify', 'banjo_renut_resource_objects_verify', 'banjo_renut_fetch_cache_verify',
    'banjo_renut_whole_buffers_verify', 'banjo_renut_persistent_shared_verify', 'banjo_renut_chain_reuse_verify',
    'banjo_renut_snapshot_deltas_verify', 'banjo_renut_store_cards_verify', 'banjo_renut_record_extents_verify')}
VERIFY.update({'banjo_hot_guard_calls': '4000', 'banjo_hot_guard_period': '64'})
PGO = {'log_level': '"off"', 'switch_profile_stacks': 'false', 'banjo_cpu_profiler': 'false',
       'banjo_show_profiler': 'false', 'banjo_show_fps': 'false', 'banjo_stall_watch_seconds': '0',
       'renut_gpu_profile': '0.0', 'banjo_renut_diag_resolve_trace': 'false', 'banjo_renut_diag_gpu_shaders': 'false',
       'banjo_renut_diag_terrain': 'false', 'banjo_hot_guard_calls': '0', 'banjo_hot_guard_period': '0'}
# How to turn on a console profile (the report's notes): the sampler's stacks and the profiler log.
PROFILE = {'switch_profile_stacks': 'true', 'banjo_cpu_profiler': 'true'}
CONFIGS = {
    'renut_verify.toml': (VERIFY, 'every Renut verify mode on (emulator / test runs: slow; the log\'s verify lines '
                                  'must count 0 differences)'),
    'renut_pgo.toml': (PGO, 'the shipped settings with only the crash logs (a PGO build\'s toml)'),
    'renut_profile.toml': (PROFILE, 'the shipped settings with the console CPU profile on (send back the logs folder)'),
}


def apply(text, keys):
    """Sets each key: in place where the base has it at the top level, else before the first [section]."""
    first_section = re.search(r'^\[', text, re.M)
    top_end = first_section.start() if first_section else len(text)
    for k, v in keys.items():
        pat = re.compile(r'^(\s*)' + re.escape(k) + r'\s*=.*$', re.M)
        m = pat.search(text, 0, top_end)
        if m:
            text = text[:m.start()] + f'{m.group(1)}{k} = {v}' + text[m.end():]
        else:
            text = text[:top_end].rstrip('\n') + f'\n{k} = {v}\n\n' + text[top_end:]
        first_section = re.search(r'^\[', text, re.M)
        top_end = first_section.start() if first_section else len(text)
    return text


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--base-toml', required=True)
    ap.add_argument('--out', required=True)
    a = ap.parse_args()
    base = open(a.base_toml, encoding='utf-8').read()
    # The base's toml starts with Katamari's header comment lines: dropped (this file writes its own).
    base = re.sub(r'\A(#[^\n]*\n)+', '', base)
    base = base.replace('sdmc:/switch/katamari-nx/', 'sdmc:/switch/mua-nx/').replace('katamari.toml', 'mua.toml')
    base = DROP.sub('', base)
    shipped = apply(base, SHIPPED)
    os.makedirs(os.path.join(a.out, 'configs'), exist_ok=True)
    outs = {
        'renut.toml': (shipped, 'the shipped settings, with logs and diagnostics on'),
        'renut_play.toml': (apply(shipped, PLAY), 'renut.toml with the diagnostics off, for playing'),
        'renut_ab.toml': (apply(shipped, AB), 'renut.toml with an in-run A/B list, 30 s halves, target 1 as the '
                                              'do-nothing control (a Vulkan-only key: nothing on the Switch)'),
    }
    for name, (cfg, what) in CONFIGS.items():
        outs[os.path.join('configs', name)] = (apply(shipped, cfg), what)
    for name, (text, what) in outs.items():
        with open(os.path.join(a.out, name), 'w', encoding='utf-8', newline='\n') as f:
            f.write(HEADER.format(what=what) + text)
        print(name)


if __name__ == '__main__':
    main()
