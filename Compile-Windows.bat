@echo off
setlocal
cd /d "%~dp0"
echo === Freeze Shimmer : compilation locale (VST3, Windows x64) ===
where cmake >nul 2>nul || (echo CMake introuvable. Installe CMake et Visual Studio 2022 Build Tools ^(charge de travail "Developpement Desktop en C++"^). & pause & exit /b 1)
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DFETCHCONTENT_SOURCE_DIR_JUCE="%~dp0JUCE" -DFETCHCONTENT_FULLY_DISCONNECTED=ON
if errorlevel 1 (echo ECHEC de la configuration. & pause & exit /b 1)
cmake --build build --config Release --parallel
if errorlevel 1 (echo ECHEC de la compilation. & pause & exit /b 1)
if exist dist rmdir /s /q dist
mkdir dist
for /d /r build %%D in ("Freeze Shimmer.vst3") do if exist "%%D" xcopy /e /i /y "%%D" "dist\Freeze Shimmer.vst3" >nul
echo.
echo Termine : dist\Freeze Shimmer.vst3
echo Copie ce dossier dans C:\Program Files\Common Files\VST3 (ou ton dossier VST3 choisi), puis rescan dans Reaper.
pause
