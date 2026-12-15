@echo off
rem mua-nx: configures (once) and builds the SDK's host tools (the code generator rexglue.exe) with this PC's toolchain.
rem   tools\build_host_local.bat [target]   (default target: rexglue)
call "%~dp0pc_env_local.bat" || exit /b 1
set "TGT=%1"
if "%TGT%"=="" set "TGT=rexglue"
set "HOSTDIR=%~dp0..\out\host"
if not exist "%HOSTDIR%\build.ninja" (
  cmake -S "%~dp0..\sdk" -B "%HOSTDIR%" -G Ninja -DCMAKE_BUILD_TYPE=Release %REX_CMAKE_COMPILERS% -DREXGLUE_BUILD_TESTS=OFF -DREXGLUE_USE_D3D12=ON -DREXGLUE_USE_VULKAN=OFF || exit /b 1
)
cmake --build "%HOSTDIR%" --target %TGT% -j 12
