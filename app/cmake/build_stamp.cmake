# renut-ultimate (2026-11-20, port 193): TFU-nx's tfu_build_stamp.cmake (via S4ep1-nx, github.com/FurryLilManChild/
# S4ep1-nx, GPL-3.0). Writes the build stamp header on every build (cmake -DOUT=<header> -DROOT=<repo> -DKIND=<pc|switch>
# -DNAME=<game> -P build_stamp.cmake); the file is rewritten only when its text changes, so only src/build_stamp.cpp
# recompiles then. The stamp: the game, the kind and the commit ("+changes" when the tree has uncommitted edits). TFU's
# also had the build time; left out here, so a build with nothing changed relinks nothing (the Switch LTO link takes
# minutes). It is the first line of rex_stderr.log, rex_profile.log and every crash report
# (sdk/src/ui/switch_crash_hooks.c), and the app logs it at start, so each log is tied to its NRO and ELF.
#
# mua-nx (2026-12-15, the user: "make the stamp code-only"): the commit is the last one that changed code, and
# "+changes" means uncommitted code edits. Docs, Markdown files, the NRO's icon and its version (app/nro_version.cmake)
# are left out, so changing only those keeps the stamp, and the build only repacks the NRO (no LTO link).
set(_not_code ":(exclude)docs" ":(exclude)*.md" ":(exclude)tools/switch/icon" ":(exclude)app/nro_version.cmake")
execute_process(COMMAND git -C "${ROOT}" log -1 --format=%h --abbrev=10 -- . ${_not_code}
                OUTPUT_VARIABLE _commit OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE _r1)
if(NOT _r1 EQUAL 0 OR _commit STREQUAL "")
    set(_commit "no-git")
endif()
execute_process(COMMAND git -C "${ROOT}" status --porcelain --untracked-files=no -- . ${_not_code}
                OUTPUT_VARIABLE _dirty OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT _dirty STREQUAL "")
    string(APPEND _commit "+changes")
endif()
set(_text "#define RENUT_BUILD_STAMP \"${NAME} ${KIND} build ${_commit}\"\n")
set(_old "")
if(EXISTS "${OUT}")
    file(READ "${OUT}" _old)
endif()
if(NOT _old STREQUAL _text)
    file(WRITE "${OUT}" "${_text}")
endif()
