@echo off
rem mua-nx: this PC's host toolchain (the base's tools\pc_env.bat names the base author's paths, which this PC lacks).
rem Taken from the paths C:\TFU-nx-ult's working out\host and out\pc caches used on this PC (2026-12-03):
rem   - MSVC headers/libs + Windows SDK from VS 2022 Build Tools (vcvars64)
rem   - CMake from C:\Program Files\CMake (never the MSYS2 cmake: it mangles Windows paths)
rem   - Ninja from WinGet, LLVM clang from C:\Program Files\LLVM; Python 3.13 (the base's tools use 3.12+ syntax; the host SDK build was configured with 3.11, which its own steps accept)
rem Usage: call tools\pc_env_local.bat, then run cmake with %REX_CMAKE_COMPILERS%.
set "VSROOT=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools"
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "PATH=C:\Program Files\CMake\bin;%USERPROFILE%\AppData\Local\Microsoft\WinGet\Packages\Ninja-build.Ninja_Microsoft.Winget.Source_8wekyb3d8bbwe;C:\Program Files\LLVM\bin;%USERPROFILE%\AppData\Local\Programs\Python\Python313;%PATH%"
set "LLVM_BIN=C:/Program Files/LLVM/bin"
set REX_CMAKE_COMPILERS=-DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_LINKER_TYPE=LLD "-DCMAKE_C_FLAGS=-march=x86-64-v2" "-DCMAKE_CXX_FLAGS=-march=x86-64-v2" -DPYTHON_EXECUTABLE=%USERPROFILE:\=/%/AppData/Local/Programs/Python/Python313/python.exe -DPython3_EXECUTABLE=%USERPROFILE:\=/%/AppData/Local/Programs/Python/Python313/python.exe
rem The code generator writes the loaded game image here. Game data: never committed or distributed.
set "REXGLUE_DUMP_IMAGE=%~dp0..\out\renut_image.bin"
