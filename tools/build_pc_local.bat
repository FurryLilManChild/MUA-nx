@echo off
rem mua-nx: tools\build_pc.bat with this PC's toolchain (tools\pc_env_local.bat) and Python 3.13 for the post-codegen
rem passes (the base's tools use 3.12+ syntax; this PC's default Python is 3.11).
rem Usage: tools\build_pc_local.bat [extra cmake --build args]
rem   BUILD_DIR (env) defaults to app\out\pc; RENUT (env) = ON builds Renut's renderer in (BANJO_RENUT_RENDERER).
call "%~dp0pc_env_local.bat" || exit /b 1
set "PY313=%USERPROFILE%\AppData\Local\Programs\Python\Python313\python.exe"
set "ROOT=%~dp0.."
if "%BUILD_DIR%"=="" set "BUILD_DIR=%ROOT%\app\out\pc"
if "%REXSDK_DIR%"=="" set "REXSDK_DIR=%ROOT%\sdk"
if "%RENUT%"=="" set "RENUT=OFF"
if not exist "%ROOT%\app\generated\rexglue.cmake" (
  echo build_pc_local: no app\generated\rexglue.cmake: running the code generator and post_codegen first
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0codegen.ps1" || exit /b 1
  "%PY313%" "%~dp0post_codegen.py" || exit /b 1
)
if not exist "%BUILD_DIR%\CMakeCache.txt" (
  cmake -S "%ROOT%\app" -B "%BUILD_DIR%" -G Ninja -DCMAKE_BUILD_TYPE=Release %REX_CMAKE_COMPILERS% -DREXGLUE_ENABLE_TRACY=OFF -DREXGLUE_USE_D3D12=ON -DREXGLUE_USE_VULKAN=ON "-DREXSDK_DIR=%REXSDK_DIR%" -DBANJO_RENUT_RENDERER=%RENUT% || exit /b 1
)
cmake --build "%BUILD_DIR%" -j 12 %*
