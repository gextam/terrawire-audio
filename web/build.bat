@echo off
rem Builds the browser version into release\web: a folder of files that any web server can hand out as they are.
rem Browsers give the microphone only to pages from https addresses, or from localhost to try things out.
rem
rem Needs Emscripten 4 or newer, https://emscripten.org. Set EMSDK to its folder, here or in build.local.bat next to build.bat.
setlocal
set "WEB=%~dp0"
pushd "%WEB%.."
if exist "%CD%\build.local.bat" call "%CD%\build.local.bat"
rem Started from Git Bash, it would speak to that shell instead of this one
set "MSYSTEM="
if exist "%EMSDK%\emsdk_env.bat" call "%EMSDK%\emsdk_env.bat" >nul 2>nul
where emcc >nul 2>nul || (echo Emscripten not found. See the top of this file. & popd & exit /b 1)
if "%TERRAWIRE_WEB_BUILD%"=="" set "TERRAWIRE_WEB_BUILD=%CD%\build\web"
if not exist "%TERRAWIRE_WEB_BUILD%" mkdir "%TERRAWIRE_WEB_BUILD%"
if not exist release\web mkdir release\web

set "NOISE=third_party/rnnoise/src"
set "FIND=-Iengine -Iapp -Ithird_party/rnnoise/include -Ithird_party/rnnoise/src"
set "FAST=-O3 -msimd128 -msse4.1"
set "BARE=-fno-exceptions --no-entry -sSTANDALONE_WASM -sFILESYSTEM=0 -sMALLOC=emmalloc -sSTACK_SIZE=1MB"

rem RNNoise names a type of newer processors that is not used here, hence __m256i
call emcc -r %FAST% -w -D__m256i=__m128i %FIND% %NOISE%/celt_lpc.c %NOISE%/denoise.c %NOISE%/kiss_fft.c %NOISE%/nnet.c %NOISE%/nnet_default.c ^
    %NOISE%/parse_lpcnet_weights.c %NOISE%/pitch.c %NOISE%/rnn.c %NOISE%/rnnoise_data.c %NOISE%/rnnoise_tables.c -o "%TERRAWIRE_WEB_BUILD%\rnnoise.o" || goto failed
call em++ -std=c++17 %FAST% -fno-rtti %FIND% web/studio.cpp engine/Glitch.cpp engine/PitchShifter.cpp engine/PitchTracker.cpp engine/Reverb.cpp engine/Robot.cpp ^
    engine/VoiceEngine.cpp app/Level.cpp app/NoiseFilter.cpp app/Room.cpp "%TERRAWIRE_WEB_BUILD%\rnnoise.o" %BARE% -sINITIAL_MEMORY=32MB -o release/web/studio.wasm || goto failed
call em++ -std=c++17 %FAST% -fno-rtti %FIND% web/speaker.cpp app/ClockBridge.cpp %BARE% -sINITIAL_MEMORY=4MB -o release/web/speaker.wasm || goto failed

for %%f in (index.html style.css main.js front.js dots.js sound.js worker.js worklet.js engine.js deck.jpg icon.png preview.jpg .htaccess THIRD-PARTY.txt) do copy /y "web\%%f" release\web\ >nul || goto failed
for %%f in (panel.jpg NationalPark-Bold.ttf NationalPark-Regular.ttf NationalPark-OFL.txt) do copy /y "assets\%%f" release\web\ >nul || goto failed
copy /y LICENSE release\web\LICENSE.txt >nul || goto failed
echo Built: %CD%\release\web
popd
exit /b 0

:failed
echo Failed.
popd
exit /b 1
