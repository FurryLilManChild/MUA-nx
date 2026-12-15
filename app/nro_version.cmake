# mua-nx (2026-12-15): the NRO's version, shown by the homebrew menu (the NACP), kept apart from CMakeLists.txt so that
# changing it leaves the build stamp alone (cmake/build_stamp.cmake leaves this file out): a version change repacks the
# NRO without the LTO link. The user: the game is 0.8.0 (not 1.0 until it is played through start to finish).
set(RENUT_NRO_VERSION "0.8.0")
