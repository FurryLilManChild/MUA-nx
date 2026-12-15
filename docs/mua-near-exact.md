# mua-nx: the not-exact census (step 1's census run and step 7's switches)

Every switch below is off, as in the base, until this game's own census clears it. The census is a PC run of the
scenes this port measures (tools/cg13_census.ps1 with the input script, in gameplay), the "[census]" lines every 10 s.

**The census run (2026-12-04 12:11-12:18): `tools/cg13_census.ps1 -Seconds 420 -Sticks 180 -Extra
"--gpu_plugin=xenos"`** with the menu script (START, then A every 5 s to 170 s) and X every 3 s from 185 s: the title,
the opening scene and the first level's controllable play (log out/pc_runs/cg13_census, the console summary
out/cg13_census_console.txt). Coverage: one level's opening, about 4 minutes of play, so the verdicts hold for that
and are re-checked as more of the game runs.

Caveat on the windows: the log keeps only the run's last ~50 s (the emulated GPU's 9,000+ "invalid fetch constant"
warnings push it past its size limit, and the start is dropped), so the per-window lines are 5 windows of 10 s. The
**cumulative** lines (marked so in the log) cover the whole 420 s, and the verdicts below are from those.

| Item | Key / option | Census line | Counts (whole run, cumulative) | Sites | Verdict | State |
| --- | --- | --- | --- | --- | --- | --- |
| CG-13: one flush mode on the Switch | CMake BLUR_FPCR_ONE_MODE (ON on the Switch) | "[census] CG-13", "denormal sites" | 0 regions with a denormal in each of the 5 windows; about 1,140 flush-mode switches a second | 22 sites, 20 of them banjo::FormsSelfCheck's own (deliberate); 2 vector ops once each (vmaddfp in sub_82495790, vmulfp128 in sub_8264F350): vector results, not the scalar ones CG-13 changes (`tools/census_sites.py --denormal`) | **keep ON** | ON (Switch) |
| a. near-exact #1 sNaN at float copy stores | BLUR_NEAR_EXACT | "[census] near-exact" | 0 | - | clear | off (no Switch build yet) |
| a. near-exact #2 NaN into float-to-int | BLUR_NEAR_EXACT | same | 0 | - | clear | off (no Switch build yet) |
| a. near-exact #17 divide by zero, INT_MIN/-1 | BLUR_NEAR_EXACT | same | 0, 0, 0 | - | clear | off (no Switch build yet) |
| a. near-exact #5 compares copying XER[SO] | BLUR_NEAR_EXACT | same | 0 | - | clear | off (no Switch build yet) |
| a. near-exact #41 float compares with a NaN | BLUR_NEAR_EXACT | same | 0 | - | clear | off (no Switch build yet) |
| a. near-exact #42 vector max/min lanes | BLUR_NEAR_EXACT | same | **476,732 of 2,206,884** with a differing lane | - | **keeps it off** (BLUR_NX_SKIP it if BLUR_NEAR_EXACT goes on) | off |
| a. #3 / #4 FPSCR | (context) | same | 164,272 writes, 0 changing the mode, 0 to a mode other than nearest; 164,272 reads | - | the game never leaves round-to-nearest | - |
| b. r1 kept by every function | BLUR_NX_R1_ASSUME=1 | "[verify] r1 mirror" | not measured | - | pending (guard build) | off |
| c. reloads after real calls left out | BLUR_LOCALIZE_ABI_TRUST=1 | guard race | not measured | - | pending (setjmp / longjmp exist: 0x8282F430 / 0x8282F320) | off |
| d. stack-frame elisions | BANJO_GEN_*_ELIDE, SASRT_HOT_LR_ELIDE | "[census] ssasr stale" (SSASR_STALE_CENSUS build) | 0 / 0 in this build, which elides nothing (not a measurement) | - | pending (needs the census build with the elisions on) | off |
| e. loose loop barriers | SSASR_NON_EXACT / REX_SSASR_LOOSE_BARRIERS | find_self_loops.py | not measured | - | pending | off |
| f. NaN signs, loose stack forwarding | REX_SSASR_NAN_SIGN_FREE, REX_SSASR_FWD_LOOSE | guard race PC + ARM | not measured | - | pending | off |
| g. relaxed floats | SSASR_RELAXED_FLOATS | "[census] ssasr non-exact" | 12 single ops of 7,875,108 with an input that is not a single; the relaxed result differs in 0 of them | - | the user's decision (it can change the picture); the count says it would change nothing in this run | off |
| h. float copies' denormal flush | REX_SSASR_PURE_FLUSH | "denormal singles through float copies" | **3,240** | - | **keeps it off** (not 0) | off |
| i. LiveOut trimming | (poison race) | banjo_hot_poison_dead | not measured | - | pending | as base |
| j. call reloads forwarded | SSASR_CALL_RELOADS=1 | REX_STACK_FWD_VERIFY | not measured | - | pending | off |
| j. submit worker | ssasr_submit_worker | snapshot verify | not measured | - | console A/B | off |
| j. setter log | ssasr_setter_log | - | not measured | - | console A/B | off |
| j. draw runs | ssasr_draw_runs | - | not measured | - | test first | off |
| j. tag narrowing | ssasr_tags_narrow | "N18 census" | not measured | - | pending | off |
| k. handle lookups striped | kernel_handle_lookup_striped | "[census] runtime calls" | 2,809 a second, 1 found the lock taken | - | **census fine** (any contended); turn on after a clean check run with it on (PC, then Ryujinx) | off (check run pending) |
| k. critical sections on a futex | kernel_critsec_direct_futex | "[census] threading" | 61 waits a second | - | under about 100: stays off | off |
| k. mutant fast path | thread_mutant_acquire_fast | same | 0 waits | - | stays off | off |
| k. PulseEvent exact | thread_event_pulse_exact | same | PulseEvent 0, SignalObjectAndWait on an event 0 | - | stays off | off |
| l. merged vector loads | THEFT4_HOT_MERGED_LOADS (ON) | "[hot] merged loads" | not measured | - | no machine copies yet (no profile) | ON, nothing to merge |

## Calling convention (step 2), first read

`tools/cc_entry_census.py` and `tools/cc_exit_census.py` on the generated tree (see docs/mua-notes.md, "Calling
convention"): entry none; exit 7 indirect call sites read a register the model calls dead (r0 x6 in sub_8247F7A8 and
sub_82686098, r6 in sub_8269D7D0). **All 7 are value-independent** (2026-12-04): the six are `twi 31,r0,22`, which
traps whatever r0 holds, and the r6 read is reached from a call only through the reload `lwz r6,84(r1)` at
0x8269D8C8. So the machine copies' liveness holds at every site found.
