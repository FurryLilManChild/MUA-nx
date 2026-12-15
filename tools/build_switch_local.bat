@echo off
rem mua-nx (2026-12-04): tools\build_switch.bat for this PC. The base's names VS 18 Build Tools, C:\Python314 and a Mesa
rem SDK folder this PC lacks. Here: VS 2022 Build Tools' environment (tools\pc_env_local.bat: CMake, Ninja, Python
rem 3.13), and the Mesa stand-in out\nvk_standin (only include\: the Vulkan headers of app\thirdparty\plume's
rem contrib\Vulkan-Headers). The Switch build links no Vulkan driver (REXGLUE_SWITCH_NVK OFF, the default: deko3d only),
rem so no libvulkan.a is needed; plume only adds the folder's include\ to its search path.
rem   tools\build_switch_local.bat [extra cmake --build args]    (JOBS, BUILD_DIR, CMAKE_EXTRA as build_switch.bat)
call "%~dp0pc_env_local.bat" || exit /b 1
set "DEVKITPRO=C:/devkitPro"
set "ROOT=%~dp0.."
set "NVK_SDK=%ROOT%\out\nvk_standin"
if not exist "%NVK_SDK%\include\vulkan\vulkan_vi.h" (
  xcopy /e /i /q /y "%ROOT%\app\thirdparty\plume\contrib\Vulkan-Headers\include" "%NVK_SDK%\include" >nul || exit /b 1
)
if "%BUILD_DIR%"=="" set "BUILD_DIR=%ROOT%\app\out\switch"
if "%JOBS%"=="" set "JOBS=10"
set "PYEXE=%LOCALAPPDATA%\Programs\Python\Python313\python.exe"
set "PYEXE=%PYEXE:\=/%"
rem build.ninja, not CMakeCache.txt: a configure that stopped leaves a cache and no build file.
if not exist "%BUILD_DIR%\build.ninja" (
  cmake -S "%ROOT%\app" -B "%BUILD_DIR%" -G Ninja -DCMAKE_BUILD_TYPE=Release ^
    "-DCMAKE_TOOLCHAIN_FILE=%ROOT%\tools\switch\cmake\switch-devkitA64.cmake" ^
    "-DREXSDK_DIR=%ROOT%\sdk" "-DREXGLUE_SWITCH_NVK_SDK=%NVK_SDK%" ^
    "-DPYTHON_EXECUTABLE=%PYEXE%" "-DPython3_EXECUTABLE=%PYEXE%" %CMAKE_EXTRA% || exit /b 1
)
cmake --build "%BUILD_DIR%" -j %JOBS% %*
