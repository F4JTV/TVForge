@echo off
rem ===========================================================================
rem  TVForge - Windows build: application, installer and portable zip
rem
rem  Run from the "x64 Native Tools Command Prompt for VS" (2022 or 2026), in
rem  this folder:
rem      build_windows.bat [Qt folder]
rem  Qt folder: the MSVC 64-bit kit of the Qt installer, for example
rem      C:\Qt\6.8.3\msvc2022_64   (default: newest C:\Qt\6.*\msvc2022_64)
rem
rem  Needs: Visual Studio 2022 or 2026, or its Build Tools (C++ desktop
rem  workload, with CMake, Ninja and vcpkg), Qt 6.5+ for MSVC 2022,
rem  vcpkg (VCPKG_ROOT; the copy shipped with Visual Studio works), and for
rem  the installer Inno Setup 6.3+. FFmpeg, FFTW, libusb and pthreads are
rem  built by vcpkg from vcpkg.json (long the first time, then taken from the
rem  vcpkg cache).
rem
rem  Output in dist\:
rem      TVForge\                          the program, ready to run
rem      TVForge-<version>-win64-setup.exe installer
rem      TVForge-<version>-win64-portable.zip
rem ===========================================================================
setlocal EnableExtensions EnableDelayedExpansion
cd /d "%~dp0"

for /f "tokens=3" %%v in ('findstr /r /c:"^project(TVForge VERSION" CMakeLists.txt') do set VERSION=%%v
if "%VERSION%"=="" set VERSION=0.0.0
echo TVForge %VERSION%

rem --- tools ------------------------------------------------------------------
where cl >nul 2>nul
if errorlevel 1 (
    echo ERROR: cl.exe not found. Open the "x64 Native Tools Command Prompt for VS".
    exit /b 1
)
where cmake >nul 2>nul || (echo ERROR: cmake not found & exit /b 1)
where ninja >nul 2>nul || (echo ERROR: ninja not found ^(part of the VS C++ CMake tools^) & exit /b 1)

if not "%~1"=="" set "QTDIR=%~1"
if "%QTDIR%"=="" (
    for /d %%d in (C:\Qt\6.*) do if exist "%%d\msvc2022_64\bin\windeployqt.exe" set "QTDIR=%%d\msvc2022_64"
)
if not exist "%QTDIR%\bin\windeployqt.exe" (
    echo ERROR: Qt for MSVC 2022 64-bit not found. Pass its folder, e.g. C:\Qt\6.8.3\msvc2022_64
    exit /b 1
)
echo Qt:    %QTDIR%

if "%VCPKG_ROOT%"=="" if exist "%USERPROFILE%\vcpkg\vcpkg.exe" set "VCPKG_ROOT=%USERPROFILE%\vcpkg"
if "%VCPKG_ROOT%"=="" if exist "C:\vcpkg\vcpkg.exe" set "VCPKG_ROOT=C:\vcpkg"
if not exist "%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake" (
    echo ERROR: vcpkg not found. Install it ^(git clone https://github.com/microsoft/vcpkg ^&^& vcpkg\bootstrap-vcpkg.bat^)
    echo        and set VCPKG_ROOT, or add the vcpkg component of Visual Studio.
    exit /b 1
)
echo vcpkg: %VCPKG_ROOT%

set "BUILD=build-win"
rem Release libraries only: TVForge never uses the debug ones, and they would
rem double the vcpkg build time
set "TRIPLET=x64-windows-release"
set "DIST=dist\TVForge"

rem --- configure and build ------------------------------------------------------
rem A first configuration that failed leaves an incomplete cache behind
if not exist "%BUILD%\build.ninja" if exist "%BUILD%\CMakeCache.txt" del /q "%BUILD%\CMakeCache.txt"
cmake -S . -B "%BUILD%" -G Ninja -DCMAKE_BUILD_TYPE=Release ^
    -DCMAKE_TOOLCHAIN_FILE="%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake" ^
    -DVCPKG_TARGET_TRIPLET=%TRIPLET% -DVCPKG_HOST_TRIPLET=%TRIPLET% ^
    -DCMAKE_PREFIX_PATH="%QTDIR%"
if errorlevel 1 goto :failed
rem With -k 0 an error does not stop the other files. The second run only has the
rem failed files left to do: its log holds all the errors, and nothing else.
set "ERRORLOG="
cmake --build "%BUILD%" --parallel -- -k 0
if errorlevel 1 (
    echo.
    echo Errors found: writing all of them to %BUILD%\errors.log ...
    cmake --build "%BUILD%" --parallel -- -k 0 > "%BUILD%\errors.log" 2>&1
    if errorlevel 1 (
        set "ERRORLOG=%BUILD%\errors.log"
        goto :failed
    )
)

rem --- deploy -------------------------------------------------------------------
if exist dist rmdir /s /q dist
cmake --install "%BUILD%" --prefix "%DIST%"
if errorlevel 1 goto :failed
rem FFmpeg, FFTW, libusb, pthreads DLLs (vcpkg manifest install folder)
copy /y "%BUILD%\vcpkg_installed\%TRIPLET%\bin\*.dll" "%DIST%\" >nul
if exist "%BUILD%\*.dll" copy /y "%BUILD%\*.dll" "%DIST%\" >nul
"%QTDIR%\bin\windeployqt.exe" --release --qmldir "%CD%\qml" --no-translations ^
    --no-system-d3d-compiler --no-opengl-sw "%DIST%\tvforge.exe"
if errorlevel 1 goto :failed
rem Visual C++ runtime next to the program (no separate redistributable needed)
if defined VCToolsRedistDir (
    for /d %%d in ("%VCToolsRedistDir%x64\Microsoft.VC*.CRT") do copy /y "%%d\*.dll" "%DIST%\" >nul
)

rem --- portable zip ---------------------------------------------------------------
set "PORT=dist\portable\TVForge"
xcopy /e /i /q /y "%DIST%" "%PORT%" >nul
(
    echo TVForge portable mode
    echo.
    echo Because this file is here, TVForge keeps its settings in TVForge.ini
    echo and its data in the "data" folder next to tvforge.exe, and writes
    echo nothing to the registry. Delete this file to use the normal settings.
) > "%PORT%\portable.txt"
powershell -NoProfile -Command "Compress-Archive -Force -Path 'dist\portable\TVForge' -DestinationPath 'dist\TVForge-%VERSION%-win64-portable.zip'"
if errorlevel 1 goto :failed
rmdir /s /q dist\portable

rem --- installer (Inno Setup) -------------------------------------------------------
set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%ProgramFiles%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" (
    echo WARNING: Inno Setup 6 not found: no installer made ^(https://jrsoftware.org/isinfo.php^)
    goto :done
)
"%ISCC%" /Q /DMyAppVersion=%VERSION% "/DSourceDir=%CD%\%DIST%" "/O%CD%\dist" packaging\windows\tvforge.iss
if errorlevel 1 goto :failed

:done
echo.
echo Done:
dir /b dist
exit /b 0

:failed
echo.
echo BUILD FAILED
if defined ERRORLOG echo All the errors are in !CD!\!ERRORLOG!
if not exist "%BUILD%\build.ninja" if exist "%BUILD%\vcpkg-manifest-install.log" (
    echo If vcpkg reported the error above, the details are in
    echo     !CD!\!BUILD!\vcpkg-manifest-install.log
)
exit /b 1
