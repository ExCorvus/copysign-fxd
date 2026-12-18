@echo off
rem Builds fxd's checks in build\ and runs them, outside the game.
rem   windows_check.exe: the whole package against Windows' own DXIL, with Microsoft's tools of the Windows SDK only
rem     (no card, no game data). Run with "build.cmd windows"; it is also what runs when no check is named.
rem   head_check.exe: module_head_fxd on a module written in the check, run on the card. Run with "build.cmd head".
rem   arith_check.exe: xbox_arithmetic_fxd on modules written in the check (no game data), run on the card and
rem     compared with AMD's definitions of the instructions. Run with "build.cmd arith".
rem   lane_check.exe: xbox_lane_fxd on modules written in the check (no game data), run on the card in each lane form
rem     and compared with AMD's definitions of the instructions. Run with "build.cmd lanecheck".
rem   memory_check.exe: xbox_memory_fxd the same way, on a buffer that plays the program's memory. Run with
rem     "build.cmd memcheck".
rem   typed_check.exe: xbox_typed_fxd the same way, on a raw view of bytes. Run with "build.cmd typedcheck".
rem   The card checks need the runtime of Microsoft's DirectX 12 Agility SDK, in a folder named by WHIWHI_AGILITY_DIR.
setlocal
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
set "OUT=%~dp0build"
if not exist "%OUT%" mkdir "%OUT%"
set "FLAGS=/nologo /EHsc /O2 /std:c++17 /W4 /utf-8 /I"%~dp0." /I"%~dp0tests""
cl %FLAGS% "%~dp0fxd_text.cpp" "%~dp0llvm_copysign_fxd.cpp" "%~dp0module_head_fxd.cpp" "%~dp0xbox_arithmetic_fxd.cpp" "%~dp0xbox_lane_fxd.cpp" "%~dp0xbox_memory_fxd.cpp" "%~dp0xbox_typed_fxd.cpp" "%~dp0tests\windows_check.cpp" /Fo"%OUT%\\" /Fe"%OUT%\windows_check.exe" ole32.lib
if errorlevel 1 exit /b 1
if "%~1"=="" goto windows
if /i "%~1"=="windows" goto windows
if not defined WHIWHI_AGILITY_DIR (
    echo set WHIWHI_AGILITY_DIR to the folder that holds the Agility SDK's D3D12Core.dll
    exit /b 1
)
if not exist "%OUT%\D3D12" mkdir "%OUT%\D3D12"
copy /y "%WHIWHI_AGILITY_DIR%\D3D12Core.dll" "%OUT%\D3D12\" >nul
if errorlevel 1 (
    echo the Agility SDK's runtime is not in %WHIWHI_AGILITY_DIR%
    exit /b 1
)
cl %FLAGS% "%~dp0module_head_fxd.cpp" "%~dp0tests\head_check.cpp" /Fo"%OUT%\\" /Fe"%OUT%\head_check.exe" ole32.lib
if errorlevel 1 exit /b 1
cl %FLAGS% "%~dp0fxd_text.cpp" "%~dp0module_head_fxd.cpp" "%~dp0xbox_arithmetic_fxd.cpp" "%~dp0tests\arith_check.cpp" /Fo"%OUT%\\" /Fe"%OUT%\arith_check.exe" ole32.lib
if errorlevel 1 exit /b 1
cl %FLAGS% "%~dp0fxd_text.cpp" "%~dp0module_head_fxd.cpp" "%~dp0xbox_arithmetic_fxd.cpp" "%~dp0xbox_lane_fxd.cpp" "%~dp0tests\lane_check.cpp" /Fo"%OUT%\\" /Fe"%OUT%\lane_check.exe" ole32.lib
if errorlevel 1 exit /b 1
cl %FLAGS% "%~dp0fxd_text.cpp" "%~dp0module_head_fxd.cpp" "%~dp0xbox_arithmetic_fxd.cpp" "%~dp0xbox_lane_fxd.cpp" "%~dp0xbox_memory_fxd.cpp" "%~dp0tests\memory_check.cpp" /Fo"%OUT%\\" /Fe"%OUT%\memory_check.exe" ole32.lib
if errorlevel 1 exit /b 1
cl %FLAGS% "%~dp0fxd_text.cpp" "%~dp0module_head_fxd.cpp" "%~dp0xbox_typed_fxd.cpp" "%~dp0tests\typed_check.cpp" /Fo"%OUT%\\" /Fe"%OUT%\typed_check.exe" ole32.lib
if errorlevel 1 exit /b 1
if /i "%~1"=="head" (
    "%OUT%\head_check.exe"
) else if /i "%~1"=="arith" (
    "%OUT%\arith_check.exe"
) else if /i "%~1"=="memcheck" (
    "%OUT%\memory_check.exe"
) else if /i "%~1"=="lanecheck" (
    "%OUT%\lane_check.exe"
) else if /i "%~1"=="typedcheck" (
    "%OUT%\typed_check.exe"
) else if /i "%~1"=="only" (
    rem built, nothing run
)
endlocal & exit /b %errorlevel%
:windows
"%OUT%\windows_check.exe"
endlocal & exit /b %errorlevel%
