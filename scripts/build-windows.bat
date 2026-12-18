@echo off
setlocal
cd /d "%~dp0.."

where cmake >nul 2>nul
if errorlevel 1 (
    echo CMake wurde nicht gefunden. Bitte CMake installieren und zum PATH hinzufuegen.
    pause
    exit /b 1
)

cmake -S . -B build-windows -G "Visual Studio 17 2022" -A x64
if errorlevel 1 (
    echo Konfiguration fehlgeschlagen.
    pause
    exit /b 1
)

cmake --build build-windows --config Release --parallel
if errorlevel 1 (
    echo Build fehlgeschlagen.
    pause
    exit /b 1
)

echo.
echo Fertig: build-windows\PulseScope_artefacts\Release\VST3\PulseScope.vst3
echo Kopiere den Ordner PulseScope.vst3 nach C:\Program Files\Common Files\VST3\
pause
