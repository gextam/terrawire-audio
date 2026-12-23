@echo off
rem Builds TERRAWIRE AUDIO for 64-bit Windows as an app, VST2 and VST3, runs the tests and fills the release folder.
rem
rem   build.bat            build and test
rem   build.bat --install  also copy the plugins to where DAWs look for them (close the DAW first)
rem
rem Needs Visual Studio 2019 or newer with C++, CMake 3.22 or newer, and JUCE 8 in a JUCE folder next to this file:
rem   git clone --depth 1 --branch 8.0.15 https://github.com/juce-framework/JUCE.git
rem To use other places, set these before running it or in a file called build.local.bat:
rem   JUCE_DIR, CMAKE_EXE, TERRAWIRE_BUILD (build files), VST2_DIR (your DAW's VST2 folder), VS (a certain Visual Studio, not the newest)
setlocal
set "ROOT=%~dp0"
if exist "%ROOT%build.local.bat" call "%ROOT%build.local.bat"
if "%JUCE_DIR%"=="" set "JUCE_DIR=%ROOT%JUCE"
if "%CMAKE_EXE%"=="" set "CMAKE_EXE=cmake"
if "%TERRAWIRE_BUILD%"=="" set "TERRAWIRE_BUILD=%ROOT%build"
if not exist "%JUCE_DIR%\CMakeLists.txt" (echo JUCE not found at "%JUCE_DIR%". See the top of this file. & exit /b 1)

if "%VS%"=="" for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if "%VS%"=="" (echo Visual Studio with C++ not found. & exit /b 1)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul

set "JUCE_DIR=%JUCE_DIR:\=/%"
"%CMAKE_EXE%" -S "%ROOT%." -B "%TERRAWIRE_BUILD%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DJUCE_DIR="%JUCE_DIR%" || exit /b 1
"%CMAKE_EXE%" --build "%TERRAWIRE_BUILD%" || exit /b 1

set "MADE=%TERRAWIRE_BUILD%\Terrawire_artefacts\Release"
set "HOST=%TERRAWIRE_BUILD%\host_test_artefacts\Release\host_test.exe"
"%TERRAWIRE_BUILD%\engine_test.exe" || exit /b 1
"%TERRAWIRE_BUILD%\app_test.exe" || exit /b 1
"%HOST%" "%MADE%\VST\TERRAWIRE AUDIO.dll" || exit /b 1
"%HOST%" "%MADE%\VST3\TERRAWIRE AUDIO.vst3" || exit /b 1

if not exist "%ROOT%release" mkdir "%ROOT%release"
copy /y "%TERRAWIRE_BUILD%\TerrawireApp_artefacts\Release\TERRAWIRE AUDIO.exe" "%ROOT%release\" >nul || (echo Could not replace the app. Is it still open? & exit /b 1)
copy /y "%MADE%\VST\TERRAWIRE AUDIO.dll" "%ROOT%release\" >nul || exit /b 1
if exist "%ROOT%release\TERRAWIRE AUDIO.vst3" rmdir /s /q "%ROOT%release\TERRAWIRE AUDIO.vst3"
xcopy /e /i /q /y "%MADE%\VST3\TERRAWIRE AUDIO.vst3" "%ROOT%release\TERRAWIRE AUDIO.vst3" >nul || exit /b 1
echo Built: %ROOT%release

if /i not "%~1"=="--install" exit /b 0
if "%VST2_DIR%"=="" (echo VST2 not installed: set VST2_DIR to your DAW's VST2 folder.) else (
    copy /y "%MADE%\VST\TERRAWIRE AUDIO.dll" "%VST2_DIR%\" >nul || (echo Could not copy to "%VST2_DIR%". Is the DAW still open? & exit /b 1)
    echo Installed: "%VST2_DIR%\TERRAWIRE AUDIO.dll"
)
endlocal
